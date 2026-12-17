"""rr_render.py — кадры оружия от первого лица из рига ROOFRUN (префаб Unity + FBX + клипы) в Blender (bpy).

Скиннинг рук делается здесь (numpy): матрицы костей — из иерархии префаба и кривых клипа в пространстве Unity,
в пространство Blender их переводит A — подобие (с отражением), найденное по положениям костей в позе покоя.
Детали пистолета (корпус, затвор, магазин, спуск) — жёсткие, по матрицам своих Transform; затвор и магазин
следуют за затвором и магазином пака, как PackRigAdapter."""
import sys, os, json, math
import numpy as np
import bpy
sys.path.insert(0, os.path.dirname(__file__))
import rr_unity as U

MX = np.diag([-1.0, 1.0, 1.0, 1.0])     # FBX ↔ Unity: X отражается


def procrustes(src, dst):
    """dst ≈ s·R·src + t, R может быть отражением"""
    ms, md = src.mean(0), dst.mean(0)
    a, b = src - ms, dst - md
    u, sv, vt = np.linalg.svd(b.T @ a)
    r = u @ vt
    s = sv.sum() / (a ** 2).sum()
    m = np.eye(4)
    m[:3, :3] = s * r
    m[:3, 3] = md - s * r @ ms
    return m


def _mat_quat(m):
    t = m[0, 0] + m[1, 1] + m[2, 2]
    if t > 0:
        s = math.sqrt(t + 1.0) * 2
        return np.array([(m[2, 1] - m[1, 2]) / s, (m[0, 2] - m[2, 0]) / s, (m[1, 0] - m[0, 1]) / s, 0.25 * s])
    i = int(np.argmax([m[0, 0], m[1, 1], m[2, 2]]))
    j, k = (i + 1) % 3, (i + 2) % 3
    s = math.sqrt(1.0 + m[i, i] - m[j, j] - m[k, k]) * 2
    q = np.zeros(4)
    q[i] = 0.25 * s
    q[j] = (m[j, i] + m[i, j]) / s
    q[k] = (m[k, i] + m[i, k]) / s
    q[3] = (m[k, j] - m[j, k]) / s
    return q


def _axis_angle(a, th):
    x, y, z = a
    c, s_ = math.cos(th), math.sin(th)
    C = 1 - c
    return np.array([[c + x * x * C, x * y * C - z * s_, x * z * C + y * s_],
                     [y * x * C + z * s_, c + y * y * C, y * z * C - x * s_],
                     [z * x * C - y * s_, z * y * C + x * s_, c + z * z * C]])


def _qmul(a, b):
    ax, ay, az, aw = a; bx, by, bz, bw = b
    return np.array([aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
                     aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz])


def twist_fix(pf, arms_go, bind, world):
    """DEVLOG #055: скрутка кисти от позы привязки делится между lowerarm_twist по их месту на предплечье"""
    for side in ('l', 'r'):
        lo = pf.find('lowerarm_' + side, under=arms_go)
        hd = pf.find('hand_' + side, under=arms_go)
        if lo is None or hd is None or lo not in bind or hd not in bind:
            continue
        Gl = MX @ world[lo] @ MX; Gh = MX @ world[hd] @ MX
        Bl = np.linalg.inv(bind[lo]); Bh = np.linalg.inv(bind[hd])
        Rn = np.linalg.inv(Gl[:3, :3]) @ Gh[:3, :3]
        Rb = np.linalg.inv(Bl[:3, :3]) @ Bh[:3, :3]
        D = Rn @ np.linalg.inv(Rb)
        a = np.linalg.inv(Gl[:3, :3]) @ (Gh[:3, 3] - Gl[:3, 3])
        ln = np.linalg.norm(a)
        if ln < 1e-6:
            continue
        a /= ln
        q = _mat_quat(D)
        theta = 2 * math.atan2(np.dot(q[:3], a), q[3])
        if theta > math.pi: theta -= 2 * math.pi
        if theta < -math.pi: theta += 2 * math.pi
        for f in pf.tf[lo]['children']:
            if not pf.tf[f]['name'].startswith('lowerarm_twist') or f not in bind:
                continue
            Gt = MX @ world[f] @ MX
            Bt = np.linalg.inv(bind[f])
            fr = np.dot(np.linalg.inv(Gl[:3, :3]) @ (Gt[:3, 3] - Gl[:3, 3]), a) / ln
            k = min(0.9, max(0.15, fr))
            rel_bind = np.linalg.inv(Bl[:3, :3]) @ Bt[:3, :3]
            M = Gt.copy()
            M[:3, :3] = Gl[:3, :3] @ _axis_angle(a, k * theta) @ rel_bind
            world[f] = MX @ M @ MX


class Skin:
    """Скин-меш FBX (руки «захвата», нога пинка) на иерархии другого префаба: кости — по именам под узлом node,
    позы — в системе глаза eye (матрицы Unity относительно глаза), как у Rig."""
    def __init__(self, pf, fbx, node, eye, twist=False):
        import mathutils
        self.pf, self.node, self.eye, self.twist = pf, node, eye, twist
        before = set(bpy.data.objects)
        bpy.ops.import_scene.fbx(filepath=fbx)
        objs = [o for o in bpy.data.objects if o not in before]
        arm = next(o for o in objs if o.type == 'ARMATURE')
        self.mesh = next(o for o in objs if o.type == 'MESH')
        bpy.context.view_layer.update()
        world0 = self.rel(U.pose(pf, [])[0])
        self.T = MX @ world0[node] @ MX
        aw = np.array(arm.matrix_world)
        self.bind = {}
        for b in arm.data.bones:
            f = pf.find(b.name, under=node)
            if f is None:
                continue
            B = aw @ np.array(b.matrix_local)
            for k in range(3):
                B[:3, k] /= np.linalg.norm(B[:3, k])
            self.bind[f] = np.linalg.inv(self.T @ B)
        me = self.mesh
        mw = np.array(me.matrix_world)
        co = np.array([v.co[:] for v in me.data.vertices])
        v = (mw[:3, :3] @ co.T).T + mw[:3, 3]
        self.v0 = (self.T[:3, :3] @ v.T).T + self.T[:3, 3]
        gn = [g.name for g in me.vertex_groups]
        idx = {n: ([], []) for n in gn}
        for v in me.data.vertices:
            for g in v.groups:
                if g.weight > 0:
                    idx[gn[g.group]][0].append(v.index); idx[gn[g.group]][1].append(g.weight)
        self.w = []
        for n, (ii, ww) in idx.items():
            f = pf.find(n, under=node)
            if f is not None and ii and f in self.bind:
                self.w.append((f, np.array(ii), np.array(ww)))
        me.modifiers.clear(); me.parent = None
        me.matrix_world = mathutils.Matrix.Identity(4)
        keep = me.name
        bpy.data.objects.remove(arm, do_unlink=True)
        for n in [o.name for o in bpy.data.objects if o.name != keep and o.type == 'EMPTY']:
            pass

    def rel(self, world):
        E = np.linalg.inv(world[self.eye])
        return {k: E @ m for k, m in world.items()}

    def apply(self, layers, over=None):
        world = self.rel(U.pose(self.pf, layers, base_override=over)[0])
        if self.twist:
            twist_fix(self.pf, self.node, self.bind, world)
        v0h = np.c_[self.v0, np.ones(len(self.v0))]
        out = np.zeros_like(self.v0); ws = np.zeros(len(self.v0))
        for f, ii, ww in self.w:
            M = MX @ world[f] @ MX @ self.bind[f]
            out[ii] += ww[:, None] * (v0h[ii] @ M.T)[:, :3]
            ws[ii] += ww
        ok = ws > 0
        out[ok] /= ws[ok, None]; out[~ok] = self.v0[~ok]
        self.mesh.data.vertices.foreach_set('co', out.astype(np.float32).ravel())
        self.mesh.data.update()
        return world


class Rig:
    def __init__(self, root, prefab_path, arms_fbx, gun_fbx):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        self.R = root
        self.pf = U.Prefab(prefab_path)
        before = set(bpy.data.objects)
        bpy.ops.import_scene.fbx(filepath=arms_fbx)
        arm_objs = [o for o in bpy.data.objects if o not in before]
        self.arm = next(o for o in arm_objs if o.type == 'ARMATURE')
        self.arms_mesh = next(o for o in arm_objs if o.type == 'MESH')
        before = set(bpy.data.objects)
        bpy.ops.import_scene.fbx(filepath=gun_fbx)
        self.gun_objs = {o.name: o for o in bpy.data.objects if o not in before}
        bpy.context.view_layer.update()
        # Пространство рендера = Unity с отражённой X (правое). Blender после импорта FBX = локальное
        # пространство Arms с отражённой X; T переводит его в пространство рендера.
        self.arms_go = self.pf.find('Arms')
        world0, _ = U.pose(self.pf, [])
        self.T = MX @ world0[self.arms_go] @ MX
        aw = np.array(self.arm.matrix_world)
        self.bind = {}
        for b in self.arm.data.bones:
            f = self.pf.find(b.name, under=self.arms_go)
            if f is None:
                continue
            B = aw @ np.array(b.matrix_local)
            for k in range(3):
                B[:3, k] /= np.linalg.norm(B[:3, k])
            self.bind[f] = np.linalg.inv(self.T @ B)
        # данные скиннинга
        me = self.arms_mesh
        mw = np.array(me.matrix_world)
        co = np.array([v.co[:] for v in me.data.vertices])
        v = (mw[:3, :3] @ co.T).T + mw[:3, 3]                            # мир Blender, поза привязки
        self.arm_v0 = (self.T[:3, :3] @ v.T).T + self.T[:3, 3]            # → пространство рендера
        gnames = [g.name for g in me.vertex_groups]
        self.arm_w = []                                                  # (bone fid, idx, weights)
        idx = {n: ([], []) for n in gnames}
        for v in me.data.vertices:
            for g in v.groups:
                if g.weight > 0:
                    idx[gnames[g.group]][0].append(v.index); idx[gnames[g.group]][1].append(g.weight)
        for n, (ii, ww) in idx.items():
            f = self.pf.find(n, under=self.arms_go)
            if f is not None and ii and f in self.bind:
                self.arm_w.append((f, np.array(ii), np.array(ww)))
        # копия меша для поз (арматура не нужна)
        me.modifiers.clear()
        me.parent = None
        import mathutils
        me.matrix_world = mathutils.Matrix.Identity(4)
        bpy.data.objects.remove(self.arm, do_unlink=True)
        # пистолет: детали по именам Unity
        self.parts = {}
        for n in ('Pistol', 'Slide', 'Mag', 'Trigger'):
            o = self.gun_objs.get(n)
            if o is None:
                continue
            ud = {'Pistol': 'Gun'}.get(n, n)
            f = self.pf.find(ud)
            if n == 'Pistol':
                # корпус без глушителя (в Unity — pistol_body_nocan). Глушитель — отдельная деталь сетки
                # (z 0,1625…0,3115): удаляется целиком. Срез плоскостью по MuzzleBare оставлял его задний торец —
                # «колпачок» на дуле (автор, DEVLOG #055)
                import bmesh
                lim = self.pf.tf[self.pf.find('MuzzleBare')]['p'][2] + 0.002
                bm = bmesh.new(); bm.from_mesh(o.data); bm.verts.ensure_lookup_table()
                seen, kill = set(), []
                for v in bm.verts:
                    if v.index in seen:
                        continue
                    comp, st = [], [v]
                    seen.add(v.index)
                    while st:
                        x = st.pop(); comp.append(x)
                        for e in x.link_edges:
                            y = e.other_vert(x)
                            if y.index not in seen:
                                seen.add(y.index); st.append(y)
                    if max(x.co.z for x in comp) > lim:
                        kill.extend(comp)
                bmesh.ops.delete(bm, geom=kill, context='VERTS')
                bm.to_mesh(o.data); bm.free()
            mesh_local = np.array([v.co[:] for v in o.data.vertices])
            o.parent = None
            import mathutils
            o.matrix_world = mathutils.Matrix.Identity(4)
            self.parts[n] = (o, f, mesh_local)
        for o in list(self.gun_objs.values()):
            if o.type != 'MESH' and o.name in bpy.data.objects:
                bpy.data.objects.remove(o, do_unlink=True)
        rig = self.pf.mono('pistol_FPSMC', 'PackRigAdapter')
        self.pack_mag = U.field_ref(rig, 'packMag'); self.our_mag = U.field_ref(rig, 'ourMag')
        self.mag_pos = U.field_vec(rig, 'magPos'); self.mag_rot = U.field_vec(rig, 'magRot')
        self.pack_slide = U.field_ref(rig, 'packSlide'); self.our_bolt = U.field_ref(rig, 'ourBolt')
        self.slide_rest = U.field_vec(rig, 'packSlideRest'); self.slide_back = U.field_vec(rig, 'packSlideBack')
        self.bolt_rest = U.field_vec(rig, 'ourBoltRest')
        import re
        self.bolt_scale = float(re.search(r'boltScale: ([-0-9.e]+)', rig).group(1))
        self.bolt_travel = float(re.search(r'boltTravel: ([-0-9.e]+)', rig).group(1))
        aw = self.pf.mono('pistol_FPSMC', 'AnimatedWeapon')
        self.hip_off = U.field_vec(aw, 'hipOffset'); self.hip_euler = U.field_vec(aw, 'hipEuler')
        self.aim_socket = U.field_ref(aw, 'aimSocket')                       # DEVLOG #060: прицеливание
        self.aim_eye = float(re.search(r'aimEyeDistance: ([-0-9.e]+)', aw).group(1))

    def apply(self, layers, lower=0.0, ext=None, aim=0.0):
        """lower — опустить весь риг на столько метров (перезарядка, осмотр: руки ниже, в кадре);
        ext = (сдвиг, углы Эйлера Unity) — оружие уходит вниз (пинок: WeaponHolder.externalLower);
        aim 0…1 — к глазу (DEVLOG #060, как rr_gun.GunRig.apply: прицел на линию взгляда)"""
        root = self.pf.root[0]
        off = np.array([0.0, -lower, 0.0])
        q = U.euler_zxy(self.hip_euler[:3])
        if ext is not None:
            off = off + np.array(ext[0])
            q = _qmul(q, U.euler_zxy(ext[1]))
        base = {root: U.trs(self.hip_off[:3] + off, q)}
        if aim > 0.0 and self.aim_socket in self.pf.tf:
            import rr_gun as _G
            w0, _ = U.pose(self.pf, layers, base_override=base)
            sp = w0[self.aim_socket][:3, 3].copy()
            R3 = w0[self.aim_socket][:3, :3]
            fix = _G._mslerp(np.eye(3), (R3 / np.linalg.norm(R3, axis=0)).T, aim)
            B = base[root]
            M = np.eye(4)
            M[:3, :3] = fix @ B[:3, :3]
            M[:3, 3] = sp + fix @ (B[:3, 3] - sp) + (np.array([0.0, 0.0, self.aim_eye]) - sp) * aim
            base = {root: M}
        world, loc = U.pose(self.pf, layers, base_override=base)
        self.fix_twist(world)
        # руки: v = Σ w · A·W(t)·W0⁻¹·A⁻¹ · v0
        v0 = self.arm_v0
        out = np.zeros_like(v0)
        wsum = np.zeros(len(v0))
        v0h = np.c_[v0, np.ones(len(v0))]
        for f, ii, ww in self.arm_w:
            M = MX @ world[f] @ MX @ self.bind[f]
            out[ii] += ww[:, None] * (v0h[ii] @ M.T)[:, :3]
            wsum[ii] += ww
        ok = wsum > 0
        out[ok] /= wsum[ok, None]
        out[~ok] = v0[~ok]
        me = self.arms_mesh.data
        me.vertices.foreach_set('co', out.astype(np.float32).ravel())
        me.update()
        # затвор пака → наш затвор; магазин пака → наш магазин
        loc_over = {}
        if self.pack_slide in loc and self.our_bolt in self.pf.tf:
            d = loc[self.pack_slide][:3, 3] - self.slide_rest[:3]
            travel = float(np.dot(d, self.slide_back[:3])) * self.bolt_scale
            travel = max(0.0, min(self.bolt_travel, travel))
            m = U.trs(self.bolt_rest[:3] + np.array([0, 0, -travel]), self.pf.tf[self.our_bolt]['q'])
            loc_over[self.our_bolt] = m
        world2, _ = U.pose(self.pf, layers, base_override={**base, **loc_over})
        if self.pack_mag in world2 and self.our_mag in self.pf.tf:
            gw = world2[self.pack_mag] @ U.trs(self.mag_pos[:3], self.mag_rot)
            world2[self.our_mag] = gw
        for n, (o, f, ml) in self.parts.items():
            Wm = MX @ world2[f] @ MX
            v = (Wm[:3, :3] @ ml.T).T + Wm[:3, 3]
            o.data.vertices.foreach_set('co', v.astype(np.float32).ravel())
            o.data.update()
        return world2

    def fix_twist(self, world):
        """DEVLOG #055: в клипах пака кости скрутки предплечья почти не идут за кистью (в перезарядке кисть
        доворачивается на ~100°, они — на 0–3°) — кожа у запястья перекручивается «фантиком». Скрутка кисти
        относительно предплечья (от позы привязки) делится между костями lowerarm_twist по их месту на предплечье:
        чем ближе к запястью, тем больше (как PackRigAdapter делит скрутку после IK)."""
        for side in ('l', 'r'):
            lo = self.pf.find('lowerarm_' + side, under=self.arms_go)
            hd = self.pf.find('hand_' + side, under=self.arms_go)
            if lo is None or hd is None or lo not in self.bind or hd not in self.bind:
                continue
            Gl = MX @ world[lo] @ MX; Gh = MX @ world[hd] @ MX
            Bl = np.linalg.inv(self.bind[lo]); Bh = np.linalg.inv(self.bind[hd])
            Rn = np.linalg.inv(Gl[:3, :3]) @ Gh[:3, :3]
            Rb = np.linalg.inv(Bl[:3, :3]) @ Bh[:3, :3]
            D = Rn @ np.linalg.inv(Rb)                     # поворот кисти от привязки, в системе предплечья
            a = np.linalg.inv(Gl[:3, :3]) @ (Gh[:3, 3] - Gl[:3, 3])
            ln = np.linalg.norm(a)
            if ln < 1e-6:
                continue
            a /= ln
            # скрутка (twist) из D вокруг a: кватернион D, проекция векторной части на ось
            q = _mat_quat(D)
            p = np.dot(q[:3], a)
            theta = 2 * math.atan2(p, q[3])
            if theta > math.pi: theta -= 2 * math.pi
            if theta < -math.pi: theta += 2 * math.pi
            for f in self.pf.tf[lo]['children']:
                if not self.pf.tf[f]['name'].startswith('lowerarm_twist') or f not in self.bind:
                    continue
                Gt = MX @ world[f] @ MX
                Bt = np.linalg.inv(self.bind[f])
                fr = np.dot(np.linalg.inv(Gl[:3, :3]) @ (Gt[:3, 3] - Gl[:3, 3]), a) / ln
                k = min(0.9, max(0.15, fr))
                rel_bind = np.linalg.inv(Bl[:3, :3]) @ Bt[:3, :3]
                M = Gt.copy()
                M[:3, :3] = Gl[:3, :3] @ _axis_angle(a, k * theta) @ rel_bind
                world[f] = MX @ M @ MX

    def camera(self, fov_deg=60.0, offset=(0.0, 0.0, 0.0), pitch_deg=0.0):
        cam = bpy.data.cameras.new('cam')
        cam.sensor_fit = 'VERTICAL'
        cam.angle = math.radians(fov_deg)
        co = bpy.data.objects.new('cam', cam)
        bpy.context.scene.collection.objects.link(co)
        # Unity: глаз в 0, взгляд +Z, вверх +Y → в пространстве рендера правая ось камеры — −X
        R = np.eye(4)
        R[:3, 0] = (-1, 0, 0); R[:3, 1] = (0, 1, 0); R[:3, 2] = (0, 0, -1)
        a = math.radians(pitch_deg)                  # наклон вниз: поворот вокруг оси X камеры
        P = np.eye(4); P[1, 1] = P[2, 2] = math.cos(a); P[1, 2] = -math.sin(a); P[2, 1] = math.sin(a)
        R = R @ P
        R[:3, 3] = (-offset[0], offset[1], offset[2])   # смещение задано в Unity (x вправо)
        import mathutils
        co.matrix_world = mathutils.Matrix(R.tolist())
        bpy.context.scene.camera = co
        return co
