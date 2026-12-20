/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  March 25, 2023                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2023                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "ft_node.h"

#include <QPointer>

class ExcellonDialog;

namespace Excellon {

class File;
class FormatDialog;

class Node : public FileTree::Node {
    friend class File;
    File* file;
    QPointer<FormatDialog> formatDialog_;
    // Диалог держит файл по указателю, поэтому закрывается раньше него.
    void closeFormatDialog();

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

} // namespace Excellon
