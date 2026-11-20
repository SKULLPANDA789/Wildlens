"""Builds the reserve's runtime data from real observations of Glen Affric, Scotland.

Inputs (assets_src/realworld, see tools/fetch_assets.ps1 and assets/manifest.csv):
  Copernicus GLO-30 DEM tiles:  real terrain geometry.
  Sentinel-2 L2A true-colour image, 18 Sep 2024: land-cover colour, woodland, heather, water.
Outputs (assets/realworld):
  core_height.f32 / far_height.f32   metres above the loch surface.
  core_water_sd.f32                  signed distance to the loch shore, metres (+ in water).
  core_color.png / far_color.png     surface reflectance, sRGB encoded, with topographic shading removed.
  core_mask.png                      R woodland, G heather.

Satellite pixels are used only as surface colour and classification on the DEM's geometry, never as geometry.
"""
import json
import sys

import numpy as np
import tifffile
from PIL import Image
from pyproj import Transformer
from scipy import ndimage as ndi

src, dst = sys.argv[1], sys.argv[2]
LAT0, LON0 = 57.272, -4.965          # world origin
CORE = 6144.0                        # metres, matches world::kWorldSize
FAR = 48000.0
LOCH_SEED = (57.2745, -4.950)        # inside Loch Beinn a' Mheadhoin
M_PER_DEG_LAT = 111320.0 * 0.9985
M_PER_DEG_LON = 111320.0 * np.cos(np.radians(LAT0))


def world_to_ll(x, z):
    return LAT0 - z / M_PER_DEG_LAT, LON0 + x / M_PER_DEG_LON


# ---- DEM mosaic (1 arc-second in lat; tile widths differ by latitude band) ----
east = tifffile.imread(f'{src}/dem_N57_00_W005.tif').astype(np.float32)
west = tifffile.imread(f'{src}/dem_N57_00_W006.tif').astype(np.float32)
print('DEM tiles', east.shape, west.shape)
dem = np.concatenate([west, east], axis=1)
dem_h, dem_w = dem.shape
lat_top, lon_left = 58.0, -6.0
d_lat, d_lon = 1.0 / dem_h, 2.0 / dem_w


def sample_dem(lat, lon, order=3):
    return ndi.map_coordinates(dem, [(lat_top - lat) / d_lat - .5, (lon - lon_left) / d_lon - .5], order=order, mode='nearest')


def grid(size, n):
    a = (np.arange(n) / (n - 1) - .5) * size
    return np.meshgrid(a, a)  # x, z with z increasing southward


# ---- Sentinel-2 ----
tif = tifffile.TiffFile(f'{src}/s2_20240918_TCI.tif')
page = tif.pages[0]
scale = page.tags['ModelPixelScaleTag'].value
tie = page.tags['ModelTiepointTag'].value
tci = page.asarray()[..., :3].astype(np.float32)
to_utm = Transformer.from_crs('EPSG:4326', 'EPSG:32630', always_xy=True)
print('S2', tci.shape)


def sample_s2(x, z, order=1):
    lat, lon = world_to_ll(x, z)
    ux, uy = to_utm.transform(lon, lat)
    col, row = (ux - tie[3]) / scale[0] - .5, (tie[4] - uy) / scale[1] - .5
    return np.stack([ndi.map_coordinates(tci[..., c], [row, col], order=order, mode='nearest') for c in range(3)], axis=-1)


def delight(tci_rgb, height, cell):
    """Removes the sun shading baked in the image, from the DEM normals and the acquisition's sun position."""
    gz, gx = np.gradient(height, cell)
    n = np.stack([-gx, np.ones_like(gx), -gz], axis=-1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    # Sun on 2024-09-18 around 11:35 UTC at 57.3 N: about 32 degrees high, just east of south. +X east, +Z south.
    alt, az = np.radians(32.0), np.radians(172.0)
    sun = np.array([np.sin(az) * np.cos(alt), np.sin(alt), -np.cos(az) * np.cos(alt)])
    nl = np.clip(n @ sun, 0.0, 1.0)
    amb, dir_ = .38, .62
    flat = amb + dir_ * np.sin(alt)
    k = np.clip(flat / (amb + dir_ * nl), .55, 2.1)
    return tci_rgb * k[..., None]


def to_srgb8(linear):
    c = np.clip(linear, 0, 1)
    enc = np.where(c <= .0031308, c * 12.92, 1.055 * np.power(np.maximum(c, 1e-6), 1 / 2.4) - .055)
    return (enc * 255 + .5).astype(np.uint8)


# Core: 6 m grids. Height is upsampled here; the engine adds finer relief and erosion at 1.5 m.
N = 1025
cx, cz = grid(CORE, N)
lat, lon = world_to_ll(cx, cz)
core_h = sample_dem(lat, lon).astype(np.float32)
core_tci = sample_s2(cx, cz)

# Water: dark, flat pixels in the component containing the seed. The S2 shoreline (10 m) is sharper than the DEM's (30 m).
gz, gx = np.gradient(core_h, CORE / (N - 1))
slope = np.hypot(gx, gz)
luma = core_tci @ np.array([.3, .59, .11])
water = (luma < 20) & (slope < .06)
water = ndi.binary_closing(ndi.binary_opening(water, iterations=1), iterations=2)
labels, count = ndi.label(water)
seed_z = -(LOCH_SEED[0] - LAT0) * M_PER_DEG_LAT
seed_x = (LOCH_SEED[1] - LON0) * M_PER_DEG_LON
si = int((seed_z / CORE + .5) * (N - 1))
sj = int((seed_x / CORE + .5) * (N - 1))
lab = labels[si, sj]
if lab == 0:
    d, idx = ndi.distance_transform_edt(labels == 0, return_indices=True)
    lab = labels[idx[0][si, sj], idx[1][si, sj]]
loch = labels == lab
lake_elev = float(np.median(core_h[loch]))
print(f'loch: {loch.sum() * 36 / 1e6:.2f} km2 of core, surface elevation {lake_elev:.1f} m, seed index {si},{sj}, {count} dark components')
ys, xs = np.nonzero(loch)
centroid = ((xs.mean() / (N - 1) - .5) * CORE, (ys.mean() / (N - 1) - .5) * CORE)
west_i = xs.argmin()
west_tip = ((xs[west_i] / (N - 1) - .5) * CORE, (ys[west_i] / (N - 1) - .5) * CORE)
print('loch centroid (x,z)', centroid, 'west tip', west_tip)

# Signed distance, smoothed so that the coastline is not stair-stepped at the 6 m grid.
smooth = ndi.gaussian_filter(loch.astype(np.float32), 1.3) > .5
cell = CORE / (N - 1)
sd = (ndi.distance_transform_edt(smooth) - ndi.distance_transform_edt(~smooth)) * cell
sd = ndi.gaussian_filter(sd, 1.0).astype(np.float32)

core_h = core_h - lake_elev

# Reflectance: TCI digital numbers are reflectance * 2.5 * 255.
core_refl = delight(core_tci, core_h, cell) / 255.0 / 2.5
# Land cover. In this image Caledonian pine is dark and green-leaning, heather dark and red-leaning.
L = (core_refl * np.array([.3, .59, .11])).sum(-1)
chroma = core_refl[..., 1] - core_refl[..., 0]
wood = np.clip((.060 - L) / .016, 0, 1) * np.clip((chroma + .010) / .010, 0, 1)
wood = ndi.gaussian_filter(wood, .8)
wood[smooth] = 0
heather = np.clip((.105 - L) / .03, 0, 1) * np.clip((-chroma) / .012, 0, 1)
heather = ndi.gaussian_filter(heather, .8)
heather[smooth] = 0
print('coverage: woodland %.1f%%, heather %.1f%%, water %.1f%%' % (wood.mean() * 100, heather.mean() * 100, smooth.mean() * 100))
# Paint land colour over the water pixels so that the bed texture is not black near the shore.
fill = ndi.distance_transform_edt(smooth, return_distances=False, return_indices=True)
core_refl_land = core_refl[fill[0], fill[1]]

# Far field
FN = 1025
fx, fz = grid(FAR, FN)
flat, flon = world_to_ll(fx, fz)
far_h = sample_dem(flat, flon).astype(np.float32) - lake_elev
FC = 2048
ax, az = grid(FAR, FC)
far_tci = sample_s2(ax, az)
alat, alon = world_to_ll(ax, az)
far_hi = sample_dem(alat, alon, order=1)
far_refl = delight(far_tci, far_hi, FAR / (FC - 1)) / 255.0 / 2.5

core_h.tofile(f'{dst}/core_height.f32')
far_h.tofile(f'{dst}/far_height.f32')
sd.tofile(f'{dst}/core_water_sd.f32')
Image.fromarray(to_srgb8(core_refl_land)).save(f'{dst}/core_color.png')
Image.fromarray(to_srgb8(far_refl)).save(f'{dst}/far_color.png')
mask = np.zeros((N, N, 3), np.uint8)
mask[..., 0] = (wood * 255).astype(np.uint8)
mask[..., 1] = (heather * 255).astype(np.uint8)
Image.fromarray(mask).save(f'{dst}/core_mask.png')

# Quick survey for choosing the player's arrival point: open, gentle ground not far from the loch.
open_ground = (core_h > 3) & (core_h < 90) & (slope < .14) & (wood < .1) & (~smooth)
dist_to_loch = ndi.distance_transform_edt(~smooth) * cell
score = open_ground & (dist_to_loch > 250) & (dist_to_loch < 700)
ys2, xs2 = np.nonzero(score)
print('open candidates', len(xs2), 'of', N * N)
d_west = np.hypot((xs2 / (N - 1) - .5) * CORE - west_tip[0], (ys2 / (N - 1) - .5) * CORE - west_tip[1])
best = d_west.argmin()
start = ((xs2[best] / (N - 1) - .5) * CORE, (ys2[best] / (N - 1) - .5) * CORE)
print('suggested start', start, 'height', float(core_h[ys2[best], xs2[best]]))
print('height range core', float(core_h.min()), float(core_h.max()), 'far', float(far_h.min()), float(far_h.max()))
json.dump({'lake_elev': lake_elev, 'centroid': centroid, 'west_tip': west_tip, 'start': start}, open(f'{dst}/info.json', 'w'))
# Debug preview
prev = to_srgb8(core_refl * 1.6)
prev[smooth] = (20, 40, 90)
Image.fromarray(prev).resize((700, 700)).save(f'{dst}/preview_core.png')
