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
#include "gc_options.h"

#include "commandline.h"
#include "doublespinbox.h"

#include <QApplication>
#include <QComboBox>
#include <QHeaderView>
#include <QLocale>
#include <QPlainTextEdit>
#include <QSettings>

#include <algorithm>
#include <array>
#include <QStyledItemDelegate>

namespace GCode {

namespace {

QString textOr(const QJSValue& obj, const QString& key, const QString& def) {
    auto v = obj.property(key);
    return v.isString() ? v.toString() : def;
}

// Подпись -- строка либо по языкам: {en: "...", ru: "..."}. Первой идёт на
// языке программы, второй английская.
std::pair<QString, QString> localized(const QJSValue& text, const QString& language, const QString& fallback) {
    if(text.isString()) return {text.toString(), text.toString()};
    const QString english = textOr(text, u"en"_s, fallback);
    return {textOr(text, language, english), english};
}

void readOptions(const QJSValue& list, const QString& owner, const QString& language,
    const QStringList& path, const QStringList& pathEnglish, std::vector<Option>& options) {
    const int count = list.isArray() ? list.property(u"length"_s).toInt() : 0;
    for(int i{}; i < count; ++i) {
        const QJSValue obj = list.property(i);
        if(obj.hasProperty(u"group"_s)) {
            const auto [title, english] = localized(obj.property(u"group"_s), language, {});
            if(title.isEmpty())
                qWarning().noquote() << "GCode" << owner << "a group without a title, its options are shown outside";
            readOptions(obj.property(u"options"_s), owner, language,
                title.isEmpty() ? path : path + QStringList{title},
                title.isEmpty() ? pathEnglish : pathEnglish + QStringList{english}, options);
            continue;
        }
        Option option;
        option.name = textOr(obj, u"name"_s, {});
        option.path = path;
        option.pathEnglish = pathEnglish;
        const QString type = textOr(obj, u"type"_s, u"bool"_s);
        const QJSValue values = obj.property(u"values"_s);
        for(int k{}, n = values.isArray() ? values.property(u"length"_s).toInt() : 0; k < n; ++k)
            option.values << values.property(k).toString();

        std::tie(option.label, option.english) = localized(obj.property(u"label"_s), language, option.name);
        option.tip = localized(obj.property(u"tip"_s), language, {}).first;

        auto number = [&obj](const QString& name, double byDefault) {
            const auto v = obj.property(name);
            return v.isNumber() ? v.toNumber() : byDefault;
        };
        option.min = number(u"min"_s, 0.0);
        option.max = number(u"max"_s, 1000000.0);
        option.step = number(u"step"_s, 1.0);
        option.decimals = std::clamp(int(number(u"decimals"_s, 3.0)), 0, 9);

        static constexpr std::array names{u"bool"_sv, u"number"_sv, u"choice"_sv, u"text"_sv};
        const auto at = std::ranges::find(names, QStringView{type});
        option.type = Option::Type(at - names.begin());
        if(option.name.isEmpty() || at == names.end() || (option.type == Option::Choice && option.values.isEmpty())) {
            qWarning().noquote() << "GCode" << owner << "option" << (option.name.isEmpty() ? QString::number(i) : option.name)
                                 << "is described incorrectly and is skipped";
            continue;
        }
        // Значение у параметра одно, в какой бы группе он ни лежал.
        if(std::ranges::contains(options, option.name, &Option::name)) {
            qWarning().noquote() << "GCode" << owner << "option" << option.name << "is declared twice, the second one is skipped";
            continue;
        }
        const QJSValue initial = obj.property(u"default"_s);
        const QVariant fallback[]{false, option.min, option.values.value(0), QString{}};
        option.byDefault = option.accept(initial.toVariant()).value_or(fallback[option.type]);
        options.push_back(std::move(option));
    }
}

} // namespace

std::vector<Option> readOptions(const QJSValue& list, const QString& owner) {
    std::vector<Option> options;
    const QString language = QSettings{}.value(u"MainWindow/locale"_s, QLocale{}.name()).toString().left(2);
    readOptions(list, owner, language, {}, {}, options);
    return options;
}

QVariantMap optionValues(const std::vector<Option>& options, const QVariantMap& values) {
    QVariantMap out;
    for(const Option& option: options)
        out[option.name] = option.accept(values.value(option.name)).value_or(option.byDefault);
    return out;
}

QString kebab(const QString& name) {
    QString text;
    for(const QChar c: name)
        if(c.isUpper())
            text += u'-' + c.toLower();
        else
            text += c;
    return text;
}

QVariant optionValue(const Option& option, const QString& name, const QString& text) {
    QVariant value = text;
    if(option.type == Option::Bool) value = Cli::toBool(name, text);
    if(option.type == Option::Number) value = Cli::toNumber(name, text);
    if(option.type == Option::Choice) value = option.values[Cli::toChoice(name, text, option.values)];
    if(option.type == Option::Text) value = QString{text}.replace(u"\\n"_s, u"\n"_s);
    if(!option.accept(value))
        throw Cli::UsageError{u"%1: %2 is out of range %3 ... %4"_s.arg(name, text, Cli::number(option.min), Cli::number(option.max))};
    return value;
}

std::optional<QVariant> Option::accept(const QVariant& value) const {
    if(!value.isValid()) return {};
    switch(type) {
    case Bool:
        return value.toBool();
    case Number: {
        bool ok{};
        const double number = value.toDouble(&ok);
        if(!ok || !(number >= min && number <= max)) return {};
        return number;
    }
    case Choice:
        if(!values.contains(value.toString())) return {};
        return value.toString();
    case Text:
        return value.toString();
    }
    return {};
}

namespace {

QString choiceText(const QString& value) {
    return value == u"off" ? QApplication::translate("GCodeSettings", "no", nullptr) : value;
}

} // namespace

// Узел -- группа либо параметр. Группы собираются из Option::path: соседние
// параметры с общим началом пути ложатся в одну.
class OptionsModel final : public QAbstractItemModel {
    struct Node {
        Node* parent{};
        std::vector<std::unique_ptr<Node>> children;
        QString title;  // у группы
        int option{-1}; // у параметра: место в options_

        int row() const {
            return parent ? int(std::ranges::find(parent->children, this, &std::unique_ptr<Node>::get) - parent->children.begin()) : 0;
        }
    };

    std::vector<Option> options_;
    QVariantMap values_;
    Node root_;

    const Node* node(const QModelIndex& index) const {
        return index.isValid() ? static_cast<const Node*>(index.internalPointer()) : &root_;
    }

    QVariant value(const Option& option) const { return values_.value(option.name, option.byDefault); }

public:
    using QAbstractItemModel::QAbstractItemModel;

    void setOptions(const std::vector<Option>& options, const QVariantMap& values) {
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
        for(const Option& option: options_) values[option.name] = value(option);
        return values;
    }

    const std::vector<Option>& options() const { return options_; }

    bool setValue(const QString& name, const QVariant& value) {
        const auto option = std::ranges::find(options_, name, &Option::name);
        if(option == options_.end()) return false;
        const auto accepted = option->accept(value);
        if(!accepted) return false;
        beginResetModel();
        values_[name] = *accepted;
        endResetModel();
        return true;
    }

    bool hasGroups() const {
        return std::ranges::any_of(options_, [](const Option& option) { return !option.path.isEmpty(); });
    }

    const Option* option(const QModelIndex& index) const {
        const Node* at = node(index);
        return at->option >= 0 ? &options_[at->option] : nullptr;
    }

    // QAbstractItemModel interface
    QModelIndex index(int row, int column, const QModelIndex& parent = {}) const override {
        const Node* at = node(parent);
        if(row < 0 || row >= int(at->children.size()) || column < 0 || column > OptionsView::Value) return {};
        return createIndex(row, column, at->children[row].get());
    }

    QModelIndex parent(const QModelIndex& child) const override {
        const Node* up = node(child)->parent;
        return !up || up == &root_ ? QModelIndex{} : createIndex(up->row(), 0, up);
    }

    int rowCount(const QModelIndex& parent = {}) const override {
        return parent.column() > 0 ? 0 : int(node(parent)->children.size());
    }

    int columnCount(const QModelIndex& = {}) const override { return OptionsView::Value + 1; }

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override {
        if(orientation != Qt::Horizontal || role != Qt::DisplayRole) return {};
        return section == OptionsView::Label ? QApplication::translate("GCodeSettings", "Option", nullptr)
                                                 : QApplication::translate("GCodeSettings", "Value", nullptr);
    }

    Qt::ItemFlags flags(const QModelIndex& index) const override {
        const Option* option = this->option(index);
        if(!option || index.column() == OptionsView::Label) return Qt::ItemIsEnabled;
        return Qt::ItemIsEnabled | Qt::ItemIsSelectable
            | (option->type == Option::Bool ? Qt::ItemIsUserCheckable : Qt::ItemIsEditable);
    }

    QVariant data(const QModelIndex& index, int role) const override {
        const Option* option = this->option(index);
        if(!option)
            return role == Qt::DisplayRole && index.column() == OptionsView::Label ? node(index)->title : QVariant{};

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
        if(index.column() == OptionsView::Label)
            return role == Qt::DisplayRole ? option->label : QVariant{};

        if(option->type == Option::Bool)
            return role == Qt::CheckStateRole ? QVariant{value.toBool() ? Qt::Checked : Qt::Unchecked} : QVariant{};
        if(role == Qt::EditRole) return value;
        if(role != Qt::DisplayRole) return {};
        switch(option->type) {
        case Option::Number: {
            // Столько знаков, сколько значащих: «2,5», а не «2,500».
            QString text = QLocale{}.toString(value.toDouble(), 'f', option->decimals);
            if(option->decimals > 0) {
                while(text.endsWith(u'0')) text.chop(1);
                if(!text.isEmpty() && !text.back().isDigit()) text.chop(1);
            }
            return text;
        }
        case Option::Choice:
            return choiceText(value.toString());
        default:
            return value.toString().split(u'\n', Qt::SkipEmptyParts).join(u"  ⏎  "_s);
        }
    }

    bool setData(const QModelIndex& index, const QVariant& value, int role) override {
        const Option* option = this->option(index);
        if(!option || index.column() != OptionsView::Value) return false;
        std::optional<QVariant> accepted;
        if(role == Qt::CheckStateRole && option->type == Option::Bool)
            accepted = value.toInt() == Qt::Checked;
        else if(role == Qt::EditRole)
            accepted = option->accept(value);
        if(!accepted) return false;
        if(std::exchange(values_[option->name], *accepted) != *accepted)
            emit dataChanged(index.siblingAtColumn(OptionsView::Label), index);
        return true;
    }
};

namespace {

// Поле под вид значения: число в границах поста, выбор из его списка, строки УП.
class Delegate final : public QStyledItemDelegate {
    const OptionsModel* model_;

public:
    Delegate(const OptionsModel* model, QObject* parent)
        : QStyledItemDelegate{parent}
        , model_{model} { }

    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem&, const QModelIndex& index) const override {
        const Option* option = model_->option(index);
        if(!option) return nullptr;
        switch(option->type) {
        case Option::Number: {
            auto box = new DoubleSpinBox{parent};
            box->setDecimals(option->decimals);
            box->setRange(option->min, option->max);
            box->setSingleStep(option->step);
            return box;
        }
        case Option::Choice: {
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
        case Option::Text: {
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

OptionsView::OptionsView(QWidget* parent)
    : QTreeView{parent}
    , model_{new OptionsModel{this}} {
    setObjectName(u"options"_s);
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
        const Option* option = model_->option(index);
        if(!option) return;
        const QModelIndex value = index.siblingAtColumn(Value);
        if(option->type == Option::Bool) {
            if(index.column() == Label)
                model_->setData(value, value.data(Qt::CheckStateRole).toInt() == Qt::Checked ? Qt::Unchecked : Qt::Checked, Qt::CheckStateRole);
            return;
        }
        setCurrentIndex(value);
        edit(value);
        if(auto box = qobject_cast<QComboBox*>(indexWidget(value))) box->showPopup();
    });
}

void OptionsView::setOptions(const std::vector<Option>& options, const QVariantMap& values) {
    model_->setOptions(options, values);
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

const std::vector<Option>& OptionsView::options() const { return model_->options(); }

bool OptionsView::setValue(const QString& name, const QVariant& value) {
    if(!model_->setValue(name, value)) return false;
    expandAll(); // сброс модели сворачивает группы
    return true;
}

QVariantMap OptionsView::values() {
    if(QWidget* editor = indexWidget(currentIndex())) {
        commitData(editor);
        closeEditor(editor, QAbstractItemDelegate::NoHint);
    }
    return model_->values();
}

QSize OptionsView::sizeHint() const {
    int height = header()->sizeHint().height() + 2 * frameWidth();
    for(QModelIndex index = model_->index(0, Label); index.isValid(); index = indexBelow(index))
        height += rowHeight(index);
    // Значению -- не меньше, чем полю ввода.
    return {columnWidth(Label) + 180 + 2 * frameWidth(), height};
}

} // namespace GCode
