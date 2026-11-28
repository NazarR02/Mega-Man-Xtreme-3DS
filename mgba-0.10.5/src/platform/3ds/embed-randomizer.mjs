import { readFile, writeFile } from "node:fs/promises";
import { join } from "node:path";

const [project, output] = process.argv.slice(2);
const modules = [
  "bps.js", "boss-reward-text.js", "boss-weakness.js", "dome-weakness.js",
  "key-menu.js", "logic.js", "randomizer.js", "rom.js", "tables.js",
];
const resources = [
  ...modules.map(name => [name, join(project, "js", name)]),
  ["base", join(project, "randomizer patch v1.2.bps")],
  ["text", join(project, "randomizer patch v1.2 - item texts.bps")],
];
const declarations = [];
const entries = [];
for (const [i, [name, path]] of resources.entries()) {
  let bytes = await readFile(path);
  // Keep desktop modules intact and accelerate the full-ROM scans in the 3DS build.
  if (name === "bps.js" || name === "rom.js") {
    const source = bytes.toString("utf8");
    const anchor = name === "bps.js"
      ? "export function crc32(bytes) {"
      : "function fixGlobalChecksum(rom) {";
    if (!source.includes(anchor)) throw new Error(`Missing checksum function in ${name}`);
    const fastPath = name === "bps.js"
      ? "  return nativeRomCrc32(asUint8Array(bytes));"
      : [
          "  ensureRomHasRange(rom, GLOBAL_CHECKSUM_HIGH_OFFSET, 2);",
          "  const sum = (nativeRomSum16(rom) - rom[GLOBAL_CHECKSUM_HIGH_OFFSET] - rom[GLOBAL_CHECKSUM_LOW_OFFSET]) & 0xffff;",
          "  rom[GLOBAL_CHECKSUM_HIGH_OFFSET] = sum >> 8;",
          "  rom[GLOBAL_CHECKSUM_LOW_OFFSET] = sum & 255;",
          "  return sum;",
        ].join("\n");
    const end = source.indexOf("\n}", source.indexOf(anchor));
    if (end < 0) throw new Error(`Missing checksum function end in ${name}`);
    bytes = Buffer.from(source.slice(0, source.indexOf(anchor)) + anchor + "\n" + fastPath + source.slice(end));
  }
  const lines = [];
  for (let offset = 0; offset < bytes.length; offset += 24) {
    lines.push([...bytes.subarray(offset, offset + 24)].join(","));
  }
  declarations.push(`static const unsigned char data${i}[] = {\n${lines.join(",\n")},0\n};`);
  entries.push(`  { "${name}", data${i}, sizeof(data${i}) - 1 }`);
}
await writeFile(output, `${declarations.join("\n")}\nstatic const struct Resource resources[] = {\n${entries.join(",\n")}\n};\n`);
