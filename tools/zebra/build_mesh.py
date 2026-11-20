"""Stage 2: triangle meshes for the zones (front and back surfaces plus a rim), the legs placed left and right, UVs into the photograph."""
import os
import numpy as np
from common import WORK, MASK, CLEAN_PHOTO
from PIL import Image
from scipy import ndimage as ndi
import zebra_mesh as zm

CROP = (100.0, 20.0, 790.0, 585.0)    # preview-pixel box of the photograph used as the texture: x0, y0, x1, y1
STRIDE = 3                            # grid step in 2x-preview pixels (about 4.9 mm)
LEG_OFFSET = {'front': 0.145, 'hind': 0.175}   # lateral position of the leg centre lines (m)


def grid_mesh(zone, Hh, f, stride, x_offset=0.0):
    """Returns positions (N,3), uvs (N,2), triangles (M,3) of the closed solid made from `zone` and its thickness map."""
    ys, xs = np.nonzero(zone[::stride, ::stride])
    gy, gx = ys * stride, xs * stride
    idx = -np.ones(((zone.shape[0] + stride - 1) // stride, (zone.shape[1] + stride - 1) // stride), np.int64)
    idx[ys, xs] = np.arange(len(ys))
    xp, yp = gx / f, gy / f
    z, y = zm.to_model(xp, yp)
    h = Hh[gy, gx]
    # front-surface triangles from the grid cells
    tris = []
    I00 = idx[:-1, :-1]; I10 = idx[:-1, 1:]; I01 = idx[1:, :-1]; I11 = idx[1:, 1:]
    full = (I00 >= 0) & (I10 >= 0) & (I01 >= 0) & (I11 >= 0)
    tris.append(np.stack([I00[full], I10[full], I01[full]], 1)); tris.append(np.stack([I10[full], I11[full], I01[full]], 1))
    for (a, b, c, d, name) in ((I00, I10, I01, I11, 'tl'),):
        pass
    # cells with exactly three corners
    corners = [I00, I10, I01, I11]
    present = sum((c >= 0).astype(int) for c in corners)
    three = present == 3
    for missing in range(4):
        sel = three & (corners[missing] < 0)
        order = [k for k in range(4) if k != missing]
        # keep the same rotational order (tl, tr, br, bl) = (0, 1, 3, 2)
        ring = [0, 1, 3, 2]
        ring = [k for k in ring if k != missing]
        tris.append(np.stack([corners[ring[0]][sel], corners[ring[1]][sel], corners[ring[2]][sel]], 1))
    T = np.concatenate(tris, 0)
    n = len(ys)
    # orientation: the front surface must face +X; positions: x = +h, y, z. Decide by one triangle's normal.
    P_front = np.stack([h + x_offset, y, z], 1)
    P_back = np.stack([-h + x_offset, y, z], 1)
    a, b, c = P_front[T[:, 0]], P_front[T[:, 1]], P_front[T[:, 2]]
    nrm = np.cross(b - a, c - a)
    if np.median(nrm[:, 0]) < 0:
        T = T[:, [0, 2, 1]]
    Tb = T[:, [0, 2, 1]] + n                       # back surface: the same triangles, reversed, on the back vertices
    # rim: boundary edges of the front surface
    e = np.concatenate([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]], 0)
    key = np.sort(e, 1)
    _, inv, cnt = np.unique(key[:, 0] * (n + 1) + key[:, 1], return_inverse=True, return_counts=True)
    boundary = e[cnt[inv] == 1]
    af, bf = boundary[:, 0], boundary[:, 1]
    rim = np.concatenate([np.stack([bf, af, af + n], 1), np.stack([bf, af + n, bf + n], 1)], 0)
    P = np.concatenate([P_front, P_back], 0)
    u = (np.concatenate([xp, xp]) - CROP[0]) / (CROP[2] - CROP[0])
    v = (np.concatenate([yp, yp]) - CROP[1]) / (CROP[3] - CROP[1])
    # a vertex's side tag: +1 front, -1 back
    side = np.concatenate([np.ones(n), -np.ones(n)])
    return P.astype(np.float32), np.stack([u, v], 1).astype(np.float32), np.concatenate([T, Tb, rim], 0).astype(np.int64), side.astype(np.float32), np.concatenate([xp, xp]), np.concatenate([yp, yp])


def vertex_normals(P, T):
    a, b, c = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]
    fn = np.cross(b - a, c - a)
    N = np.zeros_like(P)
    for k in range(3):
        np.add.at(N, T[:, k], fn)
    l = np.linalg.norm(N, axis=1, keepdims=True)
    return (N / np.maximum(l, 1e-12)).astype(np.float32)


def build_all(zones):
    f = zones['f']
    parts = {}
    for name in ('torso', 'front', 'hind'):
        Hh = np.load(os.path.join(WORK, 'h_%s.npy' % name))
        if name == 'torso':
            parts['torso'] = grid_mesh(zones['torso'], Hh, f, STRIDE, 0.0)
        else:
            for sgn, side_name in ((1, 'L'), (-1, 'R')):
                parts[name + side_name] = grid_mesh(zones[name], Hh, f, STRIDE, sgn * LEG_OFFSET[name])
    return parts


def merge(parts):
    Ps, Us, Ts, Ss, Xs, Ys, Gs = [], [], [], [], [], [], []
    base = 0
    names = list(parts.keys())
    for gi, name in enumerate(names):
        P, UV, T, side, xp, yp = parts[name]
        Ps.append(P); Us.append(UV); Ts.append(T + base); Ss.append(side); Xs.append(xp); Ys.append(yp)
        Gs.append(np.full(len(P), gi, np.int32))
        base += len(P)
    return (np.concatenate(Ps), np.concatenate(Us), np.concatenate(Ts), np.concatenate(Ss), np.concatenate(Xs), np.concatenate(Ys), np.concatenate(Gs), names)


def splat_preview(P, N, UV, tex, views, path, size=(900, 620)):
    """Point-splat preview from several directions; colour from the texture, a little Lambert shading."""
    from PIL import Image
    th, tw = tex.shape[:2]
    ui = np.clip((UV[:, 0] * (tw - 1)).astype(int), 0, tw - 1); vi = np.clip((UV[:, 1] * (th - 1)).astype(int), 0, th - 1)
    col = tex[vi, ui, :3].astype(np.float32) / 255.0
    tiles = []
    for (az, el) in views:
        ca, sa, ce, se = np.cos(az), np.sin(az), np.cos(el), np.sin(el)
        # camera looking at the body centre from azimuth az (0 = from +X, the left side), elevation el
        cam = np.array([ca * ce, se, sa * ce])
        right = np.cross(np.array([0, 1, 0]), cam); right /= np.linalg.norm(right)
        up = np.cross(cam, right)
        c0 = np.array([0, .75, 0.3])
        Q = P - c0
        x = Q @ right; y = Q @ up; d = Q @ cam
        scale = size[1] / 2.1
        sx = (size[0] / 2 + x * scale).astype(int); sy = (size[1] / 2 - y * scale).astype(int)
        light = np.array([.5, .8, .3]); light /= np.linalg.norm(light)
        shade = .35 + .65 * np.clip(N @ light, 0, 1)
        facing = (N @ cam) > -.2
        img = np.full((size[1], size[0], 3), 0.12, np.float32)
        zbuf = np.full((size[1], size[0]), -1e9, np.float32)
        order = np.argsort(d)       # far first, near last
        for dx in (0, 1):
            for dy in (0, 1):
                xx = np.clip(sx[order] + dx, 0, size[0] - 1); yy = np.clip(sy[order] + dy, 0, size[1] - 1)
                sel = facing[order]
                img[yy[sel], xx[sel]] = (col[order][sel] * shade[order][sel][:, None])
        tiles.append(img)
    out = np.concatenate(tiles, 1)
    Image.fromarray((np.clip(out, 0, 1) * 255).astype(np.uint8)).save(path)


if __name__ == '__main__':
    mask = np.load(MASK)
    zones = zm.build_zones(mask)
    parts = build_all(zones)
    for k, v in parts.items():
        print(k, 'verts', len(v[0]), 'tris', len(v[2]))
    P, UV, T, side, xp, yp, grp, names = merge(parts)
    N = vertex_normals(P, T)
    print('total verts', len(P), 'tris', len(T), 'bounds', P.min(0), P.max(0))
    tex = np.asarray(Image.open(CLEAN_PHOTO).convert('RGB'))
    S = 4
    cx0, cy0, cx1, cy1 = [int(c * S) for c in CROP]
    crop = tex[cy0:cy1, cx0:cx1]
    np.savez(os.path.join(WORK, 'mesh_stage2.npz'), P=P, N=N, UV=UV, T=T, side=side, xp=xp, yp=yp, grp=grp, names=np.array(names))
    splat_preview(P, N, UV, crop, [(0, 0.05), (np.radians(40), .15), (np.radians(110), .1), (np.radians(180), .05)], os.path.join(WORK, 'preview_views.png'))
    print('preview written')
