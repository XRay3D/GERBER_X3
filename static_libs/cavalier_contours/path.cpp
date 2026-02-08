#include "path.h"
#include <QDebug>
#include <qmath.h>

namespace CC {

Point::Point(double x, double y, double bulge): cavc_vertex{x, y, bulge} { }

Point::Point(const QPointF& point, double bulge): cavc_vertex{point.x(), point.y(), bulge} { }

Point::Point(const Path* path, uint32_t index): cavc_vertex{}, path{const_cast<Path*>(path)}, index{index} { }

Point::operator QPointF() const { return {x, y}; }

Point& Point::operator=(const QPointF& point) {
    x = point.x();
    y = point.y();
    if(path) path->set_vertex(index, *this);
    return *this;
}

bool Point::operator==(const Point& point) const { return qFuzzyCompare(x, point.x) && qFuzzyCompare(y, point.y); }

bool Point::operator!=(const Point& point) const { return !operator==(point); }

QPointF Point::operator~() const { return {x, y}; }

Point Point::operator+(const Point& r) const { return {x + r.x, y + r.y, bulge}; }

Point Point::operator-(const Point& r) const { return {x - r.x, y - r.y, bulge}; }

Point Point::operator-(double r) const { return {x - r, y - r, bulge}; }

Point Point::operator/(double r) const { return {x / r, y / r, bulge}; }

Point Point::operator*(double r) const { return {x * r, y * r, bulge}; }

void Point::setX(double newX) {
    x = newX;
    if(path) path->set_vertex(index, *this);
}

void Point::setY(double newY) {
    y = newY;
    if(path) path->set_vertex(index, *this);
}

void Point::setBulge(double newBulge) {
    bulge = newBulge;
    if(path) path->set_vertex(index, *this);
}

////////////////////////////////////////////////////////////////////////////////

Path::Path() {
    assert(cavc_pline_create(nullptr, 0, 0, const_cast<const cavc_pline**>(&pline)) == 0);
    own = true;
}

Path::Path(cavc_pline* pline): pline{pline} { }

Path::Path(std::initializer_list<cavc_vertex> list) {
    assert(cavc_pline_create(list.begin(), list.size(), false, const_cast<const cavc_pline**>(&pline)) == 0);
    own = true;
}

Path::Path(const QPolygonF& poly): Path{} {
    reserve(poly.size());
    for(auto&& pt: poly) add(pt);
}

Path::Path(const Path& path) {
    assert(cavc_pline_clone(path.pline, const_cast<const cavc_pline**>(&pline)) == 0);
    own = true;
}

Path& Path::operator=(const Path& path) {
    if(own) cavc_pline_f(pline);
    own = true;
    return assert(cavc_pline_clone(path.pline, const_cast<const cavc_pline**>(&pline)) == 0), *this;
}

Path::Path(Path&& path) {
    std::swap(own, path.own);
    std::swap(pline, path.pline);
}

Path& Path::operator=(Path&& path) {
    std::swap(own, path.own);
    std::swap(pline, path.pline);
    return *this;
}

Path::~Path() {
    if(own) cavc_pline_f(pline);
}

Path::Iter Path::begin() const { return {this, this}; }

Path::Iter Path::end() const { return {this, this + size()}; }

Path::Iter Path::begin() { return {this, this}; }

Path::Iter Path::end() { return {this, this + size()}; }

void Path::reserve(uint32_t additional) {
    assert(cavc_pline_reserve(pline, additional) == 0);
}

void Path::clear() {
    assert(cavc_pline_clear(pline) == 0);
}

void Path::add(double x, double y, double bulge) {
    assert(cavc_pline_add(pline, x, y, bulge) == 0);
}

void Path::add(const Point& vertex) {
    add(vertex.x, vertex.y, vertex.bulge);
}

Point Path::emplace_back(Point pt) {
    pt.index = size();
    pt.path = this;
    add(pt.x, pt.y, pt.bulge);
    return pt;
}

void Path::push_back(const Point& pt) { add(pt.x, pt.y, pt.bulge); }

Point Path::operator[](uint32_t index) const { return at(index); }

uint32_t Path::size() const {
    uint32_t count{};
    // if(pline)
    assert(cavc_pline_get_vertex_count(pline, &count) == 0);
    return count;
}

bool Path::empty() const { return !size(); }

Point Path::back() const { return at(size() - 1); }

Point Path::front() const { return at(0); }

bool Path::is_closed() const {
    uint8_t is_closed{};
    assert(cavc_pline_get_is_closed(pline, &is_closed) == 0);
    return is_closed;
}

void Path::set_closed(bool is_closed) { assert(cavc_pline_set_is_closed(pline, static_cast<uint8_t>(is_closed)) == 0); }

void Path::set_vertex(uint32_t index, Point vertex) { assert(cavc_pline_set_vertex(pline, index, vertex) == 0); }

Point Path::at(uint32_t index) const {
    Point vertex{this, index};
    if(cavc_pline_get_vertex(pline, index, &vertex)) return {};
    // vertex.index = size();
    // vertex.path = const_cast<Path*>(this);
    return vertex;
}

void Path::remove(uint32_t index) { assert(cavc_pline_remove(pline, index) == 0); }

double Path::path_length() const {
    double length{};
    assert(cavc_pline_eval_path_length(pline, &length) == 0);
    return length;
}

double Path::area() const {
    double area{};
    assert(cavc_pline_eval_area(pline, &area) == 0);
    return area;
}

int32_t Path::winding_number(double x, double y) {
    int32_t wn{};
    assert(cavc_pline_eval_wn(pline, x, y, &wn) == 0);
    return wn;
}

void Path::invert_direction() { assert(cavc_pline_invert_direction(pline) == 0); }

void Path::scale(double scale_factor) { assert(cavc_pline_scale(pline, scale_factor) == 0); }

void Path::translate(Point offset) { translate(offset.x, offset.y); }

void Path::translate(double x_offset, double y_offset) { assert(cavc_pline_translate(pline, x_offset, y_offset) == 0); }

void Path::remove_repeat_pos(double pos_equal_eps) { assert(cavc_pline_remove_repeat_pos(pline, pos_equal_eps) == 0); }

void Path::remove_redundant(double pos_equal_eps) { assert(cavc_pline_remove_redundant(pline, pos_equal_eps) == 0); }

QRectF Path::bounds() const {
    double minX, maxX, minY, maxY;
    if(cavc_pline_eval_extents(pline, &minX, &minY, &maxX, &maxY)) return {};
    return QRectF{
        QPointF{minX, minY},
        QPointF{maxX, maxY}
    }
        .normalized();
}

QPolygonF Path::operator~() const { return {}; }

Path& Path::operator+=(const Path& path) {
    reserve(size() + path.size());
    for(auto&& point: path) add(point);
    return *this;
}

Path::operator QPainterPath() const {
#if 0
    QPainterPath path;

    auto addSeg = [&path](const Point& source, const Point& target) {
        if(path.isEmpty()) path.moveTo(source);

        if(qFuzzyIsNull(source.bulge)) {
            path.lineTo(target);
            return;
        }

        const double lenght = QLineF{source, target}.length() * 0.5;
        const double height = lenght * source.bulge;
        const double radius = (height * height + lenght * lenght) / (height * 2);

        QLineF l2 = QLineF{(source + target) / 2, target}.normalVector();
        l2.setLength(height);
        QPointF center{l2.p2()};

        {
            const double ax2 = source.x * source.x;
            const double bx2 = target.x * target.x;
            const double cx2 = center.x() * center.x();
            const double ay2 = source.y * source.y;
            const double by2 = target.y * target.y;
            const double cy2 = center.y() * center.y();
            const double d
                = source.x * target.y
                + source.y * center.x()
                - target.y * center.x()
                - source.x * center.y()
                - target.x * source.y
                + target.x * center.y();
            center = {
                +0.5 / d * (                                                                                                  //
                    source.y * cx2 + source.y * cy2 + target.y * ax2 + target.y * ay2 + center.y() * bx2 + center.y() * by2 - //
                    source.y * bx2 - source.y * by2 - target.y * cx2 - target.y * cy2 - center.y() * ax2 - center.y() * ay2),
                -0.5 / d * (                                                                                                  //
                    source.x * cx2 + source.x * cy2 + target.x * ax2 + target.x * ay2 + center.x() * bx2 + center.x() * by2 - //
                    source.x * bx2 - source.x * by2 - target.x * cx2 - target.x * cy2 - center.x() * ax2 - center.x() * ay2)};
        }

        //        const double start_angle = qRadiansToDegrees(start_angle_);
        //        const double end_angle = qRadiansToDegrees(end_angle_);
        // double start_angle = qRadiansToDegrees(atan2(center.y() - source.y, center.x() - source.x));
        // double end_angle = qRadiansToDegrees(atan2(center.y() - target.y, center.x() - target.x));

        // double span;
        // if(source.bulge > 0) {
        //     // Положительный bulge: против часовой стрелки
        //     span = end_angle - start_angle;
        //     if(span <= 0) span += 360.0;

        // } else {
        //     // Отрицательный bulge: по часовой стрелке
        //     span = start_angle - end_angle;
        //     if(span >= 0) span -= 360.0;
        // }

        // if(end_angle <= start_angle) end_angle += 360;
        // span = end_angle - start_angle;

        const double asource = atan2(source.y - center.y(), source.x - center.x());
        const double atarget = atan2(target.y - center.y(), target.x - center.x());
        double aspan = atarget - asource;
        bool isClockwise = source.bulge < 0;
        if(aspan < -M_PI || (qFuzzyCompare(aspan, -M_PI) && !isClockwise))
            aspan += 2.0 * M_PI;
        else if(aspan > M_PI || (qFuzzyCompare(aspan, +M_PI) && isClockwise))
            aspan -= 2.0 * M_PI;

        const QPointF rad{radius, radius};
        const QRectF rect{center + rad, center - rad};
        path.arcTo(rect /*arcRect*/, qRadiansToDegrees(-asource), qRadiansToDegrees(-aspan));
        // path.arcTo(rect, -start_angle, -span);
    };
    for(uint32_t i = 0, s = size() - 1; i < s; ++i) addSeg(at(i), at(i + 1));

    if(is_closed()) addSeg(back(), front());

    return path;
#elif 0
    if(size() < 1) return {};

    QPainterPath path;

    auto addArc = [&path](const Point& start, const Point& end) {
        QPointF startPoint(start.x, start.y);
        QPointF endPoint(end.x, end.y);

        // Вычисляем центр и радиус дуги на основе bulge
        double dx = end.x - start.x;
        double dy = end.y - start.y;
        double chord = std::sqrt(dx * dx + dy * dy);

        if(chord < 1e-10) return;

        // bulge = tan(angle/4), где angle - центральный угол
        double bulge = start.bulge;
        double angle = 4.0 * std::atan(bulge);

        // Радиус дуги
        double radius = chord / (2.0 * std::sin(angle / 2.0));

        // Расстояние от середины хорды до центра дуги
        double sagitta = radius * (1.0 - std::cos(angle / 2.0));

        // Середина хорды
        double midX = (start.x + end.x) / 2.0;
        double midY = (start.y + end.y) / 2.0;

        // Нормаль к хорде
        double normalX = -dy / chord;
        double normalY = dx / chord;

        // Центр дуги
        // Если bulge положительный, дуга идет против часовой стрелки
        // Если bulge отрицательный, дуга идет по часовой стрелке
        double centerX = midX + normalX * sagitta;
        double centerY = midY + normalY * sagitta;

        // Вычисляем начальный и конечный углы
        double startAngle = std::atan2(start.y - centerY, start.x - centerX);
        double endAngle = std::atan2(end.y - centerY, end.x - centerX);
        // double startAngle = std::atan2(-(start.y - centerY), start.x - centerX);
        // double endAngle = std::atan2(-(end.y - centerY), end.x - centerX);

        // Вычисляем угол дуги с учетом направления
        double spanAngle = endAngle - startAngle;

        // Нормализуем угол в зависимость от знака bulge
        if(bulge > 0) {
            // Дуга против часовой стрелки - угол должен быть положительным
            if(spanAngle < 0) {
                spanAngle += 2.0 * M_PI;
            }
        } else {
            // Дуга по часовой стрелке - угол должен быть отрицательным
            if(spanAngle > 0) {
                spanAngle -= 2.0 * M_PI;
            }
        }

        // Преобразуем радианы в градусы для Qt
        double radiusDeg = std::abs(radius);
        double startAngleDeg = startAngle * 180.0 / M_PI;
        double spanAngleDeg = spanAngle * 180.0 / M_PI;

        // Создаем прямоугольник, в который вписана дуга
        QRectF arcRect(centerX - radiusDeg, centerY - radiusDeg,
            2.0 * radiusDeg, 2.0 * radiusDeg);

        // Добавляем дугу в путь
        path.arcTo(arcRect, startAngleDeg, -spanAngleDeg);
    };

    // Добавляем первую точку
    path.moveTo(front().x, front().y);

    // Обрабатываем сегменты между вершинами
    for(auto i = 0u; i < size() - 1; ++i) {
        const auto& current = at(i);
        const auto& next = at(i + 1);

        if(current.bulge == 0.0) {
            // Линейный сегмент
            path.lineTo(next.x, next.y);
        } else {
            // Дуговой сегмент
            addArc(current, next);
        }
    }

    // Обработка замкнутого пути
    if(is_closed() && size() > 1) {
        const auto& last = back();
        const auto& first = front();
        if(last.bulge == 0.0) {
            path.lineTo(first);
        } else {
            addArc(last, first);
        }
    }

    return path;

#else

    if(size() < 2) return {};

    QPainterPath result;

    auto addSeg = [&result](const Point& source, const Point& target) {
        if(result.isEmpty()) result.moveTo(source);

        if(qFuzzyIsNull(source.bulge)) {
            result.lineTo(target);
            return;
        }

        const double lenght = QLineF{source, target}.length() * 0.5;

        if(qFuzzyIsNull(lenght) || std::isnan(lenght)) {
            result.lineTo(target);
            return;
        }

        const double height = lenght * source.bulge;
        const double radius = (height * height + lenght * lenght) / (height * 2);

        QLineF l2 = QLineF{(source + target) / 2, target}.normalVector();
        l2.setLength(height);
        Point center{l2.p2()};

        const double ax2 = source.x * source.x;
        const double bx2 = target.x * target.x;
        const double cx2 = center.x * center.x;
        const double ay2 = source.y * source.y;
        const double by2 = target.y * target.y;
        const double cy2 = center.y * center.y;
        const double d
            = source.x * target.y
            + source.y * center.x
            - target.y * center.x
            - source.x * center.y
            - target.x * source.y
            + target.x * center.y;

        center = {
            +0.5 / d * (                          //
                source.y * cx2 + source.y * cy2   //
                + target.y * ax2 + target.y * ay2 //
                + center.y * bx2 + center.y * by2 //
                - source.y * bx2 - source.y * by2 //
                - target.y * cx2 - target.y * cy2 //
                - center.y * ax2 - center.y * ay2),
            -0.5 / d * (                          //
                source.x * cx2 + source.x * cy2   //
                + target.x * ax2 + target.x * ay2 //
                + center.x * bx2 + center.x * by2 //
                - source.x * bx2 - source.x * by2 //
                - target.x * cx2 - target.x * cy2 //
                - center.x * ax2 - center.x * ay2),
            0};

        const Point rad{radius, radius};

        const Point p1 = source - center;
        const Point p2 = target - center;
        const double asource = std::atan2(p1.y, p1.x);
        const double atarget = std::atan2(p2.y, p2.x);

        double aspan = atarget - asource;
        const bool isClockwise = source.bulge > 0;

        if /**/ (aspan < -M_PI || (qFuzzyCompare(aspan, -M_PI) && !isClockwise))
            aspan += 2.0 * M_PI;
        else if(aspan > M_PI || (qFuzzyCompare(aspan, M_PI) && isClockwise))
            aspan -= 2.0 * M_PI;

        const QRectF rect{center + rad, center - rad};
        result.arcTo(rect.normalized(), qRadiansToDegrees(-asource), qRadiansToDegrees(-aspan));
    };

    if(size() == 2 && qFuzzyCompare(std::abs(front().bulge), 1.) && qFuzzyCompare(front().bulge, back().bulge)) {
        Point xy = back() - front();
        double d = std::sqrt(xy.x * xy.x + xy.y * xy.y) / 2;
        result.addEllipse(front() + back() / 2, d, d);
        // qWarning() << result;
        return result;
    }

    for(uint32_t i = 0, s = size() - 1; i < s; ++i) addSeg(at(i), at(i + 1));

    if(is_closed()) addSeg(back(), front());

    return result;
#endif

    // return toQPainterPathNoInvert();
    // return toQPainterPathSimpleNoInvert();
    // return toQPainterPathCubicNoInvert();
    // return toQPainterPath();
    // return toQPainterPathSimple();
}

#if 0

QPainterPath Path::toQPainterPath() const {
    QPainterPath path;

    if(empty()) return path;

    // Начальная точка
    path.moveTo(front().x, -front().y); // Инвертируем Y

    for(size_t i = 1; i < size(); ++i) {
        const cavc_vertex& prev = at(i - 1);
        const cavc_vertex& curr = at(i);

        // Преобразуем координаты с учетом инверсии Y
        QPointF startPoint(prev.x, -prev.y);
        QPointF endPoint(curr.x, -curr.y);

        if(std::abs(prev.bulge) < 1e-12) {
            // Линейный сегмент
            path.lineTo(endPoint);
        } else {
            // Дуговой сегмент
            // Вычисляем параметры дуги по bulge
            double bulge = prev.bulge;

            // Находим вектор между точками
            double dx = curr.x - prev.x;
            double dy = curr.y - prev.y; // Работаем с оригинальными координатами

            // Длина хорды
            double chordLength = std::sqrt(dx * dx + dy * dy);

            if(chordLength < 1e-12) {
                path.lineTo(endPoint);
                continue;
            }

            // Вычисляем угол охвата дуги
            double angle = 4.0 * std::atan(std::abs(bulge));

            // Радиус дуги
            double radius = chordLength / (2.0 * std::sin(angle / 2.0));

            // Находим центр дуги
            double s = bulge > 0 ? 1.0 : -1.0;

            // Расстояние от середины хорды до центра
            double h = radius * std::cos(angle / 2.0);

            // Вектор хорды
            double chordDirX = dx / chordLength;
            double chordDirY = dy / chordLength;

            // Перпендикулярный вектор (повернутый на 90 градусов)
            double perpX = -chordDirY;
            double perpY = chordDirX;

            // Середина хорды
            double midX = prev.x + dx / 2.0;
            double midY = prev.y + dy / 2.0;

            // Центр дуги (с учетом знака bulge и ориентации)
            double centerX = midX + s * h * perpX;
            double centerY = midY + s * h * perpY;

            // Начальный и конечный углы (в градусах)
            // Qt использует углы в градусах, где 0° - это 3 часа, положительное направление - против часовой стрелки

            // Векторы от центра к точкам
            double startVecX = prev.x - centerX;
            double startVecY = prev.y - centerY;
            double endVecX = curr.x - centerX;
            double endVecY = curr.y - centerY;

            // Углы в радианах (математическая система: 0° = восток, против часовой стрелки)
            double startAngleRad = std::atan2(startVecY, startVecX);
            double endAngleRad = std::atan2(endVecY, endVecX);

            // Конвертируем в градусы
            double startAngleDeg = startAngleRad * 180.0 / M_PI;
            double endAngleDeg = endAngleRad * 180.0 / M_PI;

            // Вычисляем угол охвата для Qt
            double sweepAngleDeg = 0.0;

            if(bulge > 0) {
                // Положительный bulge: против часовой стрелки
                sweepAngleDeg = endAngleDeg - startAngleDeg;
                if(sweepAngleDeg <= 0) {
                    sweepAngleDeg += 360.0;
                }
            } else {
                // Отрицательный bulge: по часовой стрелке
                sweepAngleDeg = endAngleDeg - startAngleDeg;
                if(sweepAngleDeg >= 0) {
                    sweepAngleDeg -= 360.0;
                }
            }

            // Для Qt arcTo нужно преобразовать координаты
            // Qt ожидает прямоугольник, ограничивающий эллипс
            double rectX = centerX - radius;
            double rectY = centerY - radius;
            double rectSize = 2.0 * radius;

            // Преобразуем координаты с учетом инверсии Y
            rectY = -centerY - radius; // Инвертируем Y для центра и вычитаем радиус

            // Создаем подпуть для дуги
            QPainterPath arcPath;
            arcPath.moveTo(startPoint);
            arcPath.arcTo(rectX, rectY, rectSize, rectSize,
                -startAngleDeg, -sweepAngleDeg); // Инвертируем углы

            // Добавляем дугу к основному пути
            path.arcTo(rectX, rectY, rectSize, rectSize,
                -startAngleDeg, -sweepAngleDeg);
        }
    }

    // Если путь замкнутый, замыкаем его
    if(size() > 2 && std::abs(front().x - back().x) < 1e-12 && std::abs(front().y - back().y) < 1e-12) {
        path.closeSubpath();
    }

    return path;
}

QPainterPath Path::toQPainterPathSimple() const {
    QPainterPath path;

    if(empty()) return path;

    // Начальная точка
    path.moveTo(front());

    auto draw = [&path](const cavc_vertex prev, const cavc_vertex curr) {
        QPointF endPoint(curr.x, -curr.y);

        if(std::abs(prev.bulge) < 1e-12) {
            // Линейный сегмент
            path.lineTo(endPoint);
        } else {
            // Для дуги используем аппроксимацию через квадратичную кривую
            // Это упрощенный подход, но он работает для большинства случаев

            // Находим контрольную точку для квадратичной кривой Безье
            double bulge = prev.bulge;

            // Середина хорды
            double midX = (prev.x + curr.x) / 2.0;
            double midY = (prev.y + curr.y) / 2.0;

            // Высота дуги
            double dx = curr.x - prev.x;
            double dy = curr.y - prev.y;
            double chordLength = std::sqrt(dx * dx + dy * dy);

            // Высота дуги от середины хорды
            double h = std::abs(bulge) * chordLength / 2.0;

            // Перпендикуляр к хорде
            double perpX = -dy / chordLength;
            double perpY = dx / chordLength;

            // Контрольная точка
            double ctrlX = midX + h * perpX * (bulge > 0 ? 1 : -1);
            double ctrlY = midY + h * perpY * (bulge > 0 ? 1 : -1);

            // Добавляем квадратичную кривую
            path.quadTo({ctrlX, -ctrlY}, endPoint);
        }
    };

    for(size_t i = 1; i < size(); ++i)
        draw(at(i - 1), at(i));

    // Замыкание пути, если нужно
    if(is_closed()) draw(back(), front());

    // Замыкание пути, если нужно
    // if(size() > 2 && std::abs(front().x - back().x) < 1e-12 && std::abs(front().y - back().y) < 1e-12) {
    //     path.closeSubpath();
    // }

    return path;
}

QPainterPath Path::toQPainterPathNoInvert() const {

    QPainterPath path;

    if(empty()) return path;

    // Начальная точка
    path.moveTo(front());

    auto draw = [&path](const Point prev, const Point curr) {
        QPointF endPoint(curr);

        if(std::abs(prev.bulge) < 1e-12) {
            // Линейный сегмент
            path.lineTo(endPoint);
        } else {
            // Дуговой сегмент
            double bulge = prev.bulge;

            // Находим вектор между точками
            Point d = curr - prev;

            // Длина хорды
            double chordLength = std::sqrt(d.x * d.x + d.y * d.y);

            if(qFuzzyIsNull(chordLength)) {
                path.lineTo(endPoint);
                return;
            }

            // Вычисляем угол охвата дуги
            double angle = 4.0 * std::atan(std::abs(bulge));

            // Радиус дуги
            double radius = chordLength / (2.0 * std::sin(angle / 2.0));

            // Находим центр дуги
            double s = bulge > 0 ? 1.0 : -1.0;

            // Расстояние от середины хорды до центра
            double h = radius * std::cos(angle / 2.0);

            // Вектор хорды
            Point chordDir = d / chordLength;

            // Перпендикулярный вектор (повернутый на 90 градусов)
            Point perp = {chordDir.x, -chordDir.y};

            // Середина хорды
            Point mid = prev + d / 2.0;

            // Центр дуги (с учетом знака bulge и ориентации)
            Point center = mid + perp * s * h;

            // Начальный и конечный углы (в градусах)
            // Qt использует углы в градусах, где 0° - это 3 часа, положительное направление - против часовой стрелки

            // Векторы от центра к точкам
            Point startVec = prev - center;
            Point endVec = curr - center;

            // Углы в радианах (математическая система: 0° = восток, против часовой стрелки)
            double startAngleRad = std::atan2(startVec.y, startVec.x);
            double endAngleRad = std::atan2(endVec.y, endVec.x);

            // Конвертируем в градусы
            double startAngleDeg = startAngleRad * 180.0 / M_PI;
            double endAngleDeg = endAngleRad * 180.0 / M_PI;

            // Вычисляем угол охвата для Qt
            double sweepAngleDeg = endAngleDeg - startAngleDeg;

            if(bulge > 0) {
                // Положительный bulge: против часовой стрелки
                if(sweepAngleDeg <= 0) sweepAngleDeg += 360.0;
            } else {
                // Отрицательный bulge: по часовой стрелке
                if(sweepAngleDeg >= 0) sweepAngleDeg -= 360.0;
            }

            // sweepAngleDeg = 360 + sweepAngleDeg;
            // Для Qt arcTo: прямоугольник, ограничивающий эллипс
            Point rect = center - radius;
            double rectSize = 2.0 * radius;

            // Добавляем дугу
            path.arcTo(rect.x, rect.y, rectSize, rectSize, -startAngleDeg, -sweepAngleDeg);
        }
    };
    for(size_t i{1}; i < size(); ++i) draw(at(i - 1), at(i));

    if(is_closed()) {
        draw(back(), front());
        path.closeSubpath();
    } else if(size() > 2 && front() == back()) // Если путь замкнутый, замыкаем его
        path.closeSubpath();

    return path;
}

QPainterPath Path::toQPainterPathSimpleNoInvert() const {
    QPainterPath path;

    if(empty()) return path;

    // Начальная точка
    path.moveTo(front().x, front().y);

    auto draw = [&path](const Point prev, const Point curr) {
        QPointF endPoint(curr);

        if(std::abs(prev.bulge) < 1e-12) {
            // Линейный сегмент
            path.lineTo(endPoint);
        } else {
            // Аппроксимация дуги квадратичной кривой Безье
            double bulge = prev.bulge;

            // Середина хорды
            double midX = (prev.x + curr.x) / 2.0;
            double midY = (prev.y + curr.y) / 2.0;

            // Вычисляем вектор хорды и его длину
            double dx = curr.x - prev.x;
            double dy = curr.y - prev.y;
            double chordLength = std::sqrt(dx * dx + dy * dy);

            // Высота дуги от середины хорды
            double h = std::abs(bulge) * chordLength / 2.0;

            // Перпендикуляр к хорде
            double perpX = -dy / chordLength;
            double perpY = dx / chordLength;

            // Контрольная точка для квадратичной кривой Безье
            double ctrlX = midX + h * perpX * (bulge < 0 ? 1 : -1);
            double ctrlY = midY + h * perpY * (bulge < 0 ? 1 : -1);

            // Добавляем квадратичную кривую
            path.quadTo({ctrlX, ctrlY}, endPoint);
        }
    };
    for(size_t i = 1; i < size(); ++i) draw(at(i - 1), at(i));

    if(is_closed()) draw(back(), front());

    // Замыкание пути, если нужно
    // if(size() > 2 && std::abs(front().x - back().x) < 1e-12 && std::abs(front().y - back().y) < 1e-12)         path.closeSubpath();

    return path;
}

QPainterPath Path::toQPainterPathCubicNoInvert() const {
    QPainterPath path;

    if(size() < 2) return path;

    // Начальная точка
    path.moveTo(front());

    auto draw = [&path](const Point prev, const Point curr) {
        QPointF endPoint(curr.x, curr.y);

        if(std::abs(prev.bulge) < 1e-12) {
            // Линейный сегмент
            path.lineTo(endPoint);
        } else {
            // Аппроксимация дуги кубической кривой Безье
            double bulge = prev.bulge;

            // Вычисляем параметры дуги
            double dx = curr.x - prev.x;
            double dy = curr.y - prev.y;
            double chordLength = std::sqrt(dx * dx + dy * dy);

            if(chordLength < 1e-12) {
                path.lineTo(endPoint);
                return;
            }

            // Угол охвата дуги
            double angle = 4.0 * std::atan(std::abs(bulge));

            // Радиус дуги
            double radius = chordLength / (2.0 * std::sin(angle / 2.0));

            // Коэффициент для контрольных точекCirclePath кубической кривой Безье
            // (аппроксимация дуги окружности)
            double k = (4.0 / 1.2) * std::tan(angle / 8.0);

            // Вектор хорды
            double chordDirX = dx / chordLength;
            double chordDirY = dy / chordLength;

            // Перпендикулярный вектор
            double perpX = -chordDirY;
            double perpY = chordDirX;

            // Середина хорды
            double midX = prev.x + dx / 2.0;
            double midY = prev.y + dy / 2.0;

            // Длина перпендикуляра до центра дуги
            double h = radius * std::cos(angle / 2.0);

            // Центр дуги
            double s = bulge > 0 ? 1.0 : -1.0;
            double centerX = midX + s * h * perpX;
            double centerY = midY + s * h * perpY;

            // Векторы от центра к началу и концу дуги
            double vecStartX = prev.x - centerX;
            double vecStartY = prev.y - centerY;
            double vecEndX = curr.x - centerX;
            double vecEndY = curr.y - centerY;

            // Контрольные точки для кубической кривой Безье
            double ctrl1X = prev.x + k * (-vecStartY) * s;
            double ctrl1Y = prev.y + k * vecStartX * s;
            double ctrl2X = curr.x + k * vecEndY * s;
            double ctrl2Y = curr.y + k * (-vecEndX) * s;

            // Добавляем кубическую кривую
            path.cubicTo({ctrl1X, ctrl1Y}, {ctrl2X, ctrl2Y}, endPoint);
        }
    };
    for(size_t i = 1; i < size(); ++i) draw(at(i - 1), at(i));

    if(is_closed()) draw(back(), front());

    // Замыкание пути, если нужно
    // if(size() > 2 && std::abs(front().x - back().x) < 1e-12 && std::abs(front().y - back().y) < 1e-12) path.closeSubpath();

    return path;
}
#endif

} // namespace CC
