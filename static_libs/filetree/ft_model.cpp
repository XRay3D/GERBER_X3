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
#include "ft_model.h"
#include "ft_foldernode.h"

#include "abstract_file.h"
#include "abstract_fileplugin.h"
#include "abstract_shape.h"
#include "gc_types.h"
#include "md5.h"
#include "project.h"
#include "shape_group.h"

#include <QTimer>
#include <QUndoStack>

namespace FileTree {

using TreeItem = Node;

Model::Model(QObject* parent)
    : QAbstractItemModel{parent}
    , rootItem(new FolderNode{u"rootItem"_s})
    , mimeType(u"application/GCodeItem"_s) {
    App::setFileModel(this);
}

Model::~Model() {
    delete rootItem;
    App::setFileModel(nullptr);
}

QModelIndex Model::nodeIndex(Node* node) const {
    if(!node || node == rootItem)
        return {}; // корень дерева — невалидный индекс
    return createIndex(node->row(), 0, node);
}

Node* Model::folderNode(uint32_t type, const QString& name) {
    auto& itemFolder = fileFolders[type];
    if(!itemFolder) {
        auto folder = new FolderNode{name, static_cast<int32_t>(type)};
        appendChild(rootItem, folder);
        itemFolder = folder;
    }
    return itemFolder;
}

int Model::appendChild(Node* folder, Node* node) {
    int rowCount = folder->childCount();
    beginInsertRows(nodeIndex(folder), rowCount, rowCount);
    folder->addChild(node);
    endInsertRows();
    return rowCount;
}

int Model::addFile(Node* item, AbstractFile* file) {
    return appendChild(item, file->node());
}

void Model::addFile(AbstractFile* file) {
    if(!file)
        return;
    uint32_t type = file->type();
    Node* node = file->node();
    if(App::filePlugins().contains(type)) {
        Node* itemFolder = folderNode(type, App::filePlugin(type)->folderName());
        int rowCount = addFile(itemFolder, file);
        App::filePlugin(type)->updateFileModel(file);
        emit select(createIndex(rowCount, 0, node));
    } else if(App::gCodePlugins().contains(type)) {
        type = G_CODE;
        Node* itemFolder = folderNode(type, tr("GCode"));
        int rowCount = addFile(itemFolder, file);
        emit select(createIndex(rowCount, 0, node));
    } else if(type == GC_DBG_FILE) {
        Node* itemFolder = folderNode(type, u"GCode Debug"_s);
        int rowCount = addFile(itemFolder, file);
        emit select(createIndex(rowCount, 0, node));
    } else if(type == Gi::Type::Debug) {
        Node* itemFolder = folderNode(type, u"Gi::Debug"_s);
        int rowCount = appendChild(itemFolder, node);
        emit select(createIndex(rowCount, 0, node));
    }
}

void Model::addShape(Shapes::AbstractShape* shape) {
    if(!shape)
        return;

    appendChild(shapeFolder(shape), shape);
    // emit select(createIndex(rowCount, 0, shape /*->node()*/));
}

Node* Model::shapeFolder(const Shapes::AbstractShape* shape) {
    static constexpr uint32_t type = "Shapes"_hash32;
    Node* root = folderNode(type, App::shapePlugins().begin()->second->folderName());
    if(!shape->group()) return root;
    for(int i{}; i < root->childCount(); ++i)
        if(auto* node = dynamic_cast<Shapes::GroupNode*>(root->child(i)); node && node->id() == shape->group())
            return node;
    auto* node = new Shapes::GroupNode{shape->group()};
    appendChild(root, node);
    return node;
}

void Model::placeShape(Shapes::AbstractShape* shape) {
    if(!shape || !shape->parent()) return;
    Node* from = shape->parent();
    Node* to = shapeFolder(shape);
    if(from == to) return;
    moveNode(shape, to);
    if(!from->childCount() && dynamic_cast<Shapes::GroupNode*>(from)) removeNode(from);
}

void Model::addItem(Gi::Item* item) {
    if(!item)
        return;

    static constexpr uint32_t type = "Gi::Item"_hash32;
    if(App::shapePlugins().empty()) return; // имя папки берём у плагина фигур
    auto si = App::shapePlugins().begin()->second;
    auto node = new ItemNode{item};
    int rowCount = appendChild(folderNode(type, si->folderName()), node);
    emit select(createIndex(rowCount, 0, node));
}

void Model::updateNode(Node* node) {
    if(!node) return;
    emit dataChanged(node->index(0), node->index(Column::Count - 1));
}

namespace {

// Подпапка с таким именем среди детей folder.
FolderNode* findSubFolder(Node* folder, const QString& name) {
    for(int i{}; i < folder->childCount(); ++i)
        if(auto* sub = dynamic_cast<FolderNode*>(folder->child(i)); sub && sub->folderName() == name)
            return sub;
    return nullptr;
}

} // namespace

void Model::moveNode(Node* node, Node* newParent) {
    if(!node || !newParent) return;
    Node* oldParent = node->parent();
    if(!oldParent || oldParent == newParent) return;
    const int from = node->row();
    const int to = newParent->childCount();
    if(!beginMoveRows(nodeIndex(oldParent), from, from, nodeIndex(newParent), to)) return;
    newParent->adoptChild(oldParent->takeChild(from));
    endMoveRows();
}

void Model::groupProgram(const QString& programName, const std::vector<Node*>& nodes) {
    auto it = fileFolders.find(static_cast<int>(G_CODE));
    if(it == fileFolders.end() || !it->second || nodes.empty()) return;
    Node* root = it->second;

    FolderNode* sub = findSubFolder(root, programName);

    if(nodes.size() > 1) {
        if(!sub) {
            sub = new FolderNode{programName};
            appendChild(root, sub);
        }
        for(Node* node: nodes)
            if(node && node->parent() != sub) moveNode(node, sub);
    } else {
        if(nodes.front() && nodes.front()->parent() != root) moveNode(nodes.front(), root);
        // Подпапка на один файл не нужна: инструментов стало меньше.
        if(sub && !sub->childCount()) removeNode(sub);
    }
}

void Model::removeNode(Node* node) {
    if(!node || !node->parent()) return;
    removeRows(node->row(), 1, node->parent()->index(0));
}

void Model::closeProject() {
    Node* item;
    for(int i{}; i < rootItem->childCount(); ++i) {
        item = rootItem->child(i);
        QModelIndex index = createIndex(i, 0, item);
        int rowCount = item->childCount();
        if(rowCount) {
            beginRemoveRows(index, 0, rowCount - 1);
            for(int j{}; j < rowCount; ++j)
                item->remove(0);
            endRemoveRows();
        }
    }
}

QModelIndex Model::index(int row, int column, const QModelIndex& parent) const {
    if(!hasIndex(row, column, parent))
        return QModelIndex();

    TreeItem* parentItem;

    parentItem = !parent.isValid() ? rootItem : static_cast<TreeItem*>(parent.internalPointer());

    TreeItem* childItem = parentItem->child(row);
    if(childItem)
        return createIndex(row, column, childItem);
    return QModelIndex();
    // Node* childItem = getItem(parent)->child(row);
    // if (childItem)
    // return createIndex(row, column, childItem);
    // return QModelIndex();
}

QModelIndex Model::parent(const QModelIndex& index) const {
    // if (!index.isValid())
    // return QModelIndex();
    // TreeItem* childItem = static_cast<TreeItem*>(index.internalPointer());
    // TreeItem* parentItem = childItem->parent();
    // if (parentItem == rootItem)
    // return QModelIndex();
    // return createIndex(parentItem->row(), 0, parentItem);

    if(!index.isValid())
        return QModelIndex();
    Node* parentItem = getItem(index)->parent();
    if(parentItem == rootItem)
        return QModelIndex();
    return createIndex(parentItem->row(), /*index.column()*/ 0, parentItem);
}

QVariant Model::data(const QModelIndex& index, int role) const {
    if(!index.isValid())
        return {};
    return getItem(index)->data(index, role);
}

bool Model::setData(const QModelIndex& index, const QVariant& value, int role) {
    if(!index.isValid()) return false;
    const bool ok = getItem(index)->setData(index, value, role);
    // Выделение -- состояние вида, а не проекта: не помечаем проект изменённым
    // и не перерисовываем строку (Select меняет только графику на сцене).
    if(ok && role != Select) {
        App::project().setChanged();
        emit dataChanged(index, index, {role});
        // Галочка папки -- общая для её строк (группа фигур).
        if(const QModelIndex folder = index.parent(); folder.isValid()) {
            const QModelIndex cell = folder.siblingAtColumn(index.column());
            emit dataChanged(cell, cell, {role});
        }
    }
    return ok;
}

QVariant Model::headerData(int section, Qt::Orientation orientation, int role) const {
    if((role == Qt::DisplayRole || role == Qt::ToolTipRole) && orientation == Qt::Horizontal) {
        static const QStringList names{tr("Name"), tr("Side"), tr("Type")};
        return names[section];
    }
    return {};
}

Qt::ItemFlags Model::flags(const QModelIndex& index) const {
    if(!index.isValid()) {
        qDebug() << index;
        return Qt::NoItemFlags;
    }
    return getItem(index)->flags(index);
}

bool Model::removeRows(int row, int count, const QModelIndex& index) {
    // Дети числятся только за нулевой колонкой (см. parent()). С индексом другой
    // колонки вид и выделение не нашли бы своих строк и остались с мёртвыми.
    const QModelIndex parent = index.siblingAtColumn(0);
    if(!parent.isValid() || count <= 0 || row < 0) return false;
    auto* item = static_cast<Node*>(parent.internalPointer());
    if(row + count > item->childCount()) return false;

    // Несколько фигур разом («удалить все фигуры») -- один шаг отмены.
    const bool shapes = count > 1 && r::any_of(v::iota(row, row + count), [item](int i) {
        const Node* node = item->child(i);
        return node->type_ == Type::AbstractShape || dynamic_cast<const Shapes::GroupNode*>(node);
    });
    if(shapes) App::undoStack().beginMacro(tr("Delete shapes"));
    for(int i = row; i < row + count; ++i)
        item->child(i)->beforeRemove();
    if(shapes) App::undoStack().endMacro();

    beginRemoveRows(parent, row, row + count - 1);
    while(count--)
        item->remove(row);
    endRemoveRows();
    resetInternalData();
    // Папка программы (УП на несколько инструментов) без УП не нужна, а меню,
    // чтобы убрать её руками, у неё нет. Папки типов лежат в корне и остаются.
    if(!item->childCount() && item->type_ == Type::Folder && item->parent() && item->parent() != rootItem)
        removeNode(item);
    return true;
}

int Model::columnCount(const QModelIndex& /*parent*/) const {
    return int(Column::Count);
}

int Model::rowCount(const QModelIndex& parent) const {
    TreeItem* parentItem;
    if(parent.column() > 0)
        return 0;

    parentItem = !parent.isValid() ? rootItem : static_cast<TreeItem*>(parent.internalPointer());

    return parentItem->childCount();
    // if (parent.column() > 0)
    // return 0;
    // return getItem(parent)->childCount();
}

Node* Model::getItem(const QModelIndex& index) const {
    if(index.isValid()) {
        auto* item = static_cast<Node*>(index.internalPointer());
        if(item) return item;
    }
    return rootItem;
}

} // namespace FileTree

#include "moc_ft_model.cpp"
