/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License:                                                                     *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "ft_node.h"

#include <QPointer>

namespace Dxf {

class Layer;
class File;

class Node : public FileTree::Node {
    friend class File;
    File* file;
    // Окна держат файл и его слои по указателю, поэтому закрываются раньше них.
    QPointer<QWidget> headerWindow_;
    QPointer<QWidget> layersWindow_;
    void closeWindows();

public:
    explicit Node(File* file);
    ~Node() override;

    // FileTree::Node interface
    bool setData(const QModelIndex& index, const QVariant& value, int role) override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    void menu(QMenu& menu, FileTree::View* tv) override;
    int32_t id() const override;
};

class NodeLayer : public FileTree::Node {
    friend class Dxf::Node;
    const QString name;
    Layer* const layer;

public:
    explicit NodeLayer(const QString& name, Layer* layer);
    ~NodeLayer() override = default;

    // FileTree::Node interface
    bool setData(const QModelIndex& index, const QVariant& value, int role) override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    void menu(QMenu& menu, FileTree::View* tv) override;
    int32_t id() const override;
    bool startsCollapsed() const override { return true; } // площадки 3D-вида
};

} // namespace Dxf
