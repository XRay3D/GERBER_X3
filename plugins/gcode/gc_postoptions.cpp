/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 29, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "gc_postoptions.h"

#include "doublespinbox.h"

#include <QApplication>
#include <QComboBox>
#include <QHeaderView>
#include <QLocale>
#include <QPlainTextEdit>
#include <QStyledItemDelegate>

namespace GCode {

namespace {

QString choiceText(const QString& value) {
    return value == u"off" ? QApplication::translate("GCodeSettings", "no", nullptr) : value;
}

} // namespace

// Узел -- группа либо параметр. Группы собираются из Option::path: соседние
// параметры с общим началом пути ложатся в одну.
class PostOptionsModel final : public QAbstractItemModel {
    struct Node {
        Node* parent{};
        std::vector<std::unique_ptr<Node>> children;
        QString title;  // у группы
        int option{-1}; // у параметра: место в options_

        int row() const {
            return parent ? int(r::find(parent->children, this, &std::unique_ptr<Node>::get) - parent->children.begin()) : 0;
        }
    };

    std::vector<Post::Option> options_;
    QVariantMap values_;
    Node root_;

    const Node* node(const QModelIndex& index) const {
        return index.isValid() ? static_cast<const Node*>(index.internalPointer()) : &root_;
    }

    QVariant value(const Post::Option& option) const { return values_.value(option.name, option.byDefault); }

public:
    using QAbstractItemModel::QAbstractItemModel;

    void setPost(const std::vector<Post::Option>& options, const QVariantMap& values) {
        beginResetModel();
        options_ = options;
        values_ = values;
        root_.children.clear();
        for(int i{}; i < int(options_.size()); ++i) {
            Node* at = &root_;
            for(const QString& title: options_[i].path) {
                // Только последняя: группа продолжается, пока её не перебил сосед.
                Node* last = at->children.empty() ? nullptr : at->children.back().get();
                if(!last || last->option >= 0 || last->title != title) {
                    at->children.push_back(std::make_unique<Node>(at, std::vector<std::unique_ptr<Node>>{}, title));
                    last = at->children.back().get();
                }
                at = last;
            }
            at->children.push_back(std::make_unique<Node>(at, std::vector<std::unique_ptr<Node>>{}, QString{}, i));
        }
        endResetModel();
    }

    QVariantMap values() const {
        QVariantMap values;
        for(const Post::Option& option: options_) values[option.name] = value(option);
        return values;
    }

    bool hasGroups() const {
        return r::any_of(options_, [](const Post::Option& option) { return !option.path.isEmpty(); });
    }

    const Post::Option* option(const QModelIndex& index) const {
        const Node* at = node(index);
        return at->option >= 0 ? &options_[at->option] : nullptr;
    }

    // QAbstractItemModel interface
    QModelIndex index(int row, int column, const QModelIndex& parent = {}) const override {
        const Node* at = node(parent);
        if(row < 0 || row >= int(at->children.size()) || column < 0 || column > PostOptionsView::Value) return {};
        return createIndex(row, column, at->children[row].get());
    }

    QModelIndex parent(const QModelIndex& child) const override {
        const Node* up = node(child)->parent;
        return !up || up == &root_ ? QModelIndex{} : createIndex(up->row(), 0, up);
    }

    int rowCount(const QModelIndex& parent = {}) const override {
        return parent.column() > 0 ? 0 : int(node(parent)->children.size());
    }

    int columnCount(const QModelIndex& = {}) const override { return PostOptionsView::Value + 1; }

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override {
        if(orientation != Qt::Horizontal || role != Qt::DisplayRole) return {};
        return section == PostOptionsView::Label ? QApplication::translate("GCodeSettings", "Option", nullptr)
                                                 : QApplication::translate("GCodeSettings", "Value", nullptr);
    }

    Qt::ItemFlags flags(const QModelIndex& index) const override {
        const Post::Option* option = this->option(index);
        if(!option || index.column() == PostOptionsView::Label) return Qt::ItemIsEnabled;
        return Qt::ItemIsEnabled | Qt::ItemIsSelectable
            | (option->type == Post::Option::Bool ? Qt::ItemIsUserCheckable : Qt::ItemIsEditable);
    }

    QVariant data(const QModelIndex& index, int role) const override {
        const Post::Option* option = this->option(index);
        if(!option)
            return role == Qt::DisplayRole && index.column() == PostOptionsView::Label ? node(index)->title : QVariant{};

        const QVariant value = this->value(*option);
        // Отошедшее от умолчания поста видно сразу.
        if(role == Qt::FontRole && value != option->byDefault) {
            QFont font;
            font.setBold(true);
            return font;
        }
        // Имя -- то, под которым значение приходит в пост и пишется в команде post.
        if(role == Qt::ToolTipRole)
            return option->tip.isEmpty() ? option->name : option->tip + u"\n"_s + option->name;
        if(index.column() == PostOptionsView::Label)
            return role == Qt::DisplayRole ? option->label : QVariant{};

        if(option->type == Post::Option::Bool)
            return role == Qt::CheckStateRole ? QVariant{value.toBool() ? Qt::Checked : Qt::Unchecked} : QVariant{};
        if(role == Qt::EditRole) return value;
        if(role != Qt::DisplayRole) return {};
        switch(option->type) {
        case Post::Option::Number: {
            // Столько знаков, сколько значащих: «2,5», а не «2,500».
            QString text = QLocale{}.toString(value.toDouble(), 'f', option->decimals);
            if(option->decimals > 0) {
                while(text.endsWith(u'0')) text.chop(1);
                if(!text.isEmpty() && !text.back().isDigit()) text.chop(1);
            }
            return text;
        }
        case Post::Option::Choice:
            return choiceText(value.toString());
        default:
            return value.toString().split(u'\n', Qt::SkipEmptyParts).join(u"  ⏎  "_s);
        }
    }

    bool setData(const QModelIndex& index, const QVariant& value, int role) override {
        const Post::Option* option = this->option(index);
        if(!option || index.column() != PostOptionsView::Value) return false;
        std::optional<QVariant> accepted;
        if(role == Qt::CheckStateRole && option->type == Post::Option::Bool)
            accepted = value.toInt() == Qt::Checked;
        else if(role == Qt::EditRole)
            accepted = option->accept(value);
        if(!accepted) return false;
        if(std::exchange(values_[option->name], *accepted) != *accepted)
            emit dataChanged(index.siblingAtColumn(PostOptionsView::Label), index);
        return true;
    }
};

namespace {

// Поле под вид значения: число в границах поста, выбор из его списка, строки УП.
class Delegate final : public QStyledItemDelegate {
    const PostOptionsModel* model_;

public:
    Delegate(const PostOptionsModel* model, QObject* parent)
        : QStyledItemDelegate{parent}
        , model_{model} { }

    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem&, const QModelIndex& index) const override {
        const Post::Option* option = model_->option(index);
        if(!option) return nullptr;
        switch(option->type) {
        case Post::Option::Number: {
            auto box = new DoubleSpinBox{parent};
            box->setDecimals(option->decimals);
            box->setRange(option->min, option->max);
            box->setSingleStep(option->step);
            return box;
        }
        case Post::Option::Choice: {
            auto box = new QComboBox{parent};
            for(const QString& item: option->values) box->addItem(choiceText(item), item);
            // Выбор в списке и есть ввод: отдельного подтверждения не ждёт.
            connect(box, &QComboBox::activated, this, [this, box] {
                auto self = const_cast<Delegate*>(this);
                emit self->commitData(box);
                emit self->closeEditor(box);
            });
            return box;
        }
        case Post::Option::Text: {
            auto edit = new QPlainTextEdit{parent};
            edit->setTabChangesFocus(true);
            edit->setLineWrapMode(QPlainTextEdit::NoWrap);
            edit->setFrameShape(QFrame::Box);
            return edit;
        }
        default:
            return nullptr;
        }
    }

    void setEditorData(QWidget* editor, const QModelIndex& index) const override {
        const QVariant value = index.data(Qt::EditRole);
        if(auto box = qobject_cast<QDoubleSpinBox*>(editor)) box->setValue(value.toDouble());
        if(auto box = qobject_cast<QComboBox*>(editor)) box->setCurrentIndex(std::max(0, box->findData(value)));
        if(auto edit = qobject_cast<QPlainTextEdit*>(editor)) edit->setPlainText(value.toString());
    }

    void setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const override {
        if(auto box = qobject_cast<QDoubleSpinBox*>(editor)) {
            box->interpretText();
            model->setData(index, box->value());
        }
        if(auto box = qobject_cast<QComboBox*>(editor)) model->setData(index, box->currentData());
        if(auto edit = qobject_cast<QPlainTextEdit*>(editor)) model->setData(index, edit->toPlainText().trimmed());
    }

    // Строкам УП одной строки таблицы мало: поле раскрывается на четыре, поверх
    // соседей снизу, а у нижнего края -- вверх.
    void updateEditorGeometry(QWidget* editor, const QStyleOptionViewItem& option, const QModelIndex&) const override {
        QRect rect = option.rect;
        if(qobject_cast<QPlainTextEdit*>(editor)) {
            rect.setHeight(editor->fontMetrics().lineSpacing() * 4 + 12);
            if(const int below = editor->parentWidget()->height() - rect.bottom() - 1; below < 0)
                rect.translate(0, std::max(below, -rect.top()));
        }
        editor->setGeometry(rect);
    }
};

} // namespace

PostOptionsView::PostOptionsView(QWidget* parent)
    : QTreeView{parent}
    , model_{new PostOptionsModel{this}} {
    setObjectName(u"postOptions"_s);
    setModel(model_);
    setItemDelegate(new Delegate{model_, this});
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setAlternatingRowColors(true);
    setUniformRowHeights(true);
    setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed | QAbstractItemView::AnyKeyPressed);
    header()->setStretchLastSection(true);
    header()->setSectionsMovable(false);

    connect(this, &QTreeView::expanded, this, &QWidget::updateGeometry);
    connect(this, &QTreeView::collapsed, this, &QWidget::updateGeometry);

    // Щелчок по строке -- уже правка: поле открывается сразу, список раскрыт, а
    // галочку ставит и щелчок по подписи.
    connect(this, &QTreeView::clicked, this, [this](const QModelIndex& index) {
        const Post::Option* option = model_->option(index);
        if(!option) return;
        const QModelIndex value = index.siblingAtColumn(Value);
        if(option->type == Post::Option::Bool) {
            if(index.column() == Label)
                model_->setData(value, value.data(Qt::CheckStateRole).toInt() == Qt::Checked ? Qt::Unchecked : Qt::Checked, Qt::CheckStateRole);
            return;
        }
        setCurrentIndex(value);
        edit(value);
        if(auto box = qobject_cast<QComboBox*>(indexWidget(value))) box->showPopup();
    });
}

void PostOptionsView::setPost(const std::vector<Post::Option>& options, const QVariantMap& values) {
    model_->setPost(options, values);
    // Без групп это просто таблица: отступ под стрелки ни к чему.
    setRootIsDecorated(model_->hasGroups());
    setItemsExpandable(model_->hasGroups());
    expandAll();
    // Заголовок группы -- на всю ширину, на любой глубине.
    auto span = [this](this auto&& self, const QModelIndex& parent) -> void {
        for(int row{}; row < model_->rowCount(parent); ++row)
            if(const QModelIndex index = model_->index(row, Label, parent); !model_->option(index)) {
                setFirstColumnSpanned(row, parent, true);
                self(index);
            }
    };
    span(QModelIndex{});
    resizeColumnToContents(Label);
    setColumnWidth(Label, columnWidth(Label) + 12);
    updateGeometry();
}

QVariantMap PostOptionsView::values() {
    if(QWidget* editor = indexWidget(currentIndex())) {
        commitData(editor);
        closeEditor(editor, QAbstractItemDelegate::NoHint);
    }
    return model_->values();
}

QSize PostOptionsView::sizeHint() const {
    int height = header()->sizeHint().height() + 2 * frameWidth();
    for(QModelIndex index = model_->index(0, Label); index.isValid(); index = indexBelow(index))
        height += rowHeight(index);
    // Значению -- не меньше, чем полю ввода.
    return {columnWidth(Label) + 180 + 2 * frameWidth(), height};
}

} // namespace GCode
