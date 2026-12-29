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
#include "dxf_layermodel.h"
#include "dxf_file.h"
#include "dxf_layer.h"
#include "ft_comboeditor.h"
#include "ft_node.h"
#include "gi_group.h"
#include "ft_model.h"

#include <QComboBox>
#include <QGraphicsScene>
#include <QPainter>

namespace Dxf {

QStringList keys(const Layers& layers) {
    QStringList sl;
    sl.reserve(static_cast<int>(layers.size()));
    for(auto& [key, _]: layers)
        sl.append(key);
    return sl;
}

LayerModel::LayerModel(Layers layers, QObject* parent)
    : QAbstractTableModel{parent}
    , layers(layers)
    , names(keys(layers)) {
    // Слой правят и из дерева: окно держим в согласии с ним.
    connect(App::fileModelPtr(), &FileTree::Model::dataChanged, this, [this] {
        if(!names.isEmpty())
            emit dataChanged(index(0, 0), index(names.size() - 1, ColumnCount - 1));
    });
}

// Порядок -- как у ItemsType.
static QStringList itemsTypeNames() { return {DxfObj::tr("Solid"), DxfObj::tr("Paths"), DxfObj::tr("Both")}; }

int LayerModel::rowCount(const QModelIndex& /*parent*/) const { return names.size(); }

int LayerModel::columnCount(const QModelIndex& /*parent*/) const { return ColumnCount; }

QVariant LayerModel::data(const QModelIndex& index, int role) const {
    switch(index.column()) {
    case Visible:
        switch(role) {
        case Qt::DisplayRole: return {};
        case Qt::CheckStateRole:
            if(layers.at(names[index.row()])->itemGroup())
                return layers.at(names[index.row()])->isVisible() ? Qt::Checked : Qt::Unchecked;
            return {};
        case Qt::EditRole:
            if(layers.at(names[index.row()])->itemGroup())
                return static_cast<int>(layers.at(names[index.row()])->isVisible());
            return {};
        case Qt::DecorationRole   : return decoration(layers.at(names[index.row()])->color());
        case Qt::TextAlignmentRole: return Qt::AlignCenter;
        }
        return {};
    case EntityCount:
        switch(role) {
        case Qt::DisplayRole:
            if(layers.at(names[index.row()])->itemGroup())
                return static_cast<int>(layers.at(names[index.row()])->itemGroup()->size());
            return DxfObj::tr("Empty layer");
        case Qt::TextAlignmentRole: return Qt::AlignCenter;
        }
        return {};
    case Type:
        switch(role) {
        case Qt::DisplayRole:
            if(layers.at(names[index.row()])->itemGroup())
                return itemsTypeNames().value(static_cast<int>(layers.at(names[index.row()])->itemsType()));
            return DxfObj::tr("Empty layer");
        case Qt::EditRole         : return static_cast<int>(layers.at(names[index.row()])->itemsType());
        case Qt::TextAlignmentRole: return Qt::AlignCenter;
        }
        return {};
    default: return {};
    }
}

bool LayerModel::setData(const QModelIndex& index, const QVariant& value, int role) {
    switch(index.column()) {
    case Visible:
        switch(role) {
        case Qt::CheckStateRole:
            if(!layers.at(names[index.row()])->itemGroup()) return false; // пустой слой
            layers.at(names[index.row()])->file()->setLayerVisible(names[index.row()], value.value<Qt::CheckState>() == Qt::Checked);
            return true;
        case Qt::DecorationRole:
            layers.at(names[index.row()])->setColor(value.value<QColor>());
            emit dataChanged(index, index);
            return true;
        default: return false;
        }
    case EntityCount:
    case Type:
        switch(role) {
        case Qt::EditRole:
            layers.at(names[index.row()])->file()->setLayerItemsType(names[index.row()], static_cast<ItemsType>(value.toInt()));
            return true;
        default: return {};
        }

    default: return false;
    }
    return false;
}

QVariant LayerModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if(role == Qt::DisplayRole) {
        if(orientation == Qt::Horizontal) {
            switch(section) {
            case Visible    : return DxfObj::tr("Visible\n& color");
            case EntityCount: return DxfObj::tr("Entity\ncount");
            case Type       : return DxfObj::tr("Visible\ntype");
            }
        } else {
            return names[section];
        }
    }
    return QAbstractTableModel::headerData(section, orientation, role);
}

Qt::ItemFlags LayerModel::flags(const QModelIndex& index) const {
    auto flags = Qt::ItemIsEnabled;
    switch(index.column()) {
    case Visible    : return flags | Qt::ItemIsUserCheckable;
    case EntityCount: return flags;
    case Type       : return flags | ((layers.at(names[index.row()])->itemGroup()) ? Qt::ItemIsEditable : Qt::NoItemFlags);
    default         : return flags;
    }
}

//------------------------------------------------------------------------------
/// \brief ItemsTypeDelegate::ItemsTypeDelegate
/// \param parent
///
ItemsTypeDelegate::ItemsTypeDelegate(QObject* parent)
    : QStyledItemDelegate{parent} {
}

QWidget* ItemsTypeDelegate::createEditor(QWidget* parent, const QStyleOptionViewItem& /*option*/, const QModelIndex& /*index*/) const {
    auto* comboBox = new FileTree::ComboEditor{parent};
    comboBox->addItems(itemsTypeNames());
    for(int i{}; i < comboBox->count(); ++i)
        comboBox->setItemData(i, comboBox->size(), Qt::SizeHintRole);
    connect(comboBox, qOverload<int>(&QComboBox::activated), this, &ItemsTypeDelegate::emitCommitData);
    connect(comboBox, &FileTree::ComboEditor::closed, this, &ItemsTypeDelegate::emitClose);
    return comboBox;
}

void ItemsTypeDelegate::setEditorData(QWidget* editor, const QModelIndex& index) const {
    auto* comboBox = qobject_cast<QComboBox*>(editor);
    if(!comboBox)
        return;
    comboBox->setCurrentIndex(index.data(Qt::EditRole).toInt());
}

void ItemsTypeDelegate::setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const {
    auto* comboBox = qobject_cast<QComboBox*>(editor);
    if(!comboBox)
        return;
    model->setData(index, comboBox->currentIndex());
}

void ItemsTypeDelegate::emitCommitData() {
    auto* editor = qobject_cast<QWidget*>(sender());
    emit commitData(editor);
    emit closeEditor(editor);
}

void ItemsTypeDelegate::emitClose() { emit closeEditor(qobject_cast<QWidget*>(sender())); }

} // namespace Dxf

#include "moc_dxf_layermodel.cpp"
