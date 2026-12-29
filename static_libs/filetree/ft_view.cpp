/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "ft_view.h"

#include "ft_node.h"
#include "ft_sidedelegate.h"
#include "ft_textdelegate.h"
#include "ft_typedelegate.h"

#include "abstract_file.h"
#include "gc_plugin.h"
#include "gc_types.h"
#include "project.h"
#include "shape_group.h"
#include "shapepluginin.h"

#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QTimer>
#include <QUndoStack>

#include <ranges>

namespace FileTree {

View::View(QWidget* parent)
    : QTreeView{parent} {
    setAlternatingRowColors(true);
    setAnimated(true);
    setUniformRowHeights(true);

    App::setFileTreeView(this);
}

View::~View() {
    App::setFileTreeView(nullptr);
}

void View::updateTree() {
    QModelIndexList collapsed;
    auto collect = [&](this auto&& self, const QModelIndex& parent) -> void {
        for(int row{}, count = model_->rowCount(parent); row < count; ++row) {
            const QModelIndex index = model_->index(row, 0, parent);
            if(!model_->rowCount(index)) continue;
            if(static_cast<Node*>(index.internalPointer())->startsCollapsed() && !isExpanded(index)) collapsed << index;
            self(index);
        }
    };
    collect({});
    expandAll();
    setAnimated(false);
    r::for_each(collapsed, [this](const QModelIndex& index) { collapse(index); });
    setAnimated(true);
}

void View::onSelectionChanged(const QItemSelection& selected, const QItemSelection& deselected) {
    // indexes() отдаёт каждую колонку строки: выделение ставим один раз на строку.
    // Сначала снять: строка группы снимает выделение со всех своих фигур, а
    // новой могла стать строка одной из них.
    for(auto& index: deselected.indexes())
        if(index.column() == 0) model_->setData(index, false, Role::Select);
    for(auto& index: selected.indexes())
        if(index.column() == 0) model_->setData(index, true, Role::Select);
}

void View::hideOther() {
    const int rowCount = model_->rowCount(menuIndex_.parent());
    // Через модель: она сама пошлёт dataChanged по каждой строке.
    for(int row{}; row < rowCount; ++row)
        model_->setData(menuIndex_.sibling(row, 0),
            row == menuIndex_.row() ? Qt::Checked : Qt::Unchecked, Qt::CheckStateRole);
}

void View::closeFile() {
    model_->removeRow(menuIndex_.row(), menuIndex_.parent());
    // if (App::drillForm())
    // App::drillForm().on_pbClose_clicked();
}

void View::closeFiles() {
    model_->removeRows(0, childCount_, menuIndex_);
}

void View::closeAllFiles(uint32_t /*type*/) {
    // WARNING   model_->createIndex(0, 0, &model_->fileFolders[type]);
    model_->removeRows(0, childCount_, menuIndex_);
}

void View::setModel(QAbstractItemModel* model) {
    QTreeView::setModel(model_ = static_cast<Model*>(model));

    connect(model_, &Model::rowsInserted, this, &View::updateTree);
    connect(model_, &Model::rowsRemoved, this, &View::updateTree);
    connect(model_, &Model::rowsMoved, this, &View::updateTree); // папка создаётся пустой и раскрыться не успела
    connect(model_, &Model::updateActions, this, &View::updateTree);
    connect(model_, &Model::select, this, [this](const QModelIndex& index) {
        selectionModel()->select(index, QItemSelectionModel::Rows | QItemSelectionModel::ClearAndSelect);
    });

    connect(selectionModel(), &QItemSelectionModel::selectionChanged, this, &View::onSelectionChanged);
    connect(selectionModel(), &QItemSelectionModel::selectionChanged, this, &View::updateTree);
    // Только F2. Умолчания (DoubleClicked, SelectedClicked) дрались бы с
    // mouseDoubleClickEvent: двойной клик по имени открывает форму плагина, а не
    // редактор, а одиночный по выделенной строке не должен делать ничего.
    setEditTriggers(QAbstractItemView::EditKeyPressed);

    header()->setStretchLastSection(false);
    header()->setSectionResizeMode(QHeaderView::Fixed);
    header()->setDefaultSectionSize(QFontMetrics(font()).size(Qt::TextSingleLine, u"123456789"_s).width()); // ~6 символов и ...
    header()->setSectionResizeMode(0, QHeaderView::Stretch);

    setItemDelegateForColumn(0, new TextDelegate{this});
    setItemDelegateForColumn(1, new SideDelegate{this});
    setItemDelegateForColumn(2, new TypeDelegate{this});

    setIconSize(QSize{24, 24});
}

void View::showExcellonDialog() { }

void View::contextMenuEvent(QContextMenuEvent* event) {
    menuIndex_ = indexAt(event->pos());
    qDebug() << menuIndex_;
    if(!menuIndex_.isValid())
        return;
    QMenu menu{this};
    childCount_ = static_cast<Node*>(menuIndex_.internalPointer())->childCount();
    if(menuIndex_.data(Role::NodeType).toInt() == Type::Folder) {
        const uint32_t type = menuIndex_.data(Role::Id).value<uint32_t>(); // File Type
        const int nodeType = menuIndex_.data(Role::ContentType).toInt();
        if(App::filePlugins().contains(type))
            App::filePlugin(type)->createMainMenu(menu, this);
        else if(App::gCodePlugins().contains(type))
            App::gCodePlugin(type)->createMainMenu(menu, this);
        else if(nodeType == Type::AbstractShape)
            App::shapePlugins().begin()->second->createMainMenu(menu, this);
        else if(type == G_CODE)
            App::gCodePlugins().begin()->second->createMainMenu(menu, this);
    } else {
        reinterpret_cast<Node*>(menuIndex_.internalId())->menu(menu, this);
        if(auto selectedRows{selectionModel()->selectedRows().toVector()}; selectedRows.count() > 1) {
            menu.addSeparator();
            // TODO rename Action in future.
            // Индексы -- постоянные: с последней УП уходит и папка программы,
            // а строки под ней сдвигаются.
            menu.addAction(QIcon::fromTheme(u"edit-delete"_s), tr("Delete Selected"),
                [rows = QList<QPersistentModelIndex>{selectedRows.begin(), selectedRows.end()}, this] {
                    // Удалённые фигуры возвращает один шаг отмены.
                    const bool shapes = r::any_of(rows, [](const QPersistentModelIndex& index) {
                        if(!index.isValid()) return false;
                        const auto* node = static_cast<Node*>(index.internalPointer());
                        return node->type_ == Type::AbstractShape || dynamic_cast<const Shapes::GroupNode*>(node);
                    });
                    if(shapes) App::undoStack().beginMacro(tr("Delete shapes"));
                    for(auto&& index: rows)
                        if(index.isValid()) model_->removeRow(index.row(), index.parent());
                    if(shapes) App::undoStack().endMacro();
                });
        }
        {
            auto selectedRows{selectionModel()->selectedRows().toVector()};
            if(selectedRows.empty())
                selectedRows.push_back(menuIndex_);
            // id фигур и файлов нумеруются независимо: искать файл можно только
            // по строке файла, иначе под id фигуры найдётся посторонний.
            auto fileOf = [](const QModelIndex& index) -> AbstractFile* {
                const auto type = static_cast<Node*>(index.internalPointer())->type_;
                return type == Type::File || type == Type::SubFile
                    ? App::project().file(index.data(FileTree::Id).toInt())
                    : nullptr;
            };
            if(r::any_of(selectedRows, fileOf)) {
                menu.addSeparator();
                menu.addAction(QIcon::fromTheme({}), tr("Transform"), [selectedRows, fileOf, this]() mutable {
                    auto files = selectedRows
                        | v::transform(fileOf)
                        | v::filter(
                            [](auto&& file) { return file != nullptr; });
                    if(!r::empty(files)
                        && TransformDialog({files.begin(), files.end()}, this).exec() == QDialog::Accepted)
                        App::project().setChanged();
                });
            }
        }
    }

    if(!menu.isEmpty())
        menu.exec(viewport()->mapToGlobal(event->pos()));
}

// Имя по одиночному клику не правится: двойной по нему открывает форму плагина.
// Переименование -- на F2 (QAbstractItemView::EditKeyPressed, см. setModel).
void View::mousePressEvent(QMouseEvent* event) {
    pressed_ = event->button() == Qt::LeftButton && event->modifiers() == Qt::NoModifier ? indexAt(event->pos()) : QModelIndex{};
    QTreeView::mousePressEvent(event);
}

// «Сторона» и «Тип» -- выпадающие списки, раскрываются одним кликом. По
// отпусканию, а не по нажатию: иначе отпускание досталось бы уже списку.
void View::mouseReleaseEvent(QMouseEvent* event) {
    QTreeView::mouseReleaseEvent(event);
    const QModelIndex index = std::exchange(pressed_, {});
    if(index.isValid() && index.column() != Column::NameColorVisible && index == indexAt(event->pos())
        && index.flags().testFlag(Qt::ItemIsEditable)) edit(index);
}

void View::mouseDoubleClickEvent(QMouseEvent* event) {
    menuIndex_ = indexAt(event->pos());
    if(!menuIndex_.isValid()) return QTreeView::mouseDoubleClickEvent(event);

    if(menuIndex_.column() != Column::NameColorVisible)
        return; // список раскрыт первым кликом

    // Файловый узел: его родитель -- папка типа, лежащая строкой в корне, или
    // папка программы в ней. Сами папки раскрываются, как обычно.
    auto* node = static_cast<Node*>(menuIndex_.internalPointer());
    if(menuIndex_.parent().row() > -1 && node->type_ != Type::Folder) {
        if(node->doubleClicked(this)) return;
        return hideOther();
    }

    QTreeView::mouseDoubleClickEvent(event);
}

} // namespace FileTree

#include "moc_ft_view.cpp"
