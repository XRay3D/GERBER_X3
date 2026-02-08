/********************************************************************************
 * Author : Damir Bakiev *
 * Version : na *
 * Date : XXXXX XX, 2025 *
 * Website : na *
 * Copyright : Damir Bakiev 2016-2025 *
 * License: *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt *
 ********************************************************************************/
#pragma once

#include "paths.h"

#include <QDataStream>

// #undef assert
// #define assert(...) qDebug() << (__VA_ARGS__)

namespace CC {

// using Paths = std::vector<Path>;

struct Shape {
    /*
    int32_t cavc_shape_create(const cavc_plinelist *plinelist, cavc_shape **shape);
    int32_t cavc_shape_get_ccw_count(const cavc_shape *shape, uint32_t *count);
    int32_t cavc_shape_get_ccw_pline_userdata_count(const cavc_shape *shape, uint32_t polyline_index, uint32_t *count);
    int32_t cavc_shape_get_ccw_pline_userdata_values(const cavc_shape *shape, uint32_t polyline_index, uint64_t *userdata_values);
    int32_t cavc_shape_get_ccw_polyline_count(const cavc_shape *shape, uint32_t polyline_index, uint32_t *count);
    int32_t cavc_shape_get_ccw_polyline_is_closed(const cavc_shape *shape, uint32_t polyline_index, uint8_t *is_closed);
    int32_t cavc_shape_get_ccw_polyline_vertex_data(const cavc_shape *shape, uint32_t polyline_index, cavc_vertex *vertex_data);
    int32_t cavc_shape_get_cw_count(const cavc_shape *shape, uint32_t *count);
    int32_t cavc_shape_get_cw_pline_userdata_count(const cavc_shape *shape, uint32_t polyline_index, uint32_t *count);
    int32_t cavc_shape_get_cw_pline_userdata_values(const cavc_shape *shape, uint32_t polyline_index, uint64_t *userdata_values);
    int32_t cavc_shape_get_cw_polyline_count(const cavc_shape *shape, uint32_t polyline_index, uint32_t *count);
    int32_t cavc_shape_get_cw_polyline_is_closed(const cavc_shape *shape, uint32_t polyline_index, uint8_t *is_closed);
    int32_t cavc_shape_get_cw_polyline_vertex_data(const cavc_shape *shape, uint32_t polyline_index, cavc_vertex *vertex_data);
    int32_t cavc_shape_offset_o_init(cavc_shape_offset_o *options);
    int32_t cavc_shape_parallel_offset(const cavc_shape *shape, double offset, const cavc_shape_offset_o *options, cavc_shape **result);
    int32_t cavc_shape_set_ccw_pline_userdata_values(cavc_shape *shape, uint32_t polyline_index, const uint64_t *userdata_values, uint32_t count);
    int32_t cavc_shape_set_cw_pline_userdata_values(cavc_shape *shape, uint32_t polyline_index, const uint64_t *userdata_values, uint32_t count);
    void cavc_shape_f(cavc_shape *shape);
    */
    Shape() { }
};

struct Offset {
    cavc_pline_parallel_offset_o* options{};
    cavc_shape_offset_o shape_options{};
    using value_type = Path;

    Offset();
    ~Offset();

    Paths offset(Path path, double offset);
    /*
    Paths offseth(Paths path, double offset) {
    offset *= 0.5; // NOTE debug
    Paths paths;
    cavc_shape_parallel_offset(path, offset, options, const_cast<const cavc_plinelist**>(&paths.plinelist));
    return paths;
    }
    */
    Offset(Offset&&) = delete;
    Offset(const Offset&) = delete;
    Offset& operator=(Offset&&) = delete;
    Offset& operator=(const Offset&) = delete;
};

struct Boolean {
    cavc_pline_boolean_o* options{};
    Boolean() {
        cavc_pline_boolean_o_create(&options);
        cavc_pline_boolean_o_init(options);
    }
    ~Boolean() {
        cavc_pline_boolean_o_f(options);
    }

    Paths subject;
    Paths clip;

    void AddSubject(Path path) {
        subject.emplace_back(std::move(path));
    }
    void AddSubject(Paths path) {
        subject = std::move(path);
    }

    void AddClip(Path path) {
        clip.emplace_back(std::move(path));
    }

    bool Execute(uint32_t /*clip_type*/, uint32_t /*fill_rule*/, Paths& /*closed_paths*/) {

        /// Wraps [PlineSource::boolean_opt].
        ///
        /// `options` is allowed to be null (default options will be used).
        ///
        /// Boolean operations are:
        /// * 0 = [BooleanOp::Or]
        /// * 1 = [BooleanOp::And]
        /// * 2 = [BooleanOp::Not]
        /// * 3 = [BooleanOp::Xor]
        ///
        /// ## Specific Error Codes
        /// * 1 = `pline1` and/or `pline2` is null.
        /// * 2 = `operation` is unrecognized (must be one of the values listed).
        ///
        /// # Safety
        ///
        /// `pline1` and `pline2` must each be null or a valid cavc_pline object that was created with
        /// [cavc_pline_create] and has not been freed.
        /// `pos_plines` and `neg_plines` must both point to different valid places in memory to be written.
        const cavc_plinelist* pos_plines{};
        const cavc_plinelist* neg_plines{};
        int32_t result;
        for(auto&& pline1: subject) {
            for(auto&& pline2: clip) {

                result = cavc_pline_boolean(
                    pline1.pline,
                    pline2.pline,
                    0u,
                    options,
                    &pos_plines,
                    &neg_plines);

                qWarning() << pline1;
                qWarning() << pline2;
                qWarning() << pos_plines;
                qWarning() << neg_plines;
            }
        }

        return !result;
    }

    Boolean(Boolean&&) = delete;
    Boolean(const Boolean&) = delete;
    Boolean& operator=(Boolean&&) = delete;
    Boolean& operator=(const Boolean&) = delete;
};

////////////////////////////////////////////////////////////////////////////////

using namespace std::numbers;

constexpr double angleTo(const Point& pt1, const Point& pt2) noexcept {
    const double dx = static_cast<double>(pt2.x - pt1.x);
    const double dy = static_cast<double>(pt2.y - pt1.y);
    const double theta = std::atan2(-dy, dx) * 360.0 / (pi * 2);
    const double theta_normalized = theta < 0 ? theta + 360 : theta;
    if(qFuzzyCompare(theta_normalized, double(360)))
        return 0.0;
    else
        return theta_normalized;
}

constexpr double angleRadTo(const Point& pt1, const Point& pt2) noexcept {
    const double dx = static_cast<double>(pt2.x - pt1.x);
    const double dy = static_cast<double>(pt2.y - pt1.y);
    const double theta = std::atan2(-dy, dx);
    return theta;
    const double theta_normalized = theta < 0 ? theta + (pi * 2) : theta; // NOTE theta_normalized
    if(qFuzzyCompare(theta_normalized, (pi * 2)))
        return 0.0;
    else
        return theta_normalized;
}

constexpr double distTo(const Point& pt1, const Point& pt2) noexcept {
    double x_ = static_cast<double>(pt2.x - pt1.x);
    double y_ = static_cast<double>(pt2.y - pt1.y);
    return std::sqrt(x_ * x_ + y_ * y_);
}

constexpr double distToSq(const Point& pt1, const Point& pt2) noexcept {
    double x_ = static_cast<double>(pt2.x - pt1.x);
    double y_ = static_cast<double>(pt2.y - pt1.y);
    return (x_ * x_ + y_ * y_);
}

////////////////////////////////////////////////////////////////////////////////

inline Path& ReversePath(Path& path) {
    path.invert_direction();
    return path;
}

inline Path& TranslatePath(Path& path, const Point& pos) {
    path.translate(pos);
    return path;
}

inline void RotatePath(Path& polygon, double angle, const Point& center = {}) {
    const bool fl = polygon.area() < 0;
    for(auto&& pt: polygon) {
        const double dAangle = qDegreesToRadians(angle - angleTo(center, pt));
        const double length = distTo(center, pt);
        pt = Point{std::cos(dAangle) * length, std::sin(dAangle) * length};
        pt.x += center.x;
        // pt.y += center.y;
        pt.setY(pt.y + center.y);
    }
    if(fl != (polygon.area() < 0))
        ReversePath(polygon);
}

////////////////////////////////////////////////////////////////////////////////

inline Path CirclePath(double diametr, const Point& center = {}) {
    if(qFuzzyIsNull(diametr)) return {};
    Path path{
        {center.x - diametr / 2, center.y, 1.0},
        {center.x + diametr / 2, center.y, 1.0},
    };
    return path;
}

inline Path RectanglePath(double width, double height, const Point& center = {}) {
    const double hw = width * 0.5;
    const double hh = height * 0.5;
    Path path{
        {-hw + center.x, +hh + center.y, 0.0},
        {-hw + center.x, -hh + center.y, 0.0},
        {+hw + center.x, -hh + center.y, 0.0},
        {+hw + center.x, +hh + center.y, 0.0},
    };
    path.set_closed();
    return path;
}

////////////////////////////////////////////////////////////////////////////////

inline Paths Inflate(const Paths& paths, double delta /*, JoinType jt, EndType et, double miterLimit = 2.0, double arcTolerance = 0.0*/) {
    return Offset{}.offset(paths[0], delta);
}

inline Paths Inflate(const Path& path, double delta /*, JoinType jt, EndType et, double miterLimit = 2.0, double arcTolerance = 0.0*/) {
    return Offset{}.offset(path, delta);
}

} // namespace CC
