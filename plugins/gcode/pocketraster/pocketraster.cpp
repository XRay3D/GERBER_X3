/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "pocketraster.h"
#include "gc_pathutils.h"
#include "gi_point.h"
#include "project.h"

#include "geo/boolean.h"
#include "geo/fill.h"
#include "geo/util.h"

#include <algorithm>
#include <cmath>

namespace PocketRaster {

std::optional<Creator::Scan> Creator::spotScan(const Tool& tool, bool mirrored) {
    const QPointF shift = tool.spotShift(mirrored);
    if(shift.isNull()) return {};
    const double narrow = tool.getDiameter(0.0);
    const double gain = 1.0 + 2.0 * std::hypot(shift.x(), shift.y()) / narrow;
    // Строка перпендикулярна длинной оси. Угол растра отсчитывается по часовой
    // (Geo::zigzagFill поворачивает на него область, а не строки), отсюда минус.
    const double row = qRadiansToDegrees(std::atan2(shift.y(), shift.x())) + 90.0;
    double angle = std::fmod(-row, 180.0);
    if(angle < -1e-9) angle += 180.0;
    return Scan{std::abs(angle), tool.stepover() * gain, gain};
}

void Creator::create() {
    if(gcp.params[Fast].toBool())
        createRasterAccLaser(gcp.tools.front(),
            gcp.params[GCode::Params::Depth].toDouble(),
            gcp.params[UseAngle].toDouble(),
            gcp.params[Pass].toInt());
    else
        createRaster(gcp.tools.front(),
            gcp.params[GCode::Params::Depth].toDouble(),
            gcp.params[UseAngle].toDouble(),
            gcp.params[Pass].toInt());
}

uint32_t Creator::type() { return POCKET_RASTER; }

void Creator::createRaster(const Tool& tool, const double depth, const double angle, int prPass) {
    toolDiameter = tool.getDiameter(depth);
    dOffset = toolDiameter / 2;
    stepOver = tool.stepover();

    // Чистовому нужна ровная стенка с одним припуском, а не гребешки от строк:
    // черновой обход по контуру при нём есть всегда.
    const bool finishing = takeAllowance(tool, depth);
    if(finishing) {
        leaveAllowance();
        if(prPass == NoProfilePass) prPass = Last;
    }

    switch(gcp.side()) {
    case GCode::Outer: groupedPaths(GCode::Grouping::Cutoff, toolDiameter + 1.0); break;
    case GCode::Inner: groupedPaths(GCode::Grouping::Copper); break;
    case GCode::On   : return;
    }

    Geo::Polylines profilePaths;
    std::vector<Geo::Polygon> pockets; // выбранное, для чистового

    for(const Geo::Polygon& group: groupedPss) {
        // Карман -- группа, сжатая на радиус (delta у Inflate -- полная ширина).
        const Geo::Polygons pocket = toolOffset(Geo::Polygons{group}, -toolDiameter, tool);
        if(pocket.empty()) continue;

        if(prPass) profilePaths.append_range(pocket.contours());

        if(finishing) pockets.append_range(pocket.all());

        returnPs.append_range(Geo::zigzagFill(pocket, stepOver, angle));
    }

    GCode::mergePolylines(returnPs, Geo::exitWeldTolerance);

    GCode::sortByProximity(returnPs, App::home().pos() + App::zero().pos());

    if(!profilePaths.empty() && prPass) {
        GCode::sortByProximity(profilePaths, App::home().pos() + App::zero().pos());
        if(gcp.convent())
            r::for_each(profilePaths, &Geo::Polyline::reverse);
    }

    returnPss.push_back(std::move(returnPs));
    if(!profilePaths.empty())
        returnPss.insert(prPass == First ? returnPss.begin() : returnPss.end(), std::move(profilePaths));

    for(auto&& paths: returnPss)
        std::erase_if(paths, [](auto&& path) { return path.size() < 2; });
    std::erase_if(returnPss, [](auto&& paths) { return paths.empty(); });

    if(finishing) {
        Geo::Polylines walls = wallContours();
        GCode::sortByProximity(walls, App::home().pos() + App::zero().pos());
        finishWalls(std::move(walls), pockets.empty() ? Geo::Polygons{} : Geo::Inflate(Geo::Polygons{std::span<const Geo::Polygon>{pockets}}, toolDiameter));
    }

    if(returnPss.size()) {
        gcp.toolPathss = std::move(returnPss);
        file_ = new File{std::move(gcp)};
        file_->setFileName(tool.nameEnc());
    }
}

void Creator::createRasterAccLaser(const Tool& tool, const double depth, double angle, const int prPass) {
    toolDiameter = tool.getDiameter(depth);
    dOffset = toolDiameter / 2;
    stepOver = tool.stepover();
    if(gcp.params.contains(SpotScan) && gcp.params[SpotScan].toBool())
        if(const auto scan = spotScan(tool, gcp.mirrored())) {
            angle = scan->angle;
            stepOver = scan->step;
        }

    switch(gcp.side()) {
    case GCode::Outer: groupedPaths(GCode::Grouping::Cutoff, toolDiameter + 1.0); break;
    case GCode::Inner: groupedPaths(GCode::Grouping::Copper); break;
    case GCode::On   : return;
    }

    // Кадры экспозиции: все группы разом, сжатые на пятно луча, чтобы край
    // засветки лёг по контуру (delta у Inflate -- полная ширина).
    const Geo::Polygons frames = toolOffset(
        Geo::Polygons{std::span<const Geo::Polygon>{groupedPss}}, -toolDiameter, tool);
    Geo::Polylines profilePaths = frames.contours();
    if(profilePaths.empty()) return;

    Geo::Polylines laserPath{profilePaths};

    QRectF rect = frames.boundingRect();
    const QPointF center = rect.center();

    if(!qFuzzyIsNull(angle)) { // поворот ПОД горизонтальную змейку
        Geo::rotate(laserPath, angle, center);
        rect = laserPath.front().boundingRect();
        for(const Geo::Polyline& path: laserPath)
            rect |= path.boundingRect();
    }

    rect.adjust(-1.0, 0.0, +1.0, 0.0);

    Geo::Polyline zPath;
    { // create "snake"
        // Строки симметрично по высоте, как в Geo::zigzagFill: вставшая ровно
        // на границу при резке пропадает, и край остался бы незасвеченным.
        const int rows = std::max(1, static_cast<int>(std::ceil(rect.height() / stepOver - 1e-9)));
        const double top = rect.center().y() - (rows - 1) * stepOver / 2;
        for(int row{}; row < rows; ++row) {
            const double y = top + row * stepOver;
            const bool back = row % 2;
            zPath.emplace_back(back ? rect.right() : rect.left(), y);
            zPath.emplace_back(back ? rect.left() : rect.right(), y);
        }
    }

    { // calculate
        const Geo::Polygons region{laserPath};
        laserPath = Geo::clipOpen(Geo::ClipType_::Intersection, {zPath}, region); // laser on
        if(laserPath.empty()) return;
        const bool oneWay = gcp.params.contains(OneWay) && gcp.params[OneWay].toBool();
        addAcc(laserPath, gcp.params[AccDistance].toDouble(), oneWay); // add laser off paths
    }

    if(!qFuzzyIsNull(angle)) // поворот обратно
        Geo::rotate(laserPath, -angle, center);

    // Растр здесь всегда первый, и при First тоже: включать ли луч на отрезке,
    // решает чётность его номера в первой группе (см. File::createGiLaser).
    returnPss.push_back(std::move(laserPath));

    if(!profilePaths.empty() && prPass != NoProfilePass) {
        GCode::sortByProximity(profilePaths, App::home().pos() + App::zero().pos());
        returnPss.push_back(std::move(profilePaths));
    }

    if(returnPss.size()) {
        std::erase_if(returnPss, [](auto& paths) { return paths.empty(); });
        for(auto& paths: returnPss)
            std::erase_if(paths, [](auto& path) { return path.empty(); });
        gcp.toolPathss = std::move(returnPss);
        file_ = new File{std::move(gcp)};
        file_->setFileName(tool.nameEnc());
    }
}

void Creator::addAcc(Geo::Polylines& src, const double accDistance, bool oneWay) {
    Geo::Polylines pPath;
    pPath.reserve(src.size() * 2 + 1);
    std::sort(src.begin(), src.end(),
        [](const Geo::Polyline& p1, const Geo::Polyline& p2) { return p1.front().y() > p2.front().y(); });
    bool reverse{};

    auto format = [&reverse](Geo::Polyline& src) -> Geo::Polyline& {
        if(reverse)
            std::sort(src.begin(), src.end(), [](const QPointF& p1, const QPointF& p2) { return p1.x() > p2.x(); });
        else
            std::sort(src.begin(), src.end(), [](const QPointF& p1, const QPointF& p2) { return p1.x() < p2.x(); });
        return src;
    };

    auto adder = [&reverse, &pPath, accDistance, oneWay](Geo::Polylines& paths) {
        std::sort(paths.begin(), paths.end(), [reverse](const Geo::Polyline& p1, const Geo::Polyline& p2) {
            if(reverse)
                return p1.front().x() > p2.front().x();
            else
                return p1.front().x() < p2.front().x();
        });
        if(pPath.size()) { // acc
            // С конца строки -- наискось сразу к разгону следующей, без прямого
            // выбега: на этом ходу головка и тормозит. Поворот у конца строки
            // пологий и скорости не сбивает, если тормозить есть где, поэтому
            // точка разгона не ближе accDistance и от конца прошлой строки.
            const QPointF end = pPath.back().back(), start = paths.front().front();
            if(oneWay) {
                // Назад -- с погашенным лучом. Здесь головка разворачивается
                // полностью, и тормозить ей надо за концом строки, на прямой.
                pPath.emplace_back(Geo::Polyline{
                    end, {end.x() + accDistance, end.y()},
                     {start.x() - accDistance, start.y()},
                     start
                });
                pPath.push_back(paths.front());
                for(size_t j{1}; j < paths.size(); ++j) {
                    pPath.emplace_back(Geo::Polyline{paths[j - 1].back(), paths[j].front()});
                    pPath.push_back(paths[j]);
                }
                return;
            }
            const double turn = paths.front().front().x() > paths.front().back().x()
                ? std::max(end.x(), start.x()) + accDistance
                : std::min(end.x(), start.x()) - accDistance;
            Geo::Polyline& acc = pPath.emplace_back();
            acc.emplace_back(end);
            // Через пустое место между фигурами ход выходит крутым: головка
            // тормозила бы ещё на строке, с лучом. Там выбег остаётся прямым.
            if(std::abs(start.y() - end.y()) > std::abs(turn - end.x()))
                acc.emplace_back(turn, end.y());
            acc.emplace_back(turn, start.y());
            acc.emplace_back(start);
        } else { // acc first
            pPath.emplace_back(Geo::Polyline{
                {paths.front().front().x() - accDistance, paths.front().front().y()},
                paths.front().front()
            });
        }
        for(size_t j{}; j < paths.size(); ++j) {
            if(j) // acc
                pPath.emplace_back(Geo::Polyline{paths[j - 1].back(), paths[j].front()});
            pPath.push_back(paths[j]);
        }
    };

    { // calculate
        double yLast = src.front().front().y();
        Geo::Polylines paths;

        for(size_t i{}; i < src.size(); ++i) {
            if(yLast != src[i].front().y()) {
                adder(paths);
                reverse = !reverse && !oneWay;
                yLast = src[i].front().y();
                paths = Geo::Polylines{format(src[i])};
            } else {
                paths.push_back(format(src[i]));
            }
        }

        adder(paths);
    }

    { // acc last
        Geo::Polyline& path = pPath.back();
        if(path.front().x() < path.back().x())
            pPath.emplace_back(Geo::Polyline{
                path.back(), {path.back().x() + accDistance, path.front().y()}
            });
        else
            pPath.emplace_back(Geo::Polyline{
                path.back(), {path.back().x() - accDistance, path.front().y()}
            });
    }

    src = std::move(pPath);
}

//////////////////////////////////////

File::File()
    : GCode::File() { }

// Текст УП здесь не строится: конструктор зовёт Creator из рабочего потока,
// а генерация трогает QJSEngine поста и буфер обмена -- это делает
// GCode::Form::fileHandler уже в GUI-потоке.
File::File(GCode::Params&& newGcp)
    : GCode::File{std::move(newGcp)} { }

bool File::isFastLaser() const {
    const auto fast = gcp.params.find(Creator::Fast);
    return toolType() == Tool::Laser && fast != gcp.params.end() && fast->second.toBool();
}

void File::createGi() {
    if(isFastLaser())
        createGiLaser();
    else
        createGiRaster();
    itemGroup()->setVisible(true);
}

} // namespace PocketRaster
