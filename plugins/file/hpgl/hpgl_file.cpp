/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  01 February 2020                                                *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2023                                          *
 * License:                                                                     *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "hpgl_file.h"

// #include "section/dxf_classes.h"
// #include "section/dxf_objects.h"
// #include "section/dxf_thumbnailimage.h"
// #include "gc_creator.h" //////////////////////

#include "gi_datapath.h"
#include "gi_datasolid.h"
#include "gi_gcpath.h"
#include "hpgl_node.h"
#include "settings.h"

#include <QDebug>
#include <QElapsedTimer>

namespace Hpgl {

File::File()
    : AbstractFile() {
    m_itemsType = int(ItemsType::Normal);
    m_layerTypes = {
        {int(ItemsType::Normal), DxfObj::tr("Normal"), DxfObj::tr("Displays curves with pen width and fill.")},
        { int(ItemsType::Curves),  DxfObj::tr("Curves"),       DxfObj::tr("Displays curves without pen width.")},
    };
}

File::~File() {
}

void File::setItemType(int type) {
    m_itemsType = type;
}

int File::itemsType() const { return m_itemsType; }

Curvess& File::groupedCurves(File::Group group, bool fl) {
    if(m_groupedCurves.empty()) {
        PolyTree polyTree;
        Clipper clipper;
        clipper.AddCurves(mergedCurves(), ptSubject, true);
        IntRect r(clipper.GetBounds());
        int k = /*uScale*/ 1;
        Curve outer = {
            IntPoint(r.left - k, r.bottom + k),
            IntPoint(r.right + k, r.bottom + k),
            IntPoint(r.right + k, r.top - k),
            IntPoint(r.left - k, r.top - k)};
        if(fl)
            ReverseCurve(outer);
        clipper.AddCurve(outer, ptSubject, true);
        clipper.Execute(ctUnion, polyTree, pftNonZero);
        grouping(polyTree.GetFirst(), &m_groupedCurves, group);
    }
    return m_groupedCurves;
}

void File::grouping(PolyNode* node, Curvess* pathss, File::Group group) {
    Curve path;
    Curves curves;
    switch(group) {
    case CutoffGroup:
        if(!node->IsHole()) {
            path = node->Contour;
            curves.push_back(path);
            for(size_t i = 0; i < node->ChildCount(); ++i) {
                path = node->Childs[i]->Contour;
                curves.push_back(path);
            }
            pathss->push_back(curves);
        }
        for(size_t i = 0; i < node->ChildCount(); ++i)
            grouping(node->Childs[i], pathss, group);
        break;
    case CopperGroup:
        if(node->IsHole()) {
            path = node->Contour;
            curves.push_back(path);
            for(size_t i = 0; i < node->ChildCount(); ++i) {
                path = node->Childs[i]->Contour;
                curves.push_back(path);
            }
            pathss->push_back(curves);
        }
        for(size_t i = 0; i < node->ChildCount(); ++i)
            grouping(node->Childs[i], pathss, group);
        break;
    }
}

void File::initFrom(AbstractFile* file) {
    //    AbstractFile::initFrom(file);
    //    static_cast<Node*>(m_node)->file = this;
}

FileTree::Node* File::node() {
    return m_node ? m_node : m_node = new Node(this, &m_id);
}

FileType File::type() const { return FileType::Hpgl; }

void File::createGi() {
    //    ItemGroup* igNorm = itemGroups_.back();
    //    ItemGroup* igCurve = new ItemGroup;
    //    itemGroups_.push_back(igCurve);

    //    int i = 0;

    //    for (auto& [name, layer] : m_layers) {
    //        if (layer->m_graphicObjects.size()) {
    //            if (i++) {
    //                itemGroups_.push_back(igNorm = new ItemGroup);
    //                itemGroups_.push_back(igCurve = new ItemGroup);
    //            }

    //            Clipper clipper; // Clipper

    //            for (auto& go : layer->m_graphicObjects) {
    //                if (layer->m_groupedCurves.empty() && go.curves().size())
    //                    clipper.AddCurves(go.curves(), ptSubject, true); // Clipper

    //                if (go.path().size() > 1) {
    //                    auto gItem = new Gi::DataCurve(go.path(), this);
    //                    if (go.entity()) {
    //                        gItem->setToolTip(QString("Line %1\n%2")
    //                                              .arg(go.entity()->data[0].line())
    //                                              .arg(go.entity()->name()));
    //                    }
    //                    gItem->setPenColorPtr(&layer->m_colorCurve);
    //                    igCurve->push_back(gItem);
    //                }
    //            }

    //            if (layer->m_groupedCurves.empty()) {
    //                clipper.Execute(ctUnion, m_mergedCurves, pftNonZero); // Clipper
    //                //                dbgCurves(m_mergedCurves, "m_mergedCurves", true);
    //                layer->m_groupedCurves = std::move(groupedCurves());
    //                for (auto& curves : layer->m_groupedCurves)
    //                    CleanPolygons(curves, uScale * 0.0005);
    //                m_mergedCurves.clear();
    //            }

    //            for (Curves& curves : layer->m_groupedCurves) {
    //                auto gItem = new Gi::DataSolid(curves, this);
    //                gItem->setColorPtr(&layer->m_colorNorm);
    //                igNorm->push_back(gItem);
    //            }

    //            igNorm->shrink_to_fit();
    //            igCurve->shrink_to_fit();
    //            layer->itemGroupNorm = igNorm;
    //            layer->itemGroupCurve = igCurve;

    //            if (layer->m_itemsType == ItemsType::Null) {
    //                layer->setItemsType(ItemsType::Normal);
    //                layer->setVisible(true);
    //            } else
    //                layer->setVisible(m_visible);
    //        }
    //    }
}

bool File::isVisible() const { return m_visible; }

void File::setVisible(bool visible) {
    if(visible == m_visible)
        return;
    m_visible = visible;
    //    if (m_visible) {
    //        for (const auto& [name, vis] : m_layersVisible) {
    //            m_layers[name]->setVisible(vis);
    //        }
    //    } else {
    //        m_layersVisible.clear();
    //        for (const auto& [name, layer] : m_layers) {
    //            if (!layer->isEmpty()) {
    //                m_layersVisible[name] = layer->isVisible();
    //                m_layers[name]->setVisible(false);
    //            }
    //        }
    //    }
}

void File::write(QDataStream& stream) const {
    //    stream << m_header;
    //    {
    //        stream << int(m_layers.size());
    //        for (auto& [name, layer] : m_layers) {
    //            stream << name;
    //            stream << *layer;
    //        }
    //    }
    //    stream << m_itemsType;
    //    if (!m_layersVisible.size() && m_visible) {
    //        for (const auto& [name, layer] : m_layers) {
    //            if (!layer->isEmpty()) {
    //                m_layersVisible[name] = layer->isVisible();
    //            }
    //        }
    //    }
    //    stream << m_layersVisible;
}

void File::read(QDataStream& stream) {
    //    stream >> m_header;
    //    {
    //        int size;
    //        stream >> size;
    //        while (size--) {
    //            QString name;
    //            Layer* layer = new Layer(this);
    //            stream >> name;
    //            stream >> *layer;
    //            m_layers[name] = layer;
    //        }
    //    }
    //    stream >> m_itemsType;
    //    stream >> m_layersVisible;
}

Curves File::merge() const { return m_mergedCurves; }
} // namespace Hpgl
