"""rr_gun.py — риг любого ствола пака ROOFRUN (M15.8, DEVLOG #058): руки Manny на клипах пака и наш ствол.

Префабы `<ствол>_FPSMC.prefab` (и `shotgun_ufps_kit.prefab`) держат: руки пака (кости Manny), «чужой» анимированный
ствол пака (PackBody, PackMag — в Unity скрыты), наш ствол (Gun и его детали) и компонент PackRigAdapter, который
после клипов сажает наш ствол на руки. Здесь — его перенос (логика своя, по описанию полей и поведения):
  - магазин следует за магазином пака (в гнезде — по оси нашего гнезда, в руке — на месте магазина пака);
  - помпа и затвор — по ходу затвора пака (boltScale, pumpScale), у затворных — рукоять (lift);
  - «повторители» (followers): наша деталь копирует движение кости пака 1:1;
  - левая рука — на наше цевьё (gripL) двухзвенным IK; в «свободных» состояниях (перезарядка, достать, осмотр) рука
    своя, к концу клипа (68…97 %) переходит на цевьё; дорожки касаний (tracks, запечены в префабе по кадрам клипа) ведут
    ладонь на наши настоящие детали (рукоять затвора, магазин, защёлку) и двигают затвор;
  - у дробовика рука держится за цевьё, пока ладонь клипа рядом с цевьём пака (packGripL, 5…11 см).
Сглаживания по времени (пружины Unity) нет: кадр — функция (состояние, время клипа), как Preview() в Unity.
Скрутка предплечья — rr_render.twist_fix (после IK).

Используется: r = GunRig(R, 'smg'); world = r.apply('Idle', t); r.screen(...)"""
import os, re, math
import numpy as np
import bpy, mathutils
import yaml
import rr_unity as U
import rr_render as RR

MX = RR.MX
W = 'Demo/WeaponRigs/'
GUNS = {
    # имя: (префаб, FBX ствола, текстура, корень сетки FBX)
    'pistol': (W + 'pistol_FPSMC.prefab', 'Kit/Art/Weapons/pistol/v2/pistol_v2.fbx', 'Kit/Art/Weapons/pistol/v2/pistol_v2_base.jpg'),
    'smg':    (W + 'smg_FPSMC.prefab', 'Kit/Art/Weapons/smg/v2/smg_v2.fbx', 'Kit/Art/Weapons/smg/v2/smg_v2_base.jpg'),
    'rifle':  (W + 'rifle_FPSMC.prefab', 'Kit/Art/Weapons/rifle/v2/rifle_v2.fbx', 'Kit/Art/Weapons/rifle/v2/rifle_v2_base.jpg'),
    'kr47':   (W + 'kr47_FPSMC.prefab', 'Kit/Art/Weapons/kr47/kr47.fbx', 'Kit/Art/Weapons/kr47/kr47_base.jpg'),
    'sniper': (W + 'sniper_FPSMC.prefab', 'Kit/Art/Weapons/sniper/v2/sniper_v2.fbx', 'Kit/Art/Weapons/sniper/v2/sniper_v2_base.jpg'),
    'p19':    (W + 'p19_FPSMC.prefab', 'Kit/Art/Weapons/p19/p19.fbx', 'Kit/Art/Weapons/p19/p19_base.jpg'),
    'shotgun': (W + 'Shotgun/shotgun_ufps_kit.prefab', 'Kit/Art/Weapons/shotgun/v2/shotgun_v2.fbx', 'Kit/Art/Weapons/shotgun/v2/shotgun_v2_base.jpg'),
}


def _yaml_mono(pf, cls):
    for fid, (c, b) in pf.objs.items():
        if c == '114' and re.search(r'm_EditorClassIdentifier: [^\n]*\b' + cls + r'\b', b):
            return yaml.safe_load(b[b.index('MonoBehaviour:'):])['MonoBehaviour']
    return None


def _v(d, n=3):
    if d is None:
        return np.zeros(n)
    return np.array([float(d[k]) for k in ('x', 'y', 'z', 'w')[:n]])


def _q(d):
    return _v(d, 4) if d is not None else np.array([0.0, 0.0, 0.0, 1.0])


def _ref(pf, d):
    f = str(d['fileID']) if isinstance(d, dict) and d.get('fileID') else None
    return f if f in pf.tf else None


def _ss(x):
    x = min(1.0, max(0.0, x))
    return x * x * (3 - 2 * x)


def _il(a, b, x):
    return 0.0 if b == a else min(1.0, max(0.0, (x - a) / (b - a)))


def _norm(v):
    n = np.linalg.norm(v)
    return v / n if n > 1e-12 else v


def _from_to(a, b):
    """Поворот (3×3), переводящий направление a в b (как Quaternion.FromToRotation)."""
    a = _norm(a); b = _norm(b)
    c = float(np.dot(a, b))
    if c > 1 - 1e-12:
        return np.eye(3)
    if c < -1 + 1e-12:
        ax = np.cross(a, (1.0, 0.0, 0.0))
        if np.linalg.norm(ax) < 1e-6:
            ax = np.cross(a, (0.0, 1.0, 0.0))
        return RR._axis_angle(_norm(ax), math.pi)
    ax = np.cross(a, b)
    return RR._axis_angle(_norm(ax), math.atan2(np.linalg.norm(ax), c))


def _qslerp(a, b, t):
    a = np.array(a, float); b = np.array(b, float)
    d = float(np.dot(a, b))
    if d < 0:
        b = -b; d = -d
    if d > 0.9995:
        r = a + t * (b - a)
        return r / np.linalg.norm(r)
    th = math.acos(d)
    return (math.sin((1 - t) * th) * a + math.sin(t * th) * b) / math.sin(th)


def _mslerp(A, B, t):
    """Сферическая интерполяция поворотов-матриц 3×3."""
    q = _qslerp(RR._mat_quat(A), RR._mat_quat(B), t)
    return U.quat_mat(q)


def _vslerp(a, b, t):
    la, lb = np.linalg.norm(a), np.linalg.norm(b)
    if la < 1e-9 or lb < 1e-9:
        return a + (b - a) * t
    ua, ub = a / la, b / lb
    c = max(-1.0, min(1.0, float(np.dot(ua, ub))))
    th = math.acos(c)
    if th < 1e-6:
        return a + (b - a) * t
    u = (math.sin((1 - t) * th) * ua + math.sin(t * th) * ub) / math.sin(th)
    return u * (la + (lb - la) * t)


class _ArmsSkin(RR.Skin):
    """Руки на иерархии префаба ствола: позы — в пространстве префаба (камера в его начале координат)."""
    def rel(self, world):
        return world


class GunRig:
    def __init__(self, root, name):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        self.R, self.name = root, name
        prefab, fbx, tex = GUNS[name]
        self.tex = root + tex
        self.pf = pf = U.Prefab(root + prefab)
        self.arms_go = pf.find('Arms')
        aw = _yaml_mono(pf, 'AnimatedWeapon')
        ad = _yaml_mono(pf, 'PackRigAdapter')
        self.aw, self.ad = aw, ad
        # наш ствол — gunFrame адаптера (у дробовика снаружи — анимированный ствол пака, тоже «Gun»)
        self.gun = _ref(pf, ad.get('gunFrame')) or pf.find('Gun')
        # руки: скин Manny на костях под Arms, позы — в пространстве префаба (глаз — начало координат)
        self.skin = _ArmsSkin(pf, root + 'Demo/Arms/SK_RoofrunArms_Manny.fbx', self.arms_go, None)
        self.arms_mesh = self.skin.mesh
        # ствол: сетки FBX по именам узлов префаба (корень сетки — Gun)
        before = set(bpy.data.objects)
        bpy.ops.import_scene.fbx(filepath=root + fbx)
        objs = [o for o in bpy.data.objects if o not in before]
        self.parts = {}
        for o in objs:
            if o.type != 'MESH':
                continue
            f = self.gun if o.parent is None else pf.find(o.name, under=self.gun)
            if f is None:
                print('  [gun] нет узла для детали', o.name)
                continue
            self.parts[o.name] = (o, f, np.array([v.co[:] for v in o.data.vertices]))
        for o in objs:
            if o.type == 'MESH':
                o.parent = None
                o.matrix_world = mathutils.Matrix.Identity(4)
        for o in objs:
            if o.type != 'MESH' and o.name in bpy.data.objects:
                bpy.data.objects.remove(o, do_unlink=True)
        # компоненты пака
        self.hip_off = _v(aw.get('hipOffset'))
        self.hip_euler = _v(aw.get('hipEuler'))
        # прицеливание (DEVLOG #060, AnimatedPose пака): гнездо прицела и его расстояние до глаза
        self.aim_socket = _ref(pf, aw.get('aimSocket'))
        self.aim_eye = float(aw.get('aimEyeDistance', 0.12))
        self.muzzle = _ref(pf, aw.get('muzzle'))
        self.eject = _ref(pf, aw.get('eject'))
        self.states = {c['state']: (float(c.get('length', 0)), bool(c.get('loop', 0))) for c in (aw.get('clips') or [])}
        self.sounds = [(s['state'], float(s['time'])) for s in (aw.get('sounds') or [])]
        g = lambda k: _ref(pf, ad.get(k))
        self.upperL, self.lowerL, self.handL = g('upperL'), g('lowerL'), g('handL')
        self.upperR, self.lowerR, self.handR = g('upperR'), g('lowerR'), g('handR')
        self.gripL, self.gunFrame = g('gripL'), g('gunFrame')
        self.palmLocal = _v(ad.get('palmLocal'))
        self.free = list(ad.get('freeStates') or [])
        self.packMag, self.ourMag = g('packMag'), g('ourMag')
        self.magPos, self.magRot = _v(ad.get('magPos')), _q(ad.get('magRot'))
        self.magPosHand, self.magRestLocal = _v(ad.get('magPosHand')), _v(ad.get('magRestLocal'))
        self.magStraight = bool(ad.get('magStraight', 0))
        self.magWellAxis = _v(ad.get('magWellAxis'))
        self.ourMagRestPos, self.ourMagRestRot = _v(ad.get('ourMagRestPos')), _q(ad.get('ourMagRestRot'))
        self.packPump, self.ourPump = g('packPump'), g('ourPump')
        self.packPumpRest, self.packPumpBack = _v(ad.get('packPumpRest')), _v(ad.get('packPumpBack'))
        self.ourPumpRest, self.pumpScale = _v(ad.get('ourPumpRest')), float(ad.get('pumpScale', 1))
        self.packGripL = g('packGripL')
        self.holdNear, self.releaseFar = float(ad.get('holdNear', 0.05)), float(ad.get('releaseFar', 0.11))
        self.packSlide, self.ourBolt = g('packSlide'), g('ourBolt')
        self.packSlideRest, self.packSlideBack = _v(ad.get('packSlideRest')), _v(ad.get('packSlideBack'))
        self.ourBoltRest = _v(ad.get('ourBoltRest'))
        self.boltTravel, self.boltScale = float(ad.get('boltTravel', 0.055)), float(ad.get('boltScale', 1))
        self.boltFollows = bool(ad.get('boltFollowsShots', 1))
        self.ourBoltHandle = g('ourBoltHandle')
        self.boltHandleRest, self.boltHandleAxis = _q(ad.get('ourBoltHandleRest')), _v(ad.get('boltHandleAxis'))
        self.boltHandleAngle = float(ad.get('boltHandleAngle', 75))
        self.ourButton = g('ourButton')
        self.buttonRest, self.buttonPress = _v(ad.get('buttonRest')), _v(ad.get('buttonPress'))
        self.rollPivot = _v(ad.get('rollPivotGun'))
        self.followers = []
        for f in ad.get('followers') or []:
            p, o = _ref(pf, f.get('pack')), _ref(pf, f.get('ours'))
            if p and o:
                self.followers.append((p, o, _v(f.get('packRestPos')), _v(f.get('ourRestPos')),
                                       _q(f.get('packRestRot')), _q(f.get('ourRestRot'))))
        self.tracks = {}
        for t in ad.get('tracks') or []:
            n = len(t.get('pos') or [])
            if not n:
                continue
            arr = lambda k: [float(x) for x in (t.get(k) or [])]
            self.tracks[t['state']] = dict(
                length=float(t['length']), fps=float(t.get('fps', 30)),
                pos=np.array([_v(p) for p in t['pos']]), rot=np.array([_q(q) for q in t['rot']]),
                weight=arr('weight'), bolt=arr('bolt'), lift=arr('lift'), roll=arr('roll'), press=arr('press'))
        self.adapter_go = self.pf.root[0]
        # аниматоры: руки (Arms), ствол пака (PackBody или кости ружья пака), магазин пака
        self.body = pf.find('PackBody')
        self.magn = pf.find('PackMag')
        if name == 'shotgun':
            self.body = pf.tf[self.gun]['father']          # аниматор ружья пака (клипы *_gun)

    # ---- поза ----
    def _children_world(self, world, loc, f):
        for c in self.pf.tf[f]['children']:
            world[c] = world[f] @ loc[c]
            self._children_world(world, loc, c)

    def _rotate_subtree(self, world, f, Rm, pivot):
        M = np.eye(4); M[:3, :3] = Rm; M[:3, 3] = pivot - Rm @ pivot
        for d in self.pf.subtree(f):
            world[d] = M @ world[d]

    def _set_local(self, world, loc, f, m):
        loc[f] = m
        par = self.pf.tf[f]['father']
        world[f] = (world[par] if par in world else np.eye(4)) @ m
        self._children_world(world, loc, f)

    def _solve(self, world, up, lo, hd, target, handRot, hint):
        """Двухзвенный IK (как Solve пака без сглаживания): кисть — в target, поворот кисти — handRot (мир)."""
        a, e, h = world[up][:3, 3], world[lo][:3, 3], world[hd][:3, 3]
        la, lb = np.linalg.norm(e - a), np.linalg.norm(h - e)
        to = target - a
        dmin = math.sqrt(max(1e-6, la * la + lb * lb - 2 * la * lb * math.cos(math.radians(35))))
        reach = la + lb; d0 = 0.975 * reach; band = 0.999 * reach - d0
        d = np.linalg.norm(to)
        if d > d0:
            d = d0 + band * math.tanh((d - d0) / band)
        d = max(d, max(abs(la - lb) + 1e-3, dmin))
        dr = _norm(to) if np.dot(to, to) > 1e-10 else _norm(h - a)
        cp = (e - a) - np.dot(e - a, dr) * dr
        hn = hint - np.dot(hint, dr) * dr
        bent = np.linalg.norm(cp) / max(1e-4, la)
        hk = 1 - _ss(_il(0.10, 0.30, bent))
        pole = _norm(cp) if np.dot(cp, cp) > 1e-10 else _norm(hn)
        if np.dot(hn, hn) > 1e-8 and hk > 0:
            pole = _norm(_vslerp(pole, _norm(hn), hk))
        cA = max(-1.0, min(1.0, (la * la + d * d - lb * lb) / (2 * la * d)))
        elbow = a + dr * (cA * la) + pole * (math.sqrt(max(0.0, 1 - cA * cA)) * la)
        self._rotate_subtree(world, up, _from_to(e - a, elbow - a), a)
        e2, h2 = world[lo][:3, 3], world[hd][:3, 3]
        self._rotate_subtree(world, lo, _from_to(h2 - e2, a + dr * d - e2), e2)
        Rh = world[hd][:3, :3]
        Rn = Rh / np.linalg.norm(Rh, axis=0)
        self._rotate_subtree(world, hd, handRot @ np.linalg.inv(Rn), world[hd][:3, 3])

    def _track(self, state, t):
        tr = self.tracks.get(state)
        if tr is None:
            return None
        n = len(tr['pos'])
        f = min(max(t, 0.0), tr['length']) * tr['fps']
        i0 = min(max(int(math.floor(f)), 0), n - 1); i1 = min(i0 + 1, n - 1); k = min(1.0, max(0.0, f - i0))
        lin = lambda a: (a[i0] + (a[i1] - a[i0]) * k) if len(a) == n else None
        return dict(pos=tr['pos'][i0] + (tr['pos'][i1] - tr['pos'][i0]) * k, rot=_qslerp(tr['rot'][i0], tr['rot'][i1], k),
                    w=lin(tr['weight']) if tr['weight'] else 1.0, bolt=lin(tr['bolt']), lift=lin(tr['lift']),
                    roll=lin(tr['roll']) or 0.0, press=lin(tr['press']) or 0.0)

    def rot3(self, world, f):
        R3 = world[f][:3, :3]
        return R3 / np.linalg.norm(R3, axis=0)

    def apply(self, layers, state, t, lower=0.0, base_euler=None, hold=None, aim=0.0):
        """layers: [(узел аниматора, Clip, время)]; state, t — состояние и время для дорожек касаний и удержания цевья;
        aim 0…1 — к глазу (DEVLOG #060): как AnimatedPose пака — поворот вокруг гнезда прицела, чтобы оно смотрело
        прямо, и гнездо — на линию взгляда в aimEyeDistance перед глазом."""
        pf = self.pf
        root = pf.root[0]
        q = U.euler_zxy(self.hip_euler if base_euler is None else base_euler)
        base = {root: U.trs(self.hip_off + np.array([0.0, -lower, 0.0]), q)}
        if aim > 0.0 and self.aim_socket:
            w0, _ = U.pose(pf, layers, base_override=base)
            sp = w0[self.aim_socket][:3, 3].copy()
            sr = self.rot3(w0, self.aim_socket)
            fix = _mslerp(np.eye(3), sr.T, aim)
            B = base[root]
            M = np.eye(4)
            M[:3, :3] = fix @ B[:3, :3]
            M[:3, 3] = sp + fix @ (B[:3, 3] - sp) + (np.array([0.0, 0.0, self.aim_eye]) - sp) * aim
            base = {root: M}
        world, loc = U.pose(pf, layers, base_override=base)
        goal = self._track(state, t)
        tw = 1.0 if goal else 0.0
        frame = self.gunFrame or self.gun
        # 0) поворот ствола вокруг оси канала (дорожка) — правая рука следует
        if goal and abs(goal['roll']) > 0.05 and self.upperR and self.handR:
            Gf = world[frame]
            pivot = (Gf @ np.r_[self.rollPivot, 1])[:3]
            fwd = _norm(self.rot3(world, frame)[:, 2])
            Rq = RR._axis_angle(fwd, math.radians(goal['roll']))
            hr = Rq @ self.rot3(world, self.handR)
            wrist = pivot + Rq @ (world[self.handR][:3, 3] - pivot)
            self._solve(world, self.upperR, self.lowerR, self.handR, wrist, hr, self._hint(world, +1))
        # 1) детали: помпа, магазин, повторители
        if self.packPump and self.ourPump:
            tr = float(np.dot(loc[self.packPump][:3, 3] - self.packPumpRest, self.packPumpBack))
            m = loc[self.ourPump].copy(); m[:3, 3] = self.ourPumpRest + np.array([0, 0, -1.0]) * max(0.0, tr) * self.pumpScale
            self._set_local(world, loc, self.ourPump, m)
        if self.packMag and self.ourMag:
            par = pf.tf[self.packMag]['father']
            away = np.linalg.norm(world[self.packMag][:3, 3] - (world[par] @ np.r_[self.magRestLocal, 1])[:3])
            k = _ss(_il(0.015, 0.07, away))
            pos = (world[self.packMag] @ np.r_[self.magPos + (self.magPosHand - self.magPos) * k, 1])[:3]
            rot = self.rot3(world, self.packMag) @ U.quat_mat(self.magRot)
            if self.magStraight and frame and k < 1:
                Gf = world[frame]
                rest = (Gf @ np.r_[self.ourMagRestPos, 1])[:3]
                axis = _norm(self.rot3(world, frame) @ self.magWellAxis)
                along = rest + axis * max(0.0, float(np.dot(pos - rest, axis)))
                s = _ss(k)
                pos = along + (pos - along) * s
                rot = _mslerp(self.rot3(world, frame) @ U.quat_mat(self.ourMagRestRot), rot, s)
            Mw = np.eye(4); Mw[:3, :3] = rot * pf.tf[self.ourMag]['s'][None, :]; Mw[:3, 3] = pos
            par = pf.tf[self.ourMag]['father']
            self._set_local(world, loc, self.ourMag, np.linalg.inv(world[par]) @ Mw)
        for p, o, prp, orp, prq, orq in self.followers:
            pp_, op_ = pf.tf[p]['father'], pf.tf[o]['father']
            if pp_ not in world or op_ not in world:
                continue
            dW = world[pp_][:3, :3] @ (loc[p][:3, 3] - prp)
            m = loc[o].copy()
            m[:3, 3] = orp + np.linalg.inv(world[op_][:3, :3]) @ dW
            Rpp, Rop = self.rot3(world, pp_), self.rot3(world, op_)
            Rl = loc[p][:3, :3] / np.linalg.norm(loc[p][:3, :3], axis=0)
            qW = Rpp @ (Rl @ np.linalg.inv(U.quat_mat(prq))) @ np.linalg.inv(Rpp)
            m[:3, :3] = (np.linalg.inv(Rop) @ qW @ Rop @ U.quat_mat(orq)) * pf.tf[o]['s'][None, :]
            self._set_local(world, loc, o, m)
        # 2) затвор / рукоять затвора / кнопка
        if self.ourBolt or self.ourBoltHandle:
            follow = 0.0
            if self.boltFollows and self.packSlide:
                follow = max(0.0, float(np.dot(loc[self.packSlide][:3, 3] - self.packSlideRest, self.packSlideBack))) * self.boltScale
            travel = follow + ((goal['bolt'] - follow) * tw if goal and goal['bolt'] is not None else 0.0)
            lift = goal['lift'] * tw if goal and goal['lift'] is not None else 0.0
            if self.ourBolt:
                m = loc[self.ourBolt].copy(); m[:3, 3] = self.ourBoltRest + np.array([0, 0, -1.0]) * min(max(travel, 0.0), self.boltTravel)
                self._set_local(world, loc, self.ourBolt, m)
            if self.ourBoltHandle:
                m = loc[self.ourBoltHandle].copy()
                Rr = U.quat_mat(self.boltHandleRest) @ RR._axis_angle(_norm(self.boltHandleAxis), math.radians(min(1.0, max(0.0, lift)) * self.boltHandleAngle))
                m[:3, :3] = Rr * pf.tf[self.ourBoltHandle]['s'][None, :]
                self._set_local(world, loc, self.ourBoltHandle, m)
        if self.ourButton:
            m = loc[self.ourButton].copy(); m[:3, 3] = self.buttonRest + self.buttonPress * min(1.0, max(0.0, (goal['press'] if goal else 0) * tw))
            self._set_local(world, loc, self.ourButton, m)
        # 3) левая рука: цевьё (удержание) и дорожка касаний
        if self.upperL and self.lowerL and self.handL:
            palm0 = (world[self.handL] @ np.r_[self.palmLocal, 1])[:3]
            rot0 = self.rot3(world, self.handL)
            palm1, w = palm0, 0.0
            if self.gripL:
                free = state in self.free
                if hold is not None:
                    w = hold
                elif free:
                    ln, lp = self.states.get(state, (0.0, False))
                    w = 0.0 if lp or ln <= 0 else _ss(_il(0.68, 0.97, t / ln))
                else:
                    w = 1.0
                if self.packGripL and not free:
                    dist = np.linalg.norm(palm0 - world[self.packGripL][:3, 3])
                    w = 1 - _ss(_il(self.holdNear, self.releaseFar, dist))
                palm1 = palm0 + (world[self.gripL][:3, 3] - palm0) * _ss(w)
            palm, rot = palm1, rot0
            if goal and frame:
                k = _ss(tw) * goal['w']
                Gf = world[frame]
                palm = palm1 + ((Gf @ np.r_[goal['pos'], 1])[:3] - palm1) * k
                rot = _mslerp(rot0, self.rot3(world, frame) @ U.quat_mat(goal['rot']), k)
            if (self.gripL and w > 1e-4) or (goal and frame and goal['w'] > 1e-4):
                p2w = rot @ (np.linalg.inv(rot0) @ (world[self.handL][:3, 3] - palm0))
                self._solve(world, self.upperL, self.lowerL, self.handL, palm + p2w, rot, self._hint(world, -1))
        return world

    def _hint(self, world, side):
        Rr = self.rot3(world, self.adapter_go)
        up, right = Rr[:, 1], Rr[:, 0]
        return -up * 0.75 + side * right * 0.65

    def deform(self, world):
        """Скин рук и жёсткие детали ствола по позе world."""
        RR.twist_fix(self.pf, self.arms_go, self.skin.bind, world)
        sk = self.skin
        v0h = np.c_[sk.v0, np.ones(len(sk.v0))]
        out = np.zeros_like(sk.v0); ws = np.zeros(len(sk.v0))
        for f, ii, ww in sk.w:
            M = MX @ world[f] @ MX @ sk.bind[f]
            out[ii] += ww[:, None] * (v0h[ii] @ M.T)[:, :3]
            ws[ii] += ww
        ok = ws > 0
        out[ok] /= ws[ok, None]; out[~ok] = sk.v0[~ok]
        sk.mesh.data.vertices.foreach_set('co', out.astype(np.float32).ravel())
        sk.mesh.data.update()
        for n, (o, f, ml) in self.parts.items():
            Wm = MX @ world[f] @ MX
            v = (Wm[:3, :3] @ ml.T).T + Wm[:3, 3]
            o.data.vertices.foreach_set('co', v.astype(np.float32).ravel())
            o.data.update()

    def camera(self, fov_deg, offset=(0.0, 0.0, 0.0), pitch_deg=0.0):
        return RR.Rig.camera(self, fov_deg, offset, pitch_deg)
