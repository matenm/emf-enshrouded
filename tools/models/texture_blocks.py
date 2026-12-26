"""PNG levels as BC7, BC5 and BC1 blocks (NumPy), for a texture's "blocks": true in a make_mod.py pack.

  python tools/models/texture_blocks.py <picture.png>     (prints size, time and error for the three formats)

EML's image.encode_texture makes such blocks from PNG levels each time the mods are applied, which takes many seconds
a texture. Blocks made once at build time go into the texture as they are (the generated mod.lua's raw texture writer).

BC7 is mode 6 for blocks without see-through texels: one pair of end colours a block, 7 bits a channel and a shared low
bit, 16 steps. The low bit is 1 at both ends, so the alpha is 255. A block with an alpha under 255 is mode 5: 4 colour
steps and 4 alpha steps of their own; the colour of its fully see-through texels is not followed. BC5 is two channels of two 8-bit ends and 8 steps. BC1 is the four-colour kind.
End colours start as the ends of the block's main colour axis and are refitted by least squares.
Values are taken as they are in the PNG: an sRGB format holds sRGB values.
"""
import sys

import numpy as np

CHUNK = 16384  # blocks encoded at a time
FORMATS = {"albedo": "BC7_srgb_block", "normal": "BC5_unorm_block", "material": "BC1_RGB_unorm_block"}
W7 = np.array([0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64], dtype=np.int64)


def _axis_ends(px):
    """px (N, 16, C) float -> the two ends of each block's main axis, (N, C) each"""
    mean = px.mean(1, keepdims=True)
    d = px - mean
    cov = np.einsum("nki,nkj->nij", d, d)
    axis = np.linalg.eigh(cov)[1][:, :, -1]
    t = np.einsum("nki,ni->nk", d, axis)
    a = mean[:, 0] + axis * t.min(1)[:, None]
    b = mean[:, 0] + axis * t.max(1)[:, None]
    return np.clip(a, 0, 255), np.clip(b, 0, 255)


def _nearest(px, pal):
    """px (N, 16, C), pal (N, S, C) -> (index of the nearest step (N, 16), the block's squared error (N,))"""
    err = ((px ** 2).sum(-1)[:, :, None] + (pal ** 2).sum(-1)[:, None, :]
           - 2 * np.matmul(px, pal.transpose(0, 2, 1)))
    ix = err.argmin(-1)
    return ix, np.take_along_axis(err, ix[:, :, None], 2)[:, :, 0].sum(1)


def _refit(px, w):
    """The ends (a, b) that fit px best with the steps' weights w (N, 16) of b, and where that has an answer"""
    v = 1 - w
    aa, bb, ab = (v * v).sum(1), (w * w).sum(1), (v * w).sum(1)
    det = aa * bb - ab * ab
    ok = det > 1e-6
    det = np.where(ok, det, 1)[:, None]
    pa, pb = np.einsum("nk,nkc->nc", v, px), np.einsum("nk,nkc->nc", w, px)
    a = (bb[:, None] * pa - ab[:, None] * pb) / det
    b = (aa[:, None] * pb - ab[:, None] * pa) / det
    return np.clip(a, 0, 255), np.clip(b, 0, 255), ok


def _fit(px, quantize, palette, weights, rounds=2):
    """(quantized ends e0, e1, indices) with the least error over the start and `rounds` refits"""
    a, b = _axis_ends(px)
    e0, e1 = quantize(a), quantize(b)
    ix, best = _nearest(px, palette(e0, e1))
    for _ in range(rounds):
        a, b, ok = _refit(px, weights[ix])
        n0, n1 = quantize(a), quantize(b)
        nx, err = _nearest(px, palette(n0, n1))
        better = ok & (err < best)
        e0, e1 = np.where(better[:, None], n0, e0), np.where(better[:, None], n1, e1)
        ix, best = np.where(better[:, None], nx, ix), np.where(better, err, best)
    return e0, e1, ix


def _pack(fields, n, size):
    """fields: (values (N,), bits) from the lowest bit up -> (N, size) bytes"""
    bits = np.zeros((n, size * 8), dtype=np.uint8)
    pos = 0
    for value, count in fields:
        for k in range(count):
            bits[:, pos] = (value >> k) & 1
            pos += 1
    assert pos == size * 8
    return np.packbits(bits, axis=1, bitorder="little")


def _bc7(px):
    n = len(px)

    def quantize(e):
        return np.clip(np.floor(e / 2), 0, 127).astype(np.int64)        # the value is 2q + 1

    def palette(q0, q1):
        a, b = (2 * q0 + 1)[:, None, :], (2 * q1 + 1)[:, None, :]
        w = W7[None, :, None]
        return ((a * (64 - w) + b * w + 32) >> 6).astype(np.float64)

    q0, q1, ix = _fit(px, quantize, palette, W7 / 64.0)
    swap = ix[:, 0] >= 8                                                # the first index has 3 bits
    q0, q1 = np.where(swap[:, None], q1, q0), np.where(swap[:, None], q0, q1)
    ix = np.where(swap[:, None], 15 - ix, ix)
    one = np.ones(n, dtype=np.int64)
    fields = [(one * 64, 7)]
    for c in range(3):
        fields += [(q0[:, c], 7), (q1[:, c], 7)]
    fields += [(one * 127, 7), (one * 127, 7), (one, 1), (one, 1)]
    fields += [(ix[:, t], 3 if t == 0 else 4) for t in range(16)]
    return _pack(fields, n, 16)


def _bc7_alpha(px):
    """px (N, 16, 4) -> mode 5 blocks"""
    n = len(px)
    alpha = px[:, :, 3]
    seen = (alpha > 0)[:, :, None]
    count = seen.sum(1)
    mean = np.where(count > 0, (px[:, :, :3] * seen).sum(1) / np.maximum(count, 1), px[:, :, :3].mean(1))
    rgb = np.where(seen, px[:, :, :3], mean[:, None, :])
    steps = np.array([0, 21, 43, 64], dtype=np.int64)

    def quantize(e):
        return np.clip(np.floor(e * 127 / 255 + 0.5), 0, 127).astype(np.int64)

    def wide(q):
        return (q << 1) | (q >> 6)

    def between(a, b):
        w = steps[None, :, None]
        return ((a[:, None, :] * (64 - w) + b[:, None, :] * w + 32) >> 6).astype(np.float64)

    q0, q1, ix = _fit(rgb, quantize, lambda a, b: between(wide(a), wide(b)), steps / 64.0)
    a0, a1 = alpha.min(1).astype(np.int64)[:, None], alpha.max(1).astype(np.int64)[:, None]
    ax = _nearest(alpha[:, :, None], between(a0, a1))[0]

    def first_low(e0, e1, index):                                       # the first index has 1 bit
        swap = (index[:, 0] >= 2)[:, None]
        return np.where(swap, e1, e0), np.where(swap, e0, e1), np.where(swap, 3 - index, index)

    q0, q1, ix = first_low(q0, q1, ix)
    a0, a1, ax = first_low(a0, a1, ax)
    one = np.ones(n, dtype=np.int64)
    fields = [(one * 32, 6), (one * 0, 2)]
    for c in range(3):
        fields += [(q0[:, c], 7), (q1[:, c], 7)]
    fields += [(a0[:, 0], 8), (a1[:, 0], 8)]
    for index in (ix, ax):
        fields += [(index[:, t], 1 if t == 0 else 2) for t in range(16)]
    return _pack(fields, n, 16)


def _bc7_any(px):
    """px (N, 16, 3 or 4): mode 5 where a texel is see-through, else mode 6"""
    if px.shape[2] < 4:
        return _bc7(px)
    clear = (px[:, :, 3] < 255).any(1)
    out = np.empty((len(px), 16), dtype=np.uint8)
    if (~clear).any():
        out[~clear] = _bc7(px[~clear][:, :, :3])
    if clear.any():
        out[clear] = _bc7_alpha(px[clear])
    return out


def _bc4(v):
    """v (N, 16) 0..255 -> (N, 8) bytes"""
    n = len(v)
    lo, hi = v.min(1).astype(np.int64), v.max(1).astype(np.int64)
    span = np.maximum(hi - lo, 1)[:, None]
    step = np.clip(np.floor((hi[:, None] - v) * 7 / span + 0.5), 0, 7).astype(np.int64)  # 0 at hi, 7 at lo
    code = np.where(step == 0, 0, np.where(step == 7, 1, step + 1))
    code = np.where((hi == lo)[:, None], 0, code)
    return _pack([(hi, 8), (lo, 8)] + [(code[:, t], 3) for t in range(16)], n, 8)


def _bc5(px):
    return np.concatenate([_bc4(px[:, :, 0]), _bc4(px[:, :, 1])], axis=1)


BC1_MAX = np.array([31, 63, 31], dtype=np.int64)


def _bc1(px):
    n = len(px)

    def quantize(e):
        return np.floor(e / 255 * BC1_MAX + 0.5).astype(np.int64)

    def palette(q0, q1):
        def wide(q):
            return np.stack([(q[:, 0] << 3) | (q[:, 0] >> 2), (q[:, 1] << 2) | (q[:, 1] >> 4),
                             (q[:, 2] << 3) | (q[:, 2] >> 2)], -1).astype(np.float64)
        a, b = wide(q0), wide(q1)
        return np.stack([a, (2 * a + b) / 3, (a + 2 * b) / 3, b], 1)

    q0, q1, ix = _fit(px, quantize, palette, np.array([0, 1 / 3, 2 / 3, 1]))

    def word(q):
        return (q[:, 0] << 11) | (q[:, 1] << 5) | q[:, 2]

    c0, c1 = word(q0), word(q1)
    swap = c0 < c1                                                      # four colours need c0 > c1
    c0, c1 = np.where(swap, c1, c0), np.where(swap, c0, c1)
    ix = np.where(swap[:, None], 3 - ix, ix)
    ix = np.where((c0 == c1)[:, None], 0, ix)
    code = np.array([0, 2, 3, 1])[ix]
    return _pack([(c0, 16), (c1, 16)] + [(code[:, t], 2) for t in range(16)], n, 8)


ENCODERS = {"BC7_srgb_block": _bc7_any, "BC5_unorm_block": _bc5, "BC1_RGB_unorm_block": _bc1}


def encode(img, fmt):
    """img (H, W, 3) or, for BC7, (H, W, 4) uint8, rows from the top, H and W multiples of 4 -> the blocks, row by row"""
    if fmt not in ENCODERS:
        raise ValueError("no encoder for %s" % fmt)
    h, w = img.shape[:2]
    if h % 4 or w % 4 or not h or not w:
        raise ValueError("a level of %dx%d is not whole 4x4 blocks" % (w, h))
    n = 4 if img.shape[2] == 4 and fmt == "BC7_srgb_block" else 3
    blocks = img[:, :, :n].reshape(h // 4, 4, w // 4, 4, n).transpose(0, 2, 1, 3, 4).reshape(-1, 16, n)
    f = ENCODERS[fmt]
    return b"".join(f(blocks[i:i + CHUNK].astype(np.float64)).tobytes() for i in range(0, len(blocks), CHUNK))


def encode_pngs(paths, fmt):
    """(the levels' blocks, largest first; the first level's width and height); a level under 4x4 repeats its texels"""
    from PIL import Image
    out, first = [], None
    for p in paths:
        with Image.open(p) as im:
            img = np.asarray(im.convert("RGBA" if "A" in im.getbands() or "transparency" in im.info else "RGB"))
        first = first or (img.shape[1], img.shape[0])
        if img.shape[0] < 4 or img.shape[1] < 4:
            img = np.tile(img, (-(-4 // img.shape[0]), -(-4 // img.shape[1]), 1))[:4, :4]
        out.append(encode(img, fmt))
    return out, first


def lua_module(name, kind, levels, size, lua_bytes):
    """The text of <name>_<kind>.lua for the generated mod.lua's raw texture writer"""
    return ("-- generated by tools/models/make_mod.py: %s of %s, %d levels of blocks (largest first)\n"
            "return { raw = true, format = \"%s\", width = %d, height = %d, levels = {\n%s\n} }\n"
            % (kind, name, len(levels), FORMATS[kind], size[0], size[1], ",\n".join(lua_bytes(b) for b in levels)))


def main(argv):
    if len(argv) != 1:
        raise SystemExit("usage: texture_blocks.py <picture.png>")
    import time
    for fmt in ENCODERS:
        t = time.time()
        levels, size = encode_pngs(argv, fmt)
        print("%s: %dx%d, %d bytes, %.1f s" % (fmt, size[0], size[1], len(levels[0]), time.time() - t))


if __name__ == "__main__":
    main(sys.argv[1:])
