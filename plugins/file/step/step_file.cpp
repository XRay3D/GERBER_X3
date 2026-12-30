/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 30, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "step_file.h"

#include "step_holes.h"
#include "step_node.h"
#include "step_reader.h"
#include "step_sketches.h"
#include "step_sources.h"

#include "ft_model.h"
#include "geo/cancel.h"
#include "geo/util.h"
#include "gi_datapath.h"
#include "gi_datasolid.h"
#include "project.h"

namespace Step {

void Layer::setColor(const QColor& color) {
    fillColor = lineColor = color;
    fillColor.setAlpha(150);
    for(Gi::Group* group: {fill, contours})
        if(group) r::for_each(*group, [](auto& gi) { gi->changeColor(); });
}

void Layer::apply(bool shown) {
    if(!fill || !contours) return;
    fill->setVisible(shown && visible && itemsType != ItemsType::Paths);
    contours->setVisible(shown && visible && itemsType != ItemsType::Normal);
}

QStringList displayNames(const Bodies& bodies) {
    std::map<QString, int> total, met;
    for(const Body& body: bodies) ++total[body.name];
    QStringList names;
    for(int i{}; const Body& body: bodies) {
        ++i;
        if(body.name.isEmpty()) names << StepObj::tr("Body %1").arg(i);
        else if(total[body.name] == 1) names << body.name;
        else names << u"%1 (%2)"_s.arg(body.name).arg(++met[body.name]);
    }
    return names;
}

File::File() {
    itemsType_ = int(ItemsType::Normal);
    layerTypes_ = {
        {int(ItemsType::Normal), StepObj::tr("Normal"), StepObj::tr("Displays the areas of the views.")               },
        {int(ItemsType::Paths),  StepObj::tr("Paths"),  StepObj::tr("Displays the visible edges of the model.")       },
        {int(ItemsType::Both),   StepObj::tr("Both"),   StepObj::tr("Displays the areas and the edges of the model.")},
    };
}

// Отмеченные тела одной моделью.
static M3d::Model assemble(const Model& model, const Bodies& bodies) {
    M3d::Model mesh;
    mesh.deflection = model.deflection;
    for(auto&& [solid, body]: v::zip(model.solids, bodies)) {
        if(!body.on) continue;
        const int base = int(mesh.verts.size());
        for(const auto& [x, y, z]: solid.points) mesh.verts.emplace_back(float(x), float(y), float(z));
        for(const auto& [a, b, c]: solid.triangles) mesh.faces.push_back({{base + a, base + b, base + c, -1}});
        for(const Solid::Circle& circle: solid.circles)
            mesh.rims.push_back({circle.center, circle.axis, circle.radius,
                circle.points | v::transform([base](int i) { return base + i; }) | r::to<std::vector>()});
    }
    return mesh;
}

void File::build(const Model& model, Bodies bodies, const std::function<void(double)>& progress) {
    bodies_ = std::move(bodies);
    layers_.clear();
    modelHeight_ = {};
    const M3d::Model mesh = assemble(model, bodies_);
    if(mesh.empty()) return;

    const SettingsData settings = Settings::data();
    const auto extent = mesh.extent(M3d::View::Top);
    modelHeight_ = M3d::roundDepth(extent.height());
    const double topZero = settings.depthZero == SettingsData::ZeroModel ? 0.0 : extent.top;

    std::vector<Solid::Hole> holes;
    for(auto&& [solid, body]: v::zip(model.solids, bodies_))
        if(body.on) holes.append_range(solid.holes);

    int done{};
    const int total = std::popcount(settings.views);
    auto projections = mesh.projections(settings.views, topZero, [&] { progress(double(++done) / total); });

    // Стороны лежат друг на друге: показана сначала одна, иначе их отверстия
    // попадали бы в сверловку все сразу.
    bool first = true;
    for(M3d::Projection& projection: projections) {
        const auto view = projection.view;
        Layer& side = layers_[projection.name];
        side.setColor(projection.color);
        side.depth = projection.depth;
        side.region = std::move(projection.silhouette);
        side.visible = first;
        for(auto& [depth, path]: projection.lines) side.lines.emplace_back(depth, std::move(path));
        side.holes = openHoles(mesh, holes, view, view == M3d::View::Top ? topZero : mesh.extent(view).top);
        for(auto& floor: projection.floors) {
            Layer& layer = layers_[floor.name];
            layer.parent = projection.name;
            layer.setColor(floor.color);
            layer.depth = floor.depth;
            layer.visible = first;
            // Имена двух почти совпавших глубин одинаковы.
            layer.region |= std::move(floor.region);
            layer.pits |= std::move(floor.pits);
        }
        // Эскизы -- по отмеченным телам, как и всё прочее. Сами не показаны: иначе
        // их линии выделялись бы вместе с площадками.
        const double zero = view == M3d::View::Top ? topZero : mesh.extent(view).top;
        auto use = [&](const Sketch& sketch) { return sketch.solids.empty() || r::any_of(sketch.solids, [&](int body) { return bodies_[size_t(body)].on; }); };
        for(SketchPlane& plane: sketchPlanes(model.sketches, view, use)) {
            const double depth = M3d::roundDepth(zero - plane.height);
            Layer& layer = layers_[StepObj::tr("%1 sketch %2").arg(projection.name).arg(depth + 0.0, 0, 'f', 3)];
            layer.parent = projection.name;
            layer.sketch = true;
            layer.setColor(QColor{255, 64, 255});
            layer.depth = depth > -1e-6 ? std::max(depth, 0.0) : NoDepth;
            layer.itemsType = ItemsType::Paths;
            layer.visible = false;
            for(Geo::Polyline& line: plane.lines) layer.lines.emplace_back(layer.depth, std::move(line));
        }
        first = false;
    }
}

static const QString& parentOf(const Layer& layer) { return layer.parent; }

void File::setLayerVisible(const QString& name, bool visible) {
    if(!visible_ && visible) { // слой показали у спрятанного файла: виден он один
        for(auto& [_, layer]: layers_) layer.visible = false;
        visible_ = true;
    }
    // Вид прячут и показывают вместе с его площадками.
    M3d::withFloors(layers_, name, &parentOf, [&](const QString& key, Layer& layer) {
        if(!layer.sketch || key == name || !visible) layer.visible = visible; // эскиз показывают сам по себе
    });
    setVisible(visible_);
    rowsChanged();
}

void File::setLayerItemsType(const QString& name, ItemsType type) {
    M3d::withFloors(layers_, name, &parentOf, [&](const QString&, Layer& layer) {
        if(layer.sketch) return;
        layer.itemsType = type;
        layer.apply(visible_);
    });
    rowsChanged();
}

void File::setLayerColor(const QString& name, const QColor& color) {
    layers_.at(name).setColor(color);
    App::project().setChanged();
}

void File::setLayerSide(const QString& name, Side side) {
    const QString& parent = layers_.at(name).parent;
    M3d::withFloors(layers_, parent.isEmpty() ? name : parent, &parentOf, [side](const QString&, Layer& layer) { layer.side = side; });
    sidesChanged();
}

void File::setSide(Side side) {
    r::for_each(layers_ | v::values, [side](Layer& layer) { layer.side = side; });
    sidesChanged();
}

void File::sidesChanged() {
    // У строки файла -- «Низ», когда снизу все виды.
    side_ = !layers_.empty() && r::all_of(layers_ | v::values, [](const Layer& layer) { return layer.side == Bottom; }) ? Bottom : Top;
    mergedCurves_ = {};
    setTransform(transform_);
    rowsChanged();
}

Side File::sideOf(const Gi::Item& item) const {
    const auto layer = r::find_if(layers_ | v::values, [group = item.group()](const Layer& layer) { return layer.fill == group || layer.contours == group; });
    return layer == (layers_ | v::values).end() ? side_ : (*layer).side;
}

// Групп у слоя две, и идут они в порядке слоёв -- см. createGi().
QTransform File::groupTransform(size_t group) const {
    const size_t layer = group / 2;
    return layer < layers_.size() ? std::next(layers_.begin(), ptrdiff_t(layer))->second.laid() * transform_.toQTransform() : transform_.toQTransform();
}

void File::rowsChanged() {
    App::project().setChanged();
    if(node_) static_cast<Node*>(node_)->rowsChanged();
}

void File::setItemType(int type) {
    itemsType_ = type;
    for(auto& [_, layer]: layers_) {
        if(layer.sketch) continue;
        layer.itemsType = ItemsType(type);
        layer.apply(visible_);
    }
}

void File::setVisible(bool visible) {
    visible_ = visible;
    for(auto& [_, layer]: layers_) layer.apply(visible_);
}

void File::initFrom(AbstractFile* file) {
    AbstractFile::initFrom(file);
    static_cast<Node*>(node_)->setFile(this);
    // Что показано и каким цветом -- остаётся. Площадки, которых прежде не было
    // (состав тел другой), берут это у своего вида.
    const Layers& old = static_cast<const File*>(file)->layers_;
    for(auto& [name, layer]: layers_) {
        if(auto it = old.find(name); it != old.end()) {
            layer.visible = it->second.visible;
            layer.itemsType = it->second.itemsType;
            layer.side = it->second.side;
            layer.setColor(it->second.lineColor);
        } else if(it = old.find(layer.parent); it != old.end()) {
            layer.side = it->second.side;
            if(layer.sketch) continue;
            layer.visible = it->second.visible;
            layer.itemsType = it->second.itemsType;
        }
    }
    setTransform(transform_); // стороны у слоёв теперь прежние
    setVisible(visible_);
}

FileTree::Node* File::node() { return node_ ? node_ : node_ = new Node{this}; }

AbstractFile::Stock File::stock() const { return {.board = modelHeight_, .source = shortName()}; }

void File::createGi() {
    qDeleteAll(itemGroups_);
    itemGroups_.clear();
    for(auto& [name, layer]: layers_) {
        itemGroups_.push_back(layer.fill = new Gi::Group);
        itemGroups_.push_back(layer.contours = new Gi::Group);
        const auto pits = layer.pits.empty() ? nullptr : std::make_shared<const Geo::Polygons>(layer.pits);
        for(const Geo::Polygon& polygon: layer.region) {
            auto* item = new Gi::DataFill{Geo::Polygons{polygon}, this};
            item->setColorPtr(&layer.fillColor);
            item->setDepth(layer.depth);
            item->setPits(pits);
            layer.fill->push_back(item);
        }
        auto addPath = [&](Geo::Polyline path, double depth) {
            if(path.size() < 2) return;
            auto* item = new Gi::DataPath{{std::move(path)}, this};
            item->setPenColorPtr(&layer.lineColor);
            item->setDepth(depth);
            layer.contours->push_back(item);
        };
        if(layer.parent.isEmpty() || layer.sketch)
            for(const Line& line: layer.lines) addPath(line.path, line.depth);
        else
            for(Geo::Polyline& contour: layer.region.contours()) addPath(std::move(contour), layer.depth);
        layer.apply(visible_);
    }
    if(itemGroups_.empty()) itemGroups_.push_back(new Gi::Group); // itemGroup() отдаёт первую
    Sources::shown(name_, bodies_);
}

Geo::Polygons File::merge() const {
    Geo::Polygons all;
    for(const auto& [_, layer]: layers_)
        if(layer.parent.isEmpty()) all |= Geo::transformed(layer.region, layer.laid());
    return all;
}

std::vector<Geo::Polygon> File::keepOut(bool ignoreCopper) const {
    std::vector<Geo::Polygon> body;
    if(ignoreCopper || !visible_) return body;
    for(const auto& [_, layer]: layers_)
        if(layer.visible) body.append_range(Geo::transformed(layer.region, layer.laid()).all());
    return body;
}

std::vector<GraphicObject> File::getDataForGC(std::span<Criteria> criterias, GCType gcType, bool test) const {
    std::vector<GraphicObject> objects;
    if(!visible_ || gcType != GCType::Drill) return objects;
    const double scale = std::sqrt(std::abs(transform_.scale.x() * transform_.scale.y()));
    const QTransform t = transform_.toQTransform();
    for(const auto& [_, layer]: layers_) {
        if(!layer.visible) continue;
        const QTransform place = layer.laid() * t;
        for(const Hole& hole: layer.holes) {
            GraphicObject go;
            go.type = GraphicObject::Type(GraphicObject::Circle | GraphicObject::FlStamp);
            go.pos = hole.pos;
            go.path = Geo::Polyline{Geo::Vertex{hole.pos}};
            go.fill = Geo::Polygons{Geo::Polylines{Geo::circle(hole.diameter, hole.pos)}};
            const double diameter = M3d::roundDepth(hole.diameter * scale);
            go.raw = diameter;
            // Диаметр -- в имени: строки таблицы сверловки различаются именами.
            go.name = u"Ø%1|%2"_s.arg(diameter).arg(hole.through
                    ? StepObj::tr("through")
                    : StepObj::tr("%1 mm deep").arg(hole.depth));
            // Сквозное видно и сверху, и снизу: строки у сторон разные.
            if(layer.side == Bottom) go.name += u'|' + StepObj::tr("from below");
            go.depth = hole.depth;
            go.side = layer.side;
            go.thread = hole.thread;
            go.thread.diameter = M3d::roundDepth(hole.thread.diameter * scale);
            go.thread.pitch *= scale;
            if(r::none_of(criterias, [&](const Criteria& criterion) { return criterion.test(go); })) continue;
            objects.push_back(go * place);
            if(test) return objects;
        }
    }
    return objects;
}

} // namespace Step
