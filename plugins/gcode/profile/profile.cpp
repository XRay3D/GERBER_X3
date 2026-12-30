/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.0.1                                                           *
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
#include "gc_steps.h"
#include "gi_gcpath.h"
#include "gc_generator.h"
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

// Цепочка профиля: контуры середины фрезы -> порядок обхода -> каждая линия своей
// врезкой -> кости в углах -> чистовой.
void Creator::create(GCode::Job& job) {
    using namespace GCode::Steps;
    using GCode::Lines, GCode::Passes, GCode::Region;

    const Tool& tool = job.tools().front();
    const GCode::Cutter cutter = job.cutter(tool);
    // Порядок -- параметр скрипта, как и остальное, что настраивают в обработке;
    // но пути раскладывает расчёт. Свой скрипт без этого параметра -- по уровням.
    const Order mode = GCode::Generator::optionValues(u"Profile"_s).value(u"order"_s) == u"parts"_s ? Order::ByBranch : Order::ByDepth;

    GCode::Finish finish = GCode::Finish::take(job, tool, job.depth());

    Lines open = job.open();
    Lines contours;
    // Одна сторона открытых линий: у них нет ни вложенности, ни начала, которое
    // можно выбрать, поэтому дальше они идут отдельно от замкнутых контуров.
    Lines sides;

    if(job.side() == GCode::On) {
        if(job.value(TrimmingOpenPaths).toBool())
            open = std::move(open) | trimEnds(cutter);
        contours = GCode::Steps::contours(job.closed());
    } else
        // С припуском черновой уходит ещё на него: его кромка встаёт не на
        // целевой контур, а на припуск дальше от детали, оставляя этот слой
        // чистовому проходу.
        std::tie(contours, sides) = targetContours(job, cutter, finish.allowance);

    if(contours.empty() && open.empty() && !finish) return;

    Passes passes = std::move(contours) | tap(job, "contours") | order(job, mode) | each();
    passes.append_range(std::move(sides) | nearest(job.start()) | each());

    if(job.side() == GCode::On && open.size())
        // Каждый открытый путь -- своя группа: одна врезка, один проход.
        passes.append_range(std::move(open) | tap(job, "open") | merge(job.glue(), true) | nearest(job.start()) | each());

    // Мостики траекторию здесь НЕ трогают: контур остаётся целым, а над
    // мостами фреза приподнимается горбом уже при выводе УП -- см.
    // File::saveMillingProfileBridges. Форма кладёт центры мостов в
    // supportCurvess, длину и высоту -- в params.

    const bool bones = job.value(TrimmingCorners).toInt();
    auto corners = [&](Lines lines) {
        if(bones) lines = std::move(lines) | dogBones(cutter, job.convent());
        return std::move(lines) | tap(job, "corners");
    };
    for(Lines& group: passes) group = corners(std::move(group));

    if(finish) {
        auto [target, sideTarget] = targetContours(job, cutter, 0.0);
        // Порядок тот же, что у чернового: изнутри наружу.
        target = std::move(target) | order(job, mode);
        target.append_range(std::move(sideTarget) | nearest(job.start()));
        target = corners(std::move(target));

        Lines rough;
        for(const Lines& group: passes) rough.append_range(group);
        // Подвод не длиннее диаметра фрезы, и круг реза моста его не должен задеть.
        auto canLead = [&](QPointF point) {
            if(job.support().empty() || !job.has(BridgeLen)) return true;
            const double reach = bridgeRadius(job.params()) + cutter.radius();
            return r::none_of(job.support() | v::join | v::join,
                [=](const Geo::Vertex& center) { return Geo::distance(center, point) < reach; });
        };
        finish.apply(job, passes, std::move(target), rough.empty() ? Region{} : std::move(rough) | swept(cutter), canLead);
    }

    if(passes.empty()) return;
    deliver(new File{job.result(std::move(passes))}, tool);
}

std::pair<Geo::Polylines, Geo::Polylines> Creator::targetContours(const GCode::Job& job, const GCode::Cutter& cutter, double allowance) const {
    using GCode::Steps::offset;
    const Geo::Polygons& closedSrc = job.closed();
    const Geo::Polylines& openSrcPaths = job.open();
    std::pair<Geo::Polylines, Geo::Polylines> result;
    auto& [contours, sides] = result;

    // delta у Geo::Inflate -- ПОЛНАЯ ширина, контур уезжает на её половину, то
    // есть ровно на радиус фрезы. Прежний Inflate64 смещал контур НА delta, и с
    // закомментированным `* 0.5` профиль уходил на целый диаметр -- вдвое дальше
    // нужного.
    const double delta = cutter.diameter + 2.0 * allowance;

    // Разбор на тела с отверстиями не нужен: раздувается сразу весь регион,
    // вложенность у него своя.
    Geo::Polygons closed;
    if(!closedSrc.empty()) {
        closed = offset(closedSrc, cutter, job.side() == GCode::Outer ? +delta : -delta);
        contours = closed.contours();
    }

    // У линии площади нет: снаружи она обрастает штрихом шириной в диаметр, а
    // внутрь сжимать нечего -- см. geo/boolean.h.
    if(openSrcPaths.empty() || job.side() != GCode::Outer) return result;
    const Geo::Polygons strokes = offset(openSrcPaths, cutter, delta);
    Geo::Polylines around = strokes.contours();

    const auto openSide = static_cast<OpenLineSide>(job.value(OpenSide).toInt()); // нет ключа -- AllRound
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
        if(job.reversedTravel() && !path.closed) path.reverse();
        (path.closed ? contours : sides).push_back(std::move(path)); // замкнутые развернёт order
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
