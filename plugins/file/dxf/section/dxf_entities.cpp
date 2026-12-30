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
#include "dxf_entities.h"
#include "dxf_file.h"
#include "entities/dxf_allentities.h"
#include "geo/cancel.h"

#include <QGraphicsView>
#include <QTimer>

namespace Dxf {
SectionENTITIES::SectionENTITIES(File* file, Codes::iterator from, Codes::iterator to)
    : SectionParser(from, to, file)
    , sp(this)
    , blocks(file->blocks()) {
    parse();
}

SectionENTITIES::SectionENTITIES(Blocks& blocks, CodeData& code, SectionParser* sp)
    : SectionParser(sp->from, sp->to, sp->it, sp->file)
    , sp(sp)
    , blocks(blocks) {
    do {
        if(Entity* entity = parseEntity(code))
            entities.push_back(entity);
    } while(!Block::isEnd(code));
}

SectionENTITIES::~SectionENTITIES() {
}

void SectionENTITIES::parse() {
    CodeData code = nextCode();
    code = nextCode();
    code = nextCode();
    // К этому моменту file->entities_ уже может содержать сущности, разобранные
    // при чтении секции BLOCKS (они хранятся там же, чтобы id оставался индексом
    // в общем векторе). Их рисовать здесь нельзя: они будут отрисованы через
    // InsertEntity::draw() с нужным смещением/масштабом/поворотом, когда до них
    // дойдёт очередь при разборе соответствующего INSERT. Иначе геометрия блока
    // рисуется ещё и напрямую, в исходных координатах блока с масштабом 1:1.
    const size_t first = file->entities_.size();
    while(!code.isMark(u"ENDSEC")) parseEntity(code);
    int hidden{};
    for(size_t i = first; i < file->entities_.size(); ++i) {
        Entity* entity = file->entities_[i].get();
        if(entity->hidden) {
            ++hidden;
            continue;
        }
        // 3D-геометрия не рисуется в слой напрямую: она копится в модели файла
        // и превращается в проекционные слои-силуэты (File::createProjectionLayers).
        if(auto pl = dynamic_cast<PolyLine*>(entity); pl && pl->isMesh())
            addPolyLine(file->mesh_, *pl);
        else if(auto face = dynamic_cast<Face3D*>(entity); face && face->is3D())
            addFace3D(file->mesh_, *face);
        else
            entity->draw();
    }
    if(hidden) qInfo() << u"DXF: hidden and paper space entities skipped:"_s << hidden;
}

Entity* SectionENTITIES::parseEntity(CodeData& code) {
    const QString name = code;
    const int line = code.line();
    auto entity = entityParse(code);
    try {
        entity->parse(code);
    } catch(const Geo::Cancelled&) {
        throw; // отмена пользователем, ловим ДО std::exception
    } catch(const QString& error) {
        // Элемент, который прочитать нельзя, не уносит с собой весь чертёж:
        // доходим до следующего (код 0) и продолжаем с него.
        qWarning().noquote() << u"DXF: %1 skipped, line %2: %3"_s.arg(name).arg(line).arg(error);
        while(code.code() != 0) code = sp->nextCode();
        return nullptr;
    }
    // id -- индекс в общем векторе
    entity->id = file->entities_.size();
    return file->entities_.emplace_back(std::move(entity)).get();
}

std::shared_ptr<Entity> SectionENTITIES::entityParse(CodeData& code) {
    key = Entity::toType(code);
    return createEntity(key, blocks, sp);
}

} // namespace Dxf
