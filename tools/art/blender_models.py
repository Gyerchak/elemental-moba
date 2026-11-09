"""[U-258] Runs INSIDE Blender (headless):  blender -b -P tools/art/blender_models.py -- <manifest.json> <out dir>

Builds simple low-poly placeholder models from primitives (no artist needed), poses them frame by frame and
renders every animation in 8 directions with the game's camera (orthographic, 51.7° down = the tilted view).
Each model also gets saved as .glb (for a later real 3D renderer).

Manifest: a list of {"id", "kind", "body", "colour", "accent", "front" (picture or ""), "px", "ortho", "anims"}.
Output:   <out>/<id>/<anim>_<dir>_<frame>.png  (the driver packs them into one sheet).
"""
import bpy
import json
import math
import os
import sys

argv = sys.argv[sys.argv.index("--") + 1:]
MANIFEST = json.load(open(argv[0]))
OUT = argv[1]
PITCH = math.radians(51.7)  # game view: ground squash 0.78, height factor 0.62


# ---------------------------------------------------------------- scene
def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    if os.environ.get("EM_GPU"):  # [U-501] render on the graphics card when it can
        prefs = bpy.context.preferences.addons["cycles"].preferences
        for kind in ("OPTIX", "CUDA"):
            try:
                prefs.compute_device_type = kind
                prefs.get_devices()
                if any(d.type == kind for d in prefs.devices):
                    for d in prefs.devices:
                        d.use = d.type == kind
                    sc.cycles.device = "GPU"
                    break
            except TypeError:
                pass
    sc.cycles.samples = 16
    sc.cycles.use_denoising = True
    sc.render.film_transparent = True
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGBA"
    sc.view_settings.view_transform = "Standard"
    world = bpy.data.worlds.new("w")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.58, 0.65, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.45
    sc.world = world
    sun = bpy.data.lights.new("sun", "SUN")
    sun.energy = 2.4
    so = bpy.data.objects.new("sun", sun)
    so.rotation_euler = (math.radians(40), math.radians(-25), math.radians(-30))
    sc.collection.objects.link(so)
    return sc


def camera(sc, ortho, px, anchor_y):
    cam = bpy.data.cameras.new("cam")
    cam.type = "ORTHO"
    cam.ortho_scale = ortho
    co = bpy.data.objects.new("cam", cam)
    sc.collection.objects.link(co)
    sc.camera = co
    d = 30.0
    co.location = (0, -d * math.cos(PITCH), d * math.sin(PITCH))
    co.rotation_euler = (math.pi / 2 - PITCH, 0, 0)
    # the ground point (0,0,0) lands at anchor_y of the picture height (from the top)
    cam.shift_y = anchor_y - 0.5
    sc.render.resolution_x = px
    sc.render.resolution_y = px
    return co


def material(name, rgb, image=None, projector=None, rough=0.75, emit=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (*rgb, 1)
    bsdf.inputs["Roughness"].default_value = rough
    if emit > 0:
        bsdf.inputs["Emission Color"].default_value = (*rgb, 1)
        bsdf.inputs["Emission Strength"].default_value = emit
    if image is not None and projector is not None:
        # front projection of the ComfyUI character picture: projector-local x → u, z → v
        tc = nt.nodes.new("ShaderNodeTexCoord")
        tc.object = projector
        sep = nt.nodes.new("ShaderNodeSeparateXYZ")
        nt.links.new(tc.outputs["Object"], sep.inputs[0])
        mu = nt.nodes.new("ShaderNodeMath")
        mu.operation = "MULTIPLY_ADD"
        mu.inputs[1].default_value = 0.6
        mu.inputs[2].default_value = 0.5
        nt.links.new(sep.outputs["X"], mu.inputs[0])
        mv = nt.nodes.new("ShaderNodeMath")
        mv.operation = "MULTIPLY_ADD"
        mv.inputs[1].default_value = 0.92
        mv.inputs[2].default_value = 0.03
        nt.links.new(sep.outputs["Z"], mv.inputs[0])
        comb = nt.nodes.new("ShaderNodeCombineXYZ")
        nt.links.new(mu.outputs[0], comb.inputs["X"])
        nt.links.new(mv.outputs[0], comb.inputs["Y"])
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image = image
        tex.extension = "EXTEND"
        nt.links.new(comb.outputs[0], tex.inputs["Vector"])
        # white picture background → fall back to the solid colour
        mix = nt.nodes.new("ShaderNodeMix")
        mix.data_type = "RGBA"
        lum = nt.nodes.new("ShaderNodeRGBToBW")
        nt.links.new(tex.outputs["Color"], lum.inputs[0])
        ramp = nt.nodes.new("ShaderNodeMapRange")
        ramp.inputs["From Min"].default_value = 0.86
        ramp.inputs["From Max"].default_value = 0.97
        nt.links.new(lum.outputs[0], ramp.inputs["Value"])
        nt.links.new(ramp.outputs[0], mix.inputs["Factor"])
        nt.links.new(tex.outputs["Color"], mix.inputs["A"])
        mix.inputs["B"].default_value = (*rgb, 1)
        nt.links.new(mix.outputs["Result"], bsdf.inputs["Base Color"])
    return m


def empty(name, loc, parent=None):
    o = bpy.data.objects.new(name, None)
    o.location = loc
    o.parent = parent
    bpy.context.scene.collection.objects.link(o)
    return o


def part(kind, name, parent, loc, scale=(1, 1, 1), mat=None, rot=(0, 0, 0), **kw):
    if kind == "cyl":
        bpy.ops.mesh.primitive_cone_add(vertices=kw.get("v", 10), radius1=kw["r1"], radius2=kw["r2"], depth=kw["d"])
    elif kind == "sphere":
        bpy.ops.mesh.primitive_uv_sphere_add(segments=12, ring_count=8, radius=kw["r"])
    elif kind == "cube":
        bpy.ops.mesh.primitive_cube_add(size=1)
    elif kind == "ico":
        bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=kw.get("sub", 1), radius=kw["r"])
    o = bpy.context.active_object
    o.name = name
    o.scale = scale
    o.rotation_euler = rot
    o.parent = parent
    o.location = loc
    if mat:
        o.data.materials.append(mat)
    bpy.ops.object.shade_flat()
    return o


def hexrgb(h):
    v = int(h, 16)
    return ((v >> 16 & 255) / 255, (v >> 8 & 255) / 255, (v & 255) / 255)


# ---------------------------------------------------------------- builders
def humanoid(m, root, height=1.8, width=1.0, weapon=None):
    col, acc = hexrgb(m["colour"]), hexrgb(m["accent"])
    img = None
    proj = empty("projector", (0, 0, 0), root)
    proj.scale = (1.2 * width, 1, height)
    if m.get("front") and os.path.exists(m["front"]):
        img = bpy.data.images.load(m["front"])
    body = material("body", col, img, proj)
    skin = material("skin", (0.86, 0.68, 0.55))
    trim = material("trim", acc, rough=0.5)
    dark = material("dark", tuple(c * 0.35 for c in col))
    h = height / 1.8
    J = {}
    hip = empty("hip", (0, 0, 0.9 * h), root)
    J["hip"] = hip
    part("cyl", "torso", hip, (0, 0, 0.3 * h), mat=body, r1=0.2 * width, r2=0.24 * width, d=0.62 * h)
    part("cyl", "belt", hip, (0, 0, 0.05 * h), mat=trim, r1=0.215 * width, r2=0.215 * width, d=0.08 * h)
    neck = empty("neck", (0, 0, 0.62 * h), hip)
    J["neck"] = neck
    part("sphere", "head", neck, (0, 0, 0.14 * h), mat=body if img else skin, r=0.135 * h)
    part("cyl", "band", neck, (0, 0, 0.19 * h), mat=trim, r1=0.14 * h, r2=0.14 * h, d=0.04 * h)
    for side, sx in (("R", -1), ("L", 1)):
        sh = empty(f"sh{side}", (sx * 0.27 * width, 0, 0.56 * h), hip)
        J[f"sh{side}"] = sh
        part("cyl", f"arm{side}", sh, (0, 0, -0.3 * h), mat=body, r1=0.05 * width, r2=0.065 * width, d=0.6 * h)
        part("sphere", f"hand{side}", sh, (0, 0, -0.63 * h), mat=skin, r=0.06 * h)
        lg = empty(f"leg{side}", (sx * 0.1 * width, 0, 0), hip)
        J[f"leg{side}"] = lg
        part("cyl", f"thigh{side}", lg, (0, 0, -0.43 * h), mat=body, r1=0.065 * width, r2=0.085 * width, d=0.86 * h)
        part("cube", f"foot{side}", lg, (0, -0.05, -0.87 * h), scale=(0.1 * width, 0.2, 0.06), mat=dark)
    if weapon == "sword":
        part("cube", "sword", J["shR"], (0, -0.2, -0.65 * h), scale=(0.03, 0.5, 0.06), mat=material("steel", (0.75, 0.77, 0.8), rough=0.3))
    elif weapon == "staff":
        part("cyl", "staff", J["shR"], (0, -0.05, -0.55 * h), rot=(math.radians(10), 0, 0), mat=material("wood", (0.45, 0.3, 0.15)),
             r1=0.025, r2=0.025, d=1.4 * h)
        part("ico", "orb", J["shR"], (0, -0.12, 0.13 * h), mat=material("orb", acc, emit=2.0), r=0.08)
    elif weapon == "greatsword":  # [U-460] a huge two-handed blade with a glowing eye at the guard
        blade = material("blade", tuple(c * 0.55 for c in col), rough=0.35)
        part("cube", "gs_blade", J["shR"], (0, -0.55, -0.62 * h), scale=(0.035, 1.1, 0.16), mat=blade)
        part("cube", "gs_edge", J["shR"], (0, -0.55, -0.5 * h), scale=(0.02, 1.05, 0.03), mat=trim)
        part("cube", "gs_guard", J["shR"], (0, 0.05, -0.62 * h), scale=(0.08, 0.08, 0.32), mat=dark)
        part("sphere", "gs_eye", J["shR"], (0.045, 0.05, -0.62 * h), mat=material("gs_eye", acc, emit=4.0), r=0.045)
    for ex in m.get("extras", []):  # [U-460] programmable add-ons from the .champ (model.extras = wings horns …)
        if ex == "wings":
            wing = material("wing", tuple(c * 0.6 for c in col), rough=0.6)
            for side, sx in (("R", -1), ("L", 1)):
                part("cube", f"wing{side}", J["hip"], (sx * 0.38 * width, 0.22, 0.55 * h), rot=(math.radians(-15), math.radians(sx * 35), 0),
                     scale=(0.42, 0.03, 0.34 * h), mat=wing)
        elif ex == "horns":
            for side, sx in (("R", -1), ("L", 1)):
                part("cyl", f"horn{side}", J["neck"], (sx * 0.09 * h, 0, 0.27 * h), rot=(0, math.radians(sx * 30), 0), mat=dark,
                     r1=0.035 * h, r2=0.005, d=0.22 * h)
        elif ex == "pauldrons":
            for side, sx in (("R", -1), ("L", 1)):
                part("sphere", f"pauldron{side}", J["hip"], (sx * 0.3 * width, 0, 0.6 * h), mat=trim, r=0.11 * width)
        elif ex == "glow_eyes":
            for ex2 in (-0.045, 0.045):
                part("sphere", "eye", J["neck"], (ex2 * h, -0.12 * h, 0.16 * h), mat=material("eyes", acc, emit=5.0), r=0.022 * h)
    return J


def quadruped(m, root, size=1.0):
    col, acc = hexrgb(m["colour"]), hexrgb(m["accent"])
    fur = material("fur", col)
    eye = material("eye", acc, emit=3.0)
    J = {}
    # [U-560] proportions and add-ons: "body" = [width, length, height], "legs" = leg length, "parts" = nose_horn spines frill antlers ears
    bw, bl, bh = m.get("body", [0.42, 1.0, 0.42])
    lf = m.get("legs", 1.0)
    parts = m.get("parts", [])
    horn = material("horn", acc) if parts else fur
    body = empty("body", (0, 0, (0.13 + 0.42 * lf) * size), root)
    J["hip"] = body
    part("cube", "trunk", body, (0, 0, 0), scale=(bw * size, bl * size, bh * size), mat=fur)
    neck = empty("neck", (0, -0.5 * bl * size, 0.15 * size), body)
    J["neck"] = neck
    part("cube", "head", neck, (0, -0.2 * size, 0.08 * size), scale=(0.3 * size, 0.38 * size, 0.28 * size), mat=fur)
    for ex in (-0.08, 0.08):
        part("sphere", "eye", neck, (ex * size, -0.39 * size, 0.14 * size), mat=eye, r=0.035 * size)
    if "nose_horn" in parts:
        part("cyl", "nosehorn", neck, (0, -0.4 * size, 0.2 * size), rot=(math.radians(-25), 0, 0), mat=horn, r1=0.0, r2=0.07 * size, d=0.26 * size)
    if "antlers" in parts:
        for sx in (-1, 1):
            part("cyl", f"antler{sx}", neck, (sx * 0.1 * size, -0.12 * size, 0.38 * size), rot=(0, math.radians(sx * 28), 0), mat=horn, r1=0.012 * size, r2=0.025 * size, d=0.42 * size)
            part("cyl", f"tine{sx}", neck, (sx * 0.2 * size, -0.2 * size, 0.42 * size), rot=(math.radians(35), math.radians(sx * 50), 0), mat=horn, r1=0.01 * size, r2=0.02 * size, d=0.22 * size)
    if "ears" in parts:
        for sx in (-1, 1):
            part("cyl", f"ear{sx}", neck, (sx * 0.12 * size, -0.1 * size, 0.27 * size), rot=(0, math.radians(sx * 20), 0), mat=fur, r1=0.0, r2=0.05 * size, d=0.16 * size)
    if "frill" in parts:
        part("cube", "frill", neck, (0, 0.02 * size, 0.12 * size), rot=(math.radians(20), 0, 0), scale=(0.5 * size, 0.04 * size, 0.34 * size), mat=horn)
    if "spines" in parts:
        for i in range(5):
            part("cyl", f"spine{i}", body, (0, (-0.35 + i * 0.18) * bl * size, bh * 0.5 * size + 0.04 * size), mat=horn, r1=0.0, r2=0.05 * size, d=0.16 * size)
    for name, x, y in (("legFR", -0.15, -0.38), ("legFL", 0.15, -0.38), ("legBR", -0.15, 0.38), ("legBL", 0.15, 0.38)):
        lg = empty(name, (x * size * bw / 0.42, y * size * bl, -0.15 * size), body)
        J[name] = lg
        part("cyl", name + "m", lg, (0, 0, -0.2 * size * lf), mat=fur, r1=0.06 * size, r2=0.08 * size, d=0.42 * size * lf)
    tl = m.get("tail", 0.5)
    part("cyl", "tail", body, (0, (0.5 * bl + tl * 0.2) * size, 0.1 * size), rot=(math.radians(-60 if tl < 0.8 else -80), 0, 0), mat=fur, r1=0.02, r2=0.07 * size, d=tl * size)
    return J


UNITS_PER_M = 38.9  # game units per metre (champion 1.8 m = 70 units)


def hitbox_model(m, root):
    """[U-304] a model built FROM the hitbox: every hitbox circle becomes a body part of exactly that size and place
    (forward = −Y, the model's front). The first circle is the front → a head with a white mask on it.
    The game scales the sprite with the unit's size %, so the model always matches its hitbox."""
    col, acc = hexrgb(m["colour"]), hexrgb(m["accent"])
    body = material("hb_body", col)
    mask = material("hb_mask", acc, rough=0.3, emit=0.6)
    parts = m["circles"]
    J = {}
    hip = empty("hip", (0, 0, 0), root)
    J["hip"] = hip
    front = max(parts, key=lambda p: p[0])
    for i, (fwd, side, r) in enumerate(parts):
        rm = r / UNITS_PER_M
        z = rm * 1.1 + (0.25 if i == 0 else 0.15)
        part("sphere", f"hb{i}", hip, (side / UNITS_PER_M, -fwd / UNITS_PER_M, z), scale=(1, 1.15, 0.9), mat=body, r=rm)
    # legs under the biggest circles, a head + mask in front
    for fwd, side, r in sorted(parts, key=lambda p: -p[2])[:2]:
        for sx in (-1, 1):
            lg = empty(f"leg{len(J)}", (sx * r * 0.6 / UNITS_PER_M, -fwd / UNITS_PER_M, r / UNITS_PER_M * 0.6), hip)
            J[f"leg{len(J)}"] = lg
            part("cyl", f"legm{len(J)}", lg, (0, 0, -r * 0.35 / UNITS_PER_M), mat=body, r1=r * 0.14 / UNITS_PER_M, r2=r * 0.2 / UNITS_PER_M,
                 d=r * 0.9 / UNITS_PER_M)
    hf, hs, hr = front
    hrm = hr / UNITS_PER_M
    neck = empty("neck", (hs / UNITS_PER_M, -(hf + hr) / UNITS_PER_M, hrm * 1.6), hip)
    J["neck"] = neck
    part("sphere", "head", neck, (0, -hrm * 0.3, 0), mat=body, r=hrm * 0.75)
    part("cube", "mask", neck, (0, -hrm * 0.95, 0.02), scale=(hrm * 1.1, 0.03, hrm * 1.2), mat=mask)
    return J


def structure(m, root):
    k = m["kind"]
    stone = material("stone", hexrgb(m["colour"]))
    acc = material("acc", hexrgb(m["accent"]), rough=0.4)
    fire = material("fire", (1.0, 0.45, 0.1), emit=6.0)
    if k == "turret":
        part("cyl", "base", root, (0, 0, 0.6), mat=stone, r1=1.1, r2=0.95, d=1.2, v=8)
        part("cyl", "tower", root, (0, 0, 2.6), mat=stone, r1=0.8, r2=0.6, d=2.8, v=8)
        part("cyl", "ring", root, (0, 0, 4.05), mat=acc, r1=0.75, r2=0.75, d=0.15, v=8)
        part("cyl", "bowl", root, (0, 0, 4.3), mat=acc, r1=0.35, r2=0.7, d=0.4, v=8)
        part("ico", "flame", root, (0, 0, 4.7), mat=fire, r=0.35, sub=1)
    elif k == "inhibitor":
        part("cyl", "plinth", root, (0, 0, 0.3), mat=stone, r1=1.0, r2=0.9, d=0.6, v=6)
        part("ico", "crystal", root, (0, 0, 1.4), scale=(0.6, 0.6, 1.2), mat=material("cr", hexrgb(m["accent"]), emit=1.5, rough=0.2), r=0.8, sub=1)
    elif k == "nexus":
        part("cube", "floor", root, (0, 0, 0.3), scale=(3.4, 3.4, 0.6), mat=stone)
        for i, (s, z) in enumerate(((2.6, 1.4), (2.0, 2.5), (1.4, 3.4))):
            part("cube", f"wall{i}", root, (0, 0, z - 0.35), scale=(s * 0.8, s * 0.8, 0.7), mat=stone)
            part("cyl", f"roof{i}", root, (0, 0, z + 0.25), mat=acc, r1=s * 0.85, r2=s * 0.35, d=0.5, v=4, rot=(0, 0, math.radians(45)))
        part("ico", "orb", root, (0, 0, 4.2), mat=material("orb", hexrgb(m["accent"]), emit=4.0), r=0.45, sub=2)
    elif k == "tree":
        bark = material("bark", (0.36, 0.24, 0.13))
        leaf = material("leaf", hexrgb(m["colour"]))
        part("cyl", "trunk", root, (0, 0, 0.9), mat=bark, r1=0.22, r2=0.14, d=1.8, v=7)
        for i, (r, z) in enumerate(((1.4, 2.0), (1.1, 2.9), (0.75, 3.7))):
            part("cyl", f"cone{i}", root, (0, 0, z), mat=leaf, r1=r, r2=0.05, d=1.4, v=8)
    elif k == "bush":
        leaf = material("leaf", hexrgb(m["colour"]))
        for i, (x, y, r) in enumerate(((0, 0, 0.55), (0.45, 0.2, 0.42), (-0.4, 0.25, 0.4), (0.1, -0.35, 0.38))):
            part("ico", f"b{i}", root, (x, y, r * 0.8), mat=leaf, r=r, sub=1)
    return {}


# ---------------------------------------------------------------- poses
def pose(J, kind, anim, t):
    """Set the joints for animation `anim` at phase t (0..1)."""
    for o in J.values():
        o.rotation_euler = (0, 0, 0)
    hip = J.get("hip")
    if hip is not None:  # back to the rest position (z0 is stored once after building)
        hip.location.z = hip["z0"]
        hip.location.y = 0
    s = math.sin(2 * math.pi * t)
    if kind == "hitbox":  # legs swing, body bobs; death = falls on its side
        legs = [o for n, o in J.items() if n.startswith("leg")]
        for i, lg in enumerate(legs):
            lg.rotation_euler.x = math.radians(25) * math.sin(2 * math.pi * (t + 0.5 * (i % 2))) if anim == "walk" else 0
        if anim == "death":
            J["hip"].rotation_euler.y = math.radians(80) * min(1, t * 1.3)
        elif anim in ("attack", "cast"):
            J["neck"].rotation_euler.x = math.radians(-20) * math.sin(math.pi * t)
        return
    if kind == "quad":
        if anim == "walk":
            for n, ph in (("legFR", 0), ("legBL", 0), ("legFL", 0.5), ("legBR", 0.5)):
                J[n].rotation_euler.x = math.radians(28) * math.sin(2 * math.pi * (t + ph))
        elif anim in ("attack", "cast"):
            J["neck"].rotation_euler.x = math.radians(-25) * math.sin(math.pi * t)
            J["hip"].location.y = -0.15 * math.sin(math.pi * t)
        elif anim == "death":
            J["hip"].rotation_euler.y = math.radians(90) * min(1, t * 1.3)
            J["hip"].location.z = J["hip"]["z0"] - 0.25 * t
        else:
            J["neck"].rotation_euler.x = math.radians(4) * s
        return
    if not J:
        return
    arm_out = math.radians(12)
    J["shR"].rotation_euler.y = arm_out
    J["shL"].rotation_euler.y = -arm_out
    if anim == "idle":
        J["hip"].location.z = J["hip"]["z0"] + 0.012 * s
        J["shR"].rotation_euler.x = math.radians(4) * s
        J["shL"].rotation_euler.x = -math.radians(4) * s
    elif anim == "walk":
        a = math.radians(32) * s
        J["legR"].rotation_euler.x = a
        J["legL"].rotation_euler.x = -a
        J["shR"].rotation_euler.x = -a * 0.8
        J["shL"].rotation_euler.x = a * 0.8
        J["hip"].location.z = J["hip"]["z0"] + 0.03 * abs(math.cos(2 * math.pi * t))
    elif anim == "cast":  # both hands thrust forward, body leans in
        k = math.sin(math.pi * min(1, t * 1.4))
        J["shR"].rotation_euler.x = -math.radians(95) * k
        J["shL"].rotation_euler.x = -math.radians(70) * k
        J["hip"].rotation_euler.x = -math.radians(10) * k
    elif anim == "attack":  # right arm swing from behind to the front
        J["shR"].rotation_euler.x = math.radians(40) - math.radians(140) * t
        J["hip"].rotation_euler.z = math.radians(15) - math.radians(30) * t
    elif anim == "death":
        k = min(1, t * 1.25)
        J["hip"].rotation_euler.x = math.radians(85) * k
        J["hip"].location.z = J["hip"]["z0"] - 0.7 * k
        J["shR"].rotation_euler.x = math.radians(40) * k
        J["shL"].rotation_euler.x = math.radians(30) * k


# ---------------------------------------------------------------- main
FRAMES = {"idle": 2, "walk": 6, "cast": 3, "attack": 3, "death": 3}
if os.environ.get("EM_HD"):  # [U-501] HD models: twice the frames
    FRAMES = {k: v * 2 for k, v in FRAMES.items()}

for m in MANIFEST:
    out = os.path.join(OUT, m["id"])
    if os.path.exists(os.path.join(out, "done")):
        continue
    os.makedirs(out, exist_ok=True)
    sc = reset()
    root = empty("root", (0, 0, 0))
    k = m["kind"]
    if k == "humanoid":
        J = humanoid(m, root, height=m.get("height", 1.8), width={"slim": 0.85, "broad": 1.3}.get(m["body"], 1.0), weapon=m.get("weapon"))
        kind = "human"
    elif k == "quad":
        J = quadruped(m, root, size=m.get("size", 1.0))
        kind = "quad"
    elif k == "hitbox":  # [U-304]
        J = hitbox_model(m, root)
        kind = "hitbox"
    else:
        J = structure(m, root)
        kind = "static"
    for o in J.values():
        o["z0"] = o.location.z
    camera(sc, m["ortho"], m["px"], m.get("anchor", 0.8))
    bpy.ops.export_scene.gltf(filepath=os.path.join(out, "model.glb"), export_format="GLB")  # for a future 3D renderer
    dirs = m.get("dirs", 8)
    for anim in m.get("anims", ["idle"]):
        # structures: one idle frame; their "death" = 5 frames of collapsing, the last one is the ruin [U-310]
        n = FRAMES.get(anim, 1) if kind != "static" else (5 if anim == "death" else 1)
        for d in range(dirs):
            # direction d: facing the world angle d × 45° (0 = screen right, 2 = towards the camera)
            root.rotation_euler.z = math.radians(90 - d * 45) if dirs > 1 else 0
            for f in range(n):
                if kind == "static":  # [U-310] collapse: tilt, sink and squash; the last frame is the rubble (end state)
                    t = f / max(1, n - 1) if anim == "death" else 0.0
                    root.rotation_euler.x = math.radians(28) * t
                    root.location.z = -0.45 * t * max(1.0, m["ortho"] / 4)
                    root.scale = (1 + 0.25 * t, 1 + 0.25 * t, 1 - 0.7 * t)
                pose(J, kind, anim, f / n)
                sc.render.filepath = os.path.join(out, f"{anim}_{d}_{f}.png")
                bpy.ops.render.render(write_still=True)
    open(os.path.join(out, "done"), "w").write("ok")
    print("MODEL DONE", m["id"], flush=True)
