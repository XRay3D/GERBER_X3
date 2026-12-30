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
#pragma once

#include "ex_types.h"

#include "abstract_file.h"
#include "geo/util.h"

namespace Excellon {

class[[= Serial::name("Excellon")]] File : public AbstractFile, public QList<Hole> {
    Tools tools_;
    // Диаметры из комментариев HOLESIZE -- в миллиметрах, независимо от
    // формата: единица записана в самой строке (или следует из единиц файла
    // на момент чтения), и смена единиц в диалоге формата их не искажает.
    Tools holesizeMm_;
    friend class Parser;
    Format format_;

public:
    explicit File();
    ~File() override;

    uint32_t type() const override { return EXCELLON; }

    double tool(unsigned t) const;
    Tools tools() const;

    Format format() const;
    void setFormat(const Format& value);

    // AbstractFile interface
    void serialize(Serial::Writer& sb) const override { Serial::writeInto(sb, *this); }
    // Отверстия приходят из JSON без обратных связей: указатели на файл и на
    // формат движок не пишет (см. ex_types.h), а createGi ниже по цепочке уже
    // спрашивает у них диаметр текущего инструмента.
    void postLoad() {
        format_.file = this;
        for(Hole& hole: *this) {
            hole.file = this;
            hole.state.format = &format_;
            // Прежние версии писали дугу ломаной, но помнили и сам кадр.
            if(r::any_of(hole.state.rawPosList, &State::Pos::arc) && !Geo::hasArcs(hole.state.path))
                hole.state.rebuildPath();
        }
        AbstractFile::postLoad();
    }

    void createGi() override;
    void initFrom(AbstractFile* file) override;
    FileTree::Node* node() override;
    std::vector<GraphicObject> getDataForGC(std::span<Criteria> criterias, GCType gcType, bool test = {}) const override;

    QIcon icon() const override { return QIcon::fromTheme(u"drill-path"_s); }

protected:
    Geo::Polygons merge() const override;
};

} // namespace Excellon
