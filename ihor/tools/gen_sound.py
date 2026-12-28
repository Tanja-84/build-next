"""gen_sound.py — весь звук: инструменты, музыка, эффекты, ударные, взрывы и голоса → таблицы для snd.c."""
import struct
from concurrent.futures import ThreadPoolExecutor
from mdart import *
import music, songs, pcm
from instruments import INST, IDX, NAMES, E, EIDX, ENAMES, pack
W = lambda *a: struct.pack('>%dH' % len(a), *[int(v) & 0xFFFF for v in a])
res = {}
res['SND_INST'] = b''.join(pack(i) for i in INST.values())
# высота: 192 шага на октаву
res['SND_FNUM'] = W(*[round(144 * 261.6256 * 2 ** (i / 192.) * 2 ** 20 / 7670453 / 8) for i in range(192)])
res['SND_PER'] = W(*[round(3579545 / (32 * 16.3516 * 2 ** (i / 192.))) for i in range(192)])
# огибающие PSG
tab, body = [], b''
base = 4 + 2 * len(E)
for v in E.values(): tab.append(base + len(body)); body += bytes(v + ([] if v[-1] in (0xFE, 0) and 0xFF not in v else []))
res['SND_DATA'] = b'\0\0\0\0' + W(*tab) + body
# музыка
order = ['NONE', 'TITLE', 'BRIEF', 'WORLD', 'CAMP', 'CALM', 'CALM2', 'WAR', 'TRIBAL', 'ALIEN', 'LAMENT', 'BOSS', 'END', 'WIN', 'LOSE', 'QUEST', 'PARADE']
blob = bytearray(4 * len(order)); info = []
for i, n in enumerate(order):
    if n == 'NONE': continue
    S = songs.ALL[n](); tempo, tr = S.compile(); hdr = len(blob); blob += bytes(4 + 4 * len(tr)); struct.pack_into('>I', blob, 4 * i, hdr); struct.pack_into('>HBB', blob, hdr, tempo, len(tr), 0)
    for j, (ch, b) in enumerate(tr): o = len(blob); blob += b; struct.pack_into('>BBH', blob, hdr + 4 + 4 * j, ch, o >> 16, o & 0xFFFF)
    if len(blob) & 1: blob += b'\0'
    info.append('%s %d с' % (n, S.length() / 24 / S.bpm * 60))
res['SND_SONGS'] = bytes(blob)
# ударные в памяти Z80
k = pcm.kit(); adr = 0x700; tabk = [len(k)]; kb = b''
for b in k: tabk.append(adr + len(kb)); kb += b
assert len(kb) <= 0x1900, len(kb); res['SND_KIT'] = W(*tabk); res['SND_KITPCM'] = kb
# ---- эффекты: такт = кадр. Команды: ('i',инстр) ('v',громк) ('b',сдвиг) ('y',глуб,скор,задержка) ('e',огиб) ('n',нота,длина) ('r',длина) ('g',порто) ('x',арпеджио)
P3, NO, F4, F2 = 8, 9, 3, 1
def seq(*c):
    o = bytearray(); ln = None
    for q in c:
        a = q[0]
        if a in 'nrl' and len(q) > (2 if a in 'nl' else 1):
            d = q[-1]
            if d != ln: o += bytes([0x80 | (d - 1)]) if d <= 64 else bytes([0xCA, d]); ln = d
        if a == 'i': o += bytes([0xC0, IDX[q[1]]])
        elif a == 'v': o += bytes([0xC1, q[1]])
        elif a == 'b': o += bytes([0xC9, q[1] & 255])
        elif a == 'y': o += bytes([0xC3, q[1], q[2], q[3]])
        elif a == 'e': o += bytes([0xC7, EIDX[q[1]]])
        elif a == 'g': o += bytes([0xC2, q[1]])
        elif a == 'x': o += bytes([0xC6, q[1]])
        elif a == 'n': o += bytes([q[1]])
        elif a == 'l': o += bytes([0x62, q[1]])
        elif a == 'r': o += b'\x60'
    return bytes(o) + b'\xff'
def n(s): m = re.match(r'([a-g])([+-]?)(\d)', s); return music.PC[m[1]] + (m[2] == '+') - (m[2] == '-') + 12 * int(m[3])
import re
S = {}
def fx(name, prio, *tr, rnd=0): S[name] = (prio, rnd, tr)
fx('CLICK', 3, (P3, seq(('e', 'short'), ('n', n('c6'), 3))))
fx('OK', 4, (P3, seq(('e', 'short'), ('n', n('g5'), 3), ('n', n('d6'), 5))))
fx('DENY', 5, (P3, seq(('e', 'flat'), ('v', 112), ('n', n('d+3'), 5), ('r', 2), ('n', n('d3'), 8))))
fx('BACK', 4, (P3, seq(('e', 'short'), ('n', n('d6'), 3), ('n', n('g5'), 5))))
fx('TYPE', 1, (NO, seq(('v', 90), ('e', 'tick'), ('n', 4, 2))))
fx('PAGE', 4, (NO, seq(('v', 112), ('e', 'brush'), ('n', 5, 14))))
fx('SELECT', 3, (P3, seq(('e', 'pluck'), ('v', 112), ('n', n('e5'), 3), ('n', n('b5'), 7))))
fx('ORDER', 3, (P3, seq(('e', 'pluck'), ('v', 112), ('n', n('b5'), 3), ('n', n('f+5'), 7))))
fx('SWORD', 5, (F4, seq(('i', 'fx_blade'), ('v', 114), ('b', 4), ('n', n('e5'), 9))), rnd=1)
fx('CLUB', 5, (F4, seq(('i', 'fx_thud'), ('v', 122), ('b', -14), ('n', n('a3'), 9))), rnd=1)
fx('BITE', 5, (F4, seq(('i', 'fx_growl'), ('v', 114), ('b', -40), ('n', n('e3'), 6), ('b', 0), ('i', 'fx_thud'), ('n', n('c4'), 5))), rnd=1)
fx('BOW', 5, (F4, seq(('i', 'fx_bow'), ('v', 116), ('b', -30), ('n', n('d4'), 8))), rnd=1)
fx('ZAP', 6, (F4, seq(('i', 'fx_zap'), ('v', 118), ('b', -48), ('n', n('c6'), 14))), rnd=1)
fx('SPIT', 5, (F4, seq(('i', 'fx_growl'), ('v', 112), ('b', 60), ('n', n('c3'), 4), ('b', -50), ('n', n('g4'), 7))), rnd=1)
fx('FIRE', 5, (NO, seq(('v', 120), ('e', 'brush'), ('n', 5, 12), ('n', 6, 14))), (F4, seq(('i', 'fx_noise'), ('v', 106), ('b', -12), ('n', n('c3'), 18))))
fx('MAGIC', 6, (F4, seq(('i', 'fx_magic'), ('v', 118), ('n', n('d5'), 4), ('n', n('a5'), 4), ('n', n('e6'), 4), ('n', n('b6'), 16))))
fx('MIND', 6, (F4, seq(('i', 'theremin'), ('v', 120), ('y', 40, 22, 0), ('n', n('g5'), 40))))
fx('HEAL', 6, (F4, seq(('i', 'bell'), ('v', 112), ('n', n('f5'), 5), ('n', n('a5'), 5), ('n', n('c6'), 5), ('n', n('f6'), 22))))
fx('PREACH', 6, (F4, seq(('i', 'choir'), ('v', 122), ('n', n('d4'), 44))), (F2, seq(('i', 'choir'), ('v', 120), ('n', n('a4'), 44))))
fx('ROAR', 7, (F4, seq(('i', 'fx_growl'), ('v', 127), ('y', 20, 40, 0), ('b', -6), ('n', n('g2'), 46))), (NO, seq(('v', 116), ('e', 'brush'), ('n', 6, 30))))
fx('SPLASH', 5, (NO, seq(('v', 120), ('e', 'open'), ('n', 5, 18))), (P3, seq(('e', 'pluck'), ('v', 112), ('b', 40), ('n', n('c5'), 8))))
fx('DIE', 5, (F4, seq(('i', 'fx_cry'), ('v', 114), ('y', 8, 20, 0), ('b', -22), ('n', n('g4'), 22))), rnd=1)
fx('DIE_ORC', 5, (F4, seq(('i', 'fx_growl'), ('v', 118), ('y', 14, 30, 0), ('b', -16), ('n', n('d3'), 24))), rnd=1)
fx('DIE_BUG', 5, (F4, seq(('i', 'fx_zap'), ('v', 110), ('y', 40, 44, 0), ('b', -34), ('n', n('g6'), 18))), rnd=1)
fx('DIE_BEAST', 5, (F4, seq(('i', 'fx_cry'), ('v', 114), ('y', 20, 40, 0), ('b', 18), ('n', n('a3'), 7), ('b', -26), ('n', n('d4'), 16))), rnd=1)
fx('RANK', 6, (F4, seq(('i', 'brass'), ('v', 112), ('n', n('d4'), 5), ('n', n('f+4'), 5), ('n', n('a4'), 14))))
fx('LEVEL', 8, (F4, seq(('i', 'brass'), ('v', 122), ('n', n('d4'), 6), ('n', n('d4'), 4), ('n', n('g4'), 6), ('n', n('b4'), 6), ('n', n('d5'), 26))), (P3, seq(('e', 'pluck'), ('r', 16), ('n', n('d6'), 5), ('n', n('g6'), 5), ('n', n('b6'), 18))))
fx('COIN', 5, (P3, seq(('e', 'pluck'), ('v', 118), ('n', n('c+6'), 4), ('n', n('g+6'), 16))))
fx('SLURP', 4, (F4, seq(('i', 'fx_growl'), ('v', 108), ('b', 26), ('n', n('e3'), 12), ('b', 44), ('n', n('b3'), 8))), rnd=1)
fx('BUILD', 5, (F4, seq(('i', 'fx_blade'), ('v', 108), ('n', n('b4'), 9), ('i', 'fx_thud'), ('n', n('e4'), 9), ('i', 'fx_blade'), ('n', n('d5'), 9), ('i', 'fx_thud'), ('n', n('d4'), 9))))
fx('READY', 7, (F4, seq(('i', 'horn'), ('v', 124), ('n', n('a4'), 9), ('n', n('d5'), 22))))
fx('PLACE', 5, (F4, seq(('i', 'fx_thud'), ('v', 127), ('b', -10), ('n', n('e3'), 14))), (NO, seq(('v', 118), ('e', 'snare'), ('n', 6, 10))))
fx('ALARM', 9, (F4, seq(('i', 'fx_horn'), ('v', 124), ('n', n('e4'), 9), ('n', n('b4'), 13), ('n', n('e4'), 9), ('n', n('b4'), 18))))
fx('PICK', 6, (P3, seq(('e', 'pluck'), ('v', 116), ('n', n('d6'), 3), ('n', n('f+6'), 3), ('n', n('a6'), 3), ('n', n('d7'), 12))))
fx('HORN', 8, (F4, seq(('i', 'fx_horn'), ('v', 127), ('g', 6), ('n', n('d3'), 14), ('l', n('a3'), 56))), (F2, seq(('i', 'fx_horn'), ('v', 120), ('r', 14), ('n', n('d3'), 56))))
fx('MAGGOT', 9, (F4, seq(('i', 'fx_growl'), ('v', 127), ('y', 60, 14, 0), ('b', -2), ('n', n('c2'), 90))), (NO, seq(('v', 122), ('e', 'wind'), ('n', 6, 60))))
fx('BEAT', 9, (F4, seq(('i', 'fx_heart'), ('v', 127), ('b', -5), ('n', n('c3'), 10), ('n', n('a2'), 18))))
fx('CHICKEN', 4, (P3, seq(('e', 'short'), ('v', 118), ('b', 50), ('n', n('g5'), 3), ('r', 3), ('n', n('g5'), 3), ('r', 4), ('b', 90), ('n', n('a5'), 5), ('b', -70), ('n', n('e6'), 6))), rnd=1)
fx('WOLF', 6, (F4, seq(('i', 'theremin'), ('v', 122), ('g', 14), ('n', n('d4'), 10), ('l', n('a4'), 40), ('l', n('d4'), 34))), rnd=1)
fx('CROW', 4, (F4, seq(('i', 'fx_cry'), ('v', 104), ('y', 40, 56, 0), ('b', -20), ('n', n('d5'), 10), ('r', 5), ('n', n('d5'), 12))), rnd=1)
fx('BUBBLE', 4, (P3, seq(('e', 'short'), ('v', 114), ('b', 70), ('n', n('c5'), 4), ('r', 3), ('n', n('g5'), 4), ('r', 5), ('n', n('d5'), 5))), rnd=1)
fx('WIN', 9, (F4, seq(('i', 'brass'), ('v', 124), ('n', n('d4'), 8), ('n', n('f+4'), 8), ('n', n('a4'), 8), ('n', n('d5'), 40))))
fx('LOSE', 9, (F4, seq(('i', 'horn'), ('v', 124), ('n', n('d4'), 16), ('n', n('c+4'), 16), ('b', -3), ('n', n('c4'), 60))))
fx('TOLL', 7, (F4, seq(('i', 'bell'), ('v', 124), ('n', n('d4'), 110))), (F2, seq(('i', 'bell'), ('v', 114), ('n', n('a3'), 110))))
fx('STAMP', 7, (F4, seq(('i', 'fx_thud'), ('v', 127), ('b', -20), ('n', n('g3'), 14))), (NO, seq(('v', 124), ('e', 'snare'), ('n', 5, 12))))
fx('STEAM', 5, (NO, seq(('v', 122), ('e', 'crash'), ('n', 4, 34))))
fx('BIRD', 4, (P3, seq(('e', 'soft'), ('v', 106), ('b', 36), ('n', n('e6'), 5), ('b', -40), ('n', n('a6'), 4), ('r', 5), ('b', 30), ('n', n('f6'), 4), ('b', -30), ('n', n('b6'), 6))), rnd=1)
fx('DICE', 5, (NO, seq(('v', 118), ('e', 'tick'), ('n', 4, 3), ('n', 5, 4), ('n', 4, 3), ('n', 5, 5), ('n', 4, 6), ('n', 5, 8))))
fx('LAUGH', 6, (F4, seq(('i', 'fx_growl'), ('v', 118), *[c for i in range(6) for c in (('b', -30), ('n', n('c4') - i, 6), ('r', 3))])))
fx('TALK0', 2, (F4, seq(('i', 'bassoon'), ('v', 112), ('b', 9), ('n', n('a3'), 4))))
fx('TALK1', 2, (F4, seq(('i', 'clar'), ('v', 110), ('b', 10), ('n', n('c5'), 4))))
fx('TALK2', 2, (F4, seq(('i', 'pulse'), ('v', 108), ('x', 0x7C), ('n', n('d5'), 5))))
fx('TALK3', 2, (F4, seq(('i', 'choir'), ('v', 124), ('b', -4), ('n', n('d4'), 14))))
# слои к цифровым взрывам: шум и низ
LAY = dict(BOOM=((NO, seq(('v', 122), ('e', 'open'), ('n', 6, 20))), (F4, seq(('i', 'fx_thud'), ('v', 122), ('b', -9), ('n', n('d3'), 18)))),
           BIGBOOM=((NO, seq(('v', 127), ('e', 'crash'), ('n', 6, 40))), (F4, seq(('i', 'fx_thud'), ('v', 127), ('b', -4), ('n', n('a2'), 26), ('b', -3), ('n', n('e2'), 30)))),
           CANNON=((F4, seq(('i', 'fx_thud'), ('v', 120), ('b', -12), ('n', n('f3'), 12))),), THUNDER=((NO, seq(('v', 127), ('e', 'crash'), ('n', 5, 10), ('n', 6, 60))),), CRUMBLE=((NO, seq(('v', 118), ('e', 'open'), ('n', 6, 14), ('n', 6, 22))),))
hdr = open(os.path.join(ROOT, 'rom', 'snd.h'), encoding='utf-8').read(); names = re.search(r'enum \{ SFX_NONE,(.*?)SFX_COUNT', hdr, re.S)[1]; names = re.sub(r'/\*.*?\*/', '', names, flags=re.S); names = ['NONE'] + re.findall(r'SFX_(\w+)', names)
PC = pcm.effects(); fxb = bytearray(W(len(names)) + bytes(2 * len(names))); late = []
for i, k_ in enumerate(names):
    if k_ == 'NONE': continue
    if k_ in PC:
        o = len(fxb); struct.pack_into('>H', fxb, 2 + 2 * i, o); late.append((o + 4, k_)); fxb += struct.pack('>BBBBIH', dict(BOOM=7, BIGBOOM=8, CANNON=6, GUN=5, SPLAT=6, CRUMBLE=7, THUNDER=8, SHEEP=4, COW=4)[k_], 1, len(LAY.get(k_, ())), 0, 0, int(len(PC[k_]) / 10653. * 60)) + b'\0\0'; res['PCM_' + k_] = PC[k_]; tr = LAY.get(k_, ()); q = len(fxb); fxb += bytes(4 * len(tr))
        for j, (ch, b) in enumerate(tr): struct.pack_into('>BBH', fxb, q + 4 * j, ch, 0, len(fxb)); fxb += b
        if len(fxb) & 1: fxb += b'\0'
        continue
    assert k_ in S, 'нет эффекта ' + k_
    pr, rn, tr = S[k_]; o = len(fxb); struct.pack_into('>H', fxb, 2 + 2 * i, o); fxb += struct.pack('>BBBB', pr, 0, len(tr), rn) + bytes(4 * len(tr))
    for j, (ch, b) in enumerate(tr): struct.pack_into('>BBH', fxb, o + 4 + 4 * j, ch, 0, len(fxb)); fxb += b
    if len(fxb) & 1: fxb += b'\0'
res['SND_FX'] = bytes(fxb)
# ---- голоса
ents = []; jobs = []
for g, kind, vox, txt in pcm.LINES:
    if g == 'ANN': jobs.append(('VO_' + kind, vox, txt))
    else: jobs += [('VO_%s_%s%d' % (g, kind, i), vox, t) for i, t in enumerate(txt.split('|'))]
with ThreadPoolExecutor(4) as ex: data = list(ex.map(lambda j: pcm.say(j[1], j[2]), jobs))
tot = 0
for (nme, vox, txt), b in zip(jobs, data): res['PCM_' + nme] = b; tot += len(b); ents.append((nme, len(b), txt))
res['SND_VOICES'] = W(len(ents) + 1) + bytes(6 * (len(ents) + 1))
groups = ['DOGS', 'EMP', 'HORDE', 'COURT', 'COLL', 'HIVE', 'VELENA', 'ZHMYH', 'SELIE', 'OZRIK', 'URGA', 'COUNT']; bt = b''
idx = {e[0]: i + 1 for i, e in enumerate(ents)}
for g in groups:
    for kd in 'SGAM': c = [v for k_, v in idx.items() if re.match(r'VO_%s_%s\d$' % (g, kd), k_)]; bt += bytes([min(c), len(c)])
res['BARKS'] = bt
res['_fix'] = [('SND_FX', o, 'PCM_' + k_) for o, k_ in late] + [('SND_VOICES', 2 + 6 * (i + 1), 'PCM_' + e[0]) for i, e in enumerate(ents)]
v = bytearray(res['SND_VOICES'])
for i, e in enumerate(ents): struct.pack_into('>H', v, 2 + 6 * (i + 1) + 4, max(1, int(e[1] / 10653. * 60)))
res['SND_VOICES'] = bytes(v)
with open(os.path.join(BUILD, 'voices.h'), 'w', encoding='utf-8') as f: f.write('/* создано tools/gen_sound.py */\nenum { VO_NONE, ' + ', '.join(e[0] for e in ents) + ', VO_COUNT };\n')
save_res('sound', res)
print('звук: музыка %d байт (%s); эффекты %d; ударные %d; взрывы %d КБ; голоса %d шт, %d КБ' % (len(blob), ', '.join(info), len(fxb), len(kb), sum(map(len, PC.values())) // 1024, len(ents), tot // 1024))
