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

//------------------------------------------------------------------------------
#if 0

QDataStream& operator<<(QDataStream& stream, const Point& pt);
QDataStream& operator>>(QDataStream& stream, Point& pt);
inline QDebug operator<<(QDebug d, const Point& p) {
    return d << "Point(" << p.X << ", " << p.Y << ")";
}

template <typename T> concept Arithmetic = std::is_arithmetic_v<T>;
inline Point& operator*=(Point& pt, Arithmetic auto v) {
    return pt.X *= v, pt.Y *= v, pt;
}

using Curve = ClipperLib::Curve;
using Curves = ClipperLib::Curves;
using PolyTree = ClipperLib::PolyTree;
using Curvess = std::vector<Curves>;

using Point = ClipperLib::IntPoint;

inline constexpr Point operator~(const QPointF& pt) noexcept {
    return {static_cast<ClipperLib::cInt>(pt.x() * uScale), static_cast<ClipperLib::cInt>(pt.y() * uScale)};
}

inline constexpr QPointF operator~(const Point& pt) noexcept {
    return {static_cast<double>(pt.X) , static_cast<double>(pt.Y) };
}
#define TRANSFORM(FROM, TO)                                           \
    inline TO operator~(const FROM& val) {                            \
        auto it = v::transform(val, [](auto&& val) { return ~val; }); \
        TO ret;                                                       \
        ret.reserve(Caster{val.size()});                              \
        r::move(it, std::back_inserter(ret));                         \
        return ret;                                                   \
    }

TRANSFORM(QPolygonF, Curve)
TRANSFORM(Curve, QPolygonF)

TRANSFORM(QList<QPolygonF>, Curves)
TRANSFORM(Curves, QList<QPolygonF>)

#undef TRANSFORM

inline Curve RectangleCurve([[maybe_unused]] double width,
    [[maybe_unused]] double height,
    [[maybe_unused]] const Point& center) { return qWarning("TODO"), Curve{}; }
inline Curve& TranslateCurve([[maybe_unused]] Curve& curve,
    [[maybe_unused]] const auto& pos) { return qWarning("TODO"), curve; }
inline Curves& TranslateCurves([[maybe_unused]] Curves& curve,
    [[maybe_unused]] const auto& pos) { return qWarning("TODO"), curve; }
inline double Perimeter([[maybe_unused]] const Curve& curve) { return qWarning("TODO"), 0; }
inline void RotateCurve([[maybe_unused]] Curve& polygon,
    [[maybe_unused]] double angle,
    [[maybe_unused]] const Point& center) { qWarning("TODO"); }

inline Curve CircleCurve([[maybe_unused]] double diametr,
    [[maybe_unused]] const Point& center = {}) { return qWarning("TODO"), Curve{}; }
inline void RotateCurve([[maybe_unused]] Curve& polygon,
    [[maybe_unused]] double angle,
    [[maybe_unused]] const Point& center = {}) { qWarning("TODO"); }

inline QDataStream& operator<<(QDataStream& stream, const Point& pt) {
    return stream << pt.X << pt.Y;
}

inline QDataStream& operator>>(QDataStream& stream, Point& pt) {
    return stream >> pt.X >> pt.Y;
}

#endif

//------------------------------------------------------------------------------
#if 0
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
#endif
using Curve = CCurve;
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

//------------------------------------------------------------------------------

QIcon drawIcon(const Curves& curves, QColor color = Qt::black);
QIcon drawDrillIcon(QColor color = Qt::black);
//------------------------------------------------------------------------------

QPainterPath toPPath(const CCurve& curve, std::optional<QTransform> tr = {});
QPainterPath toPPath(const Curves& curves);

void print(const Curve& curve);

constexpr double Angle(const Point& pt1, const Point& pt2) {
    const Point d = pt2 - pt1;
    const double theta = atan2(-d.y, d.x) * 360.0 / (2 * pi);
    const double theta_normalized = theta < 0 ? theta + 360 : theta;
    if(qFuzzyCompare(theta_normalized, double(360)))
        return 0.0;
    else
        return theta_normalized;
}

//------------------------------------------------------------------------------

inline CCurve CircleCurve(double diametr, const Point& center = {}) {
    CCurve curve;
    Point pt = center;
    pt.x -= diametr / 2;
    curve.m_vertices.emplace_back(ccw, pt, center);
    pt.x += diametr;
    curve.m_vertices.emplace_back(ccw, pt, center);
    pt.x -= diametr;
    curve.m_vertices.emplace_back(ccw, pt, center);
    return curve;
}

inline Curve RectangleCurve(double width, double height, const Point& center = {}) {
    const double halfWidth = width * 0.5;
    const double halfHeight = height * 0.5;
    Curve curve{
        {
         Point{-halfWidth + center.x, +halfHeight + center.y},
         Point{-halfWidth + center.x, -halfHeight + center.y},
         Point{+halfWidth + center.x, -halfHeight + center.y},
         Point{+halfWidth + center.x, +halfHeight + center.y},
         Point{-halfWidth + center.x, +halfHeight + center.y},
         }
    };
    return curve;
}

//------------------------------------------------------------------------------
CCurve& TransformCurve(CCurve& curve, const QTransform& tr);

Curves& ReverseCurves(Curves& curves);

CCurve& TranslateCurve(CCurve& curve, const Point& pos = {});

void RotateCurve(CCurve& curve, double angle, const Point& center = {});

//------------------------------------------------------------------------------

#if 0

namespace CL2 = ClipperLib;

// type
using Clipper = ClipperLib::Clipper;
// using ClipperOffset = ClipperLib::ClipperOffset;

using Point = ClipperLib::IntPoint;

using Curve = ClipperLib::Curve64;
using Curves = ClipperLib::Curves;
using Curvess = std::vector<Curves>;

using PolyTree = ClipperLib::PolyTree;
using Rect = ClipperLib::IntRect;

// func
using ClipperLib::Area;
using ClipperLib::GetBounds;
using ClipperLib::InflateCurves;
using ClipperLib::PointInPolygon;

// enum
using ClipperLib::ClipType;
using ClipperLib::EndType;
using ClipperLib::FillRule;
using ClipperLib::JoinType;
using ClipperLib::CurveType;
using ClipperLib::PointInPolygonResult;

using CT = ClipperLib::ClipType;
using ET = ClipperLib::EndType;
using FR = ClipperLib::FillRule;
using JT = ClipperLib::JoinType;
using PT = ClipperLib::CurveType;
using PIPResult = ClipperLib::PointInPolygonResult;

Q_DECLARE_METATYPE(Point)

void TestCurves(const Curves& curves);

Point GetZ(const Point& dst);
void SetZ(Point& dst, const Point& center);
void SetZf(Point& dst, const Point& center);
void SetZs(Point& dst);

double Perimeter(const Curve& curve);

Curve CircleCurve(double diametr, const Point& center = Point{});

Curve RectangleCurve(double width, double height, const Point& center = Point{});

void RotateCurve(Curve& polygon, double angle, const Point& center = Point{});

Curve& TranslateCurve(Curve& curve, const Point& pos);
Curves& TranslateCurves(Curves& curve, const Point& pos);

void mergeSegments(Curves& curves, double glue = 0.0);

/////////////////////////////////////////////////
/// \brief склеивает пути при совпадении конечных точек
/// \param curves - пути
/// \param maxDist - максимальное расстояние между конечными точками
void mergeCurves(Curves& curves, const double dist = 0.0);



Curves& normalize(Curves& curves);

inline constexpr auto skipFront = v::drop(1);
inline constexpr auto reverse = v::reverse;

//------------------------------------------------------------------------------

inline Curves Inflate(const Curves& curves, double delta, JoinType jt, EndType et, double miterLimit = 2.0, double arcTolerance = 0.0) {
    return InflateCurves(curves, delta * 0.5, jt, et, miterLimit, arcTolerance);
};

inline Curves InflateRoundPolygon(const Curves& curves, double delta, double miterLimit = 2.0, double arcTolerance = 0.0) {
    return InflateCurves(curves, delta * 0.5, JoinType::Round, EndType::Polygon, miterLimit, arcTolerance);
};

inline Curves InflateMiterPolygon(const Curves& curves, double delta, double miterLimit = 2.0, double arcTolerance = 0.0) {
    return InflateCurves(curves, delta * 0.5, JoinType::Miter, EndType::Polygon, miterLimit, arcTolerance);
};

template <typename T>
inline void CleanCurves(ClipperLib::Curve<T>& curve, double k) {
    curve = ClipperLib::RamerDouglasPeucker(curve, k);
}

template <typename T>
inline void CleanCurves(ClipperLib::Curves<T>& curves, double k) {
    curves = ClipperLib::RamerDouglasPeucker(curves, k);
}

//------------------------------------------------------------------------------

template <typename T>
inline ClipperLib::Curve<T>& ReverseCurve(ClipperLib::Curve<T>& curve) {
    std::reverse(curve.begin(), curve.end());
    return curve;
}
//------------------------------------------------------------------------------

template <typename T>
inline ClipperLib::Curves<T>& ReverseCurves(ClipperLib::Curves<T>& curves) {
    std::for_each(curves.begin(), curves.end(), ReverseCurve<T>);
    return curves;
}

QDataStream& operator<<(QDataStream& stream, const Point& pt);
QDataStream& operator>>(QDataStream& stream, Point& pt);
inline QDebug operator<<(QDebug d, const Point& p) {
    return d << "Point(" << p.x << ", " << p.y << ")";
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
// inline ClipperLib::Rect<T> GetBounds(const ClipperLib::Curves<T>& curves) {
//     ClipperLib::Rect<T> rect;

//    if (curves.size() == 0 || curves.front().size() == 0)
//        return rect;

//    auto pt {curves.front().front()};
//    rect.bottom = pt.y;
//    rect.top = pt.y;
//    rect.left = pt.x;
//    rect.right = pt.x;

//    for (auto&& curve : curves) {
//        for (auto&& pt : curve) {
//            rect.bottom = std::max(rect.bottom, pt.y);
//            rect.top = std::min(rect.top, pt.y);
//            rect.left = std::min(rect.left, pt.x);
//            rect.right = std::max(rect.right, pt.x);
//        }
//    }
//    return rect;
//}

//------------------------------------------------------------------------------

inline void SimplifyPolygon(const Curve& /*in_poly*/, Curves& /*out_polys*/, ClipperLib::FillRule /*fillType*/ = ClipperLib::FillRule::EvenOdd) {
    //    Clipper c;
    //    c.StrictlySimple(true);
    //    c.AddCurve(in_poly, CurveType::Subject, true);
    //    c.Execute(ClipType::Union, out_polys, fillType, fillType);
}

inline void SimplifyPolygons(const Curves& /*in_polys*/, Curves& /*out_polys*/, ClipperLib::FillRule /*fillType*/ = ClipperLib::FillRule::EvenOdd) {
    //    Clipper c;
    //    c.StrictlySimple(true);
    //    c.AddCurves(in_polys, CurveType::Subject, true);
    //    c.Execute(ClipType::Union, out_polys, fillType, fillType);
}

inline void SimplifyPolygons(Curves& polys, ClipperLib::FillRule fillType = ClipperLib::FillRule::EvenOdd) {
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

void reductionOfDistance(Curve& curve, Point point = Point{});

inline bool pointOnPolygon(const QLineF& l2, const Curve& curve, Point* ret) {
    const size_t cnt = curve.size();
    if(cnt < 2)
        return false;
    QPointF p;
    for(size_t i = 0; i < cnt; ++i) {
        const Point& pt1 = curve[(i + 1) % cnt];
        const Point& pt2 = curve[i];
        QLineF l1(~pt1, ~pt2);
        if(QLineF::BoundedIntersection == l1.intersects(l2, &p)) {
            if(ret)
                *ret = ~p;
            return true;
        }
    }
    return false;
}

inline /*constexpr*/ double Angle(const Point& pt1, const Point& pt2) noexcept {
    const double dx = static_cast<double>(pt2.x - pt1.x);
    const double dy = static_cast<double>(pt2.y - pt1.y);
    const double theta = atan2(-dy, dx) * 360.0 / (pi * 2);
    const double theta_normalized = theta < 0 ? theta + 360 : theta;
    if(qFuzzyCompare(theta_normalized, double(360)))
        return 0.0;
    else
        return theta_normalized;
}

inline /*constexpr*/ double angleRadTo(const Point& pt1, const Point& pt2) noexcept {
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

inline /*constexpr*/ double distTo(const Point& pt1, const Point& pt2) noexcept {
    double x_ = static_cast<double>(pt2.x - pt1.x);
    double y_ = static_cast<double>(pt2.y - pt1.y);
    return sqrt(x_ * x_ + y_ * y_);
}

inline constexpr double distToSq(const Point& pt1, const Point& pt2) noexcept {
    double x_ = static_cast<double>(pt2.x - pt1.x);
    double y_ = static_cast<double>(pt2.y - pt1.y);
    return (x_ * x_ + y_ * y_);
}

inline auto rwPolyTree(PolyTree& polyTree) {
    auto itB = polyTree.begin();
    auto itE = polyTree.end();
    return std::span{
        *std::bit_cast<CL2::PolyCurve64List::iterator*>(&itB),
        *std::bit_cast<CL2::PolyCurve64List::iterator*>(&itE),
        // *reinterpret_cast<CL2::PolyCurve64List::iterator*>(&itB), // FIXME очень грязный хак
        // *reinterpret_cast<CL2::PolyCurve64List::iterator*>(&itE), // FIXME очень грязный хак
    };
}

Curve arc(const Point& center, double radius, double start, double stop, int interpolation);
Curve arc(Point p1, Point p2, Point center, int interpolation);

void markPolyTreeDByNesting(PolyTree& polynode);
void sortPolyTreeByNesting(PolyTree& polynode);
Curvess stacking(Curves& curves);

Curve boundOfCurves(const Curves& curves, /*Point::Type*/ int32_t k);

Curves& sortB(Curves& src, Point startPt);
Curves& sortBeginEnd(Curves& src, Point startPt);
Curvess& sortB(Curvess& src, Point startPt);
Curvess& sortBeginEnd(Curvess& src, Point startPt);
#endif
