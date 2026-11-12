"""Re-import every exported .glb into a fresh scene and check it against the manifest.

Checks: imports cleanly, bounds match the manifest (so scale and origin are right; the files are
Y-mirrored export space, the manifest is game space), only known material slot names and the
same slots as recorded, triangle counts within budget, world-scale UVs on tiling materials
(UV area / surface area ~ 1), and no same-facing coplanar overlapping faces (z-fighting).

blender -b --factory-startup --python Spark/Art/Blender/verify_glb.py -- --out Spark/Art/Export
Writes Spark/Art/Export/verify_report.json and exits non-zero if any hard check fails.
"""
import json
import math
import os
import sys
from collections import defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bmesh  # noqa: E402
import bpy  # noqa: E402
from mathutils import Vector  # noqa: E402

from kit import core  # noqa: E402

TILING = {"Hull_Dark", "Hull_Rust", "Hull_Green", "Concrete", "Paint_White"}
BUDGET = {"robot": 40000, "tile": 60000, "platform": 40000, "gear": 60000, "lamp": 40000, "structure": 40000,
          "gameplay": 40000, "foliage": 40000, "background": 200000, "enemy": 13000, "trap": 9000,
          "puzzle": 13000, "boss": 40000, "fx": 2000, "pickup": 9000, "debris": 300,
          "augment": 8000, "hub": 15000,
          # themed level kits (build_glasshouse.py): mid-distance props, far set pieces, walkway dressing,
          # hanging things, foreground
          "prop": 25000, "far": 30000, "deco": 6000, "hanging": 12000, "foreground": 15000}
# themed kits keep their tiles and back wall tighter than the dark hall's
THEMED_PREFIXES = ("gh_",)
THEMED_BUDGET = {"tile": 45000, "background": 30000,
# the cleanroom kit (cr_*) keeps tighter caps than the dark-hall originals in the shared categories
CR_BUDGET = {"tile": 45000, "background": 30000, "platform": 25000, "lamp": 6000}
# the merged still-life robot is the sum of its parts; swarmers and the boss ring have their own caps
BUDGET_OVERRIDE = {"robot": 60000, "swarmer_body": 3000, "warden_ring": 25000}
UV_CHECK = {"tile", "platform", "background", "far", "prop"}
# the data core kit (build_datacore.py, prefix dc_) has tighter caps of its own
DC_BUDGET = {"tile": 45000, "platform": 25000, "lamp": 6000, "background": 30000, "prop": 25000, "deco": 6000,
             "hanging": 6000, "foreground": 25000}
BUDGET_OVERRIDE["dc_bg_wall_panel_8x8"] = 45000


def budget_for(name, category):
    if name in BUDGET_OVERRIDE:
        return BUDGET_OVERRIDE[name]
    if name.startswith("dc_") and category in DC_BUDGET:
        return DC_BUDGET[category]
    return BUDGET.get(category, 40000)


def clean():
    for coll in (bpy.data.objects, bpy.data.meshes, bpy.data.materials, bpy.data.images):
        for it in list(coll):
            coll.remove(it)


def overlaps(me, tol=0.002):
    """Count coplanar, overlapping face pairs (same or opposite facing)."""
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
    tris = bm.calc_loop_triangles()
    groups = defaultdict(list)
    for t in tris:
        a, b, c = (l.vert.co for l in t)
        n = (b - a).cross(c - a)
        area = n.length / 2
        if area < 1e-6:
            continue
        n.normalize()
        # canonical plane key (direction-agnostic) to also catch back-to-back pairs
        s = 1
        for k in range(3):
            if abs(n[k]) > 1e-4:
                s = 1 if n[k] > 0 else -1
                break
        nn = n * s
        d = nn.dot(a)
        key = (round(nn.x, 2), round(nn.y, 2), round(nn.z, 2), round(d / tol))
        groups[key].append((t, a.copy(), b.copy(), c.copy(), n.copy(), area))
    same = opp = 0
    worst = 0.0
    examples = []

    def inside(p, a, b, c, n):
        for e0, e1 in ((a, b), (b, c), (c, a)):
            if (e1 - e0).cross(p - e0).dot(n) < 1e-7:
                return False
        return True

    for key, items in groups.items():
        if len(items) < 2 or len(items) > 4000:
            continue
        boxes = []
        for it in items:
            pts = it[1:4]
            boxes.append((Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts))),
                          Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))))
        for i in range(len(items)):
            ti, a, b, c, n, area = items[i]
            fi = ti[0].face
            for j in range(i + 1, len(items)):
                tj, a2, b2, c2, n2, area2 = items[j]
                if tj[0].face is fi:
                    continue
                bi, bj = boxes[i], boxes[j]
                if any(bi[1][k] < bj[0][k] - 1e-6 or bj[1][k] < bi[0][k] - 1e-6 for k in range(3)):
                    continue
                ci, cj = (a + b + c) / 3, (a2 + b2 + c2) / 3
                ni = n2 if n2.dot(n) > 0 else -n2
                nj = n if n.dot(n2) > 0 else -n
                samples_i = [ci] + [(ci + p) / 2 for p in (a, b, c)]
                samples_j = [cj] + [(cj + p) / 2 for p in (a2, b2, c2)]
                hit = any(inside(p, a2, b2, c2, ni) for p in samples_i) or \
                    any(inside(p, a, b, c, nj) for p in samples_j)
                if hit:
                    if n.dot(n2) > 0 and len(examples) < 12:
                        mi = me.materials[fi.material_index].name if fi.material_index < len(me.materials) else "?"
                        fj = tj[0].face
                        mj = me.materials[fj.material_index].name if fj.material_index < len(me.materials) else "?"
                        examples.append({"at": [round(x, 3) for x in ci], "mats": [mi, mj],
                                         "normal": [round(x, 2) for x in n], "areas": [round(area, 5), round(area2, 5)]})
                    if n.dot(n2) > 0:
                        same += 1
                    else:
                        opp += 1
                    worst = max(worst, min(area, area2))
    bm.free()
    return same, opp, worst, examples


def uv_ratio(me):
    out = {}
    if not me.uv_layers:
        return out
    uv = me.uv_layers.active.data
    acc = defaultdict(lambda: [0.0, 0.0])
    for p in me.polygons:
        if p.material_index >= len(me.materials) or me.materials[p.material_index] is None:
            continue
        name = me.materials[p.material_index].name.split(".")[0]
        if name not in TILING:
            continue
        loops = list(p.loop_indices)
        a3 = p.area
        a2 = 0.0
        u0 = uv[loops[0]].uv
        for k in range(1, len(loops) - 1):
            u1, u2 = uv[loops[k]].uv, uv[loops[k + 1]].uv
            a2 += abs((u1.x - u0.x) * (u2.y - u0.y) - (u2.x - u0.x) * (u1.y - u0.y)) / 2
        acc[name][0] += a2
        acc[name][1] += a3
    for k, (a2, a3) in acc.items():
        if a3 > 0.01:
            out[k] = round(a2 / a3, 3)
    return out


def main():
    args = core.parse_args()
    man_path = os.path.join(args.out, "manifest.json")
    with open(man_path) as fh:
        manifest = json.load(fh)
    report = {}
    failures = []
    for name, entry in sorted(manifest["assets"].items()):
        if args.only and name not in args.only:
            continue
        clean()
        path = os.path.join(args.out, entry["file"])
        r = {"file": entry["file"]}
        try:
            bpy.ops.import_scene.gltf(filepath=path)
        except Exception as ex:  # noqa: BLE001
            r["error"] = str(ex)
            failures.append((name, "import failed"))
            report[name] = r
            continue
        objs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
        bpy.context.view_layer.update()
        pts = [o.matrix_world @ v.co for o in objs for v in o.data.vertices]
        mn = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
        mx = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
        size = mx - mn
        r["objects"] = len(objs)
        r["size_m"] = [round(size.x, 3), round(size.y, 3), round(size.z, 3)]
        r["min_z"] = round(mn.z, 3)
        r["center_xy"] = [round((mn.x + mx.x) / 2, 3), round((mn.y + mx.y) / 2, 3)]
        tris = sum(sum(len(p.vertices) - 2 for p in o.data.polygons) for o in objs)
        r["triangles"] = tris
        mats = sorted({m.name.split(".")[0] for o in objs for m in o.data.materials if m})
        r["materials"] = mats
        bad = [m for m in mats if m not in core.MATERIALS]
        if bad:
            failures.append((name, "unknown material slots %s" % bad))
        # the .glb is Y-mirrored export space; the manifest is in game coordinates
        gmn = [mn.x, -mx.y, mn.z]
        gmx = [mx.x, -mn.y, mx.z]
        r["bounds_min"] = [round(v, 3) for v in gmn]
        r["bounds_max"] = [round(v, 3) for v in gmx]
        if any(abs(a - b) > 0.004 for a, b in zip(gmn + gmx, entry["bounds_min"] + entry["bounds_max"])):
            failures.append((name, "bounds %s..%s != manifest %s..%s (scale or origin drift)" %
                             (r["bounds_min"], r["bounds_max"], entry["bounds_min"], entry["bounds_max"])))
        if sorted(mats) != sorted(entry["material_slots"]):
            failures.append((name, "material slots %s != manifest %s" % (mats, entry["material_slots"])))
        budget = BUDGET_OVERRIDE.get(name, BUDGET.get(entry["category"], 40000))
        if name.startswith(THEMED_PREFIXES):
            budget = THEMED_BUDGET.get(entry["category"], budget)
        budget = budget_for(name, entry["category"])
        if name.startswith("cr_"):
            budget = CR_BUDGET.get(entry["category"], budget)
        r["budget"] = budget
        if tris > budget:
            failures.append((name, "%d tris over budget %d" % (tris, budget)))
        uvr = {}
        same = opp = 0
        worst = 0.0
        ex = []
        for o in objs:
            if entry["category"] in UV_CHECK:
                uvr.update(uv_ratio(o.data))
            s_, o_, w_, e_ = overlaps(o.data, 0.0003 if entry["category"] in ("foliage", "robot", "augment") else 0.0015)
            same += s_
            opp += o_
            worst = max(worst, w_)
            ex += e_
        r["overlap_examples"] = ex
        r["uv_m_per_unit"] = uvr
        for k, v in uvr.items():
            if not 0.85 < v < 1.15:
                failures.append((name, "UV scale on %s is %.2f (want 1.0)" % (k, v)))
        r["coplanar_overlaps_same_facing"] = same
        r["coplanar_overlaps_back_to_back"] = opp
        if same:
            failures.append((name, "%d same-facing coplanar overlaps (z-fighting)" % same))
        r["has_vertex_color"] = any(o.data.color_attributes for o in objs)
        report[name] = r
        print("[verify] %-22s tris %6d  size %-24s minz %+.3f  uv %s  overlaps %d/%d" %
              (name, tris, r["size_m"], mn.z, uvr, same, opp))
    out = {"failures": [{"asset": a, "problem": p} for a, p in failures], "assets": report}
    with open(os.path.join(args.out, "verify_report.json"), "w") as fh:
        json.dump(out, fh, indent=2)
        fh.write("\n")
    print("[verify] %d assets, %d problems" % (len(report), len(failures)))
    for a, p in failures:
        print("[verify] FAIL %s: %s" % (a, p))
    if failures:
        sys.exit(1)


if __name__ == "__main__":
    main()
