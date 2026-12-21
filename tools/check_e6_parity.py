# Copyright (c) 2026 RockBase-IoT, Chengdu Rockbase Co., Ltd. All rights reserved.
"""Check the Spectra E6 and SSD2693 browser quantizers against NumPy.

Run only the fast 400x300 check: python tools/check_e6_parity.py --ssd2693
Run both panel checks:            python tools/check_e6_parity.py
"""

import argparse
from pathlib import Path
import subprocess
import tempfile

import numpy as np

ROOT = Path(__file__).resolve().parent.parent
PAL = np.array([[0, 0, 0], [255, 255, 255], [0, 204, 0],
                [0, 51, 204], [204, 0, 0], [230, 230, 0]], dtype=np.int64)
WEIGHTS = np.array([299, 587, 114], dtype=np.int64)


def reference_fs(rgb, wire_codes):
    """Integer serpentine Floyd–Steinberg, then native nibble packing."""
    h, w, _ = rgb.shape
    err = np.zeros((2, w, 3), dtype=np.int64)
    codes = np.zeros((h, w), dtype=np.uint8)
    for y in range(h):
        cur, nxt = y & 1, (y + 1) & 1
        err[nxt].fill(0)
        step = 1 if y % 2 == 0 else -1
        xs = range(w) if step == 1 else range(w - 1, -1, -1)
        for x in xs:
            v = np.clip((rgb[y, x].astype(np.int64) * 16 + err[cur, x] + 8) // 16, 0, 255)
            c = int(np.argmin((PAL - v) ** 2 @ WEIGHTS))
            codes[y, x] = wire_codes[c]
            e = v - PAL[c]
            xr, xl = x + step, x - step
            if 0 <= xr < w:
                err[cur, xr] += e * 7
            if 0 <= xl < w:
                err[nxt, xl] += e * 3
            err[nxt, x] += e * 5
            if 0 <= xr < w:
                err[nxt, xr] += e
    return ((codes[:, ::2] << 4) | codes[:, 1::2]).tobytes()


JS_RUNNER = r"""
const fs = require("node:fs");
const path = require("node:path");
const assert = require("node:assert/strict");
const src = fs.readFileSync(path.join(process.argv[2], "web", "e6_core.js"), "utf8");
class ImageData {
  constructor(w, h) { this.width = w; this.height = h; this.data = new Uint8ClampedArray(w*h*4); }
}
// Run the assertions in the same lexical scope as the browser quantizer.
eval(src + `
const isSsd = process.argv[5] === "ssd2693";
const [w, h] = isSsd ? [400, 300] : [E6_W, E6_H];
const rgb = fs.readFileSync(process.argv[3]);
const rgba = new Uint8ClampedArray(w * h * 4);
for (let i = 0; i < w * h; i++) {
  rgba[i * 4] = rgb[i * 3]; rgba[i * 4 + 1] = rgb[i * 3 + 1];
  rgba[i * 4 + 2] = rgb[i * 3 + 2]; rgba[i * 4 + 3] = 255;
}
const frame = isSsd ? e6QuantizeFS(rgba, w, h, SSD2693_WIRE_CODES) : e6QuantizeFS(rgba);
assert.equal(frame.length, isSsd ? 60000 : E6_FRAME_BYTES);
if (isSsd) {
  const mixed = Uint8ClampedArray.from(E6_PAL_PACK.flatMap(rgb => [...rgb, 255]));
  // Mixed colors in the same byte detect both native codes and nibble order.
  assert.deepEqual([...e6QuantizeFS(mixed, 6, 1, SSD2693_WIRE_CODES)], [0x01, 0x65, 0x32]);
  const image = e6FrameToImageData(frame, w, h, SSD2693_VIEW_ORDER);
  assert.deepEqual([image.width, image.height], [400, 300]);
  const colors = e6FrameToImageData(Uint8Array.of(0x01, 0x65, 0x32), 6, 1, SSD2693_VIEW_ORDER);
  assert.deepEqual([...colors.data], E6_PAL_VIEW.flatMap(rgb => [...rgb, 255]));
}
fs.writeFileSync(process.argv[4], Buffer.from(frame));
`);
"""


def check(panel, w, h, codes):
    yy, xx = np.mgrid[0:h, 0:w]
    rgb = np.stack([xx * 255 // (w - 1), yy * 255 // (h - 1),
                    (xx // 7 + yy // 5) * 37 % 256], axis=-1).astype(np.uint8)
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td)
        inp, out, runner = tmp / "in.rgb", tmp / "out.frame", tmp / "run.js"
        rgb.tofile(inp)
        runner.write_text(JS_RUNNER, encoding="utf-8")
        subprocess.run(["node", str(runner), str(ROOT), str(inp), str(out), panel], check=True)
        js_frame = out.read_bytes()

    ref_frame = reference_fs(rgb, codes)
    assert js_frame == ref_frame, f"{panel}: frame data mismatch"
    used = set(c for b in js_frame for c in (b >> 4, b & 15))
    assert used == set(codes), f"{panel}: expected color codes {codes}, got {used}"
    print(f"{panel}: {len(js_frame)} bytes identical, all six colors present", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ssd2693", action="store_true", help="check only NM-EPD-420-6C")
    args = parser.parse_args()
    check("ssd2693", 400, 300, (0, 1, 6, 5, 3, 2))
    if not args.ssd2693:
        check("spectra-e6", 1200, 1600, (0, 1, 2, 3, 4, 5))


if __name__ == "__main__":
    main()
