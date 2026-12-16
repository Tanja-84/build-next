"""rr_pixel.py — рендер 4× → пиксель-арт в разрешении игры: усреднение 4×4, жёсткая альфа, общая палитра
набора (median cut, без дизеринга), тёмный контур по краю силуэта."""
import numpy as np
from PIL import Image


def down4(im, k=4):
    a = np.asarray(im.convert('RGBA')).astype(np.float64) / 255.0
    h, w = a.shape[0] // k, a.shape[1] // k
    a = a[:h * k, :w * k].reshape(h, k, w, k, 4)
    alpha = a[..., 3]
    rgb = (a[..., :3] * alpha[..., None]).sum((1, 3))
    asum = alpha.sum((1, 3))
    out = np.zeros((h, w, 4))
    ok = asum > 0
    out[ok, :3] = rgb[ok] / asum[ok, None]
    out[..., 3] = asum / (k * k)
    return out


def stylize(frames, colors=40, outline=0.45, alpha_cut=0.45, sharpen=0.6):
    """frames: [h×w×4 float] → [PIL RGBA] с общей палитрой"""
    opaque = [f[..., 3] >= alpha_cut for f in frames]
    # лёгкая резкость по яркости (детали не тонут при усреднении)
    rgbs = []
    for f in frames:
        rgb = f[..., :3]
        if sharpen > 0:
            pad = np.pad(rgb, ((1, 1), (1, 1), (0, 0)), mode='edge')
            blur = (pad[:-2, 1:-1] + pad[2:, 1:-1] + pad[1:-1, :-2] + pad[1:-1, 2:] + 4 * rgb) / 8
            rgb = np.clip(rgb + sharpen * (rgb - blur), 0, 1)
        rgbs.append(rgb)
    if not colors:          # без своей палитры: цвета переводит в палитру игры вызывающий (rr_tiles, Lab)
        out = []
        for rgb, op in zip(rgbs, opaque):
            a = rgb * 255.0
            pad = np.pad(op, 1, constant_values=False)
            edge = op & ~(pad[:-2, 1:-1] & pad[2:, 1:-1] & pad[1:-1, :-2] & pad[1:-1, 2:])
            a[edge] *= (1 - outline)
            rgba = np.zeros(op.shape + (4,), np.uint8)
            rgba[..., :3] = np.clip(a, 0, 255).astype(np.uint8)
            rgba[..., 3] = np.where(op, 255, 0)
            rgba[~op] = 0
            out.append(Image.fromarray(rgba, 'RGBA'))
        return out
    # общая палитра: все непрозрачные пиксели всех кадров
    pix = np.concatenate([r[o] for r, o in zip(rgbs, opaque)])
    sample = pix[:: max(1, len(pix) // 200000)]
    side = int(np.ceil(np.sqrt(len(sample))))
    buf = np.zeros((side * side, 3)); buf[:len(sample)] = sample; buf[len(sample):] = sample[0]
    pal_img = Image.fromarray((buf.reshape(side, side, 3) * 255).astype(np.uint8), 'RGB').quantize(colors=colors, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    out = []
    for rgb, op in zip(rgbs, opaque):
        img = Image.fromarray((rgb * 255).astype(np.uint8), 'RGB').quantize(palette=pal_img, dither=Image.Dither.NONE).convert('RGB')
        a = np.asarray(img).astype(np.float64)
        # контур: непрозрачный пиксель с прозрачным соседом (4-связность) — темнее
        pad = np.pad(op, 1, constant_values=False)
        edge = op & ~(pad[:-2, 1:-1] & pad[2:, 1:-1] & pad[1:-1, :-2] & pad[1:-1, 2:])
        a[edge] *= (1 - outline)
        rgba = np.zeros(op.shape + (4,), np.uint8)
        rgba[..., :3] = a.astype(np.uint8)
        rgba[..., 3] = np.where(op, 255, 0)
        rgba[~op] = 0
        out.append(Image.fromarray(rgba, 'RGBA'))
    return out
