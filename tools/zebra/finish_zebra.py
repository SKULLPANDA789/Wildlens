"""Stage 3: crest clip and ears, skin weights, the retouched texture, and the files the cooker reads.

Writes, into OUT:  Zebra_body.bin (mesh with skin weights), Zebra_rig.txt (the skeleton), Zebra_base.png, Zebra_normal.png, Zebra_orm.png
"""
import os, struct, sys
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as ndi
import zebra_mesh as zm
import build_mesh as bm

from common import OUT, WORK, MASK, CLEAN_PHOTO as PHOTO

os.makedirs(OUT, exist_ok=True)

CREST = [(150, 100), (180, 90), (200, 82), (215, 70), (235, 58), (255, 66), (280, 80), (305, 96), (330, 118), (355, 147), (380, 170), (396, 178)]
EAR_POLY = [(183, 50), (190, 38), (205, 45), (222, 58), (232, 70), (226, 78), (210, 76), (195, 66)]
EAR_OFFSET = 0.075

# ---- the skeleton (preview pixel landmarks -> metres) ------------------------------------------------------------------------
LAND = {  # name: (parent, preview x, preview y, lateral offset (m))
    'Hips': (None, 680, 232, 0), 'Spine': ('Hips', 540, 240, 0), 'Chest': ('Spine', 395, 235, 0),
    'Neck1': ('Chest', 335, 230, 0), 'Neck2': ('Neck1', 285, 150, 0), 'Head': ('Neck2', 235, 85, 0),
    'Ear.L': ('Head', 215, 62, EAR_OFFSET), 'Ear.R': ('Head', 215, 62, -EAR_OFFSET),
    'UpperArm.L': ('Chest', 360, 272, .145), 'Forearm.L': ('UpperArm.L', 366, 455, .145), 'Paw.L': ('Forearm.L', 376, 535, .145),
    'UpperArm.R': ('Chest', 360, 272, -.145), 'Forearm.R': ('UpperArm.R', 366, 455, -.145), 'Paw.R': ('Forearm.R', 376, 535, -.145),
    'Tail1': ('Hips', 760, 235, 0), 'Tail2': ('Tail1', 765, 330, 0), 'Tail3': ('Tail2', 770, 420, 0),
    'Thigh.L': ('Hips', 700, 270, .175), 'Shin.L': ('Thigh.L', 742, 470, .175), 'Foot.L': ('Shin.L', 748, 535, .175),
    'Thigh.R': ('Hips', 700, 270, -.175), 'Shin.R': ('Thigh.R', 742, 470, -.175), 'Foot.R': ('Shin.R', 748, 535, -.175),
}
BONES = list(LAND.keys())
BIDX = {n: i for i, n in enumerate(BONES)}


def bone_pos(n):
    _, xp, yp, lat = LAND[n]
    z, y = zm.to_model(xp, yp)
    return np.array([lat, y, z], float)


def seg_dist(P, a, b):
    ab = b - a
    t = np.clip(((P - a) @ ab) / (ab @ ab), 0, 1)
    return np.linalg.norm(P - (a + t[:, None] * ab), axis=1)


def sm(a, b, x):  # smoothstep from 0 at a to 1 at b (either order)
    return zm.smoothstep(a, b, x)


def top4(W):
    """W: (N, nbones) non-negative -> joints (N,4) uint8, weights (N,4) uint8 summing to 255"""
    idx = np.argsort(-W, axis=1)[:, :4]
    w = np.take_along_axis(W, idx, 1)
    w = w / np.maximum(w.sum(1, keepdims=True), 1e-9)
    q = np.floor(w * 255).astype(np.int32)
    q[:, 0] += 255 - q.sum(1)
    return idx.astype(np.uint8), q.clip(0, 255).astype(np.uint8)


def skin_weights(P, grp, names):
    N = len(P)
    W = np.zeros((N, len(BONES)), np.float64)
    bp = {n: bone_pos(n) for n in BONES}
    tip_tail = np.array([0, zm.to_model(770, 475)[1], zm.to_model(770, 475)[0]])
    nose = np.array([0, zm.to_model(113, 190)[1], zm.to_model(113, 190)[0]])
    torso_segs = {'Hips': (bp['Hips'], bp['Spine']), 'Spine': (bp['Spine'], bp['Chest']), 'Chest': (bp['Chest'], bp['Neck1']),
                  'Neck1': (bp['Neck1'], bp['Neck2']), 'Neck2': (bp['Neck2'], bp['Head']), 'Head': (bp['Head'], nose),
                  'Tail1': (bp['Tail1'], bp['Tail2']), 'Tail2': (bp['Tail2'], bp['Tail3']), 'Tail3': (bp['Tail3'], tip_tail)}
    for gi, gname in enumerate(names):
        sel = np.nonzero(grp == gi)[0]
        Q = P[sel]
        if gname == 'torso':
            D = np.stack([seg_dist(Q, *torso_segs[k]) for k in torso_segs], 1)
            keys = list(torso_segs.keys())
            w = np.exp(-(D - D.min(1, keepdims=True)) / 0.045)
            for j, k in enumerate(keys):
                W[sel, BIDX[k]] = w[:, j]
        elif gname.startswith('ear'):
            bone = 'Ear.L' if gname.endswith('L') else 'Ear.R'
            d_root = np.linalg.norm(Q - bp[bone], axis=1)
            we = sm(0.0, 0.05, d_root)
            W[sel, BIDX[bone]] = we + 1e-6
            W[sel, BIDX['Head']] = 1 - we + 1e-6
        else:
            front = gname.startswith('front')
            left = gname.endswith('L')
            s = 'L' if left else 'R'
            up, lo, ft = ('UpperArm.' + s, 'Forearm.' + s, 'Paw.' + s) if front else ('Thigh.' + s, 'Shin.' + s, 'Foot.' + s)
            body = 'Chest' if front else 'Hips'
            yk, yp = bp[lo][1], bp[ft][1]
            y = Q[:, 1]
            d = 0.05
            w_ft = sm(yp + d, yp - d, y)
            w_up = sm(yk - d, yk + d, y)
            w_lo = np.clip(1 - w_ft - w_up, 0, 1)
            y_top = y.max()
            wb = sm(y_top - .22, y_top - .02, y)
            W[sel, BIDX[ft]] = w_ft * (1 - wb)
            W[sel, BIDX[lo]] = w_lo * (1 - wb)
            W[sel, BIDX[up]] = w_up * (1 - wb)
            W[sel, BIDX[body]] = wb + 1e-6
    return top4(W)


def make_zones():
    mask = np.load(MASK)
    zones = zm.build_zones(mask)
    f = zones['f']
    h, w = zones['full'].shape
    ys, xs = np.mgrid[0:h, 0:w]
    xp, yp = xs / f, ys / f
    crest_y = np.interp(xp, [p[0] for p in CREST], [p[1] for p in CREST])
    above = (xp >= CREST[0][0]) & (xp <= CREST[-1][0]) & (yp < crest_y)
    img = Image.new('L', (w, h), 0)
    ImageDraw.Draw(img).polygon([(x * f, y * f) for x, y in EAR_POLY], fill=255)
    ear = (np.asarray(img) > 0) & zones['full']
    ear = ndi.binary_opening(ear, iterations=1)
    torso = zones['torso'] & ~above
    lab, n = ndi.label(torso)
    torso = lab == (1 + int(np.argmax(ndi.sum(torso, lab, range(1, n + 1)))))
    torso &= ~ear
    zones['torso'] = ndi.binary_opening(torso, iterations=1)
    zones['ear'] = ear
    zones['crest_removed'] = above & zones['full']
    return zones


def build_parts(zones):
    f = zones['f']
    parts = {}
    for name in ('torso', 'front', 'hind', 'ear'):
        Hh, _ = zm.inflate(zones[name], f)
        if name == 'torso':
            parts['torso'] = bm.grid_mesh(zones['torso'], Hh, f, bm.STRIDE, 0.0)
        elif name == 'ear':
            for sgn, sn in ((1, 'L'), (-1, 'R')):
                parts['ear' + sn] = bm.grid_mesh(zones['ear'], Hh, f, 2, sgn * EAR_OFFSET)
        else:
            for sgn, sn in ((1, 'L'), (-1, 'R')):
                parts[name + sn] = bm.grid_mesh(zones[name], Hh, f, bm.STRIDE, sgn * bm.LEG_OFFSET[name])
    return parts


def retouch_photo():
    """The photograph cropped, the label and the tape removed from the front leg, the outside filled with the nearest body colour."""
    import cv2
    S = 4
    img = np.asarray(Image.open(PHOTO).convert('RGB')).copy()
    inp = np.zeros(img.shape[:2], np.uint8)
    for (x0, y0, x1, y1) in ((357, 498, 402, 528), (364, 533, 396, 578)):
        inp[int(y0 * S):int(y1 * S), int(x0 * S):int(x1 * S)] = 255
    inp = cv2.dilate(inp, np.ones((9, 9), np.uint8))
    img = cv2.inpaint(img, inp, 9, cv2.INPAINT_TELEA)
    m = np.load(MASK)
    cx0, cy0, cx1, cy1 = [int(c * S) for c in bm.CROP]
    crop = img[cy0:cy1, cx0:cx1].astype(np.float32)
    mc = m[cy0:cy1, cx0:cx1]
    # fill the outside with the nearest inside colour (no white fringes when the texture is filtered), softly
    idx = ndi.distance_transform_edt(~mc, return_distances=False, return_indices=True)
    filled = crop[idx[0], idx[1]]
    # a gentle de-lighting: divide out the very low-frequency luminance (studio shading) a little, inside the animal only
    lum = filled.mean(2)
    wgt = ndi.gaussian_filter(mc.astype(np.float32), 120)
    low = ndi.gaussian_filter(lum * mc, 120) / np.maximum(wgt, 1e-3)
    gain = (low.mean() / np.maximum(low, 20.0)) ** 0.45
    out = np.clip(filled * gain[..., None], 0, 255).astype(np.uint8)
    return Image.fromarray(out)


def write_files(P, N, UV, T, grp, names):
    joints, weights = skin_weights(P, grp, names)
    with open(os.path.join(OUT, 'Zebra_body.bin'), 'wb') as f:
        f.write(b'ZEBM')
        f.write(struct.pack('<III', len(P), len(T), 1))
        f.write(P.astype('<f4').tobytes()); f.write(N.astype('<f4').tobytes()); f.write(UV.astype('<f4').tobytes())
        f.write(joints.tobytes()); f.write(weights.tobytes()); f.write(T.astype('<u4').tobytes())
    with open(os.path.join(OUT, 'Zebra_rig.txt'), 'w') as f:
        f.write('# bone <name> <parent|-> x y z   (metres, Y up, +Z forward, +X left; hooves on y = 0). Generated by tools/zebra/finish_zebra.py\n')
        for n in BONES:
            p = bone_pos(n)
            f.write('bone %s %s %.5f %.5f %.5f\n' % (n, LAND[n][0] or '-', p[0], p[1], p[2]))
    print('wrote', os.path.join(OUT, 'Zebra_body.bin'), len(P), 'vertices', len(T), 'triangles')


def textures():
    base = retouch_photo().resize((2048, 2048), Image.LANCZOS)
    base.save(os.path.join(OUT, 'Zebra_base.png'))
    rng = np.random.default_rng(7)
    h = ndi.gaussian_filter(rng.standard_normal((1024, 1024)), 1.2) * .6 + ndi.gaussian_filter(rng.standard_normal((1024, 1024)), 4) * 1.5
    gy, gx = np.gradient(h)
    n = np.stack([-gx * 0.9, -gy * 0.9, np.ones_like(h)], 2)
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    Image.fromarray(((n * .5 + .5) * 255).astype(np.uint8)).save(os.path.join(OUT, 'Zebra_normal.png'))
    orm = np.zeros((512, 512, 3), np.uint8); orm[..., 0] = 255; orm[..., 1] = 224; orm[..., 2] = 0
    Image.fromarray(orm).save(os.path.join(OUT, 'Zebra_orm.png'))


if __name__ == '__main__':
    zones = make_zones()
    parts = build_parts(zones)
    P, UV, T, side, xp, yp, grp, names = bm.merge(parts)
    Nn = bm.vertex_normals(P, T)
    print({k: len(v[0]) for k, v in parts.items()}, 'total', len(P), len(T))
    write_files(P, Nn, UV, T, grp, names)
    textures()
    tex = np.asarray(Image.open(os.path.join(OUT, 'Zebra_base.png')).convert('RGB'))
    bm.splat_preview(P, Nn, UV, tex, [(0, 0.05), (np.radians(35), .15), (np.radians(75), .1), (np.radians(180), .05)], os.path.join(OUT, 'preview_final.png'))
    # weight map preview: colour by dominant bone
    j, w = skin_weights(P, grp, names)
    pal = np.random.default_rng(3).uniform(.15, 1, (len(BONES), 3))
    wcol = pal[j[:, 0]].reshape(-1, 3)
    bm.splat_preview(P, Nn, np.zeros_like(UV), (wcol.reshape(-1, 1, 3) * 255).astype(np.uint8)[:1].repeat(1, 0), [(0, 0)], os.path.join(OUT, 'dummy.png')) if False else None
    print('done')
