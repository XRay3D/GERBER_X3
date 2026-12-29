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
#include "dxf_insert.h"

#include "geo/util.h"

#include "dxf_block.h"
#include "dxf_types.h"

namespace Dxf {

InsertEntity::InsertEntity(Blocks& blocks, SectionParser* sp)
    : Entity{sp}
    , blocks(blocks) {
}

void InsertEntity::draw(const Placement* outer) const {
    const auto it = blocks.find(blockName);
    if(it == blocks.end() || it->second->entities.empty())
        return;
    if(outer && outer->contains(blockName)) {
        qWarning() << u"DXF: block inserts itself, skipped:"_s << blockName;
        return;
    }
    const Block& block = *it->second;

    // Методы QTransform домножают справа: записанное ПОЗЖЕ применяется к точке
    // РАНЬШЕ. Базовая точка блока -- в ноль, масштаб, ячейка массива, поворот,
    // точка вставки; шаг массива поворачивается вместе с блоком, но не
    // масштабируется.
    QTransform base = outer ? outer->transform : QTransform{};
    if(extrusionZ < 0.0) base.scale(-1.0, 1.0);
    base.translate(insPos.x(), insPos.y());
    base.rotate(rotationAngle);

    for(int row{}; row < std::max(rowCount, 1); ++row) {
        for(int col{}; col < std::max(colCount, 1); ++col) {
            Placement at;
            at.transform = base;
            at.transform.translate(col * colSpacing, row * rowSpacing);
            at.pos = at.transform.map(QPointF{});
            at.transform.scale(scaleX, scaleY);
            at.transform.translate(-block.basePoint.x(), -block.basePoint.y());
            at.layerName = layerName == u"0"_s && outer ? outer->layerName : layerName;
            at.blockName = blockName;
            at.outer = outer;
            at.scaleX = scaleX * (outer ? outer->scaleX : 1.0);
            at.scaleY = scaleY * (outer ? outer->scaleY : 1.0);
            const double up = (outer ? outer->scaleZ : 1.0) * (extrusionZ < 0.0 ? -1.0 : 1.0);
            at.scaleZ = up * scaleZ;
            at.z = (outer ? outer->z : 0.0) + up * insPosZ - at.scaleZ * block.basePointZ;
            at.rotationAngle = rotationAngle + (outer ? outer->rotationAngle : 0.0);
            for(const Entity* entity: block.entities)
                if(!entity->hidden) entity->draw(&at);
        }
    }
}

void InsertEntity::parse(CodeData& code) {
    do {
        switch(code.code()) {
        case SubclassMrker:
        case VariableAttributes : break;
        case BlockName          : blockName = code.string(); break;
        case InsPtX             : insPos.rx() = code; break;
        case InsPtY             : insPos.ry() = code; break;
        case InsPtZ             : insPosZ = code; break;
        case ScaleX             : scaleX = code; break;
        case ScaleY             : scaleY = code; break;
        case ScaleZ             : scaleZ = code; break;
        case RotationAngle      : rotationAngle = code; break;
        case ColCount           : colCount = code; break;
        case RowCount           : rowCount = code; break;
        case ColSpacing         : colSpacing = code; break;
        case RowSpacing         : rowSpacing = code; break;
        case ExtrusionDirectionX:
        case ExtrusionDirectionY: break;
        case ExtrusionDirectionZ: extrusionZ = code; break;
        default                 : Entity::parse(code);
        }
        code = sp->nextCode();
    } while(code.code() != 0);
}

} // namespace Dxf
