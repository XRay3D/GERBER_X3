/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "dxf_entity.h"

namespace Dxf {

/////////////////////////////////////////////////////
/// \brief Placement -- место вставки блока в чертеже.
/// Вложенные вставки складываются: transform ведёт из координат блока сразу в
/// координаты чертежа, outer -- вставка снаружи.
///
struct Placement {
    QTransform transform;
    QPointF pos;                // точка вставки в чертеже
    QString layerName = u"0"_s; // "0" -- элементы остаются в своих слоях
    QString blockName;
    const Placement* outer = nullptr;
    double scaleX = 1.0;
    double scaleY = 1.0;
    double rotationAngle{};
    // Высота точки блока в чертеже: z + scaleZ * её высота в блоке.
    double z{};
    double scaleZ = 1.0;

    // Блок вставлен в самого себя (хотя бы через другие) -- рисовать нельзя.
    bool contains(const QString& name) const {
        return blockName == name || (outer && outer->contains(name));
    }
};

struct InsertEntity final : Entity {
    InsertEntity(Blocks& blocks, SectionParser* sp);

    // Entity interface
public:
    void draw(const Placement* outer = nullptr) const override;
    void parse(CodeData& code) override;
    Type type() const override { return Type::INSERT; }
    DxfGo toGo() const override {
        qWarning("%s NOT IMPLEMENTED!", __PRETTY_FUNCTION__);
        return {};
    }

    enum DataEnum {
        SubclassMrker = 100,       // Subclass marker (AcDbBlockReference)
        VariableAttributes = 66,   // Variable attributes-follow flag (optional; default = 0);
                                   // if the value of attributes-follow flag is 1,
                                   // a series of attribute entities is expected to follow the insert, terminated by a seqend entity*/
        BlockName = 2,             // Block name
        InsPtX = 10,               // Insertion point (in OCS) // DXF: X value; APP: 3D point
        InsPtY = 20,               // DXF: Y value of insertion point (in OCS)
        InsPtZ = 30,               // DXF: Z value of insertion point (in OCS)
        ScaleX = 41,               // X scale factor (optional; default = 1)
        ScaleY = 42,               // Y scale factor (optional; default = 1)
        ScaleZ = 43,               // Z scale factor (optional; default = 1)
        RotationAngle = 50,        // Rotation angle (optional; default = 0)+
        ColCount = 70,             // Column count (optional; default = 1)
        RowCount = 71,             // Row count (optional; default = 1)
        ColSpacing = 44,           // Column spacing (optional; default = 0)
        RowSpacing = 45,           // Row spacing (optional; default = 0)
        ExtrusionDirectionX = 210, // Extrusion direction (optional; default = 0, 0, 1) // DXF: X value; APP: 3D vector
        ExtrusionDirectionY = 220, // DXF: Y value of extrusion direction (optional)
        ExtrusionDirectionZ = 230, // DXF: Z value of extrusion direction (optional)
    };

    Blocks& blocks;
    QString blockName; // Block name
    QPointF insPos;    // Точка вставки (в ОСК). Файл DXF: значение X; приложение: 3D-точка
    double scaleX = 1; // Масштабный коэффициент по оси X(необязательно; значение по умолчанию = 1)
    double scaleY = 1; // Масштабный коэффициент по оси Y (необязательно; значение по умолчанию = 1)
    double insPosZ{};
    double scaleZ = 1;
    double rotationAngle{};
    int colCount = 1;    // Column count (optional; default = 1)
    int rowCount = 1;    // Row count (optional; default = 1)
    double colSpacing{}; // Column spacing (optional; default = 0)
    double rowSpacing{}; // Row spacing (optional; default = 0)
};

} // namespace Dxf
