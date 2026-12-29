/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.15                                                          *
 * Date      :  December 29, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "gc_stocksim.h"

#include <QDebug>
#include <QOpenGLContext>

#include <algorithm>
#include <cmath>

// Константы, которых в заголовках GL, с которыми собран Qt, может не быть.
#ifndef GL_PATCHES
    #define GL_PATCHES 0x000E
#endif
#ifndef GL_PATCH_VERTICES
    #define GL_PATCH_VERTICES 0x8E72
#endif
#ifndef GL_MAX_TESS_GEN_LEVEL
    #define GL_MAX_TESS_GEN_LEVEL 0x8E7E
#endif
#ifndef GL_DEPTH_COMPONENT32F
    #define GL_DEPTH_COMPONENT32F 0x8CAC
#endif
#ifndef GL_R32F
    #define GL_R32F 0x822E
#endif
#ifndef GL_RED
    #define GL_RED 0x1903
#endif
#ifndef GL_TEXTURE_COMPARE_MODE
    #define GL_TEXTURE_COMPARE_MODE 0x884C
#endif
#ifndef GL_POLYGON_OFFSET_FILL
    #define GL_POLYGON_OFFSET_FILL 0x8037
#endif

namespace GCode {

namespace {

constexpr int profileSamples = 256; // точек в таблице профиля инструмента
constexpr float burnDepth = 0.002f; // «глубина» следа лазера, мм: только чтобы пройти тест глубины
constexpr float leadStep = 0.025f;  // цена единицы шага резьбы в канале карты, мм

// Версия GLSL по контексту. У ES точность задаётся явно: у float фрагментного
// шейдера её по умолчанию нет, а mediump не хватает на координаты в миллиметрах.
QByteArray shaderHead(bool es, bool tessellation) {
    if(es)
        return QByteArray{tessellation ? "#version 320 es\n" : "#version 300 es\n"}
            + "precision highp float;\nprecision highp int;\nprecision highp sampler2D;\n";
    return tessellation ? "#version 400 core\n" : "#version 330\n";
}

// --- Рез: ход инструмента в карту глубин -----------------------------------

// Прямоугольник вокруг хода с запасом на радиус инструмента и полтекселя.
constexpr auto cutVertex = R"(
layout(location = 0) in vec2 aCorner; // вдоль хода 0..1, поперёк -1..+1
layout(location = 1) in vec4 aFrom;   // x, y, глубина, строка таблицы профиля
layout(location = 2) in vec4 aTo;     // x, y, глубина, радиус
layout(location = 3) in vec4 aColor;
layout(location = 4) in vec4 aAux;
uniform vec4 uRect; // x, y, 1/w, 1/h
uniform float uPad;
out vec2 vPos;
flat out vec4 vFrom;
flat out vec4 vTo;
flat out vec4 vColor;
flat out vec4 vAux;
void main() {
    vec2 a = aFrom.xy, b = aTo.xy;
    float reach = aTo.w + uPad;
    vec2 d = b - a;
    float len = length(d);
    vec2 u = len > 1e-6 ? d / len : vec2(1.0, 0.0);
    vec2 n = vec2(-u.y, u.x);
    vec2 p = mix(a - u * reach, b + u * reach, aCorner.x) + n * (aCorner.y * reach);
    vPos = p;
    vFrom = aFrom;
    vTo = aTo;
    vColor = aColor;
    vAux = aAux;
    gl_Position = vec4((p - uRect.xy) * uRect.zw * 2.0 - 1.0, 0.0, 1.0);
})";

// Глубина реза над текселем -- наибольшая по ходу от «глубина кончика минус
// высота профиля на расстоянии до оси». У хода без наклона она в ближайшей
// точке хода. У наклонного функция вогнутая (профиль не убывает и выпуклый,
// расстояние до оси выпукло по параметру), так что хватает троичного поиска на
// участке, с которого инструмент до текселя дотягивается.
//
// Кромка сглажена: тексель, через который проходит край фрезы, получает долю
// глубины по тому, насколько он накрыт. Иначе стенка в карте -- лесенка, а так
// её середина идёт по настоящему контуру и свет на ней ровный.
constexpr auto cutFragment = R"(
in vec2 vPos;
flat in vec4 vFrom;
flat in vec4 vTo;
flat in vec4 vColor;
flat in vec4 vAux;
uniform sampler2D uProfile;
uniform float uProfileSize;
uniform float uThickness;
uniform float uPad; // размер текселя, мм
layout(location = 0) out vec4 oColor;
layout(location = 1) out vec4 oAux;

float profile(float r) {
    float x = clamp(r / max(vTo.w, 1e-6), 0.0, 1.0) * (uProfileSize - 1.0);
    float i = floor(x);
    int row = int(vFrom.w + 0.5);
    float h0 = texelFetch(uProfile, ivec2(int(i), row), 0).r;
    float h1 = texelFetch(uProfile, ivec2(int(min(i + 1.0, uProfileSize - 1.0)), row), 0).r;
    return mix(h0, h1, x - i);
}

float reach(float t) {
    return mix(vFrom.z, vTo.z, t) - profile(distance(vPos, mix(vFrom.xy, vTo.xy, t)));
}

void main() {
    vec2 a = vFrom.xy, ab = vTo.xy - vFrom.xy;
    float radius = vTo.w + uPad * 0.5; // с полосой сглаживания
    float len2 = dot(ab, ab);
    float depth, gap;                  // gap -- расстояние до хода в плане
    if(len2 < 1e-10) { // врезание на месте
        gap = distance(vPos, a);
        if(gap > radius) discard;
        depth = max(vFrom.z, vTo.z) - profile(gap);
    } else {
        float tc = dot(vPos - a, ab) / len2; // ближайшая точка прямой хода
        vec2 off = vPos - (a + ab * tc);
        float h2 = dot(off, off);
        if(h2 > radius * radius) discard;
        float span = sqrt((radius * radius - h2) / len2);
        float t0 = max(tc - span, 0.0), t1 = min(tc + span, 1.0);
        if(t0 > t1) discard;
        gap = distance(vPos, a + ab * clamp(tc, 0.0, 1.0));
        if(abs(vTo.z - vFrom.z) < 1e-6) {
            depth = reach(clamp(tc, 0.0, 1.0));
        } else {
            depth = max(reach(t0), reach(t1));
            for(int i = 0; i < 14; ++i) {
                float m0 = mix(t0, t1, 1.0 / 3.0), m1 = mix(t0, t1, 2.0 / 3.0);
                float r0 = reach(m0), r1 = reach(m1);
                depth = max(depth, max(r0, r1));
                if(r0 < r1) t0 = m0; else t1 = m1;
            }
        }
    }
    int flags = int(vAux.g * 255.0 + 0.5);
    // Холостой ход вплотную к уже снятому -- не врезание: без запаса округление
    // красило бы стенки готовых пазов.
    if((flags & 1) != 0) depth -= 0.002;
    depth = min(depth, uThickness) * clamp((vTo.w - gap) / uPad + 0.5, 0.0, 1.0);
    if(depth <= 0.0) discard;
    gl_FragDepth = 1.0 - clamp(depth / uThickness, 0.0, 1.0);
    oColor = vColor;
    oAux = vAux;
})";

// --- Показ -----------------------------------------------------------------

// Общее для всех ступеней показа: карты и место точки грани.
constexpr auto mapFunctions = R"(
uniform sampler2D uTopDepth;
uniform sampler2D uBotDepth;
uniform vec2 uMapSize;
uniform vec4 uRect; // x, y, w, h
uniform float uThickness;
uniform int uFace;  // 0 -- верх, 1 -- низ, 2 -- торцы

// Глубина реза, мм. Выборка билинейная своя: текстуру глубины ES не фильтрует.
float cutDepth(sampler2D map, vec2 uv) {
    vec2 x = uv * uMapSize - 0.5;
    vec2 f = fract(x);
    ivec2 i = ivec2(floor(x));
    ivec2 hi = ivec2(uMapSize) - 1;
    float a = texelFetch(map, clamp(i, ivec2(0), hi), 0).r;
    float b = texelFetch(map, clamp(i + ivec2(1, 0), ivec2(0), hi), 0).r;
    float c = texelFetch(map, clamp(i + ivec2(0, 1), ivec2(0), hi), 0).r;
    float d = texelFetch(map, clamp(i + ivec2(1, 1), ivec2(0), hi), 0).r;
    return (1.0 - mix(mix(a, b, f.x), mix(c, d, f.x), f.y)) * uThickness;
}

// Точка грани: верх опускается на свой рез, низ поднимается, и ни один не
// заходит за другой -- у сквозного реза они сходятся; open -- сошлись ли.
vec3 place(vec2 uv, float w, out float open) {
    vec2 xy = uRect.xy + uv * uRect.zw;
    open = 0.0;
    if(uFace == 2) return vec3(xy, w < 0.5 ? 0.0 : -uThickness);
    float dt = cutDepth(uTopDepth, uv), db = cutDepth(uBotDepth, uv);
    open = dt + db >= uThickness - 1e-4 ? 1.0 : 0.0;
    return vec3(xy, uFace == 0 ? -min(dt, uThickness - db) : -uThickness + min(db, uThickness - dt));
}
)";

constexpr auto gridVertex = R"(
layout(location = 0) in vec3 aPos; // u, v и у торца -- верх (0) или низ (1)
uniform mat4 uMvp;
out vec3 vWorld;
out vec2 vUv;
out float vOpen;
out float vStride; // шаг сетки в текселях карты
uniform vec2 uPatches;
void main() {
    vUv = aPos.xy;
    vStride = uMapSize.x / uPatches.x;
    vWorld = place(aPos.xy, aPos.z, vOpen);
    gl_Position = uMvp * vec4(vWorld, 1.0);
})";

constexpr auto tessVertex = R"(
layout(location = 0) in vec3 aPos;
out vec3 tPos;
void main() { tPos = aPos; })";

// Размах глубин по патчам: в каждой клетке -- наименьшая и наибольшая глубина
// верхней карты (r, g) и нижней (b, a) над патчем с каймой в пару текселей.
constexpr auto reduceVertex = R"(
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
})";

constexpr auto reduceFragment = R"(
uniform sampler2D uTopDepth;
uniform sampler2D uBotDepth;
uniform vec2 uMapSize;
uniform vec2 uPatches;
layout(location = 0) out vec4 oRange;
void main() {
    vec2 cell = floor(gl_FragCoord.xy);
    ivec2 lo = max(ivec2(floor(cell / uPatches * uMapSize)) - 2, ivec2(0));
    ivec2 hi = min(ivec2(ceil((cell + 1.0) / uPatches * uMapSize)) + 1, ivec2(uMapSize) - 1);
    vec4 range = vec4(1.0, 0.0, 1.0, 0.0);
    for(int y = lo.y; y <= hi.y; ++y)
        for(int x = lo.x; x <= hi.x; ++x) {
            float t = texelFetch(uTopDepth, ivec2(x, y), 0).r;
            float b = texelFetch(uBotDepth, ivec2(x, y), 0).r;
            range = vec4(min(range.x, t), max(range.y, t), min(range.z, b), max(range.w, b));
        }
    oRange = range;
})";

// Разбиение патча. Плоский патч (глубина под ним одна) остаётся одним
// четырёхугольником; патч с рельефом дробится по экранной длине рёбер до
// полутора пикселей на отрезок -- стенки резов выходят гладкими, а треугольники
// не тратятся на ровную медь. Общее ребро соседи делят одинаково (мелко, если
// рельеф хотя бы у одного), щелей нет. Патч целиком за кадром отбрасывается.
constexpr auto tessControl = R"(
layout(vertices = 4) out;
in vec3 tPos[];
out vec3 tcPos[];
uniform mat4 uMvp;
uniform vec2 uViewport;
uniform float uMaxLevel;
uniform sampler2D uRelief;
uniform vec2 uPatches;

vec4 clipAt(vec3 p, float z) { return uMvp * vec4(uRect.xy + p.xy * uRect.zw, z, 1.0); }

bool relief(ivec2 cell) {
    vec4 range = texelFetch(uRelief, clamp(cell, ivec2(0), ivec2(uPatches) - 1), 0);
    return range.y > range.x || range.w > range.z;
}

float edge(vec4 a, vec4 b, bool fine) {
    if(!fine) return 1.0;
    if(a.w < 1e-4 || b.w < 1e-4) return uMaxLevel;
    vec2 pa = a.xy / a.w * uViewport * 0.5, pb = b.xy / b.w * uViewport * 0.5;
    return clamp(distance(pa, pb) / 1.5, 1.0, uMaxLevel);
}

void main() {
    tcPos[gl_InvocationID] = tPos[gl_InvocationID];
    if(gl_InvocationID != 0) return;
    float l0 = 1.0, l1 = 1.0, l2 = 1.0, l3 = 1.0, i0 = 1.0, i1 = 1.0;
    if(uFace != 2) {
        vec4 top[4], bot[4];
        for(int i = 0; i < 4; ++i) {
            top[i] = clipAt(tPos[i], 0.0);
            bot[i] = clipAt(tPos[i], -uThickness);
        }
        bool left = true, right = true, below = true, above = true;
        for(int i = 0; i < 4; ++i) {
            float wt = abs(top[i].w) * 1.1, wb = abs(bot[i].w) * 1.1;
            left = left && top[i].x < -wt && bot[i].x < -wb;
            right = right && top[i].x > wt && bot[i].x > wb;
            below = below && top[i].y < -wt && bot[i].y < -wb;
            above = above && top[i].y > wt && bot[i].y > wb;
        }
        ivec2 cell = ivec2((tPos[0].xy + tPos[2].xy) * 0.5 * uPatches);
        bool own = relief(cell);
        bool f0 = own || relief(cell + ivec2(-1, 0)), f1 = own || relief(cell + ivec2(0, -1));
        bool f2 = own || relief(cell + ivec2(1, 0)), f3 = own || relief(cell + ivec2(0, 1));
        if(left || right || below || above) {
            l0 = l1 = l2 = l3 = 0.0;
        } else if(uFace == 0) {
            l0 = edge(top[0], top[3], f0); l1 = edge(top[0], top[1], f1);
            l2 = edge(top[1], top[2], f2); l3 = edge(top[3], top[2], f3);
            i0 = max(edge(top[0], top[1], own), edge(top[3], top[2], own));
            i1 = max(edge(top[0], top[3], own), edge(top[1], top[2], own));
        } else {
            l0 = edge(bot[0], bot[3], f0); l1 = edge(bot[0], bot[1], f1);
            l2 = edge(bot[1], bot[2], f2); l3 = edge(bot[3], bot[2], f3);
            i0 = max(edge(bot[0], bot[1], own), edge(bot[3], bot[2], own));
            i1 = max(edge(bot[0], bot[3], own), edge(bot[1], bot[2], own));
        }
    }
    gl_TessLevelOuter[0] = l0;
    gl_TessLevelOuter[1] = l1;
    gl_TessLevelOuter[2] = l2;
    gl_TessLevelOuter[3] = l3;
    gl_TessLevelInner[0] = i0;
    gl_TessLevelInner[1] = i1;
})";

constexpr auto tessEvaluation = R"(
layout(quads, equal_spacing, ccw) in;
in vec3 tcPos[];
uniform mat4 uMvp;
out vec3 vWorld;
out vec2 vUv;
out float vOpen;
out float vStride; // шаг разбиения в текселях карты
uniform vec2 uPatches;
void main() {
    vStride = uMapSize.x / uPatches.x / max(min(gl_TessLevelInner[0], gl_TessLevelInner[1]), 1.0);
    // Вершина на общем ребре должна выйти у обоих соседей бит в бит: на стенке
    // реза разница в последнем разряде -- уже волосяная щель. Поэтому веса
    // углов явные (на ребре два из них -- точные нули), а вычисление -- precise:
    // без слияния умножения со сложением, которое округляет иначе.
    float tx = gl_TessCoord.x, ty = gl_TessCoord.y;
    precise vec3 p = tcPos[0] * ((1.0 - tx) * (1.0 - ty)) + tcPos[1] * (tx * (1.0 - ty))
                   + tcPos[2] * (tx * ty) + tcPos[3] * ((1.0 - tx) * ty);
    vUv = p.xy;
    vWorld = place(p.xy, p.z, vOpen);
    gl_Position = uMvp * vec4(vWorld, 1.0);
})";

// Цвет точки. Грань, что смотрит вверх или вниз, красится и освещается по
// карте, а не по сетке: рельеф мельче ячейки сетки виден всё равно. Стенка --
// по своей высоте: полоска меди у грани, ниже текстолит.
constexpr auto showFragment = R"(
in vec3 vWorld;
in vec2 vUv;
in float vOpen;
in float vStride;
uniform sampler2D uTopColor;
uniform sampler2D uBotColor;
uniform sampler2D uTopAux;
uniform sampler2D uBotAux;
uniform vec4 uEye; // w = 1: точка камеры (перспектива); w = 0: направление на камеру (параллельная проекция)
uniform float uCopper;
uniform vec3 uCopperColor;
uniform vec3 uSubstrateColor;
uniform vec3 uAlarmColor;
uniform int uByProgram;
layout(location = 0) out vec4 oColor;

// Куда смотрит стенка реза -- по наклону карты в окрестности точки. Сама стенка
// в сетке ступенчатая: по её треугольникам свет ложился бы полосами.
// Окрестность -- 7 x 7 выборок с шагом в размер треугольника сетки: стенка
// нарисована наклонной на всю его ширину, и точка на ней может стоять от
// настоящего края реза на столько же.
vec2 wallSide(sampler2D map, vec2 uv, int stride) {
    ivec2 c = ivec2(uv * uMapSize), hi = ivec2(uMapSize) - 1;
    vec2 g = vec2(0.0);
    for(int j = -3; j <= 3; ++j)
        for(int i = -3; i <= 3; ++i)
            g += vec2(float(i), float(j)) * texelFetch(map, clamp(c + ivec2(i, j) * stride, ivec2(0), hi), 0).r;
    return -g; // в карте лежит 1 - глубина: стенка смотрит туда, где глубже
}

void main() {
    float dt = cutDepth(uTopDepth, vUv), db = cutDepth(uBotDepth, vUv);
    float zTop = -dt, zBot = -uThickness + db;
    // В параллельной проекции лучи зрения параллельны: считать их от точки камеры
    // нельзя, иначе вблизи на стенках появляются пятна, как от лампы у самой платы.
    vec3 view = normalize(uEye.xyz - vWorld * uEye.w);
    vec3 ng = normalize(cross(dFdx(vWorld), dFdy(vWorld)));
    if(dot(ng, view) < 0.0) ng = -ng;

    vec3 n = ng;
    float z = vWorld.z;
    bool wall = true;
    if(uFace == 2) {
        if(z > zTop + 1e-4 || z < zBot - 1e-4) discard;
    } else {
        // Дно сквозного реза -- треугольники, у которых насквозь все три
        // вершины. По карте в самой точке отбрасывать нельзя: у треугольника
        // стенки она насквозь уже за её краем, и стенка висела бы бахромой.
        if(vOpen > 0.999) discard;
        // Наклон поверхности -- по самой карте, а не по треугольнику сетки:
        // так свет не зависит от того, как грань разбита.
        vec2 e = 1.0 / uMapSize;
        vec2 mm = uRect.zw * e * 2.0;
        vec2 g;
        if(uFace == 0)
            g = vec2(cutDepth(uTopDepth, vUv + vec2(e.x, 0.0)) - cutDepth(uTopDepth, vUv - vec2(e.x, 0.0)),
                     cutDepth(uTopDepth, vUv + vec2(0.0, e.y)) - cutDepth(uTopDepth, vUv - vec2(0.0, e.y))) / mm;
        else
            g = vec2(cutDepth(uBotDepth, vUv + vec2(e.x, 0.0)) - cutDepth(uBotDepth, vUv - vec2(e.x, 0.0)),
                     cutDepth(uBotDepth, vUv + vec2(0.0, e.y)) - cutDepth(uBotDepth, vUv - vec2(0.0, e.y))) / mm;
        float up = uFace == 0 ? 1.0 : -1.0;
        float slope = length(g);
        // Стенка -- круче 60..70 градусов; переход плавный, иначе конус с углом
        // у самого порога шёл бы рябью.
        bool steep = abs(ng.z) <= 0.5;
        float w = steep ? 1.0 : smoothstep(1.5, 3.0, slope);
        vec2 dir = slope > 1e-6 ? g / slope : vec2(0.0);
        if(w > 0.0) {
            int stride = int(max(1.0, ceil(vStride * 0.75)));
            vec2 side = uFace == 0 ? wallSide(uTopDepth, vUv, stride) : wallSide(uBotDepth, vUv, stride);
            float len = length(side);
            // На гребне и в узкой канавке окрестность видит обе стенки сразу, и
            // её наклон выходит слабым против наклона в самой точке (у одной
            // стенки высотой h он около 42 h): там верим точке.
            bool sure = len * uThickness > 20.0 * slope * uRect.z / uMapSize.x;
            if(len > 1e-6 && (slope <= 1e-6 || sure)) {
                side /= len;
                vec2 blend = mix(dir, side, w);
                dir = dot(blend, blend) > 1e-6 ? normalize(blend) : side;
            } else if(slope <= 1e-6 && dot(ng.xy, ng.xy) > 1e-12) {
                dir = normalize(ng.xy);
            }
        }
        if(slope > 1e-6) n = normalize(vec3(dir * slope, up));
        else if(steep && dot(dir, dir) > 0.5) n = vec3(dir, 0.0);
        else n = vec3(0.0, 0.0, up);
        wall = w > 0.5;
        z = mix(uFace == 0 ? zTop : zBot, vWorld.z, w);
    }

    vec3 color = (-z < uCopper + 1e-5 || z + uThickness < uCopper + 1e-5) ? uCopperColor : uSubstrateColor;

    // Кто снял материал: на грани -- свой тексель, у стенки -- сосед со стороны пустоты.
    vec4 aux = vec4(0.0), program = vec4(0.0);
    if(uFace != 2) {
        ivec2 hi = ivec2(uMapSize) - 1;
        vec2 shift = wall && dot(n.xy, n.xy) > 1e-6 ? normalize(n.xy) * 1.5 / uMapSize : vec2(0.0);
        int tries = wall ? 4 : 1;
        for(int k = 0; k < tries; ++k) {
            ivec2 t = clamp(ivec2((vUv + shift * float(k)) * uMapSize), ivec2(0), hi);
            if(uFace == 0) {
                aux = texelFetch(uTopAux, t, 0);
                program = texelFetch(uTopColor, t, 0);
            } else {
                aux = texelFetch(uBotAux, t, 0);
                program = texelFetch(uBotColor, t, 0);
            }
            if(aux.a > 0.5) break;
        }
    }
    if(aux.a > 0.5) {
        int flags = int(aux.g * 255.0 + 0.5);
        if(uByProgram != 0) color = program.rgb;
        if((flags & 2) != 0) color *= 0.4;        // след лазера
        if((flags & 1) != 0) color = uAlarmColor; // холостой ход сквозь материал
        if(wall && (flags & 4) != 0) {            // витки резьбы
            float lead = aux.r * 255.0 * 0.025;
            float pitch = lead / max(aux.b * 255.0, 1.0);
            if(pitch > 1e-3) {
                // Правая резьба поднимается против часовой, если смотреть сверху.
                float hand = (flags & 8) != 0 ? 1.0 : -1.0;
                float phase = fract((vWorld.z + hand * lead * atan(n.y, n.x) / 6.2831853) / pitch);
                color *= 0.5 + 0.5 * abs(phase * 2.0 - 1.0);
                n = normalize(n + vec3(0.0, 0.0, phase < 0.5 ? 0.7 : -0.7));
            }
        }
    }

    vec3 light = normalize(view + vec3(0.25, 0.35, 0.2));
    oColor = vec4(color * (0.35 + 0.65 * abs(dot(n, light))), 1.0);
})";

QVector3D rgb(const QColor& c) { return {float(c.redF()), float(c.greenF()), float(c.blueF())}; }

} // namespace

struct StockSim::Instance {
    float from[4];
    float to[4];
    quint8 color[4];
    quint8 aux[4];
};

StockSim::StockSim() = default;

StockSim::~StockSim() = default; // ресурсы GL отдаёт destroy(): здесь контекста уже может не быть

StockSim::Level StockSim::init(bool tessellation) {
    level_ = None;
    const QOpenGLContext* context = QOpenGLContext::currentContext();
    if(!context) return level_;
    initializeOpenGLFunctions();

    es_ = context->isOpenGLES();
    const QSurfaceFormat format = context->format();
    const auto version = std::pair{format.majorVersion(), format.minorVersion()};
    // Нужны текстура глубины в FBO, выборка в вершинном шейдере, gl_FragDepth
    // и instancing: OpenGL 3.3 или ES 3.0. Тесселяция -- с OpenGL 4.0 и ES 3.2.
    if(es_ ? version.first < 3 : version < std::pair{3, 3}) return level_;
    tessellation = tessellation && version >= (es_ ? std::pair{3, 2} : std::pair{4, 0});

    if(tessellation && buildPrograms(true)) {
        GLint maxLevel{64};
        glGetIntegerv(GL_MAX_TESS_GEN_LEVEL, &maxLevel);
        maxTessLevel_ = float(std::min(maxLevel, 64));
        level_ = Tessellation;
    } else if(buildPrograms(false)) {
        level_ = Grid;
    }
    if(level_ == None) return level_;

    cutVao_.create();
    reduceVao_.create();
    meshVao_.create();
    wallVao_.create();
    cornerBuffer_.create();
    instanceBuffer_.create();
    meshBuffer_.create();
    meshIndex_.create();
    wallBuffer_.create();

    { // прямоугольник хода и поэкземплярные атрибуты
        QOpenGLVertexArrayObject::Binder binder{&cutVao_};
        static constexpr float corners[]{0.f, -1.f, 1.f, -1.f, 0.f, 1.f, 1.f, 1.f};
        cornerBuffer_.bind();
        cornerBuffer_.allocate(corners, sizeof(corners));
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        instanceBuffer_.bind();
        instanceBuffer_.setUsagePattern(QOpenGLBuffer::StreamDraw);
        constexpr GLsizei stride = sizeof(Instance);
        const auto at = [](size_t offset) { return reinterpret_cast<const void*>(offset); };
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, stride, at(offsetof(Instance, from)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, at(offsetof(Instance, to)));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, at(offsetof(Instance, color)));
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, at(offsetof(Instance, aux)));
        for(GLuint location{1}; location <= 4; ++location) glVertexAttribDivisor(location, 1);
        instanceBuffer_.release();
    }

    mapsDirty_ = toolsDirty_ = meshDirty_ = clear_ = true;
    return level_;
}

bool StockSim::buildPrograms(bool tessellation) {
    cutProgram_.removeAllShaders();
    showProgram_.removeAllShaders();
    const QByteArray head = shaderHead(es_, tessellation);
    auto add = [&head](QOpenGLShaderProgram& program, QOpenGLShader::ShaderType type, std::initializer_list<const char*> parts) {
        QByteArray source = head;
        for(const char* part: parts) source += part;
        return program.addShaderFromSourceCode(type, source);
    };

    bool ok = add(cutProgram_, QOpenGLShader::Vertex, {cutVertex})
        && add(cutProgram_, QOpenGLShader::Fragment, {cutFragment})
        && cutProgram_.link();
    reduceProgram_.removeAllShaders();
    if(tessellation)
        ok = ok
            && add(reduceProgram_, QOpenGLShader::Vertex, {reduceVertex})
            && add(reduceProgram_, QOpenGLShader::Fragment, {reduceFragment})
            && reduceProgram_.link()
            && add(showProgram_, QOpenGLShader::Vertex, {tessVertex})
            && add(showProgram_, QOpenGLShader::TessellationControl, {mapFunctions, tessControl})
            && add(showProgram_, QOpenGLShader::TessellationEvaluation, {mapFunctions, tessEvaluation});
    else
        ok = ok && add(showProgram_, QOpenGLShader::Vertex, {mapFunctions, gridVertex});
    ok = ok && add(showProgram_, QOpenGLShader::Fragment, {mapFunctions, showFragment}) && showProgram_.link();
    if(!ok)
        qWarning() << "GCode::StockSim: shaders" << (tessellation ? "(tessellation)" : "(grid)")
                   << "failed:" << cutProgram_.log() << reduceProgram_.log() << showProgram_.log();
    return ok;
}

void StockSim::destroy() {
    if(level_ == None) return;
    destroyMaps();
    if(profileTex_) glDeleteTextures(1, &profileTex_);
    profileTex_ = 0;
    cornerBuffer_.destroy();
    instanceBuffer_.destroy();
    meshBuffer_.destroy();
    meshIndex_.destroy();
    wallBuffer_.destroy();
    cutVao_.destroy();
    reduceVao_.destroy();
    meshVao_.destroy();
    wallVao_.destroy();
    cutProgram_.removeAllShaders();
    reduceProgram_.removeAllShaders();
    showProgram_.removeAllShaders();
    level_ = None;
}

void StockSim::setStock(const Stock& stock, int resolution) {
    resolution = std::clamp(resolution, 64, 16384);
    if(stock == stock_ && resolution == resolution_) return;
    stock_ = stock;
    resolution_ = resolution;
    mapsDirty_ = meshDirty_ = true;
    clear();
}

void StockSim::setTools(std::vector<Cutter> cutters) {
    cutters_ = std::move(cutters);
    toolsDirty_ = true;
}

void StockSim::clear() {
    queue_[Top].clear();
    queue_[Bottom].clear();
    clear_ = true;
}

void StockSim::cut(std::span<const Sweep> sweeps) {
    for(const Sweep& sweep: sweeps)
        queue_[sweep.side == Bottom ? Bottom : Top].push_back(sweep);
}

void StockSim::destroyMaps() {
    for(Map& map: maps_) {
        if(map.fbo) glDeleteFramebuffers(1, &map.fbo);
        for(GLuint* texture: {&map.depth, &map.color, &map.aux})
            if(*texture) glDeleteTextures(1, texture);
        map = {};
    }
    if(reliefFbo_) glDeleteFramebuffers(1, &reliefFbo_);
    if(reliefTex_) glDeleteTextures(1, &reliefTex_);
    reliefFbo_ = reliefTex_ = 0;
}

void StockSim::createMaps() {
    destroyMaps();
    mapSize_ = {};
    texel_ = 0.0;
    if(stock_.rect.isEmpty() || stock_.thickness <= 0.0) return;

    GLint limit{2048};
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
    const int longSide = std::min(resolution_, int(limit));
    const double width = stock_.rect.width(), height = stock_.rect.height();
    texel_ = std::max(width, height) / longSide;
    mapSize_ = {std::max(16, int(std::ceil(width / texel_))), std::max(16, int(std::ceil(height / texel_)))};

    auto texture = [this](GLint internal, GLenum format, GLenum type) {
        GLuint id{};
        glGenTextures(1, &id);
        glBindTexture(GL_TEXTURE_2D, id);
        glTexImage2D(GL_TEXTURE_2D, 0, internal, mapSize_.width(), mapSize_.height(), 0, format, type, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        return id;
    };

    for(Map& map: maps_) {
        map.depth = texture(GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT, GL_FLOAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_NONE);
        map.color = texture(GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE);
        map.aux = texture(GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE);
        glGenFramebuffers(1, &map.fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, map.fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, map.color, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, map.aux, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, map.depth, 0);
        static constexpr GLenum buffers[]{GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        glDrawBuffers(2, buffers);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            qWarning() << "GCode::StockSim: depth map framebuffer is incomplete";
            destroyMaps();
            mapSize_ = {};
            break;
        }
    }

    // Число клеток сетки по сторонам: у тесселяции -- редкие патчи.
    if(!mapSize_.isEmpty()) {
        const int longCells = level_ == Tessellation ? 64 : std::min(1024, std::max(mapSize_.width(), mapSize_.height()));
        const double scale = double(longCells) / std::max(mapSize_.width(), mapSize_.height());
        patches_ = {std::max(1, int(std::lround(mapSize_.width() * scale))), std::max(1, int(std::lround(mapSize_.height() * scale)))};
    }
    if(!mapSize_.isEmpty() && level_ == Tessellation) {
        glGenTextures(1, &reliefTex_);
        glBindTexture(GL_TEXTURE_2D, reliefTex_);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, patches_.width(), patches_.height(), 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1, &reliefFbo_);
        glBindFramebuffer(GL_FRAMEBUFFER, reliefFbo_);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, reliefTex_, 0);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            qWarning() << "GCode::StockSim: relief framebuffer is incomplete";
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    clear_ = reliefDirty_ = true;
}

// Размах глубин по патчам -- после каждого реза, одним проходом.
void StockSim::reduce() {
    if(level_ != Tessellation || !reliefDirty_ || !reliefFbo_) return;
    reliefDirty_ = false;
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glBindFramebuffer(GL_FRAMEBUFFER, reliefFbo_);
    glViewport(0, 0, patches_.width(), patches_.height());
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, maps_[Bottom].depth);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, maps_[Top].depth);
    reduceProgram_.bind();
    reduceProgram_.setUniformValue("uTopDepth", 0);
    reduceProgram_.setUniformValue("uBotDepth", 1);
    reduceProgram_.setUniformValue("uMapSize", QVector2D{float(mapSize_.width()), float(mapSize_.height())});
    reduceProgram_.setUniformValue("uPatches", QVector2D{float(patches_.width()), float(patches_.height())});
    {
        QOpenGLVertexArrayObject::Binder binder{&reduceVao_};
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    reduceProgram_.release();
    glDepthMask(GL_TRUE);
}

void StockSim::uploadTools() {
    toolsDirty_ = false;
    profileRows_ = int(std::max<size_t>(cutters_.size(), 1));
    std::vector<float> table(size_t(profileRows_) * profileSamples, 0.f);
    for(size_t row{}; row < cutters_.size(); ++row) {
        const std::vector<float>& profile = cutters_[row].profile;
        if(profile.empty()) continue;
        // Таблица инструмента может быть другой длины -- пересчитываем на свою.
        for(int i{}; i < profileSamples; ++i) {
            const double x = double(i) / (profileSamples - 1) * (profile.size() - 1);
            const size_t lo = size_t(x), hi = std::min(lo + 1, profile.size() - 1);
            table[row * profileSamples + i] = float(profile[lo] + (profile[hi] - profile[lo]) * (x - double(lo)));
        }
    }
    if(!profileTex_) glGenTextures(1, &profileTex_);
    glBindTexture(GL_TEXTURE_2D, profileTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, profileSamples, profileRows_, 0, GL_RED, GL_FLOAT, table.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
}

// Сетка граней: у тесселяции -- редкие патчи (дробит их видеокарта), иначе --
// треугольники с шагом в несколько текселей. И четыре торца.
void StockSim::buildMesh() {
    meshDirty_ = false;
    meshIndices_ = 0;
    if(mapSize_.isEmpty()) return;

    const bool patches = level_ == Tessellation;
    const int nx = patches_.width(), ny = patches_.height();

    std::vector<float> vertices;
    vertices.reserve(size_t(nx + 1) * (ny + 1) * 3);
    for(int j{}; j <= ny; ++j)
        for(int i{}; i <= nx; ++i)
            vertices.insert(vertices.end(), {float(i) / nx, float(j) / ny, 0.f});

    std::vector<quint32> indices;
    indices.reserve(size_t(nx) * ny * (patches ? 4 : 6));
    for(int j{}; j < ny; ++j)
        for(int i{}; i < nx; ++i) {
            const quint32 a = quint32(j * (nx + 1) + i), b = a + 1, c = b + quint32(nx + 1), d = a + quint32(nx + 1);
            if(patches) indices.insert(indices.end(), {a, b, c, d});
            else indices.insert(indices.end(), {a, b, c, a, c, d});
        }
    meshIndices_ = int(indices.size());

    {
        QOpenGLVertexArrayObject::Binder binder{&meshVao_};
        meshBuffer_.bind();
        meshBuffer_.allocate(vertices.data(), int(vertices.size() * sizeof(float)));
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
        meshIndex_.bind(); // привязка индексов запоминается в VAO
        meshIndex_.allocate(indices.data(), int(indices.size() * sizeof(quint32)));
    }
    meshIndex_.release();

    // Торцы: u, v края и признак «низ».
    static constexpr float edges[4][4]{{0, 0, 1, 0}, {1, 0, 1, 1}, {1, 1, 0, 1}, {0, 1, 0, 0}};
    std::vector<float> walls;
    for(const auto& [u0, v0, u1, v1]: edges) {
        const float quad[4][3]{{u0, v0, 0.f}, {u1, v1, 0.f}, {u1, v1, 1.f}, {u0, v0, 1.f}};
        for(const int k: patches ? std::initializer_list<int>{0, 1, 2, 3} : std::initializer_list<int>{0, 1, 2, 0, 2, 3})
            walls.insert(walls.end(), std::begin(quad[k]), std::end(quad[k]));
    }
    {
        QOpenGLVertexArrayObject::Binder binder{&wallVao_};
        wallBuffer_.bind();
        wallBuffer_.allocate(walls.data(), int(walls.size() * sizeof(float)));
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
        wallBuffer_.release();
    }
}

void StockSim::flush() {
    if(level_ == None) return;
    if(mapsDirty_) {
        mapsDirty_ = false;
        createMaps();
    }
    if(toolsDirty_) uploadTools();
    if(mapSize_.isEmpty()) {
        clear_ = false;
        queue_[Top].clear();
        queue_[Bottom].clear();
        return;
    }
    if(!pending()) return;

    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

    cutProgram_.bind();
    cutProgram_.setUniformValue("uRect", QVector4D{float(stock_.rect.x()), float(stock_.rect.y()),
                                             float(1.0 / (mapSize_.width() * texel_)), float(1.0 / (mapSize_.height() * texel_))});
    cutProgram_.setUniformValue("uPad", float(texel_));
    cutProgram_.setUniformValue("uThickness", float(stock_.thickness));
    cutProgram_.setUniformValue("uProfileSize", float(profileSamples));
    cutProgram_.setUniformValue("uProfile", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, profileTex_);

    QOpenGLVertexArrayObject::Binder binder{&cutVao_};
    std::vector<Instance> instances;
    for(const Side side: {Top, Bottom}) {
        std::vector<Sweep>& queue = queue_[side];
        if(!clear_ && queue.empty()) continue;
        glBindFramebuffer(GL_FRAMEBUFFER, maps_[side].fbo);
        glViewport(0, 0, mapSize_.width(), mapSize_.height());
        reliefDirty_ = true;
        if(clear_) {
            glClearColor(0.f, 0.f, 0.f, 0.f);
            glClearDepthf(1.f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        }

        instances.clear();
        instances.reserve(queue.size());
        for(const Sweep& sweep: queue) {
            if(sweep.cutter >= cutters_.size()) continue;
            float d0 = sweep.from.z(), d1 = sweep.to.z();
            if(sweep.flags & Burn) d0 = d1 = burnDepth;
            if(d0 <= 0.f && d1 <= 0.f) continue; // целиком над заготовкой
            const QColor color = QColor::fromRgb(sweep.color);
            instances.push_back(Instance{
                {sweep.from.x(), sweep.from.y(), d0, float(sweep.cutter)},
                {sweep.to.x(), sweep.to.y(), d1, cutters_[sweep.cutter].radius},
                {quint8(color.red()), quint8(color.green()), quint8(color.blue()), 255},
                {quint8(std::clamp(std::lround(std::abs(sweep.lead) / leadStep), 0l, 255l)), sweep.flags, sweep.starts, 255},
            });
        }
        queue.clear();

        instanceBuffer_.bind();
        constexpr size_t batch = 1u << 18; // частями: драйверу проще, чем один огромный буфер
        for(size_t first{}; first < instances.size(); first += batch) {
            const size_t count = std::min(batch, instances.size() - first);
            instanceBuffer_.allocate(instances.data() + first, int(count * sizeof(Instance)));
            glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(count));
        }
        instanceBuffer_.release();
    }
    clear_ = false;
    cutProgram_.release();
    glBindTexture(GL_TEXTURE_2D, 0);
}

void StockSim::drawFace(QOpenGLShaderProgram& program, int face) {
    program.setUniformValue("uFace", face);
    const bool patches = level_ == Tessellation;
    if(face == 2) {
        QOpenGLVertexArrayObject::Binder binder{&wallVao_};
        glDrawArrays(patches ? GL_PATCHES : GL_TRIANGLES, 0, patches ? 16 : 24);
    } else {
        QOpenGLVertexArrayObject::Binder binder{&meshVao_};
        glDrawElements(patches ? GL_PATCHES : GL_TRIANGLES, meshIndices_, GL_UNSIGNED_INT, nullptr);
    }
}

void StockSim::render(const QMatrix4x4& mvp, const QVector4D& eye, QSize viewport, GLuint targetFbo, const Look& look) {
    if(level_ == None) return;
    flush();
    reduce();
    glBindFramebuffer(GL_FRAMEBUFFER, targetFbo);
    glViewport(0, 0, viewport.width(), viewport.height());
    if(mapSize_.isEmpty()) return;
    if(meshDirty_) buildMesh();
    if(!meshIndices_) return;

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    // Траектория лежит ровно на дне реза: грани отодвигаются, чтобы линии не рябили.
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.f, 1.f);

    const GLuint textures[]{maps_[Top].depth, maps_[Bottom].depth, maps_[Top].color, maps_[Bottom].color, maps_[Top].aux, maps_[Bottom].aux, reliefTex_};
    for(int unit{}; unit < 7; ++unit) {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, textures[unit]);
    }

    showProgram_.bind();
    showProgram_.setUniformValue("uTopDepth", 0);
    showProgram_.setUniformValue("uBotDepth", 1);
    showProgram_.setUniformValue("uTopColor", 2);
    showProgram_.setUniformValue("uBotColor", 3);
    showProgram_.setUniformValue("uTopAux", 4);
    showProgram_.setUniformValue("uBotAux", 5);
    showProgram_.setUniformValue("uMvp", mvp);
    showProgram_.setUniformValue("uEye", eye);
    showProgram_.setUniformValue("uMapSize", QVector2D{float(mapSize_.width()), float(mapSize_.height())});
    showProgram_.setUniformValue("uRect", QVector4D{float(stock_.rect.x()), float(stock_.rect.y()),
                                              float(mapSize_.width() * texel_), float(mapSize_.height() * texel_)});
    showProgram_.setUniformValue("uThickness", float(stock_.thickness));
    showProgram_.setUniformValue("uCopper", float(stock_.copper));
    showProgram_.setUniformValue("uCopperColor", rgb(look.copper));
    showProgram_.setUniformValue("uSubstrateColor", rgb(look.substrate));
    showProgram_.setUniformValue("uAlarmColor", rgb(look.alarm));
    showProgram_.setUniformValue("uByProgram", look.byProgram ? 1 : 0);
    showProgram_.setUniformValue("uPatches", QVector2D{float(patches_.width()), float(patches_.height())});
    if(level_ == Tessellation) {
        showProgram_.setUniformValue("uViewport", QVector2D{float(viewport.width()), float(viewport.height())});
        showProgram_.setUniformValue("uMaxLevel", maxTessLevel_);
        showProgram_.setUniformValue("uRelief", 6);
        glPatchParameteri(GL_PATCH_VERTICES, 4);
    }
    for(const int face: {0, 1, 2}) drawFace(showProgram_, face);
    showProgram_.release();

    for(int unit{6}; unit >= 0; --unit) {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_BLEND);
}

std::vector<float> StockSim::readDepth(Side side) {
    if(level_ == None || es_) return {};
    flush();
    if(mapSize_.isEmpty()) return {};
    std::vector<float> depth(size_t(mapSize_.width()) * mapSize_.height());
    glBindFramebuffer(GL_FRAMEBUFFER, maps_[side].fbo);
    glReadPixels(0, 0, mapSize_.width(), mapSize_.height(), GL_DEPTH_COMPONENT, GL_FLOAT, depth.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    for(float& value: depth) value = float((1.0 - value) * stock_.thickness);
    return depth;
}

} // namespace GCode
