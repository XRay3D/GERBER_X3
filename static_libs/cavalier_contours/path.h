#pragma once

#include "cavalier_contours_ffi.hpp"
#include <QDebug>
#include <QPainterPath>

namespace CC {

struct Path;

struct Point : cavc_vertex {
    Path* path{};
    uint32_t index{};

    // using cavc_vertex::cavc_vertex;
    Point(): cavc_vertex{} { }
    Point(double x, double y, double bulge = {});
    Point(const QPointF& point, double bulge = {});
    explicit Point(const Path* path, uint32_t index);
    operator QPointF() const;
    Point& operator=(const QPointF& point);
    bool operator==(const Point& point) const;
    bool operator!=(const Point& point) const;
    QPointF operator~() const;
    Point operator+(const Point& r) const;
    Point operator-(const Point& r) const;
    Point operator-(double r) const;
    Point operator/(double r) const;
    Point operator*(double r) const;

    void setX(double newX);
    void setY(double newY);
    void setBulge(double newBulge);
};

inline QDataStream& operator>>(QDataStream& stream, Point& pt) {
    return stream >> pt.x >> pt.y >> pt.bulge;
}

inline QDataStream& operator<<(QDataStream& stream, const Point& pt) {
    return stream << pt.x << pt.y << pt.bulge;
}

inline QDebug operator<<(QDebug debug, const Point& vec) {
    return debug.noquote() << "cPoint(" << vec.x << ',' << vec.y << ',' << vec.bulge << ")";
}

struct Path {
    cavc_pline* pline{};
    bool own{};
    using value_type = Point;

    Path();
    explicit Path(cavc_pline* pline);
    Path(std::initializer_list<cavc_vertex> list);
    explicit Path(const QPolygonF& poly);

    Path(const Path& path);
    Path& operator=(const Path& path);

    Path(Path&& path);
    Path& operator=(Path&& path);

    ~Path();

    struct Iter {
        const Path* path{};
        const Path* sent{};

        using iterator_category = std::bidirectional_iterator_tag;
        using value_type = Point;
        using difference_type = Iter;
        using pointer = Point*;
        using reference = Point&;

        Iter& operator--() {

            return --sent, *this;
        }
        Iter& operator++() {
            return ++sent, *this;
        }
        Iter operator--(int) {
            Iter it{*this};
            return --sent, it;
        }
        Iter operator++(int) {
            Iter it{*this};
            return ++sent, it;
        }
        bool operator!=(const Iter& it) const { return sent != it.sent; }
        const Point operator*() const { return path->at(sent - path); }
        Point operator*() { return path->at(sent - path); }
    };

    using const_iterator = Iter;
    using iterator = Iter;

    Iter begin() const;
    Iter end() const;

    Iter begin();
    Iter end();

    void reserve(uint32_t additional);
    void clear();
    void add(double x, double y, double bulge = 0);
    void add(const Point& vertex);

    Point emplace_back(Point pt);
    void push_back(const Point& pt);

    Point operator[](uint32_t index) const;

    uint32_t size() const;
    bool empty() const;

    Point back() const;
    Point front() const;

    bool is_closed() const;
    void set_closed(bool is_closed = true);

    void set_vertex(uint32_t index, Point vertex);
    Point at(uint32_t index) const;

    void remove(uint32_t index);
    double path_length() const;
    double area() const;
    int32_t winding_number(double x, double y);
    void invert_direction();
    void scale(double scale_factor);
    void translate(Point offset);
    void translate(double x_offset, double y_offset);

    void remove_repeat_pos(double pos_equal_eps);
    void remove_redundant(double pos_equal_eps);

    QRectF bounds() const;
    QPolygonF operator~() const;

    // explicit operator const cavc_pline*() const { return pline; }
    Path& operator+=(const Path& path);

    operator QPainterPath() const;
#if 0
    QPainterPath toQPainterPath() const;

    QPainterPath toQPainterPathSimple() const;

    // Основная функция с использованием arcTo
    QPainterPath toQPainterPathNoInvert() const;

    // Упрощенная функция с использованием квадратичных кривых Безье
    QPainterPath toQPainterPathSimpleNoInvert() const;

    // Альтернативный вариант с кубическими кривыми Безье для более точной аппроксимации дуг
    QPainterPath toQPainterPathCubicNoInvert() const;
#endif
};

inline QDebug operator<<(QDebug debug, const Path& vec) {
    return QtPrivate::printSequentialContainer(std::move(debug), "cPath", vec);
}

} // namespace CC
