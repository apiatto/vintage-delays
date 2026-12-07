# Makes Resources/skin/tab_blank.png: the BROWSER tab of the jeTrancy skin without its text,
# so the editor can draw three tabs (MAIN, BROWSER, UTILITIES) with its own labels.
# Usage: python3 make_tab_blank.py <gearmulator skin dir>/tab_2_browser.png <out png>
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert('RGBA')
w, h = im.size
px = im.load()
out = im.copy()
o = out.load()
for y in range(h):
    a, b = px[30, y], px[w - 31, y]
    for x in range(36, w - 36):
        o[x, y] = tuple((a[i] + b[i]) // 2 for i in range(4))
out.save(sys.argv[2])
