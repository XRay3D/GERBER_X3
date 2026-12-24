#include "geo/polygon.h"
#include "cgal.h"
#include "geo/cancel.h"
#include "geo/geo_json.h"

#include <QPainterPath>

namespace Geo {

using namespace Cgal;

bool isExactContour(const Polyline& contour) {
    return contour.closed && contour.size() >= 2 && toGPoly(contour).has_value();
}

namespace {

// Контур, СХЛОПНУВШИЙСЯ при материализации. В точном представлении он был
// настоящим, но состоял из микрокривых: toPolyline сваривает их по
// exitWeldTolerance, и от целого контура остаётся точка либо волосок между
// двумя вершинами.
//
// Родина таких -- офсет: там, где граница подходит к себе вплотную, сжатие
// сводит целый кусок региона в ниточку. Наружу его отдавать нельзя. Обратно
// в точную геометрию он не пройдёт (isExactContour выше), в дереве
// вложенности ничего не ограничивает, а в траектории фрезы это врезка,
// подъём и ни одного миллиметра хода.
bool isCollapsed(const Polyline& contour) {
    if(contour.size() < 2) return true;
    // Две вершины -- контур только с прогибом: окружность. Без него это ход
    // туда и обратно по одному отрезку.
    if(contour.size() == 2 && !contour.front().isArc() && !contour.back().isArc()) return true;
    return contour.perimeter() <= exitWeldTolerance;
}

} // namespace

// ---------------------------------------------------------------------------
// Polygon
// ---------------------------------------------------------------------------

struct Polygon::Impl {
    GPolyWH exact;

    // ПУСТОЙ полигон от НЕОГРАНИЧЕННОГО по одному exact не отличить: у
    // Polygon_with_holes_2 и то и другое -- пустая внешняя граница, а CGAL
    // читает её однозначно как «вся плоскость». Что имелось в виду, знает
    // только тот, кто полигон построил, -- отсюда флаг, и по умолчанию он
    // снят: и полигон по умолчанию, и полигон из негодного контура означают
    // НИЧЕГО, а не всё. Разница не косметическая -- такой полигон,
    // объединённый с регионом, накрыл бы собой весь слой.
    bool unbounded{};

    // Полигон помечен пустотой: хранимое тело то же, но означает вычитание.
    // Ленивое, поэтому в точном представлении ничего не меняется -- только
    // выдача наружу.
    bool inverted{};

    // Dxf-вид -- материализуется по первому запросу и живёт рядом с точным
    // представлением, а не вместо него.
    mutable std::optional<Polyline> outerView;
    mutable std::optional<Polylines> holesView;

    void materialize() const {
        if(outerView) return;
        outerView = exact.is_unbounded() ? Polyline{} : toPolyline(exact.outer_boundary());
        Polylines holes;
        for(auto it = exact.holes_begin(); it != exact.holes_end(); ++it)
            holes.push_back(toPolyline(*it));
        holesView = std::move(holes);

        // Пустота выражается обратным обходом: внешняя граница по часовой,
        // дырки против. Другого способа сказать «это вычитается» у плоского
        // списка полилиний нет, и Polygons читает его ровно так.
        if(inverted) {
            outerView->reverse();
            for(Polyline& hole: *holesView) hole.reverse();
        }
    }

    // Тело в КАНОНИЧЕСКОМ виде, без разворота по флагу, -- для тех, кому
    // нужно само тело, а не то, что оно означает (сериализация, копирование).
    Polylines canonicalContours() const {
        Polylines contours;
        if(!exact.is_unbounded()) contours.push_back(toPolyline(exact.outer_boundary()));
        for(auto it = exact.holes_begin(); it != exact.holes_end(); ++it)
            contours.push_back(toPolyline(*it));
        return contours;
    }
};

// Impl здесь уже полон, поэтому все пять специальных функций-членов
// std::indirect выписывает сам -- включая ГЛУБОКУЮ копию, которую
// unique_ptr пришлось бы расписывать руками.
Polygon::Polygon() = default;
Polygon::~Polygon() = default;
Polygon::Polygon(const Polygon&) = default;
Polygon::Polygon(Polygon&&) noexcept = default;
Polygon& Polygon::operator=(const Polygon&) = default;
Polygon& Polygon::operator=(Polygon&&) noexcept = default;

Polygon::Polygon(Impl&& impl): impl_{std::in_place, std::move(impl)} { }

Polygon::Polygon(const Polyline& outer, const Polylines& holes) {
    auto boundary = toGPoly(outer);
    if(!boundary) return;

    std::vector<GPoly> exactHoles;
    for(const Polyline& hole: holes)
        if(auto pgn = toGPoly(hole)) {
            // toGPoly() приводит всё к обходу против часовой стрелки, а
            // дырку CGAL ждёт навстречу телу.
            pgn->reverse_orientation();
            exactHoles.push_back(std::move(*pgn));
        }
    impl_->exact = GPolyWH(*boundary, exactHoles.begin(), exactHoles.end());
}

bool Polygon::empty() const {
    return !impl_->unbounded && impl_->exact.outer_boundary().is_empty();
}

// std::size_t Polygon::size() const {
//     return impl_->exact.number_of_holes()+impl_->exact.;
// }

const Polyline& Polygon::outer() const {
    impl_->materialize();
    return *impl_->outerView;
}

const Polylines& Polygon::holes() const {
    impl_->materialize();
    return *impl_->holesView;
}

Polylines Polygon::contours() const {
    Polylines all;
    all.reserve(1 + holes().size());
    if(!isCollapsed(outer())) all.push_back(outer());
    for(const Polyline& hole: holes())
        if(!isCollapsed(hole)) all.push_back(hole);
    return all;
}

// Мерки берутся из точного представления напрямую (Cgal::area и соседи):
// bulge-вид для них не нужен вовсе, а если его ещё не материализовали, то
// и незачем -- он и сам по себе работа, и вершины в нём уже округлены.
double Polygon::area() const { return Cgal::area(impl_->exact); }

double Polygon::perimeter() const { return Cgal::perimeter(impl_->exact); }

QRectF Polygon::boundingRect() const {
    // Прямо из точного представления, но СВОИМ обходом кривых, а не
    // GPoly::bbox(): тот у всякой дуги растягивает габарит до края опорной
    // окружности, и штрих вдоль четверти дуги вырастал бы на её радиус.
    // Дырки лежат внутри внешней границы и расширить его не могут.
    if(impl_->exact.is_unbounded()) return {};
    return Cgal::boundingRect(impl_->exact.outer_boundary());
}

bool Polygon::isUnbounded() const { return impl_->unbounded; }

bool Polygon::isInverted() const { return impl_->inverted; }

Polygon& Polygon::invert() {
    impl_->inverted = !impl_->inverted;
    // Bulge-вид материализован в ту сторону, что была до переключения, --
    // пересоберётся при следующем обращении.
    impl_->outerView.reset();
    impl_->holesView.reset();
    return *this;
}

bool Polygon::contains(QPointF point) const {
    // Габарит отсекает заведомо чужие точки одним сравнением; остальное --
    // счёт пересечений по точным кривым, без QPainterPath.
    //
    // Пустое тело даёт false в обе стороны: вычитать нечего, и «наоборот»
    // тут отвечать не на что -- иначе пустая пустота накрыла бы всю
    // плоскость, разойдясь и с empty(), и с тем, что даст Polygons.
    if(empty()) return false;
    const bool inside = [&] {
        if(!impl_->exact.is_unbounded() && !boundingRect().contains(point)) return false;
        return Cgal::contains(impl_->exact, point);
    }();
    return impl_->inverted ? !inside : inside;
}

QPainterPath Polygon::toPath() const {
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    // Прямо из точных кривых, минуя bulge-вид: он для отрисовки не нужен, а
    // лишний перевод только копил бы погрешность. Дырки идут навстречу телу
    // (канон CGAL), так что WindingFill вычитает их сам -- в отличие от
    // EvenOdd, который «вычел» бы и законный остров внутри дырки.
    if(impl_->exact.is_unbounded()) return path;
    Cgal::appendToPath(path, impl_->exact.outer_boundary());
    for(auto it = impl_->exact.holes_begin(); it != impl_->exact.holes_end(); ++it)
        Cgal::appendToPath(path, *it);

    // Пустота рисуется встречным направлением: добавленная к чужому пути с
    // WindingFill, она из него вычтется -- ровно то, что и означает.
    if(impl_->inverted) {
        path = path.toReversed();
        path.setFillRule(Qt::WindingFill);
    }
    return path;
}

// ---------------------------------------------------------------------------
// Polygons
// ---------------------------------------------------------------------------

// Регион живёт в одном из двух видов, и хотя бы один из них есть всегда.
//
// РАЗБИЕНИЕ -- точное, одно на весь регион: им считаются операции вообще.
// РОССЫПЬ -- разбиения нет, есть только список непересекающихся тел. Её отдают
// unite()/subtract() и операции над россыпями: слой в десятки тысяч тел так и живёт,
// потому что общее разбиение ему стоило бы минут и гигабайт, а нужно оно
// редко. Понадобилось -- строится из тел по первому требованию.
//
// Как и прочие ленивые виды, требование это не потокобезопасно: регион, общий
// для потоков, каждому отдаётся своей копией (см. InflateSeries).
struct Polygons::Impl {
private:
    mutable std::optional<PolySet> set_;
    mutable std::optional<std::vector<Polygon>> view_{std::in_place};

public:
    bool scattered() const { return !set_; }

    const PolySet& set() const {
        if(!set_) {
            std::vector<GPolyWH> parts{std::from_range,
                *view_ | std::views::transform([](const Polygon& body) -> const GPolyWH& { return body.impl().exact; })};
            try {
                joinAll(set_.emplace(), std::move(parts)); // на месте: перемещения у разбиения нет
            } catch(...) {
                set_.reset(); // отмена -- недостроенное разбиение не оставляем
                throw;
            }
        }
        return *set_;
    }

    // Разбиение под правку: разложенный вид после неё уже чужой.
    PolySet& edit() {
        set();
        view_.reset();
        return *set_;
    }

    const std::vector<Polygon>& view() const {
        if(!view_) {
            std::vector<GPolyWH> parts;
            set_->polygons_with_holes(std::back_inserter(parts));
            view_ = wrap(std::move(parts));
        }
        return *view_;
    }

    void scatter(std::vector<GPolyWH> bodies) {
        view_ = wrap(std::move(bodies));
        set_.reset();
    }

    bool empty() const { return view_ ? view_->empty() : set_->is_empty(); }
    std::size_t size() const { return view_ ? view_->size() : set_->number_of_polygons_with_holes(); }

    // Операция над россыпью: считается только задетое. Свои тела уходят в неё
    // без копии, так что прерванная отменой оставляет регион пустым.
    void combine(const std::vector<const GPolyWH*>& others, decltype(&joinGroups) operation) {
        std::vector<GPolyWH> bodies;
        bodies.reserve(view_->size());
        for(Polygon& polygon: *view_) bodies.push_back(std::move(polygon.impl().exact));
        view_->clear();
        scatter(operation(std::move(bodies), others));
    }

    // Тела россыпи -- операндом чужой операции.
    std::vector<const GPolyWH*> bodies() const {
        return {std::from_range, *view_ | std::views::transform([](const Polygon& body) { return &body.impl().exact; })};
    }

private:
    static std::vector<Polygon> wrap(std::vector<GPolyWH> parts) {
        std::vector<Polygon> polygons;
        polygons.reserve(parts.size());
        for(GPolyWH& part: parts) {
            Polygon::Impl impl;
            // Единственное место, где неограниченность БЕРЁТСЯ ИЗ CGAL: только
            // разбиение региона и может отдать кусок без внешней границы.
            impl.unbounded = part.is_unbounded();
            impl.exact = std::move(part);
            polygons.push_back(Polygon{std::move(impl)});
        }
        return polygons;
    }
};

Polygons::Polygons() = default;
Polygons::~Polygons() = default;
Polygons::Polygons(const Polygons&) = default;
Polygons::Polygons(Polygons&&) noexcept = default;
Polygons& Polygons::operator=(const Polygons&) = default;
Polygons& Polygons::operator=(Polygons&&) noexcept = default;

Polygons::Polygons(Impl&& impl): impl_{std::in_place, std::move(impl)} { }

// Полигон, помеченный пустотой, ВЫЧИТАЕТСЯ, а не объединяется -- ровно как
// контур обратного обхода в плоском списке. Из одной лишь пустоты регион
// выходит пустым: вычитать её не из чего, и это не оплошность, а то же
// самое, что даст Polygons{polygon.contours()}.
Polygons::Polygons(const Polygon& polygon) {
    if(!polygon.empty() && !polygon.isInverted()) impl_->edit().join(polygon.impl().exact);
}

Polygons::Polygons(std::initializer_list<Polygon> polygons) {
    // Сперва все тела, и лишь потом пустоты: вычитать надо из уже собранного,
    // иначе пустота, поданная раньше своего тела, не встретит его вовсе.
    for(const Polygon& polygon: polygons)
        if(!polygon.empty() && !polygon.isInverted()) impl_->edit().join(polygon.impl().exact);
    for(const Polygon& polygon: polygons)
        if(!polygon.empty() && polygon.isInverted()) impl_->edit().difference(polygon.impl().exact);
}

Polygons::Polygons(std::span<const Polygon> polygons) {
    // Тела -- одним объединением на всю пачку (многопоточным), пустоты --
    // следом и тоже разом: вычитать надо из уже собранного, иначе пустота,
    // поданная раньше своего тела, не встретит его вовсе.
    //
    // Сливер разбиения отсеивается ПОРОГОМ ПЛОЩАДИ -- тем же, что и у
    // отдельного контура в toGPoly. Цепочка булевых операций (как в
    // ApMacro::draw, где термал собирается раздельными union/difference)
    // изредка оставляет в разбиении именно такой кусок: с исчезающей
    // площадью, но самокасающейся границей -- valid как часть СВОЕГО
    // разбиения (там его никто не проверяет заново), но невалидный как
    // САМОСТОЯТЕЛЬНЫЙ Polygon_with_holes_2. General_polygon_set_2::join()
    // валидирует каждый переданный кусок сам и на такой границе не просто
    // предупреждает -- корёжит всю принимающую арену, а не только сам
    // сливер: получившийся регион заливается там, где должна была остаться
    // дырка. Дешевле выбросить его заранее, чем разбираться потом.
    std::vector<GPolyWH> solids, voids;
    solids.reserve(polygons.size());
    for(const Polygon& polygon: polygons)
        if(!polygon.empty() && !isSliver(polygon.impl().exact))
            (polygon.isInverted() ? voids : solids).push_back(polygon.impl().exact);

    PolySet& region = impl_->edit();
    joinAll(region, std::move(solids));
    if(!voids.empty()) {
        PolySet holes;
        joinAll(holes, std::move(voids));
        region.difference(holes);
    }
}

namespace {

// Тела многих регионов одним списком. Разложение берётся прямо из разбиения,
// мимо кэша Polygons::all(): объекту слоя он обычно больше не понадобится, а
// памяти занял бы столько же, сколько сама заливка. Сливеры отсеиваются тем же
// порогом и по той же причине, что и в конструкторе от span<Polygon>.
std::vector<GPolyWH> bodiesOf(std::span<const Polygons* const> regions) {
    std::vector<std::vector<GPolyWH>> pieces(regions.size());
    Cgal::parallelFor(regions.size(), [&](std::size_t i) {
        std::vector<GPolyWH>& mine = pieces[i];
        const Polygons::Impl& region = regions[i]->impl();
        if(region.scattered())
            for(const Polygon& body: region.view()) mine.push_back(body.impl().exact);
        else
            region.set().polygons_with_holes(std::back_inserter(mine));
        std::erase_if(mine, isSliver);
    });

    std::vector<GPolyWH> parts;
    parts.reserve(regions.size());
    for(std::vector<GPolyWH>& mine: pieces) {
        std::ranges::move(mine, std::back_inserter(parts));
        mine = {};
    }
    return parts;
}

} // namespace

Polygons& Polygons::unite(std::span<const Polygons* const> regions) {
    checkCancelled();
    std::vector<GPolyWH> parts = bodiesOf(regions);
    if(impl_->scattered() && std::ranges::none_of(parts, &GPolyWH::is_unbounded))
        impl_->combine({std::from_range, parts | std::views::transform([](const GPolyWH& p) { return &p; })}, joinGroups);
    else
        joinAll(impl_->edit(), std::move(parts)); // габарита нет -- группы не разделить
    return *this;
}

Polygons& Polygons::subtract(std::span<const Polygons* const> regions) {
    checkCancelled();
    std::vector<GPolyWH> parts = bodiesOf(regions);
    if(impl_->scattered() && std::ranges::none_of(parts, &GPolyWH::is_unbounded))
        impl_->combine({std::from_range, parts | std::views::transform([](const GPolyWH& p) { return &p; })}, subtractGroups);
    else {
        PolySet removed;
        joinAll(removed, std::move(parts));
        impl_->edit().difference(removed);
    }
    return *this;
}

Polygons::Polygons(const Polylines& contours) {
    // В плоском списке вложенность выражена одной лишь ориентацией: контур
    // с отрицательной площадью -- пустота внутри чьего-то тела. Регион =
    // объединение тел минус объединение пустот.
    //
    // Перевод в точный домен идёт в несколько потоков: у каждого контура
    // свой собственный свип, и контуры друг о друге ничего не знают.
    // Раскладка по телам и пустотам -- уже последовательная, чтобы порядок
    // не зависел от того, какой поток успел раньше.
    std::vector<std::optional<GPoly>> exact(contours.size());
    std::vector<char> isVoid(contours.size(), 0);
    Cgal::parallelFor(contours.size(), [&](std::size_t i) {
        const Polyline& contour = contours[i];
        if(!contour.closed || contour.size() < 2) return;
        isVoid[i] = contour.signedArea() < 0.0;
        exact[i] = toGPoly(contour);
    });

    std::vector<GPoly> solids, voids;
    for(std::size_t i = 0; i < contours.size(); ++i)
        if(exact[i]) (isVoid[i] ? voids : solids).push_back(std::move(*exact[i]));
    PolySet& region = impl_->edit();
    joinAll(region, std::move(solids));
    if(!voids.empty()) {
        PolySet holes;
        joinAll(holes, std::move(voids));
        region.difference(holes);
    }
}

Polygons Cgal::parity(std::vector<GPoly> contours) {
    Polygons region;
    xorAll(region.impl().edit(), std::move(contours));
    return region;
}

Polygons Cgal::unite(const Polylines& capsules) {
    std::vector<std::optional<GPoly>> exact(capsules.size());
    parallelFor(capsules.size(), [&](std::size_t i) { exact[i] = capsuleToGPoly(capsules[i]); });

    std::vector<GPoly> parts;
    parts.reserve(exact.size());
    for(std::optional<GPoly>& part: exact)
        if(part) parts.push_back(std::move(*part));

    Polygons region;
    joinAll(region.impl().edit(), std::move(parts));
    return region;
}

bool Polygons::empty() const { return impl_->empty(); }

std::size_t Polygons::size() const { return impl_->size(); }

const std::vector<Polygon>& Polygons::all() const { return impl_->view(); }

Polylines Polygons::contours() const {
    Polylines all;
    for(const Polygon& polygon: *this)
        all.append_range(polygon.contours());
    return all;
}

double Polygons::area() const {
    return std::transform_reduce(begin(), end(), 0.0, std::plus{},
        [](const Polygon& polygon) { return polygon.area(); });
}

QRectF Polygons::boundingRect() const {
    QRectF bounds;
    for(const Polygon& polygon: *this) {
        const QRectF own = polygon.boundingRect();
        if(own.isNull()) continue;
        bounds = bounds.isNull() ? own : bounds.united(own);
    }
    return bounds;
}

bool Polygons::contains(QPointF point) const {
    // Локализация точки прямо в разбиении: региону для этого не нужно
    // раскладываться на полигоны, а полигонам -- на контуры.
    const Traits::Point_2 query(K::FT(point.x()), K::FT(point.y()));
    return impl_->set().oriented_side(query) == CGAL::ON_POSITIVE_SIDE;
}

QPainterPath Polygons::toPath() const {
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    for(const Polygon& polygon: *this) path.addPath(polygon.toPath());
    return path;
}

Polygons Polygons::boundaryBand(double radius) const {
    Polygons band;
    if(radius > 0.0) joinAll(band.impl_->edit(), boundaryCapsules(impl_->set(), radius));
    return band;
}

// Отмена проверяется ПЕРЕД операцией: сам свип CGAL прервать нечем, он
// атомарен для вызывающего. Зато в цепочке (раздуть -> объединить -> вычесть)
// проверок оказывается столько же, сколько звеньев, и отмена срабатывает на
// ближайшей границе, а не по завершении всей цепочки.
Polygons& Polygons::operator|=(const Polygons& other) {
    checkCancelled();
    if(this == &other) return *this;
    if(impl_->scattered() && other.impl_->scattered())
        impl_->combine(other.impl_->bodies(), joinGroups);
    else
        impl_->edit().join(other.impl_->set());
    return *this;
}

Polygons& Polygons::operator|=(Polygons&& other) {
    if(!empty()) return *this |= std::as_const(other);
    checkCancelled();
    return *this = std::move(other);
}

Polygons& Polygons::operator&=(const Polygons& other) {
    checkCancelled();
    impl_->edit().intersection(other.impl_->set());
    return *this;
}

Polygons& Polygons::operator-=(const Polygons& other) {
    checkCancelled();
    if(this == &other) return *this = Polygons{};
    if(impl_->scattered() && other.impl_->scattered())
        impl_->combine(other.impl_->bodies(), subtractGroups);
    else
        impl_->edit().difference(other.impl_->set());
    return *this;
}

Polygons& Polygons::operator^=(const Polygons& other) {
    checkCancelled();
    impl_->edit().symmetric_difference(other.impl_->set());
    return *this;
}

Polygons& Polygons::invert() {
    checkCancelled();
    impl_->edit().complement();
    return *this;
}

// Определение здесь, а не рядом с прочими членами Polygon: ему нужен полный
// Polygons::Impl, а тот объявлен ниже по файлу.
Polygons Polygon::complement() const {
    // Через регион: у Polygon_with_holes_2 дополнения нет и быть не может --
    // кусков в нём столько же, сколько дырок, плюс один неограниченный.
    // Пометка пустотой сюда не вмешивается: она о том, как тело СОБИРАЮТ, а
    // дополняется само тело.
    Polygons region;
    if(!empty()) region.impl().edit().join(impl_->exact);
    return region.invert();
}

bool Polygons::isUnbounded() const {
    // По разбиению, а не по арифметике над габаритом: неограниченный кусок
    // приходит в нём отдельным полигоном без внешней границы, а разбиение
    // всё равно кэшировано.
    const std::vector<Polygon>& parts = all();
    return std::ranges::any_of(parts, [](const Polygon& part) { return part.isUnbounded(); });
}

// ---------------------------------------------------------------------------
// Точный перенос
// ---------------------------------------------------------------------------

Polygon translated(const Polygon& polygon, QPointF offset) {
    Polygon::Impl impl;
    impl.exact = Cgal::translate(polygon.impl().exact, offset.x(), offset.y());
    impl.inverted = polygon.isInverted();
    impl.unbounded = polygon.isUnbounded();
    return Polygon{std::move(impl)};
}

Polygons translated(const Polygons& polygons, QPointF offset) {
    // Конструктором, а не join по одному: он отсеивает сливеры разбиения, на
    // которых join портит всю область.
    std::vector<Polygon> parts;
    parts.reserve(polygons.size());
    for(const Polygon& polygon: polygons) parts.push_back(translated(polygon, offset));
    return Polygons{std::span<const Polygon>{parts}};
}

// ---------------------------------------------------------------------------
// Сериализация
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// JSON (см. кодировку в geo_json.h)
// ---------------------------------------------------------------------------

} // namespace Geo

using namespace Serial;
using Geo::Polygon, Geo::Polygons, Geo::Polyline, Geo::Polylines;

namespace {

// Ниточка: толщины у контура нет, терять в нём нечего (NaN -- сюда же).
bool isThread(double area, double perimeter) {
    return !(std::abs(area) > perimeter * Geo::exitWeldTolerance);
}

// Область записанного контура, который точный домен целиком не взял.
Polygons mended(const Polyline& contour) {
    if(isThread(contour.signedArea(), contour.perimeter())) return {};
    const Polygons region = Geo::Cgal::parity(Geo::Cgal::toValidParts(contour));
    // Пересечение от округления даёт ещё и лепестки без толщины.
    std::vector<Polygon> bodies;
    for(const Polygon& body: region)
        if(!isThread(body.area(), body.perimeter())) bodies.push_back(body);
    if(bodies.empty())
        qWarning("Polygon: контур из проекта отброшен (вершин %zu, площадь %.9g)", contour.size(), contour.area());
    return Polygons{std::span<const Polygon>{bodies}};
}

// Тело из записанных контуров. Граница, касающаяся сама себя в точке, законна:
// дорожка упёрлась концом в край выреза, и вырез обходят, проходя точку касания
// дважды. После округления она и вовсе может себя чуть пересечь. Отбросить
// такой контур нельзя: без одного выреза тело заливает всё, что в нём лежало.
// Кусков обычно один; несколько -- если граница рассыпалась в точке касания.
std::vector<Polygon> restored(const Polyline& outer, const Polylines& holes) {
    using namespace Geo::Cgal;
    std::vector<GPoly> intact;
    Polylines broken;
    for(const Polyline& hole: holes)
        if(auto exact = toGPoly(hole, false)) intact.push_back(std::move(*exact));
        else if(!isThread(hole.signedArea(), hole.perimeter())) broken.push_back(hole);

    Polygons region;
    if(auto boundary = toGPoly(outer, false)) {
        // toGPoly() приводит всё к обходу против часовой стрелки, а дырку CGAL
        // ждёт навстречу телу.
        std::ranges::for_each(intact, &GPoly::reverse_orientation);
        Polygon body;
        body.impl().exact = GPolyWH(std::move(*boundary),
            std::move_iterator{intact.begin()}, std::move_iterator{intact.end()});
        if(broken.empty()) return {std::move(body)};
        region = Polygons{std::move(body)};
    } else {
        region = mended(outer);
        if(!region.empty() && !intact.empty()) region -= parity(std::move(intact));
    }
    for(const Polyline& hole: broken) region -= mended(hole);
    return region.all();
}

simdjson::error_code readBodies(simdjson::ondemand::value& val, std::vector<Polygon>& bodies) {
    simdjson::ondemand::object obj;
    if(auto err = val.get_object().get(obj); err) return err;
    Polyline outer;
    Polylines holes;
    bool inverted{};
    for(auto field: obj) {
        std::string_view key;
        if(auto err = field.unescaped_key().get(key); err) return err;
        simdjson::ondemand::value v;
        if(auto err = field.value().get(v); err) return err;
        if(key == "o") {
            if(auto err = Adapter<Geo::Polyline>::read(v, outer); err) return err;
        } else if(key == "h") {
            if(auto err = Adapter<Geo::Polylines>::read(v, holes); err) return err;
        } else if(key == "i") {
            if(auto err = v.get_bool().get(inverted); err) return err;
        }
    }
    for(Polygon& body: restored(outer, holes)) {
        if(inverted) body.invert();
        bodies.push_back(std::move(body));
    }
    return simdjson::SUCCESS;
}

} // namespace

void Serial::Adapter<Geo::Polygon>::write(simdjson::builder::string_builder& sb, const Geo::Polygon& polygon) {
    // Пишется КАНОНИЧЕСКОЕ тело плюс флаг, а не то, что отдают
    // outer()/holes(): у помеченного пустотой они уже развёрнуты, и запись их
    // вместе с флагом развернула бы контуры вторично.
    const Polylines contours = polygon.impl().canonicalContours();
    const Polyline outer = contours.empty() ? Polyline{} : contours.front();
    const Polylines holes{contours.empty() ? contours.begin() : contours.begin() + 1, contours.end()};
    sb.start_object();
    sb.append_raw("\"o\":");
    Adapter<Geo::Polyline>::write(sb, outer);
    if(!holes.empty()) {
        sb.append_raw(",\"h\":");
        Adapter<Geo::Polylines>::write(sb, holes);
    }
    if(polygon.isInverted()) sb.append_raw(",\"i\":true");
    sb.end_object();
}

simdjson::error_code Serial::Adapter<Geo::Polygon>::read(simdjson::ondemand::value& val, Geo::Polygon& polygon) {
    std::vector<Polygon> bodies;
    if(auto err = readBodies(val, bodies); err) return err;
    // Одному полигону -- одно тело: из рассыпавшегося берётся главное.
    const auto largest = std::ranges::max_element(bodies, {}, &Polygon::area);
    polygon = largest == bodies.end() ? Polygon{} : std::move(*largest);
    return simdjson::SUCCESS;
}

void Serial::Adapter<Geo::Polygons>::write(simdjson::builder::string_builder& sb, const Geo::Polygons& polygons) {
    sb.start_array();
    bool first = true;
    for(const Polygon& polygon: polygons.all()) {
        if(!first) sb.append_comma();
        first = false;
        Adapter<Geo::Polygon>::write(sb, polygon);
    }
    sb.end_array();
}

simdjson::error_code Serial::Adapter<Geo::Polygons>::read(simdjson::ondemand::value& val, Geo::Polygons& polygons) {
    simdjson::ondemand::array arr;
    if(auto err = val.get_array().get(arr); err) return err;
    // Не join по одному: последовательное объединение дорожает с каждым
    // полигоном, и открытие проекта с плотной медью растягивается на минуты.
    // Конструктор от span собирает регион деревом слияний в несколько потоков
    // и сам разводит тела и пустоты (инверсные куски).
    std::vector<Polygon> parsed;
    for(auto elem: arr) {
        simdjson::ondemand::value v;
        if(auto err = elem.get(v); err) return err;
        if(auto err = readBodies(v, parsed); err)
            return polygons = Polygons{}, err;
    }
    polygons = Polygons{std::span<const Polygon>{parsed}};
    return simdjson::SUCCESS;
}
