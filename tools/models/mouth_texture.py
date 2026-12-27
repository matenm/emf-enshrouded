"""The picture of the inside of a mouth (mouth.py's square), painted by rule: dark lips, gums, a ridged palate, throat,
tongue and teeth.

  python tools/models/mouth_texture.py <out_dir> [--size=256]      albedo_mip00.png and every level below
  python tools/models/mouth_texture.py <out_dir> --into=<dir> --at=x,y,size   the maps of <dir> with it painted into
                                                                   that square (shares of the picture), every level"""
import glob
import os
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mouth import LOWER, TEETH, THROAT, TONGUE, UPPER, smooth  # noqa: E402

LIP, GUM, DEEP, PALATE = (30, 23, 23), (134, 78, 76), (66, 32, 33), (141, 86, 80)
RIDGE, FLOOR, TONGUE_TOP, THROAT_END = (104, 57, 54), (92, 46, 45), (158, 86, 83), (9, 5, 5)
IVORY, ROOT = (226, 218, 199), (171, 146, 115)


def noise(h, w, cells, rng):
    """soft noise in -1..1"""
    g = rng.uniform(-1, 1, (cells + 2, cells + 2))
    y, x = np.meshgrid(np.linspace(0, cells, h, endpoint=False), np.linspace(0, cells, w, endpoint=False), indexing="ij")
    i, j = y.astype(int), x.astype(int)
    a, b = smooth(y - i), smooth(x - j)
    return (g[i, j] * (1 - a) + g[i + 1, j] * a) * (1 - b) + (g[i, j + 1] * (1 - a) + g[i + 1, j + 1] * a) * b


def blend(v, stops):
    """colours along v: [(v, colour), ...]"""
    at = [s[0] for s in stops]
    return np.stack([np.interp(v, at, [s[1][k] for s in stops]) for k in range(3)], -1)


def paint(size=256):
    n = size * 2
    rng = np.random.default_rng(7)
    im = np.zeros((n, n, 3))
    spots = noise(n, n, 26, rng) * .6 + noise(n, n, 60, rng) * .4

    def area(a):
        x, y, w, h = (int(round(q * n)) for q in a)
        v, u = np.meshgrid((np.arange(h) + .5) / h, (np.arange(w) + .5) / w, indexing="ij")
        return (slice(y, y + h), slice(x, x + w)), u, v
    for a, last in ((UPPER, PALATE), (LOWER, FLOOR)):
        at, u, v = area(a)
        c = blend(v + spots[at] * .025, [(0, LIP), (.20, LIP), (.29, DEEP), (.38, GUM), (.60, GUM), (.72, last), (1, last)])
        if a is UPPER:
            r = (.5 + .5 * np.cos(u * 2 * np.pi * 17)) ** 2 * smooth((v - .60) / .12) * smooth((1.02 - v) / .10)
            c = c * (1 - r[..., None] * .8) + np.array(RIDGE) * r[..., None] * .8
        gap = np.minimum(u, 1 - u)
        c *= (1 - .6 * smooth((.24 - gap) / .24) * smooth((v - .3) / .2))[..., None]        # darker toward the throat
        k = smooth((.15 - gap) / .08)[..., None]                                            # and the cheek at the corner
        c = c * (1 - k) + np.array((46, 28, 28)) * k
        im[at] = c
    at, u, v = area(THROAT)
    im[at] = blend(v, [(0, (46, 25, 25)), (.45, (24, 12, 12)), (1, THROAT_END)])
    at, u, v = area(TONGUE)
    top = np.clip(1 - np.abs(v - .30) / .42, 0, 1)
    c = blend(u, [(0, (88, 42, 41)), (.35, TONGUE_TOP), (1, (172, 98, 93))])
    c *= (1 - .30 * np.exp(-((v - .40) / .035) ** 2) * smooth((1 - u) / .2))[..., None]
    c *= (.72 + .28 * smooth(top * 1.6))[..., None] * (1 + .10 * noise(*u.shape, 48, rng))[..., None]
    im[at] = c
    at, u, v = area(TEETH)
    c = blend(v + noise(*u.shape, 9, rng) * .05, [(0, GUM), (.20, ROOT), (.38, (208, 195, 168)), (.62, IVORY), (1, (236, 231, 217))])
    im[at] = c * (1 + .05 * noise(*u.shape, 20, rng))[..., None]
    for a in (UPPER, LOWER, TONGUE):
        at, u, v = area(a)
        im[at] *= (1 + .09 * spots[at])[..., None]
    im = np.clip(im, 0, 255)
    return im.reshape(size, 2, size, 2, 3).mean((1, 3))


def levels(im):
    out = [im]
    while out[-1].shape[0] > 1:
        s = out[-1].shape[0] // 2
        out.append(((out[-1].reshape(s, 2, s, 2, -1) / 255.) ** 2.2).mean((1, 3)) ** (1 / 2.2) * 255)
    return out


def save(im, path):
    Image.fromarray(np.clip(np.round(im), 0, 255).astype(np.uint8)).save(path)


def into(src, out, x, y, s):
    """every map of src with the mouth in a square of it: flat in the normal map, wet and no metal in the material map"""
    for path in sorted(glob.glob(os.path.join(src, "*_mip*.png"))):
        name = os.path.basename(path)
        with Image.open(path) as p:
            im = np.array(p.convert("RGBA") if p.mode == "RGBA" else p.convert("RGB"), float)
        n = im.shape[0]
        a, b, w = int(round(x * n)), int(round(y * n)), max(1, int(round(s * n)))
        if s * n < 1:
            save(im, os.path.join(out, name))
            continue
        if name.startswith("albedo"):
            q = np.array(Image.fromarray(paint(256).astype(np.uint8)).resize((w, w), Image.BOX), float)
        elif name.startswith("normal"):
            q = np.tile(np.array([128., 128., 255.]), (w, w, 1))
        elif name.startswith("material"):
            q = np.tile(np.array([255., 115., 0.]), (w, w, 1))
        else:
            q = np.zeros((w, w, 3))
        im[b:b + w, a:a + w, :3] = q
        im[b:b + w, a:a + w, 3:] = 255      # what no armour used is see-through
        save(im, os.path.join(out, name))


def main(argv):
    out = [a for a in argv if not a.startswith("--")][0]
    opt = {a.split("=")[0]: a.split("=")[1] for a in argv if a.startswith("--")}
    os.makedirs(out, exist_ok=True)
    if "--into" in opt:
        into(opt["--into"], out, *(float(v) for v in opt["--at"].split(",")))
        return
    for k, im in enumerate(levels(paint(int(opt.get("--size", 256))))):
        save(im, os.path.join(out, "albedo_mip%02d.png" % k))


if __name__ == "__main__":
    main(sys.argv[1:])
