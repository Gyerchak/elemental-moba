"""[U-663] The ONE way every model becomes a sprite sheet (used inside Blender by every model script: art_model_blender.py,
blender_models.py, world_models.py …): the scene (Cycles, transparent film, sky light + a soft sun = soft shadows and ambient
occlusion), the game's orthographic camera, and the views the game can ask for: `dirs` turns of the model (0 = facing screen right,
then clockwise in equal steps; 2 of 8 = towards the camera) at each camera height of `pitches` (degrees above the ground; 51.7 =
the classic view). Every frame file is <anim>_<row>_<frame>.png with row = pitch index · dirs + direction (make_models.pack reads
them; the game's sheet.txt says `dirs`, `pitches`, and the layout — ENGINE-EXTRAS.md [X-296]).
"""
import math
import os

try:
    import bpy
except ImportError:  # (the drivers outside Blender read only the views below)
    bpy = None

CLASSIC = 51.7  # the classic view's camera height (ground squash 0.78, height factor 0.62)
STILL_DIRS, STILL_PITCHES = 24, [CLASSIC, 30.0, 10.0]  # a model that never moves: many sides, three heights (classic / behind / first person)


def gpu(sc):
    """EM_GPU=1: render on the graphics card when it can"""
    if not os.environ.get("EM_GPU"):
        return
    prefs = bpy.context.preferences.addons["cycles"].preferences
    for kind in ("OPTIX", "CUDA"):
        try:
            prefs.compute_device_type = kind
            prefs.get_devices()
            if any(d.type == kind for d in prefs.devices):
                for d in prefs.devices:
                    d.use = d.type == kind
                sc.cycles.device = "GPU"
                return
        except TypeError:
            pass


def scene(samples=16, sky=(0.75, 0.77, 0.82), sky_strength=0.85, sun_energy=1.8, sun_soft=0.0):
    """an empty scene lit like every sheet: a sky (the ambient light, it also darkens the corners) and a sun from the classic view's left
    front; sun_soft = the sun's angle in degrees (soft shadow edges)"""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    gpu(sc)
    sc.cycles.samples = samples
    sc.cycles.use_denoising = True
    sc.render.film_transparent = True
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGBA"
    sc.view_settings.view_transform = "Standard"
    world = bpy.data.worlds.new("w")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (*sky, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = sky_strength
    sc.world = world
    sun = bpy.data.lights.new("sun", "SUN")
    sun.energy = sun_energy
    sun.angle = math.radians(sun_soft)
    so = bpy.data.objects.new("sun", sun)
    so.rotation_euler = (math.radians(40), math.radians(-25), math.radians(-30))
    sc.collection.objects.link(so)
    return sc


def aim(co, pitch_deg):
    """the camera looks at the model's foot point (0, 0, 0) from `pitch_deg` above the ground, from the front (−y)"""
    p = math.radians(pitch_deg)
    co.location = (0, -30 * math.cos(p), 30 * math.sin(p))
    co.rotation_euler = (math.pi / 2 - p, 0, 0)


def camera(sc, ortho, px, anchor, pitch_deg=CLASSIC):
    """the game's camera: orthographic, `ortho` metres wide, px × px, the foot point at `anchor` of the height (from the top)"""
    cam = bpy.data.cameras.new("cam")
    cam.type = "ORTHO"
    cam.ortho_scale = ortho
    co = bpy.data.objects.new("cam", cam)
    sc.collection.objects.link(co)
    sc.camera = co
    aim(co, pitch_deg)
    cam.shift_y = anchor - 0.5  # (the foot point lies on the camera's axis: it lands at `anchor` from every height)
    sc.render.resolution_x = sc.render.resolution_y = px
    return co


def turn(d, dirs):
    """the model's turn about z (degrees) for direction d of `dirs`"""
    return 90.0 - d * 360.0 / dirs if dirs > 1 else 0.0


def views(dirs, pitches):
    """(row, pitch, turn) of every view, in the sheet's row order"""
    return [(p * dirs + d, pitch, turn(d, dirs)) for p, pitch in enumerate(pitches) for d in range(dirs)]


def render(sc, root, out, frames, posed, dirs=8, pitches=(CLASSIC,), turns=None):
    """renders every frame of every animation in every view: frames = {anim: n}; posed(anim, f, n) sets the pose; turns(d) may
    replace the real turn (a flat model shows a 3/4 view instead of its edge)"""
    os.makedirs(out, exist_ok=True)
    co = sc.camera
    for anim, n in frames.items():
        for f in range(n):
            posed(anim, f, n)
            for row, pitch, ang in views(dirs, pitches):
                aim(co, pitch)
                root.rotation_euler.z = math.radians(turns(row % dirs) if turns else ang)
                sc.render.filepath = os.path.join(out, f"{anim}_{row}_{f}.png")
                bpy.ops.render.render(write_still=True)
    aim(co, CLASSIC)
