"""Step 1: the museum photograph -> the cleaned photograph (display plinth removed) -> the silhouette mask.

Input : assets_src/animals/zebra/sources/LM392_side_3840.png  (Auckland Museum LM392, CC BY 2.0)
Output: WORK/LM392_clean.png, WORK/mask_clean.npy
"""
import numpy as np
from PIL import Image
from scipy import ndimage as ndi
from common import SOURCE_PHOTO, CLEAN_PHOTO, MASK


def clean_photo():
    a = np.asarray(Image.open(SOURCE_PHOTO).convert('RGB')).astype(np.float32)
    h, w, _ = a.shape
    S = w / 960.0                       # photograph pixels per preview pixel
    out = a.copy()
    bg = np.array([250, 250, 250], np.float32)
    y0 = int(0.905 * h)                 # below the hoof soles
    out[y0:, :] = bg
    band_top = int(0.845 * h)           # the plinth: everything below its top edge except the two hoof columns
    keep = np.zeros(w, bool)
    for x0, x1 in ((330, 450), (690, 790)):
        keep[int(x0 * S):int(x1 * S)] = True
    for x in range(w):
        if not keep[x]:
            out[band_top:y0, x] = bg
    mx, mn = out.max(axis=2), out.min(axis=2)
    sat = (mx - mn) / np.maximum(mx, 1)
    lum = out.mean(axis=2)
    yy = np.arange(h)[:, None]
    disc = (sat < 0.16) & (lum < 160) & (yy > int(0.885 * h)) & keep[None, :]   # the grey discs the hooves stand on
    out[disc] = bg
    Image.fromarray(out.astype(np.uint8)).save(CLEAN_PHOTO)
    return out


def silhouette(a):
    h, w, _ = a.shape
    R, G, B = a[..., 0], a[..., 1], a[..., 2]
    lum = a.mean(axis=2)
    bgmask = (np.abs(R - G) < 6) & (np.abs(G - B) < 7) & (lum > 205)
    fg = ~bgmask
    fg &= ~((np.abs(R - 250) < 2) & (np.abs(G - 250) < 2) & (np.abs(B - 250) < 2))
    fg = ndi.binary_opening(fg, iterations=2)
    fg = ndi.binary_closing(fg, structure=np.ones((3, 3)), iterations=14)
    fg = ndi.binary_fill_holes(fg)
    lab, n = ndi.label(fg)
    mask = lab == (1 + int(np.argmax(ndi.sum(fg, lab, range(1, n + 1)))))
    mask = ndi.binary_opening(mask, iterations=3)
    # trim what is left of the plinth under the hooves
    mx, mn = a.max(axis=2), a.min(axis=2)
    sat = (mx - mn) / np.maximum(mx, 1)
    trim = (sat < 0.20) & (a.mean(axis=2) < 200) & (np.arange(h)[:, None] > int(0.86 * h))
    m2 = mask & ~trim
    m2[int(0.905 * h):, :] = False
    m2 = ndi.binary_opening(m2, iterations=2)
    lab, n = ndi.label(m2)
    return lab == (1 + int(np.argmax(ndi.sum(m2, lab, range(1, n + 1)))))


if __name__ == '__main__':
    a = clean_photo()
    m = silhouette(np.asarray(Image.open(CLEAN_PHOTO).convert('RGB')).astype(np.float32))
    np.save(MASK, m)
    print('silhouette', int(m.sum()), 'pixels')
