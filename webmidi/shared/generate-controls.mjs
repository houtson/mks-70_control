import { readFileSync, writeFileSync } from "node:fs";

const groups = [];
for (const line of readFileSync(new URL("../../src/panel_controls.def", import.meta.url), "utf8").split("\n")) {
  if (!line.startsWith("TONE_")) continue;
  const match = /^TONE_(GROUP|FADER|POT|SELECTOR)\((.*)\)$/.exec(line);
  if (!match) throw new Error(`Invalid panel definition: ${line}`);
  const [, type, args] = match;
  const fields = JSON.parse(`[${args.replace(/^0x([\dA-F]+),/, (_, hex) => `${parseInt(hex, 16)},`)}]`);
  if (type === "GROUP") {
    groups.push([fields[0], []]);
    continue;
  }
  const [address, label, initial, stride, ...labels] = fields;
  const control = { address, label, initial, type: type.toLowerCase() };
  if (type === "SELECTOR") control.options = labels.map((label, index) => ({ label, value: index * stride }));
  groups.at(-1)[1].push(control);
}
const controls = groups.flatMap(([, controls]) => controls);
if (controls.length !== 44 || new Set(controls.map(control => control.address)).size !== 44) {
  throw new Error("Expected 44 distinct Tone controls");
}
const rows = groups.map(([group, controls]) =>
  `  [${JSON.stringify(group)}, [\n${controls.map(control => `    ${JSON.stringify(control)},`).join("\n")}\n  ]],`);
writeFileSync(new URL("../tone-groups.mjs", import.meta.url),
  `// Generated from src/panel_controls.def by shared/generate-controls.mjs.\nexport const groups = [\n${rows.join("\n")}\n];\n`);
