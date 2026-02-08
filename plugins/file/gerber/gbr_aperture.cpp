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
#include "gi_dbg.h"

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
    case Circle: aperture = std::make_shared<ApCircle>(stream, File::crutch); break;
    case Rectangle: aperture = std::make_shared<ApRectangle>(stream, File::crutch); break;
    case Obround: aperture = std::make_shared<ApObround>(stream, File::crutch); break;
    case Polygon: aperture = std::make_shared<ApPolygon>(stream, File::crutch); break;
    case Macro: aperture = std::make_shared<ApMacro>(stream, File::crutch); break;
    case Block: aperture = std::make_shared<ApBlock>(stream, File::crutch); break;
    }
    return stream;
}

AbstractAperture::AbstractAperture(const File* file): file_{file} { }

Paths AbstractAperture::draw(const State& state, bool notApBlock) {
    if(state.dCode() == D03 && state.imgPolarity() == Positive && notApBlock)
        isFlashed_ = true;

    if(paths_.empty())
        draw();

    Paths retPaths(paths_);

    for(Path& path: retPaths) {
        if(state.imgPolarity() == Negative)
            ReversePath(path);

        if(file_->format().unitMode == Inches && type() == Macro)
            for(Point& pt: path)
                pt *= 25.4;

        transform(path, state);

        if(state.curPos().x || state.curPos().y) //??????????
            TranslatePath(path, state.curPos());
    }

    return retPaths;
}

double AbstractAperture::size() {
    if(paths_.empty())
        draw();
    return size_;
}

Path AbstractAperture::drawDrill(const State& state) {
    if(qFuzzyIsNull(drillDiam_)) return {};

    Path drill = CirclePath(drillDiam_ * uScale);

    if(state.imgPolarity() == Positive) ReversePath(drill);

    TranslatePath(drill, state.curPos());
    return drill;
}

void AbstractAperture::transform(Path& polygon, const State& state) {
    QTransform m;
    if(!qFuzzyIsNull(state.rotating())) m.rotate(state.rotating());
    if(!qFuzzyCompare(state.scaling(), 1.0)) m.scale(state.scaling(), state.scaling());
    if(state.mirroring() & X_Mirroring) m.scale(-1, +1);
    if(state.mirroring() & Y_Mirroring) m.scale(+1, -1);

    if(!m.isIdentity()) {
        for(Point& pt: polygon) {
            pt = ~m.map(~pt);
            SetZf(pt, ~m.map(~GetZ(pt)));
        }
        if((m.m11() < 0) ^ (m.m22() < 0)) ReversePath(polygon);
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

QString ApCircle::name() const { return QString("C(Ø%1)").arg(diam_); } // CIRCLE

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
    paths_.emplace_back(CirclePath(diam_ * uScale));
    paths.push_back(CC::CirclePath(diam_));
    new Gi::Debug{paths};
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
        return QString("R(SQ %1)").arg(width_);
    else
        return QString("R(%1 x %2)").arg(width_).arg(height_);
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
    paths_.emplace_back(RectanglePath(width_ * uScale, height_ * uScale));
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

QString ApObround::name() const { return QString("O(%1 x %2)").arg(width_).arg(height_); } // OBROUND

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
    Clipper clipper;
    const /*Point::Type*/ int32_t h = static_cast</*Point::Type*/ int32_t>(height_ * uScale);
    const /*Point::Type*/ int32_t w = static_cast</*Point::Type*/ int32_t>(width_ * uScale);
    if(qFuzzyCompare(w + 1.0, h + 1.0)) {
        paths_.emplace_back(CirclePath(w));
    } else {
        if(w > h) {
            clipper.AddSubject({//
                CirclePath(h, Point(-(w - h) / 2., 0.)),
                CirclePath(h, Point((w - h) / 2., 0.)),
                RectanglePath(w - h, h)});
            //            clipper.AddPath(CirclePath(h, Point(-(w - h) / 2, 0)), PathType::Clip, true);
            //            clipper.AddPath(c PathType::Clip, true);
            //            clipper.AddPath(RectanglePath(w - h, h), PathType::Clip, true);
        } else if(w < h) {
            clipper.AddSubject({//
                CirclePath(w, Point(0., -(h - w) / 2.)),
                CirclePath(w, Point(0., (h - w) / 2.)),
                RectanglePath(w, h - w)});
            //            clipper.AddPath(CirclePath(w, Point(0, -(h - w) / 2)), PathType::Clip, true);
            //            clipper.AddPath(CirclePath(w, Point(0, (h - w) / 2)), PathType::Clip, true);
            //            clipper.AddPath(RectanglePath(w, h - w), PathType::Clip, true);
        }
        // clipper.Execute(ClipType::Union, paths_, FillRule::NonZero, FillRule::NonZero);
        clipper.Execute(ClipType::Union, FillRule::NonZero, paths_);
    }
    size_ = std::max(height_, width_);
    minSize_ = std::min(width_, height_);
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

QString ApPolygon::name() const { return QString("P(Ø%1, N%2)").arg(diam_).arg(verticesCount_); } // POLYGON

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
    Path polygon;
    const double step = 360.0 / verticesCount_;
    const double diam = diam_ * uScale;
    for(int i = 0; i < verticesCount_; ++i)
        polygon.emplace_back(Point(
            static_cast</*Point::Type*/ int32_t>(std::cos(qDegreesToRadians(step * i)) * diam * 0.5),
            static_cast</*Point::Type*/ int32_t>(std::sin(qDegreesToRadians(step * i)) * diam * 0.5)));
    if(rotation_ > 0.1) RotatePath(polygon, rotation_);
    std::ranges::for_each(polygon, &SetZs);
    paths_.push_back(polygon);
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

QString ApMacro::name() const { return QString("M(%1)").arg(macro_); } // MACRO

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

CC::Path path;
CC::Paths paths;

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
    mvector<QPair<bool, Path>> items;
    mvector<QPair<bool, CC::Path>> ccItems;

    try {
        //        for (int i = 0; i < modifiers_.size(); ++i) {
        //            QString var(modifiers_[i]);

        QJSEngine js;
        for(auto&& [name, value]: macroCoefficients)
            js.globalObject().setProperty(name, value);
        for(QString& var: modifiers_) {
            if(var.at(0) == '0') continue; // Skip Comment
            mvector<double> mod;
            if(var.contains('=')) {
                QList<QString> stringList = var.split('=');
                stringList.last().replace(QChar('x'), '*', Qt::CaseInsensitive);

                auto val = js.evaluate(stringList.last());
                if(val.errorType()) qWarning() << val.toString();
                js.globalObject().setProperty(stringList.first(), val.toNumber());
                continue;
            } else {
                for(auto&& var2: var.split(',')) {
                    var2.replace(QChar('x'), '*', Qt::CaseInsensitive);
                    if(var2.contains('$')) {
                        auto val = js.evaluate(var2);
                        if(val.errorType()) qWarning() << val.toString();
                        mod.push_back(val.toNumber());
                    } else
                        mod.push_back(var2.toDouble());
                }
            }

            if(mod.size() < 2) continue;

            const bool exposure = !qFuzzyIsNull(mod[1]);
            Path path;

            switch(static_cast<int>(mod[0])) {
            case Comment:
                continue;
            case Circle:
                path = drawCircle(mod);
                break;
            case OutlineCustomPolygon:
                path = drawOutlineCustomPolygon(mod);
                break;
            case OutlineRegularPolygon:
                path = drawOutlineRegularPolygon(mod);
                break;
            case Moire:
                drawMoire(mod);
                return;
            case Thermal:
                drawThermal(mod);
                return;
            case VectorLine:
                path = drawVectorLine(mod);
                break;
            case CenterLine:
                path = drawCenterLine(mod);
                break;
            }

            const double area = Area(path);
            if(area < 0 && exposure)
                ReversePath(path);
            else if(area > 0 && !exposure)
                ReversePath(path);

            items.emplace_back(exposure, path);

            { // CC
                const double area = Gerber::path.area();
                if(area < 0 && exposure)
                    Gerber::path.invert_direction();
                else if(area > 0 && !exposure)
                    Gerber::path.invert_direction();
                // Gerber::paths.push_back(Gerber::path);
                ccItems.emplace_back(exposure, Gerber::path);
            }
        }
    } catch(...) {
        qWarning() << "Macro draw error";
        throw QString("Macro draw error");
    }

    if(items.size() > 1) {
        for(size_t i{}; i < items.size();) {
            Clipper clipper;
            clipper.AddSubject(paths_);
            bool exp = items[i].first;
            while(i < items.size() && exp == items[i].first)
                clipper.AddClip({items[i++].second});
            if(exp)
                clipper.Execute(ClipType::Union, FillRule::NonZero, paths_);
            else
                clipper.Execute(ClipType::Difference, FillRule::NonZero, paths_);
        }
        { // CC
            for(size_t i{}; i < ccItems.size();) {
                CC::Boolean clipper;
                clipper.AddSubject(paths);
                bool exp = ccItems[i].first;
                while(i < ccItems.size() && exp == ccItems[i].first)
                    clipper.AddClip(ccItems[i++].second);
                if(exp)
                    clipper.Execute(0u /*Or ClipType::Union*/, 0u /*FillRule::NonZero*/, paths);
                else
                    clipper.Execute(2u /*Not ClipType::Difference*/, 0u /*FillRule::NonZero*/, paths);
            }
        }
    } else
        paths_.push_back(items.front().second);

    /// ReversePaths(paths_);
    /// normalize(paths_);

    {
        auto rect = GetBounds(paths_);
        rect.right -= rect.left;
        rect.top -= rect.bottom;
        const double x = rect.right * dScale;
        const double y = rect.top * dScale;
        size_ = std::sqrt(x * x + y * y);
        minSize_ = std::min(x, y);
    }
}

Path ApMacro::drawCenterLine(const mvector<double>& mod) {
    enum {
        Width = 2,
        Height,
        CenterX,
        CenterY,
        RotationAngle
    };

    const Point center(
        static_cast</*Point::Type*/ int32_t>(mod[CenterX] * uScale),
        static_cast</*Point::Type*/ int32_t>(mod[CenterY] * uScale));

    Path polygon = RectanglePath(mod[Width] * uScale, mod[Height] * uScale, center);
    path = CC::RectanglePath(mod[Width], mod[Height], ~center);
    if(mod.size() > RotationAngle && mod[RotationAngle] != 0.0) {
        RotatePath(polygon, mod[RotationAngle]);
        CC::RotatePath(path, mod[RotationAngle]);
    }
    // new Gi::Debug{path};
    return polygon;
}

Path ApMacro::drawCircle(const mvector<double>& mod) {
    enum {
        Diameter = 2,
        CenterX,
        CenterY,
        RotationAngle
    };

    const Point center(
        static_cast</*Point::Type*/ int32_t>(mod[CenterX] * uScale),
        static_cast</*Point::Type*/ int32_t>(mod[CenterY] * uScale));

    Path polygon = CirclePath(mod[Diameter] * uScale, center);
    path = CC::CirclePath(mod[Diameter], ~center);

    if(mod.size() > RotationAngle && mod[RotationAngle] != 0.0) {
        RotatePath(polygon, mod[RotationAngle]);
        CC::RotatePath(path, mod[RotationAngle]);
    }
    // new Gi::Debug{path};

    return polygon;
}

void ApMacro::drawMoire(const mvector<double>& mod) { // TODO CC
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

    /*Point::Type*/ int32_t diameter = static_cast</*Point::Type*/ int32_t>(mod[Diameter] * uScale);
    const /*Point::Type*/ int32_t thickness = static_cast</*Point::Type*/ int32_t>(mod[Thickness] * uScale);
    const /*Point::Type*/ int32_t gap = static_cast</*Point::Type*/ int32_t>(mod[Gap] * uScale);
    const /*Point::Type*/ int32_t ct = static_cast</*Point::Type*/ int32_t>(mod[CrossThickness] * uScale);
    const /*Point::Type*/ int32_t cl = static_cast</*Point::Type*/ int32_t>(mod[CrossLength] * uScale);

    const Point center(
        static_cast</*Point::Type*/ int32_t>(mod[CenterX] * uScale),
        static_cast</*Point::Type*/ int32_t>(mod[CenterY] * uScale));

    {
        Clipper clipper;
        if(thickness && gap) {
            for(int num = 0; num < mod[NumberOfRings]; ++num) {
                clipper.AddClip({CirclePath(diameter)});
                diameter -= thickness * 2;
                Path polygon(CirclePath(diameter));
                ReversePath(polygon);
                clipper.AddClip({polygon});
                diameter -= gap * 2;
            }
        }
        if(cl && ct)
            clipper.AddClip({RectanglePath(cl, ct), RectanglePath(ct, cl)});
        clipper.Execute(ClipType::Union, FillRule::Positive, paths_);
    }

    for(Path& path: paths_)
        TranslatePath(path, center);

    if(mod.size() > RotationAngle && mod[RotationAngle] != 0.0)
        for(Path& path: paths_)
            RotatePath(path, mod[RotationAngle]);
}

Path ApMacro::drawOutlineCustomPolygon(const mvector<double>& mod) {
    enum {
        NumberOfVertices = 2,
        X,
        Y,
    };

    const size_t num = mod[NumberOfVertices];

    Path polygon;
    path = CC::Path{};
    path.reserve(num);
    for(size_t j{}; j < num; ++j) {
        polygon.emplace_back(Point(
            static_cast</*Point::Type*/ int32_t>(mod[X + j * 2] * uScale),
            static_cast</*Point::Type*/ int32_t>(mod[Y + j * 2] * uScale)));
        path.push_back({mod[X + j * 2], mod[Y + j * 2]});
    }
    std::ranges::for_each(polygon, &SetZs);

    if(mod.size() > (num * 2u + 3u) && mod.back() > 0) {
        RotatePath(polygon, mod.back());
        CC::RotatePath(path, mod.back());
    }
    // new Gi::Debug{path};
    return polygon;
}

Path ApMacro::drawOutlineRegularPolygon(const mvector<double>& mod) {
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

    const /*Point::Type*/ int32_t diameter = static_cast</*Point::Type*/ int32_t>(mod[Diameter] * uScale * 0.5);
    const Point center(
        static_cast</*Point::Type*/ int32_t>(mod[CenterX] * uScale),
        static_cast</*Point::Type*/ int32_t>(mod[CenterY] * uScale));

    Path polygon;
    path = CC::Path{};
    path.reserve(num);
    for(int j = 0; j < num; ++j) {
        auto angle = qDegreesToRadians(j * 360.0 / num);
        polygon.emplace_back(Point(
            static_cast</*Point::Type*/ int32_t>(std::cos(angle) * diameter),
            static_cast</*Point::Type*/ int32_t>(std::sin(angle) * diameter)));
        path.emplace_back({std::cos(angle) * diameter, std::sin(angle) * diameter});
    }
    std::ranges::for_each(polygon, &SetZs);

    if(mod.size() > RotationAngle && mod[RotationAngle] != 0.0) {
        RotatePath(polygon, mod[RotationAngle]);
        CC::RotatePath(path, mod[RotationAngle]);
    }

    TranslatePath(polygon, center);
    path.translate(~center);
    // new Gi::Debug{path};
    return polygon;
}

void ApMacro::drawThermal(const mvector<double>& mod) {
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

    const /*Point::Type*/ int32_t outer = static_cast</*Point::Type*/ int32_t>(mod[OuterDiameter] * uScale);
    const /*Point::Type*/ int32_t inner = static_cast</*Point::Type*/ int32_t>(mod[InnerDiameter] * uScale);
    const /*Point::Type*/ int32_t gap = static_cast</*Point::Type*/ int32_t>(mod[GapThickness] * uScale);

    const Point center(
        static_cast</*Point::Type*/ int32_t>(mod[CenterX] * uScale),
        static_cast</*Point::Type*/ int32_t>(mod[CenterY] * uScale));

    {
        Clipper clipper;
        clipper.AddSubject({CirclePath(outer)});
        clipper.AddClip({CirclePath(inner), RectanglePath(gap, outer), RectanglePath(outer, gap)});
        //        clipper.AddPath(CirclePath(outer), PathType::Subject, true);
        //        clipper.AddPath(CirclePath(inner), PathType::Clip, true);
        //        clipper.AddPath(RectanglePath(gap, outer), PathType::Clip, true);
        //        clipper.AddPath(RectanglePath(outer, gap), PathType::Clip, true);
        clipper.Execute(ClipType::Difference, FillRule::NonZero, paths_);
    }

    auto o = CC::CirclePath(outer);
    auto i = CC::CirclePath(inner);
    auto h = CC::RectanglePath(gap, outer), v = CC::RectanglePath(outer, gap);

    new Gi::Debug{o};
    new Gi::Debug{i};
    new Gi::Debug{h};
    new Gi::Debug{v};

    CC::Boolean boolean;

    for(Path& path: paths_)
        TranslatePath(path, center);

    if(mod.size() > RotationAngle && mod[RotationAngle] != 0.0)
        for(Path& path: paths_)
            RotatePath(path, mod[RotationAngle]);
}

Path ApMacro::drawVectorLine(const mvector<double>& mod) {
    enum {
        Width = 2,
        StartX,
        StartY,
        EndX,
        EndY,
        RotationAngle,
    };

    const Point start(
        static_cast</*Point::Type*/ int32_t>(mod[StartX] * uScale),
        static_cast</*Point::Type*/ int32_t>(mod[StartY] * uScale));
    const Point end(
        static_cast</*Point::Type*/ int32_t>(mod[EndX] * uScale),
        static_cast</*Point::Type*/ int32_t>(mod[EndY] * uScale));
    const Point center(
        static_cast</*Point::Type*/ int32_t>(0.5 * start.x + 0.5 * end.x),
        static_cast</*Point::Type*/ int32_t>(0.5 * start.y + 0.5 * end.y));

    Path polygon = RectanglePath(distTo(start, end), mod[Width] * uScale);
    path = CC::RectanglePath(distTo(start, end), mod[Width]);

    double angle = 180 - (angleTo(start, end) - 360); // FIXME ???
    RotatePath(polygon, angle);
    RotatePath(path, angle);
    TranslatePath(polygon, center);
    path.translate(~center);

    if(mod.size() > RotationAngle && mod[RotationAngle] != 0.0) {
        RotatePath(polygon, mod[RotationAngle]);
        RotatePath(path, angle);
    }

    new Gi::Debug{path};

    return polygon;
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

QString ApBlock::name() const { return QString("BLOCK"); }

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
    paths_.clear();
    int i = 0;
    while(i < V::size()) {
        Clipper clipper; //(ioStrictlySimple);
        clipper.AddSubject(paths_);
        const int exp = at(i).state.imgPolarity();
        do {
            paths_ += at(i).fill;
            clipper.AddClip(at(i++).fill);
        } while(i < V::size() && exp == at(i).state.imgPolarity());
        if(at(i - 1).state.imgPolarity() == Positive)
            clipper.Execute(ClipType::Union, FillRule::Positive, paths_);
        else
            clipper.Execute(ClipType::Difference, FillRule::NonZero, paths_);
    }
    // CleanPaths(paths_, 0.0009 * uScale);
    {
        Clipper clipperBase;
        clipperBase.AddSubject(paths_);
        auto rect{GetBounds(paths_)};
        rect.right -= rect.left;
        rect.top -= rect.bottom;
        const double x = rect.right * dScale;
        const double y = rect.top * dScale;
        size_ = std::sqrt(x * x + y * y);
        minSize_ = std::min(x, y);
    }
}

} // namespace Gerber
