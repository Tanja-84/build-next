// world.frag — GPU-бэкенд «Millennium», режим палитры (M9.2, ADR-0010).
// Пиксель — индекс палитры (как кадр SW8): тексель тайла → таблица тени и перекраски
// (palookup) по формуле Build: shade + глубина·factor/4096. Формулы текстурных координат —
// те же, что в sw8_render.c (draw_wall_column, plane_tex, draw_sky_column).
precision highp float;
precision highp int;
precision highp sampler2D;

uniform sampler2D u_planes;   // RGBA32F, 8 texel на плоскость
uniform sampler2D u_parts;    // RGBA32F, 4 texel на часть стены
uniform sampler2D u_atlas;    // R8: тайлы (столбец тайла — X атласа)
uniform sampler2D u_tiles;    // RGBA32F: тайл → (x, y, wlog, hlog) в атласе
uniform sampler2D u_lookup;   // R8 256 × (32·перекрасок): строка pal·32 + shade
uniform int   u_mode;
uniform vec3  u_cam;
uniform vec4  u_proj;         // focal, focal_y, cx, horizon
uniform vec4  u_size;         // W, H, near, far
uniform float u_cam_turns;    // угол взгляда в оборотах (BAM / 2^32)

in vec2  v_xy;
in float v_z;
in float v_f;
in float v_t;
flat in int v_id;
out vec4 o_color;

vec4 fetch(sampler2D s, int i) { return texelFetch(s, ivec2(i & 4095, i >> 12), 0); }

// «Ничьи» на границе текселя — как у SW8 (целые числа): U стены SW8 считает для колонки сразу —
// точная граница даёт следующий тексель (+TIE); V стены и координаты пола SW8 ведёт шагами с
// отброшенной дробью — значение чуть меньше точного (−TIE). Сверено --gpu-check: так совпадает
// больше всего пикселей (99,0 % в среднем по 42 видам).
const float TIE = 1.0 / 4096.0;

int texel(int pic, int u, int v)
{
    vec4 t = fetch(u_tiles, pic);
    int wl = int(t.z), hl = int(t.w);
    u &= (1 << wl) - 1;
    v &= (1 << hl) - 1;
    return int(texelFetch(u_atlas, ivec2(int(t.x) + u, int(t.y) + v), 0).r * 255.0 + 0.5);
}

int lookup(int pal, int shade, int idx)
{
    shade = clamp(shade, 0, 31);
    return int(texelFetch(u_lookup, ivec2(idx, pal * 32 + shade), 0).r * 255.0 + 0.5);
}

// тень по глубине, как bn_sw8i_shade: shade + ((depth_q8 >> 8)·factor >> 12)
int depth_shade(int shade, float factor)
{
    int d = int(floor(max(v_f, 0.0)));
    return shade + ((d * int(factor)) >> 12);
}

// небо — цилиндр (draw_sky_column): u — угол колонки, v — строка от горизонта
int sky(int pic, int pal, int shade, float xpan)
{
    vec4 t = fetch(u_tiles, pic);
    float tw = exp2(t.z), th = exp2(t.w);
    float x = gl_FragCoord.x, y = u_size.y - gl_FragCoord.y;          // центр пикселя, строки сверху
    float turns = u_cam_turns + atan(x - u_proj.z, u_proj.x) / 6.28318530718 + xpan / 65536.0;
    int u = int(floor(fract(turns) * 4.0 * tw));
    float v = th * 0.5 + (y - u_proj.w) * th / (2.4 * u_proj.y);
    int vi = int(clamp(floor(v), 0.0, th - 1.0));
    return lookup(pal, shade, texel(pic, u, vi));
}

void main()
{
    int idx;
    if (u_mode == 0) {
        vec4 p1 = fetch(u_planes, 8 * v_id + 1);   // x0, y0
        vec4 p2 = fetch(u_planes, 8 * v_id + 2);   // picnum, shade, pal, stat
        vec4 p3 = fetch(u_planes, 8 * v_id + 3);   // xpan, ypan, factor, портал
        vec4 p4 = fetch(u_planes, 8 * v_id + 4);   // ось U (выравнивание по стене), растяжение
        int pic = int(p2.x), shade = int(p2.y), pal = int(p2.z), stat = int(p2.w);
        if ((stat & 1) != 0) {
            idx = sky(pic, pal, shade, p3.x);
        } else {
            vec2 w = v_xy;
            if ((stat & 64) != 0) {                // BN_PLANE_ALIGN: оси от первой стены
                w -= p1.xy;
                w = vec2(w.x * p4.x + w.y * p4.y, (w.y * p4.x - w.x * p4.y) * p4.z);
            }
            float sc = (stat & 8) != 0 ? 8.0 : 16.0;   // BN_PLANE_DOUBLE
            vec2 t = w / sc;
            if ((stat & 4) != 0) t = t.yx;         // SWAPXY
            if ((stat & 16) != 0) t.x = -t.x;      // XFLIP
            if ((stat & 32) != 0) t.y = -t.y;      // YFLIP
            t += vec2(p3.x, p3.y) / 256.0;
            idx = lookup(pal, depth_shade(shade, p3.z), texel(pic, int(floor(t.x - TIE)), int(floor(t.y - TIE))));
        }
    } else {
        vec4 t1 = fetch(u_parts, 4 * v_id + 1);    // picnum, shade, pal, cstat
        vec4 t2 = fetch(u_parts, 4 * v_id + 2);    // xrepeat (своей стены), yrepeat, xpan, ypan
        vec4 t3 = fetch(u_parts, 4 * v_id + 3);    // zalign, factor, небо (1), плоскость неба
        int pic = int(t1.x), shade = int(t1.y), pal = int(t1.z), cstat = int(t1.w);
        if (t3.z > 0.5) {
            vec4 s2 = fetch(u_planes, 8 * int(t3.w) + 2), s3 = fetch(u_planes, 8 * int(t3.w) + 3);
            idx = sky(int(s2.x), int(s2.z), int(s2.y), s3.x);
        } else {
            vec4 ti = fetch(u_tiles, pic);
            float th = exp2(ti.w);
            int u = int(floor((v_t * t2.x * 8.0 * 256.0 + t2.z) / 256.0 + TIE));
            if ((cstat & 8) != 0) u = -u - 1;      // BN_WALL_XFLIP: ~u
            float v = (v_z - t3.x) * t2.y / 1024.0 + t2.w * th / 65536.0;
            if ((cstat & 256) != 0) v = -v;        // BN_WALL_YFLIP
            idx = lookup(pal, depth_shade(shade, t3.y), texel(pic, u, int(floor(v - TIE))));
        }
    }
    o_color = vec4(float(idx) / 255.0, 0.0, 0.0, 1.0);
    gl_FragDepth = clamp(v_f / u_size.w, 0.0, 1.0);
}
