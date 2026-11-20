"""Crops the Sentinel-2 true-colour scene around Glen Affric to a preview, with a labelled lat/lon grid, for choosing the reserve."""
import sys
import numpy as np
import tifffile
from PIL import Image, ImageDraw
from pyproj import Transformer

src, out = sys.argv[1], sys.argv[2]
tif = tifffile.TiffFile(src)
page = tif.pages[0]
geo = page.tags
scale = geo['ModelPixelScaleTag'].value
tie = geo['ModelTiepointTag'].value
x0, y0 = tie[3], tie[4]
print('size', page.shape, 'scale', scale[:2], 'origin', x0, y0)
img = page.asarray()
to_utm = Transformer.from_crs('EPSG:4326', 'EPSG:32630', always_xy=True)
to_ll = Transformer.from_crs('EPSG:32630', 'EPSG:4326', always_xy=True)
lat0, lat1, lon0, lon1 = 57.19, 57.36, -5.17, -4.72
xa, ya = to_utm.transform(lon0, lat1)
xb, yb = to_utm.transform(lon1, lat0)
c0, r0 = int((xa - x0) / scale[0]), int((y0 - ya) / scale[1])
c1, r1 = int((xb - x0) / scale[0]), int((y0 - yb) / scale[1])
c0, r0 = max(c0, 0), max(r0, 0)
crop = img[r0:r1, c0:c1, :3]
print('crop', crop.shape, 'valid frac', (crop.sum(axis=2) > 0).mean())
im = Image.fromarray(np.clip(crop.astype(float) * 2.2, 0, 255).astype(np.uint8))
scale_down = 1100 / im.width
im = im.resize((1100, int(im.height * scale_down)), Image.LANCZOS)
d = ImageDraw.Draw(im)
for lat in np.arange(57.20, 57.36, .02):
    for lon in np.arange(-5.16, -4.72, .04):
        x, y = to_utm.transform(lon, lat)
        px = ((x - x0) / scale[0] - c0) * scale_down
        py = ((y0 - y) / scale[1] - r0) * scale_down
        d.line([px - 4, py, px + 4, py], fill=(255, 255, 0))
        d.line([px, py - 4, px, py + 4], fill=(255, 255, 0))
        d.text((px + 3, py + 2), f'{lat:.2f},{lon:.2f}', fill=(255, 255, 255))
im.save(out)
print('saved', out, im.size)
