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

#include "abstract_file.h"
#include "abstract_shape.h"
#include "ft_model.h"
#include "geo/path.h"
#include "geo/util.h"
#include "gi_datapath.h"
#include "gi_datasolid.h"
#include "graphicsview.h"
#include "project.h"
#include "shapepluginin.h"

#include <QUndoStack>
#include <expected>
#include <map>

namespace Shapes {

namespace {

using enum Geo::BooleanOp_::ClipType;

// Фигура, группа целиком или контур файла. Вложенность внутри группы --
// чёт/нечет, как и в обработках, так что рамка с отверстиями входит в операцию
// пластиной.
struct Operand {
    std::vector<Gi::Item*> items;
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

Operand operandOf(std::vector<Gi::Item*> items, int order) {
    Operand operand{.items = std::move(items), .order = order};
    Geo::Polylines closed;
    for(const Gi::Item* item: operand.items)
        for(Geo::Polyline& curve: item->curves())
            (curve.isClosed() ? closed : operand.open).push_back(std::move(curve));
    operand.region = Geo::evenOdd(closed);
    return operand;
}

// Рисуемая фигура входит в операцию такой, какая она сейчас на экране.
void finishDrawing() {
    for(auto& [type, plugin]: App::shapePlugins())
        if(plugin->isDrawing()) plugin->finalizeShape();
}

std::vector<Operand> operandsOf(const std::vector<AbstractShape*>& shapes) {
    std::vector<std::vector<Gi::Item*>> parts;
    std::map<int32_t, size_t> groups;
    for(AbstractShape* shape: shapes) {
        size_t i = parts.size();
        if(shape->group()) i = groups.try_emplace(shape->group(), i).first->second;
        if(i == parts.size()) parts.emplace_back();
        parts[i].push_back(shape);
    }
    std::vector<Operand> operands;
    for(auto& items: parts) {
        const int order = r::min(items | v::transform(&Gi::Item::selectOrder));
        operands.push_back(operandOf(std::move(items), order));
    }
    return operands;
}

// Контур, в котором закрашивать нечего: линия туда и обратно или «восьмёрка» с
// равными половинами. В операцию он вошёл бы пустотой.
bool withoutArea(const Geo::Polyline& curve) { return curve.isClosed() && curve.size() > 1 && Geo::evenOdd({curve}).empty(); }

const AbstractShape* withoutArea(const std::vector<AbstractShape*>& shapes) {
    for(const AbstractShape* shape: shapes)
        if(r::any_of(shape->curves(), [](const Geo::Polyline& curve) { return withoutArea(curve); })) return shape;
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

// Какие элементы остаются собой: все их контуры есть в результате. owner --
// чей какой контур результата; прочие элементы возвращаются.
std::vector<Gi::Item*> keepUnchanged(const std::vector<Gi::Item*>& sources, const std::vector<Contour>& result, std::vector<Gi::Item*>& owner) {
    std::vector<Gi::Item*> changed;
    owner.assign(result.size(), nullptr);
    for(Gi::Item* item: sources) {
        const Geo::Polylines curves = item->curves();
        std::vector<size_t> found;
        for(const Geo::Polyline& curve: curves)
            for(size_t i{}; i < result.size(); ++i)
                if(!owner[i] && !r::contains(found, i) && same(curve, result[i].curve)) {
                    found.push_back(i);
                    break;
                }
        if(found.empty() || found.size() != curves.size()) changed.push_back(item);
        else
            for(size_t i: found) owner[i] = item;
    }
    return changed;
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
    std::vector<Gi::Item*> owner;
    const std::vector<Gi::Item*> removed = keepUnchanged({std::from_range, sources}, result, owner);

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
        owner[i] ? void(body.kept.insert(static_cast<AbstractShape*>(owner[i]))) : body.added.push_back(i);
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
    for(Gi::Item* item: removed) App::fileModel().removeNode(static_cast<AbstractShape*>(item));
    App::undoStack().endMacro();

    App::grView().scene()->clearSelection();
    for(AbstractShape* shape: selection) shape->setSelected(true);
    return true;
}

struct Combined {
    std::vector<Gi::Item*> sources; // что операция затронула
    std::vector<Contour> contours;  // что получилось на их месте
};

// ordered -- вычитают из первого операнда, а не из выделенного первым.
std::expected<Combined, QString> combined(Geo::ClipType_ type, std::vector<Operand> operands, bool ordered = false) {
    auto notEmpty = [](const Operand& o) { return !o.region.empty(); };
    Geo::Polygons region;
    Geo::Polylines open, rings;
    std::vector<Gi::Item*> sources;

    if(type == Union) {
        for(const Operand& operand: operands) {
            sources.append_range(operand.items);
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
        if(r::count_if(operands, notEmpty) < 2) return std::unexpected{QObject::tr("Select at least two closed shapes")};
        for(const Operand& operand: operands | v::filter(notEmpty)) {
            region ^= operand.region;
            open.append_range(operand.open);
            sources.append_range(operand.items);
        }
    } else {
        if(!ordered) std::swap(operands.front(), operands[baseOf(operands)]);
        const Operand& first = operands.front();
        auto others = operands | v::drop(1) | v::filter(notEmpty);
        if(others.empty()) return std::unexpected{QObject::tr("Select closed shapes after the first one")};
        sources = first.items;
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
            if(used) sources.append_range(other.items | v::filter([](const Gi::Item* item) { return r::all_of(item->curves(), &Geo::Polyline::isClosed); }));
        }
        if(type == Difference && sources.size() == first.items.size()) return std::unexpected{QObject::tr("The shapes do not overlap")};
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

    return Combined{std::move(sources), std::move(result)};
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

    const auto result = combined(type, std::move(operands));
    if(!result) return result.error();
    const std::vector<AbstractShape*> sources{std::from_range, result->sources | v::transform([](Gi::Item* item) { return static_cast<AbstractShape*>(item); })};
    return replaceShapes(sources, result->contours, title) ? QString{} : QObject::tr("Nothing to change");
}

//------------------------------------------------------------------------------
// Медь и контуры файлов

// Правка элементов одного файла: какими они были и какими стали.
struct UndoItems final : QUndoCommand {
    struct State {
        AbstractFile::ItemEdit before, after;
        bool edited; // правка была и до этого шага
    };

    UndoItems(std::weak_ptr<AbstractFile> file, std::vector<State>&& states, const QString& text)
        : QUndoCommand{text}
        , file_{std::move(file)}
        , states_{std::move(states)}
        , version_{file_.lock()->itemsVersion()} { }

    void undo() override {
        if(auto file = target())
            for(const State& state: states_) file->setItemEdit(state.before, state.edited);
    }
    void redo() override {
        if(auto file = target())
            for(const State& state: states_) file->setItemEdit(state.after);
    }

private:
    std::weak_ptr<AbstractFile> file_;
    std::vector<State> states_;
    int version_;

    // Файл закрыли, перечитали или построили заново -- шаг пуст.
    std::shared_ptr<AbstractFile> target() const {
        auto file = file_.lock();
        if(!file || file->itemsVersion() != version_) return {};
        App::project().setChanged();
        return file;
    }
};

// Где элемент лежит в файле. По этому месту правка и хранится.
std::optional<std::pair<int, int>> placeOf(const AbstractFile& file, const Gi::Item* item) {
    for(int group{}; const Gi::Group* items: file.itemGroups()) {
        const auto it = r::find(*items, item, [](const auto& ptr) { return ptr.get(); });
        if(it != items->end()) return std::pair{group, int(it - items->begin())};
        ++group;
    }
    return {};
}

void push(const QString& title, std::vector<std::unique_ptr<UndoItems>>& steps) {
    App::undoStack().beginMacro(title);
    for(auto& step: steps) App::undoStack().push(step.release());
    App::undoStack().endMacro();
}

// Один файл: операция над медью всех выделенных элементов разом, а куски
// результата -- тем элементам, из которых они вышли.
std::unique_ptr<UndoItems> clipCopper(Geo::ClipType_ type, const QString& title, std::span<Gi::DataFill* const> items, const Geo::Polygons& clips) {
    bool invertible{};
    const QTransform toLocal = items.front()->transform().inverted(&invertible);
    if(!invertible) return {};
    const Geo::Polygons local = Geo::transformed(clips, toLocal);
    // Касание -- тоже встреча: пересекать QRectF с общим краем не пересекает.
    constexpr double gap = Geo::exitWeldTolerance;
    const QRectF reach = local.boundingRect().adjusted(-gap, -gap, gap, gap);

    std::vector<Gi::DataFill*> hit;
    r::copy_if(items, std::back_inserter(hit), [&](const Gi::DataFill* item) {
        return !item->localRegion().empty() && (type == Intersection || reach.intersects(item->localRegion().boundingRect()));
    });
    if(hit.empty()) {
        if(type == Difference || type == Intersection) return {};
        hit.push_back(items.front()); // новый островок меди
    }

    Geo::Polygons copper = hit.front()->localRegion();
    if(hit.size() > 1) copper.unite(std::vector<const Geo::Polygons*>{std::from_range, hit | v::drop(1) | v::transform(&Gi::DataFill::localRegion) | v::transform([](const Geo::Polygons& p) { return &p; })});
    copper = Geo::BooleanOp(type, Geo::FillRule_::NonZero, copper, local);

    std::vector<std::vector<Geo::Polygon>> parts(hit.size());
    if(hit.size() == 1) {
        parts.front() = copper.all();
    } else {
        for(const Geo::Polygon& body: copper) {
            const QRectF bounds = body.boundingRect();
            const Geo::Polygons region{body};
            const auto from = r::find_if(hit, [&](const Gi::DataFill* item) {
                return bounds.intersects(item->localRegion().boundingRect()) && !(region & item->localRegion()).empty();
            });
            parts[from == hit.end() ? 0 : from - hit.begin()].push_back(body);
        }
    }

    auto ref = App::project().fileRef(items.front()->file()->id());
    const auto file = ref.lock();
    if(!file) return {};
    std::vector<UndoItems::State> states;
    for(auto&& [item, bodies]: v::zip(hit, parts)) {
        Geo::Polygons after{std::span<const Geo::Polygon>{bodies}};
        if((after ^ item->localRegion()).empty()) continue;
        if(const auto place = placeOf(*file, item)) {
            const auto [group, index] = *place;
            states.push_back({{group, index, item->localRegion(), {}}, {group, index, std::move(after), {}}, bool(file->itemEdit(group, index))});
        }
    }
    if(states.empty()) return {};
    return std::make_unique<UndoItems>(std::move(ref), std::move(states), title);
}

QString combineCopper(Geo::ClipType_ type, const QString& title, const std::vector<Gi::DataFill*>& fills, const std::vector<Gi::Item*>& cutters) {
    Geo::Polylines closed;
    for(const Gi::Item* item: cutters) closed.append_range(item->curves() | v::filter(&Geo::Polyline::isClosed));
    // Собственная граница меди её не режет: файл, показанный и заливкой, и
    // контурами, выделяется рамкой вместе с ними.
    if(r::any_of(cutters, [](const Gi::Item* item) { return item->type() == Gi::Type::DataPath; })) {
        Geo::Polylines borders;
        for(const Gi::DataFill* item: fills) borders.append_range(item->curves());
        std::erase_if(closed, [&](const Geo::Polyline& curve) { return withoutArea(curve) || r::any_of(borders, [&](const Geo::Polyline& border) { return sameRing(curve, border); }); });
    }
    const Geo::Polygons clips = Geo::evenOdd(closed);
    if(clips.empty()) return QObject::tr("Select a closed shape together with the copper");

    std::map<const AbstractFile*, std::vector<Gi::DataFill*>> files;
    for(Gi::DataFill* item: fills)
        if(item->file()) files[item->file()].push_back(item);
    std::vector<std::unique_ptr<UndoItems>> steps;
    for(const auto& [file, items]: files)
        if(auto step = clipCopper(type, title, items, clips)) steps.push_back(std::move(step));
    if(steps.empty()) return QObject::tr("The shapes do not change the copper");

    push(title, steps);
    return {};
}

// Сколько вершин контура лежит на прежних линиях элемента.
size_t common(const Geo::Polyline& curve, const Geo::Polylines& lines) {
    size_t count{};
    for(const Geo::Polyline& line: lines) {
        constexpr double gap = Geo::exitWeldTolerance;
        const QRectF reach = line.boundingRect().adjusted(-gap, -gap, gap, gap);
        count += r::count_if(curve, [&](const Geo::Vertex& vertex) { return reach.contains(vertex) && Geo::closestPoint(line, vertex).distance < gap; });
    }
    return count;
}

// Поставить результат на место линий sources. Линия, которой операция не
// коснулась, остаётся сама; прочие получают контуры, вышедшие из них же, --
// вместе с глубиной и цветом своего слоя, -- а лишние пустеют.
QString replaceLines(const std::vector<Gi::Item*>& sources, const std::vector<Contour>& result, const QString& title) {
    std::vector<Gi::Item*> owner;
    std::vector<Gi::Item*> changed = keepUnchanged(sources, result, owner);
    if(changed.empty() && !r::contains(owner, nullptr)) return QObject::tr("Nothing to change");

    std::map<Gi::Item*, Geo::Polylines> lines;
    for(Gi::Item* item: changed) lines[item];
    if(changed.empty()) { // прибавилось то, что ни одной линии не задело
        changed.push_back(sources.front());
        lines[sources.front()] = sources.front()->curves();
    }
    const std::vector<Geo::Polylines> before{std::from_range, changed | v::transform([](const Gi::Item* item) { return item->curves(); })};
    for(size_t i{}; i < result.size(); ++i) {
        if(owner[i]) continue;
        const std::vector<size_t> shared{std::from_range, before | v::transform([&](const Geo::Polylines& old) { return common(result[i].curve, old); })};
        lines[changed[r::max_element(shared) - shared.begin()]].push_back(result[i].curve);
    }

    std::map<const AbstractFile*, std::vector<UndoItems::State>> files;
    for(auto& [item, curves]: lines) {
        bool invertible{};
        const QTransform toLocal = item->transform().inverted(&invertible);
        const auto place = placeOf(*item->file(), item);
        if(!invertible || !place) return QObject::tr("Nothing to change");
        Geo::transform(curves, toLocal);
        const auto [group, index] = *place;
        files[item->file()].push_back({{group, index, {}, static_cast<Gi::DataPath*>(item)->localCurves()}, {group, index, {}, std::move(curves)}, bool(item->file()->itemEdit(group, index))});
    }
    std::vector<std::unique_ptr<UndoItems>> steps;
    for(auto& [file, states]: files) steps.push_back(std::make_unique<UndoItems>(App::project().fileRef(file->id()), std::move(states), title));
    push(title, steps);

    App::grView().scene()->clearSelection();
    for(Gi::Item* item: sources) item->setSelected(true); // опустевшие не выделяются
    return {};
}

// Контуры файлов. Одни они сочетаются между собой, как фигуры, а вместе с
// фигурами меняются контуры, фигуры же только режут их -- как и медь.
QString combineLines(Geo::ClipType_ type, const QString& title, const std::vector<Gi::Item*>& lines, const std::vector<AbstractShape*>& shapes) {
    if(shapes.empty()) {
        if(lines.size() < 2) return QObject::tr("Select at least two outlines");
        std::vector<Operand> operands;
        for(Gi::Item* item: lines) operands.push_back(operandOf({item}, item->selectOrder()));
        const auto result = combined(type, std::move(operands));
        return result ? replaceLines(result->sources, result->contours, title) : result.error();
    }

    // Все контуры сразу, а не по файлам: контур детали бывает разложен по слоям
    // и чертежам.
    std::vector<Operand> operands{operandOf(lines, 1)};
    operands.append_range(operandsOf(shapes));
    auto result = combined(type, std::move(operands), true);
    if(!result) return result.error();
    std::erase_if(result->sources, [](const Gi::Item* item) { return item->type() != Gi::Type::DataPath; });
    return replaceLines(result->sources, result->contours, title);
}

} // namespace

QString combine(Geo::ClipType_ type, const QString& title) {
    finishDrawing();
    const std::vector<AbstractShape*> shapes = selectedShapes();
    std::vector<Gi::DataFill*> fills;
    std::vector<Gi::Item*> lines;
    for(QGraphicsItem* item: App::grView().scene()->selectedItems())
        if(!item->isVisible()) continue;
        else if(item->type() == Gi::Type::DataSolid) fills.push_back(static_cast<Gi::DataFill*>(item));
        else if(auto* path = dynamic_cast<Gi::DataPath*>(item); path && path->file()) lines.push_back(path);

    if(shapes.empty() && fills.empty() && lines.empty()) return QObject::tr("Select at least two shapes");
    if(shapes.empty() && lines.empty()) return QObject::tr("Select a closed shape together with the copper");
    if(const auto* shape = withoutArea(shapes))
        return QObject::tr("The outline of \"%1 (%2)\" encloses no area").arg(shape->name()).arg(shape->id());

    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    // Медь режут фигурами, а без них -- контурами.
    const QString reason = !fills.empty() ? combineCopper(type, title, fills, shapes.empty() ? lines : std::vector<Gi::Item*>{std::from_range, shapes})
        : !lines.empty()                  ? combineLines(type, title, lines, shapes)
                                          : combineShapes(type, title, shapes);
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
