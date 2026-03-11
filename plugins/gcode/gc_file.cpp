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
#include "gc_file.h"
#include "gc_node.h"

#include "app.h"
#include "gi.h"
#include "gi_datasolid.h"
#include "gi_drill.h"
#include "gi_gcpath.h"
#include "gi_point.h"
#include "math.h"
#include "plugintypes.h"
#include "project.h"

#include <QFileInfo>
#include <QRegularExpression>

namespace GCode {

File::File(Params&& gcp, Curvess&& toolCurvess, Curves&& pocketCurves)
    : pocketCurves_{std::move(pocketCurves)}
    , toolCurvess_{std::move(toolCurvess)}
    , gcp_{std::move(gcp)} {

    feedRate_ = gcp_.getTool().feedRate();
    plungeRate_ = gcp_.getTool().plungeRate();
    spindleSpeed_ = gcp_.getTool().spindleSpeed();
    toolType_ = gcp_.getTool().type();
}

File::File() { }

// GCodeType File::gtype() const { return gcp_.gcType; }

QStringList File::gCodeText() const { return lines_; }

const Tool& File::getTool() const { return gcp_.getTool(); }

const Params& File::gcp() const { return gcp_; }

double File::feedRate() { return feedRate_; }

double File::plungeRate() { return plungeRate_; }

int File::spindleSpeed() { return spindleSpeed_; }

int File::toolType() { return toolType_; }

void File::setFeedRate(double val) { feedRate_ = val; }

void File::setPlungeRate(double val) { plungeRate_ = val; }

void File::setSpindleSpeed(int val) { spindleSpeed_ = val; }

void File::setToolType(int val) { toolType_ = val; }

QString File::getLastDir() {
    if(App::gcSettings().sameFolder() && !redirected)
        lastDir = QFileInfo(App::project().name()).absolutePath();
    else if(lastDir.isEmpty()) {
        QSettings settings;
        lastDir = settings.value("LastGCodeDir").toString();
        if(lastDir.isEmpty())
            lastDir = QFileInfo(App::project().name()).absolutePath();
        settings.setValue("LastGCodeDir", lastDir);
    }
    return lastDir += u'/';
}

void File::setLastDir(QString dirCurve) {
    dirCurve = QFileInfo(dirCurve).absolutePath();
    if(App::gcSettings().sameFolder() && !redirected) {
        redirected = QFileInfo(App::project().name()).absolutePath() != dirCurve;
        if(!redirected)
            return;
    }
    if(lastDir != dirCurve) {
        lastDir = dirCurve;
        QSettings settings;
        settings.setValue("LastGCodeDir", lastDir);
    }
}

bool File::save(const QString& name) {
    if(name.isEmpty())
        return false;

    initSave();
    addInfo();
    statFile();
    genGcodeAndTile();
    endFile();

    setLastDir(name);
    name_ = name;
    QFile file(name_);
    if(file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream out(&file);
        QString str;
        for(QString& s: lines_) {
            if(!s.isEmpty())
                str.push_back(s);
            if(!str.endsWith(u'\n'))
                str.push_back(u'\n');
        }
        out << str;
    } else
        return false;
    file.close();
    return true;
}

void File::statFile() {
    if(toolType() == Tool::Laser) {
        QString str(App::gcSettings().laserStart()); //"G21 G17 G90"); //G17 XY plane
        lines_.emplace_back(str);
        lines_.emplace_back(formated({g0(), z(0)})); // Z0 for visible in Candle
    } else {
        QString str(App::gcSettings().start()); //"G21 G17 G90"); //G17 XY plane
        str.replace(QRegularExpression(u"S\\?"_s), formated({speed(spindleSpeed())}));
        lines_.emplace_back(str);
        lines_.emplace_back(formated({g0(), z(App::project().safeZ())})); // HomeZ
    }
}

void File::endFile() {
    if(toolType() == Tool::Laser) {
        lines_.emplace_back(App::gcSettings().spindleLaserOff());
        QPointF home(App::home().pos() - App::zero().pos());
        lines_.emplace_back(formated({g0(), x(home.x()), y(home.y())})); // HomeXY
        lines_.emplace_back(App::gcSettings().laserEnd());
    } else {
        lines_.emplace_back(formated({g0(), z(App::project().safeZ())})); // HomeZ
        QPointF home(App::home().pos() - App::zero().pos());
        lines_.emplace_back(formated({g0(), x(home.x()), y(home.y())})); // HomeXY
        lines_.emplace_back(App::gcSettings().end());
    }
    for(size_t i = 0; i < lines_.size(); ++i) // remove epty lines
        if(lines_[i].isEmpty())
            lines_.erase(lines_.begin() + i--);
}

void File::addInfo() {
    const static auto side_{QObject::tr("Top|Bottom").split(u'|')};
    if(App::gcSettings().info()) {
        lines_.emplace_back(QObject::tr(";\t           Name: %1").arg(shortName()));
        lines_.emplace_back(QObject::tr(";\t           Tool: %1").arg(gcp_.getTool().name()));
        lines_.emplace_back(QObject::tr(";\t  Tool Stepover: %1").arg(gcp_.getTool().stepover()));
        lines_.emplace_back(QObject::tr(";\t Feed Rate mm/s: %1").arg(gcp_.getTool().feedRate_mmPerSec()));
        lines_.emplace_back(QObject::tr(";\tTool Pass Depth: %1").arg(gcp_.getTool().passDepth()));
        lines_.emplace_back(QObject::tr(";\t          Depth: %1").arg(gcp_.getDepth()));
        lines_.emplace_back(QObject::tr(";\t           Side: %1").arg(side_[side()]));
    }
}

void File::initSave() {
    lines_.clear();

    for(bool& fl: formatFlags)
        fl = false;

    const QString format(gcp_.getTool().type() == Tool::Laser ? App::gcSettings().formatLaser() : App::gcSettings().formatMilling());
    for(size_t i = 0; i < cmdList.size(); ++i) {
        const int index = format.indexOf(cmdList[i], 0, Qt::CaseInsensitive);
        if(index != -1) {
            formatFlags[i + AlwaysG] = format[index + 1] == u'+';
            if((index + 2) < format.size())
                formatFlags[i + SpaceG] = format[index + 2] == u' ';
        }
    }

    for(QString& str: lastValues)
        str.clear();

    setFeedRate(gcp_.getTool().feedRate());
    setPlungeRate(gcp_.getTool().plungeRate());
    setSpindleSpeed(gcp_.getTool().spindleSpeed());
    setToolType(gcp_.getTool().type());
}

void File::startCurve(const QPointF& point) {
    if(toolType() == Tool::Laser) {
        lines_.emplace_back(formated({g0(), x(point.x()), y(point.y()), speed(0)})); // start xy
        //        gCodeText_.push_back(formated({ g1(), speed(spindleSpeed) }));
    } else {
        lines_.emplace_back(formated({g0(), x(point.x()), y(point.y()), speed(spindleSpeed())})); // start xy
        lines_.emplace_back(formated({g0(), z(z_ = App::project().plunge())}));                   // start z
        //        lastValues[AlwaysF].clear();
    }
}

void File::endCurve() {
    if(toolType() == Tool::Laser) {
        //
    } else {
        lines_.emplace_back(formated({g0(), z(App::project().clearence())}));
    }
}

std::vector<QList<QPolygonF>> File::normalizedCurvess(const QPointF& offset) {
    std::vector<QList<QPolygonF>> pathss;
    pathss.reserve(toolCurvess_.size());
    for(const Curves& curves: toolCurvess_) {
        pathss.emplace_back(normalizedCurves(offset, curves));
        //        pathss.push_back(toQPolygons(curves));
    }

    //    for (QList<QPolygonF>& curves : pathss)
    //        for (QPolygonF& curve : curves)
    //            curve.translate(offset);

    //    if (side_ == Bottom) {
    //        const double k = Pin::minX() + Pin::maxX();
    //        for (auto& curves : pathss) {
    //            for (auto& curve : curves) {
    //                if (toolType() != Tool::Laser)
    //                    std::reverse(curve.begin(), curve.end());
    //                for (QPointF& point : curve) {
    //                    point.rx() = -point.x() + k;
    //                }
    //            }
    //        }
    //    }

    //    for (auto& curves : pathss) {
    //        for (auto& curve : curves) {
    //            for (QPointF& point : curve) {
    //                point -= App::zero().pos();
    //            }
    //        }
    //    }

    return pathss;
}

QList<QPolygonF> File::normalizedCurves(const QPointF& offset, const Curves& paths_) {
#if 0 // FIXME
    QList<QPolygonF> curves{~(paths_.m_curves.empty() ? toolCurvess_.front() : paths_)};

    for(QPolygonF& curve: curves)
        curve.translate(offset);

    if(side_ == Bottom) {
        const double k = Gi::Pin::minX() + Gi::Pin::maxX();
        if(toolType() != Tool::Laser)
            r::for_each(curves, [](auto& curve) { std::reverse(curve.begin(), curve.end()); });
        for(QPointF& point: v::join(curves))
            point.rx() = -point.x() + k;
    }

    for(QPointF& point: v::join(curves))
        point -= App::zero().pos();

    return curves;
#else
    return {};
#endif
}

std::vector<double> File::getDepths() {
    const auto gDepth{gcp_.getDepth()};
    if(gDepth < gcp_.getTool().passDepth() || qFuzzyCompare(gDepth, gcp_.getTool().passDepth()))
        return {-gDepth - gcp_.getTool().getDepth()};

    const int count = static_cast<int>(ceil(gDepth / gcp_.getTool().passDepth()));
    const double depth = gDepth / count;
    std::vector<double> depths(count);
    for(int i = 0; i < count; ++i)
        depths[i] = (i + 1) * -depth;
    depths.back() = -gDepth - gcp_.getTool().depth();
    return depths;
}

QStringList File::saveCurve(const QPolygonF& curve, double spindleSpeed, double depth) {
    QStringList lines;
    lines.reserve(curve.size());
    bool skip = true;
    if(depth) {
        double zk = depth - z_;
        double perimetr = QLineF{curve.front(), curve.back()}.length();
        for(auto&& r: r::slide_view(curve, 2))
            perimetr += QLineF{r.front(), r.back()}.length();

        for(QPointF prevPt; const QPointF& point: curve)
            if(skip) {
                prevPt = point;
                skip = false;
            } else {
                z_ += QLineF{prevPt, point}.length() / perimetr * zk;
                // z_ = zk;
                lines.emplace_back(formated({g1(), x(point.x()), y(point.y()), z(z_), feed(feedRate()), speed(spindleSpeed)}));
                prevPt = point;
            }
    } else {
        for(const QPointF& point: curve)
            if(skip)
                skip = false;
            else
                lines.emplace_back(formated({g1(), x(point.x()), y(point.y()), feed(feedRate()), speed(spindleSpeed)}));
    }
    return lines;
}

QString File::formated(const QStringList& data) {
    QString ret;
    for(const QString& str: data) {
        const int index = indexOf(cmdList, str.front().toUpper());
        if(index != -1) {
            if(formatFlags[AlwaysG + index] || lastValues[index] != str) {
                lastValues[index] = str;
                ret += str + (formatFlags[SpaceG + index] ? u" "_s : QString{});
            }
        }
    }
    return ret.trimmed();
}

QString File::g0() { return gCode_ = G00, u"G0"_s; }

QString File::g1() { return gCode_ = G01, u"G1"_s; }

QString File::x(double val) { return u'X' + format(val); }

QString File::y(double val) { return u'Y' + format(val); }

QString File::z(double val) { return u'Z' + format(val); }

QString File::feed(double val) { return u'F' + format(val); }

QString File::speed(int val) { return u'S' + QString::number(val); }

QString File::format(double val) {
    QString str(QString::number(val, 'g', (abs(val) < 1 ? 3 : (abs(val) < 10 ? 4 : (abs(val) < 100 ? 5 : 6)))));
    if(str.contains(u'e'))
        return QString::number(val, 'f', 3);
    return str;
}

void File::write(QDataStream& stream) const {
    stream << gcp_;
    stream << pocketCurves_;
    stream << toolCurvess_;
}

void File::read(QDataStream& stream) {
    auto& gcp = *const_cast<Params*>(&gcp_);
    switch(App::project().ver()) {
    case Project::Ver_8:
    case Project::Ver_7:
    case Project::Ver_6:
    case Project::Ver_5:
    case Project::Ver_4:
        stream >> gcp;
        stream >> pocketCurves_;
        stream >> toolCurvess_;
        break;
    case Project::Ver_3: {
        //        stream >> pocketCurves_;
        //        stream >> gcp.gcType;
        //        stream >> toolCurvess_;
        //        gcp.tools.resize(1);
        //        stream >> gcp.tools.front();
        //        double depth;
        //        stream >> depth;
        //        gcp.params[Params::Depth] = depth;
    }
        [[fallthrough]];
    case Project::Ver_2:
        [[fallthrough]];
    case Project::Ver_1:;
    }
    //    stream >> *static_cast<AbstractFile*>(this);
    // _read(stream);
}

FileTree::Node* File::node() { return node_ ? node_ : node_ = new Node{this}; }

/////////////////////////////////////////////////////////////
void File::saveDrill(const QPointF& offset) {
    QPolygonF curve(normalizedCurves(offset, toolCurvess_.front()).front());

    const std::vector<double> depths(getDepths());

    for(QPointF& point: curve) {
        startCurve(point);
        size_t i = 0;
        while(true) {
            lines_.emplace_back(formated({g1(), z(depths[i]), feed(plungeRate())}));
            if(++i == depths.size())
                break;
            lines_.emplace_back(formated({g0(), z(0.0)}));
        }
        endCurve();
    }
}

void File::saveLaserPocket(const QPointF& offset) {
    saveLaserProfile(offset);
}

void File::saveMillingPocket(const QPointF& offset) {
    lines_.emplace_back(App::gcSettings().spindleOn());

    std::vector<QList<QPolygonF>> toolCurvess(normalizedCurvess(offset));

    const std::vector<double> depths(getDepths());

    for(QList<QPolygonF>& curves: toolCurvess) {
        startCurve(curves.front().front());
        for(size_t i = 0; i < depths.size(); ++i) {
            lines_.emplace_back(formated({g1(), z(depths[i]), feed(plungeRate())}));
            bool skip = true;
            for(auto& curve: curves) {
                for(QPointF& point: curve)
                    if(skip)
                        skip = false;
                    else
                        lines_.emplace_back(formated({g1(), x(point.x()), y(point.y()), feed(feedRate())}));
            }
            for(size_t j = curves.size() - 2; j != std::numeric_limits<size_t>::max() && i < depths.size() - 1; --j) {
                QPointF& point = curves[j].back();
                lines_.emplace_back(formated({g0(), x(point.x()), y(point.y())}));
            }
            if(curves.size() > 1 && i < (depths.size() - 1))
                lines_.emplace_back(formated({g0(), x(curves.front().front().x()), y(curves.front().front().y())}));
        }
        endCurve();
    }
}

void File::saveMillingProfile(const QPointF& offset) {
    //    if (gcp_.gcType == Raster) {
    //        saveMillingRaster(offset);
    //        return;
    //    }

    std::vector<QList<QPolygonF>> pathss(normalizedCurvess(offset));
    const std::vector<double> depths(getDepths());

    for(auto& curves: pathss) {
        for(size_t i{}; i < depths.size(); ++i) {
            for(qsizetype j{}; j < curves.size(); ++j) {
                QPolygonF& curve = curves[j];
                if(curve.front() == curve.last()) { // make complete depth and remove from worck
                    // startCurve(curve.front());
                    // for (auto&& depth: depths) {
                    //     lines_.emplace_back(formated({g1(), z(depth), feed(plungeRate())}));
                    //     auto sp(saveCurve(curve, spindleSpeed(), depth));
                    //     lines_.append(sp);
                    // }
                    // endCurve();
                    // curves.erase(curves.begin() + j--);
                    startCurve(curve.front());
                    for(auto&& depth: depths) {
                        // lines_.emplace_back(formated({g1(), z(depth), feed(plungeRate())}));
                        auto sp(saveCurve(curve, spindleSpeed(), depth));
                        lines_.append(sp);
                    }
                    lines_.append(saveCurve(curve, spindleSpeed())); // Проход без спирали.
                    endCurve();
                    curves.erase(curves.begin() + j--);
                } else {
                    startCurve(curve.front());
                    lines_.emplace_back(formated({g1(), z(depths[i]), feed(plungeRate())}));
                    auto sp(saveCurve(curve, spindleSpeed()));
                    lines_.append(sp);
                    endCurve();
                }
            }
        }
    }
}

void File::saveLaserProfile(const QPointF& offset) {
    lines_.emplace_back(App::gcSettings().laserDynamOn());

    std::vector<QList<QPolygonF>> pathss(normalizedCurvess(offset));

    for(auto& curves: pathss) {
        for(auto& curve: curves) {
            startCurve(curve.front());
            auto sp(saveCurve(curve, spindleSpeed()));
            lines_.append(sp);
            endCurve();
        }
    }
}

void File::saveMillingRaster(const QPointF& offset) {
    lines_.emplace_back(App::gcSettings().spindleOn());

    std::vector<QList<QPolygonF>> pathss(normalizedCurvess(offset));
    const std::vector<double> depths(getDepths());

    for(auto& curves: pathss) {
        for(size_t i = 0; i < depths.size(); ++i) {
            for(auto& curve: curves) {
                startCurve(curve.front());
                lines_.emplace_back(formated({g1(), z(depths[i]), feed(plungeRate())}));
                auto sp(saveCurve(curve, spindleSpeed()));
                lines_.append(sp);
                endCurve();
            }
        }
    }
}

void File::saveLaserHLDI(const QPointF& offset) {
    lines_.emplace_back(App::gcSettings().laserConstOn());

    std::vector<QList<QPolygonF>> pathss(normalizedCurvess(offset));

    int i = 0;

    lines_.emplace_back(formated({g0(), x(pathss.front().front().front().x()), y(pathss.front().front().front().y()), z(0.0)}));

    for(QPolygonF& curve: pathss.front()) {
        if(i++ % 2) {
            auto sp(saveCurve(curve, spindleSpeed()));
            lines_.append(sp);
        } else {
            auto sp(saveCurve(curve, 0));
            lines_.append(sp);
        }
    }
    if(pathss.size() > 1) {
        lines_.emplace_back(App::gcSettings().laserDynamOn());
        for(QPolygonF& curve: pathss.back()) {
            startCurve(curve.front());
            auto sp(saveCurve(curve, spindleSpeed()));
            lines_.append(sp);
            endCurve();
        }
    }
}

void File::createGiDrill() {
    Gi::Item* item;
    for(const auto& [_, point, _, _]: toolCurvess_.front().m_curves.front().m_vertices) {
        item = new Gi::Drill{{{point}}, gcp_.getTool().diameter(), this, gcp_.getTool().id()};
        item->setPenColorPtr(&App::settings().guiColor(GuiColors::ToolCurve));
        item->setColorPtr(&App::settings().guiColor(GuiColors::CutArea));
        itemGroup()->push_back(item);
    }
    item = new Gi::GcPath{toolCurvess_.front().m_curves.front()};
    item->setPenColorPtr(&App::settings().guiColor(GuiColors::G0));
    itemGroup()->push_back(item);
}

void File::createGiPocket() {
    Gi::Item* item;
    if(pocketCurves_.m_curves.size()) {
        //        {
        //            ClipperOffset offset(uScale);
        //            offset.AddCurves(pocketCurves_, JoinType::Round, EndType::Polygon);
        //            offset.Execute(pocketCurves_, uScale * gcp_.getToolDiameter() * 0.5);
        //        }
        item = new Gi::DataFill{pocketCurves_, nullptr};
        item->setPen(Qt::NoPen);
        item->setColorPtr(&App::settings().guiColor(GuiColors::CutArea));
        item->setAcceptHoverEvents(false);
        item->setFlag(QGraphicsItem::ItemIsSelectable, false);
        itemGroup()->push_back(item);
    }
    // TODO g0path_.reserve(toolCurvess_.size());
    size_t i = 0;
    for(const Curves& curves: toolCurvess_) {
        int k = static_cast<int>((toolCurvess_.size() > 1) ? (300.0 / (toolCurvess_.size() - 1)) * i : 0);
        debugColor.emplace_back(QSharedPointer<QColor>(new QColor{QColor::fromHsv(k, 255, 255, 255)}));

        for(const auto& curve: curves.m_curves) {
            item = new Gi::GcPath{curve, this};
            item->setPenColorPtr(&App::settings().guiColor(GuiColors::ToolCurve));
            itemGroup()->push_back(item);
        }

#if 0 // FIXME
        {
            Curves g1path;
            for(size_t j = 0; j < curves.m_curves.size() - 1; ++j)
                g1path.m_curves.push_back({curves.m_curves[j].back(), curves.m_curves[j + 1].front()});
            item = new Gi::GcPath{g1path};
            item->setPenColorPtr(&App::settings().guiColor(GuiColors::ToolCurve));
            itemGroup()->push_back(item);
        }

        if(i < toolCurvess_.size() - 1)
            g0path_.push_back({toolCurvess_[i].back().back(), toolCurvess_[++i].front().front()});
#endif
    }
    item = new Gi::GcPath{g0path_};
    item->setPenColorPtr(&App::settings().guiColor(GuiColors::G0));
    itemGroup()->push_back(item);
}

void File::createGiProfile() {
    Gi::Item* item;
    for(const Curves& curves: toolCurvess_) {
        item = new Gi::GcPath{curves, this};
        item->setPen(QPen(Qt::black, gcp_.getToolDiameter(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        item->setPenColorPtr(&App::settings().guiColor(GuiColors::CutArea));
        itemGroup()->push_back(item);
    }
#if 0 // FIXME
    size_t i = 0;
    for(const Curves& curves: toolCurvess_) {
        item = new Gi::GcPath{toolCurvess_[i], this};
        item->setPenColorPtr(&App::settings().guiColor(GuiColors::ToolCurve));
        itemGroup()->push_back(item);
        for(size_t j = 0; j < curves.size() - 1; ++j)
            g0path_.push_back({curves[j].back(), curves[j + 1].front()});
        if(i < toolCurvess_.size() - 1)
            g0path_.push_back({toolCurvess_[i].back().back(), toolCurvess_[++i].front().front()});
    }
#endif

    item = new Gi::GcPath{g0path_};
    //    item->setPen(QPen(Qt::black, 0.0)); //, Qt::DotLine, Qt::FlatCap, Qt::MiterJoin));
    item->setPenColorPtr(&App::settings().guiColor(GuiColors::G0));
    itemGroup()->push_back(item);
}

void File::createGiRaster() {
    //        int k = static_cast<int>((toolCurvess_.size() > 1) ? (300.0 / (toolCurvess_.size() - 1)) * i : 0);
    //        QColor* c = new QColor;
    //        *c = QColor::fromHsv(k, 255, 255, 255);
#if 0 // FIXME
   Gi::Item* item;
    g0path_.reserve(toolCurvess_.size());

    if(pocketCurves_.size()) {
        item = new Gi::DataFill{pocketCurves_, nullptr};
        item->setPen(QPen(Qt::black, gcp_.getToolDiameter(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        item->setPenColorPtr(&App::settings().guiColor(GuiColors::CutArea));
        item->setColorPtr(&App::settings().guiColor(GuiColors::CutArea));
        item->setAcceptHoverEvents(false);
        item->setFlag(QGraphicsItem::ItemIsSelectable, false);
        itemGroup()->push_back(item);
    } else {
        for(const Curves& curves: toolCurvess_) {
            item = new Gi::GcPath{curves, this};
            item->setPen(QPen(Qt::black, gcp_.getToolDiameter(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            item->setPenColorPtr(&App::settings().guiColor(GuiColors::CutArea));
            itemGroup()->push_back(item);
        }
    }
    size_t i = 0;

    //    for (int i {}; auto& curve : v::join(toolCurvess_)) {}

    for(const Curves& curves: toolCurvess_) {
        item = new Gi::GcPath{curves, this};
        item->setPenColorPtr(&App::settings().guiColor(GuiColors::ToolCurve));
        itemGroup()->push_back(item);
        for(size_t j = 0; j < curves.size() - 1; ++j)
            g0path_.push_back({curves[j].back(), curves[j + 1].front()});
        if(i < toolCurvess_.size() - 1)
            g0path_.push_back({toolCurvess_[i].back().back(), toolCurvess_[++i].front().front()});
    }

    item = new Gi::GcPath{g0path_};
    item->setPenColorPtr(&App::settings().guiColor(GuiColors::G0));
    itemGroup()->push_back(item);
#endif
}

void File::createGiLaser() {
#if 0 // FIXME
    Curves curves;
    curves.reserve(toolCurvess_.front().size() / 2 + 1);
    g0path_.reserve(curves.size());
    for(size_t i = 0; i < toolCurvess_.front().size(); ++i)
        if(i % 2)
            curves.push_back(toolCurvess_.front()[i]);
        else
            g0path_.push_back(toolCurvess_.front()[i]);
    if(toolCurvess_.size() > 1) {
        curves.insert(curves.end(), toolCurvess_[1].begin(), toolCurvess_[1].end());
        g0path_.push_back({toolCurvess_[0].back().back(), toolCurvess_[1].front().front()});
        for(size_t i = 0; i < toolCurvess_[1].size() - 1; ++i)
            g0path_.push_back({toolCurvess_[1][i].back(), toolCurvess_[1][i + 1].front()});
    }

    auto item = new Gi::GcPath{curves, this};
    item->setPen(QPen(Qt::black, gcp_.getToolDiameter(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    item->setPenColorPtr(&App::settings().guiColor(GuiColors::CutArea));
    itemGroup()->push_back(item);

    //    if (App::gcSettings().simplifyHldi()) {
    //        auto item = new Gi::GcPath{g0path_, this};
    //        item->setPen(QPen(Qt::black, gcp_.getToolDiameter(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    //        auto color = new QColor{App::settings().guiColor{GuiColors::G0});
    //        color->setAlpha(127);
    //        item->setPenColorPtr(color);
    //        itemGroup()->push_back(item);
    //        //        ClipperOffset offset;
    //        //        offset.AddCurves(g0path_, JoinType::Round, EndType::Round);
    //        //        offset.Execute(g0path_,uScale*gcp_.getToolDiameter());
    //        //        item = new GcCurveItem{g0path_, this};
    //        //        item->setPenColorPtr(&App::settings().guiColor(GuiColors::G0));
    //        itemGroup()->push_back(item);
    //    } else {
    item = new Gi::GcPath{curves, this};
    item->setPenColorPtr(&App::settings().guiColor(GuiColors::ToolCurve));
    itemGroup()->push_back(item);

    item = new Gi::GcPath{g0path_, this};
    item->setPenColorPtr(&App::settings().guiColor(GuiColors::G0));
    itemGroup()->push_back(item);
    //    }
#endif
}

/////////////////////////////////////////////////////////////

void findArcs(Curve /*curve*/) {
    return;
    //    if (!App::isDebug())
    //        return;
    //    auto addPoint = [](const QPointF& pos, const QColor& color = QColor(255, 255, 255)) {
    //        QGraphicsLineItem* item;
    //        item = App::grView().scene()->addLine(.0, +.1, .0, -.1, QPen(color, 0.0));
    //        item->setPos(pos);
    //        item = App::grView().scene()->addLine(+.1, .0, -.1, .0, QPen(color, 0.0));
    //        item->setPos(pos);
    //    };

    //    QPolygonF polyOfCenters;
    //    std::vector<QLineF> normals;
    //    QPointF center;
    //    QPointF beg;
    //    QPointF end;
    //    int ctr {};

    //    constexpr double centerError = 0.2;
    //    constexpr int minSegCtr = 3;

    //    struct Center {
    //        QPointF pt;
    //        int i {};
    //    };

    //    std::vector<Center> centers;

    //    CleanPolygon(curve, uScale * 0.001);
    //    QPolygonF poly = curve;
    //    for (int i {}, size { static_cast<int>(poly.size()) }; i < size; ++i) {
    //        QLineF line(QLineF(poly[i], end = poly[(i + 1) % size]).center(), poly[i]);
    //        line = line.normalVector();
    //        if (beg.isNull())
    //            beg = poly[i];
    //        //                App::grView().scene()->addLine(line, QPen(QColor(0, 255, 0), 0.0));
    //        if (normals.size()) {
    //            QPointF intersectionPoint;
    // #if (QT_VERSION >= QT_VERSION_CHECK(6, 0, 0))
    //            normals.back().intersects(line, &intersectionPoint);
    // #else
    //            normals.back().intersect(line, &intersectionPoint);
    // #endif
    //            if (polyOfCenters.size() && QLineF(polyOfCenters.back(), intersectionPoint).length() < centerError) {
    //                center += intersectionPoint;
    //                addPoint(intersectionPoint, Qt::darkGray);
    //                ++ctr;
    //                centers.emplace_back(intersectionPoint, i);
    //            } else if (ctr > minSegCtr) {
    //                center /= ctr;
    //                addPoint(center, Qt::red);
    //                double r = QLineF(center, beg).length();
    //                QRectF rect(-r, -r, +r * 2, +r * 2);

    //                App::grView().scene()->addEllipse(rect, QPen(Qt::red, 0.0), Qt::NoBrush)->setPos(center);
    //                ctr = {};
    //                center = {};
    //                beg = {};
    //                end = {};
    //            } else {
    //                ctr = {};
    //                center = {};
    //                beg = {};
    //                end = {};
    //            }
    //            polyOfCenters.push_back(intersectionPoint);
    //        }
    //        normals.emplace_back(line);
    //    }
}

} // namespace GCode
