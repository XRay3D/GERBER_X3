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

#include "abstract_fileplugin.h"
#include "layerrows.h"
#include "step_file.h"

#include <QTimer>

namespace Step {

class Node : public M3d::FileRow {
    friend class File;
    QTimer rebuild_; // флажки щёлкают подряд, а виды считать один раз

public:
    explicit Node(File* file);
    ~Node() override;

    File* file() const;
    // Привести строки к файлу: ветку тел и виды с площадками.
    void rebuildRows();

    // Отметка тела. Виды пересчитываются чуть погодя, rebuildNow() -- сразу.
    void wantBody(size_t body, bool on);
    bool rebuildNow();

    // M3d::FileRow interface
    std::vector<QString> layerNames() const override;
    std::optional<M3d::LayerState> layer(const QString& name) const override;
    void setLayerVisible(const QString& name, bool visible) override;
    void setLayerItemsType(const QString& name, int type) override;
    void setLayerColor(const QString& name, const QColor& color) override;
    void setLayerSide(const QString& name, Side side) override;
    void menu(QMenu& menu, FileTree::View* tv) override;
};

// Ветка «Тела» у сборки.
class BodiesNode : public FileTree::Node {
    Step::Node* const owner_;

public:
    explicit BodiesNode(Step::Node* owner);

    // FileTree::Node interface
    bool setData(const QModelIndex&, const QVariant&, int) override { return false; }
    Qt::ItemFlags flags(const QModelIndex& index) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    void menu(QMenu& menu, FileTree::View* tv) override;
    bool doubleClicked(FileTree::View* tv) override;
    int32_t id() const override { return owner_->id(); }
    bool startsCollapsed() const override { return true; }
};

class BodyNode : public FileTree::Node {
    Step::Node* const owner_;
    const size_t body_;

public:
    BodyNode(Step::Node* owner, size_t body);

    // FileTree::Node interface
    bool setData(const QModelIndex& index, const QVariant& value, int role) override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    void menu(QMenu& menu, FileTree::View* tv) override;
    int32_t id() const override { return owner_->id(); }
};

} // namespace Step
