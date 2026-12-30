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
#include "step_node.h"

#include "step_sources.h"

#include "ft_model.h"
#include "ft_view.h"
#include "graphicsview.h"
#include "project.h"

#include <QMenu>
#include <QMessageBox>

namespace Step {

Node::Node(File* file)
    : FileRow{file} {
    rebuild_.setSingleShot(true);
    rebuild_.setInterval(500);
    QObject::connect(&rebuild_, &QTimer::timeout, &rebuild_, [this] { rebuildNow(); });
}

Node::~Node() {
    const QString name = file()->name();
    // Недосчитанные виды закрытого файла вернули бы его в проект.
    if(Sources::busy(name))
        if(auto* plugin = App::filePlugin(STEP)) plugin->requestCancel(name);
    Sources::forget(name);
    App::project().deleteFile(file()->id());
}

File* Node::file() const { return static_cast<File*>(FileRow::file()); }

std::vector<QString> Node::layerNames() const { return file()->layers() | v::keys | r::to<std::vector>(); }

std::optional<M3d::LayerState> Node::layer(const QString& name) const {
    const auto it = file()->layers().find(name);
    if(it == file()->layers().end()) return {};
    const Layer& layer = it->second;
    QString title;
    if(layer.sketch) title = std::isnan(layer.depth) ? StepObj::tr("Sketch above zero") : StepObj::tr("Sketch, depth %1 mm").arg(layer.depth, 0, 'f', 3);
    M3d::LayerState state{layer.parent, layer.depth, file()->isVisible() && layer.visible, int(layer.itemsType), layer.color(), title};
    if(layer.parent.isEmpty()) state.side = layer.side;
    return state;
}

void Node::setLayerVisible(const QString& name, bool visible) { file()->setLayerVisible(name, visible); }

void Node::setLayerItemsType(const QString& name, int type) { file()->setLayerItemsType(name, ItemsType(type)); }

void Node::setLayerColor(const QString& name, const QColor& color) { file()->setLayerColor(name, color); }

void Node::setLayerSide(const QString& name, Side side) { file()->setLayerSide(name, side); }

void Node::rebuildRows() {
    // Ветка тел остаётся прежней, пока их столько же: в ней щёлкают флажками, и
    // раскрытой она должна остаться.
    const auto& bodies = file()->bodies();
    const size_t wanted = bodies.size() > 1 ? bodies.size() : 0;
    auto* branch = childCount() ? dynamic_cast<BodiesNode*>(child(0)) : nullptr;
    const bool keep = branch && size_t(branch->childCount()) == wanted;

    std::vector<FileTree::Node*> rows = layerRows();
    if(wanted && !keep) {
        branch = new BodiesNode{this};
        for(size_t i{}; i < wanted; ++i) branch->addChild(new BodyNode{this, i});
        rows.insert(rows.begin(), branch);
    }
    replaceRows(keep, rows);
    rowsChanged();
}

void Node::wantBody(size_t body, bool on) {
    Sources::want(file()->name(), body, on);
    rebuild_.start();
    rowsChanged();
}

bool Node::rebuildNow() {
    rebuild_.stop();
    const QString name = file()->name();
    if(Sources::wanted(name) == file()->bodies() && !Sources::busy(name)) return true;
    if(!Sources::available(name)) {
        Sources::revert(name);
        rowsChanged();
        // В сценарии окно само становится ошибкой команды.
        QMessageBox::warning(App::grView().window(), file()->shortName(),
            StepObj::tr("The bodies of the model are read from its file, and it is not there:\n%1").arg(name));
        return false;
    }
    Sources::begin(name);
    App::filePlugin(STEP)->beginTask(name);
    emit App::project().reloadFile(name, int(STEP));
    return true;
}

void Node::menu(QMenu& menu, FileTree::View* tv) {
    menu.addAction(QIcon::fromTheme(u"hint"_s), StepObj::tr("&Hide other"), tv, &FileTree::View::hideOther);
    menu.addSeparator();
    menu.addAction(QIcon::fromTheme(u"color-management"_s), StepObj::tr("Colorize"), [this] { colorize(); });
    menu.addSeparator();
    menu.addAction(QIcon::fromTheme(u"document-close"_s), StepObj::tr("&Close"), tv, &FileTree::View::closeFile);
}

///////////////////////////////////

BodiesNode::BodiesNode(Step::Node* owner)
    : FileTree::Node{FileTree::SubFile}
    , owner_{owner} { }

Qt::ItemFlags BodiesNode::flags(const QModelIndex&) const { return Qt::ItemIsEnabled; }

QVariant BodiesNode::data(const QModelIndex& index, int role) const {
    if(role == FileTree::Id) return id();
    if(index.column() != FileTree::Column::NameColorVisible) return {};
    switch(role) {
    case Qt::DisplayRole: {
        const Bodies bodies = Sources::wanted(owner_->file()->name());
        return StepObj::tr("Bodies (%1 of %2)").arg(r::count_if(bodies, &Body::on)).arg(bodies.size());
    }
    case Qt::ToolTipRole   : return StepObj::tr("The views are built from the checked bodies.");
    case Qt::DecorationRole: return QIcon::fromTheme(u"object-group"_s);
    default                : return {};
    }
}

void BodiesNode::menu(QMenu& menu, FileTree::View*) {
    auto all = [this](bool on) {
        return [this, on] { r::for_each(v::iota(0, childCount()), [this, on](int body) { owner_->wantBody(size_t(body), on); }); };
    };
    menu.addAction(QIcon::fromTheme(u"edit-select-all"_s), StepObj::tr("Check all bodies"), all(true));
    menu.addAction(StepObj::tr("Uncheck all bodies"), all(false));
}

bool BodiesNode::doubleClicked(FileTree::View* tv) {
    // Обычное для строк «скрыть остальные» погасило бы здесь все виды.
    tv->setExpanded(index(), !tv->isExpanded(index()));
    return true;
}

BodyNode::BodyNode(Step::Node* owner, size_t body)
    : FileTree::Node{FileTree::SubFile}
    , owner_{owner}
    , body_{body} { }

bool BodyNode::setData(const QModelIndex& index, const QVariant& value, int role) {
    if(role != Qt::CheckStateRole || index.column() != FileTree::Column::NameColorVisible) return false;
    owner_->wantBody(body_, value.value<Qt::CheckState>() == Qt::Checked);
    return true;
}

Qt::ItemFlags BodyNode::flags(const QModelIndex& index) const {
    constexpr Qt::ItemFlags flags = Qt::ItemIsEnabled | Qt::ItemNeverHasChildren;
    return index.column() == FileTree::Column::NameColorVisible ? flags | Qt::ItemIsUserCheckable : flags;
}

QVariant BodyNode::data(const QModelIndex& index, int role) const {
    if(role == FileTree::Id) return id();
    if(index.column() != FileTree::Column::NameColorVisible) return {};
    switch(role) {
    case Qt::DisplayRole:
    case Qt::ToolTipRole: return displayNames(owner_->file()->bodies()).value(int(body_));
    case Qt::CheckStateRole: {
        const Bodies bodies = Sources::wanted(owner_->file()->name());
        return body_ < bodies.size() && bodies[body_].on ? Qt::Checked : Qt::Unchecked;
    }
    default: return {};
    }
}

void BodyNode::menu(QMenu& menu, FileTree::View* tv) {
    menu.addAction(QIcon::fromTheme(u"hint"_s), StepObj::tr("Only this body"), tv, &FileTree::View::hideOther);
}

} // namespace Step
