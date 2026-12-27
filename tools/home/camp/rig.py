"""Blender helpers the camp's scenes share: camera, sky, lights, ridges."""

import math
import random

import bpy
from mathutils import Vector

FIRE = Vector((1.55, 0.0, 0.0))


def principled(name, colour, rough=0.8, emit=None, strength=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    b.inputs["Base Color"].default_value = (*colour, 1)
    b.inputs["Roughness"].default_value = rough
    if emit:
        b.inputs["Emission Color"].default_value = (*emit, 1)
        b.inputs["Emission Strength"].default_value = strength
    return m


def multilayer(path):
    """Write depth, normals, object ids and paint colour beside the light."""
    layer = bpy.context.view_layer
    layer.use_pass_z = layer.use_pass_normal = True
    layer.use_pass_diffuse_color = layer.use_pass_object_index = True
    im = bpy.context.scene.render.image_settings
    if hasattr(im, "media_type"):
        im.media_type = "MULTI_LAYER_IMAGE"
    im.file_format = "OPEN_EXR_MULTILAYER"
    im.color_depth = "16"
    render(path)


def ground_height(x, y):
    """Flat where people sit, broken ground beyond."""
    d = math.hypot(x - FIRE.x, (y - 0.5) * 0.9)
    k = min(1.0, max(0.0, (d - 4.5) / 9.0))
    return (0.028 * math.sin(x * 2.3 + 1.1) * math.cos(y * 1.9) +
            k * (0.5 * math.sin(x * 0.35 + 0.8) * math.sin(y * 0.28) +
                 0.22 * math.sin(x * 0.9 + y * 0.6)))


def lamp(name, kind, at, colour, watts, size=0.2, aim=None, group="night"):
    d = bpy.data.lights.new(name, kind)
    d.color, d.energy = colour, watts
    if kind == "SUN":
        d.angle = size
    elif kind == "AREA":
        d.size = size
    else:
        d.shadow_soft_size = size
    o = bpy.data.objects.new(name, d)
    bpy.context.scene.collection.objects.link(o)
    o.location = at
    if aim is not None:
        o.rotation_euler = (Vector(aim) - Vector(at)).to_track_quat("-Z", "Y").to_euler()
    o.lightgroup = group
    return o


def ridge(y, base, tall, colour, seed, x0=-90, x1=100):
    """A mountain line far behind, one flat colour: distance as a shape."""
    r = random.Random(seed)
    n = 220
    phases = [(r.uniform(0, 6.28), 0.05 * 1.9 ** k, 0.55 ** k) for k in range(6)]
    top = []
    for i in range(n + 1):
        x = x0 + (x1 - x0) * i / n
        h = sum(a * (1 - 2 * abs(math.sin(x * f + p))) for p, f, a in phases)
        top.append((x, y, base + tall * (0.6 + 0.4 * h)))
    vs = top + [(x, y, -6) for x, _, _ in top]
    fs = [(i, i + 1, n + 2 + i, n + 1 + i) for i in range(n)]
    me = bpy.data.meshes.new("ridge")
    me.from_pydata(vs, [], fs)
    o = bpy.data.objects.new("ridge", me)
    bpy.context.scene.collection.objects.link(o)
    m = principled("ridge", (0, 0, 0), 1.0, emit=colour, strength=1.0)
    me.materials.append(m)
    o.lightgroup = "night"
    o.visible_shadow = False
    return o


def sky():
    w = bpy.data.worlds.new("sky")
    bpy.context.scene.world = w
    w.use_nodes = True
    w.lightgroup = "night"
    nt = w.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputWorld")
    bg = nt.nodes.new("ShaderNodeBackground")
    co = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    e = ramp.color_ramp.elements
    e[0].position, e[0].color = 0.0, (0.085, 0.062, 0.120, 1)
    e[1].position, e[1].color = 0.62, (0.0022, 0.0040, 0.013, 1)
    mid = ramp.color_ramp.elements.new(0.20)
    mid.color = (0.016, 0.022, 0.062, 1)
    nt.links.new(co.outputs["Generated"], sep.inputs[0])
    nt.links.new(sep.outputs["Z"], ramp.inputs[0])
    nt.links.new(ramp.outputs[0], bg.inputs[0])
    nt.links.new(bg.outputs[0], out.inputs[0])


def camera():
    c = bpy.data.cameras.new("cam")
    c.lens = 37
    c.sensor_width = 36
    c.dof.use_dof = True
    c.dof.focus_distance = 8.6
    c.dof.aperture_fstop = 2.2
    o = bpy.data.objects.new("cam", c)
    bpy.context.scene.collection.objects.link(o)
    o.location = (0.0, -8.3, 1.62)
    o.rotation_euler = (Vector((0.42, 2.0, 1.50)) - o.location).to_track_quat(
        "-Z", "Y").to_euler()
    bpy.context.scene.camera = o
    return o


def settings(w, h, samples):
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = samples
    sc.cycles.use_denoising = True
    sc.cycles.denoiser = "OPENIMAGEDENOISE"
    sc.cycles.max_bounces = 5
    sc.cycles.sample_clamp_indirect = 4
    sc.cycles.seed = 3
    sc.render.resolution_x, sc.render.resolution_y = w, h
    sc.render.resolution_percentage = 100
    sc.render.use_persistent_data = True
    sc.view_settings.view_transform = "Filmic"
    sc.view_settings.look = "Medium High Contrast"
    sc.view_settings.exposure = 0.75
    sc.render.image_settings.file_format = "PNG"


def render(path):
    bpy.context.scene.render.filepath = path
    bpy.ops.render.render(write_still=True)
