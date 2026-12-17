#!/usr/bin/env python3
"""fetch_photos.py - the photographs pinned to GENSEK's dossiers, from the Library of Congress.

    python3 tools/fetch_photos.py            (reads tools/photos.txt, writes images/photos/ and images/CREDITS.txt)

Each line of photos.txt names a picture category and a Library of Congress item. The item's own rights statement is
read first, and the picture is kept only if the Library marks it public domain or free of known restrictions. It is
then cropped to 4:3, toned like an old silver print (warm blacks, soft whites, grain) and saved as category_N.jpg.
"""
import io, json, os, re, sys, time, urllib.request
import numpy as np
from PIL import Image, ImageFilter, ImageOps

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
OUT = os.path.join(ROOT, "images", "photos")
UA = {"User-Agent": "GensekAssetFetch/1.0"}
OK = re.compile(r"public domain|no known restrictions|no known copyright", re.I)
BAD = re.compile(r"not evaluated|may be restricted|^\\s*restricted|permission|copyright (is )?held|may be protected", re.I)

def get(url, tries=4):
    for k in range(tries):
        try:
            with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=90) as r: return r.read()
        except Exception:
            time.sleep(2 + 3 * k)
    raise RuntimeError("cannot fetch " + url)

def tone(im, seed):
    im = ImageOps.exif_transpose(im).convert("L")
    w, h = im.size
    if w / h > 4 / 3: nw = int(h * 4 / 3); im = im.crop(((w - nw) // 2, 0, (w - nw) // 2 + nw, h))
    else: nh = int(w * 3 / 4); top = max(0, int((h - nh) * 0.4)); im = im.crop((0, top, w, top + nh))
    im = im.resize((640, 480), Image.LANCZOS)
    im = ImageOps.autocontrast(im, cutoff=1)
    a = np.asarray(im, np.float32) / 255
    a = np.clip((a - 0.5) * 1.12 + 0.5, 0, 1) ** 1.05
    rng = np.random.default_rng(seed)
    g = np.asarray(Image.fromarray((rng.random((480, 640)) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.7)), np.float32) / 255 - 0.5
    a = np.clip(a + g * 0.07, 0, 1)
    yy, xx = np.mgrid[0:480, 0:640]
    v = ((xx - 320) / 380) ** 2 + ((yy - 240) / 300) ** 2
    a = a * (1 - np.clip(v - 0.55, 0, 1) * 0.55)
    dark = np.array([34, 26, 20], np.float32); light = np.array([238, 228, 205], np.float32)
    rgb = dark + (light - dark) * a[..., None]
    return Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8))

def main():
    os.makedirs(OUT, exist_ok=True)
    lines = [l.rstrip("\n").split("\t") for l in open(os.path.join(ROOT, "tools", "photos.txt"), encoding="utf-8") if l.strip() and not l.startswith("#")]
    credits, count, kept = [], {}, {}
    cache_path = os.path.join(ROOT, "tools", "photos_seen.json")      # what each item's rights said last time
    cache = json.load(open(cache_path)) if os.path.exists(cache_path) else {}
    for cat, item, title in lines:
        if cache.get(item, {}).get("ok") is False:
            continue
        try:
            d = json.loads(get(item.replace("http://", "https://").rstrip("/") + "/?fo=json"))
        except Exception as e:
            print("skip (no record)", item); continue
        it = d.get("item", {})
        flat = lambda v: " ".join(v) if isinstance(v, list) else str(v or "")
        advisory = re.sub("<[^>]+>", " ", flat(it.get("rights_advisory")))
        rights = advisory + " " + re.sub("<[^>]+>", " ", flat(it.get("rights")))
        # the Library's own advisory decides: public domain, or no known restrictions; nothing it has not evaluated
        if not OK.search(advisory) or BAD.search(advisory.split(".")[0]):
            print("skip (rights)", item, rights[:100]); cache[item] = {"ok": False, "advisory": advisory[:200]}; continue
        urls = [u.split("#")[0] for u in (d.get("item", {}).get("image_url") or []) if ".jpg" in u]
        if not urls: print("skip (no image)", item); continue
        try: im = Image.open(io.BytesIO(get(urls[-1])))
        except Exception: print("skip (download)", item); continue
        n = count.get(cat, 0); count[cat] = n + 1
        name = f"{cat}_{n}.jpg"
        tone(im, hash(item) & 0xFFFF).save(os.path.join(OUT, name), quality=84)
        line = re.sub(r"\s+", " ", rights).strip()
        credit = "Library of Congress, Prints & Photographs Division" if "photos" in urls[-1] or "pnp" in urls[-1] else "Library of Congress"
        m = re.search(r"Credit Line:\s*([^.<]+(?:\.[^.<]+)?)", line)
        if m: credit = m.group(1).strip()
        credits.append(f"{name}\n  {it.get('title', title)}\n  {item}\n  {credit}\n")
        cache[item] = {"ok": True, "advisory": advisory[:200]}
        print("ok", name, (it.get("title") or title)[:70])
        time.sleep(0.3)
    with open(os.path.join(ROOT, "images", "CREDITS.txt"), "w", encoding="utf-8") as f:
        f.write("GENSEK - pictures\n\n")
        f.write("map_base.jpg, map_shade.png\n  Relief baked by tools/make_relief.py from NASA Visible Earth (Blue Marble) topography and water mask, public domain,\n  as packaged in the three-globe examples.\n\n")
        f.write("photos/\n  Photographs from the Library of Congress, each marked by the Library as public domain or with no known\n  restrictions on publication. Cropped and toned for the game by tools/fetch_photos.py.\n\n")
        f.write("\n".join(credits))
    json.dump(cache, open(cache_path, "w"), indent=1)
    print(count)

main()
