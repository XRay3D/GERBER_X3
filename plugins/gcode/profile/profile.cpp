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
#include "profile.h"
#include "app.h"
#include "gc_gi_bridge.h"
#include "gi_gcpath.h"
#include "gi_point.h"
#include "graphicsview.h"
#include "project.h"
#include "utils.h"

#undef emit
#include <execution>
#define emit

namespace Profile {
#if 0 // FIXME

void Creator::create() {
    // WARNING App::fileTreeView().closeFiles();
    createProfile(gcp_.tools.front(), gcp_.params[GCode::Params::Depth].toDouble());
}

void Creator::createProfile(const Tool& tool, const double depth) {
    do {

        toolDiameter = tool.getDiameter(depth);

        const double dOffset = ((gcp_.side() == GCode::Outer) ? +toolDiameter : -toolDiameter) /** 0.5*/ * uScale;

        if(gcp_.side() == GCode::On) {
            if(gcp_.params[TrimmingOpenCurves].toBool())
                trimmingOpenCurves(openSrcCurves);
            returnPs = std::move(closedSrcCurves);
        } else {
            if(closedSrcCurves.size()) {
                // ClipperOffset offset;
                // for(Curves& curves: groupedCurves(GCode::Grouping::Copper))
                //     offset.AddCurves(curves, JT::Round, ET::Polygon);
                // returnPs = offset.Execute(dOffset);
                auto it = v::join(groupedCurves(GCode::Grouping::Copper));
                returnPs = Inflate(Curves{it.begin(), it.end()}, dOffset, JT::Round, ET::Polygon);
            }
            if(openSrcCurves.size()) {
                // ClipperOffset offset;
                // offset.AddCurves(openSrcCurves, JT::Round, ET::Round);
                // openSrcCurves = offset.Execute(dOffset);
                openSrcCurves = Inflate(openSrcCurves, dOffset, JT::Round, ET::Round);
                if(!openSrcCurves.empty())
                    returnPs += openSrcCurves;
            }
        }

        if(returnPs.empty() && openSrcCurves.empty())
            break;

        reorder();

        if(gcp_.side() == GCode::On && openSrcCurves.size()) {
            returnPss.reserve(returnPss.size() + openSrcCurves.size());
            mergeCurves(openSrcCurves);
            sortBeginEnd(openSrcCurves, ~(App::home().pos() + App::zero().pos()));
            for(auto&& curve: openSrcCurves)
                returnPss.push_back({std::move(curve)});
        }

        makeBridges();

        if(gcp_.params.contains(TrimmingCorners) && gcp_.params[TrimmingCorners].toInt())
            cornerTrimming();

        if(returnPss.empty())
            break;

        file_ = new File{std::move(gcp_), std::move(returnPss)};
        file_->setFileName(tool.nameEnc());
        emit fileReady(file_);
        return;
    } while(0);
    emit fileReady(nullptr);
}

void Creator::trimmingOpenCurves(Curves& curves) {
    const double dOffset = toolDiameter * uScale * 0.5;
    for(size_t i = 0; i < curves.size(); ++i) {
        auto& p = curves[i];
        if(p.size() == 2) {
            double l = distTo(p.front(), p.back());
            if(l <= toolDiameter * uScale) {
                curves -= i--;
                continue;
            }
            QLineF b{~p.front(), ~p.back()};
            QLineF e{~p.back(), ~p.front()};
            b.setLength(b.length() - toolDiameter * 0.5);
            e.setLength(e.length() - toolDiameter * 0.5);
            p = Curve{~b.p2(), ~e.p2()};
        } else if(double l = Perimeter(p); l <= toolDiameter * uScale) {
            curves -= i--;
            continue;
        } else {
            Curves ps;
            {
                // ClipperOffset offset;
                // offset.AddCurve();
                // ps = offset.Execute(dOffset + 100);
                ps = Inflate({p}, dOffset + 100, JT::Miter, ET::Butt);

                // offset.Clear();
                // offset.AddCurve(ps.front(), JT::Miter, ET::Polygon);
                // ps = offset.Execute(-dOffset);
                ps = Inflate({ps.front()}, -dOffset, JT::Miter, ET::Polygon);
                if(ps.empty()) {
                    curves -= i--;
                    continue;
                }
            }
            {
                Clipper clipper;
                clipper.AddOpenSubject({p});
                clipper.AddClip(ps);
                clipper.Execute(ClipType::Intersection, FillRule::Positive, ps, ps); // FIXME open curves ???
                p = ps.front();
            }
        }
    }
}

void Creator::cornerTrimming() {
    Timer_mS t{};
    const double trimDepth = (toolDiameter - toolDiameter * sqrt1_2) * sqrt1_2;
    const double sqareSide = toolDiameter * sqrt1_2 * 0.5;
    const double testAngle = gcp_.convent() ? 90.0 : 270.0;
    const double trimAngle = gcp_.convent() ? -45.0 : +45;

#if _ITERATOR_DEBUG_LEVEL == /*0*/ 100 // FIXME
    auto insert = [=](auto& curve, auto cornerPrev, auto&& corner, auto cornerNext) {
        QLineF l1{~*cornerPrev, ~*corner};
        QLineF l2{~*corner, ~*cornerNext};
        if(abs(l1.angleTo(l2) - testAngle) < 1.e-3                     // Angle is 90
            && sqareSide <= l1.length() && sqareSide <= l2.length()) {// Dog bone fit in
            l2.setAngle(l1.angle() + trimAngle), l2.setLength(trimDepth);
            auto it = std::find(curve.begin(), curve.end(), *corner);
            curve.insert(it, {l2.p1(), l2.p2()});
            std::advance(corner, 2);
        }
    };

    auto curves = v::join(returnPss);

    std::for_each(std::execution::par_unseq, std::begin(curves), std::end(curves), [insert](Curve& curve) {
        curve.reserve(curve.size() * 3);
        for(auto corner = std::next(curve.begin()); corner < std::prev(curve.end()); ++corner)
            insert(curve, std::prev(corner), corner, std::next(corner));
        if(curve.front() == curve.back()) // for trimming between the beginning and the end of the curve
            insert(curve, std::prev(curve.end(), 2), std::prev(curve.end()), std::next(curve.begin()));
        curve.shrink_to_fit();
    });
#else
    auto insert = [=](Curve& curve, auto cornerPrev, auto&& corner, auto cornerNext) {
        QLineF l1{~*cornerPrev, ~*corner};
        QLineF l2{~*corner, ~*cornerNext};
        if(abs(l1.angleTo(l2) - testAngle) < 1.e-3                     // Angle is 90
            && sqareSide <= l1.length() && sqareSide <= l2.length()) {// Dog bone fit in
            l2.setAngle(l1.angle() + trimAngle), l2.setLength(trimDepth);
            auto tmp = {~l2.p1(), ~l2.p2()};
            auto it = curve.begin() + std::distance(curve.data(), corner);
            curve.insert(it, tmp.begin(), tmp.end());
            std::advance(corner, 2);
        }
    };

    auto curves = v::join(returnPss);

    std::for_each(std::execution::par_unseq, std::begin(curves), std::end(curves), [insert](Curve& curve) {
        curve.reserve(curve.size() * 3);
        for(Point* corner = std::next(curve.data()); corner < std::prev(curve.data() + curve.size()); ++corner)
            insert(curve, std::prev(corner), corner, std::next(corner));
        if(curve.front() == curve.back()) // for trimming between the beginning and the end of the curve
            insert(curve, &curve.back() - 1, &curve.back(), &curve.front() + 1);
        curve.shrink_to_fit();
    });
#endif
}

void Creator::makeBridges() {
    auto bridgeItems{App::grView().items<Gi::Bridge>(Gi::Type::Bridge)};
    if(bridgeItems.empty())
        return;

    std::for_each(std::execution::par_unseq, returnPss.begin(), returnPss.end(), [&bridgeItems, this](Curves& rCurves) -> void {
        // find Bridges
        auto biStack = bridgeItems | rviews::filter([&rCurves](Gi::Bridge* bi) { return bi->test(rCurves.front()); });
        if(ranges::empty(biStack)) return;
        auto isPositive1 = CL2::IsPositive(rCurves.front());

        // create frame
        Curves frame = Inflate(rCurves, toolDiameter * uScale * 0.1, JT::Miter, ET::Butt, uScale);
        Curves clip;
        for(Gi::Bridge* bip: biStack)
            clip += bip->curves();

        frame = CL2::Intersect(frame, clip, FR::Positive);

        // cut toolCurve
        Clipper clipper;
        clipper.AddOpenSubject(rCurves);
        clipper.AddClip(frame);
        PolyTree polytree;
        clipper.Execute(CT::Difference, FR::Positive, frame, rCurves);

        if(rCurves.empty())
            return;

        mergeCurves(rCurves);
        sortBeginEnd(rCurves, ~(App::home().pos() + App::zero().pos()));

        auto IsPositive = [](Curves curves) {
            for(auto&& curve: curves | v::drop(1))
                curves.front() += std::move(curve); // NOTE  move?
            return CL2::IsPositive(curves.front());
        };

        if(isPositive1 ^ IsPositive(rCurves)) // Вернуть исходное направление пути
            ReverseCurves(rCurves), ranges::reverse(rCurves);
    });

    std::erase_if(returnPss, [](auto&& curves) { return curves.empty(); });
}

void Creator::reorder() {
    //    returnPss = {returnPs};
    //    return;
    PolyTree polyTree;
    {
        Clipper clipper;
        clipper.AddSubject(returnPs);
        Rect r(GetBounds(returnPs));
        int k = uScale;
        Curve outer = {
            { r.left - k, r.bottom + k},
            {r.right + k, r.bottom + k},
            {r.right + k,    r.top - k},
            { r.left - k,    r.top - k}
        };
        clipper.AddSubject({outer});
        clipper.Execute(ClipType::Union, FillRule::EvenOdd, polyTree);
        returnPs.clear();
    }

    polyTreeToCurves(polyTree, returnPs);

    std::reverse(returnPs.begin(), returnPs.end());

    if((gcp_.side() == GCode::Inner) ^ gcp_.convent())
        ReverseCurves(returnPs);

    returnPss.reserve(returnPs.size());

    for(auto&& curve: returnPs) {
        curve.push_back(curve.front());
        returnPss.push_back({curve});
    }
}

void Creator::reduceDistance(Point& from, Curve& to) {
    double d = std::numeric_limits<double>::max();
    int ctr2 = 0, idx = 0;
    for(auto pt2: to) {
        if(auto tmp = distToSq(from, pt2); d > tmp) {
            d = tmp;
            idx = ctr2;
        }
        ++ctr2;
    }
    std::rotate(to.begin(), to.begin() + idx, to.end());
    from = to.back();
}

void Creator::polyTreeToCurves(PolyTree& polytree, Curves& rpaths) {
    rpaths.clear();

    //    auto Total = [i = 0](this auto&& total, PolyTree& polytree) mutable {
    //        return i;
    //    };
    //    rpaths.reserve(Total(polytree));

    std::function<void(PolyTree&, Creator::NodeType)> addPolyNodeToCurves;

    if(!settings.sort) {// Grouping by nesting

        markPolyTreeDByNesting(polytree);

        std::map<int, Curves> pathsMap;
        addPolyNodeToCurves = [&addPolyNodeToCurves, &pathsMap, this](PolyTree& polynode, Creator::NodeType nodetype) {
            bool match = true;
            if(nodetype == ntClosed)
                match = true; // NOTE ! polynode.IsOpen();
            else if(nodetype == ntOpen)
                return;

            if(!polynode.Polygon().empty() && match)
                pathsMap[nesting[&polynode]].emplace_back(std::move(polynode.Polygon()));

            for(auto&& node: polynode)
                addPolyNodeToCurves(*node, nodetype);
        };
        addPolyNodeToCurves(polytree, ntClosed /*ntAny*/);

        pathsMap.extract(pathsMap.begin());

        for(auto& [nest, curves]: pathsMap) {
            qDebug() << "nest" << nest << curves.size();
            if(curves.size() > 1)
                sortB(curves, ~(App::home().pos() + App::zero().pos()));
            rpaths += std::move(curves); // NOTE move?
        }
    } else {// Grouping by nesting depth
        sortPolyTreeByNesting(polytree);
        Point from = ~App::settings().mkrZeroOffset();
        std::function<void(PolyTree&, Creator::NodeType)> addPolyNodeToCurves =
            [&addPolyNodeToCurves, &rpaths, &from, this](PolyTree& polynode, Creator::NodeType nodetype) {
                bool match = true;
                if(nodetype == ntClosed)
                    match = true; // NOTE ! polynode.IsOpen();
                else if(nodetype == ntOpen)
                    return;

                if(!polynode.Polygon().empty() && match && nesting[std::addressof(polynode)] > 2) {
                    auto curve{polynode.Polygon()};
                    reduceDistance(from, curve);
                    rpaths.emplace_back(std::move(curve));
                }

                //                std::map<int, std::vector<PolyTree*>, std::greater<>> map;
                //                for (auto node : polynode.Childs)
                //                    map[node->Nesting].emplace_back(node);
                //                size_t i = polynode.Count();
                //                for (auto& [nest, nodes] : map) {
                //                    for (auto node : nodes)
                //                        polynode.Childs[--i] = node;
                //                }
                for(auto&& node: rwPolyTree(polynode))
                    addPolyNodeToCurves(*node, nodetype);
            };

        addPolyNodeToCurves(polytree, ntClosed /*ntAny*/);
    }
}
////////////////////////////////////////////////////////

File::File()
    : GCode::File() {}

File::File(GCode::Params&& gcp, Curvess&& toolCurvess)
    : GCode::File(std::move(gcp), std::move(toolCurvess)) {
    if(gcp_.tools.front().diameter()) {
        initSave();
        addInfo();
        statFile();
        genGcodeAndTile();
        endFile();
    }
}

void File::genGcodeAndTile() {
    const QRectF rect = App::project().worckRect();
    for(size_t x = 0; x < App::project().stepsX(); ++x) {
        for(size_t y = 0; y < App::project().stepsY(); ++y) {
            const QPointF offset((rect.width() + App::project().spaceX()) * x, (rect.height() + App::project().spaceY()) * y);

            if(toolType() == Tool::Laser)
                saveLaserProfile(offset);
            else
                saveMillingProfile(offset);

            if(gcp_.params.contains(GCode::Params::NotTile))
                return;
        }
    }
}

void File::createGi() {

    Gi::Item* item;
    for(const Curves& curves: toolCurvess_) {
        item = new Gi::GcPath{curves, this};
        item->setPen(QPen(Qt::black, gcp_.getToolDiameter(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        item->setPenColorPtr(&App::settings().guiColor(GuiColors::CutArea));
        itemGroup()->push_back(item);
    }

    for(size_t i{}; const Curves& curves: toolCurvess_) {
        item = new Gi::GcPath{toolCurvess_[i], this};
        item->setPenColorPtr(&App::settings().guiColor(GuiColors::ToolCurve));
        itemGroup()->push_back(item);
        for(size_t j = 0; j < curves.size() - 1; ++j)
            g0path_.push_back({curves[j].back(), curves[j + 1].front()});
        if(i < toolCurvess_.size() - 1)
            g0path_.push_back({toolCurvess_[i].back().back(), toolCurvess_[++i].front().front()});
    }

    item = new Gi::GcPath{g0path_};
    //    item->setPen(QPen(Qt::black, 0.0)); //, Qt::DotLine, Qt::FlatCap, Qt::MiterJoin));
    item->setPenColorPtr(&App::settings().guiColor(GuiColors::G0));
    itemGroup()->push_back(item);

    itemGroup()->setVisible(true);
}
#else
void Creator::create() { }
void Creator::createProfile(const Tool& tool, const double depth) { }
void Creator::trimmingOpenCurves(Curves& curves) { }
void Creator::cornerTrimming() { }
void Creator::makeBridges() { }
void Creator::reorder() { }
void Creator::reduceDistance(Point& from, Curve& to) { }

File::File() { }
File::File(GCode::Params&& gcp, Curvess&& toolCurvess) { }
void File::genGcodeAndTile() { }
void File::createGi() { }

#endif

} // namespace Profile
