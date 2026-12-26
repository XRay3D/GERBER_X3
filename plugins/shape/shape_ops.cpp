/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.14                                                          *
 * Date      :  December 26, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "shape_ops.h"

#include "abstract_shape.h"
#include "ft_model.h"
#include "geo/util.h"
#include "graphicsview.h"
#include "project.h"
#include "shapepluginin.h"

#include <QUndoStack>
#include <map>

namespace Shapes {

namespace {

using enum Geo::BooleanOp_::ClipType;

// Фигура или группа целиком: вложенность внутри группы -- чёт/нечет, как и в
// обработках, так что рамка с отверстиями входит в операцию пластиной.
struct Operand {
    std::vector<AbstractShape*> shapes;
    int order{}; // который по счёту выделен, 0 -- порядка нет
    Geo::Polygons region;
    Geo::Polylines open;
};

// Готовый контур результата. body -- номер тела, чьи внешняя граница и
// отверстия должны остаться вместе; у линий -1.
struct Contour {
    Geo::Polyline curve;
    int body{-1};
};

std::vector<AbstractShape*> selectedShapes() {
    return {std::from_range, App::project().shapes() | v::filter([](const AbstractShape* s) { return s->isSelected() && s->isVisible(); })};
}

// Рисуемая фигура входит в операцию такой, какая она сейчас на экране.
void finishDrawing() {
    for(auto& [type, plugin]: App::shapePlugins())
        if(plugin->isDrawing()) plugin->finalizeShape();
}

std::vector<Operand> operandsOf(const std::vector<AbstractShape*>& shapes) {
    std::vector<Operand> operands;
    std::map<int32_t, size_t> groups;
    for(AbstractShape* shape: shapes) {
        size_t i = operands.size();
        if(shape->group()) i = groups.try_emplace(shape->group(), i).first->second;
        if(i == operands.size()) operands.push_back({.order = shape->selectOrder()});
        operands[i].shapes.push_back(shape);
        operands[i].order = std::min(operands[i].order, shape->selectOrder());
    }
    for(Operand& operand: operands) {
        Geo::Polylines closed;
        for(const AbstractShape* shape: operand.shapes)
            for(Geo::Polyline& curve: shape->curves())
                (curve.isClosed() ? closed : operand.open).push_back(std::move(curve));
        operand.region = Geo::evenOdd(closed);
    }
    return operands;
}

// Контур, в котором закрашивать нечего: линия туда и обратно или «восьмёрка» с
// равными половинами. В операцию он вошёл бы пустотой.
const AbstractShape* withoutArea(const std::vector<AbstractShape*>& shapes) {
    auto broken = [](const Geo::Polyline& curve) { return curve.isClosed() && curve.size() > 1 && Geo::evenOdd({curve}).empty(); };
    for(const AbstractShape* shape: shapes)
        if(r::any_of(shape->curves(), broken)) return shape;
    return nullptr;
}

// Из какого операнда вычитают и какая линия обрезается: выделенный первым, а
// если порядка нет -- наибольший.
size_t baseOf(const std::vector<Operand>& operands) {
    if(r::all_of(operands, &Operand::order)) return r::min_element(operands, {}, &Operand::order) - operands.begin();
    return r::max_element(operands, {}, [](const Operand& o) { return o.region.area(); }) - operands.begin();
}

// Одна и та же линия, пусть и пройденная с другого конца.
bool sameLine(const Geo::Polyline& a, const Geo::Polyline& b) {
    auto equal = [](const Geo::Polyline& a, const Geo::Polyline& b) {
        return r::equal(a, b, [](const Geo::Vertex& l, const Geo::Vertex& r) {
            return Geo::distance(l, r) < 1e-9 && std::abs(l.bulge - r.bulge) < 1e-9;
        });
    };
    return a.size() == b.size() && (equal(a, b) || equal(a, b.reversed()));
}

// Один и тот же контур: точный домен режет дуги по-своему и начинает обход с
// другой вершины, поэтому сверяются не вершины, а площадь между контурами.
bool sameRing(const Geo::Polyline& a, const Geo::Polyline& b) {
    const QRectF ra = a.boundingRect(), rb = b.boundingRect();
    constexpr double tolerance = Geo::exitWeldTolerance;
    if(Geo::distance(ra.topLeft(), rb.topLeft()) > tolerance || Geo::distance(ra.bottomRight(), rb.bottomRight()) > tolerance) return false;
    const double noise = tolerance * std::max(a.perimeter(), b.perimeter());
    if(std::abs(a.area() - b.area()) > noise) return false;
    return (Geo::evenOdd({a}) ^ Geo::evenOdd({b})).area() <= noise;
}

bool same(const Geo::Polyline& a, const Geo::Polyline& b) {
    return a.isClosed() == b.isClosed() && (a.isClosed() ? sameRing(a, b) : sameLine(a, b));
}

int32_t freeGroup() {
    int32_t last{};
    for(const AbstractShape* shape: App::project().shapes()) last = std::max(last, shape->group());
    return last + 1;
}

void setGroup(const std::vector<AbstractShape*>& shapes, int32_t group) {
    for(AbstractShape* shape: shapes) shape->setGroup(group);
    AbstractShape::commitEdits(shapes);
    for(AbstractShape* shape: shapes) App::fileModel().placeShape(shape);
}

// Поставить результат на место sources. Фигура, все контуры которой в
// результате остались прежними, остаётся сама; прочие заменяются ломаными.
// Контуры одного body сходятся в группу: порознь отверстие -- уже не отверстие.
bool replaceShapes(const std::vector<AbstractShape*>& sources, const std::vector<Contour>& result, const QString& title) {
    std::vector<AbstractShape*> owner(result.size()), removed;
    for(AbstractShape* shape: sources) {
        std::vector<size_t> found;
        for(const Geo::Polyline& curve: shape->curves())
            for(size_t i{}; i < result.size(); ++i)
                if(!owner[i] && !r::contains(found, i) && same(curve, result[i].curve)) {
                    found.push_back(i);
                    break;
                }
        if(found.empty() || found.size() != shape->curves().size()) removed.push_back(shape);
        else
            for(size_t i: found) owner[i] = shape;
    }

    // Общая группа исходных фигур переходит к новым.
    const bool together = !sources.empty() && r::all_of(sources, [&](const AbstractShape* s) { return s->group() == sources.front()->group(); });
    const int32_t inherited = together ? sources.front()->group() : 0;

    struct Body {
        std::set<AbstractShape*> kept;
        std::vector<size_t> added;
        int32_t group{};
        bool regroup{};
    };
    std::map<int, Body> bodies;
    for(size_t i{}; i < result.size(); ++i) {
        Body& body = bodies[result[i].body < 0 ? -1 - int(i) : result[i].body]; // у каждой линии -- своё
        owner[i] ? void(body.kept.insert(owner[i])) : body.added.push_back(i);
    }
    bool changed = !removed.empty();
    int32_t next = freeGroup();
    for(auto& [key, body]: bodies) {
        const size_t count = body.kept.size() + body.added.size();
        const int32_t group = body.kept.empty() ? 0 : (*body.kept.begin())->group();
        const bool united = group && r::all_of(body.kept, [&](const AbstractShape* s) { return s->group() == group; });
        body.group = united ? group : inherited ? inherited : count > 1 ? next++ : 0;
        body.regroup = !body.kept.empty() && !united && body.group;
        changed |= body.regroup || !body.added.empty();
    }
    if(!changed) return false;

    auto* plugin = App::shapePlugin(Gi::Type::ShPolyLine);
    const bool editable = r::all_of(sources, &AbstractShape::isEditable);

    App::undoStack().beginMacro(title);
    for(auto& [key, body]: bodies)
        if(body.regroup) setGroup({body.kept.begin(), body.kept.end()}, body.group);
    std::vector<AbstractShape*> selection;
    for(auto& [key, body]: bodies) {
        selection.append_range(body.kept);
        for(size_t i: body.added) {
            auto* shape = plugin->createShape({std::nan(""), std::nan("")});
            shape->setCurves({result[i].curve});
            shape->setGroup(body.group);
            App::project().addShape(shape);
            if(editable) shape->setEditable(true);
            shape->pushCreated();
            selection.push_back(shape);
        }
    }
    // Удаление -- последним: папка группы не должна пропасть и появиться вновь.
    for(AbstractShape* shape: removed) App::fileModel().removeNode(shape);
    App::undoStack().endMacro();

    App::grView().scene()->clearSelection();
    for(AbstractShape* shape: selection) shape->setSelected(true);
    return true;
}

QString combineShapes(Geo::ClipType_ type, const QString& title, const std::vector<AbstractShape*>& shapes) {
    std::vector<Operand> operands = operandsOf(shapes);
    if(!App::shapePlugins().contains(Gi::Type::ShPolyLine)) return QObject::tr("The Polyline shape plugin is not loaded");
    // Одну группу объединяют внутри неё самой: операнды -- её фигуры.
    if(type == Union && operands.size() == 1 && shapes.size() > 1) {
        operands.clear();
        for(AbstractShape* shape: shapes) operands.append_range(operandsOf({shape}));
    }
    if(operands.size() < 2) return QObject::tr("Select at least two shapes");

    auto notEmpty = [](const Operand& o) { return !o.region.empty(); };
    Geo::Polygons region;
    Geo::Polylines open, rings;
    std::vector<AbstractShape*> sources;

    if(type == Union) {
        sources = shapes;
        for(const Operand& operand: operands) {
            region |= operand.region;
            open.append_range(operand.open);
        }
        Geo::stitch(open, App::project().glue());
        for(size_t i{}; i < open.size();)
            if(open[i].isClosed() && Geo::isExactContour(open[i])) {
                region |= Geo::evenOdd({open[i]});
                rings.push_back(std::move(open[i]));
                open.erase(open.begin() + i);
            } else
                ++i;
    } else if(type == Xor) {
        if(r::count_if(operands, notEmpty) < 2) return QObject::tr("Select at least two closed shapes");
        for(const Operand& operand: operands | v::filter(notEmpty)) {
            region ^= operand.region;
            open.append_range(operand.open);
            sources.append_range(operand.shapes);
        }
    } else {
        const size_t base = baseOf(operands);
        std::swap(operands.front(), operands[base]);
        const Operand& first = operands.front();
        auto others = operands | v::drop(1) | v::filter(notEmpty);
        if(others.empty()) return QObject::tr("Select closed shapes after the first one");
        sources = first.shapes;
        region = first.region;
        open = first.open;
        for(const Operand& other: others) {
            // Вычитаемое, которое ничего не задело, остаётся на поле.
            bool used = type == Intersection || !(first.region & other.region).empty();
            Geo::Polylines cut = open.empty() ? open : Geo::clipOpen(type, open, other.region);
            used |= !r::equal(cut, open, sameLine);
            open = std::move(cut);
            if(type == Intersection) region &= other.region;
            else region -= other.region;
            // Открытые линии вычитаемого в счёт не идут, вместе с ними остаётся и фигура.
            if(used) sources.append_range(other.shapes | v::filter([](const AbstractShape* s) { return r::all_of(s->curves(), &Geo::Polyline::isClosed); }));
        }
        if(type == Difference && sources.size() == first.shapes.size()) return QObject::tr("The shapes do not overlap");
    }

    // Разрезанное и вырезанное остаётся одной группой, а объединение сводит
    // вместе только границу тела с его отверстиями.
    std::vector<Contour> result;
    for(int body{}; const Geo::Polygon& polygon: region) {
        for(Geo::Polyline& curve: polygon.contours()) {
            // Кольцо, собранное из линий, -- вершинами самих линий.
            const auto ring = r::find_if(rings, [&](const Geo::Polyline& r) { return sameRing(r, curve); });
            result.push_back({ring == rings.end() ? std::move(curve) : *ring, body});
        }
        if(type == Union) ++body;
    }
    for(Geo::Polyline& curve: open) result.push_back({std::move(curve), type == Union ? -1 : 0});

    return replaceShapes(sources, result, title) ? QString{} : QObject::tr("Nothing to change");
}

} // namespace

QString combine(Geo::ClipType_ type, const QString& title) {
    finishDrawing();
    const std::vector<AbstractShape*> shapes = selectedShapes();
    if(shapes.empty()) return QObject::tr("Select at least two shapes");
    if(const auto* shape = withoutArea(shapes))
        return QObject::tr("The outline of \"%1 (%2)\" encloses no area").arg(shape->name()).arg(shape->id());

    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const QString reason = combineShapes(type, title, shapes);
    QGuiApplication::restoreOverrideCursor();
    return reason;
}

QString groupSelected() {
    finishDrawing();
    const std::vector<AbstractShape*> shapes = selectedShapes();
    if(shapes.size() < 2) return QObject::tr("Select at least two shapes");
    if(const int32_t group = shapes.front()->group(); group && r::all_of(shapes, [group](const AbstractShape* s) { return s->group() == group; }))
        return QObject::tr("The shapes are already grouped");
    App::undoStack().beginMacro(QObject::tr("Group shapes"));
    setGroup(shapes, freeGroup());
    App::undoStack().endMacro();
    return {};
}

QString ungroupSelected() {
    finishDrawing();
    std::set<int32_t> groups;
    for(const AbstractShape* shape: selectedShapes())
        if(shape->group()) groups.insert(shape->group());
    if(groups.empty()) return QObject::tr("Select a group");
    ungroup(std::vector<int32_t>{std::from_range, groups});
    return {};
}

void ungroup(std::span<const int32_t> groups) {
    const std::vector<AbstractShape*> shapes{std::from_range, App::project().shapes() | v::filter([groups](const AbstractShape* s) { return s->group() && r::contains(groups, s->group()); })};
    if(shapes.empty()) return;
    App::undoStack().beginMacro(QObject::tr("Ungroup shapes"));
    setGroup(shapes, 0);
    App::undoStack().endMacro();
}

} // namespace Shapes
