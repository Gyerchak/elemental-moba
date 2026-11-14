#!/usr/bin/env python3
"""[U-661][U-663] The still things of the map as real Blender models (tools/art/world_kit.py) → their sprite sheets, the same way as
every other model (tools/art/render_views.py: many sides, three camera heights; make_models.pack). Out: resourcepacks/default/models_hd/<id>.

    EM_GPU=1 python3 tools/art/world_models.py [id,id]      (all when none given; one Blender run per model)

Ids: tree, rock_0 … rock_3 (rock_3 has moss), iceberg_0 … iceberg_2.
"""
import json
import os
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

# id: (frame width in metres, feet line, frame px, directions, camera heights) — the frame grows by itself when the model needs it
from render_views import STILL_PITCHES as NATURE_VIEWS  # noqa: E402
MODELS = {
    "tree": (5.5, 0.85, 256, 8, NATURE_VIEWS),
    **{f"rock_{i}": (1.6, 0.7, 160, 16, NATURE_VIEWS) for i in range(4)},
    **{f"iceberg_{i}": (1.5, 0.8, 160, 16, NATURE_VIEWS) for i in range(3)},
}


def build(mid):
    """inside Blender: the model `mid` under world_kit's root"""
    import world_kit as k
    if mid == "tree":  # (the tree as it was: a trunk and three cones of leaves)
        bark, leaf = k.mat("bark", (0.36, 0.24, 0.13)), k.mat("leaf", (0.18, 0.42, 0.16), vary=0.25)
        k.cyl("trunk", 0.22, 0.14, 1.8, (0, 0, 0), bark, v=7)
        for i, (r, z) in enumerate(((1.4, 1.3), (1.1, 2.2), (0.75, 3.0))):
            k.cyl(f"cone{i}", r, 0.05, 1.4, (0, 0, z), leaf, v=8, smooth=False)
    elif mid.startswith("rock_"):  # height 1 m (the game sizes it per cell); rock_3 carries moss on top
        i = int(mid[5:])
        stone = k.mat("stone", (0.19, 0.18, 0.16), vary=0.25, grain=5, top=0.55 if i == 3 else None, top_rgb=(0.09, 0.15, 0.04) if i == 3 else None)
        k.lump(mid, 11 + i * 7, 0.55, 1.0, stone, rough=0.32)
    elif mid.startswith("iceberg_"):  # tall pointed ice, height 1 m
        i = int(mid[8:])
        ice = k.mat("ice", (0.36, 0.6, 0.78), rough=0.2, vary=0.12, grain=3, top=0.6, top_rgb=(0.8, 0.9, 0.97))
        k.lump(mid, 101 + i * 13, 0.3, 1.0, ice, rough=0.28, spike=0.9, sub=2)


def blender_main():
    import bpy  # noqa: F401
    import frame_fit
    import render_views as rv
    import world_kit as k
    job = json.load(open(sys.argv[sys.argv.index("--") + 1]))
    sc = rv.scene(samples=24, sun_soft=8.0)
    rv.camera(sc, job["ortho"], job["px"], job["anchor"])
    root = k.root()
    build(job["id"])
    ext = frame_fit.Extent()
    ext.add(k.points(), [rv.turn(d, job["dirs"]) for d in range(job["dirs"])], job["pitches"])
    frame_fit.apply(job, ext, sc.camera.data, sc)
    print("TRIANGLES", job["id"], k.triangles(), flush=True)
    rv.render(sc, root, job["out"], {"idle": 1}, lambda *_: None, job["dirs"], job["pitches"])


def main():
    os.environ["EM_HD"] = "1"
    saved, sys.argv = sys.argv, sys.argv[:1]
    import make_models as mm
    sys.argv = saved
    only = set(filter(None, (sys.argv[1] if len(sys.argv) > 1 else "").split(",")))
    for mid, (ortho, anchor, px, dirs, pitches) in MODELS.items():
        if only and mid not in only:
            continue
        work = mm.WORK / "world" / mid
        work.mkdir(parents=True, exist_ok=True)
        job = {"id": mid, "out": str(work), "ortho": ortho, "anchor": anchor, "px": px, "dirs": dirs, "pitches": pitches}
        (work / "job.json").write_text(json.dumps(job))
        run = subprocess.run(["blender", "-b", "--factory-startup", "-P", str(HERE / "world_models.py"), "--", str(work / "job.json")],
                             check=True, capture_output=True, text=True)
        tris = next((ln.split()[-1] for ln in run.stdout.splitlines() if ln.startswith("TRIANGLES")), "?")
        mm.WORK = work.parent
        mm.pack({"id": mid, "kind": "still", "px": px, "ortho": ortho, "anchor": anchor, "dirs": dirs, "pitches": pitches, "anims": ["idle"]})
        print("model", mid, "triangles", tris, flush=True)


if __name__ == "__main__":
    try:
        import bpy  # noqa: F401  (inside Blender)
        blender_main()
    except ImportError:
        main()
