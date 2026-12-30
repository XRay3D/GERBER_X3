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
#include "dxf_node.h"

#include "dxf_file.h"
#include "dxf_sourcedialog.h"
#include "project.h"
#include "tables/dxf_layer.h"
#include "tables/dxf_layermodel.h"

#include "ft_view.h"
#include "graphicsview.h"

#include <QColorDialog>
#include <QIcon>
#include <QMenu>
#include <QtWidgets>

namespace Dxf {

class Dialog : public QDialog {
    QVBoxLayout* verticalLayout;
    QPushButton* pushButtonColorize;
    QTableView* tableView;
    void setupUi(QDialog* dialog) {
        if(dialog->objectName().isEmpty())
            dialog->setObjectName(u"dialog"_s);
        verticalLayout = new QVBoxLayout{dialog};
        verticalLayout->setObjectName(u"verticalLayout"_s);
        verticalLayout->setContentsMargins(6, 6, 6, 6);

        pushButtonColorize = new QPushButton{dialog};
        pushButtonColorize->setObjectName(u"pushButtonColorize"_s);
        pushButtonColorize->setText(DxfObj::tr("Colorize"));
        pushButtonColorize->setIcon(QIcon::fromTheme(u"color-management"_s));
        verticalLayout->addWidget(pushButtonColorize);

        tableView = new QTableView{dialog};
        tableView->setObjectName(u"tableView"_s);
        verticalLayout->addWidget(tableView);

        QMetaObject::connectSlotsByName(dialog);
    }

public:
    Dialog(File* file, QWidget* parent = nullptr)
        : QDialog{parent} {
        setupUi(this);

        setWindowTitle(file->shortName());

        tableView->setModel(new LayerModel{file->layers(), tableView});
        tableView->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        tableView->horizontalHeader()->setSectionResizeMode(LayerModel::Type, QHeaderView::Stretch);
        tableView->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        tableView->setItemDelegateForColumn(LayerModel::Type, new ItemsTypeDelegate{tableView});

        QStringList names(keys(file->layers()));
        std::map<QString, QColor> colors;
        for(int row{}; row < names.size(); ++row) {
            if(file->layers().at(names[row])->isEmpty()) {
                // tableView->hideRow(row);
            } else {
                colors[names[row]];
            }
        }

        connect(tableView, &QTableView::doubleClicked, [names, file, this](const QModelIndex& index) {
            if(index.column() == 0) {
                QColorDialog cd{this};
                cd.setCurrentColor(file->layers().at(names[index.row()])->color());
                if(cd.exec())
                    tableView->model()->setData(index, cd.currentColor(), Qt::DecorationRole);
            }
        });

        connect(pushButtonColorize, &QPushButton::clicked, [colors, file, this] {
            const size_t count = colors.size();
            size_t ctr{};
            for(auto& [name, color]: colors) {
                const int k = static_cast<int>((count > 1) ? (200.0 / (count - 1)) * ctr++ : 0);
                file->layers().at(name)->setColor(QColor::fromHsv(k, 255, 255));
            }
            tableView->reset();
        });
        setGeometry({parent->mapToGlobal(QPoint()), parent->size()});
    }

    // QWidget interface
protected:
    void hideEvent(QHideEvent* event) override {
        event->accept();
        deleteLater();
    }
};

class TreeWidget : public QTreeWidget {
public:
    TreeWidget(File* file, QWidget* parent = nullptr)
        : QTreeWidget{nullptr} {
        setAlternatingRowColors(true);
        setAnimated(true);
        setUniformRowHeights(true);

        setWindowTitle(DxfObj::tr("Section HEADER"));
        setColumnCount(2);
        auto iPar = file->header().cbegin();
        QList<QTreeWidgetItem*> items;
        while(iPar != file->header().cend()) {
            items.append(new QTreeWidgetItem{static_cast<QTreeWidget*>(nullptr), QStringList(iPar->first)});
            {
                auto iVal = iPar->second.cbegin();
                while(iVal != iPar->second.cend()) {
                    items.last()->addChild(new QTreeWidgetItem{
                        static_cast<QTreeWidget*>(nullptr),
                        {QString::number(iVal->first), iVal->second.toString()}
                    });
                    ++iVal;
                }
            }
            ++iPar;
        }
        insertTopLevelItems(0, items);
        setWindowFlag(Qt::WindowStaysOnTopHint, true);
        expandAll();
        setGeometry({parent->mapToGlobal(QPoint()), parent->size()});

        setIconSize(QSize(24, 24));
    }
    // QWidget interface
protected:
    void hideEvent(QHideEvent* event) override {
        event->accept();
        deleteLater();
    }
};

Node::Node(File* file)
    : FileRow{file} { }

Node::~Node() {
    closeWindows();
    App::project().deleteFile(file()->id());
}

void Node::closeWindows() {
    delete headerWindow_;
    delete layersWindow_;
}

File* Node::file() const { return static_cast<File*>(FileRow::file()); }

std::vector<QString> Node::layerNames() const {
    return file()->layers()
        | v::filter([](const auto& layer) { return !layer.second->isEmpty(); })
        | v::keys | r::to<std::vector>();
}

std::optional<M3d::LayerState> Node::layer(const QString& name) const {
    const auto it = file()->layers().find(name);
    if(it == file()->layers().end()) return {};
    const Layer& layer = *it->second;
    return M3d::LayerState{layer.parentName(), layer.depth(), layer.isVisible(), int(layer.itemsType()), layer.color()};
}

void Node::setLayerVisible(const QString& name, bool visible) { file()->setLayerVisible(name, visible); }

void Node::setLayerItemsType(const QString& name, int type) { file()->setLayerItemsType(name, ItemsType(type)); }

void Node::setLayerColor(const QString& name, const QColor& color) {
    file()->layers().at(name)->setColor(color);
    App::project().setChanged();
}

void Node::menu(QMenu& menu, FileTree::View* tv) {
    menu.addAction(QIcon::fromTheme(u"hint"_s), DxfObj::tr("&Hide other"), tv, &FileTree::View::hideOther);
    menu.addAction(QIcon(), DxfObj::tr("&Show source"), [tv, this] {
        auto dialog = new SourceDialog{id(), tv};
        dialog->exec();
        delete dialog;
    });
    menu.addSeparator();
    menu.addAction(QIcon::fromTheme(u"color-management"_s), DxfObj::tr("Colorize"), [this] { colorize(); });

    menu.addSeparator();
    if(!layersWindow_)
        menu.addAction(QIcon::fromTheme(u"layer-visible-on"_s), DxfObj::tr("&Layers"), [tv, this] {
            layersWindow_ = new Dialog{file(), tv};
            layersWindow_->show();
        });
    if(!headerWindow_)
        menu.addAction(QIcon::fromTheme(u"/*document-close*/"_s), DxfObj::tr("Header"), [tv, this] {
            headerWindow_ = new TreeWidget{file(), tv};
            headerWindow_->show();
        });

    menu.addSeparator();
    menu.addAction(QIcon::fromTheme(u"document-close"_s), DxfObj::tr("&Close"), tv, &FileTree::View::closeFile);
}

} // namespace Dxf
