/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2025                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "dxf_tables.h"
#include "tables/dxf_abstracttable.h"

namespace Dxf {

SectionTABLES::SectionTABLES(File* file, Codes::iterator from, Codes::iterator to)
    : SectionParser(from, to, file)
    , layers(file->layers()) {
    parse();
}

SectionTABLES::~SectionTABLES() {
    for(const auto& [k, v]: tables) {
        (void)k;
        qDeleteAll(v);
    }
}

void SectionTABLES::parse() {
    do {
        CodeData code(nextCode());
        if(code.isMark(u"TABLE")) {
            // Заголовок таблицы (имя и число записей) записью не является:
            // прочитанный как слой, он давал фантомный слой "LAYER".
            do code = nextCode();
            while(code.code() != 0);
            while(!code.isMark(u"ENDTAB")) {
                auto type = AbstractTable::toType(code);
                switch(type) {
                case AbstractTable::APPID       : /* tables[type].append(new AppId{this});*/ break;
                case AbstractTable::BLOCK_RECORD: /* tables[type].append(new BlockRecord{this});*/ break;
                case AbstractTable::DIMSTYLE    : /* tables[type].append(new DimStyle{this});*/ break;
                case AbstractTable::LAYER       : tables[type].append(new Layer{this}); break;
                case AbstractTable::LTYPE       : /* tables[type].append(new LType{this});*/ break;
                case AbstractTable::STYLE       : tables[type].append(new Style{this}); break;
                case AbstractTable::UCS         : /* tables[type].append(new UCS{this});*/ break;
                case AbstractTable::VIEW        : /* tables[type].append(new View{this});*/ break;
                case AbstractTable::VPORT       : /* tables[type].append(new VPort{this});*/ break;
                }
                if(tables.contains(type)) {
                    try {
                        tables[type].last()->parse(code);
                    } catch(const QString& error) {
                        // Запись остаётся с тем, что прочитать успели: на слой и
                        // стиль ссылаются объекты чертежа.
                        qWarning().noquote() << u"DXF: table record damaged: %1"_s.arg(error);
                        while(code.code() != 0) code = nextCode();
                    }
                    if(type == AbstractTable::LAYER) {
                        // Слоями, откуда бы они ни взялись, владеет файл.
                        auto layer = static_cast<Layer*>(tables[type].takeLast());
                        delete std::exchange(layers[layer->name()], layer);
                    }
                } else {
                    // skip unimplemented tables
                    do {
                        code = nextCode();
                    } while(code.code() != 0);
                }
            }
        }
    } while(hasNext());
}

} // namespace Dxf
