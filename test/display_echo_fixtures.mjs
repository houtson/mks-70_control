// Actual r4 captures: mame/local/endurance-r4-20s.log, frames 4, 5, 7.
// The original display buffers were independently checked by the MAME test.
const fromHex = hex => Uint8Array.from(hex.split(" "), byte => parseInt(byte, 16));
export const recall = fromHex("f0 7d 4d 4b 53 01 00 01 49 2d 41 31 20 41 4c 50 48 41 20 50 52 45 53 45 54 20 20 20 20 20 20 20 20 20 20 02 20 20 20 01 02 00 00 00 00 00 00 00 00 00 08 f7");
export const edit = fromHex("f0 7d 4d 4b 53 01 00 01 49 2d 41 31 20 54 4f 4e 45 2d 41 20 20 01 20 20 35 32 20 56 43 46 20 46 52 45 51 20 20 20 01 07 02 00 00 00 00 00 00 00 00 00 00 f7");
export const attributesOnly = fromHex("f0 7d 4d 4b 53 01 00 01 49 2d 41 31 20 41 4c 50 48 41 20 50 52 45 53 45 54 20 20 20 20 20 20 20 20 20 20 02 20 20 20 01 02 00 00 00 00 00 00 00 14 11 0d f7");
export const forChannel = (frame,channel) => {
  const copy=frame.slice(); copy[6]=channel-1; return copy;
};
