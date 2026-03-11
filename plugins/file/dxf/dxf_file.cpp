/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2025                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2025                                          *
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
#include "gi_datapath.h"
#include "gi_datasolid.h"
#include "utils.h"

#include <QDebug>
#include <QElapsedTimer>

namespace Dxf {

File::File()
    : AbstractFile() {
    itemsType_ = int(ItemsType::Normal);
    layerTypes_ = {
        {int(ItemsType::Normal), DxfObj::tr("Normal"), DxfObj::tr("Displays curves with pen width and fill.")   },
        {int(ItemsType::Curves),  DxfObj::tr("Curves"),  DxfObj::tr("Displays curves without pen width.")         },
        {int(ItemsType::Both),   DxfObj::tr("Both"),   DxfObj::tr("Displays curves without and with pen width.")},
    };
}

File::~File() {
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

Curvess& File::groupedCurves(File::Group group, bool fl) {
    if(groupedCurves_.empty()) {
        PolyTree polyTree;
        Clipper clipper;
        clipper.AddSubject(mergedCurves());
        Rect r(GetBounds(mergedCurves()));
        int k = /*uScale*/ 1;
        Curve outer = {
            cPoint(r.left - k, r.bottom + k),
            cPoint(r.right + k, r.bottom + k),
            cPoint(r.right + k, r.top - k),
            cPoint(r.left - k, r.top - k)};
        if(fl)
            ReverseCurve(outer);
        clipper.AddSubject({outer});
        clipper.Execute(ClipType::Union, FillRule::NonZero, polyTree);
        grouping(polyTree, group);
    }
    return groupedCurves_;
}

void File::grouping(PolyTree& node, File::Group group) {
    Curve path;
    Curves curves;
    switch(group) {
    case CutoffGroup:
        if(!node.IsHole()) {
            path = node.Polygon();
            curves.push_back(path);
            for(size_t i = 0; i < node.Count(); ++i) {
                path = node[i]->Polygon();
                curves.push_back(path);
            }
            groupedCurves_.push_back(curves);
        }
        for(size_t i = 0; i < node.Count(); ++i)
            grouping(*node[i], group);
        break;
    case CopperGroup:
        if(node.IsHole()) {
            path = node.Polygon();
            curves.push_back(path);
            for(size_t i = 0; i < node.Count(); ++i) {
                path = node[i]->Polygon();
                curves.push_back(path);
            }
            groupedCurves_.push_back(curves);
        }
        for(size_t i = 0; i < node.Count(); ++i)
            grouping(*node[i], group);
        break;
    }
}

void File::initFrom(AbstractFile* file) {
    AbstractFile::initFrom(file);
    static_cast<Node*>(node_)->file = this;
}

FileTree::Node* File::node() {
    return node_ ? node_ : node_ = new Node{this};
}

Layer* File::layer(const QString& name) {
    if(layers_.contains(name))
        return layers_[name];
    else
        return layers_[name] = new Layer{sections_.begin()->second, name};
    return nullptr;
}

uint32_t File::type() const { return DXF; }

void File::createGi() {
    Timer t{__FUNCTION__};

    for(auto& [name, layer]: layers_)
        for(auto& go: layer->graphicObjects_)
            go.file_ = this;

    Gi::Group* igNorm = itemGroups_.back();
    Gi::Group* igCurve = new Gi::Group;
    itemGroups_.push_back(igCurve);

    int i = 0;

    for(auto& [name, layer]: layers_) {
        if(layer->graphicObjects_.size()) {
            if(i++) {
                itemGroups_.push_back(igNorm = new Gi::Group);
                itemGroups_.push_back(igCurve = new Gi::Group);
            }

            Clipper clipper; // Clipper
            const bool empty{layer->groupedCurves_.empty()};
            for(auto& go: layer->graphicObjects_) {
                if(empty && go.fill.size())
                    clipper.AddSubject(go.fill);

                if(go.path.size() > 1) {
                    auto gItem = new Gi::DataCurve{go.path, this};
                    if(go.entity()) {
                        //                        gItem->setToolTip(QString("Line %1\n%2")
                        //                                              .arg(go.entity()->data[0].line())
                        //                                              .arg(go.entity()->name()));
                        gItem->setToolTip(go.entity()->name());
                    }
                    gItem->setPenColorPtr(&layer->colorCurve_);
                    igCurve->push_back(gItem);
                }
            }

            if(empty) {
                clipper.Execute(ClipType::Union, FillRule::NonZero, mergedCurves_);
                layer->groupedCurves_ = std::move(groupedCurves());
                for(auto& curves: layer->groupedCurves_)
                    CleanCurves(curves, uScale * 0.0005);
                mergedCurves_.clear();
            }

            for(Curves& curves: layer->groupedCurves_) {
                auto gItem = new Gi::DataFill{curves, this};
                gItem->setColorPtr(&layer->colorNorm_);
                igNorm->push_back(gItem);
            }

            igNorm->shrink_to_fit();
            igCurve->shrink_to_fit();
            layer->itemGroupNorm = igNorm;
            layer->itemGroupCurve = igCurve;

            if(layer->itemsType_ == ItemsType::Null) {
                layer->setItemsType(ItemsType::Both);
                layer->setVisible(true);
            } else
                layer->setVisible(visible_);
        }
    }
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

std::vector<GraphicObject> File::getDataForGC(std::span<Criteria> criterias, GCType gcType, bool test) const {

    std::vector<GraphicObject> retData;
    auto t = transform_.toQTransform(); // cached  QTransform
    for(auto&& criterion: criterias) {
        for(auto&& [name, layer]: layers())
            for(const auto& go: layer->graphicObjects()) {
                auto transformedGo = go * t; // return copy
                if(criterion.test(transformedGo)) {
                    auto& g = retData.emplace_back(transformedGo);
                    if(test)
                        return retData;

                    switch(gcType) {
                    case GCType::Drill: {
                        double drillDiameter{};
                        auto rect = CL2::GetBounds(g.fill);
                        //                        auto& ap = *apertures_.at(go.state.aperture());

                        //                        auto name {ap.name()};
                        //                        if (ap.withHole())
                        //                            drillDiameter = ap.drillDiameter();
                        //                        else
                        //                            drillDiameter = ap.minSize();
                        drillDiameter = std::min(rect.bottom - rect.top, rect.right - rect.left) * dScale;
                        //                        name += QObject::tr(", drill Ø%1mm").arg(drillDiameter);
                        g.raw = drillDiameter /** go.scaleX()*/;
                        g.name = /*"С Ø" +*/ QString::number(drillDiameter);
                    } break;
                    default:
                        break;
                    }
                }
            }
    }

    return retData;

    // std::any Plugin::getDataForGC(AbstractFile* file, GCode::Plugin* plugin, std::any param) {
    //     if (plugin->type() == ::GCode::Drill) {
    //         DrillPlugin::Preview retData;
    //         auto const dxfFile = static_cast<File*>(file);
    //         QTransform t {dxfFile->transform()};
    //         for (int ctr {}; auto&& [name, layer] : dxfFile->layers()) {
    //             for (auto&& go : layer->graphicObjects())
    //                 if (auto circle = (const Circle*)go.entity(); go.entity()->type() == Entity::CIRCLE)
    //                     retData[{ctr, circle->radius * 2, false, name + ": CIRCLE"}].posOrCurve.emplace_back(t.map(circle->centerPoint));
    //             ctr++;
    //         }
    //         return retData;
    //     }
    //     return {};
    // }
}

void File::write(QDataStream& stream) const {
    stream << header_;
    {
        stream << int(layers_.size());
        for(auto& [name, layer]: layers_) {
            stream << name;
            stream << *layer;
        }
    }
    stream << itemsType_;
    if(!layersVisible_.size() && visible_) {
        for(const auto& [name, layer]: layers_)
            if(!layer->isEmpty())
                layersVisible_[name] = layer->isVisible();
    }
    stream << layersVisible_;
    stream << entities_;
}

void File::read(QDataStream& stream) {
    stream >> header_;
    {
        int size;
        stream >> size;
        while(size--) {
            QString name;
            Layer* layer = new Layer{this};
            stream >> name;
            stream >> *layer;
            layers_[name] = layer;
        }
    }
    stream >> itemsType_;
    stream >> layersVisible_;
    stream >> entities_;
}

Curves File::merge() const { return mergedCurves_; }

} // namespace Dxf
