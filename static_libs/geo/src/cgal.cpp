#include "cgal.h"
#include "geo/cancel.h"
#include "geo/parallel.h"
#include "geo/util.h"
#include "offsetcapsules.h"

#include <QDebug>
#include <QPainterPath>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <exception>
#include <numbers>
#include <optional>
#include <thread>
#include <variant>
#include <vector>

namespace Geo::Cgal {

namespace {

// Точка bulge-дуги на параметре t (0, 1) -- третья точка для построения дуги
// через три точки: окружность через три рациональные точки сама рациональна,
// и кривая ТОЧНО проходит через свои концы (CGAL требует, чтобы концы лежали
// на опорной окружности ровно). Цена -- отклонение самой окружности от
// идеальной в пределах double-эпсилона; дальше всё точно.
//
// t параметризуем не просто из общности: изредка (см. toGPoly) сама тройка
// точек по СЕРЕДИНЕ дуги (t=0.5) заставляет конструктор CGAL собрать
// большую дугу вместо малой -- независимо подтверждённый эффект, причина
// внутри CGAL не найдена. Другое t -- другая тройка точек и другая опорная
// окружность (все верны с точностью до double-эпсилона), и на практике
// достаточно взять НЕ середину, чтобы обойти эту конкретную неудачу.
QPointF arcPointAt(QPointF from, QPointF to, double bulge, double t) {
    const double dx = to.x() - from.x();
    const double dy = to.y() - from.y();
    const double chord = std::hypot(dx, dy);
    const double theta = 4.0 * std::atan(bulge);
    const double sagitta = bulge * chord / 2.0;
    const double radius = chord / (2.0 * std::abs(std::sin(theta / 2.0)));
    const QPointF n(dy / chord, -dx / chord);
    const QPointF mid((from + to) / 2.0);
    const QPointF center = mid + n * (sagitta - std::copysign(radius, bulge));
    const double a0 = std::atan2(from.y() - center.y(), from.x() - center.x());
    const double am = a0 + theta * t;
    return QPointF(center.x() + radius * std::cos(am), center.y() + radius * std::sin(am));
}

// Одна x-монотонная кривая точного контура, пересчитанная в double: концы,
// а у дуги ещё центр, радиус и размах СО ЗНАКОМ (против часовой стрелки --
// положительный). Всё, что о кривой нужно знать снаружи точного домена,
// собрано здесь -- дальше считается уже обычной арифметикой.
struct CurveGeometry {
    QPointF from, to, center;
    double radius = 0.0;
    double sweep = 0.0;
    bool linear = true;
};

CurveGeometry geometryOf(const XCurve& xc) {
    auto at = [](const auto& point) {
        return QPointF(CGAL::to_double(point.x()), CGAL::to_double(point.y()));
    };

    CurveGeometry out;
    out.from = at(xc.source());
    out.to = at(xc.target());
    out.linear = xc.is_linear();
    if(out.linear) return out;

    // x-монотонность гарантирует размах не больше полуокружности -- отсюда
    // и |bulge| <= 1 у потребителей DXF, и одна ветвь окружности в тесте на
    // принадлежность.
    const auto& circle = xc.supporting_circle();
    out.center = at(circle.center());
    out.radius = std::sqrt(CGAL::to_double(circle.squared_radius()));

    const double a0 = std::atan2(out.from.y() - out.center.y(), out.from.x() - out.center.x());
    const double a1 = std::atan2(out.to.y() - out.center.y(), out.to.x() - out.center.x());
    out.sweep = std::remainder(a1 - a0, 2.0 * std::numbers::pi);
    // Знак разности atan2 может выпасть против хода куска в двух местах:
    // у ровно-полуокружности (граница ±pi, поправка на 2*pi законна) и у
    // МИКРОКУСКА, чьи концы слились в double, -- там разность целиком шум,
    // и поправка на 2*pi раздувала кусок до полного оборота: площадь
    // signedArea уезжала ровно на pi*r^2, и контур браковался проверкой
    // в toGPoly. Разводим случаи по величине: настоящая полуокружность
    // не бывает короче четверти оборота, шум -- длиннее.
    constexpr double quarter = std::numbers::pi / 2.0;
    if(xc.orientation() == CGAL::COUNTERCLOCKWISE && out.sweep < 0.0)
        out.sweep = out.sweep < -quarter ? out.sweep + 2.0 * std::numbers::pi : -out.sweep;
    if(xc.orientation() == CGAL::CLOCKWISE && out.sweep > 0.0)
        out.sweep = out.sweep > +quarter ? out.sweep - 2.0 * std::numbers::pi : -out.sweep;
    return out;
}

// Пересекает ли кривая вертикальный луч, пущенный из точки вверх.
// x-монотонность и тут кстати: пересечение не больше одного, а
// полуоткрытый по x интервал не даёт посчитать общую вершину двух кривых
// дважды.
bool crossesRayUp(const CurveGeometry& curve, QPointF point) {
    const double left = std::min(curve.from.x(), curve.to.x());
    const double right = std::max(curve.from.x(), curve.to.x());
    if(point.x() < left || point.x() >= right) return false;

    if(curve.linear) {
        const double t = (point.x() - curve.from.x()) / (curve.to.x() - curve.from.x());
        return curve.from.y() + t * (curve.to.y() - curve.from.y()) > point.y();
    }

    // Какая из двух ветвей окружности -- видно по ходу: против часовой
    // стрелки вправо идёт только нижняя половина, влево -- только верхняя
    // (по часовой всё наоборот).
    const double dx = point.x() - curve.center.x();
    const double height = std::sqrt(std::max(0.0, curve.radius * curve.radius - dx * dx));
    const bool upper = (curve.sweep > 0.0) == (curve.to.x() < curve.from.x());
    return curve.center.y() + (upper ? height : -height) > point.y();
}

// Сколько кусков дерева слияний приходится на поток. Кусков поровну по
// числу контуров, но не по цене -- она зависит от того, сколько их
// наложилось друг на друга, -- поэтому кусков берётся больше, чем ядер, и
// потоки разбирают их на лету.
constexpr std::size_t chunksPerWorker = 2;

// Мельче этого делить незачем: собственное разбиение CGAL справится с
// таким пучком само, а потоки на нём стоят дороже самой работы.
constexpr std::size_t minChunkSize = 16;

// То же для слияния, начатого из рабочего потока. Там ядра уже заняты соседними
// задачами, и ради дорожки в сотню капсул заводить второй ярус потоков незачем:
// на слое из десятков тысяч дорожек запуск стоил дороже самих объединений. Но
// громаду, доставшуюся одному потоку, делить по-прежнему надо -- см.
// mergeAllImpl.
constexpr std::size_t minNestedParts = 512;

unsigned workerCount() {
    const unsigned hardware = std::thread::hardware_concurrency();
    return hardware ? hardware : 1;
}

// Поток уже работает внутри parallelFor или joinAll. Вложенный parallelFor
// по этому флагу идёт на месте, без собственных потоков: его элементы
// мелкие (перевод контура, капсула), и второй ярус потоков там ничего не
// ускоряет -- только оверподписывает планировщик. Дерево слияний joinAll,
// напротив, флаг не гасит -- см. joinAllImpl. Флаг -- thread_local: новый
// рабочий поток начинает с false, и взводит его сам в своём теле.
thread_local bool insideParallel = false;

// Пространственный порядок кусков -- кривая Мортона (Z-порядок) по центру
// габарита. На результат он не влияет вовсе (объединение коммутативно), а
// на цене сказывается сильнее самих потоков: соседние в списке куски
// оказываются соседними и на плоскости, так что лист дерева получает
// связную кляксу вместо россыпи по всему чертежу, а слияние двух соседних
// листьев правит лишь узкую полосу на их стыке. На тестовом чертеже один
// только порядок снимает четверть времени даже в один поток.
//
// Кусок -- контур (GPoly) либо целое тело с дырками (GPolyWH); габарит у
// второго берётся по внешней границе, дырки его расширить не могут.
CGAL::Bbox_2 boxOf(const GPoly& part) { return part.bbox(); }
CGAL::Bbox_2 boxOf(const GPolyWH& part) {
    return part.is_unbounded() ? CGAL::Bbox_2{} : part.outer_boundary().bbox();
}

template <typename Part>
void sortSpatially(std::vector<Part>& parts) {
    std::vector<CGAL::Bbox_2> boxes;
    boxes.reserve(parts.size());
    for(const Part& part: parts) boxes.push_back(boxOf(part));

    CGAL::Bbox_2 total = boxes.front();
    for(const CGAL::Bbox_2& box: boxes) total += box;

    // Центры ложатся на целочисленную сетку: ключ Мортона строится из битов
    // координат, а не из самих double.
    constexpr double gridMax = 0xFFFF;
    const double sx = total.xmax() > total.xmin() ? gridMax / (total.xmax() - total.xmin()) : 0.0;
    const double sy = total.ymax() > total.ymin() ? gridMax / (total.ymax() - total.ymin()) : 0.0;

    // Биты числа, растянутые через один: 0b1011 -> 0b01000101.
    auto spread = [](std::uint32_t value) {
        std::uint64_t bits = value;
        bits = (bits | (bits << 16)) & 0x0000FFFF0000FFFFull;
        bits = (bits | (bits << 8)) & 0x00FF00FF00FF00FFull;
        bits = (bits | (bits << 4)) & 0x0F0F0F0F0F0F0F0Full;
        bits = (bits | (bits << 2)) & 0x3333333333333333ull;
        bits = (bits | (bits << 1)) & 0x5555555555555555ull;
        return bits;
    };

    std::vector<std::pair<std::uint64_t, std::size_t>> order(parts.size());
    for(std::size_t i = 0; i < parts.size(); ++i) {
        const CGAL::Bbox_2& box = boxes[i];
        const auto x = static_cast<std::uint32_t>(((box.xmin() + box.xmax()) / 2 - total.xmin()) * sx);
        const auto y = static_cast<std::uint32_t>(((box.ymin() + box.ymax()) / 2 - total.ymin()) * sy);
        order[i] = {spread(x) | (spread(y) << 1), i};
    }
    std::ranges::sort(order);

    std::vector<Part> sorted;
    sorted.reserve(parts.size());
    for(const auto& [key, index]: order) sorted.push_back(std::move(parts[index]));
    parts = std::move(sorted);
}

// Микрокривые контура -- в доли нанометра, след прежней операции на стыке дуги с
// отрезком. Тело такой кривой тоньше порога Offset::weldJoint: сварка сводит его
// торцы в один, тело пропадает, а соседи остаются врозь на его ширину. Диска на
// гладком стыке нет, и в офсете открывалась щель от стенки на весь радиус.
// Без микрокривой соседи свариваются друг с другом.
void dropMicroCurves(std::vector<CurveGeometry>& curves) {
    auto isMicro = [](const CurveGeometry& c) { return distance(c.from, c.to) < Offset::coincident; };
    if(!std::ranges::all_of(curves, isMicro)) std::erase_if(curves, isMicro);
}

// Куски Минковского ОДНОГО контура точной границы с кругом радиуса d.
//
// Тела рёбер собираются отдельно от дисков потому, что перед выдачей соседи
// сводят торцы гладких стыков (Offset::weldJoint): у стыка, где дуга
// переходит в отрезок по касательной, торцевой отрезок один и тот же, но
// посчитан он у соседей разными путями и расходится в последних битах, а
// объединение видит в этом микрогрань.
void appendContourCapsules(Polylines& out, const GPoly& contour, double d) {
    std::vector<CurveGeometry> curves;
    for(auto it = contour.curves_begin(); it != contour.curves_end(); ++it)
        curves.push_back(geometryOf(*it));
    if(curves.empty()) return;
    dropMicroCurves(curves);

    // Тело дуги радиусом меньше d -- не кольцевой сектор, а СЕКТОР от центра
    // (см. Offset::capsulesFor), и он покрывает не всю сумму Минковского
    // своей дуги: то, что вне углового размаха, держится на дисках концов.
    // Такому соседу диск нужен всегда.
    auto pie = [d](const CurveGeometry& c) { return !c.linear && c.radius - d < 1e-9; };

    // Короткой кривой диск нужен тоже. Её тело строится по хорде, а хорда в
    // миллиардные доли миллиметра состоит из округления координат: направление
    // уходит настолько, что на расстоянии d торец расходится с соседним
    // дальше порога сварки. Между телами оставалась щель на весь радиус, и
    // смещённый внутрь контур обходил её иглой до самой стенки -- туда шла ось
    // фрезы. Порог взят с запасом на координаты в сотни миллиметров.
    auto brief = [](const CurveGeometry& c) { return distance(c.from, c.to) < 1e-4; };

    // Касательные концов -- по ходу кривой. У дуги это радиус, повёрнутый на
    // четверть оборота в сторону обхода.
    auto tangent = [](const CurveGeometry& c, QPointF at) {
        if(c.linear) {
            const double len = std::hypot(c.to.x() - c.from.x(), c.to.y() - c.from.y());
            return len > 0.0 ? QPointF{(c.to.x() - c.from.x()) / len, (c.to.y() - c.from.y()) / len} : QPointF{};
        }
        const double s = c.sweep > 0.0 ? 1.0 : -1.0;
        return QPointF{-s * (at.y() - c.center.y()) / c.radius, s * (at.x() - c.center.x()) / c.radius};
    };

    Polylines bodies;
    std::vector<char> fromArc;

    for(std::size_t i{}; i < curves.size(); ++i) {
        const CurveGeometry& curve = curves[i];
        const CurveGeometry& prev = curves[(i + curves.size() - 1) % curves.size()];

        // Диск в начале кривой -- скругление стыка: он заполняет клин, который
        // тела соседей на изломе оставляют между собой. Конец каждой кривой
        // замкнутого контура совпадает с началом следующей, так что по одному
        // диску на кривую покрывает все стыки ровно по разу.
        //
        // На ГЛАДКОМ стыке (касательные соседей совпали -- дуга переходит в
        // отрезок или в свою же дугу, разрезанную свипом по вертикали) клина
        // нет вовсе, и диск там геометрически лишний: полоса вдоль границы уже
        // накрыта телами соседей, а диск вписан в неё. Пользы от него ноль, а
        // вред прямой -- его окружность КАСАЕТСЯ рельсов обоих соседей, а
        // касание есть худший вход для свипа: вместо честного пересечения он
        // получает пару почти совпавших точек и плодит на них микрограни.
        // Свип и режет-то дуги по вертикальным касательным, так что гладких
        // стыков в точном контуре большинство.
        const QPointF t0 = tangent(prev, prev.to);
        const QPointF t1 = tangent(curve, curve.from);
        const double turn = std::abs(t0.x() * t1.y() - t0.y() * t1.x());
        // Зазор на месте выброшенных микрокривых сварка торцов обязана закрыть.
        const bool smooth = turn < 1e-9 && (t0.x() * t1.x() + t0.y() * t1.y()) > 0.0
            && distance(prev.to, curve.from) < 0.9 * Offset::coincident;
        if(!smooth || pie(prev) || pie(curve) || brief(prev) || brief(curve))
            out.push_back(Offset::disc(curve.from, d));

        // x-монотонная дуга не длиннее полуокружности, поэтому |bulge| <= 1 --
        // ровно то, что bulge-вид и умеет выразить.
        const double bulge = curve.linear ? 0.0 : std::tan(curve.sweep / 4.0);
        for(Polyline& capsule: Offset::capsulesFor(Vertex(curve.from, bulge), curve.to, d)) {
            bodies.push_back(std::move(capsule));
            fromArc.push_back(!curve.linear);
        }
    }

    // Точку стыка отдаёт та капсула, что построена от ДУГИ: её координата
    // выведена из центра, радиуса и угла -- из той самой геометрии, которой
    // стык и задан, -- а у отрезка из сложения с нормалью.
    for(std::size_t i = 0; i + 1 < bodies.size(); ++i)
        if(fromArc[i] && !fromArc[i + 1])
            Offset::weldJoint(bodies[i], bodies[i + 1]);
        else
            Offset::weldJoint(bodies[i + 1], bodies[i]);
    if(bodies.size() > 2) { // замыкающий стык -- последнее ребро с первым
        if(fromArc.back() && !fromArc.front())
            Offset::weldJoint(bodies.back(), bodies.front());
        else
            Offset::weldJoint(bodies.front(), bodies.back());
    }

    for(Polyline& capsule: bodies) out.push_back(std::move(capsule));
}

// Соседние вершины ЗАМКНУТОГО контура, легшие в одну точку (в том числе
// первая с последней -- на стыке замыкания), схлопываются в одну: нулевой
// сегмент между ними не несёт ни длины, ни площади, зато его прогиб --
// ПРИЗРАЧНОЕ ребро вперёд-и-обратно, из-за которого простая по сути фигура
// (окружность из двух дуг, каждая дуга -- половина) не проходит проверку
// простоты CGAL (`is_valid_unknown_polygon`), потому что видна четырьмя
// вершинами вместо канонических двух, и путь через Offset::fullCircleOf её
// не узнаёт.
//
// Источник -- сам Gerber: область (G36...G37) закрывается явным D02 в
// стартовую точку ПЕРЕД первой дугой, и тот же D02 уже был отмечен при
// входе в область -- отсюда дубль. У прогиба схлопнутой вершины прока нет
// (сегмент, который он описывал, исчез вместе с ней), остаётся прогиб
// СЛЕДУЮЩЕЙ -- он описывает уже настоящий, ненулевой сегмент.
Polyline weldClosedDuplicates(const Polyline& poly) {
    if(!poly.closed || poly.size() < 3) return poly;

    Polyline out;
    out.closed = poly.closed;
    out.width = poly.width;
    out.reserve(poly.size());
    for(const Vertex& v: poly) {
        if(!out.empty() && static_cast<QPointF>(out.back()) == static_cast<QPointF>(v)) {
            out.back().bulge = v.bulge; // прогиб исчезнувшего ребра теряется, следующего -- остаётся
            continue;
        }
        out.push_back(v);
    }
    // Замыкающий стык: последняя вершина может лечь на первую точно так же.
    // Прогиб первой уже описывает ЕЁ СОБСТВЕННЫЙ (настоящий) исходящий
    // сегмент и трогать его незачем -- отбрасывается только сама
    // последняя вершина: ребро от неё к первой всё равно нулевое.
    if(out.size() > 1 && static_cast<QPointF>(out.back()) == static_cast<QPointF>(out.front()))
        out.pop_back();
    return out;
}

// Убирает лишние вершины на ПРЯМЫХ участках контура (обе смежные стороны --
// отрезки, не дуги). Две причины, один проход:
//
//   * коллинеарные соседние отрезки схлопываются в один: свип режет прямую
//     сторону на куски по вертикальным касательным и точкам касания, и
//     наружу уходят три-четыре отрезка вместо одного. Порог -- допуск
//     сварки: точка отстоит от прямой между соседями меньше, чем домен
//     вообще различает точки;
//   * швы объединения: точка в единицах микрон от прямой, а сторона до неё
//     или после -- сама в единицы микрон. Для формы ничего не меняет, а
//     потребителей, рассчитанных на вход без вырожденно коротких сторон
//     (Boost.Polygon voronoi_builder), такой шов ломает. Порог 10 мкм --
//     заведомо мельче любой настоящей черты платы.
//
// Ни в одном случае форма не меняется больше чем на порог, дуги не трогаются.
// Порог -- на ВСЮ цепочку выброшенных подряд точек, а не на каждую в отдельности:
// кривая, мелко нарезанная файлом, вся состоит из сторон короче 10 мкм, и без
// учёта накопленного такой контур съедался целиком.
Polyline removeCollinearSlivers(const Polyline& poly) {
    if(poly.size() < 3) return poly;
    constexpr double sliverLen = 1e-2; // 10 мкм

    Polyline out = poly;
    out.closed = poly.closed;
    out.width = poly.width;

    // drift[i] -- на сколько уже выброшенные точки могут отстоять от стороны,
    // начинающейся в вершине i (оценка сверху: отклонения складываются).
    std::vector<double> drift(out.size());

    // Контур, который весь меньше порога, чертой платы быть не может -- обрывок
    // схлопывается без оглядки на накопленное.
    const QRectF bounds = poly.boundingRect();
    const double maxDrift = std::hypot(bounds.width(), bounds.height()) < sliverLen
        ? std::numeric_limits<double>::infinity()
        : sliverLen;

    // Есть ли что убирать -- в вершине i, между соседями a и c. Замыкающая
    // пара незамкнутой полилинии не рассматривается: у её концов соседа с
    // одной стороны нет.
    double merged{}; // drift стороны, которая останется вместо двух
    auto redundant = [&](std::size_t i) {
        const std::size_t n = out.size();
        if(!out.closed && (i == 0 || i + 1 == n)) return false;
        const std::size_t prev = (i + n - 1) % n;
        const std::size_t next = (i + 1) % n;
        if(out[i].isArc() || out[prev].isArc()) return false; // трогаем только прямые стороны

        const QPointF a = out[prev], b = out[i], c = out[next];
        const double baseLen = std::hypot(c.x() - a.x(), c.y() - a.y());
        if(baseLen < 1e-12) return false; // a и c сами почти совпали -- отдельный случай, не наш
        const double dist = std::abs((b.x() - a.x()) * (c.y() - a.y()) - (b.y() - a.y()) * (c.x() - a.x())) / baseLen;

        merged = std::max(drift[prev], drift[i]) + dist;
        if(merged > maxDrift) return false;

        if(dist < exitWeldTolerance) { // коллинеарно -- но только если b МЕЖДУ a и c, а не шип назад
            const double dot = (b.x() - a.x()) * (c.x() - a.x()) + (b.y() - a.y()) * (c.y() - a.y());
            return dot > 0.0 && dot < baseLen * baseLen;
        }
        const double sideLen = std::hypot(c.x() - b.x(), c.y() - b.y());
        const double prevLen = std::hypot(b.x() - a.x(), b.y() - a.y());
        return std::min(sideLen, prevLen) < sliverLen && dist < sliverLen;
    };

    auto drop = [&](std::size_t i) {
        drift[(i + out.size() - 1) % out.size()] = merged;
        out.erase(out.begin() + static_cast<std::ptrdiff_t>(i));
        drift.erase(drift.begin() + static_cast<std::ptrdiff_t>(i));
    };

    for(std::size_t i{}; i < out.size() && out.size() >= 3;) {
        if(redundant(i)) {
            drop(i);
            if(i) --i; // сосед слева мог стать лишним
        } else
            ++i;
    }
    // Стык через начало: первая вершина проверяется последней, когда её
    // соседи уже окончательны.
    while(out.closed && out.size() >= 3 && redundant(0))
        drop(0);
    return out;
}

} // namespace

namespace {

// Одна попытка сборки: третья точка каждой дуги берётся на параметре `t`
// вместо жёсткой середины. Возвращает nullopt, если сборка в принципе
// невозможна (вырожденный контур) -- отдельно от того, вышел ли результат
// ПРАВИЛЬНЫМ: это проверяет уже toGPoly, у которого есть с чем сравнить
// (bulge-вид), а не эта функция.
std::optional<GPoly> buildGPoly(const Polyline& poly, double t) {
    const Traits traits;
    auto makeX = traits.make_x_monotone_2_object();

    std::vector<XCurve> xcurves;
    auto addCurve = [&](const Curve& curve) {
        std::vector<std::variant<Traits::Point_2, XCurve>> pieces;
        makeX(curve, std::back_inserter(pieces));
        for(const auto& piece: pieces)
            if(const XCurve* xc = std::get_if<XCurve>(&piece)) xcurves.push_back(*xc);
    };

    // Полная окружность -- КАНОНИЧЕСКИ, одной точной Circle_2 из центра и
    // квадрата радиуса. Так диски скруглений вокруг общей вершины двух
    // рёбер (см. OffsetCapsules.h) дают буквально одну и ту же окружность,
    // и объединение сливает их без микрозигзага двух «почти одинаковых»
    // окружностей, построенных из разных троек точек.
    if(const auto circle = Offset::fullCircleOf(poly)) {
        const K::FT cx(circle->first.x()), cy(circle->first.y());
        const K::FT r2 = CGAL::square(K::FT(circle->second));
        addCurve(Curve(K::Circle_2(K::Point_2(cx, cy), r2, CGAL::COUNTERCLOCKWISE)));
        return GPoly(xcurves.begin(), xcurves.end());
    }

    const std::size_t n = poly.size();
    for(std::size_t i = 0; i < n; ++i) {
        const Vertex& from = poly[i];
        const Vertex& to = poly[(i + 1) % n];
        const K::Point_2 src(from.x(), from.y());
        const K::Point_2 tgt(to.x(), to.y());
        if(src == tgt) continue; // вырожденное ребро
        // Почти нулевой прогиб -- прямая: сагитта такой «дуги» тонет ниже
        // double-эпсилона, три опорные точки выходят коллинеарными, и
        // конструктор дуги по трём точкам на этом ломается. Микрохорда --
        // так же: середину дуги пришлось бы делить на почти ноль.
        if(std::abs(from.bulge) < weldTolerance
            || std::hypot(to.x() - from.x(), to.y() - from.y()) < weldTolerance) {
            addCurve(Curve(K::Segment_2(src, tgt)));
        } else {
            // Дуга больше четверти оборота строится КУСКАМИ: по тройке точек
            // на большой дуге CGAL изредка стабильно собирает её ДОПОЛНЕНИЕ
            // (точная площадь уезжает ровно на pi*r^2 против bulge-вида), и
            // выбор третьей точки внутри целой дуги это не лечит -- см.
            // историю с перебором t в toGPoly. У куска не длиннее 90°
            // неоднозначности нет; стыки кусков -- одни и те же double-точки,
            // контур остаётся замкнутым точно.
            const double theta = 4.0 * std::atan(from.bulge);
            const int pieces = std::max(1, int(std::ceil(std::abs(theta) / (pi / 2.0))));
            K::Point_2 a = src;
            for(int k = 1; k <= pieces; ++k) {
                const QPointF m = arcPointAt(from, to, from.bulge, (k - 1 + t) / pieces);
                const K::Point_2 mid(m.x(), m.y());
                if(k == pieces) {
                    addCurve(Curve(a, mid, tgt));
                } else {
                    const QPointF e = arcPointAt(from, to, from.bulge, double(k) / pieces);
                    const K::Point_2 b(e.x(), e.y());
                    addCurve(Curve(a, mid, b));
                    a = b;
                }
            }
        }
    }
    if(xcurves.empty()) return std::nullopt;

    GPoly pgn(xcurves.begin(), xcurves.end());
    if(pgn.orientation() == CGAL::CLOCKWISE) pgn.reverse_orientation();
    return pgn;
}

} // namespace

std::optional<GPoly> toGPoly(const Polyline& rawPoly, bool report) {
    const Polyline poly = weldClosedDuplicates(rawPoly);
    if(!poly.closed || poly.size() < 2) return std::nullopt;

    // NaN/inf до точного домена не допускаются: GMP на NaN не бросает
    // исключение, а абортит процесс изнутри mpq_set_d.
    for(const Vertex& v: poly)
        if(!std::isfinite(v.x()) || !std::isfinite(v.y()) || !std::isfinite(v.bulge)) {
            qWarning("toGPoly: контур с нечисловой координатой отброшен (вершин %zu)",
                poly.size());
            return std::nullopt;
        }

    // Двумя вершинами замкнутый контур задают только дуги: у окружности
    // это два полукруга, у линзы -- две дуги навстречу. Те же две вершины
    // без прогибов -- отрезок, пройденный туда и обратно; площади у него
    // нет, а точный свип на такой «границе» падает изнутри CGAL, не
    // доходя до нашей же проверки валидности.
    if(poly.size() == 2 && poly[0].bulge == 0.0 && poly[1].bulge == 0.0) return std::nullopt;

    // Сливер разбиения, доживший до double. Точное разбиение упирается в
    // касания (окружность, задевающая грань выреза, -- обычное дело у
    // апертур-макросов), и на выдаче наружу такое касание округляется в
    // микроконтур шириной в наноны. Площади у него нет, зато точная кривая,
    // построенная по трём почти совпавшим точкам, вырождается -- и CGAL
    // падает на ней ИЗНУТРИ orientation(), не доходя до проверки валидности
    // ниже.
    //
    // Отбор именно по ПЛОЩАДИ, а не по нулевому прогибу или размаху: у
    // сливера и то и другое ненулевое, просто ничтожное, а порог в квадрат
    // допуска сварки (1e-18 мм², то есть аттометр в квадрате) ни одну
    // настоящую деталь не заденет.
    constexpr double degenerateArea = weldTolerance * weldTolerance;
    if(std::abs(poly.signedArea()) < degenerateArea) return std::nullopt;

    const double bulgeArea = std::abs(poly.area());

    // Редкий, но настоящий сбой построения дуги по трём точкам: третья
    // точка (arcPointAt) сама по себе верна, но конструктор CGAL, получив
    // её вместе с концами, изредка собирает БОЛЬШУЮ дугу вместо малой --
    // почему именно, не выяснено, воспроизводится независимо от переноса,
    // на самой ПЕРВОЙ сборке контура. Результат остаётся ПРОСТЫМ
    // многоугольником (is_valid его не ловит), но с площадью, разительно
    // отличной от той, что даёт сам bulge-вид собственной, не зависящей от
    // CGAL формулой (Polyline::area()).
    //
    // Средство -- взять третью точку НЕ на середине дуги: другая точка --
    // другая тройка координат, и практика показывает, что CGAL с ней
    // справляется. Перебор из пяти точек на gerber1.gbr вытащил все контуры
    // до единого; если и он не помог, контур бракуется тем же путём, что и
    // невалидный -- лучше потерять деталь, чем залить чужую дырку медью.
    int invalid{}, mismatch{};
    double lastExactArea{};
    for(const double t: {0.5, 0.35, 0.65, 0.2, 0.8}) {
        std::optional<GPoly> pgn = buildGPoly(poly, t);
        if(!pgn) return std::nullopt; // вырожден -- другая точка дуги тут не поможет

        // Контур, прошедший round-trip через double (например, поданный
        // обратно результат прежней операции), может нести микросамокасание
        // -- точный свип такого ввода не переживает и падает внутри CGAL.
        // Валидируем сами и отбраковываем заранее: вызвавший решит, что с
        // контуром делать. Именно от этого и спасает хранение геометрии в
        // точном домене -- обёртки Polygon/Polygons (DxfPolygon.h)
        // существуют ради него.
        const Traits traits;
        if(!CGAL::is_valid_unknown_polygon(*pgn, traits)) {
            ++invalid;
            continue;
        }

        const double exactArea = std::abs(Cgal::signedArea(*pgn));
        const double areaScale = std::max(exactArea, bulgeArea);
        if(areaScale > 0.0 && std::abs(exactArea - bulgeArea) > 1e-6 * areaScale) {
            ++mismatch;
            lastExactArea = exactArea;
            continue;
        }

        return pgn;
    }
    // Потеря детали -- не повод молчать: контур виден в логе, а не «куда-то
    // делась медь» через полгода.
    if(report)
        qWarning("toGPoly: контур отброшен (вершин %zu, площадь %.9g/точная %.9g; invalid %d, "
                 "расхождение площади %d из 5 попыток)",
            poly.size(), bulgeArea, lastExactArea, invalid, mismatch);
    return std::nullopt;
}

std::vector<GPoly> toValidParts(const Polyline& contour) {
    std::vector<GPoly> parts;
    auto split = [&parts](this auto&& self, Polyline piece) -> void {
        piece.closed = true;
        if(auto whole = toGPoly(piece, false)) {
            parts.push_back(std::move(*whole));
            return;
        }
        const std::size_t n = piece.size();
        if(n > 3) {
            const auto middle = piece.begin() + static_cast<std::ptrdiff_t>(n / 2);
            Polyline head(piece.begin(), middle + 1), tail(middle, piece.end());
            tail.push_back(piece.front());
            head.back().bulge = tail.back().bulge = 0.0; // хорда, туда и обратно
            self(std::move(head));
            self(std::move(tail));
            return;
        }
        // Делить дальше некуда: сегмент под каждой дугой и треугольник из хорд.
        bool arcs{};
        for(std::size_t i{}; i < n; ++i) {
            if(!piece[i].isArc()) continue;
            arcs = true;
            Polyline segment;
            segment.push_back(piece[i]);
            segment.emplace_back(static_cast<const QPointF&>(piece[(i + 1) % n]));
            segment.closed = true;
            if(auto exact = toGPoly(segment, false)) parts.push_back(std::move(*exact));
        }
        if(!arcs || n < 3) return;
        for(Vertex& vertex: piece) vertex.bulge = 0.0;
        if(auto exact = toGPoly(piece, false)) parts.push_back(std::move(*exact));
    };
    split(contour);
    return parts;
}

namespace {

// Многоугольник, целиком накрывающий контур, обойдённый против часовой.
// Выпуклая дуга заменяется касательными, вогнутая -- хордами: и те и другие
// лежат с внешней стороны контура, не дальше `excess` от него.
Polyline circumscribed(const Polyline& contour, double excess) {
    Polyline out;
    out.closed = true;
    for(const auto& [from, to]: segments(contour)) {
        out.emplace_back(static_cast<const QPointF&>(from));
        const auto arc = arcOf(from, to, from.bulge);
        if(!arc) continue;
        const double step = std::min(pi / 4.0, 2.0 * std::acos(arc->radius / (arc->radius + excess)));
        const int count = std::max(1, int(std::ceil(std::abs(arc->theta) / step)));
        if(arc->theta > 0.0) {
            const double radius = arc->radius / std::cos(arc->theta / count / 2.0);
            for(int i{}; i < count; ++i) {
                const double angle = arc->startAngle + arc->theta * (i + 0.5) / count;
                out.emplace_back(arc->center + QPointF{std::cos(angle), std::sin(angle)} * radius);
            }
        } else
            for(int i = 1; i < count; ++i) out.emplace_back(arc->pointAt(double(i) / count));
    }
    return out;
}

} // namespace

std::optional<GPoly> capsuleToGPoly(const Polyline& capsule) {
    if(auto exact = toGPoly(capsule)) return exact;
    if(std::abs(capsule.signedArea()) < weldTolerance * weldTolerance) return std::nullopt; // накрывать нечего
    auto replacement = toGPoly(circumscribed(capsule, exitWeldTolerance));
    if(replacement)
        qWarning("capsuleToGPoly: отброшенный контур -- капсула офсета, вместо неё взят описанный многоугольник");
    return replacement;
}

// Куски ОДНОЙ дуги: свип рубит границу по вертикальным касательным, и целая
// дуга выходит из него двумя-тремя x-монотонными кусками.
//
// Сперва спрашиваем точный домен: у кусков, нарезанных из одной кривой,
// опорная окружность буквально одна и та же, и предикат CGAL отвечает без
// всяких допусков.
//
// Но одной окружности мало быть одной ГЕОМЕТРИЧЕСКИ -- надо, чтобы она была
// одной и по числам. Соседние дуги приходят из РАЗНЫХ капсул (см.
// offsetcapsules.h), у каждой центр посчитан своей арифметикой в double, и
// две половины одной исходной окружности дают центры, совпадающие лишь до
// последних битов. Точный предикат такие честно разводит, а это одна дуга --
// потому вторым заходом сверяем центр и радиус с тем же допуском, каким
// свариваются микрокривые на выходе. Дальше этого допуска геометрия всё
// равно не живёт.
// Запас на «одну и ту же окружность, посчитанную дважды». Точный домен хранит
// числа алгебраически, но СРАВНИВАТЬ их здесь приходится уже в double: центр
// капсулы (offsetcapsules.h) и сам считался в double, и до предиката CGAL
// доезжает через перевод. Каждый перевод и каждое действие съедают младшие
// биты, поэтому берётся относительный запас в пару десятков бит -- заведомо
// больше этого шума и заведомо меньше любой настоящей геометрии, где даже
// микрон это 1e-3.
constexpr double exactCircleTolerance = 1e-12;

bool sameSupport(const XCurve& a, const CurveGeometry& ga, const XCurve& b, const CurveGeometry& gb) {
    if(a.is_linear() || b.is_linear()) return false;
    if(a.orientation() != b.orientation()) return false;
    // Точный путь: у кусков, нарезанных свипом из ОДНОЙ кривой, опорная
    // окружность буквально одна и та же -- предикат CGAL, без допусков вовсе.
    if(a.supporting_circle() == b.supporting_circle()) return true;
    // Иначе -- окружности, построенные порознь. Масштаб берётся по самой
    // геометрии: у дуги радиусом в метр и шум крупнее, чем у дуги в микрон.
    const double scale = std::max({1.0, ga.radius, std::hypot(ga.center.x(), ga.center.y())});
    return std::hypot(ga.center.x() - gb.center.x(), ga.center.y() - gb.center.y()) <= exactCircleTolerance * scale
        && std::abs(ga.radius - gb.radius) <= exactCircleTolerance * scale;
}

Polyline toPolyline(const GPoly& pgn) {
    Polyline out;
    out.closed = true;

    // Опорная кривая последней вершины и её НАКОПЛЕННЫЙ размах: к ним и
    // прирастают следующие куски той же дуги. Кривая держится КОПИЕЙ -- что
    // отдаёт итератор кривых, ссылку или значение, зависит от представления
    // полигона, и указателю тут доверять нельзя.
    std::optional<XCurve> lastCurve;
    CurveGeometry lastGeom;
    double lastSweep{};

    for(auto it = pgn.curves_begin(); it != pgn.curves_end(); ++it) {
        const CurveGeometry curve = geometryOf(*it);
        const QPointF src = curve.from;
        const double bulge = curve.linear ? 0.0 : std::tan(curve.sweep / 4.0);

        // Продолжение той же дуги: своей вершины ему не нужно, у предыдущей
        // просто растёт размах. Прогиб больше единицы -- законная дуга больше
        // полуокружности, центр у неё берётся ровно так же (Geo::arcOf).
        //
        // Кусок, которым дуга замыкается на собственное начало, -- это уже
        // ОКРУЖНОСТЬ, а она прогибом не выражается и держится двумя
        // половинами. Ловить её по размаху нельзя: размах куска считается по
        // округлённым концам, и у окружности, нарезанной свипом на несколько
        // кусков, сумма недобирает до 2*pi на ~1e-8 -- порог maxBulgeSweep
        // такой «оборот» пропускал, контур схлопывался в одну вершину с
        // прогибом ~1e8, и contours() браковал её как вырожденную: в pocket
        // так пропадали все витки заливки круглой дырки, кроме первого.
        // Замыкание -- признак геометрический (конец куска у начала
        // накопленной дуги, допуск сварки), и размах вместе с этим куском больше
        // полуоборота: конец у самого начала бывает и у МИКРОдуги в пару
        // нанометров, а та никакая не окружность. Без этого куска судить нельзя:
        // разрезанная ровно пополам окружность набирает к нему чуть меньше pi.
        //
        // Замыкающий микрокусок (короче допуска) принимается и без общей
        // опорной окружности: у капсул из разных построений центры сходятся
        // не всегда, и иначе он ложился бы отдельной вершиной впритык к
        // началу -- контур из дуги в почти полный оборот и микродуги, который
        // на выводе схлопывается в «G2 I J» без X и Y.
        const bool closes = lastCurve && !out.empty() && std::abs(lastSweep + curve.sweep) > pi
            && std::hypot(curve.to.x() - QPointF(out.back()).x(), curve.to.y() - QPointF(out.back()).y())
                < exitWeldTolerance;
        const bool micro = std::hypot(curve.to.x() - src.x(), curve.to.y() - src.y()) < exitWeldTolerance;
        if(lastCurve && (sameSupport(*lastCurve, lastGeom, *it, curve) || (closes && micro))
            && std::abs(lastSweep + curve.sweep) < maxBulgeSweep) {
            const QPointF start = out.back();
            lastSweep += curve.sweep;
            if(closes) {
                // Накопленная дуга делится пополам: вторая вершина --
                // диаметрально противоположная точка. Отдельно отбрасывать
                // замыкающий кусок нельзя -- микрокусок ниже сварился бы с
                // началом и унёс прогиб всей окружности.
                // Недобор до полного оборота -- шум округления концов, и
                // половины берутся ровно по pi: прогиб +-1, как у Geo::circle,
                // -- по нему окружность узнаёт и вывод УП.
                const double half = std::copysign(pi, lastSweep);
                out.back().bulge = std::copysign(1.0, half);
                out.emplace_back(lastGeom.center * 2.0 - start, std::copysign(1.0, half));
                lastSweep = half;
            } else
                out.back().bulge = std::tan(lastSweep / 4.0);
            lastCurve = *it, lastGeom = curve;
            continue;
        }
        // Микрокривая точного разбиения после округления в double
        // вырождается. Схлопываем МИКРОКРИВУЮ: если предыдущая вершина
        // легла вплотную, текущая забирает её позицию и прогиб -- выбросить
        // текущую вершину нельзя, с ней пропал бы прогиб целой настоящей
        // дуги, начинающейся сразу за микрофрагментом.
        if(!out.empty()
            && std::hypot(src.x() - QPointF(out.back()).x(), src.y() - QPointF(out.back()).y())
                < exitWeldTolerance) {
            out.back().bulge = bulge;
            lastCurve = *it, lastGeom = curve, lastSweep = curve.sweep;
            continue;
        }
        out.emplace_back(src, bulge);
        lastCurve = *it, lastGeom = curve, lastSweep = curve.sweep;
    }
    // Микрокривая могла оказаться и замыкающей: последняя вершина вплотную
    // к первой -- это её же дубль.
    if(out.size() > 1
        && std::hypot(QPointF(out.back()).x() - QPointF(out.front()).x(),
               QPointF(out.back()).y() - QPointF(out.front()).y())
            < exitWeldTolerance)
        out.pop_back();

    out = removeCollinearSlivers(out);
    stitchArcs(out);
    return out;
}

// Публичная обёртка (geo/parallel.h): реализация живёт здесь, рядом с
// рабочими потоками точной геометрии, чтобы вложенность и отмена были
// общими для внутренних и внешних вызовов.
} // namespace Geo::Cgal

void Geo::parallelFor(std::size_t count, const std::function<void(std::size_t)>& body,
    std::size_t minBatch) {
    Cgal::parallelFor(count, body, minBatch);
}

namespace Geo::Cgal {

void parallelFor(std::size_t count, const std::function<void(std::size_t)>& body,
    std::size_t minBatch) {
    const unsigned workers = insideParallel
        ? 1
        : std::min<std::size_t>(workerCount(), count / std::max<std::size_t>(minBatch, 1));
    if(workers < 2) {
        for(std::size_t i = 0; i < count; ++i) body(i);
        return;
    }

    // Индексы разбираются на лету, а не режутся на равные доли: контуры
    // сильно разной величины, и поделённые поровну доли потоков разошлись бы
    // по времени в разы.
    std::atomic<std::size_t> next{0};
    std::vector<std::exception_ptr> failures(workers);
    // Область отмены -- thread_local, и рабочий поток её не унаследует сам:
    // токен приходится занести в него вручную, иначе длинная операция
    // окажется непрерываемой ровно там, где она дольше всего и считает.
    const std::stop_token token = cancelToken();
    {
        std::vector<std::jthread> pool;
        pool.reserve(workers);
        for(unsigned w = 0; w < workers; ++w)
            pool.emplace_back([&, w] {
                CancelScope scope{token};
                insideParallel = true;
                for(std::size_t i = next++; i < count; i = next++) try {
                        checkCancelled();
                        body(i);
                    } catch(...) {
                        failures[w] = std::current_exception();
                        return;
                    }
            });
    }
    for(const std::exception_ptr& failure: failures)
        if(failure) std::rethrow_exception(failure);
}

// Куски бывают двух видов -- голые контуры и целые тела с дырками, -- а
// разбор один и тот же: у General_polygon_set_2 join() принимает и то и
// другое. Операция тоже параметр: дереву годится любая, которой всё равно,
// как расставлены скобки и в каком порядке идут куски, -- объединение и XOR.
// merge(region, begin, end) сливает в region пачку кусков,
// merge(region, other) -- соседний регион.
template <typename Part, typename Merge>
void mergeAllImpl(PolySet& region, std::vector<Part> parts, const Merge& merge) {
    if(parts.empty()) return;

    const std::size_t n = parts.size();
    const unsigned workers = workerCount();
    const std::size_t chunks = std::min(chunksPerWorker * workers, n / minChunkSize);
    if(chunks < 2 || (insideParallel && n < minNestedParts)) {
        merge(region, parts.begin(), parts.end());
        return;
    }
    // Вложенность (вызов из тела parallelFor) дерево слияний на БОЛЬШОМ числе
    // кусков НЕ гасит, и это взвешенно: задачи внешнего уровня бывают несравнимы -- одно
    // огромное тело и десятки мелких, -- и погашенное дерево оставляло бы
    // всю громаду одному потоку, пока остальные простаивают. Лишние потоки
    // при ровных задачах стоят дешевле (замерено: в пределах шума), чем
    // одинокая громада при кривых.

    sortSpatially(parts);

    // Нулевой кусок объединяется прямо в region: перемещения у
    // General_polygon_set_2 нет, и отдать результат наружу иначе как лишней
    // полной копией готового разбиения не вышло бы.
    std::vector<PolySet> tail(chunks - 1);
    auto chunk = [&](std::size_t i) -> PolySet& { return i ? tail[i - 1] : region; };

    // Исключение из потока наружу не выпустишь -- CGAL бросает на невалидном
    // вводе, и такой поток унёс бы с собой всю программу. Ловим у себя и
    // перебрасываем уже в вызывающем.
    std::vector<std::exception_ptr> failures(chunks);

    // Область отмены -- thread_local; в рабочие потоки её надо занести явно.
    const std::stop_token token = cancelToken();

    std::atomic<std::size_t> next{0};
    auto buildChunks = [&] {
        CancelScope scope{token};
        insideParallel = true;
        for(std::size_t i = next++; i < chunks; i = next++) {
            const std::size_t from = n * i / chunks, to = n * (i + 1) / chunks;
            try {
                checkCancelled();
                merge(chunk(i), parts.begin() + from, parts.begin() + to);
            } catch(...) {
                failures[i] = std::current_exception();
            }
        }
    };
    {
        // Потоков не больше, чем кусков: лишние только родились бы и вышли.
        const std::size_t threads = std::min<std::size_t>(workers, chunks);
        std::vector<std::jthread> pool;
        pool.reserve(threads);
        for(std::size_t w = 0; w < threads; ++w) pool.emplace_back(buildChunks);
    }

    // Дерево слияний: на каждом уровне пары независимы и идут параллельно,
    // так что уровней log2(chunks) с убывающим параллелизмом. Пары -- всегда
    // соседние, иначе пространственная связность, ради которой куски и
    // отсортированы, рассыпалась бы на первом же уровне.
    for(std::size_t step = 1; step < chunks; step *= 2) {
        std::vector<std::jthread> level;
        for(std::size_t i = 0; i + step < chunks; i += 2 * step)
            level.emplace_back([&, i, step] {
                CancelScope scope{token};
                insideParallel = true;
                if(failures[i] || failures[i + step]) return;
                try {
                    checkCancelled();
                    merge(chunk(i), chunk(i + step));
                } catch(...) {
                    failures[i] = std::current_exception();
                }
            });
    }

    for(const std::exception_ptr& failure: failures)
        if(failure) std::rethrow_exception(failure);
}

namespace {

struct Join {
    void operator()(PolySet& region, auto begin, auto end) const { region.join(begin, end); }
    void operator()(PolySet& region, const PolySet& other) const { region.join(other); }
};

struct Xor {
    void operator()(PolySet& region, auto begin, auto end) const { region.symmetric_difference(begin, end); }
    void operator()(PolySet& region, const PolySet& other) const { region.symmetric_difference(other); }
};

} // namespace

void joinAll(PolySet& region, std::vector<GPoly> parts) {
    mergeAllImpl(region, std::move(parts), Join{});
}

void joinAll(PolySet& region, std::vector<GPolyWH> parts) {
    mergeAllImpl(region, std::move(parts), Join{});
}

void xorAll(PolySet& region, std::vector<GPoly> parts) {
    mergeAllImpl(region, std::move(parts), Xor{});
}

namespace {

// Точка кривой (source()/target()) хранит координаты как Sqrt_extension --
// у пересечения дуги с дугой они, вообще говоря, иррациональны (корень из
// рационального). Сдвиг на рациональные (dx, dy) складывается с этим числом
// как есть, не трогая сам корень: a + b*sqrt(r) + dx = (a+dx) + b*sqrt(r).
Traits::Point_2 shiftPoint(const Traits::Point_2& p, const K::FT& dx, const K::FT& dy) {
    return Traits::Point_2(p.x() + dx, p.y() + dy);
}

// Одна x-монотонная кривая точного контура, сдвинутая на (dx, dy). Прямая
// пересобирается по СВОИМ коэффициентам (a*x+b*y+c=0 переходит в
// a*x+b*y+(c-a*dx-b*dy)=0 -- школьная подстановка x=x'-dx, y=y'-dy), дуга --
// по центру опорной окружности; радиус, ориентация и то, какая это ветвь
// окружности, переносятся без изменений -- сдвиг их не трогает вовсе.
XCurve translateCurve(const XCurve& xc, const K::FT& dx, const K::FT& dy) {
    const Traits::Point_2 src = shiftPoint(xc.source(), dx, dy);
    const Traits::Point_2 tgt = shiftPoint(xc.target(), dx, dy);

    if(xc.is_linear()) {
        const K::Line_2& line = xc.supporting_line();
        const K::Line_2 shifted(line.a(), line.b(), line.c() - line.a() * dx - line.b() * dy);
        return XCurve(shifted, src, tgt);
    }

    const K::Circle_2& circ = xc.supporting_circle();
    const K::Point_2 center(circ.center().x() + dx, circ.center().y() + dy);
    const K::Circle_2 shifted(center, circ.squared_radius(), circ.orientation());
    return XCurve(shifted, src, tgt, xc.orientation());
}

GPoly translatePoly(const GPoly& pgn, const K::FT& dx, const K::FT& dy) {
    std::vector<XCurve> shifted;
    shifted.reserve(pgn.size());
    for(auto it = pgn.curves_begin(); it != pgn.curves_end(); ++it)
        shifted.push_back(translateCurve(*it, dx, dy));
    return GPoly(shifted.begin(), shifted.end());
}

} // namespace

GPolyWH translate(const GPolyWH& pgn, double dx, double dy) {
    const K::FT fdx(dx), fdy(dy);

    std::vector<GPoly> holes;
    holes.reserve(pgn.number_of_holes());
    for(auto it = pgn.holes_begin(); it != pgn.holes_end(); ++it)
        holes.push_back(translatePoly(*it, fdx, fdy));

    // Неограниченный кусок (дополнение региона) внешней границы не имеет --
    // сдвигать нечего, дырки при этом переносятся как обычно: они и задают
    // собой всё, чем такой кусок отличается от целой плоскости.
    // is_unbounded() -- это и есть пустая внешняя граница, поэтому её
    // достаточно оставить пустой (конструктор по умолчанию).
    if(pgn.is_unbounded()) {
        GPolyWH result;
        for(GPoly& hole: holes) result.add_hole(std::move(hole));
        return result;
    }

    return GPolyWH(translatePoly(pgn.outer_boundary(), fdx, fdy), holes.begin(), holes.end());
}

void appendToPath(QPainterPath& path, const GPoly& pgn) {
    bool first = true;
    for(auto it = pgn.curves_begin(); it != pgn.curves_end(); ++it) {
        const CurveGeometry curve = geometryOf(*it);
        if(first) {
            path.moveTo(curve.from);
            first = false;
        }

        if(curve.linear) {
            path.lineTo(curve.to);
            continue;
        }

        // Углы у arcTo отсчитываются в другую сторону -- отсюда минусы (та
        // же договорённость, что и в Polyline::toPath()).
        constexpr double toDeg = 180.0 / std::numbers::pi;
        const double start = std::atan2(curve.from.y() - curve.center.y(), curve.from.x() - curve.center.x());
        const QRectF box(curve.center.x() - curve.radius, curve.center.y() - curve.radius,
            2.0 * curve.radius, 2.0 * curve.radius);
        path.arcTo(box, -start * toDeg, -curve.sweep * toDeg);
    }
    if(!first) path.closeSubpath();
}

QRectF boundingRect(const GPoly& pgn) {
    // Габарит СВОЙ, а не CGAL-овский. У того (Circle_segment_2::bbox) дуга
    // всегда растянута до края опорной окружности: у верхней дуги верх
    // берётся по макушке круга, у нижней низ -- по донышку, попадают они в
    // саму дугу или нет. Четверть окружности отдаёт габарит целого круга --
    // и штрих вдоль дуги «вырастает» на её радиус, хотя на экране его там
    // нет.
    //
    // Здесь x-монотонность кривой доведена до конца: по x крайние точки --
    // это концы, а по y к ним добавляется макушка (или донышко) окружности,
    // и только если она попала в размах кривой по x.
    bool empty = true;
    double xmin{}, xmax{}, ymin{}, ymax{};
    auto grow = [&](QPointF point) {
        if(empty) {
            xmin = xmax = point.x(), ymin = ymax = point.y(), empty = false;
            return;
        }
        xmin = std::min(xmin, point.x()), xmax = std::max(xmax, point.x());
        ymin = std::min(ymin, point.y()), ymax = std::max(ymax, point.y());
    };

    for(auto it = pgn.curves_begin(); it != pgn.curves_end(); ++it) {
        const CurveGeometry curve = geometryOf(*it);
        grow(curve.from);
        grow(curve.to);
        if(curve.linear) continue;
        const double left = std::min(curve.from.x(), curve.to.x());
        const double right = std::max(curve.from.x(), curve.to.x());
        if(curve.center.x() <= left || curve.center.x() >= right) continue;
        // Какая из ветвей -- тем же признаком, что и в crossesRayUp.
        const bool upper = (curve.sweep > 0.0) == (curve.to.x() < curve.from.x());
        grow({curve.center.x(), curve.center.y() + (upper ? curve.radius : -curve.radius)});
    }

    if(empty) return {};
    return QRectF{
        QPointF{xmin, ymin},
        QPointF{xmax, ymax}
    };
}

double signedArea(const GPoly& pgn) {
    // Формула шнурков по концам кривых плюс «довесок» дуги над своей
    // хордой -- сегмент круга площадью R^2 (размах - sin размаха) / 2. У
    // дуги по часовой стрелке размах отрицателен, и довесок сам собой
    // вычитается.
    double total = 0.0;
    for(auto it = pgn.curves_begin(); it != pgn.curves_end(); ++it) {
        const CurveGeometry curve = geometryOf(*it);
        total += curve.from.x() * curve.to.y() - curve.to.x() * curve.from.y();
        if(!curve.linear)
            total += curve.radius * curve.radius * (curve.sweep - std::sin(curve.sweep));
    }
    return total / 2.0;
}

double perimeter(const GPoly& pgn) {
    double total = 0.0;
    for(auto it = pgn.curves_begin(); it != pgn.curves_end(); ++it) {
        const CurveGeometry curve = geometryOf(*it);
        total += curve.linear
            ? std::hypot(curve.to.x() - curve.from.x(), curve.to.y() - curve.from.y())
            : curve.radius * std::abs(curve.sweep);
    }
    return total;
}

bool insideContour(const GPoly& pgn, QPointF point) {
    bool inside = false;
    for(auto it = pgn.curves_begin(); it != pgn.curves_end(); ++it)
        if(crossesRayUp(geometryOf(*it), point)) inside = !inside;
    return inside;
}

double area(const GPolyWH& pwh) {
    if(pwh.is_unbounded()) return 0.0;
    double total = std::abs(signedArea(pwh.outer_boundary()));
    for(auto it = pwh.holes_begin(); it != pwh.holes_end(); ++it) total -= std::abs(signedArea(*it));
    return total;
}

double perimeter(const GPolyWH& pwh) {
    double total = pwh.is_unbounded() ? 0.0 : perimeter(pwh.outer_boundary());
    for(auto it = pwh.holes_begin(); it != pwh.holes_end(); ++it) total += perimeter(*it);
    return total;
}

bool contains(const GPolyWH& pwh, QPointF point) {
    // Неограниченный полигон -- это «вся плоскость минус дырки»: внешней
    // границы у него нет вовсе, так что снаружи оказаться негде.
    if(!pwh.is_unbounded() && !insideContour(pwh.outer_boundary(), point)) return false;
    for(auto it = pwh.holes_begin(); it != pwh.holes_end(); ++it)
        if(insideContour(*it, point)) return false;
    return true;
}

std::vector<GPoly> boundaryCapsules(const PolySet& region, double d) {
    std::vector<GPolyWH> parts;
    region.polygons_with_holes(std::back_inserter(parts));

    Polylines capsules;
    auto addContour = [&](const GPoly& contour) { appendContourCapsules(capsules, contour, d); };
    for(const GPolyWH& part: parts) {
        if(!part.is_unbounded()) addContour(part.outer_boundary());
        for(auto it = part.holes_begin(); it != part.holes_end(); ++it) addContour(*it);
    }

    // Перевод капсул в точный домен -- в несколько потоков, ровно как в
    // конструкторе региона из контуров: у каждой капсулы свой свип, и друг
    // о друге они ничего не знают.
    std::vector<std::optional<GPoly>> exact(capsules.size());
    parallelFor(capsules.size(), [&](std::size_t i) { exact[i] = capsuleToGPoly(capsules[i]); });

    std::vector<GPoly> out;
    out.reserve(capsules.size());
    for(std::optional<GPoly>& pgn: exact)
        if(pgn) out.push_back(std::move(*pgn));
    return out;
}

} // namespace Geo::Cgal
