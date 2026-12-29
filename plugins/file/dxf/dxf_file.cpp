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

void File::setLayerVisible(const QString& name, bool visible) {
    layers_.at(name)->setVisible(visible);
    layersVisible_[name] = visible;
    // Вид 3D-модели прячут и показывают вместе с его площадками.
    for(const auto& [child, layer]: layers_)
        if(layer->parentName() == name && !layer->isEmpty()) {
            layer->setVisible(visible);
            layersVisible_[child] = visible;
        }
    if(visible) visible_ = true; // слой показали у спрятанного файла
    layersChanged();
}

void File::setLayerItemsType(const QString& name, ItemsType type) {
    layers_.at(name)->setItemsType(type);
    layersChanged();
}

void File::layersChanged() {
    App::project().setChanged();
    if(!node_) return;
    auto& model = App::fileModel();
    const QModelIndex file = node_->index();
    emit model.dataChanged(file, file);
    // Площадки 3D-модели лежат уровнем ниже, под строкой своего вида.
    auto changed = [&model](this auto&& self, const QModelIndex& parent) -> void {
        const int rows = model.rowCount(parent);
        if(!rows) return;
        emit model.dataChanged(model.index(0, 0, parent), model.index(rows - 1, model.columnCount(parent) - 1, parent));
        for(int row{}; row < rows; ++row) self(model.index(row, 0, parent));
    };
    changed(file);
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
    node->file = this;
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

// Без хвоста от сложения и перевода единиц: глубина уходит в поле формы и в УП.
double roundDepth(double depth) { return std::round(depth * 1e6) / 1e6; }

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
            if(const double depth = zero_ - go.z_; depth > -1e-6) go.setDepth(roundDepth(std::max(depth, 0.0)));
}

void File::createProjectionLayers() {
    if(mesh_.empty()) return;
    modelHeight_ = roundDepth(mesh_.extent(View::Top).height());

    Timer t{__FUNCTION__};

    for(int i{}; i < int(View::Count); ++i) {
        auto view = View(i);
        if(!(settings_.views & viewBit(view))) continue;

        Geo::Polygons silhouette = mesh_.project(view);
        if(silhouette.empty()) continue;

        const auto extent = mesh_.extent(view);
        // Ноль вида сверху общий с плоскими объектами; у прочих видов своих
        // объектов нет, и считать остаётся от ближней точки модели.
        const double zero = view == View::Top ? zero_ : extent.top;
        auto depthOf = [zero](double height) {
            const double depth = zero - height;
            return depth < -1e-6 ? std::numeric_limits<double>::quiet_NaN() : roundDepth(std::max(depth, 0.0));
        };

        const QRectF rect = silhouette.boundingRect();
        const QString name = viewName(view);
        Layer* l = layer(name);
        l->setColor(viewColor(view));
        // Силуэт -- то, что останется, если обойти модель насквозь, так что
        // глубина его -- до самого низа. Контуры модели тела не ограничивают,
        // и регион слоя -- один силуэт.
        l->groupedCurves_ = silhouette;
        l->addGraphicObject(DxfGo{-1, Geo::Polyline{}, std::move(silhouette)});
        l->graphicObjects_.back().setDepth(depthOf(extent.bottom));
        for(Model3D::Wire& wire: mesh_.wires(view)) {
            l->addGraphicObject(DxfGo{-1, std::move(wire.path)});
            if(wire.height) l->graphicObjects_.back().setDepth(depthOf(*wire.height));
        }

        const auto levels = mesh_.levels(view);
        qInfo("Dxf: %s - %zu contours, %g x %g x %g mm, %zu wires, %zu levels",
            qPrintable(name), l->groupedCurves_.size(),
            rect.width(), rect.height(), extent.height(),
            l->graphicObjects_.size() - 1, levels.size());

        for(const Model3D::Level& level: levels) {
            const double depth = depthOf(level.height);
            Layer* floor = layer(u"%1 %2"_s.arg(name).arg(std::isnan(depth) ? level.height : depth, 0, 'f', 3));
            floor->parent_ = name;
            // Чем глубже, тем темнее.
            const double share = extent.height() > 0 ? (extent.top - level.height) / extent.height() : 0.0;
            floor->setColor(viewColor(view).lighter(int(140 - 80 * share)));
            floor->groupedCurves_ |= level.region;
            for(Geo::Polyline& contour: level.region.contours()) {
                floor->addGraphicObject(DxfGo{-1, std::move(contour)});
                floor->graphicObjects_.back().setDepth(depth);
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
    for(const auto& [key, objects]: byDepth)
        for(const Geo::Polygon& p: fillOf(objects))
            bodies.push_back({Geo::Polygons{p}, p.boundingRect(), p.outer().area(), key});
    r::stable_sort(bodies, [](const Body& l, const Body& r) {
        const double lk = std::round(std::log(l.area) * 1e6), rk = std::round(std::log(r.area) * 1e6);
        return lk != rk ? lk < rk : l.key > r.key;
    });
    std::map<qint64, std::vector<Geo::Polygon>> levels;
    for(size_t i{}; i < bodies.size(); ++i) {
        Geo::Polygons rest = bodies[i].region;
        for(size_t k{}; k < i; ++k)
            if(bodies[k].key != bodies[i].key && bodies[k].box.intersects(bodies[i].box)) rest -= bodies[k].region;
        for(const Geo::Polygon& p: rest)
            if(p.area() > 1e-4) levels[bodies[i].key].push_back(p);
    }
    for(auto& [key, polygons]: levels)
        levels_.push_back({byDepth.at(key).front()->depth(), Geo::Polygons{std::span<const Geo::Polygon>{polygons}}});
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

            auto addFill = [&](const Geo::Polygons& region, double depth) {
                for(const Geo::Polygon& polygon: region) {
                    auto gItem = new Gi::DataFill{Geo::Polygons{polygon}, this};
                    gItem->setColorPtr(&layer->colorNorm_);
                    gItem->setDepth(depth);
                    igNorm->push_back(gItem);
                }
            };
            if(layer->levels_.empty()) addFill(layer->groupedCurves_, layer->depth());
            for(const Layer::Level& level: layer->levels_) addFill(level.region, level.depth);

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

std::vector<GraphicObject> File::getDataForGC(std::span<Criteria> criterias, GCType gcType, bool test) const {

    std::vector<GraphicObject> retData;
    auto t = transform_.toQTransform(); // cached  QTransform
    for(auto&& criterion: criterias) {
        for(auto&& [name, layer]: layers()) {
            if(!layer->isVisible()) continue;
            for(const auto& go: layer->graphicObjects()) {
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
                        g.raw = drillDiameter /** go.scaleX()*/;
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
