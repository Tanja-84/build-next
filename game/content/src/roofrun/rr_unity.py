"""rr_unity.py — чтение префаба и клипов Unity (YAML) без Unity: иерархия Transform, кривые AnimationClip
(эрмитовы сплайны Unity), позы в мировых матрицах (пространство Unity, левое, Y вверх)."""
import re
import numpy as np

_DOC = re.compile(r'\n--- !u!(\d+) &(-?\d+)( stripped)?\n')
_VEC = re.compile(r'\{([^}]*)\}')


def vec(s):
    d = {}
    for part in s.split(','):
        k, v = part.split(':')
        d[k.strip()] = float(v)
    return d


def quat_mat(q):
    x, y, z, w = q
    n = x * x + y * y + z * z + w * w
    s = 2.0 / n if n > 0 else 0.0
    return np.array([
        [1 - s * (y * y + z * z), s * (x * y - z * w), s * (x * z + y * w)],
        [s * (x * y + z * w), 1 - s * (x * x + z * z), s * (y * z - x * w)],
        [s * (x * z - y * w), s * (y * z + x * w), 1 - s * (x * x + y * y)]])


def trs(p, q, s=(1, 1, 1)):
    m = np.eye(4)
    m[:3, :3] = quat_mat(q) * np.array(s)[None, :]
    m[:3, 3] = p
    return m


def euler_zxy(e):
    """Unity Quaternion.Euler(x, y, z): поворот Z, затем X, затем Y (градусы)."""
    x, y, z = np.radians(e)
    def q(axis, a):
        h = a / 2
        v = np.array(axis, float) * np.sin(h)
        return np.array([v[0], v[1], v[2], np.cos(h)])
    def mul(a, b):
        ax, ay, az, aw = a; bx, by, bz, bw = b
        return np.array([aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
                         aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz])
    return mul(mul(q((0, 1, 0), y), q((1, 0, 0), x)), q((0, 0, 1), z))


class Prefab:
    def __init__(self, path):
        t = '\n' + open(path, encoding='utf-8').read()
        parts = _DOC.split(t)
        self.objs = {}
        for k in range(1, len(parts) - 1, 4):
            self.objs[parts[k + 1]] = (parts[k], parts[k + 3])
        self.go = {}
        for fid, (c, b) in self.objs.items():
            if c == '1':
                self.go[fid] = re.search(r'm_Name: (.*)', b).group(1).strip()
        self.tf = {}       # transform fid -> dict
        for fid, (c, b) in self.objs.items():
            if c != '4':
                continue
            g = re.search(r'm_GameObject: \{fileID: (-?\d+)\}', b).group(1)
            lp = vec(_VEC.search(b[b.index('m_LocalPosition'):]).group(1))
            lr = vec(_VEC.search(b[b.index('m_LocalRotation'):]).group(1))
            ls = vec(_VEC.search(b[b.index('m_LocalScale'):]).group(1))
            fa = re.search(r'm_Father: \{fileID: (-?\d+)\}', b).group(1)
            self.tf[fid] = dict(name=self.go.get(g, '?'), go=g, father=fa, children=[],
                                p=np.array([lp['x'], lp['y'], lp['z']]),
                                q=np.array([lr['x'], lr['y'], lr['z'], lr['w']]),
                                s=np.array([ls['x'], ls['y'], ls['z']]))
        for fid, t_ in self.tf.items():
            if t_['father'] in self.tf:
                self.tf[t_['father']]['children'].append(fid)
        self.root = [f for f, t_ in self.tf.items() if t_['father'] not in self.tf]

    def find(self, name, under=None):
        pool = self.subtree(under) if under else self.tf.keys()
        for f in pool:
            if self.tf[f]['name'] == name:
                return f
        return None

    def subtree(self, fid):
        out, st = [], [fid]
        while st:
            f = st.pop()
            out.append(f)
            st.extend(self.tf[f]['children'])
        return out

    def path_map(self, animator_fid):
        """путь кривой ('root/pelvis') → transform под объектом аниматора"""
        m = {}
        def walk(f, prefix):
            for c in self.tf[f]['children']:
                p = (prefix + '/' if prefix else '') + self.tf[c]['name']
                m.setdefault(p, c)
                walk(c, p)
        walk(animator_fid, '')
        return m

    def mono(self, owner_go_name, cls):
        for fid, (c, b) in self.objs.items():
            if c == '114' and cls in b:
                g = re.search(r'm_GameObject: \{fileID: (-?\d+)\}', b).group(1)
                if self.go.get(g) == owner_go_name:
                    return b
        return None


def field_vec(body, name):
    m = re.search(r'\n  ' + name + r': (\{[^}]*\})', body)
    if not m:
        return None
    d = vec(m.group(1)[1:-1])
    return np.array([d[k] for k in ('x', 'y', 'z', 'w') if k in d])


def field_ref(body, name):
    m = re.search(r'\n  ' + name + r': \{fileID: (-?\d+)\}', body)
    return m.group(1) if m else None


class Clip:
    """Кривые клипа: rot (кватернион), pos, scale, euler по путям; оценка эрмитовым сплайном Unity."""
    def __init__(self, path):
        t = open(path, encoding='utf-8').read()
        self.name = re.search(r'm_Name: (.*)', t).group(1).strip()
        m = re.search(r'm_StopTime: ([-0-9.e]+)', t)
        self.length = float(m.group(1)) if m else 0.0
        m = re.search(r'm_LoopTime: (\d)', t)
        self.loop = bool(m and m.group(1) == '1')
        self.curves = {}   # (path, kind) -> (times, values, inS, outS)
        for kind, sec in (('rot', 'm_RotationCurves'), ('pos', 'm_PositionCurves'), ('scale', 'm_ScaleCurves'), ('euler', 'm_EulerCurves')):
            i = t.find('\n  ' + sec + ':')
            if i < 0:
                continue
            j = t.find('\n  m_', i + 5)
            body = t[i:j]
            if body.strip().endswith('[]'):
                continue
            for blk in body.split('\n  - curve:')[1:]:
                pm = re.search(r'\n    path: (.*)', blk)
                path = pm.group(1).strip() if pm else ''
                times, vals, ins, outs = [], [], [], []
                for key in blk.split('- serializedVersion: 3')[1:]:
                    times.append(float(re.search(r'time: ([-0-9.e]+)', key).group(1)))
                    def g(n):
                        mm = re.search(n + r': \{([^}]*)\}', key)
                        d = vec(mm.group(1))
                        return [d[k] for k in ('x', 'y', 'z', 'w') if k in d]
                    vals.append(g('value')); ins.append(g('inSlope')); outs.append(g('outSlope'))
                if times:
                    self.curves[(path, kind)] = (np.array(times), np.array(vals), np.array(ins), np.array(outs))

    @staticmethod
    def _eval(c, t):
        times, vals, ins, outs = c
        if t <= times[0]:
            return vals[0]
        if t >= times[-1]:
            return vals[-1]
        k = int(np.searchsorted(times, t, side='right')) - 1
        t0, t1 = times[k], times[k + 1]
        dt = t1 - t0
        if dt <= 0:
            return vals[k + 1]
        u = (t - t0) / dt
        m0 = outs[k] * dt
        m1 = ins[k + 1] * dt
        # бесконечный наклон в Unity — ступенька
        if not (np.all(np.isfinite(m0)) and np.all(np.isfinite(m1))):
            return vals[k]
        h00 = 2 * u ** 3 - 3 * u ** 2 + 1
        h10 = u ** 3 - 2 * u ** 2 + u
        h01 = -2 * u ** 3 + 3 * u ** 2
        h11 = u ** 3 - u ** 2
        return h00 * vals[k] + h10 * m0 + h01 * vals[k + 1] + h11 * m1

    def sample(self, t):
        out = {}
        for (path, kind), c in self.curves.items():
            v = self._eval(c, t)
            if kind == 'rot':
                v = v / np.linalg.norm(v)
            out[(path, kind)] = v
        return out


def pose(prefab, layers, base_override=None):
    """layers: [(animator_fid, Clip, t)] → мировые матрицы всех Transform (Unity). base_override: {fid: 4x4 local}."""
    loc = {f: trs(d['p'], d['q'], d['s']) for f, d in prefab.tf.items()}
    for afid, clip, t in layers:
        pm = prefab.path_map(afid)
        smp = clip.sample(t)
        cur = {}
        for (path, kind), v in smp.items():
            f = afid if path == '' else pm.get(path)
            if f is None:
                continue
            d = cur.setdefault(f, dict(p=prefab.tf[f]['p'], q=prefab.tf[f]['q'], s=prefab.tf[f]['s']))
            if kind == 'rot':
                d['q'] = v
            elif kind == 'pos':
                d['p'] = v
            elif kind == 'scale':
                d['s'] = v
            elif kind == 'euler':
                d['q'] = euler_zxy(v)
        for f, d in cur.items():
            loc[f] = trs(d['p'], d['q'], d['s'])
    if base_override:
        loc.update(base_override)
    world = {}
    def walk(f, parent):
        world[f] = parent @ loc[f]
        for c in prefab.tf[f]['children']:
            walk(c, world[f])
    for r in prefab.root:
        walk(r, np.eye(4))
    return world, loc
