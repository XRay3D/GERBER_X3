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

#include "layerrows.h"

#include <QPointer>

namespace Dxf {

class File;

class Node : public M3d::FileRow {
    friend class File;
    // Окна держат файл и его слои по указателю, поэтому закрываются раньше них.
    QPointer<QWidget> headerWindow_;
    QPointer<QWidget> layersWindow_;
    void closeWindows();

public:
    explicit Node(File* file);
    ~Node() override;

    File* file() const;
    void rebuildRows() { replaceRows(0, layerRows()); }

    // M3d::FileRow interface
    std::vector<QString> layerNames() const override;
    std::optional<M3d::LayerState> layer(const QString& name) const override;
    void setLayerVisible(const QString& name, bool visible) override;
    void setLayerItemsType(const QString& name, int type) override;
    void setLayerColor(const QString& name, const QColor& color) override;
    void menu(QMenu& menu, FileTree::View* tv) override;
};

} // namespace Dxf
