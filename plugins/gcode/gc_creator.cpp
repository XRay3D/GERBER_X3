/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2025                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2025                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "gc_creator.h"
// #include "gc_file.h"
#include "gc_file.h"
#include "gc_types.h"

#include "app.h"
#include "gi.h"
#include "gi_datapath.h"
#include "gi_error.h"
#include "gi_gcpath.h"
#include "gi_point.h"
#include "md5.h"
#include "myclipper.h"

#include "project.h"
#include "utils.h"

#undef emit
#include <execution>
#define emit
// std::execution::parallel_policy
#include <forward_list>
#include <set>
#include <stdexcept>

class GCDbgFile final : public GCode::File {
    QColor color;

public:
    explicit GCDbgFile(GCode::Params&& gcp, Curves&& toolCurves, QColor color)
        : GCode::File(std::move(gcp), {}, std::move(toolCurves))
        , color{color} {
        initSave();
        addInfo();
        statFile();
        genGcodeAndTile();
        endFile();
    }
    void write(QDataStream& stream [[maybe_unused]]) const override { }
    void read(QDataStream& stream [[maybe_unused]]) override { }
    void initFrom(AbstractFile* file [[maybe_unused]]) override { qWarning(__FUNCTION__); }
    QIcon icon() const override { return QIcon::fromTheme(u"crosshairs"_s); }
    uint32_t type() const override { return GC_DBG_FILE; }
    void createGi() override {
        Gi::Item* item = new Gi::GcPath{pocketCurves_, this};
        // item->setPen(QPen(color, gcp_.getToolDiameter(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        // item->setPenColorPtr(&color);
        itemGroup()->push_back(item);
        // for(int i{}; i < pocketCurves_.size() - 1; ++i)
        // g0path_.emplace_back(Curve{pocketCurves_[i].back(), pocketCurves_[i + 1].front()});
        // item = new Gi::GcPath{g0path_};
        // item->setPenColorPtr(&App::settings().guiColor(GuiColors::G0));
        // itemGroup()->push_back(item);
        itemGroup()->setVisible(true);
    }
    void genGcodeAndTile() override { } // saveLaserProfile({});
    // AbstractFile interface
};

void dbgCurves(Curves cs, const QString& fileName, QColor color, bool closed, const Tool& tool) {
#if 0 // FIXME
    std::erase_if(ps, [](const Curve& curve) { return curve.size() < 2; });
    if(ps.empty())
        return;
    if(close)
        r::for_each(ps, [](Curve& p) { p.push_back(p.front()); });
    GCode::Params gcp{tool, 0.0};
    auto file = new GCDbgFile{std::move(gcp), std::move(ps), color};
    file->setFileName(fileName);
    emit App::project().addFileDbg(file);
#endif
}

namespace GCode {

Creator::Creator() { }

void Creator::reset() {
    ProgressCancel::reset();

    file_ = nullptr;

    closedSrcCurves.m_curves.clear();
    openSrcCurves.m_curves.clear();
    returnPs.m_curves.clear();
    returnPss.clear();
    supportPss.clear();
    groupedPss.clear();

    toolDiameter = 0.0;
    dOffset = 0.0;
    stepOver = 0.0;
}

Creator::~Creator() { ProgressCancel::reset(); }

File* Creator::file() const { return file_; }

std::pair<int, int> Creator::getProgress() {
    return {max(), current()};
}

#if 0 // FIXME
Curvess& Creator::groupedCurves(Grouping group, /*Point::Type*/ int32_t offset, bool skipFrame) {

    PolyTree polyTree;
    {
        Timer t("Union EvenOdd");
        Clipper clipper;
        clipper.AddSubject(closedSrcCurves);
        clipper.AddSubject({boundOfCurves(closedSrcCurves, offset)});
        clipper.Execute(ClipType::Union, FillRule::EvenOdd, polyTree);
    }
    groupedPss.clear();
    {
        Timer t("grouping");
        grouping(group, polyTree.Count() == 1 ? *polyTree[0] : polyTree);
    }
    if(skipFrame == false
        && group == Grouping::Cutoff
        && groupedPss.size() > 2
        && groupedPss.front().size() == 2)
        groupedPss.erase(groupedPss.begin());
    return groupedPss;
}

void Creator::grouping(Grouping group, PolyTree& node) {

    if((group == Grouping::Cutoff) ^ node.IsHole()) {
        Curves curves;
        curves.reserve(node.Count() + 1);
        curves.emplace_back(std::move(node.Polygon()));
        for(auto&& child: node)
            curves.emplace_back(std::move(child->Polygon()));
        groupedPss.emplace_back(std::move(curves));
    }
    for(auto&& child: node)
        grouping(group, *child);
}
#endif

Curve Creator::boundOfCurves(const Curves& curves, /*Point::Type*/ int32_t k) const {
#if 0 // FIXME
    Rect rect(GetBounds(curves));
    rect.bottom += k;
    rect.left -= k;
    rect.right += k;
    rect.top -= k;
    // dbgCurves({rect.AsCurve()}, "boundOfCurves", Qt::magenta);
    return rect.AsCurve();
#endif
    return {};
}

void Creator::createGc(Params* gcp) {
    qDebug(__FUNCTION__);

    reset();

    if(gcp->closedCurves.m_curves.size())
        closedSrcCurves.m_curves.insert(
            closedSrcCurves.m_curves.end(),
            gcp->closedCurves.m_curves.begin(),
            gcp->closedCurves.m_curves.end());
    if(gcp->openCurves.m_curves.size())
        addRawCurves(std::move(gcp->openCurves));
    if(gcp->supportCurvess.size())
        supportPss.append_range(std::move(gcp->supportCurvess));

    // dbgCurves(closedSrcCurves, "closedCurves");
    // dbgCurves(openSrcCurves, "openCurves");

    //    dbgCurves(closedSrcCurves, "closedSrcCurves");
    //    dbgCurves(supportPss, "supportCurvess");
    //    dbgCurves(openSrcCurves, "openCurves");

    gcp_ = std::move(*gcp);
    //    gcp_ = *gcp;

    try {
        if(possibleTest() && !App::isDebug()) {
            try {
                checkMillingFl = true;
                checkMilling(gcp_.side());
            } catch(const Cancel& e) {
                ProgressCancel::reset();
                qWarning() << "checkMilling canceled:" << e.what();
            } catch(...) {
                throw;
            }
        }
        if(!isCancel()) {
            checkMillingFl = false;
            msg = tr("createGc");
            Timer t("createGc");
            create();
        }
        qWarning() << "Creator::createGc() finish";
    } catch(const Cancel& e) {
        qWarning() << "Creator::createGc() canceled:" << e.what();
    } catch(const std::exception& e) {
        qWarning() << "Creator::createGc() exeption:" << e.what();
    } catch(...) {
        qWarning() << "Creator::createGc() exeption:" << errno;
    }
    delete gcp;
}

void Creator::continueCalc(bool fl) { // direct connection!!
    setCancel(!fl);
    // condition = 1;
    cv.notify_all();
}

void Creator::addRawCurves(Curves&& rawCurves) {
    qDebug(__FUNCTION__);
#if 0 // FIXME

    if(rawCurves.empty())
        return;

    //    if (gcp_.side() == On) {
    //        workingRawPs_.push_back(rawCurves);
    //        return;
    //    }
    std::erase_if(rawCurves, [](auto&& curve) { return curve.size() < 2; });

    const double mergDist = App::project().glue() * uScale;

    Clipper clipper;
    for(size_t i{}; i < rawCurves.size(); ++i) {
        Point& pf = rawCurves[i].front();
        Point& pl = rawCurves[i].back();
        if(rawCurves[i].size() > 3 && (pf == pl || distTo(pf, pl) < mergDist)) {
            clipper.AddSubject({rawCurves[i]});
            rawCurves.erase(rawCurves.begin() + i--);
        }
    }

    mergeCurves(rawCurves, mergDist);

    for(Curve& curve: rawCurves) {
        Point& pf = curve.front();
        Point& pl = curve.back();
        if(curve.size() > 3 && (pf == pl || distTo(pf, pl) < mergDist))
            clipper.AddSubject({curve});
        else
            openSrcCurves.push_back(curve);
    }

    Curves curves;
    clipper.AddClip({boundOfCurves(rawCurves, uScale)});
    clipper.Execute(ClipType::Xor, FillRule::EvenOdd, curves);
    closedSrcCurves.insert(closedSrcCurves.end(), curves.begin() + 1, curves.end()); // curves.takeFirst();
#endif
}

#if 0
void Creator::mergeCurves(Curves& curves, const double maxDist) {
    qDebug(__FUNCTION__);

    msg = tr("Merge Curves");
    size_t max;

    auto append = [&](size_t& i, size_t& j) {
        curves[i] += curves[j] | skipFront; // curves[i].append(curves[j].mid(1));
        curves -= j--;                     // curves.remove(j--;
    };

    do {
        max = curves.size();
        for(size_t i{}; i < curves.size(); ++i) {
            setMax(max);
            setCurrent(max - curves.size());
            throwIfCancel();
            for(size_t j{}; j < curves.size(); ++j) {
                if(i == j)
                    continue;
                else if(curves[i].front() == curves[j].front()) {
                    ReverseCurve(curves[j]);
                    append(j, i);
                    break;
                } else if(curves[i].back() == curves[j].back()) {
                    ReverseCurve(curves[j]);
                    append(i, j);
                    break;
                } else if(curves[i].front() == curves[j].back()) {
                    append(j, i);
                    break;
                } else if(curves[j].front() == curves[i].back()) {
                    append(i, j);
                    break;
                } else if(maxDist > 0.0) {
                    if /*  */ (distTo(curves[i].back(), curves[j].back()) < maxDist) {
                        ReverseCurve(curves[j]);
                        append(i, j);
                        break; //
                    } else if(distTo(curves[i].back(), curves[j].front()) < maxDist) {
                        append(i, j);
                        break; //
                    } else if(distTo(curves[i].front(), curves[j].back()) < maxDist) {
                        append(j, i);
                        break;
                    } else if(distTo(curves[i].front(), curves[j].front()) < maxDist) {
                        ReverseCurve(curves[j]);
                        append(j, i);
                        break;
                    }
                }
            }
        }
    } while(max != curves.size());
}
#endif

Params Creator::getGcp() const { return gcp_; }

void Creator::setGcp(const Params& gcp) {
    gcp_ = gcp;
    reset();
}

static int condition{};

bool Creator::checkMilling(SideOfMilling side) {
#if 0 // FIXME
    qDebug(__FUNCTION__);
    Timer t(__FUNCTION__);

    const double toolDiameter = gcp_.tools.back().getDiameter(gcp_.getDepth()) * uScale;
    const double toolRadius = toolDiameter * 0.5;

    QString last{msg};
    msg = tr("Check milling for errors");

    auto createFrame = [toolRadius](auto& srcCurves) {
        auto retCurves = InflateRoundPolygon(srcCurves, -toolRadius);
        CleanCurves(retCurves, uScale);
        return InflateRoundPolygon(retCurves, toolRadius + 10);
    };

    auto testFrame = [](Curves& frames, Curves& sources, bool intersect = {}) {
        // Timer t("testFrame");
        std::unordered_map<Curve*, std::set<void*>> checker;
        std::mutex m;

        // dbgCurves(frames, "F", Qt::green, true);
        // dbgCurves(sources, "S", Qt::yellow, true);
        setMax(frames.size());
        setCurrent();

        std::for_each(std::execution::par, std::begin(frames), std::end(frames), [&](auto&& frame) {
            incCurrent();
            QPainterPath F;
            F.addPolygon(~frame);
            for(auto&& srcCurve: sources) {
                if(intersect) {
                    //                    QPainterPath S;
                    //                    S.addPolygon(ReverseCurve(srcCurve));
                    //                    if (F.intersects(S)) {
                    //                        std::lock_guard guard {m};
                    //                        checker[std::addressof(frame)].insert(srcCurve.data());
                    //                        break;
                    //                    }
                } else {
                    for(auto&& pt: srcCurve) {
                        if(auto result = Clipper2Lib::PointInPolygon(pt, frame);
                            result == PointInPolygonResult::IsOn || result == PointInPolygonResult::IsInside) {
                            std::lock_guard guard{m};
                            checker[std::addressof(frame)].insert(srcCurve.data());
                            break;
                        }
                    }
                }
            }
        });
        std::erase_if(checker, [](const auto& p) {
            return p.second.size() < 2; // 5??
        });
        return checker;
    };

    switch(side) {
    case Outer: {
        Timer t("Outer");
        if constexpr(1) {
            Curves nonCutCurves;
            constexpr auto k = 1;
            groupedCurves(Grouping::Copper);

            auto mill = [](Curves& curves, double offset1, double offset2) {
                Timer t("mill");
                Curves retCurves;
                ReverseCurves(curves);
                retCurves = InflateRoundPolygon(curves, offset1);
                retCurves = InflateRoundPolygon(retCurves, offset2);
                return retCurves;
            };

            auto nonCuts = [](const Curves& subject, const Curves& clip) {
                Timer t("nonCuts");
                Curves retCurves;
                retCurves = Clipper2Lib::Difference(subject, clip, FillRule::Positive);
                retCurves = InflateMiterPolygon(retCurves, k);
                return retCurves;
            };

            const double testArea = toolDiameter * toolDiameter - pi * toolRadius * toolRadius;

            Curves srcCurves;
            std::vector<QPainterPath> srcPCurves;
            std::vector<QPainterPath> nonCutPCurves;
            srcPCurves.reserve(groupedPss.size());
            for(auto&& curves: groupedPss) {
                srcCurves.insert(srcCurves.end(), curves.begin(), curves.end()); //  srcCurves.append(curves);
                srcPCurves.push_back({});
                for(auto&& curve: curves)
                    srcPCurves.back().addPolygon(~curve);
            }
            nonCutCurves = nonCuts(mill(srcCurves, +toolRadius, -toolRadius - k), srcCurves);
            nonCutPCurves.reserve(nonCutCurves.size());
            for(auto&& frCurve: nonCutCurves) {
                nonCutPCurves.push_back({});
                nonCutPCurves.back().addPolygon(~frCurve);
            }

            std::mutex m;
            setMax(nonCutPCurves.size());
            setCurrent();

            std::for_each(std::execution::par, std::begin(nonCutPCurves), std::end(nonCutPCurves), [&srcPCurves, testArea, &m](auto&& nonCut) {
                //            for (auto&& nonCut : nonCutPCurves) {
                incCurrent();
                std::set<QPainterPath*> set;
                for(auto&& srcCurve: srcPCurves) {
                    if(nonCut.intersects(srcCurve)) {
                        std::lock_guard guard{m};
                        set.emplace(&srcCurve);
                    }
                }
                if(set.size() < 2 && Area(~nonCut.toFillPolygon()) < testArea)
                    nonCut.clear();
            });

            nonCutCurves.clear();
            for(auto&& frCurve: nonCutPCurves)
                if(!frCurve.isEmpty())
                    nonCutCurves.emplace_back(~frCurve.toFillPolygon());
            std::erase_if(nonCutCurves, [](Curve& curve) { return curve.empty(); }); // убрать пустые
            r::for_each(nonCutCurves, [this](auto&& curve) {
                items.push_back(new Gi::Error{{curve}, Area(curve)  });
            });
        } else {
            Curves srcCurves{closedSrcCurves};
            srcCurves.emplace_back(boundOfCurves(closedSrcCurves, uScale));

            Curves frCurves = createFrame(srcCurves);
            CleanCurves(frCurves, uScale * 0.0001);
            frCurves = Clipper2Lib::Difference(srcCurves, frCurves, FillRule::EvenOdd);
            if(frCurves.empty()) // ????
                break;

            std::for_each(std::execution::par, std::begin(frCurves), std::end(frCurves), [](auto&& frCurve) {
                // ClipperOffset offset(uScale);
                // offset.AddCurve(frCurve, JoinType::Round, EndType::Polygon);
                // frCurve = offset.Execute(100).front();
                frCurve = InflateRoundPolygon(frCurve, 100).front();
            });

            //        ClipperOffset offset(uScale);
            //        offset.AddCurves(frCurves, JoinType::Round, EndType::Polygon);
            //        frCurves = offset.Execute(100);
            //        ClipperOffset offset(uScale);
            //        offset.AddCurves(srcCurves, JoinType::Miter, EndType::Polygon);
            //        srcCurves = offset.Execute(-1000);
            //        ReverseCurves(srcCurves);

            setCurrent();
            setMax(frCurves.size());

            auto checker{testFrame(frCurves, srcCurves, true)};
            items.reserve(checker.size());
            std::for_each(std::execution::par, std::begin(checker), std::end(checker), [&](auto&& checker) {
                auto&& [frame, set] = checker;
                items.push_back(new Gi::Error{{*frame}, Area(*frame)  });
            });
        }
    } break;
    case Inner: {
        Timer t("Inner");
        groupedCurves(Grouping::Copper);
        std::mutex m;
        std::for_each(std::execution::par, std::begin(groupedPss), std::end(groupedPss), [&](auto&& srcCurves) {
            // for (int i {}; auto&& srcCurves : groupedPss) {
            Curves frCurves = createFrame(srcCurves);
            if(frCurves.size() == 0) {// Doesn't fit at all
                std::lock_guard guard{m};
                items.push_back(new Gi::Error{srcCurves, Area(srcCurves)  });
            } else if(frCurves.size() > 1) {// Fits with breaks
                srcCurves = Clipper2Lib::Difference(srcCurves, frCurves, FillRule::EvenOdd);
                if(srcCurves.empty())
                    return; //
                setCurrent();
                setMax(frCurves.size());
                auto checker{testFrame(srcCurves, frCurves)};
                std::lock_guard guard{m};
                for(auto&& [frame, set]: checker)
                    items.push_back(new Gi::Error{{*frame}, Area(*frame)  });
            }
        });
    } break;
    case On:
        break;
    }
    msg = last;

    if(items.size())
        isContinueCalc();
    return true;
#endif
}

void Creator::stacking(Curves& curves) {
    qDebug(__FUNCTION__);
#if 0 // FIXME

    if(curves.empty())
        return;
    Timer t("stacking");

    PolyTree polyTree;
    {
        Timer t("stacking 1");
        Clipper clipper;
        clipper.AddSubject(curves);
        clipper.AddSubject({boundOfCurves(curves, uScale)});
        clipper.Execute(ClipType::Union, FillRule::EvenOdd, polyTree);
        curves.clear();
    }
    sortPolyTreeByNesting(polyTree);
    returnPss.clear();
    /**************************************************************************************/
    // повернуть для уменшения дистанции между путями
    auto rotateDiest = [this](Curves& curves, Curve& curve, std::pair<size_t, size_t> idx) -> bool {
        std::forward_list<size_t> list;
        list.emplace_front(idx.first);
        for(size_t i = curves.size() - 1, index = idx.first; i; --i) {
            double minDist = std::numeric_limits<double>::max();
            Point point;
            for(Point pt: curves[i - 1]) {
                double dist = distTo(pt, curves[i][index]);
                if(minDist >= dist) {
                    minDist = dist;
                    point = pt;
                }
            }
            if(minDist <= toolDiameter) {
                list.emplace_front(indexOf(curves[i - 1], point));
                index = list.front();
            } else
                return false;
        }
        for(size_t i{}; auto it: list)
            std::rotate(curves[i].begin(), curves[i].begin() + it, curves[i].end()), ++i;
        std::rotate(curve.begin(), curve.begin() + idx.second, curve.end());
        return true;
    };

    std::function<void(PolyTree*, bool)> stacker = [&stacker, &rotateDiest, this](PolyTree* node, bool newCurves) {
        if(!returnPss.empty() || newCurves) {
            Curve curve(node->Polygon());
            if(!(gcp_.convent() ^ !node->IsHole()) ^ (gcp_.side() == Outer))
                ReverseCurve(curve);

            // if(false && App::settings().cleanPolygons())
            //     CleanPolygon(curve, uScale * 0.0005);

            if(returnPss.empty() || newCurves) {
                returnPss.push_back({std::move(curve)});
            } else {
                // check distance;
                std::pair<size_t, size_t> idx;
                double d = std::numeric_limits<double>::max();
                //                for(size_t id {}; id < returnPss.back().back().size(); ++id) {
                //                    const Point& ptd = returnPss.back().back()[id];
                //                    for(size_t is {}; is < curve.size(); ++is) {
                //                        const Point& pts = curve[is];
                //                        const double l = distTo(ptdpts);
                //                        if(d >= l) {
                //                            d = l;
                //                            idx.first = id;
                //                            idx.second = is;
                //                        }
                //                    }
                //                }

                for(size_t iDst{}; auto ptd: returnPss.back().back()) {
                    for(size_t iSrc{}; auto pts: curve) {
                        if(const double l = distTo(ptd, pts); d >= l) {
                            d = l;
                            idx.first = iDst;
                            idx.second = iSrc;
                        }
                        ++iSrc;
                    }
                    ++iDst;
                }

                if(d <= toolDiameter && rotateDiest(returnPss.back(), curve, idx))
                    returnPss.back().emplace_back(std::move(curve)); // append to last Curves
                else
                    returnPss.push_back({std::move(curve)}); // new Curves
            }

            for(size_t i{}; auto&& var: *node)
                stacker(var.get(), static_cast<bool>(i++));
        } else {// Start from here
            for(auto&& var: *node)
                stacker(var.get(), true);
        }
    };
    /**************************************************************************************/

    stacker(polyTree.Count() == 1 ? polyTree[0] : &polyTree, false);

    for(Curves& retCurves: returnPss) {
        for(size_t i{}; i < retCurves.size(); ++i)
            if(retCurves[i].empty()) retCurves.erase(retCurves.begin() + i--);
        r::reverse(retCurves);
        for(Curve& curve: retCurves)
            curve.emplace_back(curve.front());
    }

    sortB(returnPss, ~(App::home().pos() + App::zero().pos()));
#endif
}

#if 0 // FIXME
void Creator::markPolyTreeDByNesting(PolyTree& polynode) {
    qDebug(__FUNCTION__);

    int nestCtr{};
    nesting.clear();
    std::function<int(PolyTree&)> sorter = [&sorter, &nestCtr, this](PolyTree& polynode) {
        ++nestCtr;
        for(auto&& node: polynode)
            sorter(*node);
        return nesting[&polynode] = nestCtr--;
    };
    sorter(polynode);

}

void Creator::sortPolyTreeByNesting(PolyTree& polynode) {
    qDebug(__FUNCTION__);
    int nestCtr{};
    nesting.clear();
    std::function<int(PolyTree&)> sorter = [&sorter, &nestCtr, this](PolyTree& polynode) {
        ++nestCtr;
        nesting[&polynode] = nestCtr;
        switch(polynode.Count()) {
        case 0:
            return nestCtr--;
        case 1:
            return std::max(nestCtr--, sorter(*reinterpret_cast<CL2::PolyCurve64*>(polynode.begin()->get()))); // FIXME очень грязный хак
        default:
            std::map<int, std::vector<std::unique_ptr<PolyTree>>, std::greater<>> map;
            for(auto&& node: rwPolyTree(polynode))
                map[sorter(*node)].emplace_back(std::move(node));
            // auto i = polynode.Count();
            auto it_ = polynode.end();                                      // std::reverse_iterator(polynode);
            auto it = *std::bit_cast<CL2::PolyCurve64List::iterator*>(&it_); // FIXME очень грязный хак
            for(auto&& [nest, nodes]: map)
                for(auto&& node: nodes)
                    *(--it) = std::move(node);
            return std::max(nestCtr--, map.begin()->first);
        }
    };
    sorter(polynode);
}
#endif

void Creator::isContinueCalc() {
    condition = 0;
    emit errorOccurred();
    std::unique_lock lk(mutex);
    cv.wait(lk, [] { return condition == 1; });
    items.clear();
    lk.unlock();
}

} // namespace GCode

#include "moc_gc_creator.cpp"
