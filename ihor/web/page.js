'use strict';
{
const C = /*CONST*/{};                                  // адреса переменных прошивки, её хэш и палитра картинок — подставляет build.py
const $ = id => document.getElementById(id), doc = document.documentElement;
const PAD = { UP: 1, DOWN: 2, LEFT: 4, RIGHT: 8, B: 16, C: 32, A: 64, START: 128, Z: 256, Y: 512, X: 1024, MODE: 2048 };
const ML = 1, MR = 2, MM = 4, MS = 8, FT = 1000 / 59.9227;
const coarse = matchMedia('(pointer:coarse)').matches;

/* ---------- память браузера ---------- */
const store = {
  get(k) { try { return localStorage.getItem('ihor.' + k); } catch { return null; } },
  set(k, v) { try { localStorage.setItem('ihor.' + k, v); return true; } catch { return false; } },
  del(k) { try { localStorage.removeItem('ihor.' + k); } catch { /* негде — и ладно */ } }
};
const pack = a => { let s = ''; for (let i = 0; i < a.length; i += 32768) s += String.fromCharCode.apply(null, a.subarray(i, i + 32768)); return btoa(s); };
const unpack = t => { const s = atob(t), a = new Uint8Array(s.length); for (let i = 0; i < s.length; i++) a[i] = s.charCodeAt(i); return a; };

/* ---------- кинескоп ---------- */
const VS = 'attribute vec2 p;varying vec2 v;void main(){v=p*.5+.5;v.y=1.-v.y;gl_Position=vec4(p,0.,1.);}';
const FB = `precision mediump float;varying vec2 v;uniform sampler2D t;uniform vec2 d;uniform float q;
void main(){vec2 u=vec2(v.x,q>.5?1.-v.y:v.y);vec3 c=vec3(0.);
for(int i=-4;i<=4;i++){float w=exp(-float(i*i)*.11);vec3 s=texture2D(t,u+d*float(i)).rgb;c+=s*s*w;}
c/=5.02;gl_FragColor=vec4(q>.5?sqrt(c):sqrt(c),1.);}`;
const FS = `precision highp float;varying vec2 v;uniform sampler2D t,g;uniform vec2 o;uniform int m;
const vec2 S=vec2(320.,224.);
vec3 px(float x,float y){vec3 c=texture2D(t,vec2((x+.5)/S.x,(y+.5)/S.y)).rgb;return c*c;}
vec3 row(float x,float y){float f=floor(x-.5),k=x-.5-f;vec3 Y=vec3(0.),K=vec3(0.);float a=0.,b=0.;
 for(int i=-1;i<=2;i++){float d=k-float(i),w=exp(-d*d*2.6),z=exp(-d*d*.7);vec3 s=px(f+float(i),y);Y+=s*w;a+=w;K+=s*z;b+=z;}
 Y/=a;K/=b;const vec3 L=vec3(.299,.587,.114);return max(K+(dot(Y,L)-dot(K,L)),0.);}
void main(){vec2 u=v;float s=o.y/S.y;
 if(m==0){vec2 c=u*2.-1.;c+=c*c.yx*c.yx*vec2(.018,.026);u=c*.5+.5;
  vec2 e=abs(c);float rim=(1.-smoothstep(.992,1.,e.x))*(1.-smoothstep(.99,1.,e.y));vec2 q=max(e-vec2(.965,.95),0.)/vec2(.035,.05);rim*=1.-smoothstep(.9,1.04,length(q));
  float x=u.x*S.x,y=u.y*S.y-.5,f=floor(y),k=y-f;vec3 A=row(x,f),B=row(x,f+1.);
  float la=dot(A,vec3(.33)),lb=dot(B,vec3(.33)),wa=mix(5.4,2.5,sqrt(la)),wb=mix(5.4,2.5,sqrt(lb));
  vec3 beam=A*exp(-k*k*wa)+B*exp(-(1.-k)*(1.-k)*wb),flat_=mix(A,B,smoothstep(.2,.8,k));
  vec3 r=mix(flat_,beam*1.12,smoothstep(1.7,3.2,s)*.86);
  float w=max(1.,floor(s/3.4)),n=mod(floor(gl_FragCoord.x/w),3.);vec3 M=n<.5?vec3(1.,.72,.78):n<1.5?vec3(.76,1.,.76):vec3(.78,.72,1.);
  r*=mix(vec3(1.),M*1.16,smoothstep(2.2,3.6,s)*.55);
  vec3 h=texture2D(g,u).rgb;r+=h*h*.13;r*=1.-.2*dot(c*c,c*c)*.5;
  gl_FragColor=vec4(sqrt(r)*rim*1.03,1.);return;}
 vec2 p=u*S,i=floor(p),k=p-i;
 if(m==1){k=clamp((k-.5)*max(s,1.)+.5,0.,1.);gl_FragColor=vec4(texture2D(t,(i+k)/S).rgb,1.);return;}
 vec2 q=p-.5,j=floor(q),w=smoothstep(.12,.88,q-j);
 gl_FragColor=vec4(sqrt(mix(mix(px(j.x,j.y),px(j.x+1.,j.y),w.x),mix(px(j.x,j.y+1.),px(j.x+1.,j.y+1.),w.x),w.y)),1.);}`;
function makeScreen(cv) {
  const opt = { alpha: false, antialias: false, depth: false, preserveDrawingBuffer: false, powerPreference: 'low-power' };
  let gl = null; try { gl = cv.getContext('webgl', opt); } catch { /* без ускорителя */ }
  if (!gl) return flatScreen(cv);
  const sh = (k, s) => { const o = gl.createShader(k); gl.shaderSource(o, s); gl.compileShader(o); if (!gl.getShaderParameter(o, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(o) || 'шейдер'); return o; };
  const prog = f => { const p = gl.createProgram(); gl.attachShader(p, sh(gl.VERTEX_SHADER, VS)); gl.attachShader(p, sh(gl.FRAGMENT_SHADER, f)); gl.bindAttribLocation(p, 0, 'p'); gl.linkProgram(p); return p; };
  const tex = (w, h) => { const t = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, t); gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, null); for (const [k, v] of [[gl.TEXTURE_MIN_FILTER, gl.LINEAR], [gl.TEXTURE_MAG_FILTER, gl.LINEAR], [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE]]) gl.texParameteri(gl.TEXTURE_2D, k, v); return t; };
  let crt, blur, src, ga, gb, fa, fb, uni;
  const init = () => {
    crt = prog(FS); blur = prog(FB); src = tex(320, 224); ga = tex(160, 112); gb = tex(160, 112);
    fa = gl.createFramebuffer(); gl.bindFramebuffer(gl.FRAMEBUFFER, fa); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, ga, 0);
    fb = gl.createFramebuffer(); gl.bindFramebuffer(gl.FRAMEBUFFER, fb); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, gb, 0);
    const b = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, b); gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 3, -1, -1, 3]), gl.STATIC_DRAW); gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
    uni = { t: gl.getUniformLocation(crt, 't'), g: gl.getUniformLocation(crt, 'g'), o: gl.getUniformLocation(crt, 'o'), m: gl.getUniformLocation(crt, 'm'), bt: gl.getUniformLocation(blur, 't'), bd: gl.getUniformLocation(blur, 'd'), bq: gl.getUniformLocation(blur, 'q') };
  };
  try { init(); } catch (e) { console.warn('кинескоп: ' + e.message); return flatScreen(cv, true); }
  let lost = false; cv.addEventListener('webglcontextlost', e => { e.preventDefault(); lost = true; }); cv.addEventListener('webglcontextrestored', () => { init(); lost = false; });
  return { draw(pix, mode) {
    if (lost) return;
    gl.bindTexture(gl.TEXTURE_2D, src); gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 320, 224, gl.RGBA, gl.UNSIGNED_BYTE, pix);
    if (mode === 0) {
      gl.useProgram(blur); gl.uniform1i(uni.bt, 0); gl.viewport(0, 0, 160, 112);
      gl.bindFramebuffer(gl.FRAMEBUFFER, fa); gl.uniform2f(uni.bd, 1 / 160, 0); gl.uniform1f(uni.bq, 1); gl.drawArrays(gl.TRIANGLES, 0, 3);
      gl.bindTexture(gl.TEXTURE_2D, ga); gl.bindFramebuffer(gl.FRAMEBUFFER, fb); gl.uniform2f(uni.bd, 0, 1 / 112); gl.uniform1f(uni.bq, 1); gl.drawArrays(gl.TRIANGLES, 0, 3);
    }
    gl.bindFramebuffer(gl.FRAMEBUFFER, null); gl.viewport(0, 0, cv.width, cv.height); gl.useProgram(crt);
    gl.activeTexture(gl.TEXTURE1); gl.bindTexture(gl.TEXTURE_2D, gb); gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, src);
    gl.uniform1i(uni.t, 0); gl.uniform1i(uni.g, 1); gl.uniform2f(uni.o, cv.width, cv.height); gl.uniform1i(uni.m, mode); gl.drawArrays(gl.TRIANGLES, 0, 3);
  } };
}
function flatScreen(old, swap) {                           // совсем без WebGL: просто точки
  let cv = old; if (swap) { cv = old.cloneNode(false); old.replaceWith(cv); }
  const c = cv.getContext('2d'), b = document.createElement('canvas'); b.width = 320; b.height = 224; const k = b.getContext('2d'), im = k.createImageData(320, 224);
  return { cv, draw(pix, mode) { im.data.set(pix); k.putImageData(im, 0, 0); c.imageSmoothingEnabled = mode === 2; c.drawImage(b, 0, 0, cv.width, cv.height); } };
}

/* ---------- звук ---------- */
const WORK = `class S extends AudioWorkletProcessor{constructor(){super();this.b=new Float32Array(65536);this.w=0;this.r=0;this.on=0;this.n=0;this.l=0;this.k=0;this.port.onmessage=e=>{const d=e.data;if(d===0){this.r=this.w;this.on=0;return}for(let i=0;i<d.length;i++)this.b[(this.w+i)&65535]=d[i];this.w+=d.length;if(this.w-this.r>24576)this.r=this.w-8192}}
process(_,o){const L=o[0][0],R=o[0][1]||L,n=L.length;const have=this.w-this.r;if(!this.on&&have>=6144)this.on=1;if(this.on&&have<n*2)this.on=0;
for(let i=0;i<n;i++){if(this.on){this.l=this.b[this.r&65535];this.k=this.b[(this.r+1)&65535];this.r+=2}else{this.l*=.995;this.k*=.995}L[i]=this.l;R[i]=this.k}
if(!(++this.n&7))this.port.postMessage(this.w-this.r);return true}}registerProcessor('ihor',S)`;
const snd = { ctx: null, gain: null, fill: 0, put: null, clear() {}, rate: 48000 };
async function soundOn() {
  if (snd.ctx) { snd.ctx.resume(); return; }
  const AC = window.AudioContext || window.webkitAudioContext; if (!AC) return;
  try {
    let ctx; try { ctx = new AC({ latencyHint: 'interactive', sampleRate: 48000 }); } catch { ctx = new AC(); }
    snd.ctx = ctx; snd.rate = ctx.sampleRate; snd.gain = ctx.createGain(); snd.gain.connect(ctx.destination); volume(); ctx.resume();
    if (M) M.rate(Math.round(snd.rate));
    let ok = false;
    if (ctx.audioWorklet) try {
      const u = URL.createObjectURL(new Blob([WORK], { type: 'text/javascript' }));
      try { await ctx.audioWorklet.addModule(u); } catch { await ctx.audioWorklet.addModule('data:text/javascript,' + encodeURIComponent(WORK)); } URL.revokeObjectURL(u);
      const n = new AudioWorkletNode(ctx, 'ihor', { numberOfInputs: 0, outputChannelCount: [2] }); n.connect(snd.gain); n.port.onmessage = e => { snd.fill = e.data; };
      snd.put = a => { snd.fill += a.length; n.port.postMessage(a, [a.buffer]); }; snd.clear = () => { snd.fill = 0; n.port.postMessage(0); }; ok = true;
    } catch { /* песочница не пускает модуль — играем по-старому */ }
    if (!ok) {
      const b = new Float32Array(65536); let w = 0, r = 0, on = 0, l = 0, k = 0; const n = ctx.createScriptProcessor(1024, 0, 2); snd.node = n;
      n.onaudioprocess = e => { const L = e.outputBuffer.getChannelData(0), R = e.outputBuffer.getChannelData(1); if (!on && w - r >= 8192) on = 1; if (on && w - r < L.length * 2) on = 0;
        for (let i = 0; i < L.length; i++) { if (on) { l = b[r & 65535]; k = b[(r + 1) & 65535]; r += 2; } else { l *= .995; k *= .995; } L[i] = l; R[i] = k; } snd.fill = w - r; };
      n.connect(snd.gain); snd.put = a => { for (let i = 0; i < a.length; i++) b[(w + i) & 65535] = a[i]; w += a.length; if (w - r > 24576) r = w - 8192; snd.fill = w - r; }; snd.clear = () => { r = w; on = 0; };
    }
  } catch (e) { console.warn('звук: ' + e.message); }
}
const volume = () => { const v = +$('vol').value / 100; if (snd.gain) snd.gain.gain.value = v * v * 1.5; };

/* ---------- приставка ---------- */
let M = null, mem8 = null, pcm = null, fbuf = null, rom = null, scr = null, mode = 0, on = false, live = false, played = 0;
const cv0 = $('scr'); let cv = cv0;
const r16 = a => M.ram16(a), r8 = a => M.ram8(a), r32 = a => ((r16(a) & 0xFFFF) * 65536) + (r16(a + 2) & 0xFFFF);
const dec = (() => { try { return new TextDecoder('windows-1251'); } catch { return null; } })();
const text = p => {                                         // строка CP1251 из ПЗУ или из оперативной памяти
  if (!p) return ''; let b = [], a = p >>> 0; const ram = a >= 0xE00000; if (!ram && a >= rom.length) return '';
  for (let c, n = 0; n < 700 && (c = ram ? r8(a) & 255 : rom[a]); n++, a++) b.push(c); b = Uint8Array.from(b);
  return dec ? dec.decode(b) : Array.from(b, c => String.fromCharCode(c > 191 ? c + 848 : c === 168 ? 1025 : c === 184 ? 1105 : c)).join('');
};
const inBattle = () => { const c = r16(C.ctrl_vbl); return c !== 0 && ((r16(C.vbl_count) - c) & 0xFFFF) < 5; };

/* указатель: игра знает только сдвиги мыши, поэтому шлём разницу между «где курсор» и «где палец» */
let want = null, pan = { on: false, x: 0, y: 0 }, mb = 0, padBits = 0, keyBits = 0, gpBits = 0, held = new Set(), acts = [];
const clampX = x => Math.max(0, Math.min(319, x | 0)), clampY = y => Math.max(0, Math.min(223, y | 0));
function spot(e) {
  const r = cv.getBoundingClientRect(); let x = (e.clientX - r.left) / r.width, y = (e.clientY - r.top) / r.height;
  if (mode === 0) { let a = x * 2 - 1, b = y * 2 - 1; const c = a * b * b * .018, d = b * a * a * .026; a += c; b += d; x = a * .5 + .5; y = b * .5 + .5; }
  return { x: clampX(x * 320), y: clampY(y * 224), out: x < 0 || y < 0 || x > 1 || y > 1 };
}
/* Тачпад и быстрый палец нажимают и отпускают между двумя кадрами. Игра обязана это увидеть: кнопка пада держится хотя бы три кадра,
   а щелчок, которого никто не успел заметить, доигрывается отдельно — в той точке, где он был, пусть рука уже ушла дальше. */
const stick = new Map(), press = new Map(); let later = null;
const idle = () => { acts = []; want = later = null; stick.clear(); press.clear(); };      // новая игра не доигрывает чужих щелчков
const tap = bit => { if (bit) stick.set(bit, 3); };
const go = p => { gpStick = false; if (acts.length) later = { x: p.x, y: p.y }; else want = { x: p.x, y: p.y }; };
const btnDown = (bit, p) => { mb |= bit; press.set(bit, { x: p.x, y: p.y, seen: 0 }); };
const btnUp = (bit, p) => { mb &= ~bit; const q = press.get(bit); press.delete(bit); if (!q || bit === MM) return; if (q.seen) act(p.x, p.y, { n: 1, gap: 1 }); else act(q.x, q.y, { mb: bit }); };      // отпускание — тоже в своей точке, иначе щелчок с рывком станет рамкой
const act = (x, y, o) => acts.push({ x: clampX(x), y: clampY(y), n: 3, gap: 2, w: 0, t: 0, ...o });
const icon = i => act(216 + 12 + (i & 3) * 24, 160 + 12 + (i >> 2) * 24, { mb: ML, home: true });
function feed() {                                           // ввод перед каждым кадром
  if (!live) { M.pad(0, 0); M.mouse(1, 0, 0, 0); return; }
  M.ram_w16(C.tv_pad, gpStick ? 1 : 0);                      // курсор ведёт стик, а не мышь: подсказки остаются про пад, край поля двигает карту
  let dx = 0, dy = 0, bits = padBits | keyBits | gpBits, b = acts.length ? mb & MM : mb;
  for (const [k, n] of stick) { bits |= k; if (n > 1) stick.set(k, n - 1); else stick.delete(k); }
  for (const [k, q] of press) if (b & k) q.seen++;
  if (acts.length) {
    const a = acts[0];
    if (!a.w++ && a.home) a.back = { x: r16(C.cur_x), y: r16(C.cur_y) };
    want = { x: a.x, y: a.y }; if (!a.t && ((r16(C.cur_x) === a.x && r16(C.cur_y) === a.y) || a.w > 6)) a.t = 1;
    if (a.t) { if (a.t <= a.n) { bits |= a.pad || 0; b |= a.mb || 0; } if (++a.t > a.n + a.gap) { acts.shift(); if (!acts.length) { want = later || a.back || null; later = null; } } }
  }
  if (held.size) { const v = 7; if (held.has('KeyA')) dx += v; if (held.has('KeyD')) dx -= v; if (held.has('KeyW')) dy += v; if (held.has('KeyS')) dy -= v; b |= MM; }
  gpV.forEach((v, i) => { gpRun[i] = v ? gpRun[i] + v : 0; });
  for (const i of [2, 3]) { const v = Math.trunc(gpRun[i]), a = C.tv_pad + i * 2 - 2; gpRun[i] -= v; if (v) M.ram_w16(a, r16(a) + v); }      // карта под правым стиком едет сама по себе: рамку можно тянуть дальше экрана
  if (pan.on || pan.x || pan.y) { const px = Math.trunc(pan.x), py = Math.trunc(pan.y); pan.x -= px; pan.y -= py; dx += px; dy += py; b |= MM; if (!pan.on && !px && !py) pan.x = pan.y = 0; }
  if (gpStick && !acts.length && !(b & MM)) { const px = Math.trunc(gpRun[0]), py = Math.trunc(gpRun[1]); gpRun[0] -= px; gpRun[1] -= py; dx += px; dy += py; }
  if (!(b & MM) && want) {
    const x = r16(C.cur_x), y = r16(C.cur_y), qx = r16(C.mouse_dx) + M.pend(0), qy = r16(C.mouse_dy) + M.pend(1); dx = want.x - x - qx; dy = want.y - y - qy;
    if (x === want.x && y === want.y && !qx && !qy && !acts.length) want = null;                                                                              // дошёл: дальше курсором может распорядиться сама игра
  }
  M.pad(0, bits); M.mouse(1, dx, dy, b);
}
function sound() {
  const n = M.audio(4096); if (!snd.put || !live || snd.ctx.state !== 'running') return;
  const a = new Float32Array(n * 2); for (let i = 0; i < a.length; i++) { const v = pcm[i] / 26000; a[i] = v > .9 ? .9 + (v - .9) * .3 : v < -.9 ? -.9 + (v + .9) * .3 : v; }
  snd.put(a);
}
let last = 0, acc = 0, est = FT, raf = 0, dirty = 0, glowT = 0, slow = 0;
function tick(now) {
  raf = requestAnimationFrame(tick); let dt = now - last; last = now; if (!hidden) gpPoll(); if (!on || paused()) return; if (dt > 200) dt = FT;
  est += (dt - est) * .06; const near = Math.round(dt / FT); if (Math.abs(est - FT) < .55 && Math.abs(dt - near * FT) < 4) dt = near * FT;      // экран около 60 Гц — кадр в кадр
  acc += dt; let n = Math.floor(acc / FT + .02); if (n < 1) return; acc -= n * FT; if (acc < 0) acc = 0; if (n > 3) { n = 3; acc = 0; }
  if (snd.put && live) M.rate(Math.round(snd.rate * (1 + Math.max(-.006, Math.min(.006, (9600 - snd.fill) / 9600 * .006)))));
  gamepad();
  for (let i = 0; i < n; i++) { if (!live) M.ram_w16(C.tv_off, 1); feed(); M.frame(); sound(); played++; if (M.sram_dirty()) dirty = 40; else if (dirty && !--dirty) store.set('sram', pack(new Uint8Array(mem8.buffer, M.sram(), 16384))); }
  scr.draw(fbuf, mode); subs(); if (!coarse && ++glowT > 9) { glowT = 0; glow(); }
}
function glow() { let r = 0, g = 0, b = 0, n = 0; for (let y = 8; y < 224; y += 26) for (let x = 8; x < 320; x += 30) { const i = (y * 320 + x) * 4; r += fbuf[i]; g += fbuf[i + 1]; b += fbuf[i + 2]; n++; } doc.style.setProperty('--glow', `${r / n | 0} ${g / n | 0} ${b / n | 0}`); }
let hidden = false, offstage = false, waiting = false; const paused = () => hidden || offstage || waiting;

/* ---------- субтитры: игра держит указатели на реплику, страница их читает ---------- */
let subP = -1, subC = -1, wantSubs = coarse, subW = -1, subN = 0;
const HINT = ['Тап по строке выбирает, тап по картинке листает дальше. Кнопка B возвращает назад.', 'Тап по бойцу выбирает, тап по земле ведёт. Карту тяните пальцем, рамку — после долгого нажатия.'];
function subs() {
  if (!wantSubs || !live) return; const ptr = r32(C.sub_text), p = ptr && ptr * 8 + [0, 4, 8].filter(k => r32(C.sub_op + k)).length, c = r8(C.sub_cur), box = $('subs'), w = inBattle() ? 1 : 0;
  subN = w === subW ? 0 : subN + 1;                          // бой то и дело прерывают реплики: подсказку меняем, когда всё устоялось
  if (p === subP && (p || !coarse || subN < 25)) { if (p && c !== subC) { subC = c; [...$('subo').children].forEach((b, i) => b.setAttribute('aria-current', i === c)); } return; }
  if (!p && subN < 25 && subP !== -1 && subW < 0) return;
  subP = p; subC = c; box.hidden = false; $('subo').textContent = ''; const t = $('subt'); t.textContent = '';
  if (!p) { if (subN >= 25 || subW < 0) { subW = w; subN = 0; } box.hidden = !coarse; if (coarse) t.textContent = HINT[subW]; return; }
  const who = text(r32(C.sub_name)); if (who) { const b = document.createElement('b'); b.textContent = who.toLowerCase().replace(/(^|[\s"«-])([а-яё])/g, (_, a, l) => a + l.toUpperCase()); t.append(b); }
  t.append(text(ptr).replace(/[|\n]/g, ' '));
  const ops = [0, 1, 2].map(i => r32(C.sub_op + i * 4)).filter(Boolean);
  ops.forEach((q, i) => { const b = document.createElement('button'); b.textContent = text(q); b.onclick = () => { act(110, 175 + (5 - ops.length + i) * 11, { mb: ML }); }; $('subo').append(b); });
}

/* ---------- экранные надписи, снимки ---------- */
let osdT = 0; const osd = (s, stay) => { const o = $('osd'); o.textContent = s; o.classList.add('see'); clearTimeout(osdT); if (!stay) osdT = setTimeout(() => o.classList.remove('see'), 1500); };
const freeze = () => { M.state_save(); return pack(mem8.slice(M.stage(), M.stage() + M.state_size())); };
const thaw = t => { const a = unpack(t); if (a.length !== M.state_size()) return false; mem8.set(a, M.stage()); if (!M.state_load()) return false; idle(); subP = -1; snd.clear(); return true; };
const keep = (k) => { if (!on || !live) return false; return store.set(k, C.hash + '|' + freeze()); };
const back = k => { const s = store.get(k); if (!s) return false; const i = s.indexOf('|'); return s.slice(0, i) === C.hash && thaw(s.slice(i + 1)); };
const autosave = () => { if (live && played > 1800) keep('auto'); };

/* ---------- питание ---------- */
function cold() { mem8.set(rom, M.stage()); M.load(rom.length); named = ''; names();          // снимки состояния ходят через тот же буфер: прошивку кладём заново
  const s = store.get('sram'); if (s) try { const a = unpack(s); if (a.length === 16384) mem8.set(a, M.sram()); } catch { /* испорчено — начнём с чистой */ } M.overclock($('oc').checked ? 200 : 100); M.ym_clean($('ym').checked ? 1 : 0); played = 0; idle(); subP = -1; snd.clear(); }
/* Геймпад для браузера не движение: без этой просьбы экран погаснет посреди боя. Окно вправе отказать, тогда играем как есть. */
let awake = null, asking = false;
async function keepAwake() {
  const need = () => live && !hidden && !offstage, pol = document.permissionsPolicy || document.featurePolicy;
  if (!need()) { const w = awake; awake = null; if (w) w.release().catch(() => {}); return; }
  if (awake || asking || !navigator.wakeLock || (pol && !pol.allowsFeature('screen-wake-lock'))) return;
  asking = true; try { const w = awake = await navigator.wakeLock.request('screen'); w.addEventListener('release', () => { if (awake === w) awake = null; }); } catch { /* нельзя так нельзя */ } asking = false;
  if (awake && !need()) keepAwake();
}
function power(v, fresh) {
  on = v; $('power').setAttribute('aria-pressed', v); document.body.classList.toggle('on', v);
  if (!v) { resumeText = live && played > 600 ? freeze() : null; if (resumeText) store.set('auto', C.hash + '|' + resumeText); live = false; waiting = false; document.body.classList.remove('playing'); fbuf.fill(0); scr.draw(fbuf, mode); doc.style.setProperty('--glow', '0 0 0'); snd.clear(); plate(!!resumeText); keepAwake(); return; }
  if (fresh) cold();
}
async function play(fresh) {
  waiting = false; if (fresh) { cold(); store.del('auto'); } else if (!on) power(true, true);
  live = true; on = true; document.body.classList.add('playing', 'on'); $('power').setAttribute('aria-pressed', true); subP = -1; cv.focus({ preventScroll: true }); keepAwake(); await soundOn(); if (snd.ctx) M.rate(Math.round(snd.rate));
  setTimeout(() => { if (live && snd.ctx && snd.ctx.state !== 'running') { osd('ЗВУК ВКЛЮЧИТСЯ ОТ ЩЕЛЧКА ИЛИ КЛАВИШИ', true); snd.ctx.onstatechange = () => { if (snd.ctx.state === 'running') { snd.ctx.onstatechange = null; osd('ЗВУК ЕСТЬ'); } }; } }, 700);
}
function plate(resume) {
  $('warm').hidden = true; $('go').hidden = false; $('gonote').hidden = false; $('again').hidden = !resume; $('go').textContent = resume ? 'Продолжить бой' : 'Включить';
}

/* ---------- кнопки телевизора ---------- */
const MODES = ['Кинескоп', 'Точки', 'Мягко'];
const setMode = m => { mode = m; $('modet').textContent = MODES[m]; $('mode').querySelector('.knob').style.setProperty('--a', (m * 50 - 50) + 'deg'); store.set('mode', m); if (M && scr) scr.draw(fbuf, mode); };
$('mode').onclick = () => { setMode((mode + 1) % 3); osd(MODES[mode].toUpperCase()); };
$('vol').oninput = () => { volume(); store.set('vol', $('vol').value); const n = Math.round($('vol').value / 10); osd('ГРОМКОСТЬ ' + '▮'.repeat(n) + '▯'.repeat(10 - n)); };
$('keep').onclick = () => osd(!live ? 'СНАЧАЛА ВКЛЮЧИТЕ' : keep('slot') ? 'ЗАПОМНИЛ' : 'БРАУЗЕР НЕ ДАЁТ ЗАПИСАТЬ');
$('back').onclick = () => osd(!live ? 'СНАЧАЛА ВКЛЮЧИТЕ' : back('slot') ? 'ВЕРНУЛ' : 'СНИМКА ПОКА НЕТ');
let resumeText = null, sure = 0; $('reset').onclick = () => { const b = $('reset'); if (sure) { clearTimeout(sure); sure = 0; b.textContent = 'Сброс'; play(true); return; } b.textContent = 'Точно?'; sure = setTimeout(() => { sure = 0; b.textContent = 'Сброс'; }, 2600); };
$('power').onclick = () => { if (!M) return; if (on && live) power(false); else $('go').click(); };
$('go').onclick = () => { if (resumeText) { const t = resumeText; resumeText = null; play(false).then(() => thaw(t)); } else play(true); };
$('again').onclick = () => { resumeText = null; play(true); };
const tuner = v => { $('tuner').hidden = !v; $('tune').setAttribute('aria-expanded', v); if (v) $('oc').focus({ preventScroll: true }); };
$('tune').onclick = () => tuner($('tuner').hidden); $('learn').onclick = teach;
document.addEventListener('pointerdown', e => { if (!$('tuner').hidden && !e.target.closest('#tuner,#tune')) tuner(false); });
$('oc').onchange = () => { store.set('oc', +$('oc').checked); if (M) M.overclock($('oc').checked ? 200 : 100); };
$('ym').onchange = () => { store.set('ym', +$('ym').checked); if (M) M.ym_clean($('ym').checked ? 1 : 0); };
$('sub').onchange = () => { wantSubs = $('sub').checked; store.set('sub', +wantSubs); subP = -1; $('subs').hidden = !wantSubs; };
const room = $('igra');
async function full() {                                     // в полный экран уходит вся страница: нарисованный геймпад должен остаться под рукой
  const big = !room.classList.contains('big'); room.classList.toggle('big', big); doc.classList.toggle('still', big); size();
  if (!big) { if (document.fullscreenElement) document.exitFullscreen().catch(() => {}); return; }
  cv.focus({ preventScroll: true });
  try { await doc.requestFullscreen({ navigationUI: 'hide' }); await screen.orientation.lock('landscape'); } catch { /* рамка не пускает или это не телефон: хватит и окна */ }
}
$('full').onclick = $('full2').onclick = $('unfull').onclick = full; $('knobs').onclick = () => { const o = $('tv').classList.toggle('open'); $('knobs').setAttribute('aria-expanded', o); };
document.addEventListener('fullscreenchange', () => { if (!document.fullscreenElement && room.classList.contains('big')) full(); else size(); });

/* ---------- клавиатура ---------- */
// буква на клавише — та же, что на кнопке: игра говорит «нажмите X», и это X; Q, E, R — те же X, Y, Z под левой рукой
const KEYS = { ArrowUp: PAD.UP, ArrowDown: PAD.DOWN, ArrowLeft: PAD.LEFT, ArrowRight: PAD.RIGHT, Space: PAD.A, KeyB: PAD.B, Escape: PAD.B, Backspace: PAD.B, KeyC: PAD.C, Enter: PAD.START, KeyP: PAD.START, KeyX: PAD.X, KeyQ: PAD.X, KeyY: PAD.Y, KeyE: PAD.Y, KeyZ: PAD.Z, KeyR: PAD.Z, KeyF: PAD.MODE };
const WASD = ['KeyW', 'KeyA', 'KeyS', 'KeyD'];
addEventListener('keydown', e => {
  const el = document.activeElement; if (e.ctrlKey || e.metaKey || e.altKey) return;
  if (e.code === 'Escape' && el && el !== cv && room.contains(el)) { e.preventDefault(); if ($('tuner').contains(el)) { tuner(false); $('tune').focus(); } else { tuner(false); cv.focus({ preventScroll: true }); } return; }      // Esc возвращает с ручек телевизора к игре
  if (!live || offstage) return;
  if (el && el !== cv && el !== document.body && /^(INPUT|A|BUTTON|SUMMARY)$/.test(el.tagName) && /^(Space|Enter|Arrow|Escape)/.test(e.code)) return;
  if (e.code === 'Escape' && room.classList.contains('big') && !document.fullscreenElement) { full(); return; }
  if (WASD.includes(e.code) && inBattle()) { held.add(e.code); e.preventDefault(); return; }
  if (WASD.includes(e.code)) { const k = [PAD.UP, PAD.LEFT, PAD.DOWN, PAD.RIGHT][WASD.indexOf(e.code)]; keyBits |= k; if (!e.repeat) tap(k); e.preventDefault(); return; }
  if (/^(Digit|Numpad)[1-8]$/.test(e.code) && !e.repeat && inBattle()) { icon(+e.code.slice(-1) - 1); e.preventDefault(); return; }
  const k = KEYS[e.code]; if (gpHand && (k || WASD.includes(e.code))) { gpHand = false; names(); } if (k) { if (k < 16) { want = null; gpStick = false; } keyBits |= k; if (!e.repeat) tap(k); e.preventDefault(); }
});
addEventListener('keyup', e => { held.delete(e.code); if (WASD.includes(e.code)) keyBits &= ~[PAD.UP, PAD.LEFT, PAD.DOWN, PAD.RIGHT][WASD.indexOf(e.code)]; const k = KEYS[e.code]; if (k) keyBits &= ~k; });
addEventListener('blur', () => { held.clear(); keyBits = 0; mb = 0; press.clear(); pan.on = false; });

/* ---------- геймпад ---------- */
// Буквы те же, что на самом паде: игра говорит «X — вся рота», и это X. Приставочных C и Z на нынешних падах нет, они на правом и левом плече.
// Пад не нажимает за игрока «звук»: браузер ждёт для этого щелчка или клавиши, о чём и говорит надпись.
const GPB = [[PAD.A, PAD.B, PAD.X, PAD.Y], [PAD.A, PAD.B, PAD.X, PAD.Y], [PAD.B, PAD.A, PAD.Y, PAD.X]].map(a => [...a, PAD.Z, PAD.C, PAD.Z, PAD.C, PAD.MODE, PAD.START, 0, 0, PAD.UP, PAD.DOWN, PAD.LEFT, PAD.RIGHT]);
const GPN = [{ A: 'A', B: 'B', X: 'X', Y: 'Y', L: 'LB', R: 'RB', M: 'Back', S: 'Start' }, { A: 'крестик', B: 'кружок', X: 'квадрат', Y: 'треугольник', L: 'L1', R: 'R1', M: 'Share', S: 'Options' }, { A: 'A', B: 'B', X: 'X', Y: 'Y', L: 'L', R: 'R', M: 'минус', S: 'плюс' }];
const LESSON = [['A — ПРИКАЗ', PAD.A], ['B — ОТМЕНА', PAD.B], ['C — ПАНЕЛЬ', PAD.C], ['X — ВСЯ РОТА', PAD.X], ['Y — ГЕРОЙ', PAD.Y], ['Z — В АТАКУ', PAD.Z], ['MODE — ГДЕ БОЙ', PAD.MODE], ['START — ПАУЗА', PAD.START], ['ВВЕРХ', PAD.UP], ['ВНИЗ', PAD.DOWN], ['ВЛЕВО', PAD.LEFT], ['ВПРАВО', PAD.RIGHT]];
let gp = null, gpKind = 0, gpOwn = null, gpRaw = 0, gpSt = [0, 0, 0, 0], gpMute = true, gpBan = false, gpStick = false, gpHand = false, gpV = [0, 0, 0, 0], gpRun = [0, 0, 0, 0], lesson = null;
const dz = v => Math.abs(v || 0) < .16 ? 0 : (v - Math.sign(v) * .16) / .84;
const gpTell = () => { const n = GPN[gpKind]; $('gonote').textContent = gpOwn || gp.mapping === 'standard' ? `Геймпад готов, ${n.S} начинает. Панель — ${n.R}, атака — ${n.L}.` : 'Геймпад незнакомый: кнопки назначаются в «Настройке».'; };
function gpMeet(g) {
  gp = g; gpMute = true; gpKind = /054c|dual ?shock|dual ?sense|playstation/i.test(g.id) ? 1 : /057e|nintendo/i.test(g.id) ? 2 : 0;
  gpHand = true; gpOwn = null; try { gpOwn = JSON.parse(store.get('gp.' + g.id)); } catch { /* назначим заново */ }
  $('learn').hidden = false; gpTell(); keysTable(); names(); osd(gpOwn || g.mapping === 'standard' ? 'ГЕЙМПАД НАШЁЛСЯ' : 'ГЕЙМПАД НЕЗНАКОМЫЙ: ОТКРОЙТЕ НАСТРОЙКУ');
}
/* Геймпадом система зовёт и клавиатуру с макросами, и приёмник мыши, и стоять такой призрак может первым. Слушаем того, на ком нажали последним. */
let gpHeld = new Map();
function gpPick(all) {
  let hot = null; const held = new Map(); for (const p of all) { const n = p.buttons.filter(b => b.pressed).length; if (n > (gpHeld.get(p.index) || 0)) hot = p; held.set(p.index, n); }
  gpHeld = held; return hot || all.find(p => gp && p.index === gp.index) || all[0] || null;
}
function gpPoll() {                                         // каждый показ экрана: и до включения, и пока страница пролистнута к описанию кнопок
  if (gpBan) return; let g = null; try { g = gpPick([...navigator.getGamepads()].filter(p => p && p.connected && p.buttons.length > 5)); } catch { gpBan = true; $('gonote').textContent = 'Геймпад в это окно браузер не пускает. Мышь и клавиши работают.'; }
  if (!g) { if (gp) { gp = lesson = null; gpHand = gpStick = false; names(); gpRaw = 0; gpSt = [0, 0, 0, 0]; light(); $('learn').hidden = true; osd('ГЕЙМПАД ОТКЛЮЧИЛСЯ'); if (live && inBattle()) tap(PAD.START); } return; }      // села батарейка — пауза, а не разгром
  if (!gp || gp.id !== g.id || gp.index !== g.index) gpMeet(g); gp = g;
  const dn = g.buttons.map(b => b.pressed || b.value > .5), was = gpRaw; let bits = 0;
  if (lesson) { study(dn, g.axes); return; }
  if (gpOwn) { for (const [bit, k, v] of gpOwn) if (k < 100 ? dn[k] : Math.abs((g.axes[k - 100] || 0) - v) < .25) bits |= bit; } else dn.forEach((v, i) => { if (v) bits |= GPB[gpKind][i] || 0; });
  gpSt = [0, 1, 2, 3].map(i => dz(g.axes[i])); gpRaw = bits; if (bits !== was) light(); if (!gpHand && (bits || gpSt.some(Boolean))) { gpHand = true; names(); }
  if (gpMute) { if (bits) gpRaw = 0; else gpMute = false; }     // кнопка, которой включили, до игры не доходит
  if (!live && gpRaw & (PAD.A | PAD.START) && !offstage && !$('go').hidden) { gpMute = true; gpRaw = 0; $('go').click(); }
}
function gamepad() {                                        // перед кадрами приставки
  gpBits = gpRaw; const [x, y, u, w] = gpSt, war = inBattle(), field = war && !r8(C.in_panel);
  gpV = [field ? x * Math.abs(x) * 7 : 0, field ? y * Math.abs(y) * 7 : 0, war ? u * Math.abs(u) * 12 : 0, war ? w * Math.abs(w) * 12 : 0];               // точек за кадр: чуть тронул — точка за точкой, до упора — весь экран меньше чем за секунду
  if (!x && !y) return; if (field) { gpStick = true; want = null; } else gpBits |= (x < -.5 ? PAD.LEFT : x > .5 ? PAD.RIGHT : 0) | (y < -.5 ? PAD.UP : y > .5 ? PAD.DOWN : 0);
}
/* Игра зовёт кнопки так, как они подписаны у игрока: в подсказках «RB — СТРОЙКА», а не «C». Имена лежат в прошивке таблицей, страница их туда и вписывает. */
let named = '';
function names() {
  if (!M) return; const n = GPN[gpKind], w = gpHand && gp ? (gpOwn ? ['A', 'B', 'C', 'X', 'Y', 'Z', 'START', 'MODE'] : [n.A, n.B, n.R, n.X, n.Y, n.L, n.S, n.M]) : coarse ? ['A', 'B', 'C', 'X', 'Y', 'Z', 'START', 'MODE'] : ['ПРОБЕЛ', 'ESC', 'C', 'X', 'Y', 'Z', 'ENTER', 'F'], k = w.join();
  if (k === named) return; named = k;
  w.forEach((s, i) => { s = s.toUpperCase(); for (let j = 0; j < 12; j++) { const c = j < 11 && j < s.length ? s.charCodeAt(j) : 0; M.rom_w8(C.key_name + i * 12 + j, c > 0x40F ? c - 848 : c); } });
}
/* незнакомый пад: страница называет кнопки по очереди, игрок их нажимает; крестовина бывает и осью */
function teach() { if (!gp) return; lesson = { i: 0, map: [], rest: [...gp.axes], held: true }; gpRaw = 0; light(); tuner(false); osd('НАЖМИТЕ НА ПАДЕ: ' + LESSON[0][0], true); }
function study(dn, axes) {
  const k = dn.indexOf(true), a = [...axes].findIndex((v, i) => Math.abs(v - lesson.rest[i]) > .6), hit = k >= 0 ? k : a >= 0 && lesson.i > 7 ? 100 + a : -1;
  if (lesson.held) { if (hit < 0) lesson.held = false; return; } if (hit < 0) return;
  lesson.held = true; lesson.map.push([LESSON[lesson.i][1], hit, hit < 100 ? 1 : +axes[a].toFixed(3)]);
  if (++lesson.i < LESSON.length) { osd('НАЖМИТЕ НА ПАДЕ: ' + LESSON[lesson.i][0], true); return; }
  gpOwn = lesson.map; lesson = null; names(); gpMute = true; store.set('gp.' + gp.id, JSON.stringify(gpOwn)); gpTell(); osd('КНОПКИ НАЗНАЧЕНЫ');
}

/* ---------- мышь ---------- */
const tv = $('tube');
const BTN = [ML, MM, MR];
cv0.addEventListener('contextmenu', e => e.preventDefault());
function mouseMove(e) { if (!live || e.pointerType === 'touch') return; if (mb & MM) { const r = cv.getBoundingClientRect(), s = 320 / r.width; pan.x += e.movementX * s; pan.y += e.movementY * s; pan.on = true; return; } go(spot(e)); }
let over = false;                                          // на стене и на ручках указатель — обычная стрелка, внутри кинескопа (а в полном экране везде) — курсор игры
const away = e => { if (!live || e.pointerType === 'touch' || mb || !over) return; over = false; if (inBattle()) want = { x: Math.max(10, Math.min(309, r16(C.cur_x))), y: Math.max(10, Math.min(213, r16(C.cur_y))) }; };     // ушли с экрана — карта не едет
$('tv').addEventListener('pointermove', e => { if (tv.contains(e.target) || (e.target.id !== 'unfull' && room.classList.contains('big'))) { over = true; mouseMove(e); } else away(e); });
$('tv').addEventListener('pointerleave', away);
cv0.addEventListener('pointerdown', e => {
  if (!live) { if (M) $('go').click(); return; }
  cv.focus({ preventScroll: true }); if (snd.ctx && snd.ctx.state !== 'running') snd.ctx.resume();
  if (e.pointerType === 'touch') { touchDown(e); return; }
  e.preventDefault(); try { cv.setPointerCapture(e.pointerId); } catch { /* уже отпустили */ } const p = spot(e); go(p); if (BTN[e.button]) btnDown(BTN[e.button], p);
});
const mouseUp = e => { if (e.pointerType === 'touch') return; if (BTN[e.button]) btnUp(BTN[e.button], spot(e)); if (!(mb & MM)) pan.on = false; };
cv0.addEventListener('pointerup', mouseUp); cv0.addEventListener('pointercancel', () => { mb = 0; press.clear(); pan.on = false; });

/* ---------- палец: тап — приказ, протянуть — карта, подержать — рамка ---------- */
let tch = null;
function touchDown(e) {
  e.preventDefault(); if (tch) return; try { cv.setPointerCapture(e.pointerId); } catch { /* палец уже ушёл */ }
  const p = spot(e), war = inBattle(), panel = p.y >= 152, place = war && r8(C.place_bt) !== 255;
  tch = { id: e.pointerId, p, x: e.clientX, y: e.clientY, war, kind: !war || panel ? 'press' : place ? 'ghost' : 'maybe' };
  if (tch.kind === 'press') { go(p); if (war && p.x < 64) btnDown(ML, p); }
  else if (tch.kind === 'ghost') go(p);
  else tch.t = setTimeout(() => { if (tch && tch.kind === 'maybe') { tch.kind = 'box'; go(tch.p); tch.arm = setTimeout(() => { if (tch) btnDown(ML, tch.p); }, 50); try { navigator.vibrate && navigator.vibrate(12); } catch { /* тихо */ } } }, 330);
}
cv0.addEventListener('pointermove', e => {
  if (!tch || e.pointerId !== tch.id) return; const p = spot(e), dx = e.clientX - tch.x, dy = e.clientY - tch.y;
  if (tch.kind === 'maybe') { if (Math.hypot(dx, dy) < 9) return; clearTimeout(tch.t); tch.kind = 'pan'; tch.x = e.clientX; tch.y = e.clientY; pan.on = true; return; }
  if (tch.kind === 'pan') { const s = 320 / cv.getBoundingClientRect().width; pan.x += dx * s; pan.y += dy * s; tch.x = e.clientX; tch.y = e.clientY; return; }
  go(p); tch.p = p;
});
const touchUp = e => {
  if (!tch || e.pointerId !== tch.id) return; const t = tch; tch = null; clearTimeout(t.t); clearTimeout(t.arm);
  if (t.kind === 'maybe') act(t.p.x, t.p.y, { pad: PAD.A }); else if (t.kind === 'ghost') act(t.p.x, t.p.y, { pad: PAD.A }); else if (t.kind === 'press' && !(mb & ML)) act(t.p.x, t.p.y, { mb: ML });
  btnUp(ML, t.p); pan.on = false;
};
cv0.addEventListener('pointerup', touchUp); cv0.addEventListener('pointercancel', e => { if (tch && e.pointerId === tch.id) { clearTimeout(tch.t); clearTimeout(tch.arm); tch = null; mb &= ~ML; press.delete(ML); pan.on = false; } });
cv0.addEventListener('touchstart', e => { if (live) e.preventDefault(); }, { passive: false });

/* ---------- нарисованный геймпад — рабочий ---------- */
const pad = $('pad'), dp = $('dpad'); let dpId = null;
for (const b of pad.querySelectorAll('button')) {
  const bit = +b.dataset.b, down = v => { b.classList.toggle('hit', v); if (v) { if (!live) { if (M) $('go').click(); return; } if (bit === PAD.Z && coarse && inBattle()) { icon(0); return; } padBits |= bit; tap(bit); } else padBits &= ~bit; };
  b.addEventListener('pointerdown', e => { e.preventDefault(); try { b.setPointerCapture(e.pointerId); } catch { /* уже отпустили */ } down(true); });
  for (const n of ['pointerup', 'pointercancel', 'lostpointercapture']) b.addEventListener(n, () => down(false));
  b.addEventListener('keydown', e => { if ((e.code === 'Space' || e.code === 'Enter') && !e.repeat) { e.preventDefault(); down(true); } }); b.addEventListener('keyup', () => down(false)); b.addEventListener('contextmenu', e => e.preventDefault());
}
const DIRS = PAD.UP | PAD.DOWN | PAD.LEFT | PAD.RIGHT;
const lean = b => { dp.firstElementChild.style.transform = b ? `perspective(300px) rotateX(${b & PAD.UP ? 12 : b & PAD.DOWN ? -12 : 0}deg) rotateY(${b & PAD.LEFT ? -12 : b & PAD.RIGHT ? 12 : 0}deg)` : ''; };
function light() { for (const b of pad.querySelectorAll('button')) b.classList.toggle('hit', !!(gpRaw & +b.dataset.b)); lean(gpRaw & DIRS); }      // нажали на своём — вдавилось и на нарисованном
const steer = e => { const r = dp.getBoundingClientRect(), x = (e.clientX - r.left) / r.width * 2 - 1, y = (e.clientY - r.top) / r.height * 2 - 1; let b = 0; if (Math.hypot(x, y) > .18) { if (x < -Math.abs(y) * .42) b |= PAD.LEFT; if (x > Math.abs(y) * .42) b |= PAD.RIGHT; if (y < -Math.abs(x) * .42) b |= PAD.UP; if (y > Math.abs(x) * .42) b |= PAD.DOWN; } if (b) want = null; padBits = (padBits & ~DIRS) | b; lean(b); };
dp.addEventListener('pointerdown', e => { e.preventDefault(); if (!live) { if (M) $('go').click(); return; } dpId = e.pointerId; try { dp.setPointerCapture(dpId); } catch { /* уже отпустили */ } steer(e); tap(padBits & DIRS); });
dp.addEventListener('pointermove', e => { if (e.pointerId === dpId) steer(e); });
for (const n of ['pointerup', 'pointercancel', 'lostpointercapture']) dp.addEventListener(n, () => { dpId = null; padBits &= ~DIRS; lean(0); });
pad.addEventListener('touchstart', e => e.preventDefault(), { passive: false });

/* ---------- книжка ---------- */
const kb = s => s.replace(/\[([^\]]+)\]/g, '<kbd>$1</kbd>');
const KEYS4 = [
  ['Выбрать бойца', 'левый щелчок; двойной берёт всех таких же', 'курсор на бойца и {A}', 'тап'],
  ['Взять рамкой', 'потянуть левой кнопкой', 'держать {A} и вести', 'подержать палец и потянуть'],
  ['Приказать', 'правый щелчок по земле, врагу или жиле', 'курсор на место или врага и {A}', 'тап по месту или по врагу'],
  ['Идти с боем', '[R] или [Z] отправит отряд к курсору', '{L} отправит отряд к курсору', 'Z, затем тап по цели'],
  ['Двигать карту', '[W] [A] [S] [D], край экрана, средняя кнопка', 'правый стик или край', 'потянуть одним пальцем'],
  ['Вся армия, герой', '[Q] или [X], [E] или [Y]', '{X} и {Y}', 'X и Y'],
  ['Значки приказов', 'щелчок или [1]–[8] по порядку', '{R}, крестовина, {A}', 'тап по значку'],
  ['Строить и нанимать', '[C], если никто не выбран; [Z] листает дома', '{R}, если никто не выбран; {L} листает дома', 'C; Z листает дома'],
  ['Умения другого героя', 'щелчок по его строке в составе отряда', '{L}, пока открыты значки', 'тап по его строке'],
  ['Мини-карта', 'щелчок — смотреть, правый — идти туда', '{R} и влево за значки: {A} — смотреть, {L} — идти туда с боем', 'тап'],
  ['Домой или к отряду', '[C] дважды', '{R} дважды', 'C дважды'],
  ['Отменить', '[Esc]', '{B}', 'B'],
  ['К событию, пауза', '[F] и [Enter]', '{M} и {S}', 'MODE и START']
];
function keysTable() { const n = GPN[gpKind]; $('keys').parentNode.classList.toggle('gp', !!gp); $('keys').innerHTML = KEYS4.map(r => `<tr><td>${r[0]}</td><td data-l="Мышь и клавиши">${kb(r[1])}</td><td data-l="Геймпад">${r[2].replace(/\{(.)\}/g, (_, k) => `<kbd>${n[k]}</kbd>`)}</td><td data-l="Палец">${r[3]}</td></tr>`).join(''); }
keysTable();
const pic = i => `<span class="pic" style="background-image:var(--sheet);background-size:1400% 600%;background-position:${(i % 14) / 13 * 100}% ${Math.floor(i / 14) / 5 * 100}%"></span>`;
$('rules').innerHTML = [
  [[0, 27, 18], 'Сначала накорми', 'Телеги сосут ихор из жил и возят в Куб. На ихор строят и нанимают, а от кухонь зависит, сколько едоков прокормит лагерь.'],
  [[3, 1, 5], 'Потом посчитай', 'Клинок и стрела режут лёгких. Против лат берите магию и ядра, против стен — осадные. До летающих достают стрелки и маги, но не мечи.'],
  [[54, 55, 57], 'Своих не бросай', 'Упавший герой ждёт помощи полминуты: подведите к нему бойца. Добычу с поля несите в котёл. Рецепты никто не записал, их надо открывать.']
].map(r => `<li><div class="row">${r[0].map(pic).join('')}</div><h3>${r[1]}</h3><p>${r[2]}</p></li>`).join('');
const face = i => `<span class="pic" style="background-image:var(--faces);background-size:400% 300%;background-position:${(i % 4) / 3 * 100}% ${Math.floor(i / 4) / 2 * 100}%"></span>`;
$('cast').innerHTML = [
  ['Велена Грош', 'Капитан вольной роты «Ржавые Псы». Скупа на слова, щедра на свинец.', 'Залп. За мной! Второе дыхание'],
  ['Жмых', 'Орк и повар. Ездит на свинье по кличке Отбивная. Это не имя, это план.', 'Горячее блюдо. Тесак. Кипяток'],
  ['Сэлие', 'Последняя, кто родился у эльфов за триста лет. Её берегли под стеклом. Она вышла.', 'Дождь стрел. Невидимость. Призыв'],
  ['Озрик Нуль', 'Архимаг, который не умеет колдовать. Всё остальное у него получается.', 'Молния. Турель. Щит'],
  ['Урга', 'Каган орков. Её продавали трижды. Потом она купила продавцов.', 'Боевой рёв. Цепи. Кровавая жатва'],
  ['Счетовод', 'Пришлый в водолазном колоколе. В каждой главе называет число. Оно убывает.', 'Вычитание. Сумма. Ноль'],
  ['Лоренц Вейль', 'Муж Велены и её стратег. Двенадцать лет в браке, всё помнит, плохо танцует.', 'Знает вас лучше вас'],
  ['Канцлер Агата', 'Правит Империей, печёт печенье, подписывает казни. Император сорок лет не возражает.', 'Верит, что наводит порядок'],
  ['Мамаша Гроб', 'Королева пиратов. Мужей хранит в банках, слово держит всухую.', 'Берёт долги и чужие флаги'],
  ['Аэльвин', 'Королева Двора. Помнит, как умирал бог. Двор тогда подавал вино.', 'Ничего не забывает'],
  ['Безротый', 'Пророк тех, кто выпил ихора лишнего. Молчит, и его слушают.', 'Не нападает первым'],
  ['«Вестник истины»', 'Газета Империи. Выходит после каждой главы и рассказывает, что вы сделали на самом деле.', 'Всегда права, даже вчера']
].map((r, i) => `<li>${face(i)}<div><h3>${r[0]}</h3><p>${r[1]}</p><small>${r[2]}</small></div></li>`).join('');
$('tales').innerHTML = [
  ['Референдум', 2, 'Степь спрашивают, хочет ли она под защиту. В бюллетене одно слово. Голосует и корова.', 'Красный помост с надписью «Да», прозрачная урна, караул, очередь из орков и корова у колодца'],
  ['Суд над дровосеком', 3, 'Лес судит старика за один дуб. Срок считают по кольцам, а их девятьсот.', 'Ночная поляна: судья в кресле с рогами, деревья с горящими глазами, старик и пень с топором'],
  ['Яма: бои без правил', 5, 'Должников выпускают на огра. Читает он по слогам, но бьёт без запинки.', 'Огр в очках читает красную книгу, рядом на лавке сидит должник'],
  ['Казино мёртвых мужей', 6, 'Рулетка Мамаши Гроб. Подсказывают мужья, все девять, из банок. Врать они разучились.', 'Рулетка с черепом, стопки монет и три головы в стеклянных банках'],
  ['Экзамен по магии', 7, 'Комиссия: ректор, глухой ректор и чучело ректора. У Озрика под столом спички, нитка и зеркальце.', 'Огненный дракон на стене аудитории, капитан держит спичку и зеркальце'],
  ['Отлёт по вторникам', 8, 'Пришлые шестьдесят лет сидят на чемоданах и ждут рейса домой. Сегодня вторник.', 'Восемь Пришлых в шляпах сидят рядом с капитаном под вывеской «Отлёт»'],
  ['Справка для войны', 9, 'Форма 7-В, «О допустимости взаимной гибели». Окон пять, работает одно. Овца занимала раньше.', 'Овца с медалью на ленте стоит перед портретом императора, старушка смотрит из окошка'],
  ['Перемирие', 10, 'Самая длинная ночь года, сорок шагов снега. На той стороне кто-то запевает.', 'Солдаты двух армий у ёлки со свечами между окопами, над ними сияние']
].map((r, i) => `<li><img src="${C.tales[i]}" width="640" height="176" alt="${r[3]}"><h3>${r[0]}</h3><p>${r[2]}</p><small>после главы ${r[1]}</small></li>`).join('');
const LANDS = [['Златоглав', 62, 30, 'Столица Империи. Император сорок лет не покидает трон: он умер на заседании о ценах на овёс.'], ['Чернокудрье', 30, 63, 'Лес эльфов. Густой, чёрный и растёт только в одну сторону, от Златоглава.'], ['Рёбра Мира', 140, 58, 'Красная степь орков. Из песка торчат белые арки высотой с башню. Геологи говорят, это известняк. Геологов в степи любят: сытные.'], ['Пятипалье', 158, 112, 'Пять мысов, луга, деревни. Война начинается здесь, в Мизинце, где сто сорок жителей и корова.'], ['Устье', 48, 96, 'Бухта пиратов. Белые скалы в ней ровные, как зубы.'], ['Хребет', 190, 24, 'Снежные перевалы, а над ними летающая скала магов. Девиз над воротами: «Мы предупреждали».'], ['Топи', 262, 74, 'Болота, где осели Пришлые. Извинились, платят налоги, чинят всё, кроме отношений.']];
$('map').innerHTML = LANDS.map(l => `<span style="left:${l[1] / 3.2}%;top:${l[2] / 1.6}%">${l[0]}</span>`).join(''); $('map').setAttribute('role', 'img'); $('map').setAttribute('aria-label', 'Карта материка: ' + LANDS.map(l => l[0]).join(', '));
$('lands').innerHTML = LANDS.map(l => `<div><dt>${l[0]}. </dt><dd>${l[3]}</dd></div>`).join('');
const N = ['Телега|Головорез|Мушкетёр|Лазутчик|Ветеран|Мортира|Лекарь|Дирижабль|Шлюп', 'Ихоровоз|Латник|Арбалетчик|Рыцарь|Паладин|Бомбарда|Инквизитор|Грифон|Галеон', 'Кровосос|Рубака|Метатель|Вепрь-всадник|Огр|Требуха|Шаман|Виверна|Драккар', 'Мотылёк|Танцующая|Лучница|Оленья стража|Древень|Цветок-баллиста|Друид|Стрекоза|Лебедь', 'Шагающий куб|Гомункул|Подмастерье|Ковёр|Голем|Катушка|Магистр|Дирижабль|Подлодка', 'Пиявка|Дрон|Плеватель|Скакун|Треножник|Споромёт|Телепат|Тарелка|Кальмар'];
$('armies').innerHTML = [['Ржавые Псы', 'Наёмники, разбойники, пираты. «Война — это когда платят»'], ['Империя Златоглав', 'Миротворческий корпус. «Мы не завоёвываем. Мы наводим порядок»'], ['Каганат Рёбер', 'Орки красной степи. «Платили за голову. Голову не уточнили»'], ['Двор Неувядающих', 'Эльфы Чернокудрья. «Мы помним. Мы подавали вино»'], ['Коллегиум', 'Маги и механики. «Мораль — погрешность измерения»'], ['Пришлые', 'Упали с неба, прижились. «У нас тоже был бог. Вкусный»']]
  .map((r, f) => `<div class="army"><div><h3>${r[0]}</h3><p>${r[1]}</p></div><ul>${N[f].split('|').map((n, k) => `<li>${pic(f * 9 + k)}${n}</li>`).join('')}</ul></div>`).join('');
$('bars').innerHTML = C.bars.map(b => `<div><span>${b[0]}</span><strong>${b[1]}</strong><i><b style="width:${b[2]}%"></b></i></div>`).join('');

/* ---------- включение ---------- */
function size() { const r = cv.getBoundingClientRect(), d = Math.min(window.devicePixelRatio || 1, 3), w = Math.max(320, Math.round(r.width * d)), h = Math.max(224, Math.round(r.width * d * .7)); if (cv.width !== w || cv.height !== h) { cv.width = w; cv.height = h; if (M && scr) scr.draw(fbuf, mode); } }
const ro = new ResizeObserver(size); ro.observe(cv0);
const io = new IntersectionObserver(es => { const v = es[es.length - 1].intersectionRatio; offstage = v < .3; if (offstage) { keyBits = 0; held.clear(); snd.clear(); } keepAwake(); }, { threshold: [0, .3, .6] }); io.observe(cv0);
for (const n of ['pointerdown', 'touchend', 'keydown']) document.addEventListener(n, () => { if (live && snd.ctx && snd.ctx.state !== 'running') snd.ctx.resume(); }, true);      // пад включил без звука — звук придёт с первым щелчком
document.addEventListener('visibilitychange', () => { hidden = document.hidden; if (hidden) { autosave(); keyBits = 0; held.clear(); if (snd.ctx) snd.ctx.suspend(); } else if (snd.ctx && live) snd.ctx.resume(); keepAwake(); });
addEventListener('pagehide', autosave);
$('vol').value = store.get('vol') ?? 80; $('oc').checked = store.get('oc') === '1'; $('ym').checked = store.get('ym') === '1'; { const s = store.get('sub'); if (s !== null) wantSubs = s === '1'; $('sub').checked = wantSubs; $('subs').hidden = !wantSubs; }
setMode(+(store.get('mode') ?? 0) % 3);

async function boot(hot) {
  if (typeof WebAssembly !== 'object') { $('warmt').textContent = 'Этому браузеру не хватает WebAssembly: лампы не загорятся.'; return; }
  const wasm = unpack($('wasm').textContent.trim()), parts = [...document.querySelectorAll('script.rom')].map(s => atob(s.textContent.trim())); rom = new Uint8Array(parts.reduce((n, s) => n + s.length, 0)); { let o = 0; for (const s of parts) { for (let i = 0; i < s.length; i++) rom[o + i] = s.charCodeAt(i); o += s.length; } }
  M = (await WebAssembly.instantiate(wasm, {})).instance.exports; mem8 = new Uint8Array(M.memory.buffer); mem8.set(rom, M.stage()); fbuf = new Uint8Array(M.memory.buffer, M.fb(), 320 * 224 * 4); pcm = new Int16Array(M.memory.buffer, M.pcm(), 8192);
  scr = makeScreen(cv0); if (scr.cv) cv = scr.cv; size(); cold(); on = true; document.body.classList.add('on');
  const s = store.get('auto'); let res = false; if (s && s.startsWith(C.hash + '|')) { resumeText = s.slice(C.hash.length + 1); res = thaw(resumeText); if (!res) { resumeText = null; cold(); } }
  if (res) { M.pad(0, 0); M.frame(); waiting = true; } else for (let i = 0; i < 900 && r16(C.mus_now) !== 1; i++) M.frame();                    // без звука докручиваем до заставки
  for (let i = 0; i < 90 && !res; i++) { M.ram_w16(C.tv_off, 1); M.frame(); } M.audio(4096); while (M.audio(4096) > 0) { /* немое кино */ }
  played = 0; scr.draw(fbuf, mode); glow(); plate(res); last = performance.now(); raf = requestAnimationFrame(tick);
  if (hot && hot.r && res) play(false).then(() => thaw(resumeText));
}
const h = window.claude && window.claude.hot; if (h && h.snapshot) h.snapshot(() => { autosave(); return { r: live ? 1 : 0 }; });
const run = d => boot(d).catch(e => { $('warmt').textContent = 'Не завелось: ' + e.message; });
if (h && h.ready) h.ready(run); else run(h && h.data);
window.ihor = { get m() { return M; }, C, state: () => ({ on, live, played, mode, want, fill: snd.fill, est, battle: M ? inBattle() : false, x: M ? r16(C.cur_x) : 0, y: M ? r16(C.cur_y) : 0 }) };
}
