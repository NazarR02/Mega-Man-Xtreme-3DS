import { readFile, writeFile } from "node:fs/promises";
import { resolve } from "node:path";
import { pathToFileURL } from "node:url";

async function main() {
  const [project, input, output, seedFile, ...extra] = process.argv.slice(2);
  if (!project || !input || !output || extra.length) {
    throw new Error("Uso: node prepare-randomizer.mjs <proyecto> <ROM limpia> <salida.gbc> [semilla.txt]");
  }

  const root = pathToFileURL(resolve(project) + "/");
  const [generator, rom] = await Promise.all([
    import(new URL("js/randomizer.js", root)),
    import(new URL("js/rom.js", root)),
  ]);
  const patches = new Map([
    "randomizer patch v1.2.bps",
    "randomizer patch v1.2 - item texts.bps",
  ].map(name => {
    const url = new URL(name, root);
    return [url.href, url];
  }));
  // Adapt the web project's patch loader to its local BPS files.
  const originalFetch = globalThis.fetch;
  globalThis.fetch = async request => {
    const url = new URL(request);
    url.search = "";
    const local = patches.get(url.href);
    if (!local) throw new Error("Ruta de parche desconocida.");
    return new Response(await readFile(local));
  };

  const source = await readFile(input);
  let seed = seedFile ? (await readFile(seedFile, "utf8")).trim() : "";
  if (seedFile && !seed.startsWith("MXT2-")) throw new Error("El archivo debe contener una semilla MXT2.");
  let prepared;
  try {
    if (!seed) {
      prepared = await rom.prepareRom(source);
      seed = generator.createRandomizerSettings({
        options: { randomizeItems: true, randomizeCapsules: true, randomizeBossRewards: true },
        paletteValues: rom.readPalette(prepared.rom),
        weaponPaletteValues: rom.readWeaponPalettes(prepared.rom),
        startingGear: { mode: "normal" },
      }).encodedSeed;
    }
    const settings = generator.parseRandomizationSeed(seed);
    const result = generator.generateRandomizationFromSettings(settings);
    if (!prepared) prepared = await rom.prepareRom(source, { showItemTexts: result.options.showItemTexts });
    const patched = rom.patchRom(prepared.rom, result.stageTables, result.paletteValues,
      result.startingRewards, result.weaponPaletteValues, {
        baseSeed: result.baseSeed,
        options: result.options,
        palettePresetKey: result.palettePresetKey,
        startingGear: result.startingGear,
      });
    await writeFile(output, patched.rom, { flag: "wx" });
    // Print only the encoded seed to allow piping it to a text file.
    console.log(result.seed);
  } finally {
    globalThis.fetch = originalFetch;
  }
}

main().catch(error => {
  console.error(error.message);
  process.exitCode = 1;
});
