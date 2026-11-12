"""Rebuild the whole SPARK asset kit, then re-import and verify every .glb.

    blender -b --factory-startup --python Spark/Art/Blender/build_all.py -- --out Spark/Art/Export
    (or: python3 Spark/Art/Blender/build_all.py --out Spark/Art/Export   with `blender` on PATH or $BLENDER set)

Extra arguments are passed to every build script: --no-preview, --samples 32, --res 960x540,
--only name1,name2. Each script runs in its own Blender process (clean scene, no state leaks).
The manifest is regenerated from scratch unless --only is given.
"""
import json
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPTS = ["build_robot.py", "build_hull.py", "build_platforms.py", "build_gears.py", "build_lamps.py",
           "build_structure.py", "build_gameplay.py", "build_threats.py", "build_combat.py", "build_augments.py", "build_overgrowth.py", "build_background.py",
           "build_glasshouse.py", "build_datacore.py", "build_cleanroom.py"]
           "build_structure.py", "build_gameplay.py", "build_threats.py", "build_combat.py", "build_overgrowth.py", "build_background.py",
           "build_glasshouse.py"]
SCRIPTS = [s for s in SCRIPTS if os.path.exists(os.path.join(HERE, s))]


def blender_bin():
    try:
        import bpy  # noqa: F401
        return bpy.app.binary_path
    except ImportError:
        return os.environ.get("BLENDER", "blender")


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    out = os.path.join(os.path.dirname(HERE), "Export")
    if "--out" in argv:
        out = os.path.abspath(argv[argv.index("--out") + 1])
        argv[argv.index("--out") + 1] = out
    else:
        argv += ["--out", out]
    os.makedirs(os.path.join(out, "previews"), exist_ok=True)
    if "--only" not in argv:
        man = os.path.join(out, "manifest.json")
        if os.path.exists(man):
            os.remove(man)
    exe = blender_bin()
    t0 = time.time()
    for s in SCRIPTS:
        t = time.time()
        cmd = [exe, "-b", "--factory-startup", "--python", os.path.join(HERE, s), "--"] + argv
        print("[build_all] %s" % s, flush=True)
        r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        for line in r.stdout.splitlines():
            if line.startswith("[kit]") or "Error" in line or "Traceback" in line:
                print("   " + line, flush=True)
        if r.returncode != 0 or "Traceback" in r.stdout:
            print(r.stdout[-4000:])
            sys.exit("[build_all] %s failed" % s)
        print("[build_all]   %.0f s" % (time.time() - t), flush=True)
    vargs = ["--out", out] + (["--only", argv[argv.index("--only") + 1]] if "--only" in argv else [])
    subprocess.run([exe, "-b", "--factory-startup", "--python", os.path.join(HERE, "verify_glb.py"), "--"] + vargs,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    with open(os.path.join(out, "verify_report.json")) as fh:
        rep = json.load(fh)
    print("[build_all] verified %d assets in %.0f s, %d problems" %
          (len(rep["assets"]), time.time() - t0, len(rep["failures"])))
    for f in rep["failures"]:
        print("[build_all] FAIL %(asset)s: %(problem)s" % f)
    sys.exit(1 if rep["failures"] else 0)


if __name__ == "__main__":
    main()
