#include "xtreme-randomizer.h"

#include <quickjs.h>
#include <mgba-util/crc32.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { SOURCE_SIZE = 0x100000, TARGET_SIZE = 0x200000 };
struct Resource { const char* name; const unsigned char* data; size_t size; };
#include "xtreme-randomizer-data.h"

static const unsigned paletteOffsets[] = {
	0x56D54, 0x56D84, 0x56D7C, 0x56D8C, 0x56D5C, 0x56D6C, 0x56D74, 0x56D94, 0x56D9C
};

bool xtremeReadPalettes(const char* path, struct XtremeRandomizer* settings) {
	FILE* file = fopen(path, "rb");
	if (!file) return false;
	bool ok = true;
	for (unsigned p = 0; p < RANDOMIZER_PALETTES; ++p) {
		uint8_t bytes[8];
		if (fseek(file, paletteOffsets[p], SEEK_SET) || fread(bytes, 1, sizeof(bytes), file) != sizeof(bytes)) {
			ok = false;
			break;
		}
		for (unsigned i = 0; i < RANDOMIZER_COLORS; ++i)
			settings->colors[p][i] = (bytes[2 * i] | bytes[2 * i + 1] << 8) & 0x7FFF;
	}
	fclose(file);
	return ok;
}

static const struct Resource* findResource(const char* path) {
	const char* name = strrchr(path, '/');
	name = name ? name + 1 : path;
	size_t length = strcspn(name, "?");
	for (size_t i = 0; i < sizeof(resources) / sizeof(*resources); ++i)
		if (strlen(resources[i].name) == length && !strncmp(resources[i].name, name, length))
			return &resources[i];
	return NULL;
}

static JSModuleDef* loadModule(JSContext* ctx, const char* name, void* opaque) {
	(void) opaque;
	const struct Resource* resource = findResource(name);
	if (!resource) {
		JS_ThrowReferenceError(ctx, "Unknown module: %s", name);
		return NULL;
	}
	JSValue module = JS_Eval(ctx, (const char*) resource->data, resource->size,
		name, JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY);
	if (JS_IsException(module)) return NULL;
	JSModuleDef* def = JS_VALUE_GET_PTR(module);
	JSValue meta = JS_GetImportMeta(ctx, def);
	JS_SetPropertyStr(ctx, meta, "url", JS_NewString(ctx, resource->name));
	JS_FreeValue(ctx, meta);
	JS_FreeValue(ctx, module);
	return def;
}

static JSValue readPatch(JSContext* ctx, JSValueConst self, int argc, JSValueConst* argv) {
	(void) self;
	const char* name = argc ? JS_ToCString(ctx, argv[0]) : NULL;
	const struct Resource* resource = name ? findResource(name) : NULL;
	JS_FreeCString(ctx, name);
	if (!resource) return JS_ThrowReferenceError(ctx, "Missing BPS patch");
	return JS_NewArrayBufferCopy(ctx, resource->data, resource->size);
}

static JSValue checksumBytes(JSContext* ctx, JSValueConst self, int argc, JSValueConst* argv, int sumOnly) {
	(void) self;
	if (argc != 1) return JS_ThrowTypeError(ctx, "Expected a byte array");
	size_t offset, length, elementSize, bufferSize;
	JSValue buffer = JS_GetTypedArrayBuffer(ctx, argv[0], &offset, &length, &elementSize);
	if (JS_IsException(buffer)) return buffer;
	const uint8_t* data = JS_GetArrayBuffer(ctx, &bufferSize, buffer);
	if (elementSize != 1 || offset > bufferSize || length > bufferSize - offset || (!data && length)) {
		JS_FreeValue(ctx, buffer);
		return JS_ThrowTypeError(ctx, "Invalid byte array");
	}
	uint32_t checksum = 0;
	if (length) {
		data += offset;
		if (sumOnly) {
			for (size_t i = 0; i < length; ++i) checksum += data[i];
			checksum &= 0xFFFF;
		} else {
			checksum = doCrc32(data, length);
		}
	}
	JS_FreeValue(ctx, buffer);
	return JS_NewUint32(ctx, checksum);
}

static const char generator[] =
	"import * as rom from './rom.js?v=release-1.2.2';\n"
	"import * as random from './randomizer.js';\n"
	"import { WEAPON_PALETTES, getStartingGearGroups } from './tables.js?v=full-progression-1';\n"
	"const flags = ['randomizeItems','randomizeCapsules','randomizeBossRewards','lockBossAccess',"
	"'requireFullProgression','showItemTexts','randomizeBossWeaknesses'];\n"
	"const options = Object.fromEntries(flags.map((key,i)=>[key,Boolean(optionBits & (1 << i))]));\n"
	"const paletteBytes = (words) => words.flatMap(x=>[x&255,x>>8]);\n"
	"async function generate() {\n"
	" const prepared = await rom.prepareRom(new Uint8Array(source), options);\n"
	" if (prepared.status !== 'clean-patched') throw new Error('Se requiere una ROM limpia');\n"
	" const settings = random.createRandomizerSettings({options, paletteValues: paletteBytes(colors[0]),"
	" weaponPaletteValues: Object.fromEntries(WEAPON_PALETTES.map((p,i)=>[p.id,paletteBytes(colors[i+1])])),"
	" startingGear: {mode:['none','normal','generous','custom'][gear],"
	" selectedItemIds: getStartingGearGroups().flatMap(group=>group.items)"
	".filter((item,index)=>customGear & (1 << index)).map(item=>item.id)}});\n"
	" const result = random.generateRandomizationFromSettings(settings);\n"
	" const patched = rom.patchRom(prepared.rom,result.stageTables,result.paletteValues,result.startingRewards,"
	" result.weaponPaletteValues,result);\n"
	" globalThis.generated = patched.rom.buffer; globalThis.seed = result.seed;\n"
	"}\n"
	"generate().catch(e=>{globalThis.failure=e.message;});\n";

static bool writeNewFile(const char* path, const void* data, size_t size) {
	int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0666);
	if (fd < 0) return false;
	const ssize_t written = write(fd, data, size);
	const int closed = close(fd);
	if (written == (ssize_t) size && !closed) return true;
	unlink(path);
	return false;
}

uint8_t* xtremeReadRandomizerRom(const char* path) {
	FILE* source = fopen(path, "rb");
	if (!source) return NULL;
	uint8_t* bytes = malloc(SOURCE_SIZE);
	const bool read = bytes && fread(bytes, 1, SOURCE_SIZE, source) == SOURCE_SIZE && fgetc(source) == EOF;
	fclose(source);
	if (!read) {
		free(bytes);
		return NULL;
	}
	return bytes;
}

bool xtremeWriteRandomizer(const struct XtremeGeneratedRom* generated, uint64_t entropy,
		char* output, size_t outputSize) {
	const int n = snprintf(output, outputSize, "/3ds/xtreme-emulator/mxt-%016" PRIx64 ".gbc", entropy);
	char seedPath[96];
	snprintf(seedPath, sizeof(seedPath), "/3ds/xtreme-emulator/mxt-%016" PRIx64 ".txt", entropy);
	if (n <= 0 || (size_t) n >= outputSize || !writeNewFile(output, generated->data, TARGET_SIZE)) return false;
	if (writeNewFile(seedPath, generated->seed, strlen(generated->seed))) return true;
	unlink(output);
	return false;
}

bool xtremeGenerateRandomizer(uint8_t* bytes, const struct XtremeRandomizer* settings,
		uint64_t entropy, struct XtremeGeneratedRom* generated, char* error, size_t errorSize) {
	JSRuntime* rt = JS_NewRuntime();
	JSContext* ctx = rt ? JS_NewContext(rt) : NULL;
	if (!ctx) {
		if (rt) JS_FreeRuntime(rt);
		snprintf(error, errorSize, "Memoria insuficiente");
		return false;
	}
	JS_SetMemoryLimit(rt, 24 * 1024 * 1024);
	JS_SetMaxStackSize(rt, 192 * 1024);
	JS_SetModuleLoaderFunc(rt, NULL, loadModule, NULL);
	JSValue global = JS_GetGlobalObject(ctx);
	// The caller keeps the input alive until the worker has destroyed this runtime.
	JS_SetPropertyStr(ctx, global, "source", JS_NewArrayBuffer(ctx, bytes, SOURCE_SIZE, NULL, NULL, false));
	JS_SetPropertyStr(ctx, global, "optionBits", JS_NewUint32(ctx, settings->options));
	JS_SetPropertyStr(ctx, global, "gear", JS_NewUint32(ctx, settings->gear));
	JS_SetPropertyStr(ctx, global, "customGear", JS_NewUint32(ctx, settings->customGear));
	JS_SetPropertyStr(ctx, global, "seedLo", JS_NewUint32(ctx, (uint32_t) entropy));
	JS_SetPropertyStr(ctx, global, "seedHi", JS_NewUint32(ctx, entropy >> 32));
	JS_SetPropertyStr(ctx, global, "readPatch", JS_NewCFunction(ctx, readPatch, "readPatch", 1));
	JS_SetPropertyStr(ctx, global, "nativeRomCrc32", JS_NewCFunctionMagic(ctx, checksumBytes,
		"nativeRomCrc32", 1, JS_CFUNC_generic_magic, 0));
	JS_SetPropertyStr(ctx, global, "nativeRomSum16", JS_NewCFunctionMagic(ctx, checksumBytes,
		"nativeRomSum16", 1, JS_CFUNC_generic_magic, 1));
	JSValue colors = JS_NewArray(ctx);
	for (unsigned p = 0; p < RANDOMIZER_PALETTES; ++p) {
		JSValue palette = JS_NewArray(ctx);
		for (unsigned i = 0; i < RANDOMIZER_COLORS; ++i)
			JS_SetPropertyUint32(ctx, palette, i, JS_NewUint32(ctx, settings->colors[p][i]));
		JS_SetPropertyUint32(ctx, colors, p, palette);
	}
	JS_SetPropertyStr(ctx, global, "colors", colors);

	static const char shims[] =
		"globalThis.URL = class { constructor(path) { this.path=path; } };"
		"globalThis.fetch = async ({path}) => ({ok:true,arrayBuffer:async()=>readPatch(path.includes('item texts')?'text':'base')});"
		"globalThis.crypto = {getRandomValues(a){ a[0]=seedHi; a[1]=seedLo; return a; }};";
	JSValue result = JS_Eval(ctx, shims, sizeof(shims) - 1, "console.js", JS_EVAL_TYPE_GLOBAL);
	if (!JS_IsException(result)) {
		JS_FreeValue(ctx, result);
		result = JS_Eval(ctx, generator, sizeof(generator) - 1, "generate.js", JS_EVAL_TYPE_MODULE);
	}
	bool failed = JS_IsException(result);
	JS_FreeValue(ctx, result);
	JSContext* jobContext = ctx;
	while (!failed && JS_IsJobPending(rt)) {
		failed = JS_ExecutePendingJob(rt, &jobContext) < 0;
	}
	JSValue outputRom = JS_GetPropertyStr(ctx, global, "generated");
	JSValue seed = JS_GetPropertyStr(ctx, global, "seed");
	size_t size = 0;
	const uint8_t* data = JS_IsUndefined(outputRom) ? NULL : JS_GetArrayBuffer(ctx, &size, outputRom);
	const char* seedText = JS_IsString(seed) ? JS_ToCString(ctx, seed) : NULL;
	bool ok = false;
	if (!failed && data && size == TARGET_SIZE && seedText) {
		generated->data = malloc(TARGET_SIZE);
		generated->seed = strdup(seedText);
		ok = generated->data && generated->seed;
		if (ok) {
			memcpy(generated->data, data, TARGET_SIZE);
		} else {
			snprintf(error, errorSize, "Memoria insuficiente para guardar la semilla");
		}
	} else {
		JSValue reason = failed ? JS_GetException(jobContext) : JS_GetPropertyStr(ctx, global, "failure");
		const char* message = JS_IsUndefined(reason) ? NULL : JS_ToCString(jobContext, reason);
		snprintf(error, errorSize, "%s", message ? message : "No se pudo generar la semilla");
		JS_FreeCString(jobContext, message);
		JS_FreeValue(jobContext, reason);
	}
	JS_FreeCString(ctx, seedText);
	JS_FreeValue(ctx, seed);
	JS_FreeValue(ctx, outputRom);
	JS_FreeValue(ctx, global);
	JS_FreeContext(ctx);
	JS_FreeRuntime(rt);
	return ok;
}
