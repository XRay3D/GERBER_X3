/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 30, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "layerrows.h"

#include "abstract_file.h"
#include "ft_model.h"
#include "ft_view.h"
#include "project.h"

#include <QColorDialog>
#include <QMenu>

namespace M3d {

// Переводы здешних строк -- в модуле DXF, как и у имён видов.

FileRow::FileRow(AbstractFile* file)
    : FileTree::Node{FileTree::File}
    , file_{file} { }

int32_t FileRow::id() const { return file_->id(); }

void FileRow::rowsChanged() {
    auto& model = App::fileModel();
    auto changed = [&model](this auto&& self, const QModelIndex& parent) -> void {
        const int rows = model.rowCount(parent);
        if(!rows) return;
        emit model.dataChanged(model.index(0, 0, parent), model.index(rows - 1, model.columnCount(parent) - 1, parent));
        for(int row{}; row < rows; ++row) self(model.index(row, 0, parent));
    };
    const QModelIndex file = index();
    emit model.dataChanged(file, index(FileTree::Column::Count - 1));
    changed(file);
}

std::vector<FileTree::Node*> FileRow::layerRows() {
    struct Floor {
        QString name;
        std::pair<bool, double> place; // сначала площадки сверху вниз, потом прочее
    };
    std::map<QString, std::vector<Floor>> floors; // вид -> его площадки
    std::vector<QString> views;
    for(const QString& name: layerNames()) {
        const auto state = layer(name);
        if(!state) continue;
        if(state->parent.isEmpty()) views.push_back(name);
        else floors[state->parent].emplace_back(name, std::pair{!state->title.isEmpty(), std::isnan(state->depth) ? -1.0 : state->depth});
    }
    std::vector<FileTree::Node*> rows;
    for(const QString& view: views) {
        auto* row = rows.emplace_back(new LayerRow{this, view});
        // Сверху вниз, а не по имени: «10.000» по алфавиту раньше «2.000».
        r::stable_sort(floors[view], {}, &Floor::place);
        for(const Floor& floor: floors[view]) row->addChild(new LayerRow{this, floor.name});
    }
    return rows;
}

void FileRow::replaceRows(int from, const std::vector<FileTree::Node*>& rows) {
    auto& model = App::fileModel();
    // Индекс самого узла: собранный вручную врал бы о строке файла.
    const QModelIndex file = index();
    if(const int count = childCount(); count > from) {
        model.beginRemoveRows(file, from, count - 1);
        for(int row = count; row-- > from;) remove(row);
        model.endRemoveRows();
    }
    if(rows.empty()) return;
    model.beginInsertRows(file, from, from + int(rows.size()) - 1);
    for(auto* row: rows) addChild(row);
    model.endInsertRows();
}

void FileRow::colorize() {
    std::vector<QString> names;
    auto collect = [&names](this auto&& self, const FileTree::Node* parent) -> void {
        for(int i{}; i < parent->childCount(); ++i)
            if(auto* row = dynamic_cast<LayerRow*>(parent->child(i))) {
                names.push_back(row->name());
                self(row);
            }
    };
    collect(this);
    const auto count = names.size();
    for(size_t i{}; i < count; ++i)
        setLayerColor(names[i], QColor::fromHsv(count > 1 ? int(200.0 * i / (count - 1)) : 0, 255, 255));
    rowsChanged();
}

bool FileRow::setData(const QModelIndex& index, const QVariant& value, int role) {
    switch(role) {
    case Qt::CheckStateRole:
        file_->setVisible(value.value<Qt::CheckState>() == Qt::Checked);
        break;
    case Qt::EditRole:
        switch(FileTree::Column(index.column())) {
        case FileTree::Column::Side     : file_->setSide(static_cast<Side>(value.toBool())); return true;
        case FileTree::Column::ItemsType: file_->setItemType(value.toInt()); break;
        default                         : return false;
        }
        break;
    case FileTree::Select:
        for(auto* group: file_->itemGroups())
            group->setZValue((value.toBool() ? +(id() + 1) : -(id() + 1)) * 1000);
        return true;
    default: return false;
    }
    App::project().setChanged();
    rowsChanged();
    return true;
}

Qt::ItemFlags FileRow::flags(const QModelIndex& index) const {
    constexpr Qt::ItemFlags flags = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
    switch(FileTree::Column(index.column())) {
    case FileTree::Column::NameColorVisible: return flags | Qt::ItemIsUserCheckable;
    case FileTree::Column::Side:
    case FileTree::Column::ItemsType       : return flags | Qt::ItemIsEditable;
    default                                : return flags;
    }
}

// Ячейки «Сторона» и «Тип» -- у файла и у слоя одинаковые.
static QVariant sideData(Side side, int role) {
    switch(role) {
    case Qt::DisplayRole:
    case Qt::ToolTipRole: return FileTree::Node::sideStr(side);
    case Qt::EditRole   : return static_cast<bool>(side);
    default             : return {};
    }
}

static QVariant typeData(const AbstractFile* file, int type, int role) {
    const LayerType& shown = file->displayedTypes().at(type);
    switch(role) {
    case Qt::DisplayRole: return shown.shortActName();
    case Qt::ToolTipRole: return shown.actToolTip;
    case Qt::EditRole   : return shown.id;
    default             : return {};
    }
}

QVariant FileRow::data(const QModelIndex& index, int role) const {
    if(role == FileTree::Id) return id();
    switch(FileTree::Column(index.column())) {
    case FileTree::Column::NameColorVisible:
        switch(role) {
        case Qt::DisplayRole   : return file_->shortName();
        case Qt::ToolTipRole   : return QString{file_->shortName() + u'\n' + file_->name()};
        case Qt::CheckStateRole: return file_->isVisible() ? Qt::Checked : Qt::Unchecked;
        case Qt::DecorationRole: return file_->icon();
        default                : return {};
        }
    case FileTree::Column::Side     : return sideData(file_->side(), role);
    case FileTree::Column::ItemsType: return typeData(file_, file_->itemsType(), role);
    default                         : return {};
    }
}

///////////////////////////////////

LayerRow::LayerRow(FileRow* owner, const QString& name)
    : FileTree::Node{FileTree::SubFile}
    , owner_{owner}
    , name_{name} { }

bool LayerRow::setData(const QModelIndex& index, const QVariant& value, int role) {
    if(!owner_->layer(name_)) return false;
    switch(FileTree::Column(index.column())) {
    case FileTree::Column::NameColorVisible:
        if(role != Qt::CheckStateRole) return false;
        owner_->setLayerVisible(name_, value.value<Qt::CheckState>() == Qt::Checked);
        return true;
    case FileTree::Column::ItemsType:
        if(role != Qt::EditRole) return false;
        owner_->setLayerItemsType(name_, value.toInt());
        return true;
    case FileTree::Column::Side:
        if(role != Qt::EditRole) return false;
        owner_->setLayerSide(name_, static_cast<Side>(value.toBool()));
        return true;
    default: return false;
    }
}

Qt::ItemFlags LayerRow::flags(const QModelIndex& index) const {
    Qt::ItemFlags flags = Qt::ItemIsEnabled;
    if(childs.empty()) flags |= Qt::ItemNeverHasChildren;
    switch(FileTree::Column(index.column())) {
    case FileTree::Column::NameColorVisible: return flags | Qt::ItemIsUserCheckable;
    case FileTree::Column::ItemsType: {
        // Эскиз -- одни линии, выбирать ему не из чего.
        const auto state = owner_->layer(name_);
        return state && state->title.isEmpty() ? flags | Qt::ItemIsEditable : flags;
    }
    case FileTree::Column::Side: {
        const auto state = owner_->layer(name_);
        return state && state->side ? flags | Qt::ItemIsEditable : flags;
    }
    default: return flags;
    }
}

QVariant LayerRow::data(const QModelIndex& index, int role) const {
    if(role == FileTree::Id) return id();
    const auto state = owner_->layer(name_);
    if(!state) return {};
    switch(FileTree::Column(index.column())) {
    case FileTree::Column::NameColorVisible:
        switch(role) {
        case Qt::DisplayRole:
            if(!state->title.isEmpty()) return state->title;
            if(!state->parent.isEmpty() && !std::isnan(state->depth)) return QCoreApplication::translate("Dxf::DxfObj", "Depth: %1 mm").arg(state->depth, 0, 'f', 3);
            [[fallthrough]];
        case Qt::ToolTipRole   : return name_;
        case Qt::CheckStateRole: return state->visible ? Qt::Checked : Qt::Unchecked;
        case Qt::DecorationRole: return decoration(state->color);
        default                : return {};
        }
    case FileTree::Column::Side     : return state->side ? sideData(*state->side, role) : QVariant{};
    case FileTree::Column::ItemsType: return typeData(owner_->file(), state->itemsType, role);
    default                         : return {};
    }
}

void LayerRow::menu(QMenu& menu, FileTree::View* tv) {
    menu.addAction(QIcon::fromTheme(u"hint"_s), QCoreApplication::translate("Dxf::DxfObj", "&Hide other"), tv, &FileTree::View::hideOther);
    menu.addAction(QIcon::fromTheme(u"color-management"_s), QCoreApplication::translate("Dxf::DxfObj", "Change color"), [tv, this] {
        const auto state = owner_->layer(name_);
        if(!state) return;
        QColorDialog dialog{tv};
        dialog.setCurrentColor(state->color);
        if(!dialog.exec()) return;
        owner_->setLayerColor(name_, dialog.currentColor());
        owner_->rowsChanged();
    });
}

} // namespace M3d
