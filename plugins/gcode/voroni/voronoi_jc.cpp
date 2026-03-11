/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2025                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2025                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "voronoi_jc.h"
#include "jc_voronoi.h"
#include "types.h"

inline size_t qHash(const cPoint& key, uint /*seed*/ = 0) { return qHash(QByteArray(reinterpret_cast<const char*>(&key), sizeof(cPoint))); }

namespace Voronoi {

inline size_t qHash(const VoronoiJc::Pair& tag, uint = 0) { return ::qHash(tag.first.x ^ tag.second.x) ^ ::qHash(tag.first.y ^ tag.second.y); }

void VoronoiJc::jcVoronoi() {
    const auto tolerance = gcp_.params[Tolerance].toDouble();

    std::vector<jcv_point> points;
    points.reserve(100000);
    CleanCurves(closedSrcCurves, tolerance * 0.1 * uScale);
    groupedCurves(GCode::Grouping::Copper);
    int32_t id = 0;
    auto condei = [&points, tolerance, &id](cPoint tmp, cPoint point) {// split long segments
        QLineF line{~tmp, ~point};
        if(line.length() > tolerance) {
            for(size_t i = 1, total = static_cast<int>(line.length() / tolerance); i < total; ++i) {
                line.setLength(i * tolerance);
                cPoint pt{~line.p2()};
                points.push_back({static_cast<jcv_real>(pt.x), static_cast<jcv_real>(pt.y), id});
            }
        }
    };

    for(const Curves& curves: groupedPss) {
        for(const Curve& path: curves) {
            cPoint tmp(path.front());
            for(const cPoint& point: path) {
                condei(tmp, point);
                points.push_back({static_cast<jcv_real>(point.x), static_cast<jcv_real>(point.y), id});
                tmp = point;
            }
            condei(tmp, path.front());
        }
        ++id;
    }

    for(const Curve& path: openSrcCurves) {
        cPoint tmp(path.front());
        for(const cPoint& point: path) {
            condei(tmp, point);
            points.push_back({static_cast<jcv_real>(point.x), static_cast<jcv_real>(point.y), id});
            tmp = point;
        }
        condei(tmp, path.front());
        ++id;
    }

    Clipper clipper;
    for(const Curves& curves: groupedPss)
        clipper.AddClip(curves);
    clipper.AddClip(openSrcCurves);
    const Rect r(/*GetBounds(groupedPss) +*/ GetBounds(openSrcCurves)); // FIXME
    std::map<int, Pairs> edges;
    Pairs frame;
    {
        const /*cPoint::Type*/ int32_t fo = gcp_.params[FrameOffset].toDouble() * uScale;
        jcv_rect bounding_box = {
            { static_cast<jcv_real>(r.left - fo),    static_cast<jcv_real>(r.top - fo)},
            {static_cast<jcv_real>(r.right + fo), static_cast<jcv_real>(r.bottom + fo)}
        };
        jcv_diagram diagram;
        jcv_diagragenerate_(points.size(), points.data(), &bounding_box, nullptr, &diagram);
        auto toPoint = [](const jcv_edge* edge, int num) -> const cPoint {
            return {static_cast</*cPoint::Type*/ int32_t>(edge->pos[num].x), static_cast</*cPoint::Type*/ int32_t>(edge->pos[num].y)};
        };
        const jcv_site* sites = jcv_diagraget_sites_(&diagram);
        for(int i = 0; i < diagram.numsites; i++) {
            jcv_graphedge* graph_edge = sites[i].edges;
            while(graph_edge) {
                const jcv_edge* edge = graph_edge->edge;
                const Pair pair{toPoint(edge, 0), toPoint(edge, 1), sites[i].p.id};
                if(edge->sites[0] == nullptr || edge->sites[1] == nullptr)
                    frame.insert(pair); // frame
                else if(edge->sites[0]->p.id != edge->sites[1]->p.id)
                    edges[edge->sites[0]->p.id ^ edge->sites[1]->p.id].insert(pair); // other
                graph_edge = graph_edge->next;
            }
        }
        jcv_diagrafree_(&diagram);
    }

    for(const auto& [key, edge]: edges)
        returnPs += toCurve(edge);
    mergeCurves(returnPs, 0.005 * uScale);
    returnPs += toCurve(frame);
    for(size_t i = 0; i < returnPs.size(); ++i) // remove verry short curves
        if(returnPs[i].size() < 4 && distTo(returnPs[i].front(), returnPs[i].back()) < tolerance * 0.5 * uScale)
            returnPs -= i--;
}

Curves VoronoiJc::toCurve(const Pairs& pairs) {
    msg = QObject::tr("Merge Segments");

    std::vector<Pair> pairsVec;
    pairsVec.reserve(pairs.size());
    for(auto&& pair: pairs)
        pairsVec.push_back(pair);

    r::sort(pairsVec, {}, [](const Pair& a) { return (a.first.y + a.second.y) / 2; });

    std::vector<OrdCurve> holder(pairsVec.size() * 2);
    QList<OrdCurve*> merge;
    OrdCurve* it = holder.data();
    for(auto&& [p1, p2, id]: pairsVec) {
        Q_UNUSED(id)
        OrdCurve* ordCurve1 = it++;
        OrdCurve* ordCurve2 = it++;
        ordCurve1->Pt = p1;
        ordCurve1->Next = ordCurve2;
        ordCurve1->Last = ordCurve2;
        ordCurve2->Pt = p2;
        ordCurve2->Prev = ordCurve1;
        merge.push_back(ordCurve1);
    }

    const int max = merge.size();
    for(int i = 0; i < merge.size(); ++i) {
        setMax(max);
        setCurrent(max - merge.size());
        throwIfCancel();
        for(int j = 0; j < merge.size(); ++j) {
            if(i == j)
                continue;
            if(merge[i]->Last->Pt == merge[j]->Pt) {
                merge[i]->push_back(merge[j]->Next);
                merge.removeAt(j--);
                continue;
            } else if(merge[i]->Pt == merge[j]->Last->Pt) {
                merge[j]->push_back(merge[i]->Next);
                merge.removeAt(i--);
                break;
            }
        }
    }

    Curves curves;
    curves.reserve(merge.size());
    for(auto&& path: merge)
        curves.emplace_back(path->toCurve());

    mergeCurves(curves, 0.005 * uScale);

    auto clean = [this, kAngle = 2.0](Curve& path) {
        for(size_t i = 1; i < path.size() - 2; ++i) {
            QLineF line{~path[i], ~path[i + 1]};
            if(line.length() < gcp_.params[Tolerance].toDouble()) {
                path[i] = ~line.center();
                path -= i + 1;
                --i;
            }
        }
        for(size_t i = 1; i < path.size() - 1; ++i) {
            const double a1 = angleTo(path[i - 1], path[i]);
            const double a2 = angleTo(path[i], path[i + 1]);
            if(abs(a1 - a2) < kAngle)
                path -= i--;
        }
    };
    r::for_each(curves, clean);

    return curves;
}

} // namespace Voronoi
