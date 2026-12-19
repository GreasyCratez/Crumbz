"""Optional art bake: blender -b -P tools/render_box.py -- --page=face|steps|more|desk [--state=0|1|2] [--draft]
(Blender 5.x), after python tools/desk_wood.py. Results are checked in under tools/chassis/; the MPC build never calls
Blender. All geometry, materials and lighting are original.

--page=desk renders the butcher-block desk by itself; the others the box on it. --state: how the keys and buttons are
lit: 0 = dark, 1 = on (bits cream, buttons in their colour, step types green), 2 = flipped (bits red, step types
yellow, bypass red), 3 = step types red. make_skin.py cuts the lit keys out of the lit plates.
"""
import math
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import face_geom as G  # noqa: E402

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []


def sarg(name, default):
    return next((a.split("=", 1)[1] for a in ARGS if a.startswith("--%s=" % name)), default)


PAGE, STATE, DRAFT = sarg("page", "face"), int(sarg("state", "0")), "--draft" in ARGS
OUT = TOOLS / "chassis"
T = math.radians(G.TILT)

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine = "CYCLES"
scene.cycles.samples = 32 if DRAFT else 260
scene.cycles.use_denoising = True
prefs = bpy.context.preferences.addons["cycles"].preferences
for backend in ("OPTIX", "CUDA", "HIP", "METAL"):
    try:
        prefs.compute_device_type = backend
        prefs.refresh_devices()
        if any(dev.type == backend for dev in prefs.devices):
            for dev in prefs.devices:
                dev.use = dev.type == backend
            scene.cycles.device = "GPU"
            break
    except (TypeError, RuntimeError):
        continue
scene.render.resolution_x, scene.render.resolution_y = G.W, G.H
scene.render.resolution_percentage = 100
scene.render.image_settings.color_mode = "RGB"
scene.world = bpy.data.worlds.new("Soft studio")
scene.world.use_nodes = True
scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.42, 0.42, 0.44, 1)
scene.world.node_tree.nodes["Background"].inputs[1].default_value = 0.40
scene.view_settings.view_transform = "Standard"
scene.view_settings.look = "None"


def srgb(c):
    return tuple(((v / 255.0) / 12.92) if v / 255.0 <= 0.04045 else (((v / 255.0) + 0.055) / 1.055) ** 2.4 for v in c)


def material(name, color, metal=0.0, rough=0.4, coat=0.0, sss=0.0, emit=None, power=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (*color, 1)
    p.inputs["Metallic"].default_value = metal
    p.inputs["Roughness"].default_value = rough
    if coat:
        p.inputs["Coat Weight"].default_value = coat
        p.inputs["Coat Roughness"].default_value = 0.08
    if sss:
        p.inputs["Subsurface Weight"].default_value = sss
        p.inputs["Subsurface Radius"].default_value = (0.08, 0.07, 0.06)
    if emit:
        p.inputs["Emission Color"].default_value = (*emit, 1)
        p.inputs["Emission Strength"].default_value = power
    return m


def grain(mat, scale, strength, dist=0.004):
    """A fine powder-coat texture."""
    nt = mat.node_tree
    n, b = nt.nodes.new("ShaderNodeTexNoise"), nt.nodes.new("ShaderNodeBump")
    n.inputs["Scale"].default_value = scale
    n.inputs["Detail"].default_value = 3
    b.inputs["Strength"].default_value = strength
    b.inputs["Distance"].default_value = dist
    nt.links.new(n.outputs["Fac"], b.inputs["Height"])
    nt.links.new(b.outputs["Normal"], nt.nodes["Principled BSDF"].inputs["Normal"])
    return mat


steel = grain(material("Black powder coat", srgb((33, 32, 33)), 0.0, 0.50, 0.12), 34.0, 0.35)
inlay = grain(material("Inner plate", srgb((31, 30, 32)), 0.0, 0.46, 0.15), 40.0, 0.25)
skirt = material("Knob skirt", (0.016, 0.016, 0.018), 0.0, 0.34, 0.3)
cream = material("Biscuit cap", srgb((232, 208, 164)), 0.0, 0.26, 0.7, 0.05)
alu = material("Aluminium cap", (0.62, 0.62, 0.64), 1.0, 0.27)
nickel = material("Satin nickel", (0.62, 0.61, 0.58), 1.0, 0.30)
rubber = material("Rubber", (0.010, 0.010, 0.011), 0.0, 0.55)
well = material("Well", (0.006, 0.006, 0.007), 0.0, 0.6)
glass = material("Display glass", (0.004, 0.006, 0.010), 0.0, 0.10, 0.6)
smoke = material("Smoked key", srgb((74, 72, 74)), 0.0, 0.28, 0.5, 0.1)
lens = material("Dark lens", srgb((92, 90, 92)), 0.0, 0.20, 0.8, 0.15)
BIT_LIT = {1: material("Key on", srgb((236, 216, 178)), 0.0, 0.3, 0.4, 0.2, srgb((255, 226, 176)), 0.10),
           2: material("Key flipped", srgb((214, 44, 34)), 0.0, 0.3, 0.4, 0.2, srgb((255, 44, 28)), 0.42)}
TYPE_LIT = {1: material("Low pass", srgb((58, 180, 92)), 0.0, 0.3, 0.4, 0.2, srgb((40, 220, 96)), 0.16),
            2: material("Band pass", srgb((226, 160, 36)), 0.0, 0.3, 0.4, 0.2, srgb((255, 170, 20)), 0.10),
            3: material("High pass", srgb((226, 66, 40)), 0.0, 0.3, 0.4, 0.2, srgb((255, 60, 30)), 0.30)}
LIGHTS = {"blue": (70, 150, 255), "amber": (255, 178, 40), "green": (70, 230, 110), "red": (255, 56, 36), "white": (255, 240, 214)}
LMAT = {k: material("Lit " + k, srgb(v), 0.0, 0.25, 0.6, 0.1, srgb(v), 0.75) for k, v in LIGHTS.items()}


def finish(o, name, mat, bevel=0.0, segments=4):
    o.name = name
    o.data.materials.append(mat)
    if bevel:
        mod = o.modifiers.new("Rolled edge", "BEVEL")
        mod.width, mod.segments = bevel, segments
        o.modifiers.new("Machined normals", "WEIGHTED_NORMAL").keep_sharp = True
    return o


def box(name, loc, dims, mat, bevel=0.035, segments=4):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    o = bpy.context.object
    o.dimensions = dims
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return finish(o, name, mat, bevel, segments)


def cyl(name, loc, r, h, mat, bevel=0.012, n=96):
    bpy.ops.mesh.primitive_cylinder_add(vertices=n, radius=r, depth=h, location=loc)
    o = bpy.context.object
    for f in o.data.polygons:
        f.use_smooth = len(f.vertices) == 4
    return finish(o, name, mat, bevel)


def lathe(name, x, y, z0, profile, mat, seg=128):
    bm = bmesh.new()
    loops = [[bm.verts.new((r * math.cos(i * math.tau / seg), r * math.sin(i * math.tau / seg), z)) for i in range(seg)] for z, r in profile]
    for la, lb in zip(loops, loops[1:]):
        for i in range(seg):
            j = (i + 1) % seg
            bm.faces.new((la[i], la[j], lb[j], lb[i]))
    bm.faces.new(loops[-1])
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for f in me.polygons:
        f.use_smooth = len(f.vertices) == 4
    o = bpy.data.objects.new(name, me)
    o.location = (x, y, z0)
    scene.collection.objects.link(o)
    me.materials.append(mat)
    return o


def fluted(name, x, y, z0, r, h, flutes, depth, mat):
    bm = bmesh.new()
    seg = flutes * 6
    prof = [(0, 1.05), (h * 0.12, 1.03), (h * 0.92, 0.965), (h, 0.93)]
    loops = []
    for z, k in prof:
        loops.append([bm.verts.new((r * k * (1 - depth * (0.5 + 0.5 * math.cos(flutes * i * math.tau / seg))) * math.cos(i * math.tau / seg),
                                    r * k * (1 - depth * (0.5 + 0.5 * math.cos(flutes * i * math.tau / seg))) * math.sin(i * math.tau / seg), z)) for i in range(seg)])
    for la, lb in zip(loops, loops[1:]):
        for i in range(seg):
            j = (i + 1) % seg
            bm.faces.new((la[i], la[j], lb[j], lb[i]))
    bm.faces.new(loops[-1])
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for f in me.polygons:
        f.use_smooth = len(f.vertices) == 4
    o = bpy.data.objects.new(name, me)
    o.location = (x, y, z0)
    scene.collection.objects.link(o)
    me.materials.append(mat)
    return o


ZT = G.BOX_H


def mx(px):
    return (px - G.W / 2.0) / G.PPI


def my(py):
    """Screen y of a point on the top face -> model y."""
    return (G.H / 2.0 - py) / (G.PPI * math.cos(T))


# ---- the desk (tools/desk_wood.py)
wood = bpy.data.materials.new("Butcher block")
wood.use_nodes = True
wn = wood.node_tree
wb = wn.nodes["Principled BSDF"]
wtc, wmp = wn.nodes.new("ShaderNodeTexCoord"), wn.nodes.new("ShaderNodeMapping")
wmp.inputs["Location"].default_value = (0.5, 0.5, 0)
wmp.inputs["Scale"].default_value = (1 / 18.0, 1 / 10.0, 1)
wcol, whgt = wn.nodes.new("ShaderNodeTexImage"), wn.nodes.new("ShaderNodeTexImage")
wcol.image = bpy.data.images.load(str(OUT / "desk_albedo.png"))
whgt.image = bpy.data.images.load(str(OUT / "desk_height.png"))
whgt.image.colorspace_settings.name = "Non-Color"
wbump = wn.nodes.new("ShaderNodeBump")
wbump.inputs["Strength"].default_value = 0.22
wbump.inputs["Distance"].default_value = 0.012
wn.links.new(wtc.outputs["Object"], wmp.inputs["Vector"])
wn.links.new(wmp.outputs["Vector"], wcol.inputs["Vector"])
wn.links.new(wmp.outputs["Vector"], whgt.inputs["Vector"])
wn.links.new(wcol.outputs["Color"], wb.inputs["Base Color"])
wn.links.new(whgt.outputs["Color"], wbump.inputs["Height"])
wn.links.new(wbump.outputs["Normal"], wb.inputs["Normal"])
wb.inputs["Roughness"].default_value = 0.55
wb.inputs["Coat Weight"].default_value = 0.10
bpy.ops.mesh.primitive_plane_add(size=80, location=(0, 0, 0))
bpy.context.object.data.materials.append(wood)

if PAGE != "desk":
    x0, y0, x1, y1 = G.BOX
    cx, cy = (mx(x0) + mx(x1)) / 2, (my(y0) + my(y1)) / 2
    bw, bl = mx(x1) - mx(x0), my(y0) - my(y1)
    box("Steel case", (cx, cy, 0.06 + (ZT - 0.06) / 2), (bw, bl, ZT - 0.06), steel, 0.07, 8)
    for sx in (-1, 1):
        cyl("Foot", (cx + sx * (bw / 2 - 0.6), cy - bl / 2 + 0.5, 0.04), 0.3, 0.1, rubber)

    def slab(name, r, z, h, mat, bevel=0.02):
        a, b, c, d = r
        return box(name, ((mx(a) + mx(c)) / 2, (my(b) + my(d)) / 2, z + h / 2), (mx(c) - mx(a), my(b) - my(d), h), mat, bevel)

    for px, py in ((34, 30), (1246, 30), (34, 558), (1246, 558)) if PAGE != "face" else ():
        cyl("Screw", (mx(px), my(py), ZT + 0.010), 0.055, 0.02, nickel, 0.006)
        box("Slot", (mx(px), my(py), ZT + 0.020), (0.075, 0.014, 0.006), well, 0)
    if PAGE == "face":
        a, b, c, d = G.LCD
        slab("Bezel", (a, b, c, d), ZT - 0.01, 0.045, rubber, 0.02)
        slab("Glass", (a + 8, b + 8, c - 8, d - 8), ZT - 0.01, 0.052, glass, 0.008)

    knobs, btns, keys = G.page_parts(PAGE)
    for name, px, py in knobs:
        x, y, R, Rc = mx(px), my(py), G.KNOB_R / G.PPI, G.CAP_R / G.PPI
        cyl("Pot nut", (x, y, ZT + 0.01), R * 0.7, 0.02, nickel, 0.004, 6)
        fluted("Skirt " + name, x, y, ZT + 0.02, R, 0.33, 26, 0.055, skirt)
        cap = cream if name[0] in "ABFM" else alu
        lathe("Cap " + name, x, y, ZT + 0.335, [(0, Rc), (0.03, Rc), (0.042, Rc * 0.97), (0.048, Rc * 0.92), (0.046, Rc * 0.5), (0.045, 0.004)], cap)

    def light_of(name):
        if name == "k0" or name == "D3x":
            return "blue"
        if name in ("k9", "M32"):
            return "red" if STATE == 2 else "green"
        if name in ("k8", "M22"):
            return "white"
        return "amber"

    for name, px, py in btns:
        big = 1.0 if name[0] == "k" else 1.35
        x, y, R = mx(px), my(py), G.BTN_R / G.PPI * big
        lathe("Collar " + name, x, y, ZT, [(0, R * 1.24), (0.05, R * 1.24), (0.065, R * 1.18), (0.065, R * 1.06), (0.02, R * 1.05)], nickel)
        dome = [(0, R), (0.085, R)] + [(0.085 + 0.05 * math.sin(t / 8 * math.pi / 2), R * (0.35 + 0.65 * math.cos(t / 8 * math.pi / 2))) for t in range(1, 9)]
        lathe("Button " + name, x, y, ZT, dome, LMAT[light_of(name)] if STATE else lens)
    for name, kx, ky, kw, kh in keys:
        slab("Well " + name, (kx - 3, ky - 3, kx + kw + 3, ky + kh + 3), ZT - 0.02, 0.026, well, 0.005)
        bit = name.startswith("bit")
        mat = smoke if STATE == 0 else (BIT_LIT[min(STATE, 2)] if bit else TYPE_LIT[STATE])
        o = slab("Key " + name, (kx, ky + 4, kx + kw, ky + kh + 4), ZT - 0.02, 0.22, mat, 0.045)
        o.rotation_euler = (math.radians(2.0), 0, 0)


def area(name, loc, power, color, size, height, aim=(0, 0, 1.0)):
    bpy.ops.object.light_add(type="AREA", location=loc)
    ob = bpy.context.object
    ob.name = name
    ob.rotation_euler = (Vector(aim) - ob.location).to_track_quat("-Z", "Y").to_euler()
    ob.data.energy, ob.data.color = power, color
    ob.data.shape, ob.data.size, ob.data.size_y = "RECTANGLE", size, height


area("Key softbox", (-8.5, 6.5, 13), 2100, (1.0, 0.97, 0.92), 9, 6)
area("Front fill", (1.5, -11, 8.0), 520, (1.0, 0.98, 0.95), 12, 3)
area("Right edge", (11, 2, 6.5), 480, (0.86, 0.92, 1.0), 4, 6)
area("Back strip", (0, 12, 7.0), 520, (1.0, 0.92, 0.82), 12, 1.2)

target = Vector((0, 0, ZT))
bpy.ops.object.camera_add(location=target + Vector((0, -math.sin(T) * 30, math.cos(T) * 30)))
cam = bpy.context.object
cam.rotation_euler = (T, 0, 0)
cam.data.type = "ORTHO"
cam.data.ortho_scale = G.W / G.PPI
scene.camera = cam
name = "desk.png" if PAGE == "desk" else "box_%s_%d.png" % (PAGE, STATE)
scene.render.filepath = str(OUT / name)
bpy.ops.render.render(write_still=True)
