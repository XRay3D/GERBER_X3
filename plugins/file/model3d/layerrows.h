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
#pragma once

// Строки дерева у файла, который лежит слоями: сам файл, его слои и площадки
// под видом 3D-модели. Одни на модули DXF и STEP; что за слоем стоит, знает
// строка файла каждого из них.

#include "ft_node.h"
#include "plugintypes.h"

#include <QColor>
#include <optional>
#include <vector>

class AbstractFile;

namespace M3d {

struct LayerState {
    QString parent; // вид, которому принадлежит площадка
    double depth;   // NaN -- нет её
    bool visible;
    int itemsType; // номер в AbstractFile::displayedTypes()
    QColor color;
    QString title{}; // чем строка подписана, если не именем и не глубиной
    std::optional<Side> side{}; // пусто -- своей стороны нет, она у всего файла
};

// Сделать со слоем и с площадками под ним: вид и его площадки прячут,
// показывают и переключают вместе. parentOf -- чья площадка слой.
template <typename Layers>
void withFloors(Layers& layers, const QString& name, auto&& parentOf, auto&& change) {
    for(auto& [key, layer]: layers)
        if(key == name || parentOf(layer) == name) change(key, layer);
}

// Строка файла. Живёт дольше самого файла: перечитанный встаёт на место прежнего
// (AbstractFile::initFrom), а строка остаётся.
class FileRow : public FileTree::Node {
    AbstractFile* file_;

public:
    explicit FileRow(AbstractFile* file);

    // Слои, которые есть что показать, по имени.
    virtual std::vector<QString> layerNames() const = 0;
    // Пусто -- такого слоя у файла уже нет: его заменили, а строки ещё старые.
    virtual std::optional<LayerState> layer(const QString& name) const = 0;
    virtual void setLayerVisible(const QString& name, bool visible) = 0;
    virtual void setLayerItemsType(const QString& name, int type) = 0;
    virtual void setLayerColor(const QString& name, const QColor& color) = 0;
    virtual void setLayerSide(const QString& /*name*/, Side /*side*/) { }

    AbstractFile* file() const { return file_; }
    // Обновить строки на экране, вложенные в том числе.
    void rowsChanged();

    // FileTree::Node interface
    bool setData(const QModelIndex& index, const QVariant& value, int role) override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    int32_t id() const override;

protected:
    void setFile(AbstractFile* file) { file_ = file; }
    // Строки слоёв, под видами -- их площадки сверху вниз.
    std::vector<FileTree::Node*> layerRows();
    // Заменить строки, начиная с from-й.
    void replaceRows(int from, const std::vector<FileTree::Node*>& rows);
    // Слоям -- цвета по кругу оттенков, в порядке строк.
    void colorize();
};

// Строка слоя либо площадки.
class LayerRow : public FileTree::Node {
    FileRow* const owner_;
    const QString name_;

public:
    LayerRow(FileRow* owner, const QString& name);

    const QString& name() const { return name_; }

    // FileTree::Node interface
    bool setData(const QModelIndex& index, const QVariant& value, int role) override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    void menu(QMenu& menu, FileTree::View* tv) override;
    int32_t id() const override { return owner_->id(); }
    bool startsCollapsed() const override { return true; } // площадки
};

} // namespace M3d
