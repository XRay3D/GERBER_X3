/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2025                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "tool_model.h"
#include "app.h"
#include "tool_item.h"

#include <QApplication>
#include <QSaveFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeData>

ToolModel::ToolModel(QObject* parent)
    : QAbstractItemModel{parent}
    , rootItem(new ToolItem())
    , mimeType(u"application/ToolItem"_s) {
    loadTools();
    snapshot_ = toJson();
    toolsSnapshot_ = App::toolHolder().tools();
}

ToolModel::~ToolModel() {
    rootItem->setDeleteEnable(false);
    delete rootItem;
}

bool ToolModel::insertRows(int row, int count, const QModelIndex& parent) {
    ToolItem* parentItem = getItem(parent);
    if(count <= 0 || row < 0 || row > parentItem->childCount())
        return false;
    beginInsertRows(parent, row, row + count - 1);
    for(int i{}; i < count; ++i)
        parentItem->insertChild(row + i, new ToolItem());
    endInsertRows();
    return true;
}

bool ToolModel::removeRows(int row, int count, const QModelIndex& parent) {
    ToolItem* parentItem = getItem(parent);
    if(count <= 0 || row < 0 || row + count > parentItem->childCount())
        return false;
    beginRemoveRows(parent, row, row + count - 1);
    for(int i{}; i < count; ++i)
        parentItem->removeChild(row);
    endRemoveRows();
    return true;
}

bool ToolModel::moveRows(const QModelIndex& /*sourceParent*/, int /*sourceRow*/, int /*count*/, const QModelIndex& /*destinationParent*/, int /*destinationChild*/) {
    // Перенос идёт через drag&drop (mimeData/dropMimeData + removeRows).
    return false;
    // beginMoveRows(sourceParent, sourceRow, sourceRow + count - 1, destinationParent, destinationChild);
    // ToolItem* srcItem = static_cast<ToolItem*>(sourceParent.internalPointer());
    // ToolItem* dstItem = static_cast<ToolItem*>(destinationParent.internalPointer());
    // if (!srcItem)
    // srcItem = rootItem;
    // if (!dstItem)
    // dstItem = rootItem;
    // for (int r{}; r < count; ++r) {
    // dstItem->insertChild(destinationChild + r, srcItem->takeChild(sourceRow));
    // }
    // endMoveRows();
    // return true;
}

int ToolModel::columnCount(const QModelIndex& /*parent*/) const { return 3; }

int ToolModel::rowCount(const QModelIndex& parent) const {
    if(parent.column() > 0) return 0;

    auto parentItem = !parent.isValid()
        ? rootItem
        : static_cast<ToolItem*>(parent.internalPointer());

    return static_cast<int>(parentItem->childCount());
}

QModelIndex ToolModel::index(int row, int column, const QModelIndex& parent) const {
    if(!hasIndex(row, column, parent))
        return QModelIndex();

    ToolItem* parentItem;

    if(!parent.isValid())
        parentItem = rootItem;
    else
        parentItem = static_cast<ToolItem*>(parent.internalPointer());

    ToolItem* childItem = parentItem->child(row);
    if(childItem)
        return createIndex(row, column, childItem);
    else
        return QModelIndex();
}

QModelIndex ToolModel::parent(const QModelIndex& child) const {
    if(!child.isValid())
        return QModelIndex();
    ToolItem* parentItem = static_cast<ToolItem*>(child.internalPointer())->parent();
    if(parentItem == rootItem)
        return QModelIndex();
    return createIndex(parentItem->row(), 0, parentItem);
}

Qt::ItemFlags ToolModel::flags(const QModelIndex& index) const {
    if(!index.isValid())
        return rootItem->flags(index);
    return getItem(index)->flags(index);
}

bool ToolModel::setData(const QModelIndex& index, const QVariant& value, int role) {
    if(!getItem(index)->setData(index, value, role))
        return false;
    emit dataChanged(index, index, {role, Qt::DisplayRole});
    return true;
}

void ToolModel::itemChanged(ToolItem* item) {
    if(!item || item == rootItem)
        return;
    const int row = static_cast<int>(item->row());
    emit dataChanged(createIndex(row, 0, item), createIndex(row, columnCount({}) - 1, item));
}

bool ToolModel::owns(const ToolItem* item) const {
    std::vector<const ToolItem*> stack{rootItem};
    while(!stack.empty()) {
        const ToolItem* cur = stack.back();
        stack.pop_back();
        if(cur == item)
            return true;
        for(int i{}; i < cur->childCount(); ++i)
            stack.push_back(cur->child(i));
    }
    return false;
}

QVariant ToolModel::data(const QModelIndex& index, int role) const {
    if(!index.isValid())
        return {};
    return getItem(index)->data(index, role);
}

QVariant ToolModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if(role == Qt::DisplayRole && orientation == Qt::Horizontal)
        return tr("Name|Note|Id").split(u'|')[section];
    if(role == Qt::TextAlignmentRole && orientation == Qt::Horizontal)
        return Qt::AlignHCenter;
    return {};
}

QStringList ToolModel::mimeTypes() const {
    QStringList types;
    types << mimeType;
    return types;
}

QMimeData* ToolModel::mimeData(const QModelIndexList& indexes) const {
    QMimeData* mimeData = new QMimeData();
    QByteArray encodedData;
    int noCopy = -1;
    for(const QModelIndex& index: indexes) {
        if(noCopy != index.row()) {
            noCopy = index.row();
            if(index.isValid()) {
                encodedData.push_back(QString().setNum((quint64)index.internalPointer()).toUtf8());
                encodedData.push_back(u'|');
            }
        }
    }
    mimeData->setData(mimeType, encodedData);
    return mimeData;
}

bool ToolModel::dropMimeData(const QMimeData* data, Qt::DropAction action, int row, int column, const QModelIndex& parent) {
    if(action == Qt::IgnoreAction)
        return true;

    if(!data->hasFormat(mimeType))
        return false;

    if(column > 0)
        return false;

    ToolItem* parentItem = getItem(parent);
    // row == -1 при броске на сам элемент -- дописать в конец его детей.
    int beginRow = row != -1 ? row : rowCount(parent);

    const QString encodedData = QString::fromUtf8(data->data(mimeType));
    for(const QString& item: encodedData.split(u'|', Qt::SkipEmptyParts)) {
        // В MIME лежит адрес элемента. Принимаем только свои живые элементы:
        // данные с тем же типом могут прийти и из другого процесса.
        auto* copyItem = reinterpret_cast<const ToolItem*>(item.toULongLong());
        if(!copyItem || copyItem == rootItem || !owns(copyItem))
            continue;
        // Бросок в самого себя или в своего потомка: после removeRows
        // источника исчезла бы и копия.
        bool intoSelf = false;
        for(const ToolItem* p = parentItem; p && !intoSelf; p = p->parent())
            intoSelf = p == copyItem;
        if(intoSelf)
            continue;
        const int at = std::clamp(beginRow, 0, static_cast<int>(parentItem->childCount()));
        beginInsertRows(parent, at, at);
        parentItem->insertChild(at, new ToolItem{*copyItem});
        endInsertRows();
        beginRow = at + 1;
    }
    return true;
}

Qt::DropActions ToolModel::supportedDragActions() const { return Qt::MoveAction | Qt::TargetMoveAction; }

Qt::DropActions ToolModel::supportedDropActions() const { return Qt::MoveAction | Qt::TargetMoveAction; }

void ToolModel::save() {
    const QJsonObject jsonObject = toJson();
    snapshot_ = jsonObject;
    toolsSnapshot_ = App::toolHolder().tools();
    if(!saveAllowed_)
        return;

    // QSaveFile: при сбое записи старый файл остаётся целым.
    QSaveFile file{ToolHolder::filePath()};
    if(!file.open(QIODevice::WriteOnly)
        || file.write(QJsonDocument{jsonObject}.toJson()) < 0
        || !file.commit())
        qWarning().noquote() << tr("Cannot save tool database %1: %2").arg(file.fileName(), file.errorString());
}

void ToolModel::revert() { App::toolHolder().setTools(toolsSnapshot_); }

QJsonObject ToolModel::toJson() const {
    QJsonObject jsonObject;
    App::toolHolder().writeTools(jsonObject);

    ToolItem* item;
    QList<ToolItem*> stack;
    QList<int> row;

    QJsonArray treeArray;

    stack.push_back(rootItem);
    row.push_back(0);

    while(stack.size()) {
        if(stack.last()->childCount() && row.last()) {
            stack.pop_back();
            row.pop_back();
            if(!stack.size())
                break;
            ++row.last();
        } else if(stack.last() == rootItem && stack.last()->childCount() == 0) {
            break;
        }
        while(stack.last()->childCount() > row.last()) {
            item = stack.last()->child(row.last());
            QJsonObject treeNode;
            if(item->isTool()) {
                treeNode[u"id"_s] = +item->toolId();
            } else {
                treeNode[u"name"_s] = item->name();
                treeNode[u"note"_s] = item->note();
            }
            treeNode[u"tool"_s] = item->isTool();
            treeNode[u"tab"_s] = row.size() - 1;
            treeArray.push_back(treeNode);
            if(item->childCount()) {
                stack.push_back(item);
                row.push_back(0);
                break;
            }
            ++row.last();
        }
    }
    jsonObject[u"tree"_s] = QJsonValue{treeArray};
    return jsonObject;
}

void ToolModel::loadTools() {
    const auto [json, writable] = ToolHolder::loadFile();
    saveAllowed_ = writable;

    App::toolHolder().readTools(json);

    QList<ToolItem*> parentsStack;
    QList<int> nestingStack;
    parentsStack << rootItem;
    nestingStack << 0;

    const QJsonArray treeArray = json[u"tree"_s].toArray();
    for(int treelIndex{}; treelIndex < treeArray.size(); ++treelIndex) {

        QJsonObject json = treeArray[treelIndex].toObject();
        const int nesting = std::max(json[u"tab"_s].toInt(), 0);

        if(nesting > nestingStack.last()) {
            // The last child of the current parent is now the new parent unless the current parent has no children.
            if(parentsStack.last()->childCount() > 0) {
                parentsStack.push_back(parentsStack.last()->child(parentsStack.last()->childCount() - 1));
                nestingStack.push_back(nesting);
            }
        } else {
            while(nesting < nestingStack.last() && parentsStack.count() > 1) {
                parentsStack.pop_back();
                nestingStack.pop_back();
            }
        }

        // Append a new item to the current parent's list of children.
        ToolItem* parent = parentsStack.last();
        ToolItem* item;
        if(json[u"tool"_s].toBool()) {
            const Tool::ID id{json[u"id"_s].toInt()};
            if(!App::toolHolder().find(id)) {
                qWarning().noquote() << tr("Tool database: tree refers to missing tool id %1, skipped").arg(+id);
                continue;
            }
            item = new ToolItem{id};
        } else {
            item = new ToolItem{};
            item->setName(json[u"name"_s].toString());
            item->setNote(json[u"note"_s].toString());
        }
        parent->insertChild(parent->childCount(), item);
    }
}

#include "moc_tool_model.cpp"
