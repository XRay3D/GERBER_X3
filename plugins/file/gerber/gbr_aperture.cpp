/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  March 25, 2023                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2023                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "gbr_aperture.h"
#include "gbr_file.h"

#include <QDebug>
#include <QLineF>
#include <QtQml/QJSEngine>
#include <QtQml/QJSValue>

namespace Gerber {

QDataStream& operator<<(QDataStream& stream, const std::shared_ptr<AbstractAperture>& aperture) {
    stream << aperture->type();
    aperture->write(stream);
    return stream;
}

QDataStream& operator>>(QDataStream& stream, std::shared_ptr<AbstractAperture>& aperture) {
    int type;
    stream >> type;
    switch(type) {
    case Circle:
        aperture = std::make_shared<ApCircle>(stream, File::crutch);
        break;
    case Rectangle:
        aperture = std::make_shared<ApRectangle>(stream, File::crutch);
        break;
    case Obround:
        aperture = std::make_shared<ApObround>(stream, File::crutch);
        break;
    case Polygon:
        aperture = std::make_shared<ApPolygon>(stream, File::crutch);
        break;
    case Macro:
        aperture = std::make_shared<ApMacro>(stream, File::crutch);
        break;
    case Block:
        aperture = std::make_shared<ApBlock>(stream, File::crutch);
        break;
    }
    return stream;
}

AbstractAperture::AbstractAperture(const File* file)
    : file_{file} { }

Curves AbstractAperture::draw(const State& state, bool notApBlock) {
    if(state.dCode() == D03 && state.imgPolarity() == Positive && notApBlock)
        isFlashed_ = true;

    if(curves_.m_curves.empty()) draw();

    Curves retCurves{curves_};

    for(auto&& curve: retCurves.m_curves) {
        if(state.imgPolarity() == Negative)
            curve.Reverse();

        if(file_->format().unitMode == Inches && type() == Macro)
            for(auto& pt: curve.m_vertices)
                pt *= 25.4;

        transform(curve, state);
        if(state.curPos().x || state.curPos().y) //??????????
            TranslateCurve(curve, state.curPos());
    }

    return retCurves;
}

double AbstractAperture::size() {
    if(curves_.m_curves.empty())
        draw();
    return size_;
}

Curve AbstractAperture::drawDrill(const State& state) {
    if(qFuzzyIsNull(drillDiam_)) return {};

    Curve drill = CircleCurve(drillDiam_);

    if(state.imgPolarity() == Positive) drill.Reverse();

    TranslateCurve(drill, state.curPos());

    return drill;
}

void AbstractAperture::transform(CCurve& curve, const State& state) {
    QTransform m;
    if(!qFuzzyIsNull(state.rotating())) m.rotate(state.rotating());
    if(!qFuzzyCompare(state.scaling(), 1.0)) m.scale(state.scaling(), state.scaling());
    if(state.mirroring() & X_Mirroring) m.scale(-1, +1);
    if(state.mirroring() & Y_Mirroring) m.scale(+1, -1);

    if(!m.isIdentity()) {
        for(auto& v: curve.m_vertices) {
            if(v.m_type) v.m_c = !m.map(!v.m_c);
            v.m_p = !m.map(!v.m_p);
        }
        if((m.m11() < 0) ^ (m.m22() < 0)) curve.Reverse();
    }
}

/////////////////////////////////////////////////////
/// \brief ApCircle::ApCircle
/// \param diam
/// \param drillDiam
/// \param format
///
ApCircle::ApCircle(double diam, double drillDiam, const File* format)
    : AbstractAperture{format} {
    diam_ = diam;
    drillDiam_ = drillDiam;
    // GerberAperture interface
}

QString ApCircle::name() const { return u"C(Ø%1)"_s.arg(diam_); } // CIRCLE

ApertureType ApCircle::type() const { return Circle; }

bool ApCircle::fit(double toolDiam) const { return diam_ > toolDiam; }

void ApCircle::read(QDataStream& stream) {
    ::Block{stream}.rw(
        diam_,
        drillDiam_,
        isFlashed_,
        size_);
    draw();
}

void ApCircle::write(QDataStream& stream) const {
    ::Block{stream}.rw(
        diam_,
        drillDiam_,
        isFlashed_,
        size_);
}

void ApCircle::draw() {
    curves_.m_curves.emplace_back(CircleCurve(diam_));
    minSize_ = size_ = diam_;
}

/////////////////////////////////////////////////////
/// \brief ApRectangle::ApRectangle
/// \param width
/// \param height
/// \param drillDiam
/// \param format
///
ApRectangle::ApRectangle(double width, double height, double drillDiam, const File* format)
    : AbstractAperture{format} {
    width_ = width;
    height_ = height;
    drillDiam_ = drillDiam;
}

QString ApRectangle::name() const // RECTANGLE
{
    if(qFuzzyCompare(width_, height_))
        return u"R(SQ %1)"_s.arg(width_);
    else
        return u"R(%1 x %2)"_s.arg(width_).arg(height_);
}

ApertureType ApRectangle::type() const { return Rectangle; }

bool ApRectangle::fit(double toolDiam) const { return std::min(height_, width_) > toolDiam; }

void ApRectangle::read(QDataStream& stream) {
    ::Block{stream}.rw(
        height_,
        width_,
        drillDiam_,
        isFlashed_,
        size_);
    draw();
}

void ApRectangle::write(QDataStream& stream) const {
    ::Block{stream}.rw(
        height_,
        width_,
        drillDiam_,
        isFlashed_,
        size_);
}

void ApRectangle::draw() {
    curves_.m_curves.emplace_back(RectangleCurve(width_, height_));
    size_ = std::sqrt(width_ * width_ + height_ * height_);
    minSize_ = std::min(width_, height_);
}

/////////////////////////////////////////////////////
/// \brief ApObround::ApObround
/// \param width
/// \param height
/// \param drillDiam
/// \param format
///
ApObround::ApObround(double width, double height, double drillDiam, const File* format)
    : AbstractAperture{format} {
    width_ = width;
    height_ = height;
    drillDiam_ = drillDiam;
}

QString ApObround::name() const { return u"O(%1 x %2)"_s.arg(width_).arg(height_); } // OBROUND

ApertureType ApObround::type() const { return Obround; }

bool ApObround::fit(double toolDiam) const { return std::min(height_, width_) > toolDiam; }

void ApObround::read(QDataStream& stream) {
    ::Block{stream}.rw(
        height_,
        width_,
        drillDiam_,
        isFlashed_,
        size_);
    draw();
}

void ApObround::write(QDataStream& stream) const {
    ::Block{stream}.rw(
        height_,
        width_,
        drillDiam_,
        isFlashed_,
        size_);
}

void ApObround::draw() {
#if 0 // FIXME

    Clipper clipper;
    const double h = height_ ;
    const double w = width_ ;
    if(qFuzzyCompare(w + 1.0, h + 1.0)) {
        curves_.emplace_back(CircleCurve(w));
    } else {
        if(w > h) {
            clipper.AddSubject({//
                CircleCurve(h, Point(-(w - h) / 2., 0.)),
                CircleCurve(h, Point((w - h) / 2., 0.)),
                RectangleCurve(w - h, h)});
            //            clipper.AddCurve(CircleCurve(h, Point(-(w - h) / 2, 0)), CurveType::Clip, true);
            //            clipper.AddCurve(c CurveType::Clip, true);
            //            clipper.AddCurve(RectangleCurve(w - h, h), CurveType::Clip, true);
        } else if(w < h) {
            clipper.AddSubject({//
                CircleCurve(w, Point(0., -(h - w) / 2.)),
                CircleCurve(w, Point(0., (h - w) / 2.)),
                RectangleCurve(w, h - w)});
            //            clipper.AddCurve(CircleCurve(w, Point(0, -(h - w) / 2)), CurveType::Clip, true);
            //            clipper.AddCurve(CircleCurve(w, Point(0, (h - w) / 2)), CurveType::Clip, true);
            //            clipper.AddCurve(RectangleCurve(w, h - w), CurveType::Clip, true);
        }
        // clipper.Execute(ClipType::Union, curves_, FillRule::NonZero, FillRule::NonZero);
        clipper.Execute(ClipType::Union, FillRule::NonZero, curves_);
    }
    size_ = std::max(height_, width_);
    minSize_ = std::min(width_, height_);
#else
    auto [min, max] = r::minmax({height_, width_});
    curves_.append({
        {
         Point{-((max - min) / 2), 0.},
         Point{+((max - min) / 2), 0.},
         }
    });
    curves_.OffsetWithClipper(max / 2);

    size_ = max;
    minSize_ = min;
#endif
}

/////////////////////////////////////////////////////
/// \brief ApPolygon::ApPolygon
/// \param diam
/// \param nVertices
/// \param rotation
/// \param drillDiam
/// \param format
///
ApPolygon::ApPolygon(double diam, int nVertices, double rotation, double drillDiam, const File* format)
    : AbstractAperture{format} {
    diam_ = diam;
    verticesCount_ = nVertices;
    rotation_ = rotation;
    drillDiam_ = drillDiam;
}

double ApPolygon::rotation() const { return rotation_; }

int ApPolygon::verticesCount() const { return verticesCount_; }

QString ApPolygon::name() const { return u"P(Ø%1, N%2)"_s.arg(diam_).arg(verticesCount_); } // POLYGON

ApertureType ApPolygon::type() const { return Polygon; }

bool ApPolygon::fit(double toolDiam) const { return diam_ * cos(pi / verticesCount_) > toolDiam; }

void ApPolygon::read(QDataStream& stream) {
    ::Block{stream}.rw(
        diam_,
        rotation_,
        verticesCount_,
        drillDiam_,
        isFlashed_,
        size_);
    draw();
}

void ApPolygon::write(QDataStream& stream) const {
    ::Block{stream}.rw(
        diam_,
        rotation_,
        verticesCount_,
        drillDiam_,
        isFlashed_,
        size_);
}

void ApPolygon::draw() {
    Curve polygon;
    const double step = 360.0 / verticesCount_;
    const double diam = diam_;
    for(int i = 0; i < verticesCount_; ++i)
        polygon.emplace_back(Point{
            qCos(qDegreesToRadians(step * i)) * diam * 0.5,
            qSin(qDegreesToRadians(step * i)) * diam * 0.5,
        });
    if(rotation_ > 0.1) RotateCurve(polygon, rotation_);
    curves_.append(polygon);
    minSize_ = size_ = diam_;
}

/////////////////////////////////////////////////////
/// \brief ApMacro::ApMacro
/// \param macro
/// \param modifiers
/// \param coefficients
/// \param format
///
ApMacro::ApMacro(const QString& macro, const QList<QString>& modifiers, const VarMap& coefficients, const File* format)
    : AbstractAperture{format}
    , macro_(macro)
    , modifiers_(modifiers)
    , coefficients_(coefficients) {
    while(modifiers_.size() && modifiers_.back().isEmpty())
        modifiers_.removeLast();
}

QString ApMacro::name() const { return u"M(%1)"_s.arg(macro_); } // MACRO

ApertureType ApMacro::type() const { return Macro; }

bool ApMacro::fit(double) const { return true; }

void ApMacro::read(QDataStream& stream) {
    ::Block{stream}.rw(
        modifiers_,
        coefficients_,
        macro_,
        isFlashed_,
        size_);
    draw();
}

void ApMacro::write(QDataStream& stream) const {
    ::Block{stream}.rw(
        modifiers_,
        coefficients_,
        macro_,
        isFlashed_,
        size_);
}

void ApMacro::draw() {
    enum {
        Comment = 0,
        Circle = 1,
        OutlineCustomPolygon = 4,  // MAXIMUM 5000 POINTS
        OutlineRegularPolygon = 5, // 3-12 POINTS
        Moire = 6,
        Thermal = 7,
        VectorLine = 20,
        CenterLine = 21,
    };

    VarMap macroCoefficients{coefficients_};
    std::vector<QPair<bool, Curve>> items;
    try {
        //        for (int i = 0; i < modifiers_.size(); ++i) {
        //            QString var(modifiers_[i]);

        QJSEngine js;
        for(auto&& [name, value]: macroCoefficients)
            js.globalObject().setProperty(name, value);
        for(QString& var: modifiers_) {
            if(var.at(0) == u'0') // Skip Comment
                continue;

            std::vector<double> mod;

            if(var.contains(u'=')) {
                QList<QString> stringList = var.split(u'=');
                stringList.last().replace(u'x', u'*', Qt::CaseInsensitive);

                auto val = js.evaluate(stringList.last());
                if(val.errorType()) qWarning() << val.toString();
                js.globalObject().setProperty(stringList.first(), val.toNumber());
                continue;
            } else {
                for(auto&& var2: var.split(u',')) {
                    var2.replace(u'x', u'*', Qt::CaseInsensitive);
                    if(var2.contains(u'$')) {
                        auto val = js.evaluate(var2);
                        if(val.errorType()) qWarning() << val.toString();
                        mod.push_back(val.toNumber());
                    } else
                        mod.push_back(var2.toDouble());
                }
            }

            if(mod.size() < 2)
                continue;

            const bool exposure = !qFuzzyIsNull(mod[1]);
            Curve curve;

            switch(static_cast<int>(mod[0])) {
            case Comment:
                continue;
            case Circle:
                curve = drawCircle(mod);
                break;
            case OutlineCustomPolygon:
                curve = drawOutlineCustomPolygon(mod);
                break;
            case OutlineRegularPolygon:
                curve = drawOutlineRegularPolygon(mod);
                break;
            case Moire:
                drawMoire(mod);
                return;
            case Thermal:
                drawThermal(mod);
                return;
            case VectorLine:
                curve = drawVectorLine(mod);
                break;
            case CenterLine:
                curve = drawCenterLine(mod);
                break;
            }

            const double area = curve.GetArea();
            if(area < 0 && exposure)
                curve.Reverse();
            else if(area > 0 && !exposure)
                curve.Reverse();

            items.emplace_back(exposure, curve);
        }
    } catch(...) {
        qWarning() << "Macro draw error";
        throw u"Macro draw error"_s;
    }
#if 0 // FIXME
    if(items.size() > 1) {
        Clipper clipper;
        for(size_t i{}; i < items.size();) {
            clipper.Clear();
            clipper.AddSubject(curves_);
            bool exp = items[i].first;
            while(i < items.size() && exp == items[i].first)
                clipper.AddClip({items[i++].second});
            if(exp)
                clipper.Execute(ClipType::Union, FillRule::NonZero, curves_);
            else
                clipper.Execute(ClipType::Difference, FillRule::NonZero, curves_);
        }
    } else
        curves_.push_back(items.front().second);

    /// ReverseCurves(curves_);
    /// normalize(curves_);

    {
        auto rect = GetBounds(curves_);
        rect.right -= rect.left;
        rect.top -= rect.bottom;
        const double x = rect.right * dScale;
        const double y = rect.top * dScale;
        size_ = std::sqrt(x * x + y * y);
        minSize_ = std::min(x, y);
    }
#endif
}

Curve ApMacro::drawCenterLine(const std::vector<double>& mod) {
    enum {
        Width = 2,
        Height,
        CenterX,
        CenterY,
        RotationAngle
    };

    const Point center(
        mod[CenterX],
        mod[CenterY]);

    Curve polygon = RectangleCurve(mod[Width], mod[Height], center);

    if(mod.size() > RotationAngle && mod[RotationAngle] != 0.0)
        RotateCurve(polygon, mod[RotationAngle]);

    return polygon;
}

Curve ApMacro::drawCircle(const std::vector<double>& mod) {
    enum {
        Diameter = 2,
        CenterX,
        CenterY,
        RotationAngle
    };

    const Point center(
        mod[CenterX],
        mod[CenterY]);

    Curve polygon = CircleCurve(mod[Diameter], center);

    if(mod.size() > RotationAngle && mod[RotationAngle] != 0.0)
        RotateCurve(polygon, mod[RotationAngle]);

    return polygon;
}

void ApMacro::drawMoire(const std::vector<double>& mod) {
    enum {
        CenterX = 1,
        CenterY,
        Diameter,
        Thickness,
        Gap,
        NumberOfRings,
        CrossThickness,
        CrossLength,
        RotationAngle,
    };

    double diameter = mod[Diameter];
    const double thickness = mod[Thickness];
    const double gap = mod[Gap];
    const double ct = mod[CrossThickness];
    const double cl = mod[CrossLength];

    const Point center(
        mod[CenterX],
        mod[CenterY]);
#if 0 // FIXME
    {
        Clipper clipper;
        if(thickness && gap) {
            for(int num = 0; num < mod[NumberOfRings]; ++num) {
                clipper.AddClip({CircleCurve(diameter)});
                diameter -= thickness * 2;
                Curve polygon(CircleCurve(diameter));
                polygon.Reverse();
                clipper.AddClip({polygon});
                diameter -= gap * 2;
            }
        }
        if(cl && ct)
            clipper.AddClip({RectangleCurve(cl, ct), RectangleCurve(ct, cl)});
        clipper.Execute(ClipType::Union, FillRule::Positive, curves_);
    }

    for(Curve& curve: curves_)
        TranslateCurve(curve, center);

    if(mod.size() > RotationAngle && mod[RotationAngle] != 0.0)
        for(Curve& curve: curves_)
            RotateCurve(curve, mod[RotationAngle]);
#endif
}

Curve ApMacro::drawOutlineCustomPolygon(const std::vector<double>& mod) {
    enum {
        NumberOfVertices = 2,
        X,
        Y,
    };

    const size_t num = mod[NumberOfVertices];

    Curve polygon;
    for(size_t j{}; j < num; ++j)
        polygon.emplace_back(Point(
            mod[X + j * 2],
            mod[Y + j * 2]));

    if(mod.size() > (num * 2u + 3u) && mod.back() > 0)
        RotateCurve(polygon, mod.back());

    return polygon;
}

Curve ApMacro::drawOutlineRegularPolygon(const std::vector<double>& mod) {
    enum {
        NumberOfVertices = 2,
        CenterX,
        CenterY,
        Diameter,
        RotationAngle
    };

    const int num = static_cast<int>(mod[NumberOfVertices]);
    if(3 > num || num > 12)
        throw GbrObj::tr("Bad outline (regular polygon) macro!");

    const double diameter = mod[Diameter] * 0.5;
    const Point center(
        mod[CenterX],
        mod[CenterY]);

    Curve polygon;
    for(int j = 0; j < num; ++j) {
        auto angle = qDegreesToRadians(j * 360.0 / num);
        polygon.emplace_back(Point(
            qCos(angle * diameter),
            qSin(angle * diameter)));
    }

    if(mod.size() > RotationAngle && mod[RotationAngle] != 0.0)
        RotateCurve(polygon, mod[RotationAngle]);

    TranslateCurve(polygon, center);

    return polygon;
}

void ApMacro::drawThermal(const std::vector<double>& mod) {
    enum {
        CenterX = 1,
        CenterY,
        OuterDiameter,
        InnerDiameter,
        GapThickness,
        RotationAngle
    };

    if(mod[OuterDiameter] <= mod[InnerDiameter] || mod[InnerDiameter] < 0.0 || mod[GapThickness] >= (mod[OuterDiameter] / qPow(2.0, 0.5)))
        throw GbrObj::tr("Bad thermal macro!");

    const double outer = mod[OuterDiameter];
    const double inner = mod[InnerDiameter];
    const double gap = mod[GapThickness];

    const Point center(
        mod[CenterX],
        mod[CenterY]);
#if 1 // FIXME
    {
        Curves clipper;
        clipper.append(CircleCurve(outer));
        std::list<CCurve> curves{CircleCurve(inner), RectangleCurve(gap, outer), RectangleCurve(outer, gap)};
        clipper.Subtract(Curves::UniteCurves(curves));
        //        clipper.AddCurve(CircleCurve(outer), CurveType::Subject, true);
        //        clipper.AddCurve(CircleCurve(inner), CurveType::Clip, true);
        //        clipper.AddCurve(RectangleCurve(gap, outer), CurveType::Clip, true);
        //        clipper.AddCurve(RectangleCurve(outer, gap), CurveType::Clip, true);
        // clipper.Execute(ClipType::Difference, FillRule::NonZero, curves_);
    }

    for(auto& curve: curves_.m_curves)
        TranslateCurve(curve, center);

    if(mod.size() > RotationAngle && mod[RotationAngle] != 0.0)
        for(auto& curve: curves_.m_curves)
            RotateCurve(curve, mod[RotationAngle]);
#endif
}

Curve ApMacro::drawVectorLine(const std::vector<double>& mod) {
    enum {
        Width = 2,
        StartX,
        StartY,
        EndX,
        EndY,
        RotationAngle,
    };

    const Point start(mod[StartX], mod[StartY]);
    const Point end(mod[EndX], mod[EndY]);
    const Point center(0.5 * start.x + 0.5 * end.x, 0.5 * start.y + 0.5 * end.y);
#if 1 // FIXME
    Curve polygon = RectangleCurve(start.dist(end), mod[Width]);
    double angle = 180 - (angleTo(start, end) - 360); // FIXME ???
    RotateCurve(polygon, angle);
    TranslateCurve(polygon, center);

    if(mod.size() > RotationAngle && mod[RotationAngle] != 0.0)
        RotateCurve(polygon, mod[RotationAngle]);

    return polygon;
#else
    return {};
#endif
}

/////////////////////////////////////////////////////
/// \brief ApBlock::ApBlock
/// \param macro
/// \param modifiers
/// \param coefficients
/// \param format
///
ApBlock::ApBlock(const File* format)
    : AbstractAperture{format} {
}

QString ApBlock::name() const { return u"BLOCK"_s; }

ApertureType ApBlock::type() const { return Block; }

bool ApBlock::fit(double) const { return true; }

void ApBlock::read(QDataStream& stream) {
    ::Block{stream}.rw(*this, isFlashed_, size_);
    draw();
}

void ApBlock::write(QDataStream& stream) const {
    ::Block{stream}.rw(*this, isFlashed_, size_);
}

void ApBlock::draw() {
    curves_.m_curves.clear();
    size_t i = 0;
#if 1
    while(i < V::size()) {
        // curves_.Reorder();
        const auto exp = at(i).state.imgPolarity();
        // Curves curves;
        CArea areaClip;
        do {
            // curves.append_range( at(i++).fill);
            areaClip.Union(CArea::UniteCurves(const_cast<GrObject&>(at(i++)).fill.m_curves));
            // for(auto&& curve:  at(i++).fill) areaClip.append(curve);
        } while(i < V::size() && exp == at(i).state.imgPolarity());
        // curves_.Reorder();
        if(V::at(i - 1).state.imgPolarity() == Positive) {
            // curves_.Union(CArea::UniteCurves(curves));
            curves_.Union(areaClip);
        } else {
            // curves_.Subtract(CArea::UniteCurves(curves));
            curves_.Subtract(areaClip);
        }
        // emit App::filePlugin(type())->fileProgress(shortName(), 0, i); FIXME
        // mergedCurves_ = area.m_curves;
    }
#else
    while(i < V::size()) {
        const int exp = at(i).state.imgPolarity();
        do {
            curves_.append(CArea::UniteCurves(at(i).fill));
            curves_.AddClip(at(i++).fill);
        } while(i < V::size() && exp == at(i).state.imgPolarity());
        if(at(i - 1).state.imgPolarity() == Positive)
            curves_.Execute(ClipType::Union, FillRule::Positive, curves_);
        else
            curves_.Execute(ClipType::Difference, FillRule::NonZero, curves_);
    }
#endif

#if 0 // FIXME
    // CleanCurves(curves_, 0.0009 );
    {
        Clipper clipperBase;
        clipperBase.AddSubject(curves_);
        auto rect{GetBounds(curves_)};
        rect.right -= rect.left;
        rect.top -= rect.bottom;
        const double x = rect.right * dScale;
        const double y = rect.top * dScale;
        size_ = std::sqrt(x * x + y * y);
        minSize_ = std::min(x, y);
    }
#else
    CBox2D rect;
    curves_.GetBox(rect);
    const double x = rect.Width();
    const double y = rect.Height();
    size_ = std::sqrt(x * x + y * y);
    minSize_ = std::min(x, y);
#endif
}

} // namespace Gerber
