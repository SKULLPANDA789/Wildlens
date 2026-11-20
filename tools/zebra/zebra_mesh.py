"""Builds the plains zebra's body from the museum photograph (Auckland Museum LM392, CC BY 2.0).

The side-on silhouette is split into a torso zone (back, neck, head, ears, mane, tail) and the legs. Each zone is inflated into a rounded
solid (a Poisson "inflation": thickness grows with the square root of the distance into the shape, scaled so that thin parts come out
roughly round and the barrel about 0.7 as wide as it is deep). The legs are built once per pair and placed left and right of the
midline, so that the two legs of a pair can move independently. The photograph itself is the texture, projected from the side.
Everything is deterministic. Units: metres, Y up, the animal faces +Z, +X is its left side, the hooves stand on y = 0.
"""
import os
import numpy as np
from common import WORK, MASK
from scipy import ndimage as ndi
from scipy import sparse
from scipy.sparse.linalg import spsolve

# ---- photograph geometry (preview pixels: the 3840 x 2560 photograph at 960 x 640) ----------------------------------------------
PX_FULL = 4.0                 # full-resolution pixels per preview pixel
GROUND_Y = 578.75             # y of the hoof soles
SCALE = 0.00326               # metres per preview pixel (withers about 1.32 m)
Z0_X = 540.0                  # the preview x that becomes z = 0


def to_model(xp, yp):
    """preview pixel -> model (z, y)"""
    return (Z0_X - xp) * SCALE, (GROUND_Y - yp) * SCALE


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


# ---- zones --------------------------------------------------------------------------------------------------------------------
def polyline_y(points, xs):
    px = np.array([p[0] for p in points], float)
    py = np.array([p[1] for p in points], float)
    return np.interp(xs, px, py)


# the belly-ish cut between the torso and the legs, in preview pixels
CUT_FRONT = [(300, 352), (345, 354), (385, 362), (430, 372)]
CUT_HIND = [(600, 350), (650, 348), (700, 372), (770, 402)]
CUT_MID = [(430, 372), (520, 378), (600, 350)]
LEG_OVERLAP_UP = 42           # preview pixels the leg zone reaches up into the torso (about 14 cm)
TORSO_OVERLAP_DOWN = 10       # preview pixels the torso zone reaches below the cut
# the near front leg's rear edge (preview x for a preview y): everything to its right is the far leg and is dropped
FRONT_REAR_EDGE = [(340, 392), (380, 395), (430, 389), (470, 394), (500, 397), (520, 394), (560, 392), (590, 392)]
HIND_LIMIT_X = [(300, 752), (495, 752), (500, 764), (590, 766)]   # the tail hangs over the rear edge above y = 495
TAIL_X0, TAIL_Y0, TAIL_Y1 = 752, 222, 492


def build_zones(mask_full):
    """mask_full: bool (2560, 3840). Returns zone masks at preview resolution (640, 960) x oversample."""
    H, W = mask_full.shape
    # work at 2 x preview (1920 x 1280)
    f = 2
    m = ndi.zoom(mask_full.astype(np.float32), 1.0 / (PX_FULL / f), order=1) > .5
    h, w = m.shape
    ys, xs = np.mgrid[0:h, 0:w]
    xp = xs / f
    yp = ys / f
    cut = np.full(w, 1e9)
    X = np.arange(w) / f
    for pts in (CUT_FRONT, CUT_MID, CUT_HIND):
        sel = (X >= pts[0][0]) & (X <= pts[-1][0])
        cut[sel] = polyline_y(pts, X[sel])
    cut[X < CUT_FRONT[0][0]] = CUT_FRONT[0][1]
    cut[X > CUT_HIND[-1][0]] = CUT_HIND[-1][1]
    cutg = cut[None, :]
    below_leg = yp > cutg - LEG_OVERLAP_UP
    rear_front = np.interp(yp, [p[0] for p in FRONT_REAR_EDGE], [p[1] for p in FRONT_REAR_EDGE])
    # the front legs: left of the hind-leg area, below the cut, left of the near leg's rear edge
    front = m & below_leg & (xp < 470) & (xp < rear_front) & (yp > 300)
    # the hind legs: right of the middle, below the cut, left of the limit (the tail strip excluded)
    lim = np.interp(yp, [380, 494, 496, 600], [752, 752, 764, 766])
    hind = m & below_leg & (xp > 600) & (xp < lim) & (yp > 330)
    tail = m & (xp >= TAIL_X0) & (yp > TAIL_Y0) & (yp < TAIL_Y1)
    legs_any = front | hind
    torso = m & ~(m & (yp > cutg + TORSO_OVERLAP_DOWN)) & ~(m & (xp > 600) & (yp > cutg + TORSO_OVERLAP_DOWN))
    torso |= tail
    # whatever is below the cut and is neither front nor hind leg (the far legs) is dropped
    def largest(z):
        lab, n = ndi.label(z)
        if n == 0:
            return z
        sizes = ndi.sum(z, lab, range(1, n + 1))
        return lab == (1 + int(np.argmax(sizes)))
    front = largest(ndi.binary_opening(front, iterations=1))
    hind = largest(ndi.binary_opening(hind, iterations=1))
    torso = largest(ndi.binary_opening(torso, iterations=1))
    return dict(full=m, torso=torso, front=front, hind=hind, f=f)


# ---- inflation ----------------------------------------------------------------------------------------------------------------
def inflate(zone, f, taper=None):
    """Half-thickness (metres) at every pixel of `zone` (bool, resolution f x preview)."""
    px_m = SCALE / f                              # metres per pixel
    idx = -np.ones(zone.shape, np.int64)
    ys, xs = np.nonzero(zone)
    idx[ys, xs] = np.arange(len(ys))
    n = len(ys)
    rows, cols, vals = [], [], []
    b = np.full(n, px_m * px_m)                   # laplacian(u) = -1  ->  (4u - sum neighbours) = px^2
    diag = np.full(n, 4.0)
    for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
        yy, xx = ys + dy, xs + dx
        ok = (yy >= 0) & (yy < zone.shape[0]) & (xx >= 0) & (xx < zone.shape[1])
        nb = np.where(ok, idx[np.clip(yy, 0, zone.shape[0] - 1), np.clip(xx, 0, zone.shape[1] - 1)], -1)
        inside = nb >= 0
        rows.append(np.arange(n)[inside]); cols.append(nb[inside]); vals.append(np.full(inside.sum(), -1.0))
    A = sparse.coo_matrix((np.concatenate(vals), (np.concatenate(rows), np.concatenate(cols))), shape=(n, n)).tocsr() + sparse.diags(diag)
    u = spsolve(A.tocsc(), b)
    U = np.zeros(zone.shape)
    U[ys, xs] = np.maximum(u, 0)
    dt = ndi.distance_transform_edt(zone) * px_m
    win = int(0.30 / px_m) * 2 + 1
    Rloc = ndi.maximum_filter(dt, size=win)
    k = 1.3 - 0.35 * smoothstep(0.03, 0.30, Rloc)
    Hh = k * np.sqrt(U)
    return Hh, dt


if __name__ == '__main__':
    import sys
    from PIL import Image
    mask = np.load(MASK)
    zones = build_zones(mask)
    f = zones['f']
    out = np.zeros(zones['full'].shape + (3,), np.uint8)
    out[zones['full']] = (60, 60, 60)
    out[zones['torso']] = (200, 120, 60)
    out[zones['front']] = (60, 200, 80)
    out[zones['hind']] = (70, 120, 220)
    both = zones['torso'] & (zones['front'] | zones['hind'])
    out[both] = (230, 230, 80)
    Image.fromarray(out).resize((960, 640)).save(os.path.join(WORK, 'zones.png'))
    print('zone pixel counts (2x preview):', {k: int(v.sum()) for k, v in zones.items() if k != 'f'})
    for name in ('torso', 'front', 'hind'):
        Hh, dt = inflate(zones[name], f)
        print(name, 'max half-thickness %.3f m, max inscribed radius %.3f m' % (Hh.max(), dt.max()))
        np.save(os.path.join(WORK, 'h_%s.npy' % name), Hh.astype(np.float32))
