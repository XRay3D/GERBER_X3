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
// module;

#include "myclipper.h"

#include <QPainter>

auto _ = [] { return CArea::m_accuracy = 0.001; }(); // NOTE Setup CArea

QIcon drawIcon(const Curves& curves, QColor color) {
    static std::mutex m;
    std::lock_guard l{m};

    QPainterPath painterCurve;

    for(auto&& curve: curves.m_curves)
        painterCurve.addPath(toPPath(curve));

    const QRectF rect = painterCurve.boundingRect();

    double scale = static_cast<double>(IconSize) / std::max(rect.width(), rect.height());

    double ky = rect.bottom() * scale;
    double kx = rect.left() * scale;
    if(rect.width() > rect.height())
        ky += (static_cast<double>(IconSize) - rect.height() * scale) / 2;
    else
        kx -= (static_cast<double>(IconSize) - rect.width() * scale) / 2;

    QPixmap pixmap(IconSize, IconSize);
    pixmap.fill(Qt::transparent);
    QPainter painter;
    painter.begin(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    //    painter.translate(tr);
    painter.translate(-kx, ky);
    painter.scale(scale, -scale);
    painter.drawPath(painterCurve);
    return pixmap;
}

QIcon drawDrillIcon(QColor color) {
    QPixmap pixmap(IconSize, IconSize);
    pixmap.fill(Qt::transparent);
    QPainter painter;
    painter.begin(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawEllipse(QRect(0, 0, IconSize - 1, IconSize - 1));
    return pixmap;
}

//------------------------------------------------------------------------------

QDataStream& operator<<(QDataStream& stream, const Point& pt) {
    return stream << pt.x
                  << pt.y;
}

QDataStream& operator>>(QDataStream& stream, Point& pt) {
    return stream >> pt.x
        >> pt.y;
}

QDataStream& operator<<(QDataStream& stream, const CVertex& vert) {
    return stream << vert.m_type
                  << vert.m_p
                  << vert.m_c
                  << vert.m_user_data;
}

QDataStream& operator>>(QDataStream& stream, CVertex& vert) {
    return stream >> vert.m_type
        >> vert.m_p
        >> vert.m_c
        >> vert.m_user_data;
}

//------------------------------------------------------------------------------

QPainterPath toPPath(const CCurve& curve_, std::optional<QTransform> tr) {
    if(curve_.m_vertices.size() < 2) return {};

    auto curve__ = curve_;

    if(tr) TransformCurve(curve__, *tr);

    const auto& curve = curve__.m_vertices;

    auto source = curve.front().m_p;

    QPainterPath pPath;
    pPath.moveTo(source.x, source.y);

    for(auto&& v: curve | v::drop(1)) {
        if(!v.m_type) {
            pPath.lineTo(v.m_p.x, v.m_p.y);
            source = v.m_p;
            continue;
        }

#if 1
        const Point& center = v.m_c;
        const Point& target = v.m_p;

        QLineF ls{!center, !source};
        const double r = ls.length();
        const double asource = ls.angle();
        const double atarget = ls.angleTo(QLineF{!center, !target});

        double span = atarget;
        // if(curve.size() == 3)
        //     qCritical() << asource
        //                 << atarget
        //                 << span;

        QRectF rect{
            center.x - r,
            center.y - r,
            r * 2,
            r * 2,
        };

        if(v.m_type == ccw) span = span - 360.;

        pPath.arcTo(rect, asource, span);

        source = v.m_p;
#else
        const double r = Span(v.m_p, v.m_c).Length() * 2;
        const Point& center = v.m_c;
        const Point& target = v.m_p;
        const Point p1 = source - center;
        const Point p2 = target - center;
        const double asource = std::atan2(p1.y, p1.x);
        const double atarget = std::atan2(p2.y, p2.x);

        double span = atarget - asource;

        qCritical() << qRadiansToDegrees(asource)
                    << qRadiansToDegrees(atarget)
                    << qRadiansToDegrees(span);

        if(span < -pi || (qFuzzyCompare(span, -pi) && v.m_type == ccw))
            span += 2.0 * pi;
        else if(span > pi || (qFuzzyCompare(span, pi) && v.m_type == cw))
            span -= 2.0 * pi;

        QRectF rect{
            center.x - r / 2,
            center.y - r / 2,
            r,
            r,
        };

        curve.arcTo(rect,
            qRadiansToDegrees(-asource),
            qRadiansToDegrees(-span));

        source = v.m_p;
#endif
    }
    return pPath;
}

QPainterPath toPPath(const Curves& curves) {
    if(curves.m_curves.empty()) return {};
    QPainterPath pPath(toPPath(curves.m_curves.front()));
    for(const auto& curve: curves.m_curves | v::drop(1))
        pPath.addPath(toPPath(curve));
    return pPath;
}

void print(const CCurve& curve) {
    qInfo() << "\n";
    for(auto&& v: curve.m_vertices)
        qInfo().noquote() << std::format("T{:3} EP[{:3},{:3}] C[{:3},{:3}] U{:3}",
            v.m_type,
            v.m_p.x,
            v.m_p.y,
            v.m_c.x,
            v.m_c.y,
            v.m_user_data);
}

#if 0

#include "app.h"
#include "cancelation.h"
#include "graphicsview.h"

#include "qmath.h"
#include <QElapsedTimer>
#include <QGraphicsScene>
#include <QLineF>
#include <boost/range/combine.hpp>
#include <qglobal.h>
#include <set>

#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <forward_list>

// export module myclipper;

// export namespace MC {



using namespace std::placeholders;

bool operator<(const QPointF& r, const QPointF& l) {
    return r.x() < l.x() && r.y() < l.y();
}

bool operator<(const Point& r, const Point& l) {
    return r.x < l.x && r.y < l.y;
}

template <>
struct std::hash<Point> {
    std::size_t operator()(const Point& pt) const noexcept {
        // const std::pair pair{pt.x, pt.y};
        // return std::hash<decltype(pair)>{}(pair);
        std::size_t h1 = std::hash<int64_t>{}(pt.x);
        std::size_t h2 = std::hash<int64_t>{}(pt.y);
        return h1 ^ (h2 << 1);
    }
};

using CenterKey = std::pair<Point, const void*>;

template <>
struct std::hash<CenterKey> {
    std::size_t operator()(const CenterKey& pt) const noexcept {
        // const std::pair pair{pt.x, pt.y};
        // return std::hash<decltype(pair)>{}(pair);
        std::size_t h1 = std::hash<int64_t>{}(pt.first.x);
        std::size_t h2 = std::hash<int64_t>{}(pt.first.y);
        std::size_t h3 = std::hash<const void*>{}(pt.second);
        return h1 ^ (h2 << 1) ^ (h3 << 2);
    }
};

double Length(const Point& A, const Point& B) {
    return hypot(A.x - B.x, A.y - B.y);
}

double Angle(double a, double b, double c) {
    return acos((b * b + c * c - a * a) / (2 * b * c));
}

// double c = Length(~*it, ~side);
// double aa = acos((a * a + c * c - b * b) / (2 * a * c)); // Для угла α: cos(α)
// double ab = acos((a * a + b * b - c * c) / (2 * a * b)); // Для угла β: cos(β)
// double ac = acos((b * b + c * c - a * a) / (2 * b * c)); // Для угла γ: cos(γ)
// После нахождения косинусов углов можно получить сами углы
// путём нахождения арккосинусов соответствующих значений:
// α = arccos(cos(α)), β = arccos(cos(β)), γ = arccos(cos(γ)).
// Результаты арккосинусов будут выражены в радианах,
// их можно перевести в градусы, умножив на (180/pi). 3

void TestCurves(const Curves& paths_) {
    return;
    Curves curves = paths_;
    std::set<QPointF> set;
    QPainterPath pp;
    QPainterPath ppr;
    auto const scene = App::grView().scene();

    auto test = [](auto& toErace, const Point& side, Curve::iterator it) {
        if(side == *it) {// toErace
            toErace.emplace_back(it);
            return false;
        }
        Point center = GetZ(side);
        if(center == side) return false; //"skip side"

        double a = Length(center, side) ;
        double b = Length(center, *it) ;

        if(abs(a - b) < 1e-3) {
            qWarning() << "same side" << a << b << abs(a - b);
            SetZf(*it, center);
            return true;
        }
        return false;
    };

    // fix single point arc centers
    for(auto&& curve: curves) {
        std::unordered_map<Point, std::vector<Curve::iterator>> counter;
        for(auto it = curve.begin(); it < curve.end(); ++it) counter[GetZ(*it)].emplace_back(it);

        const auto count = std::erase_if(counter, [](const auto& item) {
            const auto& [key, value] = item;
            return value.size() > 1;
        });

        auto getPrev = [&curve](Curve::iterator it) {
            size_t pos = static_cast<size_t>(std::distance(curve.begin(), it));
            return curve[--pos % curve.size()];
        };
        auto getNext = [&curve](Curve::iterator it) {
            size_t pos = static_cast<size_t>(std::distance(curve.begin(), it));
            return curve[++pos % curve.size()];
        };

        std::vector<Curve::iterator> toErace;

        qCritical() << counter.size() << count;

        for(auto it = curve.begin(); it < curve.end(); ++it) {
            if(it->z == 0 || *it == GetZ(*it))
                if(qInfo("getPrev"); !test(toErace, getPrev(it), it))
                    if(qInfo("getNext"); !test(toErace, getNext(it), it))
                        continue;
        }

        // for(auto&& [center, iters]: counter) {
        //     auto it = iters.front();
        //     if(qInfo("getPrev"); !test(getPrev(it), it))
        //         if(qInfo("getNext"); !test(getNext(it), it))
        //             continue;
        // }
        if(toErace.size())
            qCritical() << "toErace" << toErace.size();

        // break;
    }

    // std::unordered_map<CenterKey, Curve> arcs;
    for(auto&& curve: curves) {
        if(curve.empty()) continue;

        double radius{};

        size_t count = ranges::count_if(curve,
            [prevR = 0.0, center = GetZ(curve.front()), &radius](const Point& pt) mutable {
                const double r = QLineF{~center, ~pt}.length();
                radius += r;
                if(prevR == 0.0) prevR = r;
                bool fl = (center == GetZ(pt)) && (abs(prevR - r) < 1e-5);
                prevR = r;
                return fl;
            });
        bool isCircle = count == curve.size() || (count == curve.size() - 1);
        if(isCircle) {
            radius /= curve.size();
            qWarning() << count << curve.size() << radius << radius;
            auto center = ~GetZ(curve.front());
            pp.addEllipse(center, radius, radius);
        } else {
            for(auto it = curve.begin(); it < curve.end(); ++it) {
                auto&& p = *it;
                if(!p.z) continue;
                ppr.moveTo(~GetZ(p));
                ppr.lineTo(~p);
            }

            // continue;

            Point center, currPt, source, target;
            double radius{};
            auto addArc = [&]() {
                radius = Length(center, source) ;
                if(qFuzzyIsNull(radius)) return;
                QRectF arcRect{
                    ~center - QPointF{radius, radius},
                    ~center + QPointF{radius, radius}
                };
                bool isClockwise{};
                // angles
                const double asource = atan2(source.y - center.y, source.x - center.x);
                const double atarget = atan2(target.y - center.y, target.x - center.x);
                double aspan = atarget - asource;
                /**/ if(aspan < -pi || (qFuzzyCompare(aspan, -pi) && !isClockwise))
                    aspan += 2.0 * pi;
                else if(aspan > +pi || (qFuzzyCompare(aspan, -pi) && isClockwise))
                    aspan -= 2.0 * pi;
                pp.arcTo(arcRect, qRadiansToDegrees(-asource), qRadiansToDegrees(-aspan));
            };

            // enum {
            //     Inner,
            //     Corner,
            //     Source,
            //     Target,
            // };

            source = curve.front();
            for(size_t i{}; i < curve.size(); ++i) {
                if(source.z == curve[i].z) continue;
                source = curve[i];
                pp.moveTo(~source);
                for(size_t j{}, k; j <= curve.size(); ++j) {
                    currPt = curve[i % curve.size()];
                    if(!currPt.z || currPt == GetZ(currPt)) {
                        if(i - k == 1) {
                            source = currPt;
                            pp.lineTo(~source);
                        } else {
                            center = GetZ(source);
                            target = curve[(i - 1) % curve.size()];
                            addArc();
                            source = currPt;
                        }
                        k = i;
                    } else if(source.z != currPt.z) {
                        qCritical() << "arc" << (i - k);
                        pp.lineTo(~source);
                        if(i - k == 1) {
                            source = currPt;
                            pp.lineTo(~source);
                        } else {
                            center = GetZ(source);
                            target = curve[(i - 1) % curve.size()];
                            addArc();
                            source = currPt;
                        }
                        k = i;
                    }
                    ++i;
                    pp.lineTo(~source);
                }
                // break;
            }
        }
        // break;
    }

    scene->addCurve(ppr, {Qt::darkGreen, 0.0})->setZValue(std::numeric_limits<double>::max());
    scene->addCurve(pp, {Qt::white, 0.0})->setZValue(std::numeric_limits<double>::max());
    // new Gi::Debug{pp};
}



Point GetZ(const Point& dst) {
    int32_t array[2];
    memcpy(&array, &dst.z, 8);
    return {array[0], array[1]};
}

void SetZs(Point& dst) { SetZ(dst, dst); }

using limInt32 = std::numeric_limits<int32_t>;

void SetZf(Point& dst, const Point& center) {
    assert((limInt32::min() < center.x && center.x < limInt32::max()));
    assert((limInt32::min() < center.y && center.y < limInt32::max()));
    const int32_t array[]{static_cast<int32_t>(center.x), static_cast<int32_t>(center.y)};
    memcpy(&dst.z, array, 8);
}

void SetZ(Point& dst, const Point& center) {
    if(!/*~*/ dst.z) {
        assert((limInt32::min() < center.x && center.x < limInt32::max()));
        assert((limInt32::min() < center.y && center.y < limInt32::max()));
        const int32_t array[]{static_cast<int32_t>(center.x), static_cast<int32_t>(center.y)};
        memcpy(&dst.z, array, 8);
    }
}

Curve CircleCurve(double diametr, const Point& center) {
    if(qFuzzyIsNull(diametr)) return {};
    const double radius = diametr * 0.5;
    const int intSteps = App::settings().clpCircleSegments(radius );
    Curve polygon(intSteps);
    for(int i{}; auto&& pt: polygon) {
        pt = Point{
                 cos(i * 2 * pi / intSteps) * radius,
                 sin(i * 2 * pi / intSteps) * radius,
             }
            + center;
        ++i;
    };
    r::for_each(polygon, std::bind(&SetZ, _1, center));
    return polygon;
}

Curve RectangleCurve(double width, double height, const Point& center) {
    const double halfWidth = width * 0.5;
    const double halfHeight = height * 0.5;
    Curve polygon{
        {-halfWidth + center.x, +halfHeight + center.y},
        {-halfWidth + center.x, -halfHeight + center.y},
        {+halfWidth + center.x, -halfHeight + center.y},
        {+halfWidth + center.x, +halfHeight + center.y},
        // {-halfWidth + center.x, +halfHeight + center.y},
    };
    r::for_each(polygon, &SetZs);
    // if(Area(polygon) < 0.0) ReverseCurve(polygon);
    return polygon;
}

void RotateCurve(Curve& polygon, double angle, const Point& center) {
    const bool fl = Area(polygon) < 0;
    for(Point& pt: polygon) {
        const double dAangle = qDegreesToRadians(angle - Angle(center, pt));
        const double length = distTo(center, pt);
        pt = Point{cos(dAangle) * length, sin(dAangle) * length};
        pt.x += center.x;
        pt.y += center.y;
    }
    if(fl != (Area(polygon) < 0))
        ReverseCurve(polygon);
}

Curve& TranslateCurve(Curve& curve, const Point& pos) {
    if(pos.x || pos.y)
        for(auto& pt: curve) {
            pt.x += pos.x;
            pt.y += pos.y;
            SetZf(pt, GetZ(pt) + pos);
        }
    return curve;
}

Curves& TranslateCurves(Curves& curves, const Point& pos) {
    r::for_each(curves, std::bind(&TranslateCurve, _1, pos));
    return curves;
}

double Perimeter(const Curve& curve) {
    double p = 0.0;
    for(size_t i = 0, j = curve.size() - 1; i < curve.size(); ++i) {
        double x = curve[j].x - curve[i].x;
        double y = curve[j].y - curve[i].y;
        p += x * x + y * y;
        j = i;
    }
    return sqrt(p);
}

void mergeSegments(Curves& curves, double glue) {
    size_t size;
    do {
        size = curves.size();
        for(size_t i = 0; i < curves.size(); ++i) {
            if(i >= curves.size()) break;
            auto& pi = curves[i];
            for(size_t j = 0; j < curves.size(); ++j) {
                if(i == j) continue;
                if(i >= curves.size()) break;
                auto& pj = curves[j];
                Point pib = pi.back();
                Point pjf = pj.front();
                if(pib == pjf) {
                    pi.insert(pi.end(), ++pj.begin(), pj.end());
                    curves.erase(curves.begin() + j--);
                    continue;
                }
                Point pif = pi.front();
                Point pjb = pj.back();
                if(pif == pjb) {
                    pj.insert(pj.end(), ++pi.begin(), pi.end());
                    curves.erase(curves.begin() + i--);
                    break;
                }
                if(pib == pjb) {
                    ReverseCurve(pj);
                    pi.insert(pi.end(), ++pj.begin(), pj.end());
                    curves.erase(curves.begin() + j--);
                    continue;
                }
            }
        }
    } while(size != curves.size());
    if(qFuzzyIsNull(glue)) return;
    do {
        size = curves.size();
        for(size_t i = 0; i < curves.size(); ++i) {
            if(i >= curves.size()) break;
            auto& pi = curves[i];
            for(size_t j = 0; j < curves.size(); ++j) {
                auto& pj = curves[j];
                if(i == j) continue;
                if(i >= curves.size()) break;
                Point pib = pi.back();
                Point pjf = pj.front();
                if(distTo(pib, pjf) < glue) {
                    pi.insert(pi.end(), ++pj.begin(), pj.end());
                    curves.erase(curves.begin() + j--);
                    continue;
                }
                Point pif = pi.front();
                Point pjb = pj.back();
                if(distTo(pif, pjb) < glue) {
                    pj.insert(pj.end(), ++pi.begin(), pi.end());
                    curves.erase(curves.begin() + i--);
                    break;
                }
                if(distTo(pib, pjb) < glue) {
                    ReverseCurve(pj);
                    pi.insert(pi.end(), ++pj.begin(), pj.end());
                    curves.erase(curves.begin() + j--);
                    continue;
                }
            }
        }
    } while(size != curves.size());
}
#if 0
void mergeCurves(Curves& curves, const double dist) {
    //    msg = tr("Merge Curves");
    size_t max;
    do {
        max = curves.size();
        for(size_t i = 0; i < curves.size(); ++i) {
            ProgressCancel::setMax(max);
            ProgressCancel::setCurrent(max - curves.size());
            throwIfCancel();
            auto& pi = curves[i];
            for(size_t j = i + 1; j < curves.size(); ++j) {
                if(i == j) continue;
                auto& pj = curves[j];
                /*  */ if(pi.front() == pj.front()) {
                    ReverseCurve(pj);
                    pj.insert(pj.end(), ++pi.begin(), pi.end()); // pj.append(pi.mid(1));
                    curves.erase(curves.begin() + i--);            // curves.remove(i--);
                    break;
                } else if(pi.back() == pj.back()) {
                    ReverseCurve(pj);
                    pi.insert(pi.end(), ++pj.begin(), pj.end()); // pi.append(pj.mid(1));
                    curves.erase(curves.begin() + j--);            // curves.remove(j--);
                    break;
                } else if(pi.front() == pj.back()) {
                    pj.insert(pj.end(), ++pi.begin(), pi.end()); // pj.append(pi.mid(1));
                    curves.erase(curves.begin() + i--);            // curves.remove(i--);
                    break;
                } else if(pj.front() == pi.back()) {
                    pi.insert(pi.end(), ++pj.begin(), pj.end()); // pi.append(pj.mid(1));
                    curves.erase(curves.begin() + j--);            // curves.remove(j--);
                    break;
                } else if(dist != 0.0) {
                    /*  */ if(distTo(pi.back(), pj.back()) < dist) {
                        ReverseCurve(pj);
                        pi.insert(pi.end(), ++pj.begin(), pi.end()); // pi.append(pj.mid(1));
                        curves.erase(curves.begin() + j--);            // curves.remove(j--);
                        break;                                       //
                    } else if(distTo(pi.back(), pj.front()) < dist) {
                        pi.insert(pi.end(), ++pj.begin(), pi.end()); // pi.append(pj.mid(1));
                        curves.erase(curves.begin() + j--);            // curves.remove(j--);
                        break;                                       //
                    } else if(distTo(pi.front(), pj.back()) < dist) {
                        pj.insert(pj.end(), ++pi.begin(), pj.end()); // pj.append(pi.mid(1));
                        curves.erase(curves.begin() + i--);            // curves.remove(i--);
                        break;
                    } else if(distTo(pi.front(), pj.front()) < dist) {
                        ReverseCurve(pj);
                        pj.insert(pj.end(), ++pi.begin(), pj.end()); // pj.append(pi.mid(1));
                        curves.erase(curves.begin() + i--);            // curves.remove(i--);
                        break;
                    }
                }
            }
        }
    } while(max != curves.size());
}
#endif

Curves& normalize(Curves& curves) {
    PolyTree polyTree;
    Clipper clipper;
    clipper.AddSubject(curves); //    clipper.AddCurves(curves, CurveType::Subject, true);
    Rect r(GetBounds(curves));
    Curve outer = {
        Point(r.left - uScale, r.top - uScale),
        Point(r.right + uScale, r.top - uScale),
        Point(r.right + uScale, r.bottom + uScale),
        Point(r.left - uScale, r.bottom + uScale),
    };
    // ReverseCurve(outer);
    clipper.AddSubject({outer}); //      clipper.AddCurve(outer, CurveType::Subject, true);
    clipper.Execute(ClipType::Difference, FillRule::EvenOdd, curves);
    curves.erase(curves.begin());
    ReverseCurves(curves);
    //    /****************************/
    //    std::function<void(PolyTree*)> grouping = [&grouping](PolyTree* node) {
    //         Curves curves;

    //        if (node->IsHole()) {
    //            Curve& curve = node->Polygon();
    //            curves.push_back(curve);
    //            for (size_t i = 0, end = node->Count(); i < end; ++i) {
    //                curve = node->Childs[i]->Polygon();
    //                curves.push_back(curve);
    //            }
    //            groupedPss.push_back(curves);
    //        }
    //        for (size_t i = 0, end = node->Count(); i < end; ++i)
    //            grouping(node->Childs[i], group);
    //    };
    //    /*********************************/
    //    groupedPss.clear();
    //    grouping(polyTree.GetFirst(), group);

    //    if (group == Grouping::Cutoff) {
    //        if (groupedPss.size() > 1 && groupedPss.front().size() == 2)
    //            groupedPss.erase(groupedPss.begin());
    //    }

    return curves;
}

template <typename T>
struct span {
    size_t w{}, h{};
    T& val;
    span(T& val, size_t w, size_t h)
        : w{w}
        , h{h}
        , val{val} {}
    auto operator[](size_t i) {
        return std::span{val.begin() + i * h, h};
    }
    auto operator[](size_t i) const {
        return std::span{val.begin() + i * h, h};
    }
};

void reductionOfDistance(Curve& curve, Point point) {
    if(point.x == 0 && point.y == 0) point = curve.front();
    // sort by distance

    std::vector<double> data(curve.size() * curve.size());
    span matrix{data, curve.size(), curve.size()};

    for(size_t x{}; x < curve.size(); ++x)
        for(size_t y{x + 1}; y < curve.size(); ++y)
            matrix[x][y] = distTo(curve[x], curve[y]);

    size_t counter = 0;
    while(counter < curve.size()) {
        size_t selector = 0;
        double length = std::numeric_limits<double>::max();
        for(size_t i = counter, end = curve.size(); i < end; ++i) {
            double length2 = distTo(point, curve[i]);
            if(length > length2) {
                length = length2;
                selector = i;
            }
        }
        qSwap(curve[counter], curve[selector]);
        point = curve[counter++];
    }

    {
        double dist{};
        auto data = curve.data();
        for(size_t i{1}; i < curve.size(); ++i) {
            double tmp = distTo(*data, *(data + 1));
            dist += tmp;
            ++data;
        }

        data = curve.data();
        for(size_t i{0}; i < curve.size(); ++i) {
            for(size_t j{i + 1}; j < curve.size(); ++j) {
                double tmp = distTo(data[i], data[j]) ;
                qCritical() << "dist" << tmp << i << ~data[i] << j << ~data[j];
            }
        }

        qCritical() << "length =" << dist ;
    }
}

Curve arc(const Point& center, double radius, double start, double stop, int interpolation) {
    enum {// interpolation
        Linear = 1,
        ClockwiseCircular = 2,
        CounterClockwiseCircular = 3
    };
    const double da_sign[4] = {0, 0, -1.0, +1.0};
    Curve points;

    const int intSteps = App::settings().clpCircleSegments(radius ); // MinStepsPerCircle;

    /**/ if(interpolation == ClockwiseCircular && stop >= start)
        stop -= 2.0 * pi;
    else if(interpolation == CounterClockwiseCircular && stop <= start)
        stop += 2.0 * pi;

    double angle = std::abs(stop - start);
    double steps = std::max(static_cast<int>(ceil(angle / (2.0 * pi) * intSteps)), 2);
    double delta_angle = da_sign[interpolation] * angle * 1.0 / steps;
    for(int i = 0; i < steps; i++) {
        double theta = start + delta_angle * (i + 1);
        SetZ(points.emplace_back(
                 center.x + radius * cos(theta),
                 center.y + radius * sin(theta)),
            center);
    }

    return points;
}

Curve arc(Point p1, Point p2, Point center, int interpolation) {
    double radius = sqrt(pow((center.x - p1.x), 2) + pow((center.y - p1.y), 2));
    double start = atan2(p1.y - center.y, p1.x - center.x);
    double stop = atan2(p2.y - center.y, p2.x - center.x);
    return arc(center, radius, start, stop, interpolation);
}

void mergeCurves(Curves& curves, const double maxDist) {
    qDebug(__FUNCTION__);

    size_t max;

    auto append = [&](size_t& i, size_t& j) {
        curves[i] += curves[j] | skipFront; // curves[i].append(curves[j].mid(1));
        curves -= j--;                     // curves.remove(j--;
    };

    do {
        max = curves.size();
        for(size_t i{}; i < curves.size(); ++i) {
            ProgressCancel::setMax(max);
            ProgressCancel::setCurrent(max - curves.size());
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
#if 0
void markPolyTreeDByNesting(PolyTree& polynode) {
    qDebug(__FUNCTION__);

    int nestCtr{};
    nesting.clear();
    std::function<int(PolyTree&)> sorter = [&sorter, &nestCtr](PolyTree& polynode) {
        ++nestCtr;
        for(auto&& node: polynode)
            sorter(*node);
        return nesting[&polynode] = nestCtr--;
    };
    sorter(polynode);
}

void sortPolyTreeByNesting(PolyTree& polynode) {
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
            size_t i = polynode.Count();
            auto it_ = polynode.end();                                         // std::reverse_iterator(polynode);
            auto it = *reinterpret_cast<CL2::PolyCurve64List::iterator*>(&it_); // FIXME очень грязный хак
            for(auto&& [nest, nodes]: map)
                for(auto&& node: nodes)
                    *(--it) = std::move(node);
            return std::max(nestCtr--, map.begin()->first);
        }
    };
    sorter(polynode);
}

Curvess stacking(Curves& curves) {
    qDebug(__FUNCTION__);

    if(curves.empty()) return {};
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

    Curvess returnPss;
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

    std::function<void(PolyTree*, bool)> stacker = [&stacker, &rotateDiest, &returnPss](PolyTree* node, bool newCurves) {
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
}

// Curvess& groupedCurves(Grouping group, int32_t offset, bool skipFrame) {
//     PolyTree polyTree;
//     {
//         Timer t("Union EvenOdd");
//         Clipper clipper;
//         clipper.AddSubject(closedSrcCurves);
//         clipper.AddSubject({boundOfCurves(closedSrcCurves, offset)});
//         clipper.Execute(ClipType::Union, FillRule::EvenOdd, polyTree);
//     }
//     groupedPss.clear();
//     {
//         Timer t("grouping");
//         grouping(group, polyTree.Count() == 1 ? *polyTree[0] : polyTree);
//     }
//     if(skipFrame == false
//         && group == Grouping::Cutoff
//         && groupedPss.size() > 2
//         && groupedPss.front().size() == 2)
//         groupedPss.erase(groupedPss.begin());
//     return groupedPss;
// }

// void grouping(Grouping group, PolyTree& node) {

//     if((group == Grouping::Cutoff) ^ node.IsHole()) {
//         Curves curves;
//         curves.reserve(node.Count() + 1);
//         curves.emplace_back(std::move(node.Polygon()));
//         for(auto&& child: node)
//             curves.emplace_back(std::move(child->Polygon()));
//         groupedPss.emplace_back(std::move(curves));
//     }
//     for(auto&& child: node)
//         grouping(group, *child);
// }

#endif

Curve boundOfCurves(const Curves& curves, /*Point::Type*/ int32_t k) {
    Rect rect(GetBounds(curves));
    rect.bottom += k;
    rect.left -= k;
    rect.right += k;
    rect.top -= k;
    // dbgCurves({rect.AsCurve()}, "boundOfCurves", Qt::magenta);
    return rect.AsCurve();
}

Curves& sortB(Curves& src, Point startPt) {
    qDebug(__FUNCTION__);
    // Point startPt{~(App::home().pos() + App::zero().pos())};
    for(size_t firstIdx{}; firstIdx < src.size(); ++firstIdx) {
        size_t swapIdx = firstIdx;
        double destLen = std::numeric_limits<double>::max();
        for(size_t secondIdx = firstIdx; secondIdx < src.size(); ++secondIdx) {
            const double length = distTo(startPt, src[secondIdx].front());
            if(destLen > length) {
                destLen = length;
                swapIdx = secondIdx;
            }
        }
        startPt = src[swapIdx].back();
        if(swapIdx != firstIdx)
            std::swap(src[firstIdx], src[swapIdx]);
    }
    return src;
}

Curvess& sortBeginEnd(Curvess& src, Point startPt) {
    qDebug(__FUNCTION__);

    // Point startPt{~(App::home().pos() + App::zero().pos())};
    for(size_t firstIdx{}; firstIdx < src.size(); ++firstIdx) {
        size_t swapIdx = firstIdx;
        double destLen = std::numeric_limits<double>::max();
        bool reverse{};
        for(size_t secondIdx = firstIdx; secondIdx < src.size(); ++secondIdx) {
            const double lenFirst = distTo(startPt, src[secondIdx].front().front());
            const double lenLast = distTo(startPt, src[secondIdx].back().back());
            if(lenFirst < lenLast) {
                if(destLen > lenFirst) {
                    destLen = lenFirst;
                    swapIdx = secondIdx;
                    reverse = false;
                }
            } else if(destLen > lenLast) {
                destLen = lenLast;
                swapIdx = secondIdx;
                reverse = true;
            }
        }
        //        if (reverse)
        //            std::reverse(src[swapIdx].begin(), src[swapIdx].end());
        //        startPt = src[swapIdx].back().back();
        if(swapIdx != firstIdx && !reverse) {
            startPt = src[swapIdx].back().back();
            std::swap(src[firstIdx], src[swapIdx]);
        }
    }
    return src;
}

Curves& sortBeginEnd(Curves& src, Point startPt) {
    qDebug(__FUNCTION__);

    // Point startPt{~(App::home().pos() + App::zero().pos())};
    for(size_t firstIdx{}; firstIdx < src.size(); ++firstIdx) {

        size_t swapIdx = firstIdx;
        double destLen = std::numeric_limits<double>::max();
        bool reverse{};
        for(size_t secondIdx = firstIdx; secondIdx < src.size(); ++secondIdx) {
            const double lenFirst = distTo(startPt, src[secondIdx].front());
            const double lenLast = distTo(startPt, src[secondIdx].back());
            if(lenFirst < lenLast) {
                if(destLen > lenFirst) {
                    destLen = lenFirst;
                    swapIdx = secondIdx;
                    reverse = false;
                }
            } else if(destLen > lenLast) {
                destLen = lenLast;
                swapIdx = secondIdx;
                reverse = true;
            }
            if(qFuzzyIsNull(destLen))
                break;
        }
        if(reverse)
            ReverseCurve(src[swapIdx]);
        startPt = src[swapIdx].back();
        if(swapIdx != firstIdx)
            std::swap(src[firstIdx], src[swapIdx]);
    }
    return src;
}

Curvess& sortB(Curvess& src, Point startPt) {
    qDebug(__FUNCTION__);

    // Point startPt{~(App::home().pos() + App::zero().pos())};
    for(size_t i{}; i < src.size(); ++i)
        if(src[i].empty())
            src.erase(src.begin() + i--);
    for(size_t firstIdx{}; firstIdx < src.size(); ++firstIdx) {
        size_t swapIdx = firstIdx;
        double destLen = std::numeric_limits<double>::max();
        for(size_t secondIdx = firstIdx; secondIdx < src.size(); ++secondIdx) {
            const double length = distTo(startPt, src[secondIdx].front().front());
            if(destLen > length) {
                destLen = length;
                swapIdx = secondIdx;
            }
        }
        startPt = src[swapIdx].back().back();
        if(swapIdx != firstIdx)
            std::swap(src[firstIdx], src[swapIdx]);
    }
    return src;
}

// } // namespace MC
#endif

CCurve& TransformCurve(CCurve& curve, const QTransform& tr) {
    qInfo() << tr;

    if(tr.isIdentity()) return curve;

    for(auto& v: curve.m_vertices) {
        if(v.m_type) v.m_c = !tr.map(!v.m_c);
        v.m_p = !tr.map(!v.m_p);
    }

    if((tr.m11() < .0) ^ (tr.m22() < .0))
        for(auto&& v: curve.m_vertices) v.m_type = -v.m_type;

    return curve;
}

Curves& ReverseCurves(Curves& curves) {
    r::for_each(curves.m_curves, &CCurve::Reverse);
    return curves;
}

CCurve& TranslateCurve(CCurve& curve, const Point& pos) {
    if(!qFuzzyIsNull(pos.length()))
        for(auto& pt: curve.m_vertices) {
            pt.m_c += pos;
            pt.m_p += pos;
        }
    return curve;
}

void RotateCurve(CCurve& curve, double angle, const Point& center) {
    // const bool fl = curve.GetArea() < 0;

    auto rot = [center, angle](Point& pt) {
        pt.Rotate(qDegreesToRadians(angle));
        pt += center;
    };

    for(auto&& pt: curve.m_vertices) {
        if(pt.m_type) (rot(pt.m_c));
        rot(pt.m_p);
    }

    // if(fl != (curve.GetArea() < 0))
    //     curve.Reverse();
}
