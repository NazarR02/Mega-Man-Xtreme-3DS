#include "xtreme-selector-audio.h"

#include <mgba/core/blip_buf.h>
#include <mgba/core/core.h>
#include <mgba/gb/core.h>
#include <mgba-util/vfs.h>

#include <stdlib.h>
#include <string.h>

enum {
	MUSIC_ENTRY = 0xFFC0,
	SKIP_SAMPLES = XTREME_MUSIC_RATE / 2,
	LOOP_SAMPLES = 992256, // 30.28125 seconds
	BATCH_SAMPLES = 640
};

static const uint8_t musicProgram[] = {
	0xF3,                         // DI
	0x31, 0x00, 0xDF,             // LD SP, $DF00
	0x3E, 0x04, 0xE0, 0xF8,       // Select audio bank $04
	0xCD, 0x27, 0x2A,             // Call ROM audio stop and initialization wrapper
	0x3E, 0x1A, 0xE0, 0xF7,       // Select track $1A
	0xCD, 0x14, 0x2A,             // Call ROM sound command wrapper
	0x3E, 0x04, 0xEA, 0x00, 0x20, // Map bank $04 for the update loop
	0xF0, 0x44, 0xFE, 0x90, 0x38, 0xFA, // Wait for LY >= 144
	0xCD, 0x00, 0x40,             // Update the original audio engine
	0xF0, 0x44, 0xFE, 0x90, 0x30, 0xFA, // Wait for VBlank to end
	0x18, 0xEF                    // Repeat
};

bool xtremeMusicStart(struct XtremeMusicCapture* capture, const char* romPath, FILE* output) {
	struct VFile* rom = VFileOpen(romPath, O_RDONLY);
	if (!rom) return false;
	if (rom->size(rom) != 0x100000) {
		rom->close(rom);
		return false;
	}
	struct mCore* core = GBCoreCreate();
	if (!core || !core->init(core)) {
		free(core);
		rom->close(rom);
		return false;
	}

	memset(capture, 0, sizeof(*capture));
	capture->core = core;
	capture->output = output;
	mCoreInitConfig(core, NULL);
	bool loaded = core->loadROM(core, rom);
	uint32_t crc = 0;
	if (loaded) core->checksum(core, &crc, mCHECKSUM_CRC32);
	if (crc != UINT32_C(0x3A4D94D5)) {
		xtremeMusicStop(capture);
		return false;
	}

	core->reset(core);
	core->setAudioBufferSize(core, 2048);
	for (unsigned channel = 0; channel < 2; ++channel) {
		blip_t* audio = core->getAudioChannel(core, channel);
		blip_clear(audio);
		blip_set_rates(audio, core->frequency(core), XTREME_MUSIC_RATE);
	}
	// Only the private extraction core sees these writes. The cartridge stays read-only.
	core->busWrite8(core, 0xFFFF, 0);
	core->busWrite8(core, 0xFF0F, 0);
	core->busWrite8(core, 0xFF70, 1);
	core->busWrite8(core, 0xFF40, 0x80);
	for (unsigned i = 0; i < sizeof(musicProgram); ++i) {
		core->busWrite8(core, MUSIC_ENTRY + i, musicProgram[i]);
	}
	uint32_t pc = MUSIC_ENTRY;
	core->writeRegister(core, "pc", &pc);
	return true;
}

enum XtremeMusicResult xtremeMusicFrame(struct XtremeMusicCapture* capture) {
	struct mCore* core = capture->core;
	core->runFrame(core);
	blip_t* left = core->getAudioChannel(core, 0);
	blip_t* right = core->getAudioChannel(core, 1);
	int16_t pcm[BATCH_SAMPLES * 2];
	int count;
	while ((count = blip_samples_avail(left)) > 0) {
		if (count > BATCH_SAMPLES) count = BATCH_SAMPLES;
		if (blip_samples_avail(right) < count) return XTREME_MUSIC_ERROR;
		blip_read_samples(left, pcm, count, true);
		blip_read_samples(right, pcm + 1, count, true);

		unsigned written = 0;
		for (int i = 0; i < count && capture->samples < SKIP_SAMPLES + LOOP_SAMPLES; ++i) {
			int16_t filtered[2];
			for (unsigned channel = 0; channel < 2; ++channel) {
				const int sample = pcm[2 * i + channel];
				capture->dc[channel] += (sample * 256 - capture->dc[channel]) / 288;
				filtered[channel] = (sample - capture->dc[channel] / 256) * 2 / 3;
			}
			const unsigned position = capture->samples++;
			if (position < SKIP_SAMPLES) {
				if (position >= SKIP_SAMPLES - XTREME_MUSIC_FADE) {
					memcpy(capture->leadIn[position - (SKIP_SAMPLES - XTREME_MUSIC_FADE)], filtered, sizeof(filtered));
				}
				continue;
			}
			const unsigned loopPosition = position - SKIP_SAMPLES;
			for (unsigned channel = 0; channel < 2; ++channel) {
				int sample = filtered[channel];
				if (loopPosition >= LOOP_SAMPLES - XTREME_MUSIC_FADE) {
					int fade = loopPosition - (LOOP_SAMPLES - XTREME_MUSIC_FADE) + 1;
					sample = (sample * (XTREME_MUSIC_FADE - fade) +
						capture->leadIn[fade - 1][channel] * fade) / XTREME_MUSIC_FADE;
				}
				if ((unsigned) abs(sample) > capture->peak) capture->peak = abs(sample);
				pcm[2 * written + channel] = sample;
			}
			++written;
		}
		if (fwrite(pcm, 2 * sizeof(*pcm), written, capture->output) != written) return XTREME_MUSIC_ERROR;
		if (capture->samples == SKIP_SAMPLES + LOOP_SAMPLES) {
			return capture->peak > 128 ? XTREME_MUSIC_COMPLETE : XTREME_MUSIC_ERROR;
		}
	}
	return XTREME_MUSIC_CAPTURING;
}

void xtremeMusicStop(struct XtremeMusicCapture* capture) {
	if (capture->core) {
		mCoreConfigDeinit(&capture->core->config);
		capture->core->deinit(capture->core);
		capture->core = NULL;
	}
}
