"""rr_render.py — кадры оружия от первого лица из рига ROOFRUN (префаб Unity + FBX + клипы) в Blender (bpy).

Скиннинг рук делается здесь (numpy). Поза привязки — из FBX (в префабе руки сохранены уже в позе «держит
оружие»), движение — кривые клипа в пространстве Unity. Пространство рендера — Unity с отражённой X (правое):
FBX после импорта в Blender = локальное пространство объекта Arms с отражённой X, перевод — T = MX·W(Arms)·MX.
Детали пистолета (корпус, затвор, магазин, спуск) — жёсткие, по матрицам своих Transform; затвор и магазин
следуют за затвором и магазином пака, как PackRigAdapter."""
import sys, os, json, math
import numpy as np
import bpy
sys.path.insert(0, os.path.dirname(__file__))
import rr_unity as U

MX = np.diag([-1.0, 1.0, 1.0, 1.0])     # FBX ↔ Unity: X отражается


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
                # корпус без глушителя (в Unity — pistol_body_nocan): всё дальше дульного среза (MuzzleBare) — прочь
                import bmesh
                cut = self.pf.tf[self.pf.find('MuzzleBare')]['p'][2] + 0.0015
                bm = bmesh.new(); bm.from_mesh(o.data)
                bmesh.ops.delete(bm, geom=[v for v in bm.verts if v.co.z > cut], context='VERTS')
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

    def apply(self, layers):
        root = self.pf.root[0]
        base = {root: U.trs(self.hip_off, U.euler_zxy(self.hip_euler))}
        world, loc = U.pose(self.pf, layers, base_override=base)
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
