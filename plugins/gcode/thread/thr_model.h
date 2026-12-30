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

namespace Threading {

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
    /*const*/ double diameter{}; // номинал резьбы; у отверстия, про резьбу которого файл молчит, -- его диаметр
    /*const*/ double drilled{};  // диаметр в файле
    /*const*/ double depth{};    // своя глубина; 0 -- файл не знает
    /*const*/ HoleThread thread;
    /*const*/ Side side{NullSide}; // своя сторона; NullSide -- та, что у файла
    bool useForCalc{};
    Tool::ID toolId{};
    double correction{};
    double holeDiameter{};
    std::vector<Gi::Preview*> items;

private:
    mutable std::array<QIcon, 3> tinted_;
};

class Model : public QAbstractTableModel {
    Q_OBJECT

    std::vector<Row> data_;
    bool outside_{};

    // Диаметр, до которого доходит вершина зуба, -- под инструмент строки.
    double defaultHoleDiameter(int row) const;

public:
    enum {
        Name,
        Tool,
        Correction,
        HoleDiameter,
        ColumnCount
    };

signals:
    void set(int, bool);

public:
    explicit Model(size_t rowCount, QObject* parent = nullptr);

    bool useForCalc(int row) const { return data_[row].useForCalc; }

    Tool::ID toolId(int row) const { return data_[row].toolId; }
    double correction(int row) const { return data_[row].correction; }
    double holeDiameter(int row) const { return data_[row].holeDiameter; }

    void setCreate(int row, bool create);
    // Строки, чей инструмент удалили из базы, -- снова без инструмента.
    void dropMissingTools();
    void setToolId(int row, Tool::ID id);
    void setCorrection(int row, double value);
    void setHoleDiameter(int row, double value);
    // Наружная резьба: вместо отверстия -- диаметр, до которого прорезается
    // стержень. Исправленное вручную не трогается.
    void setOutside(bool outside);
    // Резьбу из файла забыть: размеры называет пользователь.
    void dropThread(int row);
    // Шаг фрезы не тот, что у резьбы в файле.
    bool wrongPitch(int row) const;
    // void setType(int type_) { type = type_; }

    // QAbstractItemModel interface
    int rowCount(const QModelIndex& parent = {}) const override;
    int columnCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex& index, const QVariant& value, int role = Qt::EditRole) override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;

    std::vector<Row>& data() { return data_; }
    const std::vector<Row>& data() const { return data_; }
    auto begin() { return data_.begin(); }
    auto end() { return data_.end(); }
};

} // namespace Threading
