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
#include "pocketraster.h"
#include "gi_point.h"
#include "project.h"
#include <QElapsedTimer>
#undef emit
#include <execution>
#define emit

namespace PocketRaster {

void Creator::create() {
    if(gcp_.params[Fast].toBool())
        createRasterAccLaser(gcp_.tools.front(),
            gcp_.params[GCode::Params::Depth].toDouble(),
            gcp_.params[UseAngle].toDouble(),
            gcp_.params[Pass].toInt());
    else
        createRaster(gcp_.tools.front(),
            gcp_.params[GCode::Params::Depth].toDouble(),
            gcp_.params[UseAngle].toDouble(),
            gcp_.params[Pass].toInt());
}

uint32_t Creator::type() { return POCKET_RASTER; }

void Creator::createRaster(const Tool& tool, const double depth, const double angle, const int prPass) {
    switch(gcp_.side()) {
    case GCode::Outer:
        groupedCurves(GCode::Grouping::Cutoff, toolDiameter + uScale);
        break;
    case GCode::Inner:
        groupedCurves(GCode::Grouping::Copper);
        break;
    case GCode::On:
        emit fileReady(nullptr);
        return;
    }

    toolDiameter = tool.getDiameter(depth) * uScale;
    dOffset = toolDiameter / 2;
    stepOver = tool.stepover() * uScale;

    Curves profileCurves;
    Curves fillCurves;

    for(Curves src: groupedPss) {
        //        ClipperOffset offset(uScale);
        //        offset.AddCurves(src, JT::Round, ET::Polygon);
        //        src = offset.Execute(-dOffset);

        src = Inflate(src, -dOffset, JT::Round, ET::Polygon, uScale);

        for(auto& path: src)
            path.push_back(path.front());
        if(prPass)
            profileCurves += src;

        if(src.size()) {
            for(auto& path: src)
                RotateCurve(path, angle);
            auto zigzag{calcZigzag(src)};
            auto scanLines{calcScanLines(src, zigzag)};
            auto frames{calcFrames(src, zigzag)};
            if(scanLines.size() && frames.size()) {
                auto merged{merge(scanLines, frames)};
                for(auto& path: merged)
                    RotateCurve(path, -angle);
                returnPs += std::move(merged);
            }
        }
    }

    mergeCurves(returnPs);

    sortB(returnPs, ~(App::home().pos() + App::zero().pos()));
    if(!profileCurves.empty() && prPass) {
        sortB(profileCurves, ~(App::home().pos() + App::zero().pos()));
        if(gcp_.convent())
            ReverseCurves(profileCurves);
        for(Curve& path: profileCurves)
            path.push_back(path.front());
    }

    switch(prPass) {
    case NoProfilePass:
        returnPss.prepend(returnPs);
        break;
    case First:
        if(!profileCurves.empty())
            returnPss.prepend(profileCurves);
        returnPss.prepend(returnPs);
        break;
    case Last:
        returnPss.prepend(returnPs);
        if(!profileCurves.empty())
            returnPss.push_back(profileCurves);
        break;
    default:
        break;
    }

    for(auto&& curves: returnPss)
        std::erase_if(curves, [](auto&& path) { return path.size() < 2; });
    std::erase_if(returnPss, [](auto&& curves) { return curves.empty(); });

    if(returnPss.empty()) {
        emit fileReady(nullptr);
    } else {
        file_ = new File{std::move(gcp_), std::move(returnPss), std::move(fillCurves)};
        file_->setFileName(tool.nameEnc());
        emit fileReady(file_);
    }
}

void Creator::createRasterAccLaser(const Tool& tool, const double depth, const double angle, const int prPass) {

    QElapsedTimer t;
    t.start();

    toolDiameter = tool.getDiameter(depth) * uScale;
    dOffset = toolDiameter / 2;
    stepOver = static_cast</*cPoint::Type*/ int32_t>(tool.stepover() * uScale);

    switch(gcp_.side()) {
    case GCode::Outer:
        groupedCurves(GCode::Grouping::Cutoff, toolDiameter + uScale);
        break;
    case GCode::Inner:
        groupedCurves(GCode::Grouping::Copper);
        break;
    case GCode::On:
        emit fileReady(nullptr);
        return;
    }

    Curves profileCurves;

    {// create exposure frames
      // ClipperOffset o;
      // for(auto& p: groupedPss)
      //     o.AddCurves(p, JT::Round, ET::Polygon);
      // profileCurves = o.Execute(-tool.diameter() * uScale);
        // auto it = v::join(groupedPss);
        profileCurves = Inflate(join(groupedPss), -tool.diameter() * uScale, JT::Round, ET::Polygon);
    }
    auto pss = v::join(groupedPss);
    profileCurves = Inflate(Curves{pss.begin(), pss.end()}, -dOffset, JT::Round, ET::Polygon, uScale);

    // get bounds of frames
    rect = GetBounds(profileCurves);

    const cPoint center{rect.left + (rect.right - rect.left) / 2, rect.top + (rect.bottom - rect.top) / 2};

    Curves laserCurve(profileCurves);

    if(!qFuzzyIsNull(angle)) {// Rotate Curves
        for(Curve& path: laserCurve)
            RotateCurve(path, angle, center);
        // get bounds of frames if angle > 0.0
        rect = GetBounds(laserCurve);
    }

    rect.left -= uScale;
    rect.right += uScale;

    Curve zCurve;
    {// create "snake"
        auto y = rect.top;
        while(y < rect.bottom) {
            zCurve += Curve{
                cPoint{ rect.left, y},
                cPoint{rect.right, y},
            };
            y += stepOver;
            zCurve += Curve{
                cPoint{rect.right, y},
                cPoint{ rect.left, y},
            };
            y += stepOver;
        }
    }

    {//  calculate
        Clipper c;
        c.AddOpenSubject({zCurve});
        c.AddClip(laserCurve);
        c.Execute(ClipType::Intersection, FillRule::NonZero, laserCurve, laserCurve); // laser on
        addAcc(laserCurve, gcp_.params[AccDistance].toDouble() * uScale);            // add laser off curves
    }

    if(!qFuzzyIsNull(angle)) // Rotate Curves
        for(Curve& path: laserCurve)
            RotateCurve(path, -angle, center);

    returnPss.push_back(laserCurve);

    if(!profileCurves.empty() && prPass != NoProfilePass) {
        for(auto& p: profileCurves)
            p.push_back(p.front());
        returnPss.push_back(sortB(profileCurves, ~(App::home().pos() + App::zero().pos())));
    }

    if(returnPss.empty()) {
        emit fileReady(nullptr);
    } else {

        std::erase_if(returnPss, [](auto& curves) { return curves.empty(); });
        for(auto& curves: returnPss)
            std::erase_if(curves, [](auto& path) { return path.empty(); });

        file_ = new File{std::move(gcp_), std::move(returnPss), {}};
        file_->setFileName(tool.nameEnc());
        emit fileReady(file_);
    }
}

void Creator::addAcc(Curves& src, const /*cPoint::Type*/ int32_t accDistance) {

    Curves pCurve;
    pCurve.reserve(src.size() * 2 + 1);
#ifndef __GNUC__
    std::sort(std::execution::par, src.begin(), src.end(), [](const Curve& p1, const Curve& p2) -> bool { return p1.front().y > p2.front().y; });
#else
    std::sort(src.begin(), src.end(), [](const Curve& p1, const Curve& p2) -> bool { return p1.front().y > p2.front().y; });
#endif
    bool reverse{};

    auto format = [&reverse](Curve& src) -> Curve& {
        if(reverse)
            std::sort(src.begin(), src.end(), [](const cPoint& p1, const cPoint& p2) -> bool { return p1.x > p2.x; });
        else
            std::sort(src.begin(), src.end(), [](const cPoint& p1, const cPoint& p2) -> bool { return p1.x < p2.x; });
        return src;
    };

    auto adder = [&reverse, &pCurve, accDistance](Curves& curves) {
        std::sort(curves.begin(), curves.end(), [reverse](const Curve& p1, const Curve& p2) -> bool {
            if(reverse)
                return p1.front().x > p2.front().x;
            else
                return p1.front().x < p2.front().x;
        });
        if(pCurve.size()) {// acc
            Curve acc;
            {
                const Curve& path = pCurve.back();
                if(path.front().x < path.back().x) // acc
                    acc += Curve{
                        path.back(), {path.back().x + accDistance, path.front().y}
                    };
                else
                    acc += Curve{
                        path.back(), {path.back().x - accDistance, path.front().y}
                    };
            }
            {
                const Curve& path = curves.front();
                if(path.front().x > path.back().x) // acc
                    acc += Curve{
                        {path.front().x + accDistance, path.front().y},
                        path.front()
                    };
                else
                    acc += Curve{
                        {path.front().x - accDistance, path.front().y},
                        path.front()
                    };
            }
            pCurve.push_back(acc);
        } else {// acc first
            pCurve.emplace_back(Curve{
                {curves.front().front().x - accDistance, curves.front().front().y},
                curves.front().front()
            });
        }
        for(size_t j = 0; j < curves.size(); ++j) {
            if(j) // acc
                pCurve.emplace_back(Curve{curves[j - 1].back(), curves[j].front()});
            pCurve.push_back(curves[j]);
        }
    };

    {//  calculate
        /*cPoint::Type*/ int32_t yLast = src.front().front().y;
        Curves curves;

        for(size_t i = 0; i < src.size(); ++i) {

            if(yLast != src[i].front().y) {
                adder(curves);
                reverse = !reverse;
                yLast = src[i].front().y;
                curves = Curves{format(src[i])};
            } else {
                curves.push_back(format(src[i]));
            }
        }

        adder(curves);
    }

    {// acc last
        Curve& path = pCurve.back();
        if(path.front().x < path.back().x)
            pCurve.emplace_back(Curve{
                path.back(), {path.back().x + accDistance, path.front().y}
            });
        else
            pCurve.emplace_back(Curve{
                path.back(), {path.back().x - accDistance, path.front().y}
            });
    }

    src = std::move(pCurve);
}

Curves Creator::calcScanLines(const Curves& src, const Curve& frame) {
    Curves scanLines;

    Clipper clipper;
    clipper.AddClip(src);
    clipper.AddOpenSubject({frame});
    clipper.Execute(ClipType::Intersection, FillRule::Positive, scanLines, scanLines); // FillRule::Positive
    if(!scanLines.size())
        return scanLines;
    std::sort(scanLines.begin(), scanLines.end(), [](const Curve& l, const Curve& r) { return l.front().y < r.front().y; }); // vertical sort
    /*cPoint::Type*/ int32_t start = scanLines.front().front().y;
    bool fl = {};
    for(size_t i{}, last{}; i < scanLines.size(); ++i) {
        if(auto y = scanLines[i].front().y; y != start || i - 1 == scanLines.size()) {
            std::sort(scanLines.begin() + last, scanLines.begin() + i, [&fl](const Curve& l, const Curve& r) {// horizontal sort
                return fl ? l.front().x < r.front().x : l.front().x > r.front().x;
            });
            for(size_t k = last; k < i; ++k) // fix direction
                if(fl ^ (scanLines[k].front().x < scanLines[k].back().x))
                    std::swap(scanLines[k].front().x, scanLines[k].back().x);
            start = y;
            fl = !fl;
            last = i;
        }
    }
    return scanLines;
}

Curves Creator::calcFrames(const Curves& src, const Curve& frame) {
    Curves frames;
    {
        Curves tmp;
        Clipper clipper;
        clipper.AddOpenSubject(src);
        clipper.AddClip({frame});
        clipper.Execute(ClipType::Intersection, FillRule::Positive, tmp, tmp); // FillRule::Positive
        // dbgCurves(tmp, "ClipType::Intersection");
        frames += std::move(tmp);
        clipper.Execute(ClipType::Difference, FillRule::Positive, tmp, tmp); // FillRule::Positive
        // dbgCurves(tmp, "ClipType::Difference");
        frames += std::move(tmp);
        std::sort(frames.begin(), frames.end(), [](const Curve& l, const Curve& r) { return l.front().y < r.front().y; }); // vertical sort
        for(auto& path: frames)
            if(path.front().y > path.back().y)
                ReverseCurve(path); // fix vertical direction
    }
    return frames;
}

Curve Creator::calcZigzag(const Curves& src) {
    Clipper clipper;
    clipper.AddClip(src);
    Rect rect(GetBounds(src));
    /*cPoint::Type*/ int32_t o = uScale - (rect.Height() % stepOver) / 2;
    rect.top -= o;
    rect.bottom += o;
    rect.left -= uScale;
    rect.right += uScale;
    Curve zigzag;
    auto start = rect.top;
    bool fl{};

    for(; start <= rect.bottom || fl; fl = !fl, start += stepOver) {
        if(!fl) {
            zigzag.emplace_back(rect.left, start);
            zigzag.emplace_back(rect.right, start);
        } else {
            zigzag.emplace_back(rect.right, start);
            zigzag.emplace_back(rect.left, start);
        }
    }

    zigzag.front().x -= stepOver;
    zigzag.back().x -= stepOver;
    return zigzag;
}

Curves Creator::merge(const Curves& scanLines, const Curves& frames) {
    Curves merged;
    merged.reserve(scanLines.size() / 10);
    std::vector<Curve> bList;
    for(auto&& path: scanLines)
        bList.emplace_back(std::move(path));

    std::vector<Curve> fList;
    for(auto&& path: frames)
        fList.emplace_back(std::move(path));

    setMax(bList.size());
    while(bList.begin() != bList.end()) {
        setCurrent(bList.size());

        merged.resize(merged.size() + 1);
        auto& path = merged.back();
        for(auto bit = bList.begin(); bit != bList.end(); ++bit) {
            throwIfCancel();
            if(path.empty() || path.back() == bit->front()) {
                path.empty() ? path += * bit
                             : path += *bit | skipFront;
                bList.erase(bit);
                for(auto fit = fList.begin(); fit != fList.end(); ++fit) {
                    if(path.back() == fit->front() && fit->front().y < fit->at(1).y) {
                        path += *fit | skipFront;
                        fList.erase(fit);
                        bit = bList.begin();
                        break;
                    }
                }
                bit = bList.begin();
            }
            if(bList.begin() == bList.end())
                break;
        }
        for(auto fit = fList.begin(); fit != fList.end(); ++fit) {
            if(path.front() == fit->back() && fit->front().y > fit->at(1).y) {
                *fit += path | skipFront;
                std::swap(*fit, path);
                fList.erase(fit);
                break;
            }
        }
    }
    merged.shrink_to_fit();
    return merged;
}
//////////////////////////////////////

File::File()
    : GCode::File() {}

File::File(GCode::Params&& gcp, Curvess&& toolCurvess, Curves&& pocketCurves)
    : GCode::File(std::move(gcp), std::move(toolCurvess), std::move(pocketCurves)) {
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
    if(toolType() == Tool::Laser)
        createGiLaser();
    else
        createGiRaster();
    itemGroup()->setVisible(true);
}

} // namespace PocketRaster
