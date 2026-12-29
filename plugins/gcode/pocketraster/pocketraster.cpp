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
#include "gc_steps.h"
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

namespace {
using namespace GCode::Steps;
using GCode::Bodies, GCode::Cutter, GCode::Finish, GCode::Job, GCode::Lines, GCode::Passes, GCode::Region;

// Что выбирать: изнутри -- сами тела, снаружи -- вырезы с полем шире фрезы.
Bodies pockets(const Job& job, const Region& source, const Cutter& cutter) {
    return job.side() == GCode::Outer ? cutouts(source, cutter.diameter + 1.0) : GCode::Steps::bodies(source);
}
} // namespace

void Creator::create(Job& job) {
    if(job.side() == GCode::On) return;
    if(job.value(Fast).toBool())
        createRasterAccLaser(job, job.value(UseAngle).toDouble(), job.value(Pass).toInt());
    else
        createRaster(job, job.value(UseAngle).toDouble(), job.value(Pass).toInt());
}

uint32_t Creator::type() { return POCKET_RASTER; }

// Цепочка растра: тела -> карман на радиус внутрь -> змейка (и обход по контуру)
// -> склейка строк -> порядок -> чистовой.
void Creator::createRaster(Job& job, const double angle, int prPass) {
    const Tool& tool = job.tools().front();
    const Cutter cutter = job.cutter(tool);

    // Чистовому нужна ровная стенка с одним припуском, а не гребешки от строк:
    // черновой обход по контуру при нём есть всегда.
    Finish finish = Finish::take(job, tool, job.depth());
    const Region source = finish ? finish.leave(job, job.closed()) : job.closed();
    if(finish && prPass == NoProfilePass) prPass = Last;

    Lines rows, walls;
    Bodies milled; // выбранное, для чистового

    for(const Geo::Polygon& body: pockets(job, source, cutter)) {
        // Карман -- тело, сжатое на радиус (delta у offset -- полная ширина).
        const Region pocket = Region{body} | offset(cutter, -cutter.diameter) | tap(job, "area");
        if(pocket.empty()) continue;

        if(prPass) walls.append_range(pocket | contours());

        if(finish) milled.append_range(pocket.all());

        rows.append_range(pocket | zigzag(cutter.stepOver, angle));
    }

    rows = std::move(rows) | tap(job, "rows") | merge(Geo::exitWeldTolerance) | nearest(job.start());

    if(!walls.empty() && prPass)
        walls = std::move(walls) | tap(job, "walls") | nearest(job.start()) | reversed(job.convent());

    Passes passes;
    passes.push_back(std::move(rows));
    if(!walls.empty())
        passes.insert(prPass == First ? passes.begin() : passes.end(), std::move(walls));

    for(Lines& group: passes) group = std::move(group) | solidLines();
    std::erase_if(passes, [](const Lines& group) { return group.empty(); });

    if(finish)
        finish.apply(job, passes, finish.wallContours(job) | nearest(job.start()),
            milled.empty() ? Region{} : join(milled) | offset(cutter.diameter));

    if(passes.size())
        deliver(new File{job.result(std::move(passes))}, tool);
}

// Быстрая засветка лазером: строки растра вперемежку с ходами разгона и
// торможения, на которых луч погашен.
void Creator::createRasterAccLaser(Job& job, double angle, const int prPass) {
    const Tool& tool = job.tools().front();
    Cutter cutter = job.cutter(tool);
    if(job.value(SpotScan).toBool())
        if(const auto scan = spotScan(tool, job.mirrored())) {
            angle = scan->angle;
            cutter.stepOver = scan->step;
        }

    // Кадры экспозиции: все тела разом, сжатые на пятно луча, чтобы край
    // засветки лёг по контуру (delta у offset -- полная ширина).
    const Region frames = join(pockets(job, job.closed(), cutter)) | offset(cutter, -cutter.diameter) | tap(job, "area");
    Lines walls = frames | contours();
    if(walls.empty()) return;

    Lines laserPath{walls};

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
        const int rows = std::max(1, static_cast<int>(std::ceil(rect.height() / cutter.stepOver - 1e-9)));
        const double top = rect.center().y() - (rows - 1) * cutter.stepOver / 2;
        for(int row{}; row < rows; ++row) {
            const double y = top + row * cutter.stepOver;
            const bool back = row % 2;
            zPath.emplace_back(back ? rect.right() : rect.left(), y);
            zPath.emplace_back(back ? rect.left() : rect.right(), y);
        }
    }

    { // calculate
        laserPath = Lines{zPath} | clip(Region{laserPath}, Geo::ClipType_::Intersection); // laser on
        if(laserPath.empty()) return;
        addAcc(laserPath, job.value(AccDistance).toDouble(), job.value(OneWay).toBool()); // add laser off paths
    }

    if(!qFuzzyIsNull(angle)) // поворот обратно
        Geo::rotate(laserPath, -angle, center);

    // Растр здесь всегда первый, и при First тоже: включать ли луч на отрезке,
    // решает чётность его номера в первой группе (см. File::createGiLaser).
    Passes passes;
    passes.push_back(std::move(laserPath) | tap(job, "rows"));

    if(!walls.empty() && prPass != NoProfilePass)
        passes.push_back(std::move(walls) | tap(job, "walls") | nearest(job.start()));

    std::erase_if(passes, [](const Lines& group) { return group.empty(); });
    for(Lines& group: passes)
        std::erase_if(group, [](const Geo::Polyline& path) { return path.empty(); });
    if(passes.size())
        deliver(new File{job.result(std::move(passes))}, tool);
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
