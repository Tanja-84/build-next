"""songs.py — музыка «Ихора». Главная тема (ре минор) и колыбельная Миры (фа мажор) проходят через весь альбом."""
from music import *
from instruments import IDX, EIDX
KIT = dict(k=0, s=1, t=2, l=3, c=4)
N = dict(h=(4, 'hat', 10), H=(4, 'hat', 13), o=(4, 'open', 10), C=(5, 'crash', 13), b=(5, 'brush', 11), x=(4, 'shake', 11), y=(4, 'shake', 8), w=(6, 'wind', 10), t=(4, 'tick', 12), T=(4, 'tick', 15), s=(5, 'snare', 12))
def new(name, bpm, beats=4, loop=0): return Song(name, bpm, IDX, EIDX, beats, loop)

def title():
    S = new('TITLE', 84, loop=4)
    ch0 = 'Dm Bb/D Gm/D A'; A = 'Dm Bb Gm A Dm Bb C Dm'; A2 = 'Dm Bb F C Gm Dm/A A7 Dm'; Bp = 'F C Dm Bb F C Bb A'; A3 = 'Dm Bb Gm A Bb C Dm Dm'
    m = S['FM1']; m.mml('@bell v11 q0 o4 l4 | d a >d<a | d b- >d<b- | d b- >d<b- | c+ a >c+<a')
    m.mml('@horn v13 y4,6,20 | d4. e8 f4 a4 | b-2 a8 g8 f4 | g4. a8 b-4 >d4< | a2 >c+2< | >d4. c8< b-4 a4 | b-4 a8 g8 f4 d4 | e4. f8 g4 >c4< | >d1<')
    m.mml('@brass v13 y3,6,20 | >d4. e8 f4 d4 | f4. e8 d4< b-4 | >c4. d8 c4< a4 | g2. >c4< | b-4. >d8 g4 f4 | f4. e8 d4< a4 | >c+4. d8 e4 g4 | d1<')
    m.mml('@flute v13 y4,6,18 o5 | a4 g8 f8 g4 a4 | g2. c4 | d4 f4 a4 >c4< | b-2 a4 g4 | a4 g8 f8 g4 a4 | >c2.< b-8 a8 | g4 b-4 >d4 f4< | a2 >c+2<')
    m.mml('@brass v14 y4,6,16 o5 | d4. e8 f4 a4 | b-2 a8 g8 f4 | g4. f8 e4 d4 | c+2 e4 a4 | b-4. a8 g4 f4 | g4. f8 e4 c4 | d1^ | 1')
    c = S['FM2']; c.mml('@choir v9 q0 o4 | f1 | f1 | g1 | e1')
    c.mml('@strings v8 | r1 | r1 | r1 | r2 e2 | f1 | d1 | c2 e2 | f4 e4 d4 <a4>')
    c.mml('@horn v11 o4 | f2. f4 | d2 f2 | a2. f4 | e2. e4 | g2 b-2 | a2 f2 | g4. f8 e4 c+4 | f4 e4 d4 r4')
    c.mml('@strings v10 o4 | f2 e4 f4 | e2. r4 | f2 a2 | f2 d2 | f2 e4 f4 | g2. e4 | d2 b-2 | e2 g2')
    c.mml('@brass v12 o4 | a2. >f4< | d2 f2 | b-2 g4 f4 | e2 >c+4 e4< | f2 d2 | e2 c2 | f2 a2 | >d1<')
    h = S['FM3']; h.set(inst='harp', v=10); h.arp(ch0, '0 1 2 3 4 3 2 1', 1, 48); h.arp(A, '0 2 3 4 5 4 3 2', 1, 45); h.set(v=11); h.arp(A2, '0 2 3 5 4 3 2 1', 1, 45); h.set(v=12); h.arp(Bp, '0 1 2 3 4 5 4 3', 1, 48); h.set(v=11); h.arp(A3, '0 2 3 4 5 4 3 2', 1, 45)
    p = S['FM4']; p.set(inst='strings', v=8); p.pad(ch0 + ' ' + A, 1, 1, 48); p.set(v=10); p.pad(A2, 0, 1, 50); p.pad(Bp, 1, 1, 50); p.set(inst='choir', v=11); p.pad(A3, 2, 1, 50)
    b = S['FM5']; b.set(inst='sub', v=12); b.bass(ch0, '1 - - - - - - -', 1, 26); b.set(v=13); b.bass(A, '1 - - 1 5 - - 1', 1, 26); b.set(inst='bass', v=13); b.bass(A2, '1 . 1 1 5 . 1 8', 1, 26); b.set(inst='sub', v=13); b.bass(Bp, '1 - - 5 8 - 5 -', 1, 26); b.set(inst='bass', v=14); b.bass(A3, '1 . 1 1 8 1 5 1', 1, 26)
    for ch, v, vol in (('P1', 0, 7), ('P2', 2, 7)):
        q = S[ch]; q.seek(12); q.set(env='swell', v=vol); q.st['vib'] = (2, 5, 24); q.pad(A2, v, 1, 60); q.pad(Bp, v, 1, 62); q.set(v=vol + 1); q.pad(A3, v, 1, 60)
    e = S['P3']; e.seek(20); e.set(env='pluck', v=7); e.arp(Bp + ' ' + A3, '. 5 . 4 . 3 . 4', 1, 60, 12)
    d = S['DAC']; d.seek(2); d.hits('l....... ........ l....... ..l.l.ll', KIT); d.hits('l.....l. ........ l....... ........', KIT, reps=3); d.hits('l.....l. ........ l...l... l.l.llll', KIT); d.hits('k.....k. s....... k...k... s.....k.', KIT, reps=3); d.hits('k.....k. s....... k.t.t.t. s.s.ssss', KIT); d.hits('k....... s....... k.....k. s.......', KIT, reps=3); d.hits('k....... s....... l.l.l.l. llllllll', KIT); d.hits('k..k..k. s....k.. k..k.... s...k...', KIT, reps=3); d.hits('k..k..k. s....k.. l.t.l.t. ssssssss', KIT); d.hits('k..k..k. s....k.. k..k.... s...k...', KIT, reps=3); d.hits('l...l...l...l...', KIT)
    # барабаны записаны по два такта в строке: считаем в тактах
    n = S['NOI']; n.seek(12); n.hits('C.......h...h... h...h...h...h...', N, reps=4); n.hits('C.......x...x... x...x...x...x...', N, reps=4); n.hits('C...h.h.H.h.h.h. h.h.h.h.H.h.h.o.', N, reps=4)
    S.bars = 36; return S

def brief():
    S = new('BRIEF', 100, loop=2); A = 'Gm Gm/F Eb7 D7 Gm Cm D7b9 Gm'; Bq = 'Cm F7 BbM7 EbM7 Am7b5 D7 Gm D7'
    b = S['FM5']; b.set(inst='upright', v=14, gate=3); b.mml('o2 l4 | g b- >d e< | g b- >d c+< |')
    wa = '| g b- >d< b- | f a- b- >d< | e- g b- >c+< | d f+ a >c< | b- g >d< g | c e- g a | d >c< a f+ | g d <g> d'
    b.mml(wa.replace('|', '|', 1)); b.mml(wa); b.mml('| c e- g b- | f a >c e-< | b- >d f a< | e- g b- >d< | a >c e- g< | d f+ a >c< | g b- >d g< | d c <b- a>'); b.mml(wa)
    m = S['FM1']; m.seek(2); m.set(inst='mute', v=13); m.mml('y5,7,14 q2 o4 | r4 d6 g12 b-4 a6 g12 | d2 r4 d6 e-12 | g4 b-6 g12 >d-4< b-4 | a4 f+2 r4 | r4 d6 g12 b-4 >d6 c12< | >e-2< g4 >c4< | b-6 a12 f+4 e-4 d4 | g2. r4')
    m.mml('| r2 >d4 c6< b-12 | a-2 f4 d6 e-12 | g4 >c+4 e-6 c+12< b-4 | a6 b-12 >c4< f+2 | g6 a12 b-4 >d6 f12 g4 | e-4. d8 c4< g4 | a4 >c6 e-12 d4 c4< | b-4 g2 r4')
    m.mml('@clar v13 | >e-2. d6 c12 | f4. e-8 c4< a4 | >d2 c6< b-12 a4 | g2 b-6 >d12 g4 | g4 e-6 c12< a4 >c4 | c4< a6 f+12 d4 f+4 | g4 b-6 >d12 g2< | f+2 a4 >c4<')
    m.mml('@mute v14 | r4 d6 g12 b-4 a6 g12 | d2 r4 d6 e-12 | g4 b-6 g12 >d-4< b-4 | a4 f+2 r4 | r4 d6 g12 b-4 >d6 c12< | >e-2< g4 >c4< | b-6 a12 f+4 e-4 d4 | g2. r4')
    for ch, v, pan in (('FM2', 1, 'L'), ('FM3', 2, 'C'), ('FM4', 3, 'R')):
        t = S[ch]; t.seek(2); t.set(inst='vibes', v=14); t.mml('p' + pan)
        for sec in (A, A, Bq, A):
            for c in sec.split():
                r, q, bb = chord(c); k = q[v % len(q)] if v < len(q) else q[1] + 12; n = 53 + ((r + k - 53) % 12); t.rest(24); t.note(n, 30); t.rest(18); t.note(n, 24)
    for ch, iv in (('P1', 0), ('P2', 7)):
        q = S[ch]; q.seek(18); q.set(env='swell', v=6); q.pad(Bq, 0 if ch == 'P1' else 2, 1, 60)
    n = S['NOI']; n.hits('b.....b.....b.....b.....', N, 4); n.hits('b.....b.....b.....b.....', N, 4)
    for i in range(32): n.hits('x.....b...x.x.....b...h.' if i % 8 != 7 else 'x.....b...x.b.b.b.b...o.', N, 4)
    d = S['DAC']; d.seek(2)
    for i in range(32): d.hits('k...........k.........k.' if i % 4 != 3 else 'k...........k.....l.l.l.', KIT, 4)
    S.bars = 34; return S

def world():
    S = new('WORLD', 116, beats=3, loop=4); A = 'G F C G Em D C D'; A2 = 'G F C G Em D C G'; Bq = 'Am G F C Am F D D'; Cq = 'Bb C G G Bb C D D'
    lu = S['FM3']; lu.set(inst='lute', v=12); lu.arp('G F C D', '0 2 3 4 3 2', 1, 43); 
    for sec in (A, A2, Bq, A2, Cq): lu.arp(sec, '0 2 3 5 3 2', 1, 43)
    m = S['FM1']; m.seek(4); m.set(inst='flute', v=13); m.mml('y4,6,16 o4 l8 | d g a b4 g | a g f >c4.< | e g >c e4 d | d4.< b4 g | e f+ g b4 a | f+4. d4 d | e g >c< b a g | a4.^4 r8')
    m.mml('| d g a b4 >d | c< a f >c4.< | e g >c e4 g | d4.< b4 g | e f+ g b4 >e | d4< a f+4 a | g4 a b >c< f+ | g4.^4 r8')
    m.mml('@fiddle v12 o5 | c4< a >c4 e | d4< b g4 b | >c4< a f4 a | g4 e c4 e | a4 b >c4 d | f4 e d4 c | d4.^4.^ | 4.< a4.')
    m.mml('@flute v14 o5 | d4. b4 g | a g f c4. | e d c g4 e | d4.^4 <b>| e f+ g b4 a | f+4 d <a4 >d | c4< b a4 f+ | g4.^4 r8<')
    m.mml('@horn v13 o4 | b-4. >d4 c< | >e4 d c4.< | b4. >d4 g | g4 f d4.< | b-4. >d4 f | g4 f e4 c | d4.^4.^ | 4. r4.<')
    h = S['FM2']; h.seek(12); h.set(inst='clar', v=10); h.mml('o4 l8 | b4. g4 b | a4 f a4. | g4. >c4 e | b4.< g4. | g4. e4 g | f+4 d a4 f+ | e4 f+ g a d | b4.^4 r8')
    h.mml('@strings v9 o4 | a2. | g2. | a2. | g2. | >c2.< | a2. | f+2. | a2.'); h.mml('@clar v11 o4 | b4. g4 d | f4. a4. | g4. >c4. | b4.< g4. | g4. b4 e | d4 f+ a4 f+ | e4 g f+4 d | b4.^4 r8'); h.mml('@horn v11 o4 | d2. | e2. | d2. | g2. | f2. | e2. | f+2. | a2.')
    p = S['FM4']; p.seek(4); p.set(inst='strings', v=9)
    for sec in (A, A2, Bq, A2, Cq): p.pad(sec, 1, 1, 50)
    b = S['FM5']; b.set(inst='bass', v=13); b.bass('G F C D', '1 - - 1 - 5', 1, 26)
    for i, sec in enumerate((A, A2, Bq, A2, Cq)): b.bass(sec, '1 - - 5 - 1' if i != 4 else '1 - 1 1 5 8', 1, 26)
    for ch, v in (('P1', 0), ('P2', 2)): q = S[ch]; q.seek(20); q.set(env='soft', v=6); q.st['vib'] = (2, 6, 20); [q.pad(x, v, 1, 60) for x in (Bq, A2, Cq)]
    e = S['P3']; e.seek(12); e.set(env='pluck', v=6); [e.arp(x, '. 4 . . 5 .', 1, 62) for x in (A2, Bq, A2, Cq)]
    n = S['NOI']; n.seek(4); n.hits('x...y.x...y. x...y.x.y.y.', N, reps=8); n.hits('x...y.x...y. x...y.H.y.y.', N, reps=8); n.hits('C...y.x...y. x...y.x.H.H.', N, reps=4)
    d = S['DAC']; d.seek(12); d.hits('l.....t...t. l.....t.....', KIT, reps=4); d.hits('l.....t...t. l...t.l.t.t.', KIT, reps=8); d.hits('l.....t...t. l.t.t.l.t.t.', KIT, reps=4)
    S.bars = 44; return S

def camp():
    S = new('CAMP', 144, beats=3, loop=0)
    A = 'Am Am E7 E7 E7 E7 Am Am Dm Dm Am Am E7 E7 Am Am'; Bq = 'G7 G7 C C G7 G7 C C F F C Am Dm E7 Am Am'; Cq = 'F C/E Dm C Bb Dm C7 F F C/E Dm C Bb Bdim C7 F'
    m = S['FM1']; m.set(inst='fiddle', v=13); m.mml('y4,7,12 o4 | e4 a4 >c4< | b8 a8 g+4 a4 | b2. | r4 e4 b4 | e4 g+4 b4 | >d8 c8< b4 g+4 | a2. | r8 a8 >c8 e8 a4< | >d4 f4 e8 d8< | a4 f4 d4 | >c4 e4 d8 c8< | a2. | b4 g+4 e4 | f8 e8 d4 b4 | a4. b8 >c4< | a2 r4')
    m.mml('@clar v13 o5 | d4 d8 e8 f4 | d4< b4 g4 | >e4 e8 f8 g4 | e4 c4< g4 | >d4 d8 e8 f4 | g4 f4 d4 | e2. | c4 e4 g4 | a4. g8 f4 | c4< a4 f4 | >e4. d8 c4< | a4 >c4 e4< | >d4 f4 a4 | g+4 e4< b4 | >a4 e4 c4< | a2 r4')
    m.mml('@music v12 y0 o5 | a4 g8 f8 g4 | >c2.< | d4 f4 a4 | g2. | b-4 a8 g8 a4 | f2 d4 | e4 g4 c4 | f2. | a4 g8 f8 g4 | >c2 d8 c8< | f4 a4 >d4< | >c2.< | b-4 a8 g8 f4 | g+4 f4 d4 | e4 g4 e4 | f2.')
    h = S['FM2']; h.seek(16); h.set(inst='fiddle', v=10); h.mml('y4,7,12 o4 | b2. | g2. | >c2.< | g2. | b2. | b2. | >c2.< | g2. | a2. | a2. | g2. | e2. | f2. | g+2. | a2. | e2.')
    h.mml('@strings v9 | f2. | e2. | d2. | e2. | d2. | f2. | e2. | c2. | f2. | g2. | a2. | g2. | f2. | f2. | b-2. | a2.')
    for ch, v, pan in (('FM3', 1, 'L'), ('FM4', 2, 'R')):
        t = S[ch]; t.set(inst='accord', v=12); t.mml('p' + pan + 'q3')
        for c in (A + ' ' + Bq).split(): r, q, bb = chord(c); n = 50 + ((r + q[v] - 50) % 12); t.rest(24); t.note(n, 24); t.note(n, 24)
        t.set(inst='harp', v=11, gate=0); t.arp(Cq, '. 1 2 3 2 1' if v == 1 else '. 3 4 5 4 3', 1, 48)
    b = S['FM5']; b.set(inst='upright', v=14)
    cs = (A + ' ' + Bq).split()
    for i, c in enumerate(cs): r, q, bb = chord(c); n = 24 + ((r + (q[2] if i & 1 else 0) - 28) % 12) + 4; b.note(n, 24); b.rest(48)
    b.set(inst='sub', v=12); b.bass(Cq, '1 - - - - -', 1, 26)
    n = S['NOI']; n.hits('....x...x... ....x...x...', N, reps=16); n.hits('....y.......', N, reps=16)
    d = S['DAC']; d.hits('k........... k...........', KIT, reps=7); d.hits('k........... k...c.c.', KIT); d.rest(24); d.hits('k........... k...........', KIT, reps=7); d.hits('k...c...c... k...', KIT)
    q = S['P1']; q.seek(16); q.set(env='trem', v=6); q.mml('o5 | r2. | r4 b4 g4 | r2. | r4 g4 e4 | r2. | r4 b4 g4 | r2. | r4 e4 g4 | r2. | r4 a4 f4 | r2. | r4 e4 c4 | r2. | r4 b4 g+4 | r2. | r4 a8 b8 >c8< a8')
    S.bars = 48; return S

def calm():
    S = new('CALM', 100, loop=4); I0 = 'Dm7 G'; A = 'Dm7 G Dm7 G Bb C Dm7 Dm7'; Bq = 'F G Am Dm Bb C A A7'; Cq = 'Gm C F Bb Gm A Dm Dm'
    bp = ['1 . . 1 . . 8 . 1 . 7 . 5 . 7 .', '1 . . 1 . . 8 . 1 . 5 . 7 . 8 .']
    b = S['FM5']; b.set(inst='slap', v=14, gate=1); [b.bass(c, bp[i & 1], 1, 26, 6) for i, c in enumerate((I0 + ' ' + I0 + ' ' + A + ' ' + A + ' ' + Bq + ' ' + Cq).split())]
    mr = S['FM3']; mr.set(inst='marimba', v=13); mr.rest(2 * S.bar)
    for i, c in enumerate((I0 + ' ' + A + ' ' + A + ' ' + Bq + ' ' + Cq).split()): mr.arp(c, ['0 . 2 1 . 3 . 2 0 . 2 1 . 4 3 .', '0 . 2 3 . 1 . 2 4 . 3 1 . 2 3 .'][i & 1], 1, 50, 6)
    m = S['FM1']; m.seek(4); m.set(inst='flute', v=13); m.mml('y4,6,16 q0 o4 | r4 a4 >c4 d4 | d4. c8< b4 g4 | a2^8 g8 f8 e8 | d2. r4 | f4. g8 b-4 >d4< | >c4. d8 e4 c4< | >d2^8 c8< a8 >c8< | a2. r4')
    m.mml('@lead v11 y5,6,14 | r4 a4 >c4 d4 | f4. e8 d4< b4 | >c2^8< a8 g8 f8 | g4 a4 b4 >d4< | >d4. c8< b-4 a4 | g4 a8 b-8 >c4 e4< | >d1^ | 2. r4<')
    m.mml('@horn v13 y4,6,18 | a4. b-8 >c4 f4< | >d4. c8< b4 >d4< | >c4 e4 a4 g4 | f2. e8 d8< | >d4. f8 e4 d4 | c4. e8 g4 e4 | c+1^ | 2.< r4')
    m.mml('@flute v13 y4,6,16 o5 | r4 d4 g4 b-4 | g4. e8 c2 | r4 c4 f4 a4 | f4. d8< b-2 | >r4< g4 b-4 >d4 | c+4. e8 g4 e4 | f4 e4 d4 <a4 | >d2. r4')
    e = S['FM2']; e.seek(12); e.set(inst='strings', v=10); [e.pad(x, 2, 1, 52) for x in (A, Bq, Cq)]
    p = S['FM4']; p.seek(4); p.set(inst='rhodes', v=11)
    for x in (A, A, Bq, Cq):
        for c in x.split(): r, q, bb = chord(c); n = 53 + ((r + q[1] - 53) % 12); p.rest(12); p.note(n, 24); p.rest(12); p.note(n, 12); p.rest(12); p.note(n, 24)
    for ch, v in (('P1', 0), ('P2', 2)):
        q = S[ch]; q.seek(4); q.set(env='pluck', v=7)
        for x in (A, A, Bq, Cq):
            for c in x.split(): r, qq, bb = chord(c); n = 60 + ((r + qq[v] - 60) % 12); q.rest(12); q.note(n, 24); q.rest(12); q.note(n, 12); q.rest(12); q.note(n, 24)
    n = S['NOI']; n.hits('h.y.H.y.h.y.H.y. h.y.H.y.h.y.H.o.', N, reps=18)
    d = S['DAC']; d.seek(2); d.hits('k..k....k.k..... k..k....k.k...s.', KIT); d.hits('k..ks...k.k.s... k..ks..k.kk.s...', KIT, reps=15); d.hits('k..ks...k.k.s... k..ks.s.t.t.lsls', KIT)
    S.bars = 36; return S

def calm2():
    S = new('CALM2', 80, loop=0); A = 'Em C G D Em Am B7 Em'; Bq = 'C D Bm Em Am B7 Em Em'
    h = S['FM3']; h.set(inst='harp', v=11); [h.arp(x, '0 2 3 5 4 3 2 1', 1, 45) for x in (A, A, Bq, A)]
    m = S['FM1']; m.set(inst='choir', v=11); m.mml('o4 | b1 | >c1< | b1 | a1 | b1 | >c1< | b1 | b1'); m.mml('@flute v13 y5,5,20 o5 | r4 e4 g4 b4 | >c2.< b4 | b4. a8 g4 d4 | f+2. r4 | r4 e4 g4 b4 | >c4. d8 c4< a4 | b4. a8 f+4 d+4 | e2. r4')
    m.mml('@cello v13 y4,5,18 o4 | g2 e4 g4 | a2 f+4 a4 | b2. f+4 | g4. f+8 e4 <b4> | >c4.< b8 a4 >c4< | b4. a8 f+4 d+4 | e1^ | 1'); m.mml('@flute v13 y5,5,20 o5 | r4 e8 f+8 g4 b4 | >e2 d8 c8< b8 a8 | b2. g8 a8 | f+2 a4 d4 | e4 g4 b4 >e4 | c2< a4 e4 | f+4. g8 a4 d+4 | e1')
    c = S['FM2']; c.seek(8); c.set(inst='strings', v=10); c.pad(A, 1, 1, 48); c.pad(Bq, 1, 1, 48); c.set(inst='choir', v=10); c.pad(A, 0, 1, 50)
    p = S['FM4']; p.set(inst='strings', v=10); [p.pad(x, 2, 1, 46) for x in (A, A, Bq, A)]
    b = S['FM5']; b.set(inst='sub', v=12); [b.bass(x, '1 - - - - - 5 -', 1, 26) for x in (A, A, Bq, A)]
    e = S['P1']; e.set(env='echo', v=7); e.arp(A, '. . . . . 6 . 5', 1, 60); e.arp(A, '. . 5 . . 6 . .', 1, 60); e.arp(Bq, '. 6 . . . 5 . .', 1, 60); e.arp(A, '. . 5 . . 6 . 7', 1, 60)
    g = S['P2']; g.seek(16); g.set(env='swell', v=6); g.st['vib'] = (3, 5, 30); g.pad(Bq, 2, 1, 60); g.pad(A, 1, 1, 60)
    n = S['NOI']; n.hits('w............... ........w.......', N, reps=16)
    d = S['DAC']; d.seek(8); d.hits('l............... ........l...l...', KIT, reps=4); d.hits('l.....l.....l... l.....l.......l.', KIT, reps=4); d.hits('l............... ........l...l...', KIT, reps=4)
    S.bars = 32; return S

def war():
    S = new('WAR', 150, loop=4); I0 = 'Dm Dm Dm Dm'; A = 'Dm Dm Bb C Dm Gm A A'; Bq = 'Gm Gm Dm Dm Eb Eb A A'; Cq = 'Bb C Dm F Bb C A A'
    g = S['FM3']; g.set(inst='chug', v=12, gate=1); riff = ['1 1 1 +12 1 1 +10 1 1 1 +7 1 +8 1 +7 +3', '1 1 1 +12 1 1 +10 1 1 +3 1 +5 1 +7 +5 +3']
    [g.bass(c, riff[i & 1], 1, 38, 6) for i, c in enumerate(I0.split())]; [g.bass(c, ['1 1 +12 1 1 +12 1 1 1 1 +12 1 +7 1 +12 1', '1 1 +12 1 1 +12 1 1 +7 1 +12 1 +10 1 +7 1'][i & 1], 1, 38, 6) for i, c in enumerate((A + ' ' + Bq).split())]; g.set(inst='guitar', v=11, gate=0); g.bass(Cq, '1 - - - - - - - - - 1 - 1 - - -', 1, 38, 6); g.set(inst='chug', v=12, gate=1); g.bass('Dm Dm Dm Dm', riff[0], 1, 38, 6)
    m = S['FM1']; m.seek(4); m.set(inst='brass', v=14); m.mml('y3,7,16 o4 | d4. e8 f4 a4 | a2 r8 g8 f8 e8 | b-2 a8 g8 f4 | g4. f8 e4 c4 | d4. e8 f4 a4 | b-4. a8 g4 >d4< | >c+2^8< a8 b-8 >c+8< | >e2. r4<')
    m.mml('@lead v13 y4,7,12 o5 | d8 r8 d8 e-8 d4< b-4 | g8 r8 g8 a8 b-4 >d4< | >f8 r8 f8 g8 f4 d4< | a8 r8 a8 b8 >c+4 d4< | >g8 r8 g8 a-8 g4 e-4 | b-4. a-8 g4 e-4 | e4. g8 c+4 e4 | a2. r4')
    m.mml('@brass v14 y4,6,18 o4 | b-2 >d4. c8< | >c2 e4. d8 | d2< a4. b8 | >c2 f2 | f2 d4. e8 | g2 e4. c8 | e1 | c+2^8 <a8 >c+8 e8 | r1 | r1 | r1 | r1')
    c = S['FM2']; c.seek(4); c.set(inst='brass', v=12); c.mml('y3,7,16 o4 | <a4. >c8 d4 f4 | f2 r8 e8 d8 c8 | f2 f8 e8 d4 | e4. d8 c4 <g4> | <a4. >c8 d4 f4 | g4. f8 d4 g4 | a2^8 e8 g8 a8 | >c+2.< r4')
    c.mml('@strings v11 y0 o4 | g8 g8 b-8 b-8 >d8 d8< b-8 b-8 | g8 g8 b-8 b-8 >d8 d8 g8 g8< | f8 f8 a8 a8 >d8 d8< a8 a8 | f8 f8 a8 a8 >d8 d8 f8 f8< | g8 g8 b-8 b-8 >e-8 e-8< b-8 b-8 | g8 g8 b-8 b-8 >e-8 e-8 g8 g8< | a8 a8 >c+8 c+8 e8 e8 c+8 c+8< | a8 a8 >c+8 c+8 e8 e8 g8 g8<')
    c.mml('@guitar v10 o4 | f1 | g1 | a1 | a1 | b-1 | >c1 | c+1^ | 1<')
    p = S['FM4']; p.seek(4); p.set(inst='strings', v=10); [p.pad(x, 1, 1, 52) for x in (A, Bq)]; p.set(inst='choir', v=12); p.pad(Cq, 2, 1, 52)
    b = S['FM5']; b.set(inst='bass', v=14, gate=1); [b.bass(x, '1 1 1 8 1 1 8 1', 1, 26) for x in (I0, A, Bq)]; b.bass(Cq, '1 1 1 1 5 5 8 8', 1, 26); b.bass('Dm Dm Dm Dm', '1 . . 1 . . 1 .', 1, 26)
    q = S['P1']; q.seek(12); q.set(env='pluck', v=8); q.arp(Bq, '4 3 2 1 4 3 2 1 5 4 3 2 5 4 3 2', 1, 60, 6); q.set(env='soft', v=7); q.pad(Cq, 0, 1, 62)
    q = S['P2']; q.seek(12); q.set(env='pluck', v=6); q.st['det'] = 6; q.rest(6); q.arp(Bq, '4 3 2 1 4 3 2 1 5 4 3 2 5 4 3 2', 1, 60, 6); q.ev.pop(); q.t = 20 * S.bar; q.set(env='soft', v=7); q.pad(Cq, 2, 1, 62)
    n = S['NOI']; n.hits('H.h.h.h.H.h.h.h.', N, reps=4); n.hits('C...h.h.H.h.h.h. H.h.h.h.H.h.h.h. H.h.h.h.H.h.h.h. H.h.h.h.H.h.h.o.', N, reps=4); n.hits('C.....h.....h... C.....h.....h...', N, reps=4); n.hits('................', N, reps=3); n.hits('s.s.s.s.ssssssss', N)
    d = S['DAC']; d.hits('k...k...k...k...', KIT, reps=2); d.hits('k.k.k.k.k.k.k.k. k.k.k.k.s.s.ssss', KIT); d.hits('k.kks..kk.kks... k.kks..kk.kks.ss', KIT, reps=8); d.hits('k.....k.s....... k...k...s.....k.', KIT, reps=3); d.hits('k.....k.s....... k.t.t.l.s.s.ssss', KIT); d.hits('l..l..l.t..t..t. l..l..l.t.t.t.t. l..l..l.t..t..t. l.l.t.t.ssssssss', KIT)
    S.bars = 32; return S

def tribal():
    S = new('TRIBAL', 124, loop=4); A = 'Em Em F Em Em Dm F Em'
    dg = S['FM5']; dg.set(inst='didge', v=12); dg.mml('[| e4. e16 e16 e4 e8 f8 | e4. e16 e16 e8 e8 f8 d8]18'.replace('e4. e16', 'o2 e4. e16'))
    c = S['FM1']; c.seek(4); c.set(inst='choir', v=13); c.mml('y0 q4 o3 | e4 e8 e8 f4 e4 | r4 e8 e8 g4 f8 e8 | f4 f8 f8 a4 g4 | e2. r4 | e4 e8 e8 f4 e4 | d4 d8 d8 f4 e8 d8 | c4 c8 d8 f4 a4 | b2. r4')
    c.mml('@horn v14 y3,6,18 q0 o4 | e2 b4. a8 | b2 r4 g8 a8 | >c4.< b8 a4 f4 | e2. r4 | e2 g4. a8 | f4 d4 a4. g8 | f4 a4 >c4 f4< | >e2. r4<')
    c.mml('@brass v13 y4,7,10 q2 o4 | b8 b8 >c8< b8 a8 b8 g4 | b8 b8 >d8 c8< b8 a8 b4 | a8 a8 >c8< a8 g8 a8 f4 | e8 e8 f8 g8 b2 | b8 b8 >c8< b8 a8 b8 >e4< | a8 a8 >d8 c8< a8 g8 f4 | a8 g8 f8 a8 >c8 d8 f4< | >e2 r2<')
    c.mml('@choir v14 y0 q4 o3 | e4 e8 e8 f4 e4 | r4 e8 e8 g4 f8 e8 | f4 f8 f8 a4 g4 | e2. r4 | e4 e8 e8 f4 e4 | d4 d8 d8 f4 e8 d8 | c4 c8 d8 f4 a4 | b2. r4')
    h = S['FM2']; h.seek(4); h.set(inst='choir', v=11); h.mml('q4 o3 | b4 b8 b8 >c4< b4 | r4 b8 b8 >d4 c8< b8 | >c4 c8 c8 e4 d4< | b2. r4 | b4 b8 b8 >c4< b4 | a4 a8 a8 >c4< b8 a8 | a4 a8 a8 >c4 f4< | >e2. r4<')
    h.mml('@horn v11 q0 o3 | b2 >e4. d8 | e2 r4 d8 e8 | f4. e8 d4 c4< | b2. r4 | b2 >e4. e8 | d4< a4 >f4. e8 | c4 f4 a4 a4 | b2. r4'); h.mml('@brass v11 q2 o4 | g8 g8 a8 g8 f8 g8 e4 | g8 g8 b8 a8 g8 f8 g4 | f8 f8 a8 f8 e8 f8 c4 | <b8 b8 >c8 d8 e2 | g8 g8 a8 g8 f8 g8 b4 | f8 f8 a8 a8 f8 e8 d4 | f8 e8 c8 f8 a8 a8 >c4< | b2 r2'); h.mml('@choir v12 q4 o3 | b4 b8 b8 >c4< b4 | r4 b8 b8 >d4 c8< b8 | >c4 c8 c8 e4 d4< | b2. r4 | b4 b8 b8 >c4< b4 | a4 a8 a8 >c4< b8 a8 | a4 a8 a8 >c4 f4< | >e2. r4<')
    l = S['FM3']; l.seek(12); l.set(inst='lute', v=10); [l.arp(x, '0 . 0 1 . 0 2 . 0 . 0 1 . 3 2 1', 1, 40, 6) for x in (A, A)]
    p = S['FM4']; p.seek(20); p.set(inst='strings', v=9); p.pad(A, 0, 1, 40); p.pad(A, 0, 1, 40)
    q = S['P1']; q.seek(20); q.set(env='trem', v=7); q.mml('o5 | e1 | r1 | f1 | r1 | e1 | r1 | f2 a2 | b1')
    n = S['NOI']; n.hits('y.y.x.y.y.y.x.y.', N, reps=36)
    d = S['DAC']; d.hits('l..l..l.l..lt.t. l..l..l.ltltt.tt', KIT, reps=17); d.hits('l..l..l.l..lt.t. l.l.t.t.llllssss', KIT)
    S.bars = 36; return S

def alien():
    S = new('ALIEN', 132, beats=3.5, loop=4); P1 = '0 2 1 3 2 4 3'; ch = 'Cm Cm Ab Ab Db Db Bdim Bdim'; ch2 = 'Cm Ebaug Fm Gb Cm Ebaug Db Bdim'
    a = S['P1']; a.set(env='pluck', v=10); a.arp('Cm Cm Cm Cm', P1, 1, 60); [a.arp(x, P1, 1, 60) for x in (ch, ch, ch2, ch2)]
    a = S['P2']; a.set(env='pluck', v=8); a.st['det'] = 5; a.arp('Cm Cm Cm Cm', '3 . 5 . 4 . 6', 1, 60); [a.arp(x, '3 . 5 . 4 . 6', 1, 60) for x in (ch, ch, ch2, ch2)]
    b = S['FM5']; b.set(inst='pulse', v=14, gate=2); b.bass('Cm Cm Cm Cm', '1 . 1 8 . 1 .', 1, 24); [b.bass(x, '1 . 1 8 . 1 5', 1, 24) for x in (ch, ch, ch2, ch2)]
    t = S['FM1']; t.seek(12); t.set(inst='theremin', v=13, porta=26); t.mml('y6,6,10 o5 l8 | c4.~ e-4~ d4 | c4^4.^4 | c4.~ e-4~ a-4 | c4^4.^4 | f4.~ a-4~ g4 | f4.~ e-4~ d-4 | d4.~ f4~ a-4 | b4^4.^4'); t.mml('| >c4.~< g4~ e-4 | b4.~ g4~ e-4 | a-4.~ f4~ >c4< | b-4.~ g-4~ d-4 | e-4.~ g4~ >c4< | >e-4.~ d4~< b4 | a-4.~ f4~ d-4 | d4^4.^4 | c4.^4^4 | r4.^4^4 | c4.~ g4~ e-4 | d-4.~ <b4~ >d4 | c4^4.^4 | r4.^4^4 | d-4.~ f4~ a-4 | b4.~ a-4~ f4')
    g = S['FM2']; g.seek(4); g.set(inst='glass', v=12); [g.pad(x, 2, 1, 60) for x in (ch, ch, ch2, ch2)]
    g = S['FM3']; g.seek(4); g.set(inst='glass', v=12); [g.pad(x, 0, 1, 55) for x in (ch, ch, ch2, ch2)]
    p = S['FM4']; p.seek(20); p.set(inst='choir', v=11); [p.pad(x, 1, 1, 50) for x in (ch2, ch2)]
    n = S['NOI']; n.hits('t.....T...t... t.....T...t.t.', N, reps=18)
    d = S['DAC']; d.seek(4); d.hits('k.....c...k... k.....c...k.k.', KIT, reps=8); d.hits('k.....c...k... k..k..c...kkc.', KIT, reps=8)
    S.bars = 36; return S

def lament():
    S = new('LAMENT', 66, loop=0); A = 'Dm Am Bb F Gm Dm A Dm'; Bq = 'Bb F C Dm Gm Dm A7 Dm'
    h = S['FM3']; h.set(inst='rhodes', v=10); [h.arp(x, '0 2 3 4 5 4 3 2', 1, 41) for x in (A, A, Bq)]
    m = S['FM1']; m.set(inst='music', v=11); m.mml('o5 | a2 g4 f4 | e2. c4 | d4 f4 b-2 | a2. r4 | b-2 a4 g4 | a4 f4 d2 | e4 g4 c+2 | d1'); m.mml('@cello v14 y5,5,14 o4 | a2 g4 f4 | e2. c4 | d4 f4 b-2 | a2. >c4< | b-2 a4 g4 | a4 f4 d2 | e4. f8 g4 c+4 | d1'); m.mml('@fiddle v13 y5,5,14 o5 | d2 f4. e8 | c2< a2 | >e4 g4 e4. c8 | d2.< a4 | b-4 >d4 g4 f4 | f4. e8 d2 | c+4 e4 a4 g4 | f2 d2')
    c = S['FM2']; c.seek(8); c.set(inst='strings', v=10); c.pad(A, 1, 1, 50); c.pad(Bq, 1, 1, 50); p = S['FM4']; p.seek(4); p.set(inst='strings', v=10); p.pad('Gm Dm A Dm ' + A + ' ' + Bq, 0, 1, 45)
    b = S['FM5']; b.set(inst='sub', v=12); [b.bass(x, '1 - - - - - - -', 1, 26) for x in (A, A)]; b.bass(Bq, '1 - - 5 - - 1 -', 1, 26)
    q = S['P1']; q.seek(16); q.set(env='swell', v=6); q.st['vib'] = (2, 5, 30); q.pad(Bq, 2, 1, 60)
    d = S['DAC']; d.seek(16); d.hits('l...............', KIT, reps=7); d.hits('l.......l...l...', KIT); n = S['NOI']; n.hits('w...............................', N, reps=12)
    S.bars = 24; return S

def boss():
    S = new('BOSS', 166, loop=4); A = 'Cm Cm Db Cm Cm Fm Ab G'; Bq = 'Cm Ebm Gb Gb Fm Abm B G7'; Cq = 'Ab Bb Cm Cm Ab Bb G G'
    b = S['FM5']; b.set(inst='bass', v=14, gate=1); b.bass('Cm Cm Cm Cm', '1 1 1 +1 1 1 +3 +1 1 1 1 +1 1 +6 +5 +3', 1, 24, 6); [b.bass(x, '1 1 8 1 1 8 1 1 8 1 1 8 1 1 8 8', 1, 24, 6) for x in (A, Bq)]; b.bass(Cq, '1 1 1 1 8 8 1 1 1 1 1 1 8 8 5 5', 1, 24, 6)
    g = S['FM3']; g.set(inst='chug', v=12, gate=1); g.bass('Cm Cm Cm Cm', '1 1 1 +1 1 1 +3 +1 1 1 1 +1 1 +6 +5 +3', 1, 36, 6); [g.bass(x, '1 1 +12 1 +1 1 +12 1 +3 1 +12 1 +1 1 +7 +6', 1, 36, 6) for x in (A, Bq)]; g.set(inst='guitar', v=11, gate=0); g.bass(Cq, '1 - - - - - 1 - 1 - - - 1 - 1 -', 1, 36, 6)
    m = S['FM1']; m.seek(4); m.set(inst='brass', v=14); m.mml('y4,7,10 o4 | c4. d8 e-4 g4 | a-2 g8 f8 e-4 | f4. g8 a-4 >d-4< | g2^8 e-8 f8 g8 | c4. d8 e-4 g4 | a-4. g8 f4 >c4< | >e-4. d8 c4< a-4 | b2. r4')
    m.mml('@lead v13 y5,7,8 o5 | c8 e-8 g8 e-8 c8< b8 >c4 | e-8 g-8 b-8 g-8 e-8 d8 e-4 | g-4. f8 e-4 d-4 | b-2 g-4 d-4 | c8 f8 a-8 f8 c8 <b8 >c4 | c-8 e-8 a-8 e-8 <b8 a+8 b4 | >f+4. e8 d+4 <b4 | >d2 f4 g4<'); m.mml('@brass v14 y4,6,14 o5 | c4. d8 e-4 c4 | d4. e-8 f4 d4 | g2. f8 e-8 | c2. r4 | e-4. f8 g4 e-4 | f4. g8 a-4 f4 | d1^ | 2. r4<')
    c = S['FM2']; c.seek(4); c.set(inst='choir', v=13); c.mml('q6 o4 | c8 r8 r4 c8 r8 c8 r8 | r2 e-4 r4 | d-8 r8 r4 d-8 r8 d-8 r8 | c2 r2 | c8 r8 r4 c8 r8 c8 r8 | f8 r8 f8 r8 a-4 r4 | e-8 r8 e-8 r8 e-4 e-4 | d2. r4'); c.set(gate=0); c.pad(Bq, 1, 1, 52); c.set(inst='brass', v=12); c.mml('y4,6,14 o4 | a-4. b-8 >c4< a-4 | b-4. >c8 d4< b-4 | >e-2. d8 c8< | g2. r4 | >c4. d-8 e-4 c4 | d4. e-8 f4 d4< | b1^ | 2. r4')
    p = S['FM4']; p.seek(4); p.set(inst='strings', v=10); [p.pad(x, 2, 1, 52) for x in (A, Bq, Cq)]
    q = S['P1']; q.seek(12); q.set(env='pluck', v=8); q.arp(Bq, '6 5 4 3 5 4 3 2 4 3 2 1 3 2 1 0', 1, 60, 6); q.arp(Cq, '0 2 4 6 0 2 4 6 1 3 5 7 1 3 5 7', 1, 60, 6)
    q = S['P2']; q.seek(12); q.set(env='trem', v=6); q.pad(Bq, 0, 1, 60); q.pad(Cq, 1, 1, 60)
    n = S['NOI']; n.hits('t...t...t...t...', N, reps=4); n.hits('C.h.H.h.h.h.H.h. h.h.H.h.h.h.H.h. h.h.H.h.h.h.H.h. h.h.H.h.h.h.H.o.', N, reps=6)
    d = S['DAC']; d.hits('l.l.......l.l...', KIT, reps=4); d.hits('k.k.s..kk.k.s.k. k.k.s..kk.kks.ss', KIT, reps=8); d.hits('k.k.k.k.s...k.k. k.k.k.k.s.s.k.k.', KIT, reps=3); d.hits('k.k.k.k.s...k.k. t.t.l.l.ssssssss', KIT)
    S.bars = 28; return S

def end():
    S = new('END', 92, beats=3, loop=8); I0 = 'F C/E Dm C Bb F/C C7 F'; A = 'F C/E Dm C Bb Dm C7 F'; A2 = 'F C/E Dm Am Bb F/C C7 F'; Bq = 'Dm Am Bb F Gm Dm Bb C'
    m = S['FM1']; m.set(inst='music', v=12); m.mml('o5 | a4 g8 f8 g4 | >c2.< | d4 f4 a4 | g2. | b-4 a8 g8 a4 | f2 c4 | e4 g4 c4 | f2.')
    m.mml('@flute v13 y4,5,16 o4 | a4 g8 f8 g4 | >c2.< | d4 f4 a4 | g2. | b-4 a8 g8 a4 | f2 d4 | e4 g4 c4 | f2.'); m.mml('@fiddle v13 y4,5,14 o5 | c4< b-8 a8 b-4 | >c2 g4 | f4 e4 d4 | e2 c4 | d4. e8 f4 | c2< a4 | g4 b-4 >e4 | f2.<'); m.mml('@horn v14 y4,5,18 o4 | a2 >d4 | c2< a4 | b-4 >d4 f4 | c2.< | b-4 >d4 g4 | f2 d4 | d4. e8 f4 | g2 e4<'); m.mml('@brass v13 y4,5,16 o5 | a4 g8 f8 g4 | >c2.< | d4 f4 a4 | g2. | b-4 a8 g8 a4 | f2 c4 | e4 g4 c4 | f2.')
    m.mml('@flute v13 o5 | a4 g8 f8 g4 | >c2.< | d4 f4 a4 | g2. | b-4 a8 g8 a4 | f2 c4 | e4 g4 c4 | f2.')
    h = S['FM3']; h.set(inst='harp', v=9); h.arp(I0, '0 - - . . .', 1, 48); h.set(v=11); [h.arp(x, '0 2 3 4 3 2', 1, 41) for x in (A, A2, Bq, A2, A)]
    c = S['FM2']; c.seek(8); c.set(inst='strings', v=10); c.pad(A, 1, 1, 50); c.pad(A2, 1, 1, 50); c.pad(Bq, 1, 1, 50); c.set(inst='choir', v=11); c.pad(A2, 0, 1, 52); c.set(inst='strings', v=10); c.pad(A, 1, 1, 50)
    p = S['FM4']; p.seek(16); p.set(inst='strings', v=10); [p.pad(x, 2, 1, 46) for x in (A2, Bq, A2, A)]
    b = S['FM5']; b.seek(8); b.set(inst='sub', v=12); b.bass(A, '1 - - - - -', 1, 26); [b.bass(x, '1 - - 5 - -', 1, 26) for x in (A2, Bq, A2, A)]
    for ch, v in (('P1', 0), ('P2', 2)): q = S[ch]; q.seek(24); q.set(env='swell', v=6); q.st['vib'] = (2, 5, 24); q.pad(Bq, v, 1, 60); q.pad(A2, v, 1, 60)
    e = S['P3']; e.seek(8); e.set(env='pluck', v=6); [e.arp(x, '. . 5 . 6 .', 1, 60) for x in (A, A2, Bq, A2, A)]
    d = S['DAC']; d.seek(24); d.hits('l........... ........l...', KIT, reps=4); d.hits('l.......k... l.......t.t.', KIT, reps=4)
    n = S['NOI']; n.seek(16); n.hits('....y...y...', N, reps=16); n.hits('C...x...x... ....x...x...', N, reps=4)
    S.bars = 48; return S

def win():
    S = new('WIN', 126, loop=None); m = S['FM1']; m.set(inst='brass', v=14); m.mml('o4 y4,7,14 | a8. a16 a8 >d4 e8 f+4 | g8. f+16 e8 c4 e8 g4 | f+8. g16 a8 f+8 d8 e8 f+8 a8 | >d2.< r4'); c = S['FM2']; c.set(inst='brass', v=12); c.mml('o4 | f+8. f+16 f+8 a4 a8 >d4< | e8. d16 c8 g4 >c8 e4< | a8. b16 >d8< a8 f+8 g8 a8 >d8< | f+2. r4')
    h = S['FM3']; h.set(inst='brass', v=11); h.mml('o4 | d8. d16 d8 f+4 a8 a4 | c8. c16 c8 e4 g8 >c4< | d8. d16 d8 d8 <a8 b8 >d8 f+8 | a2. r4'); p = S['FM4']; p.set(inst='strings', v=11); p.pad('D C D D', 1, 1, 52); b = S['FM5']; b.set(inst='bass', v=14); b.bass('D C D D', '1 . 1 1 5 . 8 1', 1, 26)
    d = S['DAC']; d.hits('k..kk...s...k... k..kk...s...k... k.k.k.k.s.s.ssss k...............', KIT); n = S['NOI']; n.hits('C...h...h...h... C...h...h...h... h.h.h.h.h.h.h.h. C...............', N); q = S['P1']; q.set(env='trem', v=8); q.mml('o5 | d1 | e1 | f+1 | f+2. r4'); S.bars = 4; return S
def lose():
    S = new('LOSE', 72, loop=None); m = S['FM1']; m.set(inst='horn', v=14); m.mml('o4 y6,6,8 | d4 d8. d16 d4 r4 | f4 e8. e16 d4 c+4 | d2 <a2 | d1>'); c = S['FM2']; c.set(inst='brass', v=11); c.mml('o3 | a4 a8. a16 a4 r4 | >d4 c+8. c+16< a4 g4 | f2 e2 | <a1>'); t = S['FM3']; t.set(inst='fx_horn', v=11); t.mml('o4 r1 | r1 | r2 y12,8,0 B-9 g2 | B-5 d1 B0')
    p = S['FM4']; p.set(inst='strings', v=11); p.pad('Dm A Dm Dm', 1, 1, 46); b = S['FM5']; b.set(inst='sub', v=13); b.bass('Dm A Dm Dm', '1 - - 1 1 - - -', 1, 26); d = S['DAC']; d.hits('l.....l.l....... l.....l.l...l... l.......l....... l...............', KIT); S.bars = 4; return S
def quest():
    S = new('QUEST', 96, loop=0); A = 'Cm Cm G7 G7 Cm Fm G7 Cm'; Bq = 'Ab Eb Bb7 Eb Ab Fm Dm7b5 G7'
    b = S['FM5']; b.set(inst='pizz', v=15); [b.bass(x, '1 . 5 . 1 . 5 .', 1, 26) for x in (A, A, Bq, A)]
    for ch, v, pan in (('FM3', 1, 'L'), ('FM4', 2, 'R')):
        t = S[ch]; t.set(inst='pizz', v=15); t.mml('p' + pan)
        for x in (A, A, Bq, A):
            for c in x.split(): r, q, bb = chord(c); n = 48 + ((r + q[v] - 48) % 12); [(t.rest(12), t.note(n, 12)) for _ in range(4)]
    m = S['FM1']; m.set(inst='bassoon', v=14); m.mml('y3,6,14 q3 o3 | c8 e-8 g8 f+8 g4 r4 | c8 e-8 g8 a-8 g4 e-4 | d8 f8 b8 a-8 g4 r4 | d8 f8 b8 >c8 d4< r4 | >e-8 d8 c8< b8 >c4< g4 | a-8 g8 f8 e8 f4 a-4 | g8 a-8 b8 >d8 f8 d8< b8 g8 | >c4< g4 c4 r4')
    m.mml('@clar v13 o4 | r8 g8 >c8 d8 e-4 d8 c8 | g4 e-4 c2 | r8 g8 b8 >d8< f4 d8< b8 | >g4 d4< b2 | >r8 c8 e-8 g8 >c4< b8 >c8< | a-4 f4 c4 a-4 | g8 f8 d8 <b8 >g4 f4 | e-4 d4 c4 r4'.replace('>d8< f4', '>d8 f4').replace('| >g4 d4< b2 | >r8', '| g4 d4< b2 | r8'))
    m.mml('@vibes v12 o5 | e-4 c4< a-4 >c4< | b-4 g4 e-4 g4 | a-4 f4 d4 f4 | g2 e-4 r4 | >c4< a-4 e-4 a-4 | >c4< a-4 f4 a-4 | f4 a-4 >c4 d4< | b2 g4 r4'); m.mml('@bassoon v14 o3 | c8 e-8 g8 f+8 g4 r4 | c8 e-8 g8 a-8 g4 e-4 | d8 f8 b8 a-8 g4 r4 | d8 f8 b8 >c8 d4< r4 | >e-8 d8 c8< b8 >c4< g4 | a-8 g8 f8 e8 f4 a-4 | g8 a-8 b8 >d8 f8 d8< b8 g8 | >c4< g4 c4 r4')
    c = S['FM2']; c.seek(16); c.set(inst='clar', v=10); c.pad(Bq, 1, 1, 50); q = S['P1']; q.seek(8); q.set(env='pluck', v=7); q.arp(A, '. . . . . 5 . 4', 1, 60); q.arp(Bq, '. 5 . 4 . 6 . 5', 1, 60); q.arp(A, '. . . 5 . . . 6', 1, 60)
    n = S['NOI']; n.hits('T...t...T...t... T...t...T.t.t.t.', N, reps=16); d = S['DAC']; d.seek(8); d.hits('k.......c....... k.......c.....k.', KIT, reps=12)
    S.bars = 32; return S
def parade():
    """Парад участников: страница диктора — ровно два такта, каждой армии — своя вариация главной темы на четыре такта; с 34-го такта трио: колыбельная Миры во весь оркестр, под неё кланяются."""
    S = new('PARADE', 112.355, loop=34); D = 'D G/D|G A|Bm G/D|A7 D'; E = 'G G/B|C G/B|Am C|D D7'; H = 'Gm Eb/G|Cm D7|Gm Eb|D7 Gm'; C = 'G D/F#|Em Bm|C G/B|Am7 G7'; M = 'C C#dim|Dm G7|C Ab7|G7 C'; P = 'C D/C|C D/C|Ab Bb/Ab|Ab D7'; Q = 'G C|D7 G'; Z = 'G D|G C|G D7|G G'; T = 'G D/F# Em D C Em D7 G'
    hb = lambda x: x.replace('|', ' ')
    m = S['FM1']; m.set(inst='brass', v=14); m.mml('y3,6,18 o4 | a8. a16 a8 a8 >d4 f+8. d16 | a2.< r4'); m.mml('@horn v14 | d4 d8. d16 d4 r4 | @brass r4 a8. a16 a8 b8 >c+8 e8<')
    m.mml('@accord v14 y0 o4 | d8. e16 f+8 a8 b4 a16 g16 f+8 | g8. a16 b8 >d8< a4 >c+4 | d8. c+16< b8 a8 b8 a16 g16 f+8 d8 | e8. f+16 g8 e8 d4 r8 d8')
    m.mml('@brass v15 y4,6,18 o4 | g4. a8 b4 >d4 | e2 d8 c8< b4 | >c4. d8 e4 g4 | f+2 d4< a4')
    m.mml('@brass v15 y3,6,18 o3 | g8. a16 b-8 >d8 e-4 d16 c16< b-8 | >c8. d16 e-8 g8 d4 f+4 | g4 f8 d8 e-4 d8 c8 | @fiddle v13 y12,8,4 o5 d4 c4 @brass v15 y0 o3 g8 r8 g8 r8')
    m.mml('@flute v14 y4,6,16 o5 | d4.< b8 a4 f+8 a8 | >g4. f+8 d4< b8 >d8 | e4. d8 d4< b8 >d8 | c4. e8 f4 d8< b8')
    m.mml('@clar v14 y0 q4 o4 | c8 e8 g8 e8 c+8 e8 g8 b-8 | a8 f8 d8 f8 b8 a-8 g8 f8 | e8 g8 >c8< g8 a-8 g-8 e-8 c8 | <b8 >d8 g8 b8 >c8< r8 c8 r8')
    m.mml('@theremin v14 q0 y10,9,10 G14 o5 | c4 d8 e8 f+4 a4 | g4 f+8 e8 d2 | c4 d8 e-8 f4 a-4 | g4 f8 e-8 d2 G0')
    m.mml('@accord v14 y0 o4 | g8 b16 a16 g8 >d8 c8 e16 d16 c8< a8 | a8 >c16< b16 a8 f+8 g8 g8 g4')
    m.mml('@bassoon v15 q4 o3 | g8. a16 b8 >d8< a8 r8 f+8 r8 | g8. b16 >d8 g8 e4 c4 | d8. e16 d8< b8 a8 >c8< a8 f+8 | g8 r8 d8 r8 g8 r8 r4')
    tr = '| b2 a4 g4 | a4 >d2.< | e2 g4 b4 | a1 | >c2< b4 a4 | b4 g2 e4 | f+2 a4 d4 | g2. r4'
    m.mml('@horn v15 q0 y4,5,16 o4 ' + tr); m.mml('@brass v14 o4 ' + tr)
    c = S['FM2']; c.set(inst='brass', v=12); c.mml('o4 | f+8. f+16 f+8 f+8 a4 >d8.< a16 | >d2.< r4 | @horn v12 o3 a4 a8. a16 a4 r4 | @brass v12 o4 r4 e8. e16 e8 g8 a8 >c+8')
    c.mml('@mute v12 o3 | f+8. g16 a8 >d8 d4 c+16< b16 a8 | b8. >c+16 d8 g8 e4 e4 | f+8. e16 d8 c+8 d8 c+16< b16 a8 f+8 | g8. a16 >c+8< g8 f+4 r8 f+8')
    c.mml('@horn v13 o4 | d4. f+8 g4 b4 | >c2< b8 a8 g4 | e4. f+8 g4 >c4< | a2 f+4 c4')
    c.mml('@bassoon v14 o2 | g8. a16 b-8 >d8 e-4 d16 c16< b-8 | >c8. d16 e-8 g8 d4 f+4 | g4 f8 d8 e-4 d8 c8 | r2< g8 r8 g8 r8')
    c.mml('@strings v11 o4 | g2 f+2 | e2 d2 | e2 d2 | e2 f2')
    c.mml('@marimba v14 o4 | r8 g8 r8 >c8< r8 g8 r8 >c+8< | r8 a8 r8 >d8< r8 b8 r8 >d8< | r8 >c8 r8 e8< r8 >c8 r8 e-8 | r8 d8 r8 f8 e8 r8 e8 r8')
    c.mml('@glass v11 o4 | e2 f+2 | e2 f+2 | e-2 f2 | e-2 f+2')
    c.mml('@fiddle v12 o3 | b8 >d16 c16< b8 >g8 e8 g16 f+16 e8 c8 | f+8 a16 g16 f+8 d8 d8 d8 d4')
    c.mml('@clar v12 q4 o4 | r1 | r2 r8 >e16 e16 c8 r8< | r1 | r4 r8 f+8 b8 r8 r4 q0')
    c.mml('@strings v11 o4 | d1 | f+2 d2 | e2 g2 | f+2 d2 | e2 g2 | g2 e2 | c2 d4 f+4 | d1'); c.mml('@flute v14 y4,6,16 o5 ' + tr)
    for ch, v, pan in (('FM3', 1, 'L'), ('FM4', 2, 'R')):
        t = S[ch]; t.mml('p' + pan)
        if v == 1: t.mml('@horn v12 o4 | d8. d16 d8 d8 f+4 a8. f+16 | f+2. r4 | f4 f8. f16 f4 r4 | r4 c+8. c+16 c+8 e8 e8 a8')
        t.seek(4); pah = '. %d . %d' % (v, v)
        t.set(inst='accord', v=11, gate=5); t.arp(hb(D), pah, .5, 50); t.set(inst='horn', v=12, gate=5); t.arp(hb(E), pah, .5, 52)
        t.set(inst='chug', v=13, gate=0); t.arp(hb(H), '%d %d . %d' % (v, v, v), .5, 43); t.set(inst='harp', v=13); t.arp(hb(C), '0 2 3 4' if v == 1 else '. 5 4 3', .5, 45)
        t.set(inst='pizz', v=14); t.arp(hb(M), pah, .5, 55); t.set(inst='pulse', v=10, gate=4); t.arp(hb(P), '0 2 1 2' if v == 1 else '2 1 3 1', .5, 48)
        t.set(inst='accord', v=11, gate=5); t.arp(hb(Q), pah, .5, 52); t.set(inst='pizz', v=14); t.arp(hb(Z), pah, .5, 50)
        if v == 1: t.set(inst='harp', v=13, gate=0); t.arp(T, '0 2 3 4 5 4 3 2', 1, 43)
        else: t.set(inst='choir', v=10, gate=0); t.pad(T, 1, 1, 50)
        t.set(inst='horn', v=12, gate=5); t.arp(T, pah, 1, 52)
    b = S['FM5']; b.set(inst='bass', v=14, gate=6); b.mml('o2 | d4 r4 d4 d4 | d4< a4 >d4 r4 | d4 r4 d4 r4 | <a4 r4 a4 r4'); b.bass(hb(D), '1 . 5 .', .5, 26); b.set(v=15); b.bass(hb(E), '1 . 5 .', .5, 26)
    b.set(gate=0); b.bass(hb(H), '1 1 . 1', .5, 26); b.set(inst='upright', v=14); b.bass(hb(C), '1 . . 5', .5, 26); b.set(inst='pizz', v=15); b.bass(hb(M), '1 . 5 .', .5, 28); b.set(inst='pulse', v=13, gate=4); b.bass(hb(P), '1 8 1 8', .5, 24)
    b.set(inst='bass', v=14, gate=6); b.bass(hb(Q), '1 . 5 .', .5, 26); b.set(inst='upright', v=15); b.bass(hb(Z), '1 . 5 .', .5, 26); b.set(inst='sub', v=13, gate=0); b.bass(T, '1 - - - 5 - - -', 1, 26); b.set(inst='bass', v=15, gate=6); b.bass(T, '1 . 5 . 1 . 5 3', 1, 26)
    p = S['P1']; p.set(env='trem', v=7); p.seek(8); p.mml('o6 | r1 | r2 d16 e16 d16 e16 d16 e16 d8 | r1 | f+16 g16 f+16 g16 f+16 g16 f+16 g16 f+4 r4'); p.seek(16); p.set(env='swell', v=6); p.pad(hb(C), 0, .5, 67)
    p.seek(24); p.set(env='echo', v=7); p.arp(hb(P), '. 6 . 5', .5, 60); p.seek(32); p.set(env='short', v=9); p.mml('o6 | r1 | r2 d16 r16 d16 r16 d16 g8.'); p.seek(42); p.set(env='trem', v=8)
    p.mml('o6 | r2 r8 d16 e16 d16 c16< b16 a16 | r2 a16 b16 >c16 d16 e16 f+16 g8 | r2 e16 f+16 e16 d16 c16< b16 a16 g16 | f+16 g16 a16 b16 >c16 d16 e16 f+16 g16 f+16 e16 d16 c16< b16 a8 | >r2 e16 d16 c16< b16 a16 g16 f+16 e16 | g8 b8 >e8 g8 f+16 e16 d16 c16< b8 g8 | a16 b16 >c16 d16 c16< b16 a8 >d8 f+8 a8 f+8 | g8 d8< b8 g8 >g4 r4<')
    p = S['P2']; p.seek(16); p.set(env='swell', v=6); p.pad(hb(C), 2, .5, 62); p.seek(24); p.set(env='trem', v=6); p.pad(hb(P), 1, .5, 60); p.seek(34); p.set(env='swell', v=6); p.pad(T, 2, 1, 62); p.set(env='trem', v=6); p.pad(T, 0, 1, 62)
    p = S['P3']; p.seek(8); p.set(env='pluck', v=8); p.arp(hb(E), '3 . 5 .', .5, 60); p.seek(20); p.set(v=8); p.arp(hb(M), '5 . 4 .', .5, 60); p.seek(28); p.arp(hb(Q), '3 4 5 4', .5, 60); p.seek(34); p.set(v=7); p.arp(T, '. . 5 . 4 . 6 .', 1, 60); p.set(v=8); p.arp(T, '3 . 5 . 4 . 6 .', 1, 60)
    d = S['DAC']; d.hits('k..ks.ssk..ks.ss|k.......ssssssss|l.......l..ll...|....k.kkssssssss', KIT); d.hits('k...s...k.k.s.ss', KIT, reps=3); d.hits('k...s...k.ksssss', KIT); d.hits('l...s.ssk...s.ss', KIT, reps=3); d.hits('l...s.sslsssssss', KIT)
    d.hits('l.l.t.l.l.l.t.tt', KIT, reps=3); d.hits('........l...l.tt', KIT); d.hits('k.......c.......', KIT, reps=4); d.hits('k...c...k...c.c.', KIT, reps=4); d.hits('k..k..k.s..k..k.', KIT, reps=3); d.hits('k..k..k.s.ssssss', KIT)
    d.hits('k.s.k.s.k.s.k.ss|k.s.k.s.k...k...', KIT); d.hits('k.......c.......', KIT, reps=3); d.hits('k...k...k...ssss', KIT); d.hits('k.....k.s.......', KIT, reps=7); d.hits('k.....k.ssssssss', KIT); d.hits('k..ks.ssk..ks.ss', KIT, reps=7); d.hits('k...k...k.ssssss', KIT)
    n = S['NOI']; n.hits('C...h...h...h...|C...............|................|....h...h.h.h.h.', N); n.hits('h.h.H.h.h.h.H.h.', N, reps=4); n.hits('C...h.h.H...h.h.', N, reps=4); n.hits('h...h...h...h.h.', N, reps=3); n.hits('........C...C...', N); n.hits('y...x...y...x.y.', N, reps=4)
    n.hits('t.t.T.t.t.t.T.t.', N, reps=4); n.hits('o...h.h.o...h.h.', N, reps=4); n.hits('hhh.hhh.hhh.hhh.|hhh.hhh.C...C...', N); n.hits('t...T...t...T...', N, reps=4); n.hits('C...y...x...y...', N); n.hits('y...y...x...y...', N, reps=7); n.hits('C...h.h.H.h.h.h.', N, reps=8)
    S.bars = 50; return S
ALL = dict(TITLE=title, BRIEF=brief, WORLD=world, CAMP=camp, CALM=calm, CALM2=calm2, WAR=war, TRIBAL=tribal, ALIEN=alien, LAMENT=lament, BOSS=boss, END=end, WIN=win, LOSE=lose, QUEST=quest, PARADE=parade)
if __name__ == '__main__':
    for k, f in ALL.items():
        S = f(); L = S.length(); t, tr = S.compile()
        print('%-7s %3d тактов %5.1f с  темп %d  %6d байт ' % (k, L // S.bar, L / 24 / S.bpm * 60, t, sum(len(b) for c, b in tr)), ' '.join('%s:%g' % (n, (max(e[0] + e[1] for e in x.ev) if x.ev else 0) / S.bar) for n, x in S.tr.items()))
