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
#include "dxf_model3d.h"

#include "entities/dxf_face3d.h"
#include "entities/dxf_polyline.h"

namespace Dxf {

void addPolyLine(M3d::Model& mesh, const PolyLine& pl) {
    auto& verts = mesh.verts;
    auto& faces = mesh.faces;
    // Записи координат и записи граней лежат в одном списке VERTEX вперемешку;
    // индексы граней (коды 71..74) — 1-based по списку координат этой полилинии.
    const int base = int(verts.size());

    for(const Vertex& v: pl.polyLine)
        if(!v.isFace()) verts.push_back(v.point3D());

    const int count = int(verts.size()) - base;
    if(!count) return;

    if(pl.polylineFlags & PolyLine::PolyfaceMesh) {
        for(const Vertex& v: pl.polyLine) {
            if(!v.isFace()) continue;
            M3d::Model::Face face{{-1, -1, -1, -1}};
            int n{};
            for(int i: v.faceIndex) {
                // Знак — признак скрытого ребра, на силуэт не влияет.
                const int idx = std::abs(i) - 1;
                if(!i || idx >= count) continue;
                // Треугольник AutoCAD часто пишет как четырёхугольник с
                // повтором: ребро нулевой длины уступает место следующему.
                if(n && face.v[n - 1] == base + idx) --n;
                face.v[n] = base + idx;
                face.hidden &= ~(1 << n);
                if(i < 0) face.hidden |= 1 << n;
                ++n;
            }
            if(n >= 3) faces.push_back(face);
        }
    } else if(pl.polylineFlags & PolyLine::_3DPolygonMesh) {
        // Регулярная сетка M×N, вершины идут по строкам.
        const int m = pl.vertexCountM, n = pl.vertexCountN;
        if(m < 2 || n < 2 || m * n != count) {
            qWarning("Dxf: polygon mesh %dx%d != %d vertices, skipped", m, n, count);
            return;
        }
        const bool closedM = pl.polylineFlags & PolyLine::ClosedPolyline;
        const bool closedN = pl.polylineFlags & PolyLine::ClosedInN;
        auto at = [&](int i, int j) { return base + (i % m) * n + (j % n); };
        for(int i{}; i < (closedM ? m : m - 1); ++i)
            for(int j{}; j < (closedN ? n : n - 1); ++j)
                faces.push_back({{at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)}});
    }
}

void addFace3D(M3d::Model& mesh, const Face3D& face) {
    auto& verts = mesh.verts;
    const int base = int(verts.size());
    const QPointF corner[4]{face.firstCorner, face.secondCorner, face.thirdCorner, face.fourthCorner};
    for(int i{}; i < 4; ++i)
        verts.emplace_back(float(corner[i].x()), float(corner[i].y()), float(face.cornerZ[i]));
    // Вырожденный четвёртый угол (треугольная грань) — совпадает с третьим.
    const bool tri = verts[base + 3] == verts[base + 2];
    // У треугольной третье ребро -- нулевой длины, замыкает её четвёртое.
    uint8_t hidden = face.invisibleEdgeFlags & 0xF;
    if(tri) hidden = (hidden & 0b11) | (hidden & 0b1000) >> 1;
    mesh.faces.push_back({{base, base + 1, base + 2, tri ? -1 : base + 3}, hidden});
}

} // namespace Dxf
