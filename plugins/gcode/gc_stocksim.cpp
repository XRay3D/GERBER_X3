/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.1.0                                                           *
 * Date      :  December 29, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "gc_stocksim.h"

#include <QElapsedTimer>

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
#ifndef GL_RG16F
    #define GL_RG16F 0x822F
#endif
#ifndef GL_RG
    #define GL_RG 0x8227
#endif
#ifndef GL_HALF_FLOAT
    #define GL_HALF_FLOAT 0x140B
#endif
#ifndef GL_R8
    #define GL_R8 0x8229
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
layout(location = 5) in vec4 aCaps;   // доля шапки в начале и в конце, плоский ли торец
uniform vec4 uRect; // x, y, 1/w, 1/h
uniform float uPad;
flat out vec4 vFrom;
flat out vec4 vTo;
flat out vec4 vColor;
flat out vec4 vAux;
flat out float vFlat;
void main() {
    vec2 a = aFrom.xy, b = aTo.xy;
    float reach = aTo.w + uPad;
    vec2 d = b - a;
    float len = length(d);
    vec2 u = len > 1e-6 ? d / len : vec2(1.0, 0.0);
    vec2 n = vec2(-u.y, u.x);
    // Шапка на конце хода -- только насколько её не накроет соседний ход.
    vec2 p = mix(a - u * (reach * aCaps.x), b + u * (reach * aCaps.y), aCorner.x) + n * (aCorner.y * reach);
    vFrom = aFrom;
    vTo = aTo;
    vColor = aColor;
    vAux = aAux;
    vFlat = aCaps.z;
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
flat in vec4 vFrom;
flat in vec4 vTo;
flat in vec4 vColor;
flat in vec4 vAux;
flat in float vFlat;
uniform sampler2D uProfile;
uniform float uProfileSize;
uniform float uThickness;
uniform float uPad; // размер текселя, мм
uniform vec4 uRect;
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

// Центр текселя, мм -- по его номеру, а не интерполяцией по прямоугольнику
// хода: так у всех ходов над одним текселем он один и тот же до бита, и рез
// не зависит от того, каким из соседних ходов тексель закрашен.
vec2 vPos;

float reach(float t) {
    return mix(vFrom.z, vTo.z, t) - profile(distance(vPos, mix(vFrom.xy, vTo.xy, t)));
}

void main() {
    vPos = uRect.xy + gl_FragCoord.xy * uPad;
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
        } else if(vFlat > 0.5) {
            // Плоский торец: профиль -- ноль, глубже всего там, где ниже кончик.
            depth = max(mix(vFrom.z, vTo.z, t0), mix(vFrom.z, vTo.z, t1));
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
uniform mat4 uMvp;
uniform vec2 uViewport;
// Усреднённые карты с уровнями вдвое мельче каждый; нулевой -- половина
// разрешения карты. g -- доля текселей, срезанных насквозь, r -- глубина
// остальных (долей толщины, в сумме по ним, делённой на число всех).
uniform sampler2D uTopPyramid;
uniform sampler2D uBotPyramid;
uniform vec2 uPyramidScale; // uv карты -> uv пирамиды
// x -- шаг разбиения сетки в пикселях экрана (тесселяция), y -- в текселях
// карты (постоянная сетка), z -- есть ли пирамиды.
uniform vec3 uLod;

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

// Сколько текселей карты приходится на пиксель экрана у точки грани. Зависит
// только от места точки: у соседних патчей на общем ребре выходит одно и то же.
// Берётся направление, которое ракурс сжал меньше всего: по площади плита,
// видимая почти с ребра, сошла бы за далёкую, и её рельеф расплылся бы.
float texelsPerPixel(vec2 xy, float z) {
    vec2 span = uRect.zw / uMapSize * 8.0;
    vec4 a = uMvp * vec4(xy, z, 1.0);
    vec4 b = uMvp * vec4(xy + vec2(span.x, 0.0), z, 1.0);
    vec4 c = uMvp * vec4(xy + vec2(0.0, span.y), z, 1.0);
    if(a.w < 1e-4 || b.w < 1e-4 || c.w < 1e-4) return 1.0;
    vec2 pa = a.xy / a.w, pb = b.xy / b.w - pa, pc = c.xy / c.w - pa;
    pb *= uViewport * 0.5;
    pc *= uViewport * 0.5;
    float bb = dot(pb, pb), cc = dot(pc, pc), bc = dot(pb, pc);
    float longest = 0.5 * (bb + cc) + sqrt(0.25 * (bb - cc) * (bb - cc) + bc * bc); // квадрат, пикселей на 8 текселей
    return 8.0 * inversesqrt(max(longest, 1e-12));
}

// Средняя глубина по окрестности, мм; срезанное насквозь -- во всю толщину.
float farDepth(sampler2D pyramid, vec2 uv, float lod) {
    vec2 t = textureLod(pyramid, uv * uPyramidScale, lod).rg;
    return (t.r + t.g) * uThickness;
}

// Глубины точной карты -- к усреднённым, по доле дальнего вида.
void blendFar(vec2 uv, float share, float lod, inout float dt, inout float db) {
    vec2 top = textureLod(uTopPyramid, uv * uPyramidScale, lod).rg;
    vec2 bot = textureLod(uBotPyramid, uv * uPyramidScale, lod).rg;
    float through = top.g;
    float ft = through >= 0.5 ? uThickness : top.r / (1.0 - through) * uThickness;
    // У сквозного места снизу остаётся своя глубина: с нулём полусмешанная
    // вершина переставала быть сквозной и вытягивалась шипом до самой грани.
    float fb = through >= 0.5 ? db : bot.r / (1.0 - through) * uThickness;
    dt = mix(dt, ft, share);
    db = mix(db, fb, share);
}

// Глубины реза сверху и снизу у точки грани. Издалека -- по усреднённой карте,
// и по одной на всех: стенка заготовки, взятая по точной, пропадала бы там, где
// крайние тексели срезаны, а грань над ними по усреднённой ещё цела.
void depths(vec2 uv, vec2 xy, out float dt, out float db, out float share, out float lod) {
    dt = cutDepth(uTopDepth, uv);
    db = cutDepth(uBotDepth, uv);
    share = 0.0;
    lod = 0.0;
    if(uLod.z < 0.5) return;
    // Для обеих граней -- по одной плоскости: «насквозь» у них должно совпасть.
    float rho = texelsPerPixel(xy, 0.0);
    share = clamp(rho - 1.0, 0.0, 1.0);
    if(share <= 0.0) return;
    lod = max(log2(max(rho * uLod.x, uLod.y)) - 1.0, 0.0);
    blendFar(uv, share, lod, dt, db);
}

// Высота, на которой у сквозного реза сходятся верх и низ. Она общая для обеих
// граней и не выходит за материал рядом: иначе стенка, взятая выше или ниже
// кромки, торчала бы воротником -- из фаски, снятой с другой стороны, или со дна
// цековки. Если насквозь прошёл рез одной стороны, вся стенка достаётся ей:
// середина -- только там, где резали обе.
// stride -- шаг сетки в текселях: на таком расстоянии стоит соседняя вершина.
float meeting(vec2 uv, float stride, float share, float lod, float dt, float db) {
    const vec2 around[8] = vec2[8](vec2(1.0, 0.0), vec2(-1.0, 0.0), vec2(0.0, 1.0), vec2(0.0, -1.0),
        vec2(0.7, 0.7), vec2(-0.7, 0.7), vec2(0.7, -0.7), vec2(-0.7, -0.7));
    ivec2 hi = ivec2(uMapSize) - 1;
    float step = max(stride, share > 0.0 ? exp2(lod + 1.0) : 1.0);
    float roof = 0.0, floor_ = -uThickness; // общее для соседей: ниже верхних граней, выше нижних
    bool found = false;
    for(int ring = 1; ring <= 4 && !found; ring *= 2)
        for(int k = 0; k < 8; ++k) {
            vec2 at = uv + around[k] * step * float(ring) / uMapSize;
            ivec2 t = clamp(ivec2(floor(at * uMapSize)), ivec2(0), hi);
            float top = (1.0 - texelFetch(uTopDepth, t, 0).r) * uThickness;
            float bot = (1.0 - texelFetch(uBotDepth, t, 0).r) * uThickness;
            if(share > 0.0) blendFar(at, share, lod, top, bot);
            if(top + bot >= uThickness - 1e-4) continue;
            found = true;
            roof = min(roof, -top);
            floor_ = max(floor_, bot - uThickness);
        }
    if(!found) { // кромка далеко -- по своим резам
        roof = -dt;
        floor_ = db - uThickness;
    }
    if(abs(dt - db) < uThickness * 0.1) return (roof + floor_) * 0.5;
    return dt > db ? floor_ : roof;
}

// Точка грани: верх опускается на свой рез, низ поднимается, а у сквозного реза
// они сходятся на одной высоте (meeting); open -- сошлись ли.
//
// Издалека, где на пиксель приходится больше текселя карты, точка берётся по
// усреднённой карте того уровня, что отвечает шагу сетки: выборка карты реже
// её шага попадала бы в узкий рез через раз, и он шёл бы пунктиром, а стенки --
// полосами. Точка, под которой больше половины срезано насквозь, -- насквозь;
// иначе её высота -- средняя по оставшемуся материалу, и стенка сквозного реза
// выходит во всю толщину. share -- доля дальнего вида, normal -- наклон
// усреднённой грани (не нормирован): на нём дальний вид и освещается, гладко и
// без оглядки на то, как грань разбита на треугольники.
vec3 place(vec2 uv, float w, float stride, out float open, out float share, out vec3 normal) {
    vec2 xy = uRect.xy + uv * uRect.zw;
    open = 0.0;
    share = 0.0;
    normal = vec3(0.0, 0.0, uFace == 1 ? -1.0 : 1.0);
    if(uFace == 2) return vec3(xy, w < 0.5 ? 0.0 : -uThickness);
    float dt, db, lod;
    depths(uv, xy, dt, db, share, lod);
    if(share > 0.0) {
        vec2 h = exp2(lod + 1.0) / uMapSize; // тексель пирамиды этого уровня
        vec2 mm = 2.0 * h * uRect.zw;
        vec2 hx = vec2(h.x, 0.0), hy = vec2(0.0, h.y);
        if(uFace == 0)
            normal.xy = vec2(farDepth(uTopPyramid, uv + hx, lod) - farDepth(uTopPyramid, uv - hx, lod),
                             farDepth(uTopPyramid, uv + hy, lod) - farDepth(uTopPyramid, uv - hy, lod)) / mm;
        else
            normal.xy = vec2(farDepth(uBotPyramid, uv + hx, lod) - farDepth(uBotPyramid, uv - hx, lod),
                             farDepth(uBotPyramid, uv + hy, lod) - farDepth(uBotPyramid, uv - hy, lod)) / mm;
    }
    open = dt + db >= uThickness - 1e-4 ? 1.0 : 0.0;
    if(open > 0.5) return vec3(xy, meeting(uv, stride, share, lod, dt, db));
    return vec3(xy, uFace == 0 ? -dt : db - uThickness);
}
)";

constexpr auto gridVertex = R"(
layout(location = 0) in vec3 aPos; // u, v и у торца -- верх (0) или низ (1)
out vec3 vWorld;
out vec2 vUv;
out float vOpen;
out float vStride; // шаг сетки в текселях карты
out float vFar;
out vec3 vNormal;
uniform vec2 uPatches;
void main() {
    vUv = aPos.xy;
    vStride = uMapSize.x / uPatches.x;
    vWorld = place(aPos.xy, aPos.z, vStride, vOpen, vFar, vNormal);
    gl_Position = uMvp * vec4(vWorld, 1.0);
})";

constexpr auto tessVertex = R"(
layout(location = 0) in vec3 aPos;
out vec3 tPos;
void main() { tPos = aPos; })";

// Пирамида, нулевой уровень: четыре текселя карты глубин -- доля срезанных
// насквозь и глубина остальных. Порознь, а не одним средним: у края сквозного
// реза среднее дало бы пологий скат вместо стенки. Остальные уровни строит
// glGenerateMipmap.
constexpr auto screenVertex = R"(
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
})";

constexpr auto pyramidFragment = R"(
uniform sampler2D uDepth; // своя сторона
uniform sampler2D uOther; // противоположная
layout(location = 0) out vec4 oDepth;
void main() {
    ivec2 c = ivec2(gl_FragCoord.xy) * 2, hi = textureSize(uDepth, 0) - 1;
    float sum = 0.0, through = 0.0;
    for(int k = 0; k < 4; ++k) {
        ivec2 t = min(c + ivec2(k & 1, k >> 1), hi);
        float own = 1.0 - texelFetch(uDepth, t, 0).r, other = 1.0 - texelFetch(uOther, t, 0).r;
        if(own + other >= 0.9999) through += 1.0;
        else sum += own;
    }
    oDepth = vec4(sum * 0.25, through * 0.25, 0.0, 1.0);
})";

// Разбиение патча. Ровный патч -- нетронутый или дно выборки (uRelief -- отметки
// клеток, их ведёт markRelief) -- остаётся одним четырёхугольником; патч с рельефом
// дробится по длине рёбер на экране до
// полутора пикселей на отрезок -- стенки резов выходят гладкими, а треугольники
// не тратятся на ровную медь. Общее ребро соседи делят одинаково (мелко, если
// рельеф хотя бы у одного), щелей нет. Патч целиком за кадром отбрасывается.
constexpr auto tessControl = R"(
layout(vertices = 4) out;
in vec3 tPos[];
out vec3 tcPos[];
uniform float uMaxLevel;
uniform sampler2D uRelief;
uniform vec2 uPatches;

vec4 clipAt(vec3 p, float z) { return uMvp * vec4(uRect.xy + p.xy * uRect.zw, z, 1.0); }

bool relief(ivec2 cell) {
    return texelFetch(uRelief, clamp(cell, ivec2(0), ivec2(uPatches) - 1), 0).r > 0.5;
}

// Длина ребра -- без ракурса: сжатое им ребро дробилось бы крупнее, чем стоят
// друг от друга резы, а выступ над плоскостью ракурс не сжимает.
float edge(int i, int k, bool fine) {
    if(!fine) return 1.0;
    float z = uFace == 1 ? -uThickness : 0.0;
    vec2 a = tPos[i].xy, b = tPos[k].xy;
    if(clipAt(tPos[i], z).w < 1e-4 || clipAt(tPos[k], z).w < 1e-4) return uMaxLevel;
    float pixels = distance(a * uMapSize, b * uMapSize) / texelsPerPixel(uRect.xy + (a + b) * 0.5 * uRect.zw, z);
    return clamp(pixels / 1.5, 1.0, uMaxLevel);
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
        } else {
            l0 = edge(0, 3, f0); l1 = edge(0, 1, f1);
            l2 = edge(1, 2, f2); l3 = edge(3, 2, f3);
            i0 = max(edge(0, 1, own), edge(3, 2, own));
            i1 = max(edge(0, 3, own), edge(1, 2, own));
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
out vec3 vWorld;
out vec2 vUv;
out float vOpen;
out float vStride; // шаг разбиения в текселях карты
out float vFar;
out vec3 vNormal;
uniform vec2 uPatches;
void main() {
    vStride = uMapSize.x / uPatches.x / max(min(gl_TessLevelInner[0], gl_TessLevelInner[1]), 1.0);
    // Шаг для place -- по месту точки, а не из vStride: тот у соседей разный.
    // Вершина на общем ребре должна выйти у обоих соседей бит в бит: на стенке
    // реза разница в последнем разряде -- уже волосяная щель. Поэтому веса
    // углов явные (на ребре два из них -- точные нули), а вычисление -- precise:
    // без слияния умножения со сложением, которое округляет иначе.
    float tx = gl_TessCoord.x, ty = gl_TessCoord.y;
    precise vec3 p = tcPos[0] * ((1.0 - tx) * (1.0 - ty)) + tcPos[1] * (tx * (1.0 - ty))
                   + tcPos[2] * (tx * ty) + tcPos[3] * ((1.0 - tx) * ty);
    vUv = p.xy;
    vWorld = place(p.xy, p.z, max(1.5 * texelsPerPixel(uRect.xy + p.xy * uRect.zw, 0.0), 1.0), vOpen, vFar, vNormal);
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
in float vFar;
in vec3 vNormal;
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
    float dt, db;
    if(uFace == 2) {
        float share, lod;
        depths(vUv, vWorld.xy, dt, db, share, lod);
    } else {
        dt = cutDepth(uTopDepth, vUv);
        db = cutDepth(uBotDepth, vUv);
    }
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
        // Дальний вид: и место точки, и наклон -- по усреднённой карте (place).
        vec3 nFar = normalize(vNormal);
        if(vFar > 0.999) {
            n = nFar;
            wall = abs(n.z) < 0.7;
        } else {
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
                // Сквозную стенку мог оставить рез с другой стороны: верим той
                // карте, где перепад больше, -- и ей же, а не наклону своей в точке.
                bool foreign = false;
                if(vOpen > 0.0) {
                    vec2 other = uFace == 0 ? wallSide(uBotDepth, vUv, stride) : wallSide(uTopDepth, vUv, stride);
                    if(length(other) > len) {
                        side = other;
                        len = length(side);
                        foreign = true;
                    }
                }
                // На гребне и в узкой канавке окрестность видит обе стенки сразу, и
                // её наклон выходит слабым против наклона в самой точке (у одной
                // стенки высотой h он около 42 h): там верим точке.
                bool sure = foreign || len * uThickness > 20.0 * slope * uRect.z / uMapSize.x;
                if(len > 1e-6 && (slope <= 1e-6 || sure)) {
                    side /= len;
                    vec2 blend = mix(dir, side, w);
                    dir = dot(blend, blend) > 1e-6 ? normalize(blend) : side;
                } else if(slope <= 1e-6 && dot(ng.xy, ng.xy) > 1e-12) {
                    dir = normalize(ng.xy);
                }
            }
            // Крутой треугольник -- стенка, даже если карта под его точкой уже
            // ровная: он шире самой кромки. Сквозная стенка отвесна: её верх и низ
            // рисуют разные грани, и наклон свет выдал бы их стык.
            if(steep && dot(dir, dir) > 0.5) n = normalize(vec3(dir, slope > 1.5 && vOpen <= 0.0 ? up / slope : 0.0));
            else if(slope > 1e-6) n = normalize(vec3(dir * slope, up));
            else n = vec3(0.0, 0.0, up);
            wall = w > 0.5;
            z = mix(uFace == 0 ? zTop : zBot, vWorld.z, w);
            if(vFar > 0.0) {
                vec3 blend = mix(n, nFar, vFar);
                n = dot(blend, blend) > 1e-6 ? normalize(blend) : nFar;
                z = mix(z, vWorld.z, vFar);
            }
        }
    }

    vec3 color = (-z < uCopper + 1e-5 || z + uThickness < uCopper + 1e-5) ? uCopperColor : uSubstrateColor;

    // Кто снял материал: на грани -- свой тексель; у стенки -- сосед со стороны
    // пустоты, чей рез дошёл до этой высоты. Сквозную стенку мог оставить и рез с
    // другой стороны: фаска в кромке отверстия сняла только саму кромку. Резьба
    // шире отверстия под неё, поэтому она -- раньше прочих.
    vec4 aux = vec4(0.0), program = vec4(0.0);
    if(uFace != 2) {
        ivec2 hi = ivec2(uMapSize) - 1;
        // У редкой сетки стенка шире: и шаг поиска -- по шагу сетки.
        vec2 shift = wall && dot(n.xy, n.xy) > 1e-6 ? normalize(n.xy) * max(1.5, vStride * 0.5) / uMapSize : vec2(0.0);
        int tries = wall ? 4 : 1;
        float slack = uThickness * 0.01;
        for(int k = 0; k < tries; ++k) {
            ivec2 t = clamp(ivec2((vUv + shift * float(k)) * uMapSize), ivec2(0), hi);
            vec4 topAux = texelFetch(uTopAux, t, 0), botAux = texelFetch(uBotAux, t, 0);
            vec4 own = uFace == 0 ? topAux : botAux;
            if(aux.a < 0.5 && own.a > 0.5) { // ничего лучше может и не найтись
                aux = own;
                program = uFace == 0 ? texelFetch(uTopColor, t, 0) : texelFetch(uBotColor, t, 0);
            }
            if(!wall) break;
            bool byTop = topAux.a > 0.5 && (1.0 - texelFetch(uTopDepth, t, 0).r) * uThickness >= -vWorld.z - slack;
            bool byBottom = botAux.a > 0.5 && (1.0 - texelFetch(uBotDepth, t, 0).r) * uThickness >= vWorld.z + uThickness - slack;
            if(!byTop && !byBottom) continue;
            bool topThread = (int(topAux.g * 255.0 + 0.5) & 4) != 0, botThread = (int(botAux.g * 255.0 + 0.5) & 4) != 0;
            bool top = byTop && (!byBottom || (topThread == botThread ? uFace == 0 : topThread));
            aux = top ? topAux : botAux;
            program = top ? texelFetch(uTopColor, t, 0) : texelFetch(uBotColor, t, 0);
            break;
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
                // Виток мельче пары пикселей не нарисовать: там он сходит на нет,
                // а не рябит.
                float fine = clamp(pitch / (3.0 * max(fwidth(vWorld.z), 1e-6)) - 0.5, 0.0, 1.0);
                color *= mix(0.75, 0.5 + 0.5 * abs(phase * 2.0 - 1.0), fine);
                n = normalize(n + vec3(0.0, 0.0, (phase < 0.5 ? 0.7 : -0.7) * fine));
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
    quint8 caps[4];
};

StockSim::StockSim() = default;

// Ходы A и B сходятся в точке под углом a. Круг радиуса r вокруг стыка целиком
// накрыт двумя прямоугольниками ходов, если каждый продлён за стык на
// r tg(a / 2): непокрытой осталась бы точка, что дальше этого и вдоль A, и
// против B, а такая лежит от стыка не ближе r / cos(a / 2). Глубину в круге
// сосед считает не мельче: стык -- точка обоих. Но ход, который к стыку
// поднимается, под своей шапкой режет глубже стыка -- ему она нужна целиком.
float StockSim::jointCap(const QVector2D& before, const QVector2D& after) {
    const float lb = before.length(), la = after.length();
    if(lb < 1e-5f || la < 1e-5f) return 1.f; // врезание на месте: направления нет
    const float dot = QVector2D::dotProduct(before, after) / (lb * la);
    if(dot <= 0.f) return 1.f; // круче прямого угла
    const float cross = std::abs(before.x() * after.y() - before.y() * after.x()) / (lb * la);
    return std::min(1.f, cross / (1.f + dot) + 0.02f);
}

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
    screenVao_.create();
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
        glEnableVertexAttribArray(5);
        glVertexAttribPointer(5, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, at(offsetof(Instance, caps)));
        for(GLuint location{1}; location <= 5; ++location) glVertexAttribDivisor(location, 1);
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
    pyramidProgram_.removeAllShaders();
    ok = ok
        && add(pyramidProgram_, QOpenGLShader::Vertex, {screenVertex})
        && add(pyramidProgram_, QOpenGLShader::Fragment, {pyramidFragment})
        && pyramidProgram_.link();
    if(tessellation)
        ok = ok
            && add(showProgram_, QOpenGLShader::Vertex, {tessVertex})
            && add(showProgram_, QOpenGLShader::TessellationControl, {mapFunctions, tessControl})
            && add(showProgram_, QOpenGLShader::TessellationEvaluation, {mapFunctions, tessEvaluation});
    else
        ok = ok && add(showProgram_, QOpenGLShader::Vertex, {mapFunctions, gridVertex});
    ok = ok && add(showProgram_, QOpenGLShader::Fragment, {mapFunctions, showFragment}) && showProgram_.link();
    if(!ok)
        qWarning() << "GCode::StockSim: shaders" << (tessellation ? "(tessellation)" : "(grid)")
                   << "failed:" << cutProgram_.log() << pyramidProgram_.log() << showProgram_.log();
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
    screenVao_.destroy();
    meshVao_.destroy();
    wallVao_.destroy();
    cutProgram_.removeAllShaders();
    pyramidProgram_.removeAllShaders();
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
    flatCutter_.resize(cutters_.size());
    for(size_t i{}; i < cutters_.size(); ++i)
        flatCutter_[i] = std::ranges::all_of(cutters_[i].profile, [](float height) { return height == 0.f; });
    toolsDirty_ = true;
}

void StockSim::clear() {
    for(const Side side: {Top, Bottom}) {
        queue_[side].clear();
        done_[side] = 0;
    }
    clear_ = true;
}

void StockSim::cut(std::span<const Sweep> sweeps) {
    for(const Sweep& sweep: sweeps)
        queue_[sweep.side == Bottom ? Bottom : Top].push_back(sweep);
}

void StockSim::destroyMaps() {
    for(Map& map: maps_) {
        if(map.fbo) glDeleteFramebuffers(1, &map.fbo);
        if(map.pyramidFbo) glDeleteFramebuffers(1, &map.pyramidFbo);
        for(GLuint* texture: {&map.depth, &map.color, &map.aux, &map.pyramid})
            if(*texture) glDeleteTextures(1, texture);
        map = {};
    }
    if(reliefTex_) glDeleteTextures(1, &reliefTex_);
    reliefTex_ = 0;
    relief_.clear();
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

    // Пирамиды усреднённых глубин для дальнего вида. Нет полуплавающей цели
    // рисования (старый OpenGL ES) -- дальний вид остаётся как ближний.
    pyramids_ = false;
    if(!mapSize_.isEmpty()) {
        pyramidSize_ = {(mapSize_.width() + 1) / 2, (mapSize_.height() + 1) / 2};
        pyramids_ = true;
        for(Map& map: maps_) {
            glGenTextures(1, &map.pyramid);
            glBindTexture(GL_TEXTURE_2D, map.pyramid);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, pyramidSize_.width(), pyramidSize_.height(), 0, GL_RG, GL_HALF_FLOAT, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glGenerateMipmap(GL_TEXTURE_2D);
            glGenFramebuffers(1, &map.pyramidFbo);
            glBindFramebuffer(GL_FRAMEBUFFER, map.pyramidFbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, map.pyramid, 0);
            pyramids_ = pyramids_ && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        }
        if(!pyramids_)
            for(Map& map: maps_) {
                glDeleteFramebuffers(1, &map.pyramidFbo);
                glDeleteTextures(1, &map.pyramid);
                map.pyramidFbo = map.pyramid = 0;
            }
        dirty_ = QRect{QPoint{}, mapSize_};
    }

    // Число клеток сетки по сторонам: у тесселяции -- редкие патчи.
    if(!mapSize_.isEmpty()) {
        const int longCells = level_ == Tessellation ? 128 : std::min(1024, std::max(mapSize_.width(), mapSize_.height()));
        const double scale = double(longCells) / std::max(mapSize_.width(), mapSize_.height());
        patches_ = {std::max(1, int(std::lround(mapSize_.width() * scale))), std::max(1, int(std::lround(mapSize_.height() * scale)))};
    }
    if(!mapSize_.isEmpty() && level_ == Tessellation) {
        relief_.assign(size_t(patches_.width()) * patches_.height(), 0);
        for(auto& cells: cells_) cells.assign(relief_.size(), {});
        glGenTextures(1, &reliefTex_);
        glBindTexture(GL_TEXTURE_2D, reliefTex_);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, patches_.width(), patches_.height(), 0, GL_RED, GL_UNSIGNED_BYTE, relief_.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    clear_ = reliefDirty_ = true;
}

// Клетки с рельефом: только их тесселяция дробит. Клетка, целиком накрытая
// ровным резом, снова ровная, пока её не заденет рез глубже. Отметки ведёт
// процессор -- искать рельеф по самой карте после каждого реза стоило видеокарте
// десятков и сотен миллисекунд на кадр, а проигрывание режет каждый кадр.
void StockSim::markRelief(const Sweep& sweep, float d0, float d1) {
    if(relief_.empty()) return;
    const Side side = sweep.side == Bottom ? Bottom : Top;
    const float radius = cutters_[sweep.cutter].radius, thickness = float(stock_.thickness);
    d0 = std::clamp(d0, 0.f, thickness), d1 = std::clamp(d1, 0.f, thickness);
    const int nx = patches_.width(), ny = patches_.height();
    const double cellX = mapSize_.width() * texel_ / nx, cellY = mapSize_.height() * texel_ / ny;
    const double pad = radius + 3.0 * texel_; // кромка сглажена на тексель, сетка смотрит на соседей
    const double x0 = sweep.from.x() - stock_.rect.x(), y0 = sweep.from.y() - stock_.rect.y();
    const double dx = sweep.to.x() - sweep.from.x(), dy = sweep.to.y() - sweep.from.y();
    // Длинный ход -- кусками в клетку: прямоугольник вокруг косого хода целиком
    // отметил бы пол-платы.
    // Накрыта ли клетка целиком: фигура хода выпуклая, хватает четырёх углов.
    const bool level = flatCutter_[sweep.cutter] && std::abs(d0 - d1) < 1e-5f;
    const double length2 = dx * dx + dy * dy, margin = 3.0 * texel_, inner = radius - margin;
    auto inside = [&](double x, double y) {
        const double t = length2 > 0.0 ? std::clamp(((x - x0) * dx + (y - y0) * dy) / length2, 0.0, 1.0) : 0.0;
        const double ox = x - x0 - dx * t, oy = y - y0 - dy * t;
        return ox * ox + oy * oy < inner * inner;
    };
    auto covered = [&](int i, int j) {
        const double left = i * cellX, right = left + cellX, below = j * cellY, above = below + cellY;
        return inner > 0.0 && inside(left, below) && inside(right, below) && inside(left, above) && inside(right, above);
    };
    const int steps = std::clamp(int(std::ceil(std::max(std::abs(dx) / cellX, std::abs(dy) / cellY))), 1, nx + ny);
    for(int k{}; k < steps; ++k) {
        const double ax = x0 + dx * k / steps, bx = x0 + dx * (k + 1) / steps;
        const double ay = y0 + dy * k / steps, by = y0 + dy * (k + 1) / steps;
        const int i0 = std::max(int(std::floor((std::min(ax, bx) - pad) / cellX)), 0), i1 = std::min(int(std::floor((std::max(ax, bx) + pad) / cellX)), nx - 1);
        const int j0 = std::max(int(std::floor((std::min(ay, by) - pad) / cellY)), 0), j1 = std::min(int(std::floor((std::max(ay, by) + pad) / cellY)), ny - 1);
        const float depth = std::max(d0 + (d1 - d0) * k / steps, d0 + (d1 - d0) * (k + 1) / steps);
        for(int j{j0}; j <= j1; ++j)
            for(int i{i0}; i <= i1; ++i) {
                const size_t at = size_t(j) * nx + i;
                Cell& cell = cells_[side][at];
                if(level && depth > cell.cover && covered(i, j)) cell.cover = depth;
                cell.touch = std::max(cell.touch, depth);
                const quint8 mark = cells_[Top][at].flat() && cells_[Bottom][at].flat() ? 0 : 255;
                if(relief_[at] != mark) relief_[at] = mark, reliefDirty_ = true;
            }
    }
}

void StockSim::uploadRelief() {
    if(!reliefDirty_ || !reliefTex_ || relief_.empty()) return;
    reliefDirty_ = false;
    glBindTexture(GL_TEXTURE_2D, reliefTex_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, patches_.width(), patches_.height(), GL_RED, GL_UNSIGNED_BYTE, relief_.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D, 0);
}

// Пирамиды -- после реза, и только там, где он прошёл: проигрывание режет
// каждый кадр, но понемногу. Обе сразу: «насквозь» зависит от обеих сторон.
void StockSim::updatePyramids() {
    const QRect dirty = dirty_ & QRect{QPoint{}, mapSize_};
    dirty_ = {};
    if(!pyramids_ || dirty.isEmpty()) return;
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_SCISSOR_TEST);
    glViewport(0, 0, pyramidSize_.width(), pyramidSize_.height());
    glScissor(dirty.left() / 2, dirty.top() / 2, dirty.right() / 2 - dirty.left() / 2 + 1, dirty.bottom() / 2 - dirty.top() / 2 + 1);
    pyramidProgram_.bind();
    pyramidProgram_.setUniformValue("uDepth", 0);
    pyramidProgram_.setUniformValue("uOther", 1);
    QOpenGLVertexArrayObject::Binder binder{&screenVao_};
    for(const Side side: {Top, Bottom}) {
        glBindFramebuffer(GL_FRAMEBUFFER, maps_[side].pyramidFbo);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, maps_[side == Top ? Bottom : Top].depth);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, maps_[side].depth);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindTexture(GL_TEXTURE_2D, maps_[side].pyramid);
        glGenerateMipmap(GL_TEXTURE_2D);
    }
    pyramidProgram_.release();
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_SCISSOR_TEST);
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

void StockSim::flush(bool everything) {
    if(level_ == None) return;
    if(mapsDirty_) {
        mapsDirty_ = false;
        createMaps();
    }
    if(toolsDirty_) uploadTools();
    if(mapSize_.isEmpty()) {
        clear();
        clear_ = false;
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

    // Кусок на кадр: счёт -- в фрагментах, которые закрасят ходы. Сколько их
    // видеокарта успевает за отведённое время, выясняется по ходу дела.
    constexpr double sliceMs = 20.0, budgetMin = 2e5, budgetMax = 4e9;
    double left = everything ? std::numeric_limits<double>::infinity() : budget_;
    bool limited{};
    QElapsedTimer timer;
    timer.start();
    const double perTexel = 1.0 / (texel_ * texel_);

    QOpenGLVertexArrayObject::Binder binder{&cutVao_};
    for(const Side side: {Top, Bottom}) {
        std::vector<Sweep>& queue = queue_[side];
        size_t& done = done_[side];
        if(!clear_ && queue.empty()) continue;
        glBindFramebuffer(GL_FRAMEBUFFER, maps_[side].fbo);
        glViewport(0, 0, mapSize_.width(), mapSize_.height());
        if(clear_) {
            glClearColor(0.f, 0.f, 0.f, 0.f);
            glClearDepthf(1.f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            if(side == Top && !relief_.empty()) {
                std::ranges::fill(relief_, quint8{});
                for(auto& cells: cells_) std::ranges::fill(cells, Cell{});
                reliefDirty_ = true;
            }
            dirty_ = QRect{QPoint{}, mapSize_};
        }

        instances_.clear();
        for(; done < queue.size() && left > 0.0; ++done) {
            const Sweep& sweep = queue[done];
            if(sweep.cutter >= cutters_.size()) continue;
            float d0 = sweep.from.z(), d1 = sweep.to.z();
            if(sweep.flags & Burn) d0 = d1 = burnDepth;
            if(d0 <= 0.f && d1 <= 0.f) continue; // целиком над заготовкой
            const QColor color = QColor::fromRgb(sweep.color);
            const float radius = cutters_[sweep.cutter].radius;
            // Доля шапки -- байтом, с округлением вверх: недобрать нельзя.
            const auto cap = [](float share) { return quint8(std::clamp(std::ceil(share * 255.f), 0.f, 255.f)); };
            const Instance& instance = instances_.emplace_back(Instance{
                {sweep.from.x(), sweep.from.y(), d0, float(sweep.cutter)},
                {sweep.to.x(), sweep.to.y(), d1, radius},
                {quint8(color.red()), quint8(color.green()), quint8(color.blue()), 255},
                {quint8(std::clamp(std::lround(std::abs(sweep.lead) / leadStep), 0l, 255l)), sweep.flags, sweep.starts, 255},
                {cap(sweep.capFrom), cap(sweep.capTo), quint8(flatCutter_[sweep.cutter] ? 255 : 0), 0},
            });
            markRelief(sweep, d0, d1);
            const double reach = radius + texel_;
            { // что изменилось в карте -- для пирамид
                const double x0 = std::min(sweep.from.x(), sweep.to.x()) - reach - stock_.rect.x(), x1 = std::max(sweep.from.x(), sweep.to.x()) + reach - stock_.rect.x();
                const double y0 = std::min(sweep.from.y(), sweep.to.y()) - reach - stock_.rect.y(), y1 = std::max(sweep.from.y(), sweep.to.y()) + reach - stock_.rect.y();
                dirty_ |= QRect{QPoint{int(std::floor(x0 / texel_)), int(std::floor(y0 / texel_))}, QPoint{int(std::ceil(x1 / texel_)), int(std::ceil(y1 / texel_))}};
            }
            const double length = std::hypot(sweep.to.x() - sweep.from.x(), sweep.to.y() - sweep.from.y());
            const double area = (length + reach * (instance.caps[0] + instance.caps[1]) / 255.0) * 2.0 * reach * perTexel;
            left -= area;
        }
        if(done == queue.size()) {
            queue.clear();
            done = 0;
        } else {
            limited = true;
        }

        instanceBuffer_.bind();
        constexpr size_t batch = 1u << 18; // частями: драйверу проще, чем один огромный буфер
        for(size_t first{}; first < instances_.size(); first += batch) {
            const size_t count = std::min(batch, instances_.size() - first);
            instanceBuffer_.allocate(instances_.data() + first, int(count * sizeof(Instance)));
            glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(count));
        }
        instanceBuffer_.release();
    }
    clear_ = false;
    cutProgram_.release();
    glBindTexture(GL_TEXTURE_2D, 0);

    if(limited) {
        // Дождаться видеокарты и поправить размер куска под неё.
        glFinish();
        const double elapsed = std::max(double(timer.nsecsElapsed()) * 1e-6, 0.5);
        budget_ = std::clamp(budget_ * std::clamp(sliceMs / elapsed, 0.5, 2.0), budgetMin, budgetMax);
    }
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
    uploadRelief();
    updatePyramids();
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

    const GLuint textures[]{maps_[Top].depth, maps_[Bottom].depth, maps_[Top].color, maps_[Bottom].color, maps_[Top].aux, maps_[Bottom].aux, reliefTex_,
        maps_[Top].pyramid, maps_[Bottom].pyramid};
    for(int unit{}; unit < 9; ++unit) {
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
    showProgram_.setUniformValue("uCopper", look.bare ? -1.f : float(stock_.copper)); // при нуле цвета меди осталась бы сама грань
    showProgram_.setUniformValue("uCopperColor", rgb(look.copper));
    showProgram_.setUniformValue("uSubstrateColor", rgb(look.substrate));
    showProgram_.setUniformValue("uAlarmColor", rgb(look.alarm));
    showProgram_.setUniformValue("uByProgram", look.byProgram ? 1 : 0);
    showProgram_.setUniformValue("uPatches", QVector2D{float(patches_.width()), float(patches_.height())});
    showProgram_.setUniformValue("uViewport", QVector2D{float(viewport.width()), float(viewport.height())});
    showProgram_.setUniformValue("uTopPyramid", 7);
    showProgram_.setUniformValue("uBotPyramid", 8);
    showProgram_.setUniformValue("uPyramidScale", QVector2D{float(mapSize_.width()) / float(2 * pyramidSize_.width()), float(mapSize_.height()) / float(2 * pyramidSize_.height())});
    // Шаг выборки дальнего вида: у тесселяции отрезок сетки -- полтора пикселя, у
    // постоянной сетки -- её клетка.
    showProgram_.setUniformValue("uLod", level_ == Tessellation ? QVector3D{1.5f, 1.f, pyramids_ ? 1.f : 0.f}
                                                              : QVector3D{1.f, float(mapSize_.width()) / float(patches_.width()), pyramids_ ? 1.f : 0.f});
    if(level_ == Tessellation) {
        showProgram_.setUniformValue("uMaxLevel", maxTessLevel_);
        showProgram_.setUniformValue("uRelief", 6);
        glPatchParameteri(GL_PATCH_VERTICES, 4);
    }
    for(const int face: {0, 1, 2}) drawFace(showProgram_, face);
    showProgram_.release();

    for(int unit{8}; unit >= 0; --unit) {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_BLEND);
}

std::vector<float> StockSim::readDepth(Side side) {
    if(level_ == None || es_) return {};
    flush(true);
    if(mapSize_.isEmpty()) return {};
    std::vector<float> depth(size_t(mapSize_.width()) * mapSize_.height());
    glBindFramebuffer(GL_FRAMEBUFFER, maps_[side].fbo);
    glReadPixels(0, 0, mapSize_.width(), mapSize_.height(), GL_DEPTH_COMPONENT, GL_FLOAT, depth.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    for(float& value: depth) value = float((1.0 - value) * stock_.thickness);
    return depth;
}

} // namespace GCode
