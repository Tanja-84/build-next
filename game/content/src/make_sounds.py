"""make_sounds.py — звуки и музыка базового контента из склада (вызывается из make_content.py).

Каждый звук: декодирование ffmpeg в моно 22050 Гц 16 бит → обрезка тишины в начале → не длиннее
max секунд (с затуханием в конце) → нормализация пика до −1 дБ → WAV (game/content/sounds), пакет
base.bnsounds собирает CMake. Громкость в движке задаёт манифест base.sounds (volume=, 0..256).

Музыка (ADR-0019, формат версии 2: дорожки 0..15) — по пакету на дорожку, game/content/musicN.bnsounds:
петля без щелчка (тишина по краям — прочь, стык — перекрёстное затухание или короткие затухания),
громкость выровнена по среднему уровню. WAV музыки занял бы в репозитории ~18 МБ, поэтому пакеты (IMA
ADPCM, вчетверо меньше) собирает здесь же штатный soundpack (по умолчанию build/core-only/soundpack,
иначе переменная BN_SOUNDPACK) — сборке они нужны готовыми. content.txt — состав контента для игры.
"""
import os
import subprocess
import tempfile
import wave

import numpy as np

RATE = 22050

# номер звука (sim/bn_sounds.h, без BN_SND_) → (файл склада, макс. длительность, громкость 0..256)
SOUNDS = [
    ('PISTOL',        'sounds/author-saltline-weapons/pistol/shot1.wav', 0.5, 256),   # DEVLOG #050: звуки автора (Saltline)
    ('LAUNCHER',      'sounds/rubberduck-scifi-50/rocket_01.ogg', 1.0, 230),
    ('THROW',         'sounds/rubberduck-100-sfx-2/sfx100v2_air_01.ogg', 0.45, 180),
    ('EXPLOSION',     'sounds/rubberduck-bang-25/cannon_01.ogg', 1.6, 256),
    ('RICOCHET',      'sounds/author-saltline-weapons/sl/ricochet1.wav', 0.8, 130),
    ('BOUNCE',        'sounds/rubberduck-metal-wood/metal_hit_01.ogg', 0.3, 160),
    ('DOOR_MOVE',     'sounds/kenney-scifi-sounds/doorOpen_000.ogg', 0.9, 180),
    ('DOOR_STOP',     'sounds/kenney-scifi-sounds/doorClose_000.ogg', 0.6, 200),
    ('LIFT_MOVE',     'sounds/rubberduck-scifi-50/loop_machine_01.ogg', 1.0, 160),
    ('SWITCH',        'sounds/rubberduck-100-sfx/switch_01.ogg', 0.35, 200),
    ('LOCKED',        'sounds/kenney-interface-sounds/error_006.ogg', 0.45, 200),
    ('PICKUP',        'sounds/facadegaikan-residue-sfx/ammopickup.ogg', 0.6, 200),
    ('PICKUP_WEAPON', 'sounds/reload-sounds/shotguncock_0.wav', 0.8, 220),
    ('PICKUP_KEY',    'sounds/rubberduck-metal-wood/keys_01.ogg', 0.7, 220),
    ('PLAYER_PAIN',   'sounds/haeldb-male-yelling/3grunt1.ogg', 0.6, 220),
    ('PLAYER_DIE',    'sounds/exewin-death-sounds/1.ogg', 1.3, 230),
    ('SPLASH',        'sounds/rubberduck-100-sfx/splash_01.ogg', 0.8, 200),
    ('TELEPORT',      'sounds/rubberduck-scifi-50/teleport_01.ogg', 1.0, 210),
    ('SECRET',        'sounds/kenney-digital-sfx/threeTone1.mp3', 1.0, 220),
    ('LEVEL_DONE',    'music/opengameart-cc0/srg774_dark-scifi_victory.ogg', 4.0, 220),
    ('TROOPER_ALERT', 'sounds/haeldb-male-yelling/yell1.ogg', 0.9, 220),
    ('TROOPER_PAIN',  'sounds/haeldb-male-yelling/1yell3.ogg', 0.6, 220),
    ('TROOPER_DIE',   'sounds/exewin-death-sounds/5.ogg', 1.3, 230),
    ('TROOPER_SHOT',  'sounds/author-saltline-weapons/rifle/shot1.wav', 0.7, 240),
    ('DRONE_ALERT',   'sounds/rubberduck-scifi-50/retro_beep_01.ogg', 0.5, 200),
    ('DRONE_DIE',     'sounds/rubberduck-scifi-50/retro_explosion.ogg', 1.1, 230),
    ('DRONE_SHOT',    'sounds/kenney-scifi-sounds/laserSmall_000.ogg', 0.5, 200),
    ('PLASMA_HIT',    'sounds/kenney-digital-sfx/zap1.mp3', 0.45, 190),
    ('GLASS',         'sounds/rubberduck-100-sfx/glass_01.ogg', 0.9, 200),
    ('QUAKE',         'sounds/kenney-scifi-sounds/lowFrequency_explosion_001.ogg', 2.0, 240),
    ('DEMOLISH',      'sounds/rubberduck-scifi-50/explosion_02.ogg', 1.6, 256),
    ('TRAIN',         'sounds/kenney-scifi-sounds/spaceEngineLow_000.ogg', 1.05, 180),
    ('EMPTY',         'sounds/author-saltline-weapons/pistol/dry.wav', 0.3, 170),
    ('HUM',           'sounds/rubberduck-100-sfx-2/sfx100v2_loop_machine_01.ogg', 1.6, 150),
    ('STARTER',       'sounds/kenney-interface-sounds/click_003.ogg', 0.12, 190),
    ('TUBE_ON',       'sounds/kenney-scifi-sounds/forceField_001.ogg', 0.45, 170),
    # шаги (ADR-0019; только оформление, game_ui): камень, металл, дерево, вода — по два на чередование ног
    ('STEP',          'sounds/qubodup-fantozzi-footsteps/Fantozzi-StoneL1.ogg', 0.35, 150),
    ('STEP2',         'sounds/qubodup-fantozzi-footsteps/Fantozzi-StoneR1.ogg', 0.35, 150),
    ('STEP_METAL',    'sounds/thimras-metal-footsteps/metal_steps_01.ogg', 0.35, 140),
    ('STEP_METAL2',   'sounds/thimras-metal-footsteps/metal_steps_02.ogg', 0.35, 140),
    ('STEP_WOOD',     'sounds/rubberduck-100-sfx-2/sfx100v2_footstep_wood_01.ogg', 0.35, 150),
    ('STEP_WOOD2',    'sounds/rubberduck-100-sfx-2/sfx100v2_footstep_wood_02.ogg', 0.35, 150),
    ('STEP_WATER',    'sounds/rubberduck-100-sfx-2/sfx100v2_footstep_wet_01.ogg', 0.4, 150),
    ('STEP_WATER2',   'sounds/rubberduck-100-sfx-2/sfx100v2_footstep_wet_02.ogg', 0.4, 150),
    ('LAND',          'sounds/yd-platformer-sounds/landing.ogg', 0.4, 170),
    # оружие (DEVLOG #050): звуки автора из его проекта Saltline / Trinity Arena — варианты выстрела, «хвост» эха
    # (помещение / под небом), гильзы, попадания по материалу, рикошеты, свист пули; слои собирает game_ui
    ('PISTOL2',        'sounds/author-saltline-weapons/pistol/shot2.wav', 0.5, 256),
    ('PISTOL3',        'sounds/author-saltline-weapons/pistol/shot3.wav', 0.5, 256),
    ('PISTOL4',        'sounds/author-saltline-weapons/pistol/shot4.wav', 0.5, 256),
    ('PISTOL_TAIL_IN', 'sounds/author-saltline-weapons/pistol/tail_in1.wav', 1.0, 160),
    ('PISTOL_TAIL_OUT', 'sounds/author-saltline-weapons/pistol/tail_out1.wav', 1.6, 110),
    ('RIFLE2',         'sounds/author-saltline-weapons/rifle/shot2.wav', 0.7, 240),
    ('RIFLE3',         'sounds/author-saltline-weapons/rifle/shot3.wav', 0.7, 240),
    ('RIFLE4',         'sounds/author-saltline-weapons/rifle/shot4.wav', 0.7, 240),
    ('RIFLE5',         'sounds/author-saltline-weapons/rifle/shot5.wav', 0.7, 240),
    ('RIFLE_TAIL_IN',  'sounds/author-saltline-weapons/rifle/tail_in1.wav', 1.4, 190),
    ('RIFLE_TAIL_IN2', 'sounds/author-saltline-weapons/rifle/tail_in2.wav', 1.4, 190),
    ('RIFLE_TAIL_OUT', 'sounds/author-saltline-weapons/rifle/tail_out1.wav', 2.2, 125),
    ('RIFLE_TAIL_OUT2', 'sounds/author-saltline-weapons/rifle/tail_out2.wav', 2.2, 125),
    ('SHELL',          'sounds/author-saltline-weapons/sl/shell1.wav', 0.4, 85),
    ('SHELL2',         'sounds/author-saltline-weapons/sl/shell2.wav', 0.4, 85),
    ('SHELL3',         'sounds/author-saltline-weapons/sl/shell3.wav', 0.4, 85),
    ('SHELL4',         'sounds/author-saltline-weapons/sl/shell4.wav', 0.4, 85),
    ('SHELL_METAL',    'sounds/author-saltline-weapons/sl/shell_metal1.wav', 0.6, 90),
    ('SHELL_METAL2',   'sounds/author-saltline-weapons/sl/shell_metal2.wav', 0.6, 90),
    ('SHELL_METAL3',   'sounds/author-saltline-weapons/sl/shell_metal3.wav', 0.6, 90),
    # DEVLOG #054: пуля о камень — сухой скол без глухого «тука» (у исходника 72–75 % энергии ниже 300 Гц —
    # на слух как попадание в тело, его слышно после каждого промаха); фильтр — HIGHPASS ниже, тише и короче
    ('IMPACT',         'sounds/author-saltline-weapons/sl/impact_concrete1.wav', 0.22, 120),
    ('IMPACT2',        'sounds/author-saltline-weapons/sl/impact_concrete2.wav', 0.22, 120),
    ('IMPACT3',        'sounds/author-saltline-weapons/sl/impact_concrete3.wav', 0.22, 120),
    ('IMPACT_METAL',   'sounds/author-saltline-weapons/sl/impact_metal1.wav', 0.5, 165),
    ('IMPACT_METAL2',  'sounds/author-saltline-weapons/sl/impact_metal2.wav', 0.5, 165),
    ('IMPACT_METAL3',  'sounds/author-saltline-weapons/sl/impact_metal3.wav', 0.5, 165),
    ('IMPACT_WOOD',    'sounds/author-saltline-weapons/sl/impact_wood1.wav', 0.25, 170),
    ('IMPACT_WOOD2',   'sounds/author-saltline-weapons/sl/impact_wood2.wav', 0.25, 170),
    ('IMPACT_WATER',   'sounds/author-saltline-weapons/sl/impact_water1.wav', 0.5, 150),
    ('IMPACT_WATER2',  'sounds/author-saltline-weapons/sl/impact_water2.wav', 0.5, 150),
    ('IMPACT_FLESH',   'sounds/author-saltline-weapons/sl/impact_flesh1.wav', 0.3, 170),
    ('IMPACT_FLESH2',  'sounds/author-saltline-weapons/sl/impact_flesh2.wav', 0.3, 170),
    ('IMPACT_FLESH3',  'sounds/author-saltline-weapons/sl/impact_flesh3.wav', 0.3, 170),
    ('IMPACT_GLASS',   'sounds/author-saltline-weapons/sl/impact_glass1.wav', 0.4, 140),
    ('RICOCHET2',      'sounds/author-saltline-weapons/sl/ricochet2.wav', 0.8, 130),
    ('RICOCHET3',      'sounds/author-saltline-weapons/sl/ricochet3.wav', 0.8, 130),
    ('WHIZ',           'sounds/author-saltline-weapons/sl/whiz1.wav', 0.25, 170),
    ('WHIZ2',          'sounds/author-saltline-weapons/sl/whiz2.wav', 0.25, 170),
    ('WHIZ3',          'sounds/author-saltline-weapons/sl/whiz3.wav', 0.25, 170),
]

# Дорожки музыки (src/platform/main_loop.c, MUSIC_*): номер, файл склада, громкость 0..256,
# обрезать тишину в начале и в конце, перекрёстное затухание стыка петли, с (0 — петля задумана автором:
# длина не меняется, на стыке — только затухания по 8 мс, без щелчка). Порядок — порядок в content.txt:
# браузер докачивает музыку после запуска в этом порядке (меню — первым).
MUSIC = [
    (1, 'music/opengameart-cc0/haeldb_loading-screen-loop.ogg', 150, False, False, 0.0),    # меню
    (0, 'music/opengameart-cc0/section31_night-prowler.ogg', 170, False, False, 0.4),       # «срез», карты модов
    (2, 'music/opengameart-cc0/srg774_dark-scifi_transmission.ogg', 170, True, True, 0.3),  # порталы
    (3, 'music/opengameart-cc0/johndekale_rocky-musicloop.ogg', 160, False, True, 0.0),     # «Зоопарк»
    (4, 'music/opengameart-cc0/kiluaboy_psycho-punch.ogg', 150, False, False, 0.0),        # ловушки
    (5, 'music/opengameart-cc0/srg774_dark-scifi_airy.ogg', 170, True, False, 0.3),        # прочие тестовые карты (в начале 0,5 с тишины)
]
MUSIC_RMS_DB = -17.0    # средний уровень дорожки после выравнивания (пик — не выше −0.5 дБ)


def decode(path):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-ac', '1', '-ar', str(RATE), '-f', 's16le',
                          '-acodec', 'pcm_s16le', '-'], check=True, capture_output=True).stdout
    return np.frombuffer(raw, dtype=np.int16).astype(np.float64)


def shape(a, max_s, fade_ms=30):
    thr = max(200.0, np.abs(a).max() * 0.02)
    loud = np.nonzero(np.abs(a) > thr)[0]
    if len(loud):
        a = a[max(0, loud[0] - int(RATE * 0.004)):]       # тишина в начале — прочь (4 мс запаса)
    n = int(RATE * max_s)
    if len(a) > n:
        a = a[:n].copy()
    f = min(len(a), int(RATE * fade_ms / 1000))
    a[-f:] *= np.linspace(1.0, 0.0, f)                     # без щелчка в конце
    f = min(len(a), int(RATE * 0.002))
    a[:f] *= np.linspace(0.0, 1.0, f)
    return a


# DEVLOG #054: звук → частота среза фильтра высоких частот (Гц): убрать низ, оставить треск
HIGHPASS = {'IMPACT': 900.0, 'IMPACT2': 900.0, 'IMPACT3': 900.0}


def highpass(a, fc, passes=2):
    """Баттерворт 2-го порядка (билинейное преобразование), passes раз подряд — крутизна 12 дБ/окт на проход."""
    w = np.tan(np.pi * fc / RATE)
    k = 1.0 / (1.0 + np.sqrt(2.0) * w + w * w)
    b0, b1, b2 = k, -2.0 * k, k
    a1, a2 = 2.0 * (w * w - 1.0) * k, (1.0 - np.sqrt(2.0) * w + w * w) * k
    for _ in range(passes):
        y = np.zeros_like(a)
        x1 = x2 = y1 = y2 = 0.0
        for i, x in enumerate(a):
            v = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
            x2, x1, y2, y1 = x1, x, y1, v
            y[i] = v
        a = y
    return a


def normalize(a, peak=29000.0):
    m = np.abs(a).max()
    return a * (peak / m) if m > 0 else a


_STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
         107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
         876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428,
         4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
         22385, 24623, 27086, 29794, 32767]
_IDX = [-1, -1, -1, -1, 2, 4, 6, 8]
PCM_BELOW_DB = 20.0     # ADPCM хуже этого (выстрелы: шум на полной громкости) — звук хранится без сжатия
# главные выстрелы (DEVLOG #050) — всегда без сжатия: их слышно громче всего и чаще всего
PCM_ALWAYS = {'PISTOL', 'PISTOL2', 'PISTOL3', 'PISTOL4', 'TROOPER_SHOT', 'RIFLE2', 'RIFLE3', 'RIFLE4', 'RIFLE5'}


def adpcm_snr(a):
    """Тот же кодер IMA ADPCM, что в src/audio/soundpack.c: отношение сигнал/шум, дБ."""
    x = np.clip(np.round(a), -32768, 32767).astype(int)
    p, i, err = 0, 0, 0.0
    for s in x:
        d, st, c = int(s) - p, _STEP[i], 0
        if d < 0:
            c, d = 8, -d
        if d >= st:
            c, d = c | 4, d - st
        st >>= 1
        if d >= st:
            c, d = c | 2, d - st
        st >>= 1
        if d >= st:
            c |= 1
        st = _STEP[i]
        dd = (st >> 3) + (st if c & 4 else 0) + ((st >> 1) if c & 2 else 0) + ((st >> 2) if c & 1 else 0)
        p = max(-32768, min(32767, p - dd if c & 8 else p + dd))
        i = max(0, min(88, i + _IDX[c & 7]))
        err += float(s - p) ** 2
    sig = float((x.astype(np.float64) ** 2).sum())
    return 10 * np.log10(sig / max(err, 1e-9))


def loudness_db(a):
    return 20 * np.log10(np.sqrt((a ** 2).mean()) / 32768.0 + 1e-12)


def loopify(a, trim_head, trim_tail, xfade_s):
    """Петля без щелчка: тишина по краям — прочь; стык — перекрёстное затухание (конец, затухая,
    ложится на начало, длина короче на xfade_s) или, для петель автора, затухания по 8 мс."""
    thr = np.abs(a).max() * 0.003
    loud = np.nonzero(np.abs(a) > thr)[0]
    if len(loud):
        a = a[(loud[0] if trim_head else 0):(loud[-1] + 1 if trim_tail else len(a))]
    a = a.copy()
    x = int(RATE * xfade_s)
    if x > 0:
        t = np.linspace(0.0, 1.0, x)
        a[:x] = a[:x] * np.sqrt(t) + a[-x:] * np.sqrt(1.0 - t)
        return a[:-x]
    f = int(RATE * 0.008)
    a[:f] *= np.linspace(0.0, 1.0, f)
    a[-f:] *= np.linspace(1.0, 0.0, f)
    return a


def level(a):
    """К среднему уровню MUSIC_RMS_DB; пик не выше −0.5 дБ."""
    g = 10 ** ((MUSIC_RMS_DB - loudness_db(a)) / 20)
    g = min(g, 31000.0 / max(np.abs(a).max(), 1.0))
    return a * g


def soundpack_tool():
    tool = os.environ.get('BN_SOUNDPACK') or os.path.join(os.path.dirname(__file__), '..', '..', '..', 'build',
                                                          'core-only', 'soundpack')
    if not os.path.exists(tool):
        raise SystemExit('make_sounds: no soundpack (%s): build it (cmake --workflow --preset core) or set BN_SOUNDPACK'
                         % tool)
    return tool


def write_wav(path, a):
    pcm = np.clip(np.round(a), -32768, 32767).astype('<i2')
    with wave.open(path, 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(pcm.tobytes())


def write_music(lib, out):
    """Пакет на дорожку: game/content/musicN.bnsounds (штатный soundpack, IMA ADPCM)."""
    tool = soundpack_tool()
    for f in os.listdir(out):
        if f.startswith('music') and f.endswith('.bnsounds'):
            os.remove(os.path.join(out, f))
    files = []
    with tempfile.TemporaryDirectory() as tmp:
        for num, rel, vol, th, tt, xf in MUSIC:
            a = level(loopify(decode(os.path.join(lib, rel)), th, tt, xf))
            write_wav(os.path.join(tmp, 'track.wav'), a)
            with open(os.path.join(tmp, 'music.sounds'), 'w', encoding='utf-8') as f:
                f.write('music %d track.wav volume=%d\n' % (num, vol))
            fn = 'music%d.bnsounds' % num
            subprocess.run([tool, 'build', os.path.join(out, fn), os.path.join(tmp, 'music.sounds')], check=True,
                           capture_output=True)
            files.append(fn)
            print('music %d: %.1f s, %d KB (%s)' % (num, len(a) / RATE, os.path.getsize(os.path.join(out, fn)) // 1024,
                                                  os.path.basename(rel)))
    return files


def write_sounds(lib, out):
    sd = os.path.join(out, 'sounds')
    os.makedirs(sd, exist_ok=True)
    for f in os.listdir(sd):
        if f.endswith('.wav'):
            os.remove(os.path.join(sd, f))
    old = os.path.join(out, 'music')                      # было до пакетов музыки: music/track0.wav
    if os.path.isdir(old):
        for f in os.listdir(old):
            os.remove(os.path.join(old, f))
        os.rmdir(old)
    lines = ['# base.sounds — манифест soundpack базового контента (делает game/content/src/make_sounds.py).',
             '# sfx ИМЯ (sim/bn_sounds.h) → WAV 22050 Гц моно; volume — 0..256; пакет — content/base.bnsounds',
             '# (IMA ADPCM, pcm — без сжатия). Звуков, которых здесь нет, — синтезированные; музыка — musicN.bnsounds.']
    total = 0
    for name, rel, max_s, vol in SOUNDS:
        a = decode(os.path.join(lib, rel))
        if name in HIGHPASS:
            a = highpass(a, HIGHPASS[name])
        a = normalize(shape(a, max_s))
        fn = name.lower() + '.wav'
        write_wav(os.path.join(sd, fn), a)
        total += len(a)
        snr = adpcm_snr(a)
        lines.append(('sfx %-14s sounds/%-20s volume=%d%s' % (name, fn, vol, ' pcm' if snr < PCM_BELOW_DB or name in PCM_ALWAYS else '')).rstrip()
                     + '   # ADPCM %.0f dB' % snr)
    with open(os.path.join(out, 'base.sounds'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')
    print('sounds: %d, %.1f s' % (len(SOUNDS), total / RATE))
    music = write_music(lib, out)
    src = ['kind\tid\tname\tsource (assets/library/)']
    src += ['sfx\t%s\t%s.wav\t%s' % (n, n.lower(), rel) for n, rel, _, _ in SOUNDS]
    src += ['music\t%d\tmusic%d.bnsounds\t%s' % (m[0], m[0], m[1]) for m in MUSIC]
    with open(os.path.join(out, 'sources_sounds.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(src) + '\n')
    txt = ['# content.txt — состав базового контента (делает game/content/src/make_sounds.py; ADR-0018, ADR-0019).',
           '# tiles|sounds|music ФАЙЛ: игра грузит их по порядку поверх процедурных тайлов и синтезированных звуков;',
           '# музыку — когда файл есть (браузер докачивает её после запуска, в этом порядке).',
           'tiles  base.bntiles', 'tiles  roofrun.bntiles',          # DEVLOG #056: пак автора ROOFRUN — поверх базы
           'sounds base.bnsounds', 'sounds roofrun.bnsounds'] + ['music  %s' % f for f in music]
    with open(os.path.join(out, 'content.txt'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(txt) + '\n')
