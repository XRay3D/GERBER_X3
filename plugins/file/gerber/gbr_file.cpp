/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  March 25, 2023                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2023                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "gbr_file.h"
#include "abstract_fileplugin.h"
#include "gbr_node.h"
#include "gbrcomp_item.h"
#include "gbrcomp_onent.h"
#include "gi_datapath.h"
#include "gi_datasolid.h"
#include "gi_dbg.h"
#include <algorithm>
#include <cassert>
#include <forward_list>
#include <utility>

namespace Gerber {

QDebug operator<<(QDebug debug, const State& state) {
    QDebugStateSaver saver(debug);
    debug.nospace() << "State("
                    << "D0" << state.dCode() << ", "
                    << "G0" << state.gCode() << ", "
                    << u"Positive|Negative"_s.split(u'|').at(state.imgPolarity()) << ", "
                    << u"Linear|ClockwiseCircular|CounterClockwiseCircular"_s.split(u'|').at(state.interpolation() - 1) << ", "
                    << u"Aperture|Line|Region"_s.split(u'|').at(state.type()) << ", "
                    << u"Undef|Single|Multi"_s.split(u'|').at(state.quadrant()) << ", "
                    << u"Off|On"_s.split(u'|').at(state.region()) << ", "
                    << u"NoMirroring|X_Mirroring|Y_Mirroring|XY_Mirroring"_s.split(u'|').at(state.mirroring()) << ", "
                    << u"aperture"_s << state.aperture() << ", "
                    << state.curPos() << ", "
                    << u"scaling"_s << state.scaling() << ", "
                    << u"rotating"_s << state.rotating() << ", "
                    << ')';
    return debug;
}

File::File()
    : AbstractFile() {
    itemGroups_.append_range(std::array{new Gi::Group, new Gi::Group});
    layerTypes_ = {
        {Normal,     GbrObj::tr("Normal"),          GbrObj::tr("Normal view")                                                                },
        {ApCurves,   GbrObj::tr("Aperture curves"), GbrObj::tr("Displays only aperture curves of copper\nwithout width and without contacts")},
        {Components, GbrObj::tr("Components"),      GbrObj::tr("Show components")                                                            }
    };
}

File::~File() { }

const ApertureMap* File::apertures() const { return &apertures_; }

std::vector<GraphicObject> File::getDataForGC(std::span<Criteria> criterias, GCType gcType, bool test) const {
    std::vector<GraphicObject> retData;
    auto t = transform_.toQTransform(); // cached  QTransform
    for(auto&& criterion: criterias) {
        for(const GrObject& go: graphicObjects_) {
            auto transformedGo = go * t; // return copy
            if(criterion.test(transformedGo)) {
                auto& g = retData.emplace_back(transformedGo);
                if(test)
                    return retData;

                switch(gcType) {
                case GCType::Drill: {
                    double drillDiameter{};
                    auto& ap = *apertures_.at(go.state.aperture());

                    auto name{ap.name()};
                    if(ap.withHole())
                        drillDiameter = ap.drillDiameter();
                    else
                        drillDiameter = ap.minSize();
                    drillDiameter *= std::min(transform_.scale.x(), transform_.scale.y());
                    name += QObject::tr(", drill Ø%1mm").arg(drillDiameter);
                    g.raw = drillDiameter;
                } break;
                default:
                    break;
                }
            }
        }
    }

    return retData;
}

Curves File::merge() const {
    Timer t;
    // mergedCurves_.m_curves.resize(1);
    // return mergedCurves_;

    mergedCurves_.m_curves.clear();
    size_t i = 0;
    // emit App::filePlugin(type())->fileProgress(shortName(), graphicObjects_.size(), 0); FIXME
    while(i < graphicObjects_.size()) {
        // mergedCurves_.Reorder();
        const auto exp = graphicObjects_[i].state.imgPolarity();
        // Curves curves;
        CArea areaClip;
        do {
            // curves.append_range(graphicObjects_[i++].fill);
            areaClip.Union(CArea::UniteCurves(const_cast<GrObject&>(graphicObjects_[i++]).fill.m_curves));
            // for(auto&& curve: graphicObjects_[i++].fill) areaClip.append(curve);
        } while(i < graphicObjects_.size() && exp == graphicObjects_[i].state.imgPolarity());
        // mergedCurves_.Reorder();
        if(graphicObjects_.at(i - 1).state.imgPolarity() == Positive) {
            // mergedCurves_.Union(CArea::UniteCurves(curves));
            mergedCurves_.Union(areaClip);
        } else {
            // mergedCurves_.Subtract(CArea::UniteCurves(curves));
            mergedCurves_.Subtract(areaClip);
        }
        // emit App::filePlugin(type())->fileProgress(shortName(), 0, i); FIXME
        // mergedCurves_ = area.m_curves;
    }
    // new Gi::Debug{mergedCurves_.m_curves.front()};
    // mergedCurves_.m_curves.resize(1);
    return mergedCurves_;
}

const QList<Comp::Component>& File::components() const { return components_; }

#if 0 // FIXME??
void File::grouping(PolyTree& node, Curvess* pathss) {

    Curve curve;
    Curves curves;
    switch(group_) {
    case CutoffGroup:
        if(!node.IsHole()) {
            curve = node.Polygon();
            curves.push_back(curve);
            for(size_t i = 0; i < node.Count(); ++i) {
                curve = node[i]->Polygon();
                curves.push_back(curve);
            }
            pathss->push_back(curves);
        }
        for(size_t i = 0; i < node.Count(); ++i)
            grouping(*node[i], pathss);

        break;
    case CopperGroup:
        if(node.IsHole()) {
            curve = node.Polygon();
            curves.push_back(curve);
            for(size_t i = 0; i < node.Count(); ++i) {
                curve = node[i]->Polygon();
                curves.push_back(curve);
            }
            pathss->push_back(curves);
        }
        for(size_t i = 0; i < node.Count(); ++i)
            grouping(*node[i], pathss);

        break;
    }
}
#endif

Curvess& File::groupedCurves(/*File::Group group, bool fl*/) {
#if 0 // FIXME

    if(groupedCurves_.empty()) {
        PolyTree polyTree;
        Clipper clipper;
        clipper.AddSubject(mergedCurves());
        auto r{GetBounds(mergedCurves())};
        int k = uScale;
        Curve outer = {
            Point(r.left - k, r.bottom + k),
            Point(r.right + k, r.bottom + k),
            Point(r.right + k, r.top - k),
            Point(r.left - k, r.top - k)};
        if(fl)
            ReverseCurve(outer);
        clipper.AddSubject({outer});
        clipper.Execute(ClipType::Union, FillRule::NonZero, polyTree);
        group_ = group;
        grouping(polyTree, &groupedCurves_);
    }
#else
    if(groupedCurves_.empty()) {
        mergedCurves();
        Timer t;
        CArea::UniteCurves(mergedCurves_.m_curves).Split(groupedCurves_);
    }

#endif

    return groupedCurves_;
}

bool File::flashedApertures() const {
    for(const auto& [_, aperture]: apertures_)
        if(aperture->flashed())
            return true;
    return false;
}

void File::setColor(const QColor& color) {
    color_ = color;
    itemGroups_[Normal]->setBrushColor(color_);
    itemGroups_[ApCurves]->setPen(QPen(color_, 0.0));
}

std::vector<const ::GraphicObject*> File::graphicObjects() const {
    std::vector<const ::GraphicObject*> go(graphicObjects_.size());
    size_t i = 0;
    for(auto& refGo: graphicObjects_)
        go[i++] = &refGo;
    return go;
}

void File::initFrom(AbstractFile* file_) {
    AbstractFile::initFrom(file_);
    static_cast<Node*>(node_)->file = this;
}

FileTree::Node* File::node() {
    return node_ ? node_ : node_ = new Node{this};
}

QIcon File::icon() const {
    switch(itemsType_) {
    case File::ApCurves:
        return decoration(color_, u'A');
    case File::Components:
        return decoration(color_, u'C');
    default:
        return decoration(color_);
    }
}

void File::setItemType(int type) {
    if(itemsType_ == type)
        return;

    itemsType_ = type;

    itemGroups_[Normal]->setVisible(false);
    itemGroups_[ApCurves]->setVisible(false);
    itemGroups_[Components]->setVisible(false);

    itemGroups_[itemsType_]->setVisible(true /*visible_*/);
}

int File::itemsType() const { return itemsType_; }

void File::write(QDataStream& stream) const {
    ::Block{stream}.write(
        graphicObjects_,
        apertures_,
        format_,
        rawIndex,
        itemsType_,
        components_);
}

void File::read(QDataStream& stream) {
    crutch = this; // NOTE
    ::Block{stream}.read(
        graphicObjects_,
        apertures_,
        format_,
        rawIndex,
        itemsType_,
        components_);

    for(GrObject& go: graphicObjects_) {
        go.gFile = this;
        go.state.file_ = this;
    }
}

void File::createGi() {
    if constexpr(1) { // fill copper
        for(auto& curves: groupedCurves()) {
            Gi::Item* item = new Gi::DataFill{curves, this};
            itemGroups_[Normal]->push_back(item);
        }
        itemGroups_[Normal]->shrink_to_fit();
    }
    if constexpr(1) { // add components
        for(const Comp::Component& component: std::as_const(components_))
            if(!component.referencePoint().isNull())
                itemGroups_[Components]->push_back(new Comp::Item{component, this});
        itemGroups_[Components]->shrink_to_fit();
    }
    if constexpr(1) { // add aperture curves
        auto contains = [&](const CCurve& curve) -> bool {
#if 0 // FIXME
            constexpr double k = 0.001 * uScale;
            for(const auto& chCurve: checkList) { // find copy
                size_t counter = 0;
                if(chCurve.m_vertices.size() == curve.m_vertices.size()) {
                    for(const auto& p1: chCurve.m_vertices) {
                        for(const auto& p2: curve.m_vertices) {
                            if((abs(p1.X - p2.X) < k) && (abs(p1.Y - p2.Y) < k)) {
                                ++counter;
                                break;
                            }
                        }
                    }
                }
                if(counter == curve.m_vertices.size())
                    return true;
            }
#endif
            return false;
        };

        for(const GrObject& go: graphicObjects_) {
            if(!go.curve.m_vertices.empty()) {
#if 0 // FIXME
                if(Settings::simplifyRegions() && go.curve.front() == go.curve.back()) {
                    Curves curves;
                    SimplifyPolygon(go.curve, curves);
                    for(Curve& curve: curves) {
                        curve.push_back(curve.front());
                        if(!Settings::skipDuplicates()) {
                            checkList.push_front(curve);
                            itemGroups_[ApCurves]->push_back(new Gi::DataCurve{checkList.front(), this});
                        } else if(!contains(curve)) {
                            checkList.push_front(curve);
                            itemGroups_[ApCurves]->push_back(new Gi::DataCurve{checkList.front(), this});
                        }
                    }
                } else
#endif
                if(!Settings::skipDuplicates()) {
                    itemGroups_[ApCurves]->push_back(new Gi::DataCurve{go.curve, this});
                } else if(!contains(go.curve)) {
                    itemGroups_[ApCurves]->push_back(new Gi::DataCurve{go.curve, this});
                    checkList.push_front(go.curve);
                }
            }
        }
        itemGroups_[ApCurves]->shrink_to_fit();
    }

    bool zeroLine{};
    for(auto& [dCode, ap]: apertures_)
        if(zeroLine = (qFuzzyIsNull(ap->minSize()) && ap->used()); zeroLine)
            break;

    if(itemsType_ == NullType) {
        if /**/ (itemGroups_[Components]->size())
            itemsType_ = Components;
        else if(itemGroups_[Normal]->size()) // && !zeroLine)
            itemsType_ = Normal;
        else
            itemsType_ = ApCurves;
    }

    setColor(color_);

    layerTypes_[Normal].id = itemGroups_[Normal]->size() ? Normal : NullType;
    layerTypes_[ApCurves].id = itemGroups_[ApCurves]->size() ? ApCurves : NullType;
    layerTypes_[Components].id = itemGroups_[Components]->size() ? Components : NullType;

    itemGroups_[ApCurves]->setVisible(false);
    itemGroups_[Components]->setVisible(false);
    itemGroups_[Normal]->setVisible(false);

    itemGroups_[itemsType_]->setVisible(visible_);
}

} // namespace Gerber
