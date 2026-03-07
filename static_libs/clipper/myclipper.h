/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2025                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2025                                          *
 * License:                                                                     *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

// #include "cancelation.h"
#include "clipper.hpp"

// #include "clipper.hpp"
#include <Area.h>
#include <Curve.h>

#include <QDebug>
#include <QIcon>
#include <QPainterPath>
#include <QPolygonF>
#include <numbers>
#include <ranges>

constexpr auto sqrt1_2 = std::numbers::sqrt2 * 0.5;
constexpr auto two_pi = std::numbers::pi * 2;

using namespace Qt::Literals;
namespace r = std ::ranges;
namespace v = std ::views;

using std::numbers::pi;

enum {
    IconSize = 24
};

enum {
    line = 0,
    ccw = 1,
    cw = -1,
};

//------------------------------------------------------------------------------

using Path = ClipperLib::Path;
using Paths = ClipperLib::Paths;
using PolyTree = ClipperLib::PolyTree;
using Pathss = std::vector<Paths>;

using cPoint = ClipperLib::IntPoint;

//------------------------------------------------------------------------------

template <typename T> concept Arithmetic = std::is_arithmetic_v<T>;
inline cPoint& operator*=(cPoint& pt, Arithmetic auto v) {
    return pt.X *= v, pt.Y *= v, pt;
}

static constexpr auto uScale{100'000};
static constexpr auto dScale{1. / uScale};

inline constexpr cPoint operator~(const QPointF& pt) noexcept {
    return {static_cast<ClipperLib::cInt>(pt.x() * uScale), static_cast<ClipperLib::cInt>(pt.y() * uScale)};
}

inline constexpr QPointF operator~(const cPoint& pt) noexcept {
    return {static_cast<double>(pt.X) * dScale, static_cast<double>(pt.Y) * dScale};
}

inline constexpr QPointF operator!(const Point& pt) noexcept {
    return reinterpret_cast<const QPointF&>(pt);
}

inline constexpr Point operator!(const QPointF& pt) noexcept {
    return reinterpret_cast<const Point&>(pt);
}

template <typename T>
struct Caster {
    const T& val;
    template <typename To>
    operator To() const { return static_cast<const To>(val); }
};

#define TRANSFORM(FROM, TO)                                           \
    inline TO operator~(const FROM& val) {                            \
        auto it = v::transform(val, [](auto&& val) { return ~val; }); \
        TO ret;                                                       \
        ret.reserve(Caster{val.size()});                              \
        r::move(it, std::back_inserter(ret));                         \
        return ret;                                                   \
    }

TRANSFORM(QPolygonF, Path)
TRANSFORM(Path, QPolygonF)

TRANSFORM(QList<QPolygonF>, Paths)
TRANSFORM(Paths, QList<QPolygonF>)

#undef TRANSFORM

//------------------------------------------------------------------------------

struct Curve : CCurve {
    using CCurve::CCurve;

    Curve(std::initializer_list<Point> points) {
        m_vertices.assign_range(points);
    }

    Curve(std::span<const Point> points) {
        m_vertices.assign_range(points);
    }

    Curve(r::range auto points)
        requires std::convertible_to<r::range_value_t<decltype(points)>, CVertex>
    {
        m_vertices.assign_range(points);
    }

    auto begin() { return m_vertices.begin(); }
    auto end() { return m_vertices.end(); }

    auto begin() const { return m_vertices.begin(); }
    auto end() const { return m_vertices.end(); }

    auto size() const { return m_vertices.size(); }
    auto empty() const { return m_vertices.empty(); }

    auto front() const { return m_vertices.front(); }
    auto back() const { return m_vertices.back(); }

    void clear() { m_vertices.clear(); }

    template <typename... Args>
    decltype(auto) emplace_back(Args&&... args) {
        return m_vertices.emplace_back(std::forward<Args>(args)...);
    }

    template <r::range Range>
    void append_range(Range&& range) {
        return m_vertices.append_range(std::forward<Range>(range));
    }
};

using Curves = CArea;
using Curvess = std::list<CArea>;

QDataStream& operator<<(QDataStream& stream, const CVertex& vert);
QDataStream& operator>>(QDataStream& stream, CVertex& vert);

QDataStream& operator<<(QDataStream& stream, const Point& pt);
QDataStream& operator>>(QDataStream& stream, Point& pt);

inline QDataStream& operator<<(QDataStream& stream, const CCurve& curve) {
    stream << static_cast<qsizetype>(curve.m_vertices.size());
    for(auto&& vert: curve.m_vertices) stream << vert;
    return stream;
}

inline QDataStream& operator>>(QDataStream& stream, CCurve& curve) {
    size_t size{};
    stream >> reinterpret_cast<qsizetype&>(size);
    curve.m_vertices.resize(size);
    for(auto&& vert: curve.m_vertices) stream >> vert;
    return stream;
}

inline QDataStream& operator<<(QDataStream& stream, const CArea& area) {
    stream << static_cast<qsizetype>(area.m_curves.size());
    for(auto&& curve: area.m_curves) stream << curve;
    return stream;
}

inline QDataStream& operator>>(QDataStream& stream, CArea& area) {
    size_t size{};
    stream >> reinterpret_cast<qsizetype&>(size);
    area.m_curves.resize(size);
    for(auto&& curve: area.m_curves) stream >> curve;
    return stream;
}

template <typename T>
inline QDataStream& operator<<(QDataStream& stream, const std::list<T>& area) {
    stream << static_cast<qsizetype>(area.size());
    for(auto&& curve: area) stream << curve;
    return stream;
}

template <typename T>
inline QDataStream& operator>>(QDataStream& stream, std::list<T>& area) {
    size_t size{};
    stream >> reinterpret_cast<qsizetype&>(size);
    area.resize(size);
    for(auto&& curve: area) stream >> curve;
    return stream;
}

inline QDebug operator<<(QDebug dbg, const Point& p) {
    return dbg << "Point(" << p.x << ", " << p.y << ")";
}

inline Point& operator*=(Point& lp, double val) noexcept { return lp.x *= val, lp.y *= val, lp; }
inline Point& operator+=(Point& lp, double val) noexcept { return lp.x += val, lp.y += val, lp; }
inline Point& operator-=(Point& lp, double val) noexcept { return lp.x -= val, lp.y -= val, lp; }
inline Point& operator/=(Point& lp, double val) noexcept { return lp.x /= val, lp.y /= val, lp; }

inline Point& operator*=(Point& lp, const Point& rp) noexcept { return lp.x *= rp.x, lp.y *= rp.y, lp; }
inline Point& operator+=(Point& lp, const Point& rp) noexcept { return lp.x += rp.x, lp.y += rp.y, lp; }
inline Point& operator-=(Point& lp, const Point& rp) noexcept { return lp.x -= rp.x, lp.y -= rp.y, lp; }
inline Point& operator/=(Point& lp, const Point& rp) noexcept { return lp.x /= rp.x, lp.y /= rp.y, lp; }

inline CVertex operator*=(CVertex vx, double val) noexcept { return vx.m_c * val, vx.m_p *= val, vx; }

//------------------------------------------------------------------------------

QDataStream& operator<<(QDataStream& stream, const cPoint& pt);
QDataStream& operator>>(QDataStream& stream, cPoint& pt);
inline QDebug operator<<(QDebug d, const cPoint& p) {
    return d << "cPoint(" << p.X << ", " << p.Y << ")";
}

//------------------------------------------------------------------------------

QIcon drawIcon(const Paths& paths, QColor color = Qt::black);
QIcon drawDrillIcon(QColor color = Qt::black);
//------------------------------------------------------------------------------

QPainterPath toPath(const CCurve& curve);
QPainterPath toPath(const Curves& curves);

void print(const Curve& curve);

constexpr double angleTo(const Point& pt1, const Point& pt2) noexcept {
    const Point d = pt2 - pt1;
    const double theta = atan2(-d.y, d.x) * 360.0 / (pi * 2);
    const double theta_normalized = theta < 0 ? theta + 360 : theta;
    if(qFuzzyCompare(theta_normalized, double(360)))
        return 0.0;
    else
        return theta_normalized;
}

//------------------------------------------------------------------------------

inline Curve CircleCurve(double diametr, const Point& center = {}) {
    Curve curve;
    Point pt = center;
    pt.x -= diametr / 2;
    curve.emplace_back(ccw, pt, center);
    pt.x += diametr;
    curve.emplace_back(ccw, pt, center);
    pt.x -= diametr;
    curve.emplace_back(ccw, pt, center);
    return curve;
}

inline Curve RectangleCurve(double width, double height, const Point& center = {}) {
    const double halfWidth = width * 0.5;
    const double halfHeight = height * 0.5;
    Curve curve{
        Point{-halfWidth + center.x, +halfHeight + center.y},
        Point{-halfWidth + center.x, -halfHeight + center.y},
        Point{+halfWidth + center.x, -halfHeight + center.y},
        Point{+halfWidth + center.x, +halfHeight + center.y},
        Point{-halfWidth + center.x, +halfHeight + center.y},
    };
    return curve;
}

//------------------------------------------------------------------------------

inline Curves& ReverseCurves(Curves& paths) {
    r::for_each(paths.m_curves, &CCurve::Reverse);
    return paths;
}

inline CCurve& TranslateCurve(CCurve& curve, const Point& pos = {}) {
    if(!qFuzzyIsNull(pos.length()))
        for(auto& pt: curve.m_vertices) {
            pt.m_c += pos;
            pt.m_p += pos;
        }
    return curve;
}

inline void RotateCurve(CCurve& polygon, double angle, const Point& center = {}) {
    const bool fl = polygon.GetArea() < 0;

    auto rot = [center, angle](Point& pt) {
        pt.Rotate(qDegreesToRadians(angle));
        pt += center;
    };

    for(auto&& pt: polygon.m_vertices) {
        if(pt.m_type) (rot(pt.m_c));
        rot(pt.m_p);
    }

    if(fl != (polygon.GetArea() < 0))
        polygon.Reverse();
}

//------------------------------------------------------------------------------

inline Path RectanglePath([[maybe_unused]] double width,
    [[maybe_unused]] double height,
    [[maybe_unused]] const cPoint& center) { return qWarning("TODO"), Path{}; }
inline Path& TranslatePath([[maybe_unused]] Path& path,
    [[maybe_unused]] const auto& pos) { return qWarning("TODO"), path; }
inline Paths& TranslatePaths([[maybe_unused]] Paths& path,
    [[maybe_unused]] const auto& pos) { return qWarning("TODO"), path; }
inline double Perimeter([[maybe_unused]] const Path& path) { return qWarning("TODO"), 0; }
inline void RotatePath([[maybe_unused]] Path& polygon,
    [[maybe_unused]] double angle,
    [[maybe_unused]] const Point& center) { qWarning("TODO"); }

inline Path CirclePath([[maybe_unused]] double diametr,
    [[maybe_unused]] const cPoint& center = {}) { return qWarning("TODO"), Path{}; }
inline void RotatePath([[maybe_unused]] Path& polygon,
    [[maybe_unused]] double angle,
    [[maybe_unused]] const cPoint& center = {}) { qWarning("TODO"); }
#if 0

namespace CL2 = ClipperLib;

// type
using Clipper = ClipperLib::Clipper;
// using ClipperOffset = ClipperLib::ClipperOffset;

using cPoint = ClipperLib::IntPoint;

using Path = ClipperLib::Path64;
using Paths = ClipperLib::Paths;
using Pathss = std::vector<Paths>;

using PolyTree = ClipperLib::PolyTree;
using Rect = ClipperLib::IntRect;

// func
using ClipperLib::Area;
using ClipperLib::GetBounds;
using ClipperLib::InflatePaths;
using ClipperLib::PointInPolygon;

// enum
using ClipperLib::ClipType;
using ClipperLib::EndType;
using ClipperLib::FillRule;
using ClipperLib::JoinType;
using ClipperLib::PathType;
using ClipperLib::PointInPolygonResult;

using CT = ClipperLib::ClipType;
using ET = ClipperLib::EndType;
using FR = ClipperLib::FillRule;
using JT = ClipperLib::JoinType;
using PT = ClipperLib::PathType;
using PIPResult = ClipperLib::PointInPolygonResult;

Q_DECLARE_METATYPE(cPoint)

void TestPaths(const Paths& paths);

cPoint GetZ(const cPoint& dst);
void SetZ(cPoint& dst, const cPoint& center);
void SetZf(cPoint& dst, const cPoint& center);
void SetZs(cPoint& dst);

double Perimeter(const Path& path);

Path CirclePath(double diametr, const cPoint& center = cPoint{});

Path RectanglePath(double width, double height, const cPoint& center = cPoint{});

void RotatePath(Path& polygon, double angle, const cPoint& center = cPoint{});

Path& TranslatePath(Path& path, const cPoint& pos);
Paths& TranslatePaths(Paths& path, const cPoint& pos);

void mergeSegments(Paths& paths, double glue = 0.0);

/////////////////////////////////////////////////
/// \brief склеивает пути при совпадении конечных точек
/// \param paths - пути
/// \param maxDist - максимальное расстояние между конечными точками
void mergePaths(Paths& paths, const double dist = 0.0);



Paths& normalize(Paths& paths);

inline constexpr auto skipFront = v::drop(1);
inline constexpr auto reverse = v::reverse;

//------------------------------------------------------------------------------

inline Paths Inflate(const Paths& paths, double delta, JoinType jt, EndType et, double miterLimit = 2.0, double arcTolerance = 0.0) {
    return InflatePaths(paths, delta * 0.5, jt, et, miterLimit, arcTolerance);
};

inline Paths InflateRoundPolygon(const Paths& paths, double delta, double miterLimit = 2.0, double arcTolerance = 0.0) {
    return InflatePaths(paths, delta * 0.5, JoinType::Round, EndType::Polygon, miterLimit, arcTolerance);
};

inline Paths InflateMiterPolygon(const Paths& paths, double delta, double miterLimit = 2.0, double arcTolerance = 0.0) {
    return InflatePaths(paths, delta * 0.5, JoinType::Miter, EndType::Polygon, miterLimit, arcTolerance);
};

template <typename T>
inline void CleanPaths(ClipperLib::Path<T>& path, double k) {
    path = ClipperLib::RamerDouglasPeucker(path, k);
}

template <typename T>
inline void CleanPaths(ClipperLib::Paths<T>& paths, double k) {
    paths = ClipperLib::RamerDouglasPeucker(paths, k);
}

//------------------------------------------------------------------------------

template <typename T>
inline ClipperLib::Path<T>& ReversePath(ClipperLib::Path<T>& path) {
    std::reverse(path.begin(), path.end());
    return path;
}
//------------------------------------------------------------------------------

template <typename T>
inline ClipperLib::Paths<T>& ReversePaths(ClipperLib::Paths<T>& paths) {
    std::for_each(paths.begin(), paths.end(), ReversePath<T>);
    return paths;
}

QDataStream& operator<<(QDataStream& stream, const cPoint& pt);
QDataStream& operator>>(QDataStream& stream, cPoint& pt);
inline QDebug operator<<(QDebug d, const cPoint& p) {
    return d << "cPoint(" << p.x << ", " << p.y << ")";
}

//----Container helpers----------------------------------------------------------------

template <typename T> concept Container = requires(T c) {
    c.begin();
    c.end();
    c.reserve(size_t{});
    // { typename T::value_type{} } -> std::same_as<std::decay_t<decltype(*c.begin())>>;
    // T::value_type;
    // { std::is_same<T, QByteArray> } -> std::same_as<std::false_type>;
    // { std::is_same<T, QString> } -> std::same_as<std::false_type>;
};

template <typename T> concept Range__ = requires(T c) {
    c.begin();
    c.end();
    // { typename T::value_type{} } -> std::same_as<std::decay_t<decltype(*c.begin())>>;
    // T::value_type;
    // { std::is_same<T, QByteArray> } -> std::same_as<std::false_type>;
    // { std::is_same<T, QString> } -> std::same_as<std::false_type>;
};

template <Container C>
inline auto join(C&& cont) {
    auto j = v::join(cont);
    return std::decay_t<decltype(*cont.begin())>{j.begin(), j.end()};
};

template <typename Cont>
inline int indexOf(const Cont& c, const typename Cont::value_type& v) {
    auto it = std::find(c.begin(), c.end(), v);
    return it == c.end() ? -1 : std::distance(c.begin(), it);
}

auto operator+=(Container auto& c, Range__ auto&& v) {
    c.reserve(c.size() + v.size());
    if constexpr(std::is_lvalue_reference_v<decltype(v)>)
        r::copy(v, std::back_inserter(c));
    else
        r::move(v, std::back_inserter(c));
    return c;
}

// auto operator+=(Container auto& c, const Container auto& v) {
//     c.reserve(c.size() + v.size());
//     return r::copy(v, std::back_inserter(c)), c;
// }

auto operator-=(Container auto& c, size_t index) {
    return c.erase(c.begin() + index), c;
}

//------------------------------------------------------------------------------

//------------------------------------------------------------------------------

// template <typename T>
// inline ClipperLib::Rect<T> GetBounds(const ClipperLib::Paths<T>& paths) {
//     ClipperLib::Rect<T> rect;

//    if (paths.size() == 0 || paths.front().size() == 0)
//        return rect;

//    auto pt {paths.front().front()};
//    rect.bottom = pt.y;
//    rect.top = pt.y;
//    rect.left = pt.x;
//    rect.right = pt.x;

//    for (auto&& path : paths) {
//        for (auto&& pt : path) {
//            rect.bottom = std::max(rect.bottom, pt.y);
//            rect.top = std::min(rect.top, pt.y);
//            rect.left = std::min(rect.left, pt.x);
//            rect.right = std::max(rect.right, pt.x);
//        }
//    }
//    return rect;
//}

//------------------------------------------------------------------------------

inline void SimplifyPolygon(const Path& /*in_poly*/, Paths& /*out_polys*/, ClipperLib::FillRule /*fillType*/ = ClipperLib::FillRule::EvenOdd) {
    //    Clipper c;
    //    c.StrictlySimple(true);
    //    c.AddPath(in_poly, PathType::Subject, true);
    //    c.Execute(ClipType::Union, out_polys, fillType, fillType);
}

inline void SimplifyPolygons(const Paths& /*in_polys*/, Paths& /*out_polys*/, ClipperLib::FillRule /*fillType*/ = ClipperLib::FillRule::EvenOdd) {
    //    Clipper c;
    //    c.StrictlySimple(true);
    //    c.AddPaths(in_polys, PathType::Subject, true);
    //    c.Execute(ClipType::Union, out_polys, fillType, fillType);
}

inline void SimplifyPolygons(Paths& polys, ClipperLib::FillRule fillType = ClipperLib::FillRule::EvenOdd) {
    SimplifyPolygons(polys, polys, fillType);
}

struct LineABC {
    // ax + by + c = 0
    double a;
    double b;
    double c;
    LineABC(const QLineF& l)
        : a{l.p1().y() - l.p2().y()}
        , b{l.p2().x() - l.p1().x()}
        , c{l.p1().x() * l.p2().y() - l.p2().x() * l.p1().y()} {}
    operator bool() const {
        return !qFuzzyIsNull(a) || !qFuzzyIsNull(b);
    }
    double distance(const QPointF& p) const {
        return abs(a * p.x() + b * p.y() + c) / sqrt(a * a + b * b);
    }
    double lenght() const { return sqrt(a * a + b * b); }
};

void reductionOfDistance(Path& path, cPoint point = cPoint{});

inline bool pointOnPolygon(const QLineF& l2, const Path& path, cPoint* ret) {
    const size_t cnt = path.size();
    if(cnt < 2)
        return false;
    QPointF p;
    for(size_t i = 0; i < cnt; ++i) {
        const cPoint& pt1 = path[(i + 1) % cnt];
        const cPoint& pt2 = path[i];
        QLineF l1(~pt1, ~pt2);
        if(QLineF::BoundedIntersection == l1.intersects(l2, &p)) {
            if(ret)
                *ret = ~p;
            return true;
        }
    }
    return false;
}

inline /*constexpr*/ double angleTo(const cPoint& pt1, const cPoint& pt2) noexcept {
    const double dx = static_cast<double>(pt2.x - pt1.x);
    const double dy = static_cast<double>(pt2.y - pt1.y);
    const double theta = atan2(-dy, dx) * 360.0 / (pi * 2);
    const double theta_normalized = theta < 0 ? theta + 360 : theta;
    if(qFuzzyCompare(theta_normalized, double(360)))
        return 0.0;
    else
        return theta_normalized;
}

inline /*constexpr*/ double angleRadTo(const cPoint& pt1, const cPoint& pt2) noexcept {
    const double dx = static_cast<double>(pt2.x - pt1.x);
    const double dy = static_cast<double>(pt2.y - pt1.y);
    const double theta = atan2(-dy, dx);
    return theta;
    const double theta_normalized = theta < 0 ? theta + (pi * 2) : theta; // NOTE theta_normalized
    if(qFuzzyCompare(theta_normalized, (pi * 2)))
        return 0.0;
    else
        return theta_normalized;
}

inline /*constexpr*/ double distTo(const cPoint& pt1, const cPoint& pt2) noexcept {
    double x_ = static_cast<double>(pt2.x - pt1.x);
    double y_ = static_cast<double>(pt2.y - pt1.y);
    return sqrt(x_ * x_ + y_ * y_);
}

inline constexpr double distToSq(const cPoint& pt1, const cPoint& pt2) noexcept {
    double x_ = static_cast<double>(pt2.x - pt1.x);
    double y_ = static_cast<double>(pt2.y - pt1.y);
    return (x_ * x_ + y_ * y_);
}

inline auto rwPolyTree(PolyTree& polyTree) {
    auto itB = polyTree.begin();
    auto itE = polyTree.end();
    return std::span{
        *std::bit_cast<CL2::PolyPath64List::iterator*>(&itB),
        *std::bit_cast<CL2::PolyPath64List::iterator*>(&itE),
        // *reinterpret_cast<CL2::PolyPath64List::iterator*>(&itB), // FIXME очень грязный хак
        // *reinterpret_cast<CL2::PolyPath64List::iterator*>(&itE), // FIXME очень грязный хак
    };
}

Path arc(const cPoint& center, double radius, double start, double stop, int interpolation);
Path arc(cPoint p1, cPoint p2, cPoint center, int interpolation);

void markPolyTreeDByNesting(PolyTree& polynode);
void sortPolyTreeByNesting(PolyTree& polynode);
Pathss stacking(Paths& paths);

Path boundOfPaths(const Paths& paths, /*cPoint::Type*/ int32_t k);

Paths& sortB(Paths& src, cPoint startPt);
Paths& sortBeginEnd(Paths& src, cPoint startPt);
Pathss& sortB(Pathss& src, cPoint startPt);
Pathss& sortBeginEnd(Pathss& src, cPoint startPt);
#endif
