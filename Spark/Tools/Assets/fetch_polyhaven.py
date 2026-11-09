"""Downloads the Poly Haven (CC0) assets listed in Art/polyhaven.json into Art/Downloaded/polyhaven.

Textures: 2k JPG diffuse, DirectX normal, packed ARM (AO/roughness/metal).
Models: 1k glTF with its textures.
Stdlib only, so it runs on plain Python. Skips files that already exist.
"""
import json
import os
import sys
import urllib.request

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "Art", "Downloaded", "polyhaven")
API = "https://api.polyhaven.com/files/"
HEADERS = {"User-Agent": "CodeRood-asset-fetch/1.0"}


def get_json(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=HEADERS), timeout=60) as r:
        return json.load(r)


def download(url, path):
    if os.path.exists(path) and os.path.getsize(path) > 0:
        return False
    os.makedirs(os.path.dirname(path), exist_ok=True)
    tmp = path + ".part"
    with urllib.request.urlopen(urllib.request.Request(url, headers=HEADERS), timeout=300) as r, open(tmp, "wb") as f:
        while True:
            chunk = r.read(1 << 20)
            if not chunk:
                break
            f.write(chunk)
    os.replace(tmp, path)
    return True


def fetch_texture(name, res="2k"):
    files = get_json(API + name)
    got = []
    for key, label in (("Diffuse", "diff"), ("nor_dx", "nor_dx"), ("arm", "arm")):
        entry = files.get(key) or files.get(label)
        if not entry or res not in entry:
            continue
        info = entry[res].get("jpg") or entry[res].get("png")
        ext = "jpg" if "jpg" in entry[res] else "png"
        path = os.path.join(OUT, "textures", name, f"{name}_{label}_{res}.{ext}")
        download(info["url"], path)
        got.append(label)
    return got


def fetch_model(name, res="1k"):
    files = get_json(API + name)
    gltf = files.get("gltf", {}).get(res) or files.get("gltf", {}).get("2k")
    if not gltf:
        return []
    base = os.path.join(OUT, "models", name)
    info = gltf["gltf"]
    download(info["url"], os.path.join(base, os.path.basename(info["url"])))
    for rel, inc in info.get("include", {}).items():
        download(inc["url"], os.path.join(base, rel.replace("/", os.sep)))
    return [os.path.basename(info["url"])]


def main():
    manifest = json.load(open(os.path.join(ROOT, "Art", "polyhaven.json")))
    failures = 0
    for name in manifest["textures"]:
        try:
            print("texture", name, fetch_texture(name), flush=True)
        except Exception as e:
            failures += 1
            print("FAILED texture", name, e, flush=True)
    for name in manifest["models"]:
        try:
            print("model", name, fetch_model(name), flush=True)
        except Exception as e:
            failures += 1
            print("FAILED model", name, e, flush=True)
    print("done, failures:", failures)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
