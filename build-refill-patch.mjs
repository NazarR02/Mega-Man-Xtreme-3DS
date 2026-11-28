import assert from "node:assert/strict";
import { readFile, writeFile } from "node:fs/promises";
import { resolve } from "node:path";
import { pathToFileURL } from "node:url";

async function main() {
  const [project, input, output] = process.argv.slice(2);
  if (!project || !input || !output || process.argv.length !== 5) {
    throw new Error("Uso: node build-refill-patch.mjs <proyecto Randomizer> <ROM limpia> <salida.bps>");
  }
  const root = pathToFileURL(resolve(project) + "/");
  const { applyBpsPatch, createBpsPatch } = await import(new URL("js/bps.js", root));
  const clean = await readFile(input);
  const randomizer = applyBpsPatch(clean, await readFile(new URL("randomizer patch v1.2.bps", root)));
  const offset = address => 0x2f * 0x4000 + address - 0x4000;
  const hook = offset(0x56b0);
  const refill = offset(0x7576);
  const tanks = offset(0x759a);
  const patched = new Uint8Array(clean);

  assert.deepEqual([...clean.subarray(hook, hook + 3)], [0xea, 0x21, 0xd5]);
  assert.deepEqual([...randomizer.subarray(hook, hook + 3)], [0xcd, 0x76, 0x75]);
  assert.equal(clean[hook + 6], 0x35); // Keep the original life decrement.
  const weaponRoutine = randomizer.slice(refill, refill + 31);
  assert.deepEqual([...weaponRoutine.subarray(16, 20)], [0x06, 0x09, 0x22, 0x2c]);
  assert.deepEqual([...weaponRoutine.subarray(26)], [0xe1, 0xc1, 0xd1, 0xf1, 0xc9]);
  assert.ok(clean.subarray(refill, refill + weaponRoutine.length).every(byte => byte === 0));
  weaponRoutine[17] = 8; // Refill the weapons, leaving Zero's separate energy intact.
  weaponRoutine.set([0xe1, 0xd1, 0xc1, 0xf1, 0xc9], 26);

  const tankRoutine = randomizer.slice(tanks, tanks + 18);
  assert.deepEqual([...tankRoutine.subarray(5, 10)], [0x7e, 0xfe, 0x80, 0x20, 0x03]);
  assert.equal(tankRoutine[17], 0xc9);
  assert.ok(clean.subarray(tanks, tanks + tankRoutine.length).every(byte => byte === 0));
  tankRoutine.set([0xcb, 0x7f, 0x28], 6); // Test ownership instead of checking for an empty tank.
  patched.set(randomizer.subarray(hook, hook + 3), hook);
  patched.set(weaponRoutine, refill);
  patched.set(tankRoutine, tanks);

  let checksum = 0;
  for (let i = 0; i < patched.length; ++i) {
    if (i !== 0x14e && i !== 0x14f) checksum = (checksum + patched[i]) & 0xffff;
  }
  patched[0x14e] = checksum >> 8;
  patched[0x14f] = checksum & 255;
  const bps = createBpsPatch(clean, patched);
  assert.deepEqual(applyBpsPatch(clean, bps), patched);
  await writeFile(output, bps, { flag: "wx" });
}

main().catch(error => {
  console.error(error.message);
  process.exitCode = 1;
});
