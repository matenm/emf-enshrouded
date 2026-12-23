"""An emissive map's levels as BC6H (unsigned float) blocks, with values above 1.0 kept.

  python tools/models/emissive_bc6h.py <emissive_linear.npy> [--size 1024]     (prints what it would write)

make_mod.py uses it for a texture's "emissive_float": the levels go into <name>_emissive.lua as they are, and the
generated mod.lua puts them into the material's emissive image unencoded.

Why a writer of our own: EML's image type is 8 bits a channel (set_pixel refuses more) and its encode_texture reads
those 8 bits as sRGB, so 255 becomes linear 1.0 and nothing brighter can be said that way. The game's own emissive
maps are BC6H_ufloat_block and go above 1.0. Seen in game: a map with a peak of 4.0 written this way glows by day.

The source is a NumPy file (.npy): linear float RGB, shape (side, side, 3), ROWS FROM THE BOTTOM (as Blender keeps an
image's pixels), the side a power of two. The first level is the source box filtered to `size`; every further level is
box filtered in linear light from the level above, down to 1x1. The levels' rows are from the top (as a PNG's are).
A level under 4x4 is one block that repeats its texels (as the generated mod.lua does for PNG levels).

The blocks are BC6H mode 3 (bits 00011): one region, two end colours of 10 bits a channel written as they are, a
4-bit index a texel. Per block the end colours are chosen among a few candidates by the error in linear light (see
encode), each texel takes the nearest of the 16 steps between them.
"""
import sys

import numpy as np

FORMAT = "BC6H_ufloat_block"
LEAK = 0.04
WEIGHTS = np.array([0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64], dtype=np.int64)
CHUNK = 8192  # blocks encoded at a time (the error table of one chunk is 16 x 16 x 3 numbers a block)


def half_bits(x):
    """linear float -> the 16 bits of the nearest half float (0 .. 0x7BFF)"""
    return np.clip(x, 0, 65504.0).astype(np.float16).view(np.uint16).astype(np.int64)


def unquantize(e):
    """a 10-bit end value -> the 16-bit value the decoder interpolates (unsigned BC6H)"""
    return np.where(e == 0, 0, np.where(e == 1023, 0xFFFF, ((e << 16) + 0x8000) >> 10))


def palette(e0, e1):
    """end values (N, 3) -> the 16 half-float bit patterns a texel can take, (N, 16, 3)"""
    a, b = unquantize(e0)[:, None, :], unquantize(e1)[:, None, :]
    wts = WEIGHTS[None, :, None]
    return (((a * (64 - wts) + b * wts + 32) >> 6) * 31) >> 6


def _encode_blocks(blocks):
    """blocks: (N, 16, 3) linear float, a block's texels row by row -> (N, 16) bytes"""
    hb = half_bits(blocks)
    n = len(blocks)
    # End colours: several candidates a block, the one with the least error in LINEAR light wins.
    #   0  the smallest and the largest value of each channel (right for one hue, black to bright)
    #   1+ from a dim lit texel's colour to the brightest texel's colour. The decoder interpolates the half floats'
    #      BITS (near a logarithm), so a line from black to a yellow-white core passes through grey: a block that
    #      holds black, a deep red rim and a white core lost the red. A line that starts at the dim red keeps it;
    #      the block's black texels then decode to that dim colour, which is allowed up to LEAK of the block's
    #      brightest value and weighed against the gain.
    # a half's bits h come out of the decoder as (v * 31) >> 6, so v = h * 64 / 31; an end value is v / 64
    lum = blocks.sum(-1)                                            # (N, 16)
    order = np.argsort(lum, axis=1)

    def take(texel):
        return np.take_along_axis(hb, texel[:, None, None].repeat(3, 2), axis=1)[:, 0, :]

    bright = take(order[:, -1])
    lit_n = (lum > 0.02).sum(1)
    first_lit = np.clip(16 - lit_n, 0, 15)                          # position in `order` of the dimmest lit texel
    cands = [(np.clip(np.floor(hb.min(1) / 31.0 + 0.5), 0, 1023).astype(np.int64),
              np.clip(np.ceil(hb.max(1) / 31.0), 0, 1023).astype(np.int64))]
    for frac in (0.0, 0.25, 0.5):
        pos_ = np.clip(first_lit + np.floor(frac * np.maximum(lit_n - 1, 0)).astype(np.int64), 0, 15)
        dim = take(np.take_along_axis(order, pos_[:, None], axis=1)[:, 0])
        cands.append((np.clip(np.floor(dim / 31.0 + 0.5), 0, 1023).astype(np.int64),
                      np.clip(np.floor(bright / 31.0 + 0.5), 0, 1023).astype(np.int64)))
    src = blocks.astype(np.float64)
    best_err = np.full(n, np.inf)
    e0 = np.zeros((n, 3), dtype=np.int64)
    e1 = np.zeros((n, 3), dtype=np.int64)
    idx = np.zeros((n, 16), dtype=np.int64)
    for c, (a0, a1) in enumerate(cands):
        pal = palette(a0, a1)                                       # (N, 16, 3) half bits
        palf = pal.astype(np.uint16).view(np.float16).astype(np.float64)
        err = np.abs(palf[:, None, :, :] - src[:, :, None, :]).sum(-1)   # (N, 16 texels, 16 steps), linear light
        ix = err.argmin(-1)
        tot = np.take_along_axis(err, ix[:, :, None], axis=2)[:, :, 0].sum(1)
        if c:   # not at the price of a glow where there is none: an unlit texel may come out at LEAK of the block's
                # brightest value at most (a faint spill of the same colour right beside a bright texel)
            got = np.take_along_axis(palf.max(-1), ix, axis=1)             # (N, 16) the texels' decoded brightness
            cap = np.maximum(LEAK * src.max((1, 2)), 0.03)[:, None]
            tot = np.where(((src.max(-1) < 0.02) & (got > cap)).any(1), np.inf, tot)
        better = tot < best_err - 1e-9
        best_err = np.where(better, tot, best_err)
        e0[better], e1[better], idx[better] = a0[better], a1[better], ix[better]
    # the first texel's index is stored in 3 bits: where it is 8 or more, swap the ends and turn the indices
    swap = idx[:, 0] >= 8
    e0s, e1s = np.where(swap[:, None], e1, e0), np.where(swap[:, None], e0, e1)
    idx = np.where(swap[:, None], 15 - idx, idx)
    bits = np.zeros((n, 128), dtype=np.uint8)
    bits[:, 0] = bits[:, 1] = 1                                     # mode 00011, low bit first
    pos = 5
    for ends in (e0s, e1s):                                         # rw gw bw, then rx gx bx, 10 bits each
        for c in range(3):
            for k in range(10):
                bits[:, pos] = (ends[:, c] >> k) & 1
                pos += 1
    for t in range(16):
        for k in range(3 if t == 0 else 4):
            bits[:, pos] = (idx[:, t] >> k) & 1
            pos += 1
    assert pos == 128
    return np.packbits(bits, axis=1, bitorder="little")


def encode(rgb):
    """rgb: (H, W, 3) linear float, rows from the top, H and W multiples of 4 -> the level's BC6H bytes (16 a block,
    the blocks row by row from the top)"""
    h, w, _ = rgb.shape
    if h % 4 or w % 4 or not h or not w:
        raise ValueError("a level of %dx%d is not whole 4x4 blocks" % (w, h))
    blocks = rgb.reshape(h // 4, 4, w // 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 3)
    return b"".join(_encode_blocks(blocks[i:i + CHUNK]).tobytes() for i in range(0, len(blocks), CHUNK))


def decode(data, w, h):
    """The reverse, for mode-3 blocks only (a check of this file's own output): (h, w, 3) float, rows from the top."""
    raw = np.frombuffer(data, dtype=np.uint8).reshape(-1, 16)
    bits = np.unpackbits(raw, axis=1, bitorder="little").astype(np.int64)
    assert (bits[:, :5] == [1, 1, 0, 0, 0]).all()
    pos = 5
    ends = np.zeros((len(raw), 2, 3), dtype=np.int64)
    for e in range(2):
        for c in range(3):
            ends[:, e, c] = (bits[:, pos:pos + 10] << np.arange(10)).sum(1)
            pos += 10
    idx = np.zeros((len(raw), 16), dtype=np.int64)
    for t in range(16):
        nb = 3 if t == 0 else 4
        idx[:, t] = (bits[:, pos:pos + nb] << np.arange(nb)).sum(1)
        pos += nb
    pal = palette(ends[:, 0], ends[:, 1])
    hb = np.take_along_axis(pal, idx[:, :, None].repeat(3, 2), axis=1).astype(np.uint16)
    px = hb.view(np.float16).astype(np.float32)
    return px.reshape(h // 4, w // 4, 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(h, w, 3)


def power_of_two(n):
    return isinstance(n, int) and not isinstance(n, bool) and n >= 1 and n & (n - 1) == 0


def load_linear(path):
    """The source file as (side, side, 3) float64 with rows from the top; SystemExit says what is wrong with it."""
    try:
        lin = np.load(path, allow_pickle=False)
    except (OSError, ValueError) as e:
        raise SystemExit("emissive_float %s: not a NumPy .npy file that can be read (%s)" % (path, e))
    if lin.ndim != 3 or lin.shape[2] != 3 or lin.shape[0] != lin.shape[1] or not power_of_two(int(lin.shape[0])):
        raise SystemExit("emissive_float %s: its shape is %s; it must be (side, side, 3) with the side a power of two"
                         % (path, "x".join(map(str, lin.shape))))
    if lin.dtype.kind != "f":
        raise SystemExit("emissive_float %s: its numbers are %s; they must be linear floats" % (path, lin.dtype))
    lin = lin.astype(np.float64)[::-1]                              # rows from the top
    if not np.isfinite(lin).all():
        raise SystemExit("emissive_float %s: it holds a value that is not a number (NaN or infinite)" % path)
    return lin


def mip_levels(lin, size=None):
    """lin: (side, side, 3) rows from the top -> the levels from `size` (default: the side) down to 1x1, each the
    mean of the 2x2 texels above it."""
    side = int(lin.shape[0])
    size = side if size is None else size
    if not power_of_two(size) or size > side:
        raise SystemExit("emissive_size %s: a power of two, at most the source's %d" % (size, side))
    f = side // size
    level = lin.reshape(size, f, size, f, 3).mean((1, 3))
    levels = [level]
    while level.shape[0] > 1:
        s = level.shape[0]
        level = level.reshape(s // 2, 2, s // 2, 2, 3).mean((1, 3))
        levels.append(level)
    return levels


def at_least_4x4(level):
    """A level under 4x4 as the 4x4 block that repeats its texels."""
    s = level.shape[0]
    return level if s >= 4 else np.tile(level, (4 // s, 4 // s, 1))


def encode_levels(lin, size=None):
    """(the levels' BC6H bytes, largest first; the first level's side)"""
    levels = mip_levels(lin, size)
    return [encode(at_least_4x4(level)) for level in levels], int(levels[0].shape[0])


def lua_module(name, levels, side, lua_bytes):
    """The text of <name>_emissive.lua: the levels as they are, with what the generated mod.lua's raw texture writer
    needs to know (`lua_bytes`: make_mod's bytes-to-Lua-string)."""
    return ("-- generated by tools/models/make_mod.py: emissive of %s, %d levels of BC6H float blocks (largest first)\n"
            "return { raw = true, format = \"%s\", width = %d, height = %d, levels = {\n%s\n} }\n"
            % (name, len(levels), FORMAT, side, side, ",\n".join(lua_bytes(b) for b in levels)))


def report(lin, size=None):
    """One line about what encode_levels makes of the source: sizes, the brightest value in and out, the error."""
    levels = mip_levels(lin, size)
    worst, total = 0.0, 0
    for level in levels:
        img = at_least_4x4(level)
        data = encode(img)
        total += len(data)
        back = decode(data, img.shape[1], img.shape[0])
        lit = img.max(-1) > 0.02
        if lit.any():
            rel = np.abs(back - img).max(-1)[lit] / img.max(-1)[lit]
            worst = max(worst, float(np.percentile(rel, 99)))
    top = levels[0]
    back = decode(encode(at_least_4x4(top)), *at_least_4x4(top).shape[1::-1])
    return ("%d levels from %dx%d, %d bytes; brightest value %.3f (decoded back %.3f), %d texels above 1.0; "
            "99th percentile of the error on lit texels, worst level: %.1f %%" % (
                len(levels), top.shape[1], top.shape[0], total, float(top.max()), float(back.max()),
                int((top.max(-1) > 1.0).sum()), 100 * worst))


def main(argv):
    if not argv or argv[0].startswith("--"):
        raise SystemExit("usage: emissive_bc6h.py <emissive_linear.npy> [--size <side of the first level>]")
    size = int(argv[argv.index("--size") + 1]) if "--size" in argv else None
    print(report(load_linear(argv[0]), size))


if __name__ == "__main__":
    main(sys.argv[1:])
