/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 13, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License:                                                                     *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include "ggcore_export.h"

#include "ft_model.h"

#include <QTreeView>

namespace FileTree {

class GGCORE_EXPORT View : public QTreeView {
    Q_OBJECT
    friend class ::MainWindow;

public:
    explicit View(QWidget* parent = nullptr);
    ~View() override;
    void hideOther();
    void closeFile();
    void closeFiles();

    void closeAllFiles(uint32_t type);

    void setModel(QAbstractItemModel* model) override;

signals:
    void saveGCodeFile(int32_t id);
    void saveGCodeFiles(); // NOTE unused
    void saveSelectedGCodeFiles();
    void editGCodeFile(int32_t id);

private:
    void updateTree();
    Model* model_;

    void onSelectionChanged(const QItemSelection& selected, const QItemSelection& deselected);
    int childCount_{};
    QModelIndex menuIndex_;
    void showExcellonDialog();
    QPersistentModelIndex pressed_; // ячейка, на которой нажата кнопка

protected:
    void contextMenuEvent(QContextMenuEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
};

} // namespace FileTree
