/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 30, 2026                                                *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "step_reader.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GCPnts_TangentialDeflection.hxx>
#include <Message.hxx>
#include <Message_Messenger.hxx>
#include <Message_ProgressIndicator.hxx>
#include <Message_ProgressScope.hxx>
#include <Poly_PolygonOnTriangulation.hxx>
#include <Poly_Triangulation.hxx>
#include <Precision.hxx>
#include <STEPControl_Reader.hxx>
#include <Standard_Failure.hxx>
#include <StepBasic_Product.hxx>
#include <StepBasic_ProductDefinition.hxx>
#include <StepBasic_ProductDefinitionFormation.hxx>
#include <StepRepr_ProductDefinitionShape.hxx>
#include <StepRepr_Representation.hxx>
#include <StepRepr_RepresentationItem.hxx>
#include <StepRepr_RepresentationRelationship.hxx>
#include <StepRepr_RepresentationRelationshipWithTransformation.hxx>
#include <StepShape_ShapeDefinitionRepresentation.hxx>
#include <StepShape_ShapeRepresentation.hxx>
#include <TCollection_HAsciiString.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_MapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Iterator.hxx>
#include <TransferBRep.hxx>
#include <Transfer_TransientProcess.hxx>
#include <XSControl_TransferReader.hxx>
#include <XSControl_WorkSession.hxx>
#include <gp_Circ.hxx>
#include <gp_Cylinder.hxx>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <map>
#include <numbers>

namespace Step {

namespace {

constexpr double pi = std::numbers::pi;

Point toPoint(const gp_XYZ& p) { return {p.X(), p.Y(), p.Z()}; }

// Отмена и ход: Open CASCADE спрашивает и сообщает из своих рабочих потоков.
class Indicator : public Message_ProgressIndicator {
public:
    Indicator(std::stop_token stop, std::function<void(int)> progress)
        : stop_{std::move(stop)}
        , progress_{std::move(progress)} { }
    Standard_Boolean UserBreak() override { return stop_.stop_requested(); }

protected:
    void Show(const Message_ProgressScope&, const Standard_Boolean) override {
        const int percent = int(GetPosition() * 100);
        if(last_.exchange(percent) != percent) progress_(percent);
    }

private:
    std::stop_token stop_;
    std::function<void(int)> progress_;
    std::atomic<int> last_{-1};
};

// Имя тела. В STEP оно у изделия, а тело связано с ним через представления:
// изделие -> его представление -> (связь без сдвига) -> представление с телом.
class Names {
public:
    explicit Names(const Handle(XSControl_WorkSession) & session) {
        const Handle(Interface_InterfaceModel) model = session->Model();
        std::vector<std::pair<const void*, const void*>> links;
        for(int i = 1; i <= model->NbEntities(); ++i) {
            const Handle(Standard_Transient) entity = model->Value(i);
            if(const auto rep = Handle(StepRepr_Representation)::DownCast(entity); !rep.IsNull()) {
                for(int k = 1; k <= rep->NbItems(); ++k)
                    if(!rep->ItemsValue(k).IsNull()) holders_[rep->ItemsValue(k).get()].push_back(rep.get());
            } else if(const auto link = Handle(StepRepr_RepresentationRelationship)::DownCast(entity); !link.IsNull()) {
                if(!link->IsKind(STANDARD_TYPE(StepRepr_RepresentationRelationshipWithTransformation)))
                    links.emplace_back(link->Rep1().get(), link->Rep2().get());
            } else if(const auto shape = Handle(StepShape_ShapeDefinitionRepresentation)::DownCast(entity); !shape.IsNull()) {
                const auto definition = Handle(StepRepr_PropertyDefinition)::DownCast(shape->Definition().Value());
                if(definition.IsNull()) continue;
                const Handle(StepBasic_ProductDefinition) product = definition->Definition().ProductDefinition();
                if(product.IsNull() || product->Formation().IsNull() || product->Formation()->OfProduct().IsNull()) continue;
                const Handle(StepBasic_Product) of = product->Formation()->OfProduct();
                const std::string name = !text(of->Name()).empty() ? text(of->Name()) : text(of->Id());
                if(!name.empty() && !shape->UsedRepresentation().IsNull()) product_.emplace(shape->UsedRepresentation().get(), name);
            }
        }
        for(const auto& [a, b]: links) {
            if(const auto it = product_.find(a); it != product_.end()) product_.emplace(b, it->second);
            else if(const auto it = product_.find(b); it != product_.end()) product_.emplace(a, it->second);
        }

        const Handle(Transfer_TransientProcess) process = session->TransferReader()->TransientProcess();
        for(int i = 1; i <= process->NbMapped(); ++i) {
            const auto item = Handle(StepRepr_RepresentationItem)::DownCast(process->Mapped(i));
            if(item.IsNull() || !holders_.contains(item.get())) continue;
            if(const TopoDS_Shape shape = TransferBRep::ShapeResult(process, item); !shape.IsNull()) item_.emplace(shape.TShape().get(), item.get());
        }
    }

    std::string of(const TopoDS_Shape& shape) const {
        const auto item = item_.find(shape.TShape().get());
        if(item == item_.end()) return {};
        // Тело бывает и в других представлениях -- цвета, материала.
        for(const void* holder: holders_.at(item->second))
            if(const auto it = product_.find(holder); it != product_.end()) return it->second;
        return text(item->second->Name());
    }

private:
    static std::string text(const Handle(TCollection_HAsciiString) & s) {
        if(s.IsNull()) return {};
        std::string result = s->ToCString();
        const auto from = result.find_first_not_of(" \t"), to = result.find_last_not_of(" \t");
        return from == std::string::npos ? std::string{} : result.substr(from, to - from + 1);
    }

    std::map<const void*, const StepRepr_RepresentationItem*> item_;  // форма -> её запись в файле
    std::map<const void*, std::vector<const void*>> holders_; // запись -> её представления
    std::map<const void*, std::string> product_;                 // представление -> имя изделия
};

// Вогнутая цилиндрическая грань: часть стенки отверстия.
struct Wall {
    gp_Pnt origin; // точка оси, ближайшая к началу координат
    gp_Dir axis;
    double radius, from, to, angle;
};

std::vector<Solid::Hole> holesOf(std::vector<Wall> walls) {
    constexpr double same = 1e-3;
    std::vector<Solid::Hole> holes;
    while(!walls.empty()) {
        // Стенки на одной оси...
        const Wall first = walls.front();
        std::vector<Wall> line;
        std::erase_if(walls, [&](const Wall& wall) {
            if(std::abs(wall.radius - first.radius) > same || !wall.axis.IsParallel(first.axis, 1e-6) || wall.origin.Distance(first.origin) > same) return false;
            line.push_back(wall);
            return true;
        });
        // ...и по высоте: отверстие через две полки -- это два отверстия.
        std::ranges::sort(line, {}, &Wall::from);
        for(std::size_t i = 0; i < line.size();) {
            double from = line[i].from, to = line[i].to, area = 0;
            for(; i < line.size() && line[i].from <= to + same; ++i) {
                to = std::max(to, line[i].to);
                area += line[i].angle * (line[i].to - line[i].from);
            }
            if(to - from < same || area < 2 * pi * (to - from) * 0.95) continue; // скругление угла или конец паза
            auto at = [&](double h) { return toPoint(first.origin.XYZ() + first.axis.XYZ() * h); };
            holes.push_back({at(from), at(to), first.radius});
        }
    }
    return holes;
}

Solid solidOf(const TopoDS_Shape& shape) {
    Solid solid;
    std::vector<Wall> walls;
    TopTools_MapOfShape done;
    for(TopExp_Explorer faces{shape, TopAbs_FACE}; faces.More(); faces.Next()) {
        const TopoDS_Face face = TopoDS::Face(faces.Current());
        TopLoc_Location location;
        const Handle(Poly_Triangulation) mesh = BRep_Tool::Triangulation(face, location);
        if(mesh.IsNull()) continue;
        const gp_Trsf place = location.Transformation();
        const int base = int(solid.points.size()) - 1; // вершины сетки считаются с единицы
        for(int i = 1; i <= mesh->NbNodes(); ++i) solid.points.push_back(toPoint(mesh->Node(i).Transformed(place).XYZ()));
        for(int i = 1; i <= mesh->NbTriangles(); ++i) {
            int a, b, c;
            mesh->Triangle(i).Get(a, b, c);
            solid.triangles.push_back({base + a, base + b, base + c});
        }

        for(TopExp_Explorer edges{face, TopAbs_EDGE}; edges.More(); edges.Next()) {
            const TopoDS_Edge edge = TopoDS::Edge(edges.Current());
            if(BRep_Tool::Degenerated(edge) || !done.Add(edge)) continue; // у соседней грани те же точки
            const Handle(Poly_PolygonOnTriangulation) polygon = BRep_Tool::PolygonOnTriangulation(edge, mesh, location);
            if(polygon.IsNull()) continue;
            const BRepAdaptor_Curve curve{edge};
            if(curve.GetType() != GeomAbs_Circle) continue;
            const gp_Circ circle = curve.Circle();
            Solid::Circle& rim = solid.circles.emplace_back(toPoint(circle.Location().XYZ()), toPoint(circle.Axis().Direction().XYZ()), circle.Radius());
            for(int i = 1; i <= polygon->NbNodes(); ++i) rim.points.push_back(base + polygon->Node(i));
        }

        TopLoc_Location unused;
        if(BRep_Tool::Surface(face, unused).IsNull()) continue; // грань из одних треугольников
        const BRepAdaptor_Surface surface{face, Standard_False};
        if(surface.GetType() != GeomAbs_Cylinder) continue;
        const gp_Cylinder cylinder = surface.Cylinder();
        // Нормаль цилиндра смотрит от оси, если его оси -- правая тройка.
        if((face.Orientation() == TopAbs_REVERSED) != bool(cylinder.Position().Direct())) continue;
        double u0, u1, v0, v1;
        BRepTools::UVBounds(face, u0, u1, v0, v1);
        gp_Dir axis = cylinder.Axis().Direction();
        // Направление оси у половинок одного отверстия бывает встречным.
        const double lead = std::abs(axis.Z()) > 1e-6 ? axis.Z() : std::abs(axis.Y()) > 1e-6 ? axis.Y() : axis.X();
        if(lead < 0) axis.Reverse();
        const gp_XYZ at = cylinder.Location().XYZ();
        const double along = at.Dot(axis.XYZ()), k = lead < 0 ? -1.0 : 1.0;
        walls.push_back({gp_Pnt{at - axis.XYZ() * along}, axis, cylinder.Radius(), along + std::min(k * v0, k * v1), along + std::max(k * v0, k * v1), u1 - u0});
    }
    solid.holes = holesOf(std::move(walls));
    return solid;
}

// Свободное ребро; пусто -- вырожденное или бесконечное.
Sketch::Curve curveOf(const TopoDS_Edge& edge, double deflection) {
    Sketch::Curve result;
    if(BRep_Tool::Degenerated(edge)) return result;
    const BRepAdaptor_Curve curve{edge};
    const double first = curve.FirstParameter(), last = curve.LastParameter();
    if(Precision::IsInfinite(first) || Precision::IsInfinite(last) || last - first < 1e-12) return result;
    result.closed = curve.Value(first).Distance(curve.Value(last)) < 1e-6;
    auto uniform = [&](int parts) {
        for(int i = 0; i < parts + !result.closed; ++i) result.points.push_back(toPoint(curve.Value(first + (last - first) * i / parts).XYZ()));
    };
    if(curve.GetType() == GeomAbs_Line) {
        uniform(1);
    } else if(curve.GetType() == GeomAbs_Circle) {
        const gp_Circ circle = curve.Circle();
        // Полуокружность -- самое длинное звено, какое ещё однозначно.
        const int parts = std::max(int(std::ceil((last - first) / pi - 1e-9)), 1);
        uniform(parts);
        const gp_Vec from{circle.Location(), curve.Value(first)}, to{circle.Location(), curve.Value(first + 0.1 * (last - first) / parts)};
        result.axis = toPoint(circle.Axis().Direction().XYZ());
        result.step = std::copysign((last - first) / parts, from.Crossed(to).Dot(circle.Axis().Direction()));
    } else {
        const GCPnts_TangentialDeflection points{curve, 12.0 * pi / 180.0, deflection};
        for(int i = 1; i <= points.NbPoints() - result.closed; ++i) result.points.push_back(toPoint(points.Value(i).XYZ()));
    }
    if(result.points.size() < 2) return {};
    return result;
}

bool hasFaces(const TopoDS_Shape& shape) { return TopExp_Explorer{shape, TopAbs_FACE}.More(); }

// Кривые лежат в той же сборочной единице, что и тело, рядом с ним. solidAt
// отдаёт номер тела или -1.
void collectSketches(const TopoDS_Shape& shape, double deflection, const std::function<int(const TopoDS_Shape&)>& solidAt, std::vector<Sketch>& sketches) {
    Sketch sketch;
    TopTools_MapOfShape done;
    for(TopoDS_Iterator it{shape}; it.More(); it.Next()) {
        const TopoDS_Shape& part = it.Value();
        if(hasFaces(part)) {
            if(part.ShapeType() == TopAbs_COMPOUND) collectSketches(part, deflection, solidAt, sketches);
            continue;
        }
        for(TopExp_Explorer edges{part, TopAbs_EDGE}; edges.More(); edges.Next())
            if(done.Add(edges.Current()))
                if(Sketch::Curve curve = curveOf(TopoDS::Edge(edges.Current()), deflection); !curve.points.empty()) sketch.curves.push_back(std::move(curve));
    }
    if(sketch.curves.empty()) return;
    for(const TopAbs_ShapeEnum kind: {TopAbs_SOLID, TopAbs_SHELL, TopAbs_FACE})
        for(TopExp_Explorer it{shape, kind}; it.More(); it.Next())
            if(const int solid = solidAt(it.Current()); solid >= 0) sketch.solids.push_back(solid);
    sketches.push_back(std::move(sketch));
}

Model readShapes(const std::string& path, std::stop_token stop, const std::function<void(int)>& progress) {
    // Библиотека пишет о каждом шаге в stdout, а там -- вывод команд программы.
    Message::DefaultMessenger()->ChangePrinters().Clear();

    STEPControl_Reader reader;
    if(reader.ReadFile(path.c_str()) != IFSelect_RetDone) throw ReadError{ReadError::CannotRead, {}};
    if(stop.stop_requested()) return {};
    progress(10);

    const Handle(Indicator) indicator = new Indicator{stop, [&progress](int percent) { progress(10 + percent * 9 / 10); }};
    Message_ProgressScope whole{indicator->Start(), "STEP", 100};
    reader.TransferRoots(whole.Next(60));
    if(stop.stop_requested()) return {};

    const TopoDS_Shape shape = reader.OneShape();
    if(shape.IsNull()) throw ReadError{ReadError::NoShapes, {}};

    // Тела; к ним -- поверхности, которые телом не замкнуты.
    std::vector<TopoDS_Shape> parts;
    for(TopExp_Explorer it{shape, TopAbs_SOLID}; it.More(); it.Next()) parts.push_back(it.Current());
    for(TopExp_Explorer it{shape, TopAbs_SHELL, TopAbs_SOLID}; it.More(); it.Next()) parts.push_back(it.Current());
    for(TopExp_Explorer it{shape, TopAbs_FACE, TopAbs_SHELL}; it.More(); it.Next()) parts.push_back(it.Current());
    if(parts.empty()) throw ReadError{ReadError::NoShapes, {}};

    // Деталь, вставленная в сборку много раз, разбивается один раз: треугольники
    // лежат в самой детали, а не во вставке.
    TopoDS_Compound unique;
    BRep_Builder builder;
    builder.MakeCompound(unique);
    TopTools_MapOfShape known;
    for(const TopoDS_Shape& part: parts)
        if(const TopoDS_Shape own = part.Located(TopLoc_Location{}); known.Add(own)) builder.Add(unique, own);

    Bnd_Box box;
    BRepBndLib::Add(shape, box, Standard_False);
    Model model;
    // 5 мкм; у метровой модели -- 10, точнее координаты всё равно не хранятся.
    model.deflection = std::max(0.005, box.IsVoid() ? 0.0 : std::sqrt(box.SquareExtent()) * 1e-5);
    IMeshTools_Parameters how;
    how.Deflection = model.deflection;
    // Меньше 30 градусов: круче этого виды считают изломом (M3d::Model::wires).
    how.Angle = 12.0 * pi / 180.0;
    how.InParallel = Standard_True;
    BRepMesh_IncrementalMesh{unique, how, whole.Next(35)};
    if(stop.stop_requested()) return {};

    const Names names{reader.WS()};
    std::vector<TopoDS_Shape> taken; // что лежит в solids
    for(const TopoDS_Shape& part: parts) {
        if(stop.stop_requested()) return {};
        Solid solid = solidOf(part);
        if(solid.triangles.empty()) continue;
        solid.name = names.of(part);
        model.solids.push_back(std::move(solid));
        taken.push_back(part);
    }
    if(model.solids.empty()) throw ReadError{ReadError::NoShapes, {}};
    if(shape.ShapeType() == TopAbs_COMPOUND)
        collectSketches(shape, model.deflection, [&taken](const TopoDS_Shape& part) {
            const auto it = std::ranges::find_if(taken, [&part](const TopoDS_Shape& other) { return other.IsSame(part); });
            return it == taken.end() ? -1 : int(it - taken.begin());
        }, model.sketches);
    return model;
}

} // namespace

Model read(const std::string& path, std::stop_token stop, const std::function<void(int)>& progress) {
    try {
        return readShapes(path, stop, progress);
    } catch(const Standard_Failure& failure) {
        // Не std::exception: выше его никто бы не узнал.
        if(stop.stop_requested()) return {};
        throw ReadError{ReadError::Failure, std::string{failure.DynamicType()->Name()} + ": " + failure.GetMessageString()};
    }
}

} // namespace Step
