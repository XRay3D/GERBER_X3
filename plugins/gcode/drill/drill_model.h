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

#include <array>

#include "plugintypes.h"
#include "tool.h"
#include <QAbstractTableModel>
#include <QIcon>

namespace Drilling {

namespace Gi {
class Preview;
}

struct Row {
    // Превью держат Row& на строку, а деструктор строки удаляет превью:
    // копия удалила бы их дважды. Строки создаются разом в конструкторе модели.
    Row() = default;
    Row(const Row&) = delete;
    Row& operator=(const Row&) = delete;
    ~Row();
    // Иконка, тонированная под состояние строки; кэш -- data() зовут на каждую отрисовку.
    QIcon tinted(int state, QColor color) const;
    /*const*/ QIcon icon;
    /*const*/ QStringList name;
    /*const*/ double diameter{};
    /*const*/ bool isSlot{};
    /*const*/ double depth{std::numeric_limits<double>::quiet_NaN()}; // своя глубина отверстий; NaN -- файл не знает
    /*const*/ Side side{NullSide}; // своя сторона; NullSide -- та, что у файла
    bool useForCalc{};
    Tool::ID toolId{};
    std::vector<Gi::Preview*> items;

private:
    mutable std::array<QIcon, 3> tinted_;
};

class Model : public QAbstractTableModel {
    Q_OBJECT

    std::vector<Row> data_;

    enum {
        Name,
        Tool,
        ColumnCount
    };

signals:
    void set(int, bool);

public:
    explicit Model(size_t rowCount, QObject* parent = nullptr);

    bool isSlot(int row) const { return data_[row].isSlot; }
    bool useForCalc(int row) const { return data_[row].useForCalc; }

    Tool::ID toolId(int row) const { return data_[row].toolId; }

    void setCreate(int row, bool create);
    // Строки, чей инструмент удалили из базы, -- снова без инструмента.
    void dropMissingTools();
    void setToolId(int row, Tool::ID id);
    // void setType(int type_) { type = type_; }

    // QAbstractItemModel interface
    int rowCount(const QModelIndex& parent = {}) const override;
    int columnCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;

    std::vector<Row>& data() { return data_; }
    const std::vector<Row>& data() const { return data_; }
    auto begin() { return data_.begin(); }
    auto end() { return data_.end(); }
};

} // namespace Drilling
