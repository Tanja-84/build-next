"""rr_guns.py — кадры стволов пака ROOFRUN для игры (M15.8, DEVLOG #058): SMG VX-9, винтовка GRD-7, КР-47, снайперская
LONGSHOT, пистолет P-19, дробовик BREACH-12. Один ствол за запуск (риг — rr_gun.GunRig).

Аргументы: корень RoofrunArena/, ствол (smg, rifle, kr47, sniper, p19, shotgun), каталог вывода, [--only посл,посл]
[--preview]. Вывод — как у rr_game.py: raw_<ствол>_<посл>_<kk>.png (1704×960, прозрачный фон) и meta_<ствол>_<посл>.json
(время клипа, дуло и окно выброса на экране, вспышка, гильза).

Камера: глаз рига (начало координат префаба), взгляд вдоль +Z без наклона — линия ствола сходится в прицел; у винтовок
угол обзора 56° и камера на 1,5 см выше и на 5 см дальше (ствол ниже, у нижнего края кадра), у P-19 — как у пистолета
(48°, на 2 см ниже и на 8 см дальше). Перезарядка и осмотр подносят ствол к лицу: риг на это время опускается на 4 см
(вход и выход по 0,3 с). Последовательности и их длины в игре — game/scripts/weapons.lua."""
import sys, os, math, json
sys.path.insert(0, os.path.dirname(__file__))
import bpy, mathutils, numpy as np
from bpy_extras.object_utils import world_to_camera_view
import rr_gun as GR, rr_unity as U, rr_render as RR

R, GUN, OUT = sys.argv[1], sys.argv[2], sys.argv[3]
os.makedirs(OUT, exist_ok=True)
ONLY = set(sys.argv[sys.argv.index('--only') + 1].split(',')) if '--only' in sys.argv else None
PREVIEW = '--preview' in sys.argv

rig = GR.GunRig(R, GUN)
SG = GUN == 'shotgun'
PRE = 'SHOTGUN4' if SG else GUN
P = R + ('Demo/WeaponRigs/Shotgun/Own/' if SG else 'Demo/WeaponRigs/Pilot/')


def mat(name, src, rough, metal=0.0):
    m = bpy.data.materials.new(name); m.use_nodes = True
    b = m.node_tree.nodes['Principled BSDF']
    if isinstance(src, str):
        t = m.node_tree.nodes.new('ShaderNodeTexImage'); t.image = bpy.data.images.load(src)
        m.node_tree.links.new(t.outputs['Color'], b.inputs['Base Color'])
    else:
        b.inputs['Base Color'].default_value = src
    b.inputs['Roughness'].default_value = rough
    b.inputs['Metallic'].default_value = metal
    return m


glove = mat('glove', R + 'Kit/Art/Arms/glove_base.png', 0.7)
sleeve = mat('sleeve', (0.16, 0.17, 0.12, 1), 0.9)
metal = mat('metal', (0.55, 0.55, 0.57, 1), 0.35)
gunm = mat('gun', rig.tex, 0.45)
brass = mat('brass', (0.95, 0.68, 0.22, 1), 0.4)
shell = mat('shell', (0.75, 0.10, 0.08, 1), 0.5)
me = rig.arms_mesh.data
for i, m in enumerate(me.materials):
    me.materials[i] = {'Glove': glove, 'Sleeve': sleeve}.get(m.name.split('.')[0], metal)
for n, (o, f, ml) in rig.parts.items():
    if not o.data.materials:
        o.data.materials.append(gunm)
    for i in range(len(o.data.materials)):
        o.data.materials[i] = gunm
# гильза: латунь (у дробовика — красная пластиковая гильза 12 калибра); у VX-9 (электрический) — нет
CASE = {'p19': (0.0045, 0.019), 'rifle': (0.0050, 0.045), 'kr47': (0.0055, 0.039), 'sniper': (0.0065, 0.068),
        'shotgun': (0.0095, 0.060)}.get(GUN)
case = None
# DEVLOG #065: стекло коллиматора (часть Lens у GRD-7 и VX-9) — в паке шейдер RedDotGlass: почти прозрачное стекло и
# точка на оси прицела «на бесконечности». У глаза (кадры прицеливания) стекло — holdout: в игре сквозь него виден
# мир, а точку рисует rr_gtiles.py там, где на экран падает ось гнезда прицела (meta 'dot')
holdout = bpy.data.materials.new('lens_holdout'); holdout.use_nodes = True
_nt = holdout.node_tree
for _n in list(_nt.nodes):
    if _n.type != 'OUTPUT_MATERIAL':
        _nt.nodes.remove(_n)
_nt.links.new(_nt.nodes.new('ShaderNodeHoldout').outputs[0], _nt.nodes['Material Output'].inputs['Surface'])
LENS = rig.parts['Lens'][0] if 'Lens' in rig.parts else None
if CASE:
    bpy.ops.mesh.primitive_cylinder_add(vertices=12, radius=CASE[0], depth=CASE[1])
    case = bpy.context.active_object; case.data.materials.append(shell if SG else brass)

FOV, OFF = (48.0, (0.0, -0.02, -0.08)) if GUN == 'p19' else (56.0, (0.0, 0.015, -0.05))
cam = rig.camera(FOV, OFF, 0.0)
# прицеливание (DEVLOG #060): камера — в глаз (без сдвига), угол — aimViewModelFov ствола пака (как ADS-камера пака)
_asset = R + ('Demo/WeaponRigs/Shotgun/shotgun_ufps_kit.asset' if SG else 'Demo/WeaponRigs/%s_FPSMC.asset' % GUN)
_m = __import__('re').search(r'aimViewModelFov: ([0-9.]+)', open(_asset, encoding='utf-8').read()) if os.path.exists(_asset) else None
AFOV = float(_m.group(1)) if _m else FOV
CAM0 = cam.matrix_world.copy()


def set_cam(a):
    cam.data.angle = math.radians(FOV + (AFOV - FOV) * a)
    M = CAM0.copy()
    M[0][3], M[1][3], M[2][3] = -OFF[0] * (1 - a), OFF[1] * (1 - a), OFF[2] * (1 - a)
    cam.matrix_world = M
sc = bpy.context.scene
sc.render.engine = 'CYCLES'; sc.cycles.samples = 8 if PREVIEW else 32; sc.cycles.use_denoising = False
sc.render.resolution_x, sc.render.resolution_y = (426, 240) if PREVIEW else (1704, 960)
sc.render.film_transparent = True
sc.world = bpy.data.worlds.new('w'); sc.world.use_nodes = True
sc.world.node_tree.nodes['Background'].inputs['Strength'].default_value = 0.45


def light(name, energy, d):
    l = bpy.data.lights.new(name, 'SUN'); l.energy = energy
    o = bpy.data.objects.new(name, l); sc.collection.objects.link(o)
    o.rotation_euler = mathutils.Vector(d).normalized().to_track_quat('-Z', 'Y').to_euler()


light('key', 3.4, (-0.45, -0.75, 0.5)); light('fill', 1.0, (0.6, -0.2, 0.8)); light('rim', 1.4, (0.0, -0.3, -1.0))

cache = {}


def clip(n):
    p = P + n + '.anim'
    if not os.path.exists(p):
        return None
    if n not in cache:
        cache[n] = U.Clip(p)
    return cache[n]


def smooth(x):
    x = min(1.0, max(0.0, x)); return x * x * (3 - 2 * x)


def lin(length, n, end=False):
    return [length * k / ((n - 1) if end else n) for k in range(n)]


def layers(state, t, extra=()):
    """Слои клипов состояния: руки, ствол пака (body / gun), магазин пака."""
    if SG:
        L = [(rig.arms_go, clip('%s_%s_arms' % (PRE, state)), t)]
        g = clip('%s_%s_gun' % (PRE, state))
        if g: L.append((rig.body, g, t))
        return L + list(extra)
    an = '%s_%s' % (PRE, state) if state.startswith('Inspect') else '%s_%s_%s' % (PRE, state, 'shot' if state.startswith('Fire') and state != 'FireLast' else 'arms')
    a = clip(an) or clip('%s_Fire_shot' % PRE)
    L = [(rig.arms_go, a, t)]
    b = clip('%s_%s_body' % (PRE, state))
    if b: L.append((rig.body, b, t))
    m = clip('%s_%s_mag' % (PRE, state))
    if m: L.append((rig.magn, m, t))
    return L + list(extra)


def seq(state, times, lower=0.0, ease=0.3, shot=False, length=None, extra=(), track=None):
    L = length or rig.states.get(state, (1.0, False))[0]
    return [dict(state=track or state, t=t, layers=layers(state, t, extra), shot=shot,
                 lower=lower * smooth(t / ease) * smooth((L - t) / ease)) for t in times]


def length(state):
    return rig.states.get(state, (1.0, False))[0]


FIRE_T = [0.0, 0.017, 0.033, 0.05, 0.083, 0.117, 0.167, 0.25]
INSPECT = {'smg': 'Inspect_Sides', 'rifle': 'Inspect_Check', 'kr47': 'Inspect_Check', 'sniper': 'Inspect_Rail',
           'p19': 'Inspect_Twirl'}
LOW = 0.04
SEQ = {}
if SG:
    SEQ['equip'] = seq('Equip', lin(length('Equip'), 10, True))
    SEQ['idle'] = seq('Idle', lin(length('Idle'), 6))
    # выстрел и накачка одной последовательностью: отдача (0…0,25 с клипа Fire), затем Pump (0,9 с, у пака ×1,2)
    SEQ['fire'] = seq('Fire', FIRE_T, shot=True) + seq('Pump', lin(0.9, 9))
    SEQ['reload_start'] = seq('ReloadStart', lin(length('ReloadStart'), 6))
    SEQ['reload_insert'] = seq('ReloadInsert', lin(length('ReloadInsert'), 8))
    SEQ['reload_end'] = seq('ReloadEnd', lin(length('ReloadEnd'), 7, True))
    SEQ['pump'] = seq('Pump', lin(0.9, 9, True))
else:
    fps_r = 10 if GUN == 'p19' else 6
    SEQ['equip'] = seq('Equip', lin(length('Equip'), 10 if GUN != 'p19' else 8, True))
    SEQ['idle'] = seq('Idle', lin(length('Idle'), 6))
    SEQ['fire'] = seq('Fire', FIRE_T + ([0.35, 0.5] if GUN == 'p19' else []), shot=True)
    if GUN == 'p19':
        last = length('FireLast')
        SEQ['idle_empty'] = [dict(f, layers=f['layers'] + [(rig.body, clip('p19_FireLast_body'), last)]) for f in seq('Idle', lin(length('Idle'), 6))]
        SEQ['fire_last'] = [dict(f, layers=[(rig.arms_go, clip('p19_Fire_shot'), f['t']), (rig.body, clip('p19_FireLast_body'), min(f['t'], last))])
                            for f in seq('Fire', FIRE_T, shot=True)]
    rt, re_ = length('ReloadTactical'), length('ReloadEmpty')
    SEQ['reload'] = seq('ReloadTactical', lin(rt, max(8, round(rt * fps_r))), lower=LOW)
    SEQ['reload_empty'] = seq('ReloadEmpty', lin(re_, max(8, round(re_ * fps_r))), lower=LOW)
    ins = INSPECT[GUN]
    SEQ['inspect'] = seq(ins, lin(length(ins), round(length(ins) * 5)), lower=LOW)


def screen(p_unity):
    v = (-p_unity[0], p_unity[1], p_unity[2])
    c = world_to_camera_view(sc, cam, mathutils.Vector(v))
    return [round(c.x, 5), round(1.0 - c.y, 5), round(c.z, 4)]


SHELL = SG and 'ShellProp' in rig.parts
SHELL_AT = float(rig.aw.get('shellInsertAt', 0.29)) * length('ReloadInsert') if SG else 0.0
MX3 = np.diag([-1.0, 1.0, 1.0])
# прицеливание (DEVLOG #060): к глазу (4 кадра), у глаза (4), выстрел у глаза (8) — тайлы с 4096 (rr_gtiles.py)
# (к глазу — поза Idle, сдвинутая к линии взгляда со сглаживанием, как ads пака; у глаза — клипы AimIdle и FireAim)
AIM_T = [smooth(a) for a in (0.2, 0.42, 0.64, 0.84)]
SEQ['aim_in'] = [dict(f, aim=a) for f, a in zip(seq('Idle', [0.0] * 4), AIM_T)]
SEQ['aim'] = [dict(f, aim=1.0) for f in seq('AimIdle', lin(length('AimIdle'), 4))]
SEQ['aim_fire'] = [dict(f, aim=1.0) for f in seq('FireAim', FIRE_T, shot=True)]
if SG:   # дробовик: выстрел у глаза и накачка у глаза
    SEQ['aim_fire'] += [dict(f, aim=1.0) for f in seq('PumpAim', lin(0.9, 9))]

for name, frames in SEQ.items():
    if ONLY and name not in ONLY:
        continue
    meta, shot0 = [], None
    for k, fr in enumerate(frames):
        set_cam(fr.get('aim', 0.0))
        w = rig.apply(fr['layers'], fr['state'], fr['t'], lower=fr['lower'], aim=fr.get('aim', 0.0))
        if SHELL:
            # патрон в левой руке (как WeaponHolder: ShellProp на ладони) — пока не вставлен (shellInsertAt клипа)
            o, f, _ = rig.parts['ShellProp']
            in_hand = fr['state'] == 'ReloadInsert' and fr['t'] < SHELL_AT
            o.hide_render = not in_hand
            if in_hand:
                # между кончиками большого и указательного пальцев, вдоль ствола (как в окне заряжания)
                tips = [rig.pf.find(n, under=rig.handL) for n in ('thumb_03_l', 'index_03_l')]
                tgt = np.mean([w[x][:3, 3] for x in tips if x], axis=0)
                c = w[f] @ np.r_[np.diag([-1.0, 1.0, 1.0]) @ rig.parts['ShellProp'][2].mean(0), 1]
                w[f] = w[f].copy(); w[f][:3, 3] += tgt - c[:3]
        rig.deform(w)
        m = {'t': round(fr['t'], 4), 'state': fr['state']}
        if rig.muzzle: m['muzzle'] = screen(w[rig.muzzle][:3, 3])
        if LENS is not None:                       # DEVLOG #065: у глаза — стекло насквозь, точка на оси прицела
            LENS.data.materials[0] = holdout if fr.get('aim', 0.0) > 0.0 else gunm
            if fr.get('aim', 0.0) > 0.0 and rig.aim_socket:
                m['dot'] = screen(w[rig.aim_socket][:3, 3] + 100.0 * rig.rot3(w, rig.aim_socket)[:, 2])
        if rig.eject: m['eject'] = screen(w[rig.eject][:3, 3])
        if case is not None:
            case.hide_render = True
        if fr['shot']:
            m['flash'] = 1 if fr['t'] < 0.01 else (2 if fr['t'] < 0.03 else 0)
            if case is not None and not SG and rig.eject:
                if shot0 is None:
                    shot0 = (np.array((-w[rig.eject][0, 3], w[rig.eject][1, 3], w[rig.eject][2, 3])), MX3 @ rig.rot3(w, rig.eject) @ MX3)
                tc = fr['t'] - 0.02
                if tc > 0:
                    p0, R0 = shot0
                    v = np.array([-2.7, 1.9, -0.3]); g = np.array([0, -9.81, 0])
                    p = p0 + v * tc + 0.5 * g * tc * tc
                    c = world_to_camera_view(sc, cam, mathutils.Vector(p))
                    if -0.1 < c.x < 1.1 and -0.1 < c.y < 1.1:
                        ang = 2 * math.pi * 14 * tc
                        Rm = R0 @ RR._axis_angle(np.array([0.0, 0.0, 1.0]), math.pi / 2) @ RR._axis_angle(np.array([1.0, 0, 0]), ang)
                        M = np.eye(4); M[:3, :3] = Rm; M[:3, 3] = p
                        case.matrix_world = mathutils.Matrix(M.tolist())
                        case.hide_render = False
                        m['case'] = [round(c.x, 4), round(1 - c.y, 4)]
        p = OUT + '/raw_%s_%s_%02d.png' % (GUN, name, k)
        sc.render.filepath = p
        bpy.ops.render.render(write_still=True)
        meta.append(m)
    json.dump(meta, open(OUT + '/meta_%s_%s.json' % (GUN, name), 'w'), indent=1)
    print('[rr] %s %s: %d frames' % (GUN, name, len(meta)), flush=True)
print('[rr] done', GUN, flush=True)
