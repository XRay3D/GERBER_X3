/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.15                                                          *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "profile.h"
#include "app.h"
#include "gc_pathutils.h"
#include "gi_gcpath.h"
#include "gi_point.h"
#include "profile_jsapi.h"
#include "profile_bridges.h"
#include "project.h"
#include "settings.h"

#include "geo/boolean.h"
#include "geo/path.h"
#include "geo/util.h"

#include <map>
#include <optional>
#include <span>
#include <tuple>

namespace Profile {

namespace {

// Жил в myclipper.h вместе с целочисленным клиппером; здесь он нужен сам по
// себе -- половина стороны квадрата, вписанного в пятно фрезы.
constexpr double sqrt1_2 = sqrt2 * 0.5;

// Контур отдельной группой: одна врезка -- один проход. Через emplace_back, а
// не список инициализации: тот всегда копирует.
constexpr auto intoOwnGroup = [](Geo::Polyline&& path) {
    Geo::Polylines group;
    group.emplace_back(std::move(path));
    return group;
};

// Укорачивает полилинию с НАЧАЛА на `length` вдоль пути. Длина считается по
// дуге, а не по хорде, поэтому на скруглении обрезка не промахивается.
// Возвращает false, если укорачивать оказалось нечего -- путь короче.
bool trimFront(Geo::Polyline& path, double length) {
    if(path.size() < 2) return false;
    if(length <= 0.0) return true;
    Geo::Polyline rest = Geo::splitAt(path, length).second;
    if(rest.empty()) return false; // съели весь путь
    rest.width = path.width;
    path = std::move(rest);
    return path.size() >= 2;
}

} // namespace

void Creator::create() {
    createProfile(gcp.tools.front(), gcp.params[GCode::Params::Depth].toDouble());
}

void Creator::createProfile(const Tool& tool, const double depth) {
    // Сигнал о готовности испускает сам Creator::createGc -- прежний Finaly
    // здесь давал вторую отправку того же файла.
    toolDiameter = tool.getDiameter(depth);

    const bool finishing = takeAllowance(tool, depth);

    // Одна сторона открытых линий: у них нет ни вложенности, ни начала, которое
    // можно выбрать, поэтому дальше они идут отдельно от замкнутых контуров.
    Geo::Polylines sides;

    if(gcp.side() == GCode::On) {
        if(gcp.params[TrimmingOpenPaths].toBool())
            trimmingOpenPaths(openSrcPaths);
        returnPs = closedSrc.contours();
    } else
        // С припуском черновой уходит ещё на allowance_: его кромка встаёт не на
        // целевой контур, а на allowance_ дальше от детали, оставляя этот слой
        // чистовому проходу.
        std::tie(returnPs, sides) = targetContours(tool, allowance_);

    if(returnPs.empty() && openSrcPaths.empty() && !finishing) return;

    returnPs = orderContours(std::move(returnPs));
    returnPss.append_range(returnPs | v::as_rvalue | v::transform(intoOwnGroup));
    returnPs.clear();
    GCode::sortByProximity(sides, App::home().pos() + App::zero().pos());
    returnPss.append_range(sides | v::as_rvalue | v::transform(intoOwnGroup));

    if(gcp.side() == GCode::On && openSrcPaths.size()) {
        GCode::mergePolylines(openSrcPaths, App::project().glue(), true);
        GCode::sortByProximity(openSrcPaths, App::home().pos() + App::zero().pos());
        // Каждый открытый путь -- своя группа: одна врезка, один проход.
        returnPss.append_range(openSrcPaths | v::as_rvalue | v::transform(intoOwnGroup));
    }

    // Мостики траекторию здесь НЕ трогают: контур остаётся целым, а над
    // мостами фреза приподнимается горбом уже при выводе УП -- см.
    // File::saveMillingProfileBridges. Форма кладёт центры мостов в
    // gcp.supportCurvess, длину и высоту -- в params.

    const bool corners = gcp.params.contains(TrimmingCorners) && gcp.params[TrimmingCorners].toInt();
    if(corners) r::for_each(returnPss | v::join, [this](Geo::Polyline& path) { cornerTrimming(path); });

    if(finishing) {
        auto [target, open] = targetContours(tool, 0.0);
        // Порядок тот же, что у чернового: изнутри наружу.
        target = orderContours(std::move(target));
        GCode::sortByProximity(open, App::home().pos() + App::zero().pos());
        target.append_range(std::move(open));
        if(corners) r::for_each(target, [this](Geo::Polyline& path) { cornerTrimming(path); });

        Geo::Polylines rough;
        for(const Geo::Polylines& group: returnPss) rough.append_range(group);
        finishWalls(std::move(target), rough.empty() ? Geo::Polygons{} : sweptAlong(std::move(rough), toolDiameter));
    }

    if(returnPss.empty()) return;

    gcp.toolPathss = std::move(returnPss);

    file_ = new File{std::move(gcp)};
    file_->setFileName(tool.nameEnc());
}

std::pair<Geo::Polylines, Geo::Polylines> Creator::targetContours(const Tool& tool, double allowance) const {
    std::pair<Geo::Polylines, Geo::Polylines> result;
    auto& [contours, sides] = result;

    // delta у Geo::Inflate -- ПОЛНАЯ ширина, контур уезжает на её половину, то
    // есть ровно на радиус фрезы. Прежний Inflate64 смещал контур НА delta, и с
    // закомментированным `* 0.5` профиль уходил на целый диаметр -- вдвое дальше
    // нужного.
    const double delta = toolDiameter + 2.0 * allowance;

    // Разбор на тела с отверстиями (groupedPaths) больше не нужен: раздувается
    // сразу весь регион, вложенность у него своя.
    Geo::Polygons closed;
    if(!closedSrc.empty()) {
        closed = toolOffset(closedSrc, gcp.side() == GCode::Outer ? +delta : -delta, tool);
        contours = closed.contours();
    }

    // У линии площади нет: снаружи она обрастает штрихом шириной в диаметр, а
    // внутрь сжимать нечего -- см. geo/boolean.h.
    if(openSrcPaths.empty() || gcp.side() != GCode::Outer) return result;
    const Geo::Polygons strokes = toolOffset(openSrcPaths, delta, tool);
    Geo::Polylines around = strokes.contours();

    const auto it = gcp.params.find(OpenSide);
    const auto openSide = it == gcp.params.end() ? AllRound : static_cast<OpenLineSide>(it->second.toInt());
    // Линия вплотную к замкнутой детали: обход линии врезался бы в деталь,
    // поэтому они обходятся вместе, как две близкие детали. Линия целиком
    // внутри детали -- надпись на ней, и обходится сама по себе.
    const Geo::Polygons common = closed.empty() ? Geo::Polygons{} : strokes & closed;
    if(openSide == AllRound) {
        Geo::Polygons joint;
        Geo::Polylines apart;
        if(!common.empty())
            for(const Geo::Polygon& stroke: strokes) {
                const Geo::Polygons one{stroke};
                if((one & common).empty() || (one - common).empty())
                    apart.append_range(stroke.contours());
                else
                    joint |= one;
            }
        if(!joint.empty()) {
            contours = (closed | joint).contours();
            around = std::move(apart);
        }
        contours.append_range(std::move(around));
        return result;
    }

    // Обход -- по тому же правилу, что у замкнутых контуров: линия для фрезы
    // такая же деталь, и материал у попутного хода справа.
    auto add = [&](Geo::Polyline path) {
        if(gcp.reversedTravel() && !path.closed) path.reverse();
        (path.closed ? contours : sides).push_back(std::move(path)); // замкнутые развернёт orderContours
    };
    for(Geo::Polyline& path: Geo::oneSide(around, openSrcPaths, openSide == LeftSide)) {
        if(common.empty()) {
            add(std::move(path));
            continue;
        }
        auto pieces = Geo::splitByRegion(path, closed);
        if(r::all_of(pieces, &Geo::PathPiece::inside)) add(std::move(path));
        else for(auto& [piece, inside]: pieces)
                if(!inside) add(std::move(piece));
    }
    return result;
}

bool Creator::canLead(QPointF point) const {
    if(gcp.supportCurvess.empty() || !gcp.params.contains(BridgeLen)) return true;
    // Подвод не длиннее диаметра фрезы, и круг реза моста его не должен задеть.
    const double reach = bridgeRadius(gcp) + toolDiameter * 0.5;
    return r::none_of(gcp.supportCurvess | v::join | v::join,
        [=](const Geo::Vertex& center) { return Geo::distance(center, point) < reach; });
}

void Creator::trimmingOpenPaths(Geo::Polylines& paths) {
    // Прежде то же самое делалось морфологически: путь раздувался в капсулу
    // (Miter/Butt), сжимался обратно и обрезал сам себя как открытый субъект.
    // Ни таких стыков, ни обрезки открытого пути в Geo нет, да и незачем --
    // трюк сводился к «укоротить на радиус с каждого конца».
    const double radius = toolDiameter * 0.5;

    auto trimBothEnds = [radius, this](Geo::Polyline& path) {
        if(path.perimeter() <= toolDiameter) return false; // после обрезки не осталось бы ничего
        if(!trimFront(path, radius)) return false;
        path.reverse();
        const bool ok = trimFront(path, radius);
        path.reverse();
        return ok;
    };

    // Обрезка и выбрасывание -- разными проходами: предикату erase_if менять
    // элементы не положено, он вызывается через remove_if.
    for(Geo::Polyline& path: paths)
        if(!trimBothEnds(path)) path.clear();
    std::erase_if(paths, [](const Geo::Polyline& path) { return path.empty(); });
}

void Creator::cornerTrimming(Geo::Polyline& path) const {
    const double trimDepth = (toolDiameter - toolDiameter * sqrt1_2) * sqrt1_2;
    const double sqareSide = toolDiameter * sqrt1_2 * 0.5;

    // Угол ВНУТРЕННЕГО стыка в том направлении обхода, которое выставил
    // orderContours, то есть в согласии с Params::reversedTravel. Перевернёшь
    // разворот там -- углы здесь станут дополнительными, и подрезка перестанет
    // находить хоть что-то, МОЛЧА. Знак нырка идёт за testAngle, а не за
    // convent сам по себе: 90 -- поворот налево, кость ныряет направо.
    const double testAngle = gcp.convent() ? 90.0 : 270.0;
    const double trimAngle = gcp.convent() ? -45.0 : +45.0;

    // Вершина нырка или nullopt, если угол не тот или кость в него не влезает.
    auto dogBone = [=](const Geo::Vertex& prev, const Geo::Vertex& corner,
                       const Geo::Vertex& next) -> std::optional<QPointF> {
        // Стык с дугой пропускается: QLineF по вершинам даёт угол ХОРДЫ, а не
        // касательной, и нырок ушёл бы не туда. Прежде дуг здесь не было вовсе
        // -- всё приходило ломаными из целочисленного клиппера.
        if(prev.isArc() || corner.isArc()) return {};

        QLineF l1{prev, corner};
        QLineF l2{corner, next};
        if(std::abs(l1.angleTo(l2) - testAngle) > 1.e-3) return {};       // угол не прямой
        if(l1.length() < sqareSide || l2.length() < sqareSide) return {}; // кость не влезает

        l2.setAngle(l1.angle() + trimAngle);
        l2.setLength(trimDepth);
        return l2.p2();
    };

    // Прежний обход шёл сырыми указателями по path.data() и вставлял вершины в
    // середину, держась на заранее выданном reserve. Здесь путь собирается
    // заново -- то же самое, но без зависимости от перевыделения.
    const std::size_t count = path.size();
    if(count < 3) return;

    Geo::Polyline out;
    out.closed = path.closed;
    out.width = path.width;
    out.reserve(count * 3);

    // У разомкнутого пути крайние вершины углами не бывают: соседа с одной
    // стороны просто нет.
    const std::size_t first = path.closed ? 0 : 1;
    const std::size_t last = path.closed ? count : count - 1;

    // Индексами, а не рэнджами: соседей у замкнутого пути надо брать по кругу, и
    // v::pairwise/adjacent последнюю пару (back -> front) не дают.
    for(std::size_t i{}; i < count; ++i) {
        const Geo::Vertex& corner = path[i];
        std::optional<QPointF> trim;
        if(first <= i && i < last)
            trim = dogBone(path[(i + count - 1) % count], corner, path[(i + 1) % count]);
        if(trim) // дойти до угла, нырнуть и вернуться (прогиб у них нулевой)
            out.append_range(std::array{corner, Geo::Vertex{*trim}});
        out.push_back(corner); // прогиб исходящего сегмента остаётся на ней
    }

    path = std::move(out);
}

Geo::Polylines Creator::orderContours(Geo::Polylines contours) {
    if(contours.empty()) return contours;

    // Вложенность концентрических контуров -- то, ради чего прежде строился
    // PolyTree: объединение по EvenOdd вместе с синтетической рамкой вокруг
    // всего. Рамка была нужна лишь затем, чтобы у реальных контуров глубина
    // считалась от единицы; у nestingForest она 0-базовая, так что ни рамки,
    // ни отбрасывания её ветки (`nesting > 2`) больше нет.
    const GCode::NestingForest forest = GCode::nestingForest(contours);

    Geo::Polylines ordered;
    ordered.reserve(contours.size());

    if(!settings.sort) { // Grouping by nesting
        std::map<int, Geo::Polylines> byDepth;
        for(auto&& [i, path]: v::enumerate(contours))
            byDepth[forest.depth[i]].emplace_back(std::move(path));

        const QPointF start = App::home().pos() + App::zero().pos();
        for(auto& [depth, paths]: byDepth) {
            if(paths.size() > 1)
                GCode::sortByProximity(paths, start);
            ordered.append_range(paths | v::as_rvalue); // именно as_rvalue: иначе копия
        }
    } else { // Grouping by nesting depth
        QPointF from = App::settings().mkrZeroOffset();
        auto walk = [&](this auto&& walk, std::size_t idx) -> void {
            Geo::Polyline path = std::move(contours[idx]);
            // Врезаться дешевле там, где инструмент уже оказался.
            GCode::rotateToNearest(path, from);
            from = path.back();
            ordered.emplace_back(std::move(path));
            for(std::size_t child: forest.children[idx])
                walk(child);
        };
        for(std::size_t root: forest.roots)
            walk(root);
    }

    // Изнутри наружу: обход строился от объемлющих контуров к вложенным, а
    // снимать материал начинают с внутренних.
    r::reverse(ordered);

    if(gcp.reversedTravel())
        r::for_each(ordered, &Geo::Polyline::reverse);

    // Чистки StripDuplicates/SimplifyPath не стало: они убирали шум
    // целочисленного клиппера, которого у точного домена нет.
    r::for_each(ordered, &Geo::Polyline::close); // замкнутость -- ФЛАГ, а не повтор вершины
    return ordered;
}

File::File()
    : GCode::File() { }

// Текст УП здесь не строится: конструктор зовёт Creator из рабочего потока,
// а генерация трогает QJSEngine поста и буфер обмена -- это делает
// GCode::Form::fileHandler уже в GUI-потоке.
File::File(GCode::Params&& newGcp)
    : GCode::File{std::move(newGcp)} { }

//------------------------------------------------------------------------------
// Мостики (табы): в отмеченных мостами местах деталь остаётся прихваченной к
// заготовке перемычкой высотой BridgeHeight от дна реза. При неполной высоте контур остаётся одним
// непрерывным проходом: на проходах ниже верха таба фреза над мостом
// приподнимается до него и тут же спускается -- XY-подача не прерывается,
// вертикальных врезаний нет. Горб короткого моста -- треугольник, длинного --
// трапеция со скосами в диаметр фрезы (см. splitBridge). Сам порядок проходов
// пишет profile.js через BridgesApi; здесь -- то, что требует C++: круги реза
// (радиус зависит от припуска чистового прохода) и верх таба.

QObject* File::createJsExtension(GCode::GcFileProxy& proxy, QJSEngine& /*engine*/) {
    return new BridgesApi{this, &proxy};
}

bool File::hasBridges() const {
    return toolType() != Tool::Laser
        && !gcp.supportCurvess.empty()
        && gcp.params.contains(Creator::BridgeLen)
        && gcp.params.contains(Creator::BridgeHeight);
}

double bridgeRadius(const GCode::Params& gcp) {
    const double toolDiam = gcp.getToolDiameter();

    // Припуск, если чистовой проход вообще был: черновая траектория дальше от
    // контура ровно на него.
    double allowance{};
    if(const double value = gcp.allowance(); value > 0.0 && gcp.side() != GCode::On && value <= toolDiam * 0.5)
        allowance = value;

    // Радиус круга реза: хорда на самой ДАЛЬНЕЙ траектории (черновой) должна
    // быть len + toolDiam -- материала между следами фрезы остаётся ровно len.
    // На чистовой, что ближе к контуру, хорда выходит чуть шире: перемычка с
    // запасом, а не срезанная.
    const double len = gcp.params.at(Creator::BridgeLen).toDouble();
    const double dist = gcp.side() == GCode::On ? 0.0 : toolDiam * 0.5 + allowance;
    return std::hypot((len + toolDiam) * 0.5, dist);
}

bool File::hasStrayBridge() const {
    if(!hasBridges()) return false;
    const double radius = bridgeRadius(gcp);
    return r::any_of(gcp.supportCurvess | v::join | v::join, [&](const Geo::Vertex& center) {
        const Geo::Polygons disc{Geo::Polygon{Geo::circle(radius * 2.0, center)}};
        return r::none_of(gcp.toolPathss, [&disc](const Geo::Polylines& paths) {
            return !Geo::clipOpen(Geo::ClipType_::Intersection, paths, disc).empty();
        });
    });
}

Geo::Polygons File::bridgeRegion(const QPointF& offset, bool scene) {
    if(!hasBridges()) return {};
    const double radius = bridgeRadius(gcp);

    // Круги реза -- одним объединением: соседние мосты могут пересекаться.
    // Зеркало нижней стороны и раскладка применяются к центрам той же
    // машинерией, что и к траекториям.
    Geo::Polylines centers;
    for(const Geo::Polylines& group: gcp.supportCurvess)
        centers.append_range(group);
    std::vector<Geo::Polygon> discs;
    if(!scene) centers = mirrorAndOffsetCurves(offset, std::move(centers));
    for(const Geo::Polyline& pts: centers)
        for(const Geo::Vertex& pt: pts)
            discs.emplace_back(Geo::circle(radius * 2.0, pt));
    return Geo::Polygons{std::span<const Geo::Polygon>{discs}};
}

double File::bridgeTabTop() {
    if(!hasBridges()) return 0.0;
    const double depth = -getDepths().back();
    return std::min(0.0, gcp.params.at(Creator::BridgeHeight).toDouble() - depth);
}

void File::createGi() {
    if(gcp.tools.empty() || gcp.toolPathss.empty()) return;
    const auto region = bridgeRegion({}, true);
    const bool full = !region.empty() && gcp.params.at(Creator::BridgeHeight).toDouble() >= -getDepths().back();
    Geo::Polylines cuts, tabs;
    std::optional<QPointF> previous;
    g0path_.clear();
    for(const auto& path: gcp.toolPathss | v::join) {
        if(path.empty()) continue;
        auto pieces = region.empty() ? std::vector<Piece>{} : chainPieces(path, region);
        if(pieces.empty()) pieces.push_back({path, false});
        if(full && pieces.size() == 1 && pieces.front().bridge) continue;
        if(previous) g0path_.emplace_back(QPolygonF{*previous, pieces.front().path.front()});
        previous = pieces.back().path.back();
        for(auto& piece: pieces)
            (piece.bridge ? tabs : cuts).push_back(std::move(piece.path));
    }

    const auto diameter = gcp.getToolDiameter();
    auto draw = [&](const Geo::Polylines& paths, const QColor& color, double width = 0.0) {
        if(paths.empty()) return;
        auto* item = new Gi::GcPath{paths, this};
        if(width > 0.0)
            item->setPen(QPen{color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin});
        item->setPenColorPtr(&color);
        itemGroup()->push_back(item);
    };
    static const QColor amber{255, 172, 32};
    draw(cutTrace(cuts), App::settings().guiColor(GuiColors::CutArea), diameter);
    draw(cuts, App::settings().guiColor(GuiColors::ToolPath));
    // Full tabs leave a gap in the swept area. Mark only the elevated centreline.
    draw(tabs, amber, full ? diameter * 0.16 : diameter);
    draw(g0path_, App::settings().guiColor(GuiColors::G0));
    itemGroup()->setVisible(true);
}

} // namespace Profile
