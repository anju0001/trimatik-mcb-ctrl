import sys, os, time, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from hantek import *
from PIL import Image
s = Scope(); time.sleep(5)
t0 = time.time(); k = 0
while time.time() - t0 < 75 and k < 2:
    try: a = s.samples(0, tries=10)
    except IOError: s.drain(); continue
    v = [x for x in a if x > 5]
    if v and min(v) < 50:
        img = screenshot(s, None); k += 1
        json.dump(a, open(f"calib_{k}.json", "w"))
        im = Image.frombytes("P", (800, 480), img)
        im.putpalette([0,0,0] + [255,255,255]*255); im.convert("RGB").save(f"calib_{k}.png")
        # Pixelanalyse: Spalten, in denen CH1-Farbe oben (high) vs. unten liegt
        px = im.load(); c1 = {}
        print(f"Treffer {k} bei {time.time()-t0:.1f}s", flush=True)
