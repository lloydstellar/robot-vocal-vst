"""
The knob of the panel, after the TEMPO knob of a drum machine of 1980: black, a
grained top in a fluted grip on a smooth flange, an orange pointer. Renders its
121 steps and its shadow with Blender 4.0; pack.py then makes assets/knob:

  blender -b -P tools/knob/knob.py -- <folder> 0 120 256 64     the steps
  blender -b -P tools/knob/knob.py -- <folder> 0 -1 256 256     the shadow
  python3 tools/knob/pack.py <folder> assets/knob
"""
import bpy, bmesh, math, sys
out, first, last, px, samples = sys.argv[sys.argv.index("--") + 1:]
first, last, px, samples = int(first), int(last), int(px), int(samples)
STEPS, SWEEP = 120, 300.0
bpy.ops.wm.read_factory_settings(use_empty=True)
S = bpy.context.scene

def lathe(name, profile, seg, flutes=0, depth=0.0, fluted=()):
    """A body of revolution from [profile] (radius, height); the rings in [fluted] get flutes."""
    bm = bmesh.new(); rings = []
    for i, (r, z) in enumerate(profile):
        ring = []
        for s in range(seg):
            a = 2 * math.pi * s / seg
            k = r
            if i in fluted:
                w = 0.5 + 0.5 * math.cos(a * flutes)
                k = r - depth * (1 - w ** 0.55)
            ring.append(bm.verts.new((k * math.cos(a), k * math.sin(a), z)))
        rings.append(ring)
    for a, b in zip(rings, rings[1:]):
        for s in range(seg):
            bm.faces.new((a[s], a[(s + 1) % seg], b[(s + 1) % seg], b[s]))
    bm.faces.new(rings[-1])
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    for p in me.polygons: p.use_smooth = True
    o = bpy.data.objects.new(name, me); S.collection.objects.link(o)
    me.use_auto_smooth = True; me.auto_smooth_angle = math.radians(50)
    return o

def material(name, colour, rough, grain=0.0, scale=60.0, spec=0.5):
    m = bpy.data.materials.new(name); m.use_nodes = True
    n = m.node_tree.nodes; l = m.node_tree.links; b = n["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*colour, 1); b.inputs["Roughness"].default_value = rough
    b.inputs["Specular IOR Level"].default_value = spec
    if grain:
        c = n.new("ShaderNodeTexCoord"); v = n.new("ShaderNodeTexVoronoi"); v.feature = "SMOOTH_F1"
        v.inputs["Scale"].default_value = scale
        nz = n.new("ShaderNodeTexNoise"); nz.inputs["Scale"].default_value = scale * 1.7
        mix = n.new("ShaderNodeMath"); mix.operation = "ADD"
        bump = n.new("ShaderNodeBump"); bump.inputs["Strength"].default_value = grain; bump.inputs["Distance"].default_value = 0.02
        l.new(c.outputs["Object"], v.inputs["Vector"]); l.new(c.outputs["Object"], nz.inputs["Vector"])
        l.new(v.outputs["Distance"], mix.inputs[0]); l.new(nz.outputs["Fac"], mix.inputs[1])
        l.new(mix.outputs[0], bump.inputs["Height"]); l.new(bump.outputs["Normal"], b.inputs["Normal"])
    return m

root = bpy.data.objects.new("knob", None); S.collection.objects.link(root)
black = material("black", (0.021, 0.021, 0.020), 0.40)
grained = material("grained", (0.026, 0.026, 0.025), 0.5, 0.38, 46.0)
orange = material("orange", (0.90, 0.13, 0.012), 0.45, spec=0.3)
# a little light of its own, so the pointer reads as well on the side the lamp does not reach
orange.node_tree.nodes["Principled BSDF"].inputs["Emission Color"].default_value = (0.90, 0.13, 0.012, 1)
orange.node_tree.nodes["Principled BSDF"].inputs["Emission Strength"].default_value = 0.4
# flange, grip (drafted, fluted), top with a rounded edge
flange = lathe("flange", [(1.0, 0), (1.0, .07), (.985, .10), (.96, .115), (.80, .15), (.70, .15)], 256)
grip = lathe("grip", [(.865, .12), (.85, .16), (.80, .56), (.785, .60)], 1152, 48, .040, (0, 1, 2))
top = lathe("top", [(.775, .585), (.768, .625), (.75, .65), (.725, .66), (.70, .655), (.685, .650), (.40, .640), (.02, .636)], 256)
flange.data.materials.append(black); grip.data.materials.append(black); top.data.materials.append(grained)
for o in (flange, grip, top): o.parent = root
# the pointer: an inlaid bar from near the middle over the edge, and a short line on the flange
def bar(x0, x1, w, z0, z1):
    bpy.ops.mesh.primitive_cube_add(size=1, location=((x0 + x1) / 2, 0, (z0 + z1) / 2))
    o = bpy.context.object; o.scale = (x1 - x0, w, z1 - z0); o.data.materials.append(orange)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    m = o.modifiers.new("b", "BEVEL"); m.width = .012; m.segments = 3; o.parent = root
    return o
bar(.30, .775, .088, .55, .672)
bar(.885, .99, .088, .08, .135)

# a last step below 0: the knob's shadow on the panel alone, the same at every turn
shadow_only = last < 0
if shadow_only:
    bpy.ops.mesh.primitive_plane_add(size=20, location=(0, 0, 0)); bpy.context.object.is_shadow_catcher = True
    for o in root.children: o.visible_camera = False

def area(loc, size, power, colour=(1, 1, 1)):
    d = bpy.data.lights.new("l", "AREA"); d.size = size; d.energy = power; d.color = colour
    o = bpy.data.objects.new("l", d); o.location = loc; S.collection.objects.link(o)
    v = -o.location; o.rotation_euler = v.to_track_quat("-Z", "Y").to_euler()
area((-2.2, 3.6, 4.2), 1.6, 330, (1, .97, .92))
area((3.5, 1.0, 2.2), 2.5, 55, (.85, .92, 1))
area((-3.5, -2.5, 1.6), 2.0, 26)
S.world = bpy.data.worlds.new("w"); S.world.use_nodes = True
S.world.node_tree.nodes["Background"].inputs[0].default_value = (.5, .5, .5, 1); S.world.node_tree.nodes["Background"].inputs[1].default_value = .25

cam = bpy.data.cameras.new("c"); cam.type = "ORTHO"; cam.ortho_scale = 2.4
co = bpy.data.objects.new("c", cam); co.location = (0, 0, 10); S.collection.objects.link(co); S.camera = co
S.render.engine = "CYCLES"; S.cycles.device = "CPU"; S.cycles.samples = samples; S.cycles.use_denoising = False
S.cycles.max_bounces = 2; S.render.film_transparent = True; S.render.use_persistent_data = True
S.render.resolution_x = S.render.resolution_y = px; S.view_settings.view_transform = "Standard"
S.render.image_settings.file_format = "PNG"; S.render.image_settings.color_mode = "RGBA"
for f in ([0] if shadow_only else range(first, last + 1)):
    root.rotation_euler = (0, 0, math.radians(90 + SWEEP / 2 - SWEEP * f / STEPS))
    S.render.filepath = f"{out}/shadow.png" if shadow_only else f"{out}/knob_{f:03d}.png"
    bpy.ops.render.render(write_still=True)
