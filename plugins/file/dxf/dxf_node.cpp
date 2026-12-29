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
    : FileTree::Node(FileTree::File)
    , file(file) {
}

Node::~Node() {
    closeWindows();
    App::project().deleteFile(file->id());
}

void Node::closeWindows() {
    delete headerWindow_;
    delete layersWindow_;
}

bool Node::setData(const QModelIndex& index, const QVariant& value, int role) {
    switch(role) {
    case Qt::CheckStateRole:
        file->setVisible(value.value<Qt::CheckState>() == Qt::Checked);
        file->layersChanged(); // площадки видов -- не прямые дети
        // У файла без непустых слоёв строк-детей нет вовсе (см. Plugin::
        // updateFileModel), и front()/back() смотрели бы в пустой вектор.
        // Соседняя ветка ItemsType такую проверку уже делает.
        if(childs.empty()) return true;
        emit App::fileModel().dataChanged(
            childs.front() -> index(index.column()),
            childs.back()->index(index.column()), {role});
        return true;
    case Qt::EditRole:
        switch(FileTree::Column(index.column())) {
        case FileTree::Column::Side:
            file->setSide(static_cast<Side>(value.toBool())); // emit App::fileModel().dataChanged(childs.front()->index(index.column()), childs.back()->index(index.column()), { role });
            return true;
        case FileTree::Column::ItemsType:
            file->setItemType(value.toInt());
            file->layersChanged();
            if(childs.empty()) return {};
            emit App::fileModel().dataChanged(
                childs.front() -> index(index.column()),
                childs.back()->index(index.column()), {role});
            return true;
        default: break;
        }
        break;
    case FileTree::Select:
        for(auto ig: file->itemGroups())
            ig->setZValue((value.toBool() ? +(file->id() + 1) : -(file->id() + 1)) * 1000);
        return true;
    }
    return {};
}

Qt::ItemFlags Node::flags(const QModelIndex& index) const {
    Qt::ItemFlags itemFlag = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
    switch(FileTree::Column(index.column())) {
    case FileTree::Column::NameColorVisible: return itemFlag | Qt::ItemIsUserCheckable;
    case FileTree::Column::Side            : return itemFlag | Qt::ItemIsEditable;
    case FileTree::Column::ItemsType       : return itemFlag | Qt::ItemIsEditable;
    default                                : return itemFlag;
    }
}

QVariant Node::data(const QModelIndex& index, int role) const {
    switch(FileTree::Column(index.column())) {
    case FileTree::Column::NameColorVisible:
        switch(role) {
        case Qt::DisplayRole   : return file->shortName();
        case Qt::ToolTipRole   : return {file->shortName() + u'\n' + file->name()};
        case Qt::CheckStateRole: return file->isVisible() ? Qt::Checked : Qt::Unchecked;
        case Qt::DecorationRole: return file->icon();
        }
        break;
    case FileTree::Column::Side:
        switch(role) {
        case Qt::DisplayRole:
        case Qt::ToolTipRole: return sideStr(file->side());
        case Qt::EditRole   : return static_cast<bool>(file->side());
        }
        break;
    case FileTree::Column::ItemsType:
        switch(role) {
        case Qt::DisplayRole: return file->displayedTypes().at(int(file->itemsType())).shortActName();
        case Qt::ToolTipRole: return file->displayedTypes().at(int(file->itemsType())).actToolTip;
        case Qt::EditRole   : return file->displayedTypes().at(int(file->itemsType())).id;
        }
        break;
    default: break;
    }
    switch(role) {
    case FileTree::Id: return id();
    default          : return {};
    }
    return {};
}

void Node::menu(QMenu& menu, FileTree::View* tv) {
    menu.addAction(QIcon::fromTheme(u"hint"_s), DxfObj::tr("&Hide other"), tv, &FileTree::View::hideOther);
    menu.addAction(QIcon(), DxfObj::tr("&Show source"), [tv, this] {
        auto dialog = new SourceDialog{id(), tv};
        dialog->exec();
        delete dialog;
    });
    menu.addSeparator();
    menu.addAction(QIcon::fromTheme(u"color-management"_s), DxfObj::tr("Colorize"), [this] {
        // Вместе с площадками 3D-видов, вложенными в строку вида.
        std::vector<Layer*> layers;
        for(int row{}; row < childCount(); ++row) {
            const auto* node = static_cast<NodeLayer*>(child(row));
            layers.push_back(node->layer);
            for(int floor{}; floor < node->childCount(); ++floor)
                layers.push_back(static_cast<NodeLayer*>(node->child(floor))->layer);
        }
        const auto count = layers.size();
        for(size_t i{}; i < count; ++i)
            layers[i]->setColor(QColor::fromHsv(count > 1 ? int(200.0 * i / (count - 1)) : 0, 255, 255));
    });

    menu.addSeparator();
    if(!layersWindow_)
        menu.addAction(QIcon::fromTheme(u"layer-visible-on"_s), DxfObj::tr("&Layers"), [tv, this] {
            layersWindow_ = new Dialog{file, tv};
            layersWindow_->show();
        });
    if(!headerWindow_)
        menu.addAction(QIcon::fromTheme(u"/*document-close*/"_s), DxfObj::tr("Header"), [tv, this] {
            headerWindow_ = new TreeWidget{file, tv};
            headerWindow_->show();
        });

    menu.addSeparator();
    menu.addAction(QIcon::fromTheme(u"document-close"_s), DxfObj::tr("&Close"), tv, &FileTree::View::closeFile);
}

int Node::id() const { return file->id(); }

///////////////////////////////////
///// \brief Node::NodeLayer
///// \param id
NodeLayer::NodeLayer(const QString& name, Layer* layer)
    : FileTree::Node(FileTree::SubFile)
    , name(name)
    , layer(layer) {
}

bool NodeLayer::setData(const QModelIndex& index, const QVariant& value, int role) {
    switch(FileTree::Column(index.column())) {
    case FileTree::Column::NameColorVisible:
        if(role == Qt::CheckStateRole) {
            const bool visible = value.value<Qt::CheckState>() == Qt::Checked;
            layer->file()->setLayerVisible(name, visible);
        }
        return true;
    case FileTree::Column::ItemsType:
        if(role == Qt::EditRole)
            layer->file()->setLayerItemsType(name, static_cast<ItemsType>(value.toInt()));
        return true;
    default: return false;
    }
}

Qt::ItemFlags NodeLayer::flags(const QModelIndex& index) const {
    Qt::ItemFlags itemFlag = Qt::ItemIsEnabled; //| Qt::ItemIsSelectable;
    if(childs.empty()) itemFlag |= Qt::ItemNeverHasChildren;
    switch(FileTree::Column(index.column())) {
    case FileTree::Column::NameColorVisible: return itemFlag | Qt::ItemIsUserCheckable;
    case FileTree::Column::ItemsType       : return itemFlag | Qt::ItemIsEditable;
    default                                : return itemFlag;
    }
}

QVariant NodeLayer::data(const QModelIndex& index, int role) const {
    switch(FileTree::Column(index.column())) {
    case FileTree::Column::NameColorVisible:
        switch(role) {
        case Qt::DisplayRole:
            if(!layer->parentName().isEmpty() && !std::isnan(layer->depth())) return DxfObj::tr("Depth: %1 mm").arg(layer->depth(), 0, 'f', 3);
            [[fallthrough]];
        case Qt::ToolTipRole   : return name;
        case Qt::CheckStateRole: return layer->isVisible() ? Qt::Checked : Qt::Unchecked;
        case Qt::DecorationRole: return decoration(layer->color());
        case FileTree::Id      : return id();
        default                : return {};
        }
    case FileTree::Column::ItemsType: {
        auto file(layer->file());
        int type(static_cast<int>(layer->itemsType()));
        switch(role) {
        case Qt::DisplayRole: return file->displayedTypes().at(type).shortActName();
        case Qt::ToolTipRole: return file->displayedTypes().at(type).actToolTip;
        case Qt::EditRole   : return file->displayedTypes().at(type).id;
        case FileTree::Id   : return file->id();
        default             : return {};
        }
    }
    default: return {};
    }
    return {};
}

void NodeLayer::menu(QMenu& menu, FileTree::View* tv) {
    menu.addAction(QIcon::fromTheme(u"color-management"_s), DxfObj::tr("Change color"), [tv, this] {
        QColorDialog cd{tv};
        cd.setCurrentColor(layer->color());
        if(cd.exec()) layer->setColor(cd.currentColor());
    });
}

int NodeLayer::id() const {
    return layer->file()->id();
}

} // namespace Dxf
