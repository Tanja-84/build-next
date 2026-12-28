"""pcm.py — цифровой звук: ударные и взрывы синтезом, голоса через RHVoice (голоса aleksandr, anna, elena, irina), всё — в 8 бит, 10653 Гц."""
import os, subprocess, wave, tempfile
import numpy as np
SR = 10653; HI = SR * 4
rs = np.random.RandomState(4242)
def t_(sec): return np.arange(int(sec * HI)) / HI
def lp(x, f, n=2):
    f = np.broadcast_to(f, x.shape); a = 1 - np.exp(-2 * np.pi * np.clip(f, 10, HI * .45) / HI); y = x.astype(float)
    for _ in range(n):
        o = np.empty_like(y); s = 0.
        for i in range(len(y)): s += a[i] * (y[i] - s); o[i] = s
        y = o
    return y
def hp(x, f, n=1): return x - lp(x, f, n)
def noise(sec): return rs.uniform(-1, 1, int(sec * HI))
def env(t, d, a=.001): return np.minimum(1, t / a) * np.exp(-t / d)
def sweep(t, f0, f1, d): return np.sin(2 * np.pi * np.cumsum(f1 + (f0 - f1) * np.exp(-t / d)) / HI)
def norm(x, v=1.): m = np.abs(x).max(); return x / m * v if m > 0 else x
def fft_resample(x, sr0, sr1, cut=None):
    """передискретизация через спектр: чистая, без наложения"""
    n = len(x); pad = 256; x = np.concatenate([np.zeros(pad), x, np.zeros(pad)]); N = len(x); X = np.fft.rfft(x); f = np.fft.rfftfreq(N, 1 / sr0); c = cut or min(sr0, sr1) * .47
    X *= np.clip((c * 1.06 - f) / (c * .06), 0, 1); m = int(round(N * sr1 / sr0)); y = np.fft.irfft(np.concatenate([X, np.zeros(max(0, m // 2 + 1 - len(X)))])[:m // 2 + 1], m) * m / N; k = int(pad * sr1 / sr0); return y[k:len(y) - k]
def to8(x, amp, tail=True):
    """→ байты 1..255 вокруг 0x80 с нулём в конце; лёгкий шум-дизеринг против «песка»"""
    y = x * amp + rs.uniform(-.35, .35, len(x)) * (np.abs(x) > .01); b = np.clip(np.round(y) + 128, 1, 255).astype(np.uint8); return bytes(b) + b'\0'
def down(x): return fft_resample(x, HI, SR, 5000)
def fade(x, sec=.01): n = int(sec * SR); y = x.copy(); y[-n:] *= np.linspace(1, 0, n); return y
def kit():
    o = []
    t = t_(.118); k = sweep(t, 190, 46, .022) * env(t, .06) + hp(noise(.118), 2500) * env(t, .004) * .5; o.append(np.tanh(k * 1.8))
    t = t_(.138); s = sweep(t, 330, 180, .02) * env(t, .035) * .8 + hp(noise(.138), 900) * env(t, .05) * .9; o.append(np.tanh(s * 1.7))
    t = t_(.118); o.append(np.tanh((sweep(t, 260, 105, .05) * env(t, .06) + hp(noise(.118), 1500) * env(t, .006) * .3) * 1.7))
    t = t_(.142); o.append(np.tanh((sweep(t, 125, 58, .05) * env(t, .085) + lp(noise(.142), 700) * env(t, .02) * 1.4) * 1.9))
    t = t_(.080); a = sum(np.sin(2 * np.pi * f * t) * w for f, w in ((1130, 1), (1710, .8), (2560, .7), (3890, .5), (4720, .35))) * env(t, .03) + hp(noise(.08), 3000) * env(t, .003); o.append(np.tanh(a * .9))
    return [to8(fade(norm(down(x)), .008), 84) for x in o]                 # сумму с голосом ограничивает драйвер
def crackle(sec, rate, d=.002): x = np.zeros(int(sec * HI)); idx = rs.randint(0, len(x), int(rate * sec)); x[idx] = rs.uniform(-1, 1, len(idx)); k = np.exp(-np.arange(int(d * HI * 5)) / (d * HI)); return np.convolve(x, k)[:len(x)]
def effects():
    o = {}
    def put(n, x, amp=112): x = down(np.tanh(norm(x) * 1.6)); o[n] = to8(fade(norm(x), .03), amp)
    t = t_(.62); n = noise(.62); put('BOOM', lp(n, 250 + 4200 * np.exp(-t / .09)) * env(t, .17, .002) * 2.4 + sweep(t, 110, 34, .09) * env(t, .16) * 1.1 + crackle(.62, 120) * env(t, .3) * .5)
    t = t_(1.35); n = noise(1.35); put('BIGBOOM', lp(n, 160 + 3800 * np.exp(-t / .16)) * env(t, .42, .003) * 3 + sweep(t, 90, 26, .2) * env(t, .34) * 1.2 + crackle(1.35, 160) * env(t, .5) * .6)
    t = t_(.42); n = noise(.42); put('CANNON', lp(n, 300 + 3000 * np.exp(-t / .04)) * env(t, .10) * 2 + sweep(t, 140, 40, .05) * env(t, .11) * 1.3)
    t = t_(.24); n = noise(.24); put('GUN', hp(n, 700) * env(t, .012) * 1.5 + lp(n, 1800 * np.exp(-t / .1) + 300) * env(t, .055) * 1.6)
    t = t_(.34); n = noise(.34); w = lp(n, 500 + 900 * np.abs(np.sin(2 * np.pi * 13 * t))) * (np.exp(-t / .05) + .7 * np.exp(-((t - .09) / .02) ** 2) + .5 * np.exp(-((t - .17) / .03) ** 2)); put('SPLAT', w * 2 + sweep(t, 300, 90, .03) * env(t, .03) * .5)
    t = t_(.95); n = noise(.95); r = np.zeros_like(t)
    for i in range(16): a = i * .045 + rs.uniform(0, .03); m = t >= a; r[m] += (np.sin(2 * np.pi * rs.uniform(90, 420) * (t[m] - a)) + rs.uniform(-1, 1, m.sum()) * .8) * np.exp(-(t[m] - a) / .035) * rs.uniform(.4, 1)
    put('CRUMBLE', lp(r, 1500) + lp(n, 400) * env(t, .3) * .7)
    t = t_(1.9); n = noise(1.9); r = lp(n, 120 + 2400 * np.exp(-t / .12)) * (np.exp(-t / .5) + .7 * np.exp(-((t - .45) / .12) ** 2) + .5 * np.exp(-((t - .9) / .2) ** 2)); put('THUNDER', r + crackle(1.9, 500, .0008) * np.exp(-t / .08) * 1.5)
    t = t_(.62); f0 = 330 + 18 * np.sin(2 * np.pi * 9 * t); ph = np.cumsum(f0) / HI; b = sum(np.sin(2 * np.pi * k * ph) * np.exp(-((k * 330 - 950) / 520.) ** 2 / 2 + 0) for k in range(1, 14)) * (1 + .55 * np.sin(2 * np.pi * 19 * t)) * np.minimum(1, t / .05) * np.clip((.6 - t) / .12, 0, 1); put('SHEEP', b + lp(noise(.62), 2500) * .08, 84)
    t = t_(1.0); f0 = 118 + 26 * np.sin(np.pi * np.clip(t / .9, 0, 1)); ph = np.cumsum(f0) / HI; b = sum(np.sin(2 * np.pi * k * ph) * (np.exp(-((k * 130 - 430) / 230.) ** 2 / 2) + .35 * np.exp(-((k * 130 - 1250) / 260.) ** 2 / 2)) for k in range(1, 26)) * np.minimum(1, t / .12) * np.clip((.98 - t) / .2, 0, 1); put('COW', b, 90)
    return o
# ---- голоса: (голос RHVoice, высота %, темп %, сжатие формант, кольцевая модуляция Гц, перегруз, эхо)
VOX = dict(DOGS=('aleksandr', 92, 118, .93, 0, 1.6, 0), EMP=('aleksandr', 100, 112, 1.0, 0, 2.4, 0), HORDE=('aleksandr', 80, 122, .74, 0, 3.0, 0), COURT=('elena', 106, 104, 1.03, 0, 1.2, .35), COLL=('aleksandr', 118, 112, 1.10, 0, 1.4, 0), HIVE=('irina', 96, 112, .88, 63, 1.8, .2),
           VELENA=('irina', 88, 116, .95, 0, 1.6, 0), ZHMYH=('aleksandr', 88, 120, .68, 0, 2.6, 0), SELIE=('anna', 118, 112, 1.10, 0, 1.2, .15), OZRIK=('aleksandr', 126, 106, 1.06, 0, 1.4, 0), URGA=('elena', 78, 112, .80, 0, 2.2, 0), COUNT=('aleksandr', 72, 100, .80, 41, 2.0, .3), NEWS=('irina', 104, 118, 1.0, 0, 3.0, 0), GOD=('aleksandr', 60, 78, .58, 0, 2.4, .5), KETTLE=('irina', 120, 96, 1.0, 0, 1.4, .25))
LINES = [ # (группа, вид, фраза): S — выбран, G — пошёл, A — в бой, M — надоели
 ('ANN', 'ALARM', 'NEWS', 'Нас атакуют!'), ('ANN', 'WIN', 'NEWS', 'Победа!'), ('ANN', 'LOSE', 'NEWS', 'Поражение.'), ('ANN', 'LOGO', 'KETTLE', 'Ко-тёл!'), ('ANN', 'READY', 'NEWS', 'Здание готово.'), ('ANN', 'NOICHOR', 'NEWS', 'Мало ихора.'), ('ANN', 'NOMEAT', 'NEWS', 'Мало мяса.'), ('ANN', 'TITLE', 'GOD', 'Ихор.'), ('ANN', 'DRINK', 'GOD', 'Пить.'), ('ANN', 'WAKE', 'GOD', 'Кто здесь?'),
 ('DOGS', 'S', 'DOGS', 'Чего?|Псы слушают!|Плати, пойду.'), ('DOGS', 'G', 'DOGS', 'Идём!|Уже бегу.|За отдельную плату.'), ('DOGS', 'A', 'DOGS', 'Фас!|Бей, круши!'), ('DOGS', 'M', 'DOGS', 'Погладить меня решил?'),
 ('EMP', 'S', 'EMP', 'Согласно уставу.|Да, господин!|Порядок прежде всего.'), ('EMP', 'G', 'EMP', 'Марш!|Выполняю приказ.'), ('EMP', 'A', 'EMP', 'За мир! Огонь!|Принуждаю к миру!'), ('EMP', 'M', 'EMP', 'Это не по уставу!'),
 ('HORDE', 'S', 'HORDE', 'Чё надо?|Рубить?|Голодный.'), ('HORDE', 'G', 'HORDE', 'Топаем!|Пошёл, пошёл.'), ('HORDE', 'A', 'HORDE', 'Мясо!|Рубить!'), ('HORDE', 'M', 'HORDE', 'Съем!'),
 ('COURT', 'S', 'COURT', 'Мы помним.|Говори, смертный.|Слушаю.'), ('COURT', 'G', 'COURT', 'Легко.|Как листопад.'), ('COURT', 'A', 'COURT', 'Красиво умрёшь.|Без сожалений.'), ('COURT', 'M', 'COURT', 'Как скучно.'),
 ('COLL', 'S', 'COLL', 'Гипотеза?|Осторожно, горячо!|Есть идея?'), ('COLL', 'G', 'COLL', 'Проверим.|Логично.'), ('COLL', 'A', 'COLL', 'Эксперимент!|Наука требует жертв!'), ('COLL', 'M', 'COLL', 'Вы — погрешность.'),
 ('HIVE', 'S', 'HIVE', 'Считаем.|Мы тут соседи.|Сигнал принят.'), ('HIVE', 'G', 'HIVE', 'Ползём.|Вектор задан.'), ('HIVE', 'A', 'HIVE', 'Вкусно?|Списать.'), ('HIVE', 'M', 'HIVE', 'Ошибка. Ошибка.'),
 ('VELENA', 'S', 'VELENA', 'Грош слушает.|Ну что ещё?'), ('VELENA', 'G', 'VELENA', 'Пошли.|Дорого обойдётся.'), ('VELENA', 'A', 'VELENA', 'Псы, фас!|Ничего личного.'), ('VELENA', 'M', 'VELENA', 'Жизнь — грош. Моя — два.'),
 ('ZHMYH', 'S', 'ZHMYH', 'Жмых варит!|Кто голодный?'), ('ZHMYH', 'G', 'ZHMYH', 'Несу котёл.|Отбивная, но!'), ('ZHMYH', 'A', 'ZHMYH', 'На фарш!|Кушать подано!'), ('ZHMYH', 'M', 'ZHMYH', 'Перчику?'),
 ('SELIE', 'S', 'SELIE', 'Да, капитан.|Лес слышит.'), ('SELIE', 'G', 'SELIE', 'Бегу.|Тише.'), ('SELIE', 'A', 'SELIE', 'Стреляю.|Прости.'), ('SELIE', 'M', 'SELIE', 'Щекотно!'),
 ('OZRIK', 'S', 'OZRIK', 'Наука слушает.|Формально, я маг.'), ('OZRIK', 'G', 'OZRIK', 'Допустим.|Иду, иду.'), ('OZRIK', 'A', 'OZRIK', 'Сейчас рванёт!|По расчётам, бабах!'), ('OZRIK', 'M', 'OZRIK', 'Не трогайте приборы!'),
 ('URGA', 'S', 'URGA', 'Каган слушает.|Говори.'), ('URGA', 'G', 'URGA', 'Вперёд.|Меня не продать.'), ('URGA', 'A', 'URGA', 'За Рёбра!|Рвите их!'), ('URGA', 'M', 'URGA', 'Руки оторву.'),
 ('COUNT', 'S', 'COUNT', 'Сто двенадцать.|Учтено.'), ('COUNT', 'G', 'COUNT', 'Погружаюсь.|Баланс.'), ('COUNT', 'A', 'COUNT', 'Вычитание.|Списываю.'), ('COUNT', 'M', 'COUNT', 'Девяносто девять. Шутка.')]
def say(vox, text):
    v, pitch, rate, fm, ring, drive, echo = VOX[vox]; d = tempfile.mkdtemp(); f = os.path.join(d, 'a.wav')
    subprocess.run(['RHVoice-test', '-p', v, '-t', str(pitch), '-r', str(rate), '-R', '24000', '-o', f], input=text.encode('utf-8'), check=True, stderr=subprocess.DEVNULL)
    w = wave.open(f); sr = w.getframerate(); x = np.frombuffer(w.readframes(w.getnframes()), np.int16).astype(float) / 32768; w.close(); os.remove(f); os.rmdir(d)
    e = np.convolve(np.abs(x), np.ones(400) / 400, 'same'); on = np.nonzero(e > e.max() * .045)[0]; x = x[max(0, on[0] - 300):on[-1] + 700]
    x = fft_resample(x, sr * fm, SR, 5000)                               # форманты и высота вместе; темп подобран заранее
    x = norm(x); k = np.convolve(np.abs(x), np.ones(220) / 220, 'same'); x = x / (k * .75 + .10 * k.max())        # выравнивание громкости
    x = x - np.concatenate([[0], x[:-1]]) * .45                          # ярче: компенсация фильтра приставки
    if ring: t = np.arange(len(x)) / SR; x = x * (.55 + .45 * np.sign(np.sin(2 * np.pi * ring * t))) + .25 * x * np.sin(2 * np.pi * ring * 3.1 * t)
    if echo:
        y = np.concatenate([x, np.zeros(int(.16 * SR))])
        for dl, g in ((.045, echo), (.09, echo * .6), (.14, echo * .35)): n = int(dl * SR); y[n:n + len(x)] += x * g
        x = y
    x = np.tanh(norm(x) * drive) / np.tanh(drive); x[np.abs(x) < .012] = 0; return to8(fade(norm(x), .02), 104)
