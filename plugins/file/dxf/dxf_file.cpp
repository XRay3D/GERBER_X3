/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License:                                                                     *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "dxf_file.h"

#include "section/dxf_blocks.h"
#include "section/dxf_entities.h"
#include "section/dxf_headerparser.h"
#include "section/dxf_sectionparser.h"
#include "section/dxf_tables.h"

#include "entities/dxf_entity.h"
#include "tables/dxf_layer.h"

//////////////////////

#include "dxf_node.h"
#include "geo/boolean.h"
#include "geo/path.h"
#include "gi_datapath.h"
#include "gi_datasolid.h"
#include "utils.h"
#include "ft_model.h"
#include "project.h"

#include <QDebug>
#include <QElapsedTimer>
#include <gi_dbg.h>

namespace Dxf {

File::File()
    : AbstractFile() {
    itemsType_ = int(ItemsType::Normal);
    layerTypes_ = {
        {int(ItemsType::Normal), DxfObj::tr("Normal"), DxfObj::tr("Displays paths with pen width and fill.")   },
        {int(ItemsType::Paths),  DxfObj::tr("Paths"),  DxfObj::tr("Displays paths without pen width.")         },
        {int(ItemsType::Both),   DxfObj::tr("Both"),   DxfObj::tr("Displays paths without and with pen width.")},
    };
}

File::~File() {
    for(const auto& [k, v]: layers_)
        delete v;
    for(auto [k, v]: sections_)
        delete v;
    for(const auto& [k, v]: blocks_)
        delete v;
}

void File::setItemType(int type) {
    itemsType_ = type;
    for(const auto& [name, layer]: layers_)
        layer->setItemsType(ItemsType(itemsType_));
}

int File::itemsType() const { return itemsType_; }

static const QString& parentOf(const Layer* layer) { return layer->parentName(); }

void File::setLayerVisible(const QString& name, bool visible) {
    M3d::withFloors(layers_, name, &parentOf, [&](const QString& key, Layer* layer) {
        if(key != name && layer->isEmpty()) return;
        layer->setVisible(visible);
        layersVisible_[key] = visible;
    });
    if(visible) visible_ = true; // слой показали у спрятанного файла
    layersChanged();
}

void File::setLayerItemsType(const QString& name, ItemsType type) {
    M3d::withFloors(layers_, name, &parentOf, [type](const QString&, Layer* layer) { layer->setItemsType(type); });
    layersChanged();
}

void File::layersChanged() {
    App::project().setChanged();
    if(node_) static_cast<Node*>(node_)->rowsChanged();
}

// Разбор вложенности вручную больше не нужен: Geo::Polygons и ЕСТЬ разобранный
// регион -- его собственные полигоны это тело, а полигоны того, что осталось от
// габаритной рамки после вычитания тела, -- вырезы. Прежде то же самое
// получалось объединением с рамкой по NonZero и обходом PolyTree.
const Geo::Polygons& File::groupedPaths(File::Group group, bool /*fl*/) {
    // Тело -- сама слитая геометрия, без копии; в groupedCurves_ живут только
    // вырезы.
    const Geo::Polygons& region = mergedCurves();
    if(group == CopperGroup) return region;

    if(groupedCurves_.empty()) {
        // Поле рамки вокруг детали: миллиметр с каждой стороны, лишь бы вырезы
        // оказались внутри неё и отделились от бесконечности.
        constexpr double margin = 1.0;
        QRectF box = region.boundingRect();
        box.adjust(-margin, -margin, margin, margin);
        groupedCurves_ = Geo::Polygons{Geo::Polylines{Geo::rectangle(box.width(), box.height(), box.center())}} - region;
    }

    return groupedCurves_;
}

void File::initFrom(AbstractFile* file) {
    AbstractFile::initFrom(file);
    auto* node = static_cast<Node*>(node_);
    node->closeWindows(); // прежний файл ещё жив, окна смотрят на него
    node->setFile(this);
    // Слои, которые прятали или показывали в дереве, остаются как были. У
    // спрятанного целиком файла их видимость лежит в снимке.
    const auto* old = static_cast<const File*>(file);
    for(const auto& [name, layer]: layers_) {
        if(old->visible_) {
            if(auto it = old->layers_.find(name); it != old->layers_.end()) layer->setVisible(it->second->isVisible());
        } else if(auto it = old->layersVisible_.find(name); it != old->layersVisible_.end()) {
            layer->setVisible(it->second);
        }
    }
}

FileTree::Node* File::node() {
    return node_ ? node_ : node_ = new Node{this};
}

AbstractFile::Stock File::stock() const {
    return {.board = modelHeight_, .source = shortName()};
}

Layer* File::layer(const QString& name) {
    if(auto it = layers_.find(name); it != layers_.end())
        return it->second;
    // Секции может ещё не быть: ENTITIES без HEADER и TABLES разбирается раньше,
    // чем в sections_ хоть что-то попадёт (правая часть присваивания
    // sections_[type] = new Section... считается до вставки в карту), и
    // sections_.begin() смотрел бы в end(). Такой слой цепляется прямо к файлу.
    Layer* l = sections_.empty()
        ? new Layer{this}
        : new Layer{sections_.begin()->second, name};
    l->name_ = name;
    return layers_[name] = l;
}

uint32_t File::type() const { return DXF; }

double File::unitsToMm() const {
    const auto var = header_.find(u"$INSUNITS"_s);
    if(var == header_.end()) return 1.0;
    const auto code = var->second.find(70);
    if(code == var->second.end()) return 1.0;
    switch(code->second.toInt()) {
    case 1 : return 25.4;   // дюймы
    case 2 : return 304.8;  // футы
    case 4 : return 1.0;    // мм
    case 5 : return 10.0;   // см
    case 6 : return 1000.0; // м
    case 9 : return 0.0254; // mil
    case 13: return 0.001;  // мкм
    case 14: return 100.0;  // дм
    default: return 1.0;    // 0 -- без единиц, прочие -- редкость: как мм
    }
}

void File::applyUnits() {
    const double k = unitsToMm();
    if(k == 1.0) return;
    qInfo("Dxf: %s -- $INSUNITS, scale %g to mm", qPrintable(shortName()), k);
    const QTransform t = QTransform::fromScale(k, k);
    for(auto& [name, layer]: layers_)
        for(DxfGo& go: layer->graphicObjects_) {
            go.fill = Geo::transformed(go.fill, t);
            Geo::transform(go.path, t);
            if(!std::isnan(go.pos.x())) go.pos *= k;
            if(auto* diameter = std::any_cast<double>(&go.raw)) *diameter *= k;
            go.z_ *= k;
        }
    mesh_.scale(k);
}

namespace {

// Глубины ближе микрона -- одна. У объекта без глубины ключ свой.
constexpr qint64 noDepth = std::numeric_limits<qint64>::min();
qint64 depthKey(double depth) { return std::isnan(depth) ? noDepth : std::llround(depth * 1e3); }

} // namespace

void File::assignDepths() {
    double top = -std::numeric_limits<double>::infinity(), bottom = -top;
    auto add = [&](double low, double high) { bottom = std::min(bottom, low), top = std::max(top, high); };
    // Скрытый слой нуля не задаёт: рамка или размеры могут висеть где угодно.
    for(const auto& [name, layer]: layers_)
        if(layer->isVisible())
            for(const DxfGo& go: layer->graphicObjects_)
                if(!std::isnan(go.z_)) add(go.z_, go.z_);
    if(!mesh_.empty()) {
        const auto extent = mesh_.extent(View::Top);
        add(extent.bottom, extent.top);
    }
    zero_ = settings_.depthZero == SettingsData::ZeroDrawing ? 0.0 : top;
    if(!(bottom < zero_ - 1e-3)) return;
    for(auto& [name, layer]: layers_)
        for(DxfGo& go: layer->graphicObjects_)
            if(const double depth = zero_ - go.z_; depth > -1e-6) go.setDepth(M3d::roundDepth(std::max(depth, 0.0)));
}

void File::createProjectionLayers() {
    if(mesh_.empty()) return;
    modelHeight_ = M3d::roundDepth(mesh_.extent(View::Top).height());

    Timer t{__FUNCTION__};

    // Ноль вида сверху общий с плоскими объектами.
    for(M3d::Projection& projection: mesh_.projections(settings_.views, zero_)) {
        Layer* l = layer(projection.name);
        l->setColor(projection.color);
        // Контуры модели тела не ограничивают, и регион слоя -- один силуэт.
        l->groupedCurves_ = projection.silhouette;
        l->addGraphicObject(DxfGo{-1, Geo::Polyline{}, std::move(projection.silhouette)});
        l->graphicObjects_.back().setDepth(projection.depth);
        for(auto& [depth, path]: projection.lines) {
            l->addGraphicObject(DxfGo{-1, std::move(path)});
            l->graphicObjects_.back().setDepth(depth);
        }
        for(const auto& level: projection.floors) {
            Layer* floor = layer(level.name);
            floor->parent_ = projection.name;
            floor->setColor(level.color);
            floor->groupedCurves_ |= level.region;
            floor->pits_ |= level.pits;
            for(Geo::Polyline& contour: level.region.contours()) {
                floor->addGraphicObject(DxfGo{-1, std::move(contour)});
                floor->graphicObjects_.back().setDepth(level.depth);
            }
        }
    }

    mesh_.clear();
}

// Регион набора объектов: замкнутые контуры -- по вложенности друг в друга,
// готовые заливки -- поверх.
static Geo::Polygons fillOf(const std::vector<const DxfGo*>& objects) {
    Geo::Polylines contours;
    std::vector<Geo::Polygon> parts;
    // Замкнутый контур с шириной: тело -- по вложенности, как у всех, а полоса
    // вдоль контура -- поверх готовым регионом.
    for(const DxfGo* go: objects)
        if(go->path.isClosed()) {
            contours.push_back(go->path);
            if(go->path.width > 0)
                parts.append_range(Geo::evenOdd(Geo::Polylines{go->path}).boundaryBand(go->path.width / 2).all());
        } else
            parts.append_range(go->fill.all());
    Geo::Polygons fill = Geo::evenOdd(contours);
    if(!parts.empty()) fill |= Geo::Polygons{std::span<const Geo::Polygon>{parts}};
    return fill;
}

// Объекты одной глубины, чьи контуры друг другу дырки: сама глубина и номер
// объекта другой глубины, внутри которого они лежат (-1 -- такого нет).
using Nest = std::pair<qint64, ptrdiff_t>;

// Контур в контуре той же глубины -- дырка, но только пока между ними нет
// заливки другой глубины. Остров на Z = 0 внутри кармана рамке на Z = 0 не
// дырка, а площадка в самом кармане.
static std::map<Nest, std::vector<const DxfGo*>> nestsOf(const std::map<qint64, std::vector<const DxfGo*>>& byDepth) {
    struct Outline {
        const DxfGo* go;
        qint64 key;
        Geo::Polylines contours;
        QRectF box;
        double area{}, slack{}; // slack -- площадь каймы в 10 мкм: ближе контуры считаются совпавшими
    };
    std::vector<Outline> outlines;
    for(const auto& [key, objects]: byDepth)
        for(const DxfGo* go: objects) {
            Outline o{go, key, go->path.isClosed() ? Geo::Polylines{go->path} : go->fill.contours()};
            for(const Geo::Polyline& c: o.contours) o.box |= c.boundingRect(), o.slack += c.perimeter() * 0.01;
            o.area = go->path.isClosed() ? go->path.area() : go->fill.area();
            outlines.push_back(std::move(o));
        }
    r::stable_sort(outlines, {}, &Outline::area);

    auto isInside = [](const Outline& in, const Outline& out) {
        constexpr double eps = 1e-3;
        if(!(out.area - in.area > in.slack) || !out.box.adjusted(-eps, -eps, eps, eps).contains(in.box)) return false;
        // Вершины на самой границе ничего не говорят: остров может касаться стенки.
        for(const Geo::Polyline& contour: in.contours)
            for(size_t i{}; i < contour.size(); i += contour.size() / 8 + 1)
                if(r::none_of(out.contours, [&](const Geo::Polyline& c) { return Geo::closestPoint(c, contour[i]).distance < eps; })
                    && !Geo::encloses(out.contours, contour[i])) return false;
        return true;
    };

    std::map<Nest, std::vector<const DxfGo*>> nests;
    std::vector<ptrdiff_t> around(outlines.size(), -1);
    // От больших к меньшим: окружение внешнего нужно вложенному.
    for(size_t i = outlines.size(); i--;) {
        const Outline& o = outlines[i];
        std::vector<size_t> between; // объекты другой глубины вокруг, от ближнего
        size_t same = i + 1;         // ближайший снаружи на той же глубине
        for(; same < outlines.size(); ++same)
            if(isInside(o, outlines[same])) {
                if(outlines[same].key == o.key) break;
                between.push_back(same);
            }
        if(same < outlines.size()) {
            around[i] = around[same];
            // Чем залито место вокруг: контуры своей группы -- по чётности, готовые
            // заливки -- поверх, как в fillOf().
            struct Cover {
                size_t nearest, last;
                bool odd{}, solid{};
            };
            std::map<Nest, Cover> covers;
            for(size_t k: between) {
                const Outline& b = outlines[k];
                if(!isInside(b, outlines[same])) continue;
                auto [it, fresh] = covers.try_emplace(Nest{b.key, around[k]}, k, k);
                Cover& cover = it->second;
                if(!b.go->path.isClosed()) cover.solid = true;
                else if(fresh || b.area - outlines[cover.last].area > b.slack) cover.odd = !cover.odd, cover.last = k; // иначе обведён дважды
            }
            auto filled = covers | v::values | v::filter([](const Cover& c) { return c.odd || c.solid; }) | v::transform(&Cover::nearest);
            if(!filled.empty()) around[i] = ptrdiff_t(r::min(filled));
        }
        nests[{o.key, around[i]}].push_back(o.go);
    }
    return nests;
}

void Layer::buildFill() {
    std::map<qint64, std::vector<const DxfGo*>> byDepth;
    std::vector<const DxfGo*> all;
    for(const DxfGo& go: graphicObjects_) {
        all.push_back(&go);
        // Открытый путь без заливки тела не даёт, и глубина его тут ни при чём.
        if(go.path.isClosed() || !go.fill.empty()) byDepth[depthKey(go.depth())].push_back(&go);
    }
    groupedCurves_ = fillOf(all);
    levels_.clear();
    if(byDepth.size() < 2) return;

    // На разной глубине контуры друг для друга не дырки, а площадки: меньшая
    // вырезается из большей. Совпавшие (верхняя и нижняя кромка одной стенки)
    // -- это карман, и остаётся глубокий.
    struct Body {
        Geo::Polygons region;
        QRectF box;
        double area;
        qint64 key;
    };
    std::vector<Body> bodies;
    for(const auto& [nest, objects]: nestsOf(byDepth))
        for(const Geo::Polygon& p: fillOf(objects))
            bodies.push_back({Geo::Polygons{p}, p.boundingRect(), p.outer().area(), nest.first});
    r::stable_sort(bodies, [](const Body& l, const Body& r) {
        const double lk = std::round(std::log(l.area) * 1e6), rk = std::round(std::log(r.area) * 1e6);
        return lk != rk ? lk < rk : l.key > r.key;
    });
    std::map<qint64, std::vector<Geo::Polygon>> levels, pits;
    for(size_t i{}; i < bodies.size(); ++i) {
        // Вычитать разом: по одному большая рамка с тысячами площадок стоит минут.
        std::vector<Geo::Polygon> higher, deeper;
        for(const Body& b: bodies | v::take(i))
            if(b.key != bodies[i].key && b.box.intersects(bodies[i].box)) (b.key > bodies[i].key ? deeper : higher).append_range(b.region.all());
        Geo::Polygons rest = bodies[i].region;
        if(!higher.empty()) rest -= Geo::Polygons{std::span<const Geo::Polygon>{higher}};
        if(!deeper.empty()) {
            const Geo::Polygons below{std::span<const Geo::Polygon>{deeper}};
            for(const Geo::Polygon& p: rest & below)
                if(p.area() > 1e-4) pits[bodies[i].key].push_back(p);
            rest -= below;
        }
        for(const Geo::Polygon& p: rest)
            if(p.area() > 1e-4) levels[bodies[i].key].push_back(p);
    }
    for(auto& [key, polygons]: levels) {
        Level& level = levels_.emplace_back(byDepth.at(key).front()->depth(), Geo::Polygons{std::span<const Geo::Polygon>{polygons}},
            Geo::Polygons{std::span<const Geo::Polygon>{pits[key]}});
        // Остров той же глубины в яме -- материал, а не пустота.
        if(!level.pits.empty()) level.pits -= level.region;
    }
}

void File::createGi() {
    Timer t{__FUNCTION__};

    for(auto& [name, layer]: layers_)
        for(auto& go: layer->graphicObjects_)
            go.file_ = this;

    // r::fill(layers_
    // | v::transform(&Layers::value_type::second)
    // | v::transform(&Layer::graphicObjects_)
    // | v::join
    // | v::transform(&DxfGo::file_),
    // this);

    Gi::Group* igNorm = itemGroups_.back();
    Gi::Group* igPath = new Gi::Group;
    itemGroups_.push_back(igPath);

    int i{};
    mergedCurves_ = {}; // пересобирается из слоёв тут же, ниже

    for(auto& [name, layer]: layers_) {
        if(layer->graphicObjects_.size()) {
            if(i++) {
                itemGroups_.push_back(igNorm = new Gi::Group);
                itemGroups_.push_back(igPath = new Gi::Group);
            }

            // Слой, пришедший из проекта, уже разобран, проекция 3D-модели --
            // тоже; при разборе файла заливку прочих надо собрать из объектов --
            // и ВСЕМ слоем разом, а не пообъектно. Замкнутый контур объекта -- это ещё не тело: телом
            // или дыркой его делает ВЛОЖЕННОСТЬ в соседние контуры слоя
            // (even-odd, как у HATCH), и объединение готовых пообъектных тел
            // её теряло -- рамка платы проглатывала отверстия и внутреннюю
            // рамку, нарисованные отдельными сущностями внутри неё.
            //
            // Объекты без своего замкнутого контура (текст, штриховка, штрих
            // ненулевой ширины, силуэт проекции) в чередование не входят: их
            // заливка -- готовый регион, дырки у него известны точно, и он
            // объединяется поверх.
            if(layer->groupedCurves_.empty()) layer->buildFill();
            mergedCurves_ |= layer->groupedCurves_;

            for(auto& go: layer->graphicObjects_) {
                if(go.path.size() > 1) {
                    auto gItem = new Gi::DataPath{{go.path}, this};
                    if(go.entity()) {
                        // gItem->setToolTip(u"Line %1\n%2"_s
                        // .arg(go.entity()->data[0].line())
                        // .arg(go.entity()->name()));
                        gItem->setToolTip(go.entity()->name());
                    }
                    gItem->setDepth(go.depth());
                    gItem->setPenColorPtr(&layer->colorPath_);
                    igPath->push_back(gItem);
                }
            }

            auto addFill = [&](const Geo::Polygons& region, const Geo::Polygons& pits, double depth) {
                const auto under = pits.empty() ? nullptr : std::make_shared<const Geo::Polygons>(pits);
                for(const Geo::Polygon& polygon: region) {
                    auto gItem = new Gi::DataFill{Geo::Polygons{polygon}, this};
                    gItem->setColorPtr(&layer->colorNorm_);
                    gItem->setDepth(depth);
                    gItem->setPits(under);
                    igNorm->push_back(gItem);
                }
            };
            if(layer->levels_.empty()) addFill(layer->groupedCurves_, layer->pits_, layer->depth());
            for(const Layer::Level& level: layer->levels_) addFill(level.region, level.pits, level.depth);

            igNorm->shrink_to_fit();
            igPath->shrink_to_fit();
            layer->itemGroupNorm = igNorm;
            layer->itemGroupPath = igPath;

            // Тип слоя -- что показывать: заливку, контуры или и то и другое.
            // У свежего разбора он ещё не выбран (Null), и берётся по факту --
            // какие группы непусты; у файла из проекта он прочитан вместе со
            // слоем, и трогать его нельзя. Прежде здесь стояло безусловное
            // setItemsType(Both): оно затирало и выбранное, и прочитанное, а
            // следующее сохранение записывало Both -- отсюда «слои не помнят тип».
            const bool fresh = layer->itemsType_ == ItemsType::Null;
            if(fresh) layer->itemsType_ = igNorm->size() ? ItemsType::Normal : ItemsType::Paths;
            // Видимость -- своя у каждого слоя и приходит из проекта вместе с
            // ним. Файловый снимок layersVisible_ для этого не годится: он
            // частичный (preSave обновляет его, лишь когда тот пуст, а
            // NodeLayer::setData дописывает по одному слою) и нужен для другого
            // -- вернуть видимость слоёв после того, как файл прятали целиком.
            // У свежего разбора она -- из таблицы слоёв (Layer::parse).
            // Применить и её, и тип к ТОЛЬКО ЧТО созданным группам. Через setItemsType
            // нельзя: у него отсечка «тип не менялся», и по прочитанному из
            // проекта типу она бы как раз и сработала.
            layer->applyItemsType();
        }
    }

    // Вырезы -- по объединённой геометрии всех слоёв и по запросу (groupedPaths):
    // по одному слою их не определить.
    groupedCurves_ = {};
}

bool File::isVisible() const { return visible_; }

void File::setVisible(bool visible) {
    if(visible == visible_)
        return;
    visible_ = visible;
    if(visible_) {
        for(const auto& [name, vis]: layersVisible_)
            layers_[name]->setVisible(vis);
    } else {
        layersVisible_.clear();
        for(const auto& [name, layer]: layers_) {
            if(!layer->isEmpty()) {
                layersVisible_[name] = layer->isVisible();
                layers_[name]->setVisible(false);
            }
        }
    }
}

// Заливка СЛОЯ, а не его объектов: телом или дыркой контур делает соседство с
// другими контурами слоя. Скрытый слой -- не медь, как и для остальных УП.
// Полярности у DXF нет, поэтому ignoreCopper снимает запрет целиком.
std::vector<Geo::Polygon> File::keepOut(bool ignoreCopper) const {
    if(ignoreCopper) return {};
    std::vector<Geo::Polygon> copper;
    for(const auto& [name, layer]: layers_)
        if(layer->isVisible()) copper.append_range(layer->groupedCurves_.all());
    return copper;
}

namespace {

// Окружности, которые записаны дугами: двумя половинами порознь (ARC или
// незамкнутые LWPOLYLINE) или одной полилинией из дуг. Нарисованное дважды --
// одна окружность. tolerance -- в единицах чертежа.
std::vector<DxfGo> circlesOfArcs(const std::vector<DxfGo>& objects, double tolerance) {
    struct Circle {
        QPointF center;
        double radius;
        double width; // толщина линии
        double depth;
        std::vector<std::pair<double, double>> spans; // углы внутри оборота
    };
    std::multimap<double, Circle> circles; // по X центра

    auto sameDepth = [](double l, double r) { return std::isnan(l) ? std::isnan(r) : std::abs(l - r) < 1e-3; };

    for(const DxfGo& go: objects) {
        const Geo::Polyline& path = go.path;
        if(go.type & GraphicObject::FlStamp || path.size() < 2) continue;

        std::vector<Geo::Arc> arcs;
        bool round = true;
        for(size_t i{}, count = path.size() - !path.isClosed(); round && i < count; ++i) {
            const Geo::Vertex &from = path[i], &to = path[(i + 1) % path.size()];
            if(const auto arc = Geo::arcOf(from, to, from.bulge)) arcs.push_back(*arc);
            else round = Geo::distance(from, to) <= tolerance; // замыкающий отрезок в ноль длиной
        }
        if(!round || arcs.empty()) continue;

        // Центр точнее всего у самой длинной дуги.
        const Geo::Arc& main = *r::max_element(arcs, {}, [](const Geo::Arc& arc) { return std::abs(arc.theta); });
        auto same = [&](QPointF center, double radius) {
            return Geo::distance(center, main.center) <= tolerance && std::abs(radius - main.radius) <= tolerance;
        };
        if(main.radius <= 2.0 * tolerance || !r::all_of(arcs, [&](const Geo::Arc& arc) { return same(arc.center, arc.radius); })) continue;

        auto it = circles.lower_bound(main.center.x() - tolerance);
        const auto end = circles.upper_bound(main.center.x() + tolerance);
        while(it != end && !(same(it->second.center, it->second.radius) && sameDepth(it->second.depth, go.depth()))) ++it;
        if(it == end) it = circles.emplace(main.center.x(), Circle{main.center, main.radius, path.width, go.depth(), {}});
        it->second.width = std::max(it->second.width, path.width);

        for(const Geo::Arc& arc: arcs) {
            const double from = std::fmod(std::min(arc.startAngle, arc.endAngle()) + 4.0 * pi, 2.0 * pi), to = from + std::abs(arc.theta);
            it->second.spans.emplace_back(from, std::min(to, 2.0 * pi));
            if(to > 2.0 * pi) it->second.spans.emplace_back(0.0, to - 2.0 * pi);
        }
    }

    std::vector<DxfGo> found;
    for(auto& [_, circle]: circles) {
        const double gap = 2.0 * tolerance / circle.radius;
        double reached{};
        r::sort(circle.spans);
        for(const auto& [from, to]: circle.spans) {
            if(from > reached + gap) break;
            reached = std::max(reached, to);
        }
        if(reached < 2.0 * pi - gap) continue; // не вся: скругление, условная резьба
        // Как у LwPolyline::toGo: контур -- ось, у сплошной точки -- край.
        Geo::Polyline edge = Geo::circle(circle.radius * 2.0 + circle.width, circle.center), axis = edge;
        if(circle.width < circle.radius * 2.0) axis = Geo::circle(circle.radius * 2.0, circle.center), axis.width = circle.width;
        DxfGo& go = found.emplace_back(-1, std::move(axis), Geo::Polygons{Geo::Polylines{std::move(edge)}});
        go.type = GraphicObject::Type(GraphicObject::FlStamp | GraphicObject::Circle);
        go.pos = circle.center;
        go.setDepth(circle.depth);
    }
    return found;
}

} // namespace

std::vector<GraphicObject> File::getDataForGC(std::span<Criteria> criterias, GCType gcType, bool test) const {

    std::vector<GraphicObject> retData;
    // Насколько у кусков одной окружности расходятся центр и радиус, мм.
    constexpr double tolerance = 0.01;
    const double scale = std::sqrt(std::abs(transform_.scale.x() * transform_.scale.y()));
    auto t = transform_.toQTransform(); // cached  QTransform
    for(auto&& criterion: criterias) {
        for(auto&& [name, layer]: layers()) {
            if(!layer->isVisible()) continue;
            const auto circles = gcType == GCType::Drill && scale > 0.0 ? circlesOfArcs(layer->graphicObjects(), tolerance / scale) : std::vector<DxfGo>{};
            for(const auto& go: std::array{std::span{layer->graphicObjects()}, std::span{circles}} | v::join) {
                auto transformedGo = go * t; // return copy
                if(criterion.test(transformedGo)) {
                    auto& g = retData.emplace_back(transformedGo);
                    if(g.type & GraphicObject::Circle)
                        g.path.clear();
                    if(test)
                        return retData;

                    switch(gcType) {
                    case GCType::Drill: {
                        double drillDiameter{};
                        const QRectF rect = g.fill.boundingRect();
                        // auto& ap = *apertures_.at(go.state.aperture());

                        // auto name {ap.name()};
                        // if (ap.withHole())
                        // drillDiameter = ap.drillDiameter();
                        // else
                        // drillDiameter = ap.minSize();
                        drillDiameter = std::min(rect.width(), rect.height());
                        // name += QObject::tr(", drill Ø%1mm").arg(drillDiameter);
                        // Диаметр -- какой виден: в «Контурах» по оси линии, в заливке -- вместе с ней.
                        if(const double width = transformedGo.path.width; width > 0.0 && layer->itemsType() == ItemsType::Paths) {
                            drillDiameter -= width;
                            g.fill = Geo::Polygons{Geo::Polylines{Geo::circle(drillDiameter, rect.center())}};
                        }
                        if(go.entityId() == size_t(-1)) drillDiameter = std::round(drillDiameter * 1e3) * 1e-3; // собрана из дуг: координаты в файле округлены
                        g.raw = drillDiameter /** go.scaleX()*/;
                        g.depth = go.depth();
                        g.name = /*u"С Ø"_s +*/ QString::number(drillDiameter);
                    } break;
                    default: break;
                    }
                }
            }
        }
    }

    return retData;

    // std::any Plugin::getDataForGC(AbstractFile* file, GCode::Plugin* plugin, std::any param) {
    // if (plugin->type() == ::GCode::Drill) {
    // DrillPlugin::Preview retData;
    // auto const dxfFile = static_cast<File*>(file);
    // QTransform t {dxfFile->transform()};
    // for (int ctr {}; auto&& [name, layer] : dxfFile->layers()) {
    // for (auto&& go : layer->graphicObjects())
    // if (auto circle = (const Circle*)go.entity(); go.entity()->type() == Entity::CIRCLE)
    // retData[{ctr, circle->radius * 2, false, name + u": CIRCLE"_s}].posOrPath.emplace_back(t.map(circle->centerPoint));
    // ctr++;
    // }
    // return retData;
    // }
    // return {};
    // }
}

void File::preSave() const {
    if(!layersVisible_.size() && visible_)
        for(const auto& [name, layer]: layers_)
            if(!layer->isEmpty()) layersVisible_[name] = layer->isVisible();
    AbstractFile::preSave();
}

Geo::Polygons File::merge() const { return mergedCurves_; }

} // namespace Dxf
