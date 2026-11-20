"""Paths shared by the zebra scripts. WORK holds the intermediate files; OUT is where the cooker reads the zebra from."""
import os
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
WORK = os.environ.get('WL_ZEBRA_WORK', os.path.join(ROOT, 'build_zebra_work'))
OUT = os.path.join(ROOT, 'assets_src', 'animals', 'zebra')
SOURCE_PHOTO = os.path.join(OUT, 'sources', 'LM392_side_3840.png')
CLEAN_PHOTO = os.path.join(WORK, 'LM392_clean.png')
MASK = os.path.join(WORK, 'mask_clean.npy')
os.makedirs(WORK, exist_ok=True)
