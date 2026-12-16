"""Пистолет ROOFRUN: последовательности кадров → пиксель-арт (превью). Аргументы: корень RoofrunArena/, выход."""
import sys, os, math, json
sys.path.insert(0, os.path.dirname(__file__))
import bpy, mathutils, numpy as np
import rr_render as RR, rr_unity as U, rr_pixel as PX
from PIL import Image
R = sys.argv[1]; OUT = sys.argv[2]; os.makedirs(OUT, exist_ok=True)
W = R + 'Demo/WeaponRigs/'; P = W + 'Pilot/'
rig = RR.Rig(R, W + 'pistol_FPSMC.prefab', R + 'Demo/Arms/SK_RoofrunArms_Manny.fbx', R + 'Kit/Art/Weapons/pistol/v2/pistol_v2.fbx')
def mat(name, src, rough):
    m = bpy.data.materials.new(name); m.use_nodes = True
    b = m.node_tree.nodes['Principled BSDF']
    if isinstance(src, str):
        t = m.node_tree.nodes.new('ShaderNodeTexImage'); t.image = bpy.data.images.load(src)
        m.node_tree.links.new(t.outputs['Color'], b.inputs['Base Color'])
    else:
        b.inputs['Base Color'].default_value = src
    b.inputs['Roughness'].default_value = rough
    return m
glove = mat('glove', R + 'Kit/Art/Arms/glove_base.png', 0.7)
sleeve = mat('sleeve', (0.16, 0.17, 0.12, 1), 0.9)
metal = mat('metal', (0.55, 0.55, 0.57, 1), 0.35)
gun = mat('gun', R + 'Kit/Art/Weapons/pistol/v2/pistol_v2_base.jpg', 0.45)
am = rig.arms_mesh.data
for i, m in enumerate(am.materials):
    am.materials[i] = {'Glove': glove, 'Sleeve': sleeve}.get(m.name, metal)
for n, (o, f, ml) in rig.parts.items():
    for i in range(len(o.data.materials)): o.data.materials[i] = gun
# DEVLOG #055: без наклона — ствол сходится в прицел (в покое Unity он смотрит прямо вперёд, ±2°); камера
# ниже и дальше, чтобы видна была рука; угол 48°
rig.camera(48.0, (0.0, -0.02, -0.08), 0.0)
sc = bpy.context.scene
sc.render.engine = 'CYCLES'; sc.cycles.samples = 32; sc.cycles.use_denoising = False
sc.render.resolution_x = 1704; sc.render.resolution_y = 960
sc.render.film_transparent = True
sc.world = bpy.data.worlds.new('w'); sc.world.use_nodes = True
sc.world.node_tree.nodes['Background'].inputs['Strength'].default_value = 0.45
def light(name, energy, d):
    l = bpy.data.lights.new(name, 'SUN'); l.energy = energy
    o = bpy.data.objects.new(name, l); sc.collection.objects.link(o)
    o.rotation_euler = mathutils.Vector(d).normalized().to_track_quat('-Z', 'Y').to_euler()
light('key', 3.4, (-0.45, -0.75, 0.5)); light('fill', 1.0, (0.6, -0.2, 0.8)); light('rim', 1.4, (0.0, -0.3, -1.0))
arms, body, mag = rig.pf.find('Arms'), rig.pf.find('PackBody'), rig.pf.find('PackMag')
cache = {}
def C(n):
    if n not in cache: cache[n] = U.Clip(P + n + '.anim')
    return cache[n]
def smooth(x):
    x = min(1.0, max(0.0, x))
    return x * x * (3 - 2 * x)
def seq(arms_clip, body_clip=None, mag_clip=None, times=None, n=8, lower=0.0, ease=0.3):
    """lower — насколько опустить руки в середине клипа (м), плавно за ease с начала и до конца"""
    c = C(arms_clip)
    ts = times if times is not None else [c.length * k / n for k in range(n)]
    out = []
    for t in ts:
        L = [(arms, c, t)]
        if body_clip: L.append((body, C(body_clip), t))
        if mag_clip: L.append((mag, C(mag_clip), t))
        out.append((L, lower * smooth(t / ease) * smooth((c.length - t) / ease)))
    return out
S = {
    'equip':   seq('pistol_Equip_arms', 'pistol_Equip_body', n=6),
    'idle':    seq('pistol_Idle_arms', n=6),
    'fire':    seq('pistol_Fire_shot', 'pistol_Fire_body', times=[0.0, 0.03, 0.06, 0.1, 0.16, 0.26, 0.4]),
    'firelast':seq('pistol_Fire_shot', 'pistol_FireLast_body', times=[0.06, 0.4]),
    'reload':  seq('pistol_ReloadEmpty_arms', 'pistol_ReloadEmpty_body', 'pistol_ReloadEmpty_mag', n=14, lower=0.07),
    'reloadt': seq('pistol_ReloadTactical_arms', None, 'pistol_ReloadTactical_mag', n=12, lower=0.07),
    'inspect': seq('pistol_Inspect_Twirl', n=10, lower=0.05),
}
raw = {}
for name, frames in S.items():
    raw[name] = []
    for k, (L, low) in enumerate(frames):
        rig.apply(L, low)
        p = OUT + '/raw_%s_%02d.png' % (name, k)
        sc.render.filepath = p
        bpy.ops.render.render(write_still=True)
        raw[name].append(PX.down4(Image.open(p)))
    print('[rr] %s: %d frames' % (name, len(frames)))
allf = [f for v in raw.values() for f in v]
sty = PX.stylize(allf, colors=40)
k = 0
meta = {}
for name, v in raw.items():
    meta[name] = []
    for j in range(len(v)):
        fn = OUT + '/px_%s_%02d.png' % (name, j)
        sty[k].save(fn); meta[name].append(fn); k += 1
json.dump(meta, open(OUT + '/frames.json', 'w'), indent=1)
print('[rr] done', k)
