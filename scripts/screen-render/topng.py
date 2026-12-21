# Converts every .ppm in the given folder to a .png (Pillow, optimize=True)
# and deletes the .ppm. Called by "make run".
import os
import sys

from PIL import Image

d = sys.argv[1]
for n in sorted(os.listdir(d)):
    if n.endswith('.ppm'):
        p = os.path.join(d, n)
        Image.open(p).save(p[:-4] + '.png', optimize=True)
        os.remove(p)
