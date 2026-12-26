/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "shape.h"
#include "graphicsview.h"
#include "math.h"

#include <QIcon>

using Shapes::Handle;

namespace ShPoly {

Shape::Shape(Shapes::Plugin* plugin, QPointF pt1, QPointF pt2)
    : AbstractShape{plugin} {
    if(!std::isnan(pt1.x())) {
        handles = {
            Handle{(pt1 + pt2) / 2, Handle::Center},
            Handle{pt1},
            Handle{(pt1 + pt2) / 2, Handle::Adder},
            Handle{pt2}
        };
        redraw();
    }
    App::grView().addItem(this);
}

void Shape::rebuild() {
    if(handles.empty()) return;
    // Раскладка: [0] — маркер центра, углы на нечётных индексах, средние
    // ручки сегментов между ними; у замкнутой полилинии в хвосте лежит
    // средняя ручка замыкающего сегмента (последний угол -> первый).
    // Красная ручка -- центр габарита: её сдвиг везёт всю ломаную. Прежний
    // центр -- у ещё не перестроенного shape_.
    if(curHandle == handles.data() && handles.size() >= 4) {
        const QPointF delta = handles[0] - shape_.boundingRect().center();
        for(Handle& h: handles | v::drop(1)) h += delta;
    }
    // Без проверки редактируемости: правка в таблице у фигуры без ручек
    // тоже должна подтянуть средние ручки, иначе дуга прыгает.
    if(curHandle && curHandle != handles.data()) {
        if(curHandle->type() == Handle::Adder) {
            if(static_cast<Editor*>(plugin->editor())->arcAddMode()) {
                // в режиме дуг средняя ручка не делит сегмент, а гнёт его
                curHandle->setType(Handle::Center2);
            } else {
                // потащили среднюю ручку — сегмент делится новым углом
                const bool tail = curHandle == &handles.back(); // замыкающий сегмент
                const QPointF next = tail ? handles[1] : curHandle[+1];
                const QPointF corner = *curHandle; // угол -- там, куда потащили
                *curHandle = (curHandle[-1] + corner) / 2;
                std::initializer_list<Handle> pts{
                    {corner,              Handle::Corner},
                    {(next + corner) / 2, Handle::Adder },
                };
                HIt it{++curHandle};
                curHandle = handles.insert(it, pts).base();
            }
        }
        if(curHandle->type() == Handle::Center2) {
            // центр дуги живёт на серединном перпендикуляре хорды
            *curHandle = arcCenter(size_t(curHandle - handles.data()));
        } else if(curHandle->type() == Handle::Corner) {
            const size_t minSize = closed ? 7 : 4; // замкнутой оставляем минимум треугольник
            if(curHandle != handles.data() + 1) {
                if(handles.size() > minSize && *curHandle == curHandle[-2]) {
                    curHandle = handles.erase(HIt{curHandle - 2}, HIt{curHandle}).base();
                } else {
                    updMiddle(size_t(curHandle - handles.data()) - 1);
                }
            }
            if(curHandle != lastCorner()) {
                if(handles.size() > minSize && *curHandle == curHandle[+2]) {
                    curHandle = handles.erase(HIt{curHandle}, HIt{curHandle + 2}).base();
                } else {
                    updMiddle(size_t(curHandle - handles.data()) + 1);
                }
            }
            if(closed) // замыкающая средняя ручка следует за крайними углами
                updMiddle(handles.size() - 1);
        }
    }

    Geo::Polyline curve;
    curve.reserve(handles.size() / 2);
    // прогиб сегмента пишется на его начальной вершине; последняя средняя
    // ручка есть только у замкнутой — у открытой последний угол без прогиба
    for(size_t i = 1; i < handles.size(); i += 2)
        curve.emplace_back(handles[i], i + 1 < handles.size() ? segBulge(i + 1) : 0.0);

    if(closed) curve.close();
    curves_ = {std::move(curve)};
    shape_ = Geo::toPath(curves_);

    // Центральная ручка -- центр габарита: центр масс многоугольника не
    // годится ни для открытой полилинии, ни для дуг (прогибов).
    if(handles.size() >= 4) // два угла, то есть хотя бы один сегмент
        handles[0] = shape_.boundingRect().center();
}

QString Shape::name() const { return QObject::tr("Line"); }

QIcon Shape::icon() const { return QIcon::fromTheme(u"draw-line"_s); }

void Shape::setPt(const QPointF& pt) {
    curHandle = (--handles.end()).base();
    *curHandle = pt;
    curHandle[-1] = QLineF{curHandle[-2], pt}.center();
    curHandle = {};
    redraw();
}

// Пока ломаную рисуют, последний угол «плавающий» -- идёт за курсором,
// поставленный перед ним -- handles[n - 3].
bool Shape::addPt(const QPointF& pt) {
    const size_t n = handles.size();
    const auto dropFloating = [this] { handles.resize(handles.size() - 2); };
    if(std::isnan(pt.x())) { // конец рисования
        // Правый щелчок там, где был последний левый, не даёт нулевого сегмента.
        if(n > 4 && handles.back() == handles[n - 3]) dropFloating(), redraw();
        return false;
    }
    if(n >= 4 && pt == handles[n - 3]) return true; // двойной щелчок: точка уже стоит
    if(pt == handles[1]) {
        // Щелчок в первую точку замыкает контур, если поставлено хотя бы три
        // угла; плавающий угол сел на первый и не нужен.
        if(n < 8) return true; // замыкать нечего -- вышла бы складка
        dropFloating();
        setClosed(true);
        return false;
    }
    handles.back() = pt; // плавающий угол встаёт в точку щелчка
    handles[n - 2] = QLineF{handles[n - 3], pt}.center();
    handles.emplace_back(pt, Handle::Adder); // и следом новый плавающий
    handles.emplace_back(pt);
    redraw();
    return true;
}

bool Shape::undoPt() {
    const size_t n = handles.size();
    if(n <= 4) return false; // поставлена одна точка
    const QPointF cursor = handles.back();
    handles.resize(n - 2);
    setPt(cursor); // плавающий угол остаётся под курсором
    return true;
}

void Shape::setCurves(Geo::Polylines curves, int /*param*/) {
    if(curves.empty() || curves.front().size() < 2) return;
    Geo::Polyline curve{std::move(curves.front())};
    // Дуга здесь -- центр и два угла, то есть не больше полуокружности.
    Geo::splitArcs(curve, std::numbers::pi + 1e-7);
    closed = curve.closed;
    handles.assign(1, Handle{{}, Handle::Center});
    for(size_t i{}; i < curve.size(); ++i) {
        handles.emplace_back(curve[i]);
        if(i + 1 == curve.size() && !closed) break;
        const QPointF a = curve[i], b = curve[(i + 1) % curve.size()], mid = (a + b) / 2;
        const auto arc = Geo::arcOf(a, b, curve[i].bulge);
        if(!arc) {
            handles.emplace_back(mid, Handle::Adder);
            continue;
        }
        // Сторону, в которую дуга выгнута, говорит сторона центра (segBulge).
        // Ровно на хорде, у полуокружности, он не говорит ничего -- сдвиг в
        // миллиардную долю хорды сторону сохраняет, как в фигуре «Дуга».
        const QPointF n{a.y() - b.y(), b.x() - a.x()}; // левая нормаль хорды
        const double t = QPointF::dotProduct(arc->center - mid, n) / QPointF::dotProduct(n, n);
        handles.emplace_back(mid + n * (arc->theta > 0 ? std::max(t, 1e-9) : std::min(t, -1e-9)), Handle::Center2);
    }
    curHandle = {};
    redraw();
}

bool Shape::isClosed() const { return closed; }

void Shape::setClosed(bool fl) {
    if(closed == fl) return;
    closed = fl;
    if(handles.size() > 2) {
        if(closed) // средняя ручка замыкающего сегмента
            handles.emplace_back((handles[1] + handles.back()) / 2, Handle::Adder);
        else if(handles.back().type() != Handle::Corner)
            handles.pop_back();
    }
    curHandle = {};
    redraw();
}

Shapes::Handle* Shape::lastCorner() const {
    return handles.data() + handles.size() - (closed ? 2 : 1);
}

QPointF Shape::nextCorner(size_t midIdx) const {
    return midIdx + 1 < handles.size() ? handles[midIdx + 1] : handles[1];
}

QPointF Shape::arcCenter(size_t midIdx) const {
    const QPointF a = handles[midIdx - 1], b = nextCorner(midIdx);
    const QPointF mid = (a + b) / 2;
    const QPointF n{a.y() - b.y(), b.x() - a.x()}; // левая нормаль хорды
    const double nn = QPointF::dotProduct(n, n);
    if(qFuzzyIsNull(nn)) return mid; // вырожденный сегмент
    const double t = QPointF::dotProduct(handles[midIdx] - mid, n) / nn;
    return mid + n * t;
}

double Shape::segBulge(size_t midIdx) const {
    const Handle& h = handles[midIdx];
    if(h.type() != Handle::Center2) return 0.0;
    const QPointF a = handles[midIdx - 1], b = nextCorner(midIdx);
    if(a == b) return 0.0;
    const QPointF n{a.y() - b.y(), b.x() - a.x()};
    const double t = QPointF::dotProduct(QPointF{h} - (a + b) / 2, n);
    // центр слева от хорды — обход Ccw: из двух дуг между углами берётся
    // меньшая (до полуокружности), выгнутая от центра
    return Geo::bulgeOf(a, b, h, t > 0 ? Geo::Vertex::Ccw : Geo::Vertex::Cw);
}

void Shape::updMiddle(size_t midIdx) {
    Handle& h = handles[midIdx];
    if(h.type() == Handle::Center2) h = arcCenter(midIdx);
    else h = (handles[midIdx - 1] + nextCorner(midIdx)) / 2;
}

namespace {

constexpr double cross(QPointF a, QPointF b) { return a.x() * b.y() - a.y() * b.x(); }

// Знаковый угол поворота from -> to, (-pi, pi]
double signedAngle(QPointF from, QPointF to) {
    return std::atan2(cross(from, to), QPointF::dotProduct(from, to));
}

// Касательная сегмента p1 -> p2 с прогибом bulge в его точке at (p1 или p2):
// у прямой — направление сегмента, у дуги — перпендикуляр к радиусу в
// сторону обхода.
QPointF tangentAt(QPointF p1, QPointF p2, double bulge, QPointF at) {
    if(auto arc = Geo::arcOf(p1, p2, bulge)) {
        const QPointF radial = at - arc->center;
        return arc->theta > 0 ? QPointF{-radial.y(), radial.x()}
                              : QPointF{radial.y(), -radial.x()};
    }
    return p2 - p1;
}

} // namespace

bool Shape::handleDoubleClick(Shapes::Handle& handle) {
    if(handle.type() != Handle::Center2) return false;

    const size_t idx = size_t(&handle - handles.data());
    const size_t size = handles.size();
    const QPointF a = handles[idx - 1], b = nextCorner(idx);
    if(a == b) return true;
    const QPointF chord = b - a;

    // Касательный угол дуги: theta = 2 * (угол между касательной соседа и
    // хордой). Точное касание обоих соседей разом недостижимо — концы дуги
    // пришиты к углам, свободен один прогиб, — поэтому при двух соседях
    // берётся среднее двух углов.
    double theta{};
    int cnt{};
    if(idx - 1 > 1 || closed) { // у угла a есть входящий сегмент
        const size_t mIn = idx - 1 > 1 ? idx - 2 : size - 1;
        const QPointF p = mIn > 1 ? QPointF{handles[mIn - 1]} : QPointF{*lastCorner()};
        theta += 2.0 * signedAngle(tangentAt(p, a, segBulge(mIn), a), chord);
        ++cnt;
    }
    const size_t bIdx = idx + 1 < size ? idx + 1 : 1;
    if(bIdx + 1 < size || closed) { // у угла b есть исходящий сегмент
        const size_t mOut = bIdx + 1 < size ? bIdx + 1 : 2;
        if(mOut != idx) { // не сам редактируемый сегмент (две вершины по кругу)
            theta += 2.0 * signedAngle(chord, tangentAt(b, nextCorner(mOut), segBulge(mOut), b));
            ++cnt;
        }
    }
    if(!cnt) return true; // соседей нет — не к чему касаться

    theta /= cnt;
    if(std::abs(theta) < 1e-3) { // почти прямая — сегмент выпрямляется
        handle.setType(Handle::Adder);
        handle = (a + b) / 2;
    } else {
        // модель «центр на биссектрисе» выражает дугу до полуокружности
        theta = std::clamp(theta, -std::numbers::pi + 1e-6, std::numbers::pi - 1e-6);
        handle = Geo::arcOf(a, b, Geo::bulgeOf(theta))->center;
    }
    redraw();
    return true;
}

} // namespace ShPoly

#include "moc_shape.cpp"
