/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                           *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include "drill_creator.h"
#include "gc_file.h"
#include "project.h"

namespace Drilling {

constexpr auto DRILLING = "Drilling"_hash32;

// Строка таблицы инструментов, из которой посчитана УП. Ключ -- ИМЯ: индекс
// строки зависит от порядка апертур в файле и от того, какой файл выбран в
// combobox'е, а имя переживает и то, и другое. Имя с глубиной написано на языке
// программы: на другом языке строку узнают по диаметру и глубине.
struct RowRef {
    QString name;
    Tool::ID toolId{};
    bool useForCalc{};
    double diameter{}, depth{}; // ноль -- в проекте не записаны
};

class[[= Serial::name("Drilling")]] File final : public GCode::File {
public:
    void serialize(Serial::Writer& sb) const override { Serial::writeInto(sb, *this); }
    using GCode::File::File;
    explicit File(GCode::Params&& newGcp)
        : GCode::File{std::move(newGcp)} {
        if(gcp.tools.front().diameter())
            regenerate();
    }
    // Без текста: УП собрана в рабочем потоке, а генерации нужны движок поста
    // и буфер обмена -- её сделает GCode::Form::fileHandler в GUI-потоке.
    enum DeferredTag { Deferred };
    File(GCode::Params&& newGcp, DeferredTag)
        : GCode::File{std::move(newGcp)} { }
    // Отверстия не сверлятся, а фрезеруются: чем именно (Creator::Milling).
    int holeMilling() const {
        const auto it = gcp.params.find(Creator::HoleMilling);
        return it == gcp.params.end() ? Creator::Drill : static_cast<int>(it->second.toInt());
    }
    // Чем заполнить таблицу при открытии УП на правку. Хранится в самой УП, а
    // не в Params: Variant умеет только числа и UsedItems, строки в него не лягут.
    const std::vector<RowRef>& rows() const { return rows_; }
    void setRows(std::vector<RowRef> rows) { rows_ = std::move(rows); }
    int worckType() const { return worckType_; }
    void setWorckType(int type) { worckType_ = type; }
    int32_t srcFileId() const { return srcFileId_; }
    void setSrcFileId(int32_t id) { srcFileId_ = id; }

    QIcon icon() const override { return QIcon::fromTheme(u"drill-path"_s); }
    uint32_t type() const override { return DRILLING; }
    void createGi() override {
        if(holeMilling() == Creator::Pocket)
            createGiPocket();
        else if(holeMilling() == Creator::Profile || gcp.slotMilling())
            createGiProfile();
        else
            createGiDrill();
        itemGroup()->setVisible(true);
    }

private:
    std::vector<RowRef> rows_;
    int worckType_{};
    int32_t srcFileId_{-1};
};

} // namespace Drilling
