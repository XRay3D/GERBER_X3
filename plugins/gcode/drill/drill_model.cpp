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
#include "drill_model.h"
#include "drill_form.h"
#include "drill_gi_preview.h"
#include "drill_header.h"
#include "tool_pch.h"

#include <QBitmap>
#include <QDebug>
#include <QPainter>

namespace Drilling {

Model::Model(size_t rowCount, QObject* parent)
    : QAbstractTableModel{parent}
    , data_(rowCount) { }

void Model::setToolId(int row, Tool::ID id) {
    // Инструмент могли удалить из базы, а проект -- принести с чужого
    // компьютера: без него строка остаётся невыбранной.
    if(!App::toolHolder().find(id)) id = Tool::ID::Null;
    if(data_[row].toolId != id)
        data_[row].useForCalc = id > Tool::ID::Null;
    data_[row].toolId = id;
    for(auto item: data_[row].items) {
        // Флаг должен быть выставлен ДО updateTool(), т.к. тот в конце вызывает
        // changeColor(), которая читает ItemIsSelectable как признак "Used" —
        // иначе цвет пересчитывается по ещё не обновлённому (старому) флагу.
        item->setFlag(QGraphicsItem::ItemIsSelectable, id > Tool::ID::Null);
        item->updateTool();
    }
    emit set(row, id > Tool::ID::Null);
    emit dataChanged(createIndex(row, 0), createIndex(row, 1));
}

void Model::dropMissingTools() {
    for(int row{}; row < rowCount(); ++row)
        if(const auto id = data_[row].toolId; id != Tool::ID::Null && !App::toolHolder().find(id))
            setToolId(row, Tool::ID::Null);
}

void Model::setCreate(int row, bool create) {
    if(data_[row].toolId == Tool::ID::Null)
        return;
    data_[row].useForCalc = create;
    for(auto item: data_[row].items) {
        item->setFlag(QGraphicsItem::ItemIsSelectable, create);
        item->changeColor();
    }
    emit dataChanged(createIndex(row, 0), createIndex(row, ColumnCount - 1));
    emit headerDataChanged(Qt::Vertical, row, row);
}

int Model::rowCount(const QModelIndex& /*parent*/) const { return static_cast<int>(data_.size()); }

int Model::columnCount(const QModelIndex& /*parent*/) const { return ColumnCount; }

QVariant Model::data(const QModelIndex& index, int role) const {
    int row = index.row();
    if(index.column() == Name) {
        switch(role) {
        case Qt::DisplayRole:
            return data_[row].name.back();
        case Qt::DecorationRole: {
            const Row& r = data_[row];
            const bool hasTool = r.toolId > Tool::ID::Null;
            if(hasTool && !r.isSlot) return r.icon;
            if(hasTool) return r.tinted(0, QColor(255, 0, 0));      // паз с инструментом
            if(r.isSlot) return r.tinted(1, QColor(255, 100, 100)); // паз без инструмента
            return r.tinted(2, QColor(100, 100, 100));              // отверстие без инструмента
        }
        case Qt::UserRole: return row;
        default          : break;
        }
    } else {
        if(const auto* tool = App::toolHolder().find(data_[row].toolId); !tool)
            switch(role) {
            case Qt::DisplayRole      : return tr("Select Tool");
            case Qt::TextAlignmentRole: return Qt::AlignCenter;
            case Qt::UserRole         : return +data_[row].toolId;
            default                   : break;
            }
        else
            switch(role) {
            case Qt::DisplayRole   : return tool->name();
            case Qt::DecorationRole: return tool->icon();
            case Qt::UserRole      : return +data_[row].toolId;
            default                : break;
            }
    }
    return {};
}

QVariant Model::headerData(int section, Qt::Orientation orientation, int role) const {
    switch(role) {
    case Qt::DisplayRole:
        if(orientation == Qt::Horizontal) {
            switch(section) {
            case Name: return {tr("Aperture") + u" / "_s + tr("Tool")};
            case Tool:;
                return tr("Tool");
            }
        }
        return data_[section].name.value(0);
    case Qt::SizeHintRole:
        if(orientation == Qt::Vertical)
            return QFontMetrics(QFont()).boundingRect(u"T999"_s).size() + QSize(Header::DelegateSize + 10, 1);
        return {};
    case Qt::TextAlignmentRole:
        if(orientation == Qt::Vertical)
            return static_cast<int>(Qt::AlignRight) | static_cast<int>(Qt::AlignVCenter);
        return Qt::AlignCenter;
    default: return {};
    }
}

Qt::ItemFlags Model::flags(const QModelIndex& index) const {
    if(index.column() == Name)
        return Qt::ItemIsEnabled | Qt::ItemIsUserCheckable;
    return Qt::ItemIsSelectable | Qt::ItemIsEnabled;
}

Row::~Row() { qDeleteAll(items); }

QIcon Row::tinted(int state, QColor color) const {
    QIcon& cached = tinted_.at(state);
    if(cached.isNull()) {
        QImage image(icon.pixmap(24, 24).toImage());
        for(int x{}; x < image.width(); ++x)
            for(int y{}; y < image.height(); ++y) {
                color.setAlpha(image.pixelColor(x, y).alpha());
                image.setPixelColor(x, y, color);
            }
        cached = QIcon(QPixmap::fromImage(image));
    }
    return cached;
}


} // namespace Drilling

#include "moc_drill_model.cpp"
