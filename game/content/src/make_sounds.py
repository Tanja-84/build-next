"""make_sounds.py — звуки и музыка базового контента из склада (вызывается из make_content.py).

Каждый звук: декодирование ffmpeg в моно 22050 Гц 16 бит → обрезка тишины в начале → не длиннее
max секунд (с затуханием в конце) → нормализация пика до −1 дБ → WAV. Музыка — так же, без обрезки.
Громкость в движке задаёт манифест base.sounds (volume=, 0..256), а не уровень файла.
"""
import os
import subprocess
import wave

import numpy as np

RATE = 22050

# номер звука (sim/bn_sounds.h, без BN_SND_) → (файл склада, макс. длительность, громкость 0..256)
SOUNDS = [
    ('PISTOL',        'sounds/kurt-gunshots/22 Pistol.ogg', 0.7, 230),
    ('LAUNCHER',      'sounds/rubberduck-scifi-50/rocket_01.ogg', 1.0, 230),
    ('THROW',         'sounds/rubberduck-100-sfx-2/sfx100v2_air_01.ogg', 0.45, 180),
    ('EXPLOSION',     'sounds/rubberduck-bang-25/cannon_01.ogg', 1.6, 256),
    ('RICOCHET',      'sounds/kenney-scifi-sounds/impactMetal_000.ogg', 0.45, 150),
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
    ('TROOPER_SHOT',  'sounds/kurt-gunshots/22 Magnum.ogg', 0.7, 210),
    ('DRONE_ALERT',   'sounds/rubberduck-scifi-50/retro_beep_01.ogg', 0.5, 200),
    ('DRONE_DIE',     'sounds/rubberduck-scifi-50/retro_explosion.ogg', 1.1, 230),
    ('DRONE_SHOT',    'sounds/kenney-scifi-sounds/laserSmall_000.ogg', 0.5, 200),
    ('PLASMA_HIT',    'sounds/kenney-digital-sfx/zap1.mp3', 0.45, 190),
    ('GLASS',         'sounds/rubberduck-100-sfx/glass_01.ogg', 0.9, 200),
    ('QUAKE',         'sounds/kenney-scifi-sounds/lowFrequency_explosion_001.ogg', 2.0, 240),
    ('DEMOLISH',      'sounds/rubberduck-scifi-50/explosion_02.ogg', 1.6, 256),
    ('TRAIN',         'sounds/kenney-scifi-sounds/spaceEngineLow_000.ogg', 1.05, 180),
    ('EMPTY',         'sounds/facadegaikan-residue-sfx/emptyclip.ogg', 0.4, 180),
    ('HUM',           'sounds/rubberduck-100-sfx-2/sfx100v2_loop_machine_01.ogg', 1.6, 150),
    ('STARTER',       'sounds/kenney-interface-sounds/click_003.ogg', 0.12, 190),
    ('TUBE_ON',       'sounds/kenney-scifi-sounds/forceField_001.ogg', 0.45, 170),
]

# дорожка музыки 0 — уровень (по кругу; начало и конец одной громкости — петля без провала)
MUSIC = [
    (0, 'music/opengameart-cc0/section31_night-prowler.ogg', 170),
]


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


def write_wav(path, a):
    pcm = np.clip(np.round(a), -32768, 32767).astype('<i2')
    with wave.open(path, 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(pcm.tobytes())


def write_sounds(lib, out):
    sd, md = os.path.join(out, 'sounds'), os.path.join(out, 'music')
    for d in (sd, md):
        os.makedirs(d, exist_ok=True)
        for f in os.listdir(d):
            if f.endswith('.wav'):
                os.remove(os.path.join(d, f))
    lines = ['# base.sounds — манифест soundpack базового контента (делает game/content/src/make_sounds.py).',
             '# sfx ИМЯ (sim/bn_sounds.h) или music НОМЕР → WAV 22050 Гц моно; volume — 0..256; пакет —',
             '# content/base.bnsounds (IMA ADPCM). Звуки, которых здесь нет, остаются синтезированными.']
    total = 0
    for name, rel, max_s, vol in SOUNDS:
        a = normalize(shape(decode(os.path.join(lib, rel)), max_s))
        fn = name.lower() + '.wav'
        write_wav(os.path.join(sd, fn), a)
        total += len(a)
        snr = adpcm_snr(a)
        lines.append(('sfx %-14s sounds/%-20s volume=%d%s' % (name, fn, vol, ' pcm' if snr < PCM_BELOW_DB else '')).rstrip()
                     + '   # ADPCM %.0f dB' % snr)
    for num, rel, vol in MUSIC:
        a = decode(os.path.join(lib, rel))
        a = normalize(a, 30000.0)
        fn = 'track%d.wav' % num
        write_wav(os.path.join(md, fn), a)
        lines.append('music %d music/%s volume=%d' % (num, fn, vol))
        print('music %d: %.1f s' % (num, len(a) / RATE))
    with open(os.path.join(out, 'base.sounds'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')
    src = ['kind\tid\tname\tsource (assets/library/)']
    src += ['sfx\t%s\t%s.wav\t%s' % (n, n.lower(), rel) for n, rel, _, _ in SOUNDS]
    src += ['music\t%d\ttrack%d.wav\t%s' % (num, num, rel) for num, rel, _ in MUSIC]
    with open(os.path.join(out, 'sources_sounds.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(src) + '\n')
    print('sounds: %d, %.1f s' % (len(SOUNDS), total / RATE))
