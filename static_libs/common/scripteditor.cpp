/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.0.1                                                           *
 * Date      :  December 30, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "scripteditor.h"

#include "codeeditor.h"
#include "help.h"
#include "paths.h"
#include "scriptapi.h"
#include "settings.h"
#include "syntaxhighlighter.h"

#include <QAbstractItemView>
#include <QtWidgets>
#include <ranges>

using namespace Qt::Literals;
namespace r = std::ranges;

namespace {

const QString settingsGroup = u"ScriptEditor"_s;

QByteArray readFile(const QString& path) {
    QFile file{path};
    return file.open(QFile::ReadOnly) ? file.readAll() : QByteArray{};
}

// Тип -- для человека: массив из неизвестного и функция без результата молчат.
QString shownType(const QString& type) {
    return type == u"any" || type == u"void" || type == u"keyword" || type.startsWith(u'{') ? QString{} : type;
}

QString described(const ScriptApi::Member& member, int argument = -1) {
    QString signature = member.signature.toHtmlEscaped();
    // Набираемый параметр -- жирным.
    if(const qsizetype open = signature.indexOf(u'('); argument >= 0 && open > 0) {
        const qsizetype close = signature.lastIndexOf(u')');
        QStringList parameters = signature.sliced(open + 1, close - open - 1).split(u", "_s);
        if(argument < parameters.size()) parameters[argument] = u"<b>"_s + parameters[argument] + u"</b>"_s;
        signature = signature.first(open + 1) + parameters.join(u", "_s) + signature.sliced(close);
    }
    if(const QString type = shownType(member.type); !type.isEmpty()) signature += u" → "_s + type.toHtmlEscaped();
    return u"<div style='white-space:pre-wrap'>%1</div>"_s.arg(signature) + (member.text.isEmpty() ? QString{} : u"<div>%1</div>"_s.arg(member.text.toHtmlEscaped()));
}

////////////////////////////////////////////////////////////////////////////////
// Список подсказок

class Names final : public QAbstractListModel {
public:
    using QAbstractListModel::QAbstractListModel;

    QList<ScriptApi::Member> items;

    void reset(QList<ScriptApi::Member> list) {
        beginResetModel();
        items = std::move(list);
        endResetModel();
    }
    int rowCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : int(items.size()); }
    QVariant data(const QModelIndex& index, int role) const override {
        if(role == Qt::DisplayRole || role == Qt::EditRole) return items[index.row()].name;
        if(role == Qt::UserRole) return shownType(items[index.row()].type);
        return {};
    }
};

// Справа от имени, бледно, -- его тип.
class NameDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        return QStyledItemDelegate::sizeHint(option, index) + QSize{option.fontMetrics.horizontalAdvance(type(index)) + 24, 2};
    }
    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        QStyledItemDelegate::paint(painter, option, index);
        painter->save();
        QColor color = option.palette.color(option.state & QStyle::State_Selected ? QPalette::HighlightedText : QPalette::Text);
        color.setAlpha(140);
        painter->setPen(color);
        painter->drawText(option.rect.adjusted(0, 0, -6, 0), Qt::AlignRight | Qt::AlignVCenter, type(index));
        painter->restore();
    }

private:
    static QString type(const QModelIndex& index) { return index.data(Qt::UserRole).toString(); }
};

// Пояснение поверх текста; ввода не берёт.
class Note final : public QLabel {
public:
    explicit Note(QWidget* parent)
        : QLabel{parent, Qt::ToolTip | Qt::WindowDoesNotAcceptFocus} {
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setTextFormat(Qt::RichText);
        setWordWrap(true);
        setMargin(6);
        setFrameShape(QFrame::Box);
        setPalette(QToolTip::palette());
        setAutoFillBackground(true);
    }
    // Не выходит за экран; above -- низ пояснения над точкой.
    void showAt(QPoint point, const QString& text, bool above) {
        setText(text);
        setFixedWidth(std::min(520, QFontMetrics{font()}.horizontalAdvance(QTextDocumentFragment::fromHtml(text).toPlainText()) + 24));
        adjustSize();
        if(above) point.ry() -= height();
        if(const QScreen* at = QGuiApplication::screenAt(point) ?: screen()) {
            const QRect area = at->availableGeometry();
            point.setX(std::clamp(point.x(), area.left(), std::max(area.left(), area.right() - width())));
            point.setY(std::clamp(point.y(), area.top(), std::max(area.top(), area.bottom() - height())));
        }
        move(point);
        show();
    }
};

// Текст скрипта с подсказками.
class ScriptEdit final : public CodeEditor {
public:
    explicit ScriptEdit(QWidget* parent)
        : CodeEditor{parent}
        , hint_{new Note{this}}
        , note_{new Note{this}} {
        setProgramming(true);
        setLineComment(u"//"_s);
        names_ = new Names{this};
        completer_ = new QCompleter{names_, this};
        completer_->setWidget(this);
        completer_->setCompletionMode(QCompleter::UnfilteredPopupCompletion); // отбираем сами
        completer_->popup()->setItemDelegate(new NameDelegate{this});
        completer_->popup()->setObjectName(u"scriptNames"_s);
        completer_->setMaxVisibleItems(12);
        connect(completer_, qOverload<const QModelIndex&>(&QCompleter::activated), this, [this](const QModelIndex& index) { insert(names_->items.value(index.row())); });
        connect(completer_, qOverload<const QModelIndex&>(&QCompleter::highlighted), this, [this](const QModelIndex& index) { describe(index.row()); });
        completer_->popup()->installEventFilter(this);
        connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this] {
            if(hint_->isVisible()) showHint();
        });
        connect(verticalScrollBar(), &QScrollBar::valueChanged, hint_, &QWidget::hide);
    }

    void setKind(const ScriptApi::Kind* kind, const QString& common) {
        kind_ = kind;
        common_ = common;
        closeHints();
    }
    void closeHints() {
        completer_->popup()->hide();
        hint_->hide();
        note_->hide();
    }

protected:
    void keyPressEvent(QKeyEvent* event) override {
        const int key = event->key();
        if(completer_->popup()->isVisible()) {
            // Это разберёт сам список.
            if(key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Tab || key == Qt::Key_Escape) return event->ignore();
        }
        if(key == Qt::Key_Escape && hint_->isVisible()) return hint_->hide();
        if(event->modifiers() == Qt::ControlModifier && key == Qt::Key_Space) {
            showNames(true);
            return showHint();
        }
        if(event->modifiers() == (Qt::ControlModifier | Qt::ShiftModifier) && key == Qt::Key_Space) return showHint();
        CodeEditor::keyPressEvent(event);
        if(isReadOnly()) return;
        const QString typed = event->text();
        const QChar c = typed.isEmpty() ? QChar{} : typed[0];
        const bool plain = !(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) || (event->modifiers() & Qt::KeypadModifier);
        if(c == u'(' || c == u',') showHint();
        else if(c == u')' || c == u'\r') hint_->hide();
        if(plain && (c.isLetterOrNumber() || c == u'_' || c == u'$' || c == u'.' || (key == Qt::Key_Backspace && completer_->popup()->isVisible()))) showNames(false);
        else if(!typed.isEmpty() || completer_->popup()->isVisible()) completer_->popup()->hide();
    }
    void focusOutEvent(QFocusEvent* event) override {
        if(event->reason() != Qt::PopupFocusReason) hint_->hide();
        CodeEditor::focusOutEvent(event);
    }
    bool eventFilter(QObject* object, QEvent* event) override {
        if(object == completer_->popup() && event->type() == QEvent::Hide) note_->hide();
        return CodeEditor::eventFilter(object, event);
    }
    // Что под мышью; ошибку показывает CodeEditor.
    bool event(QEvent* event) override {
        if(event->type() != QEvent::ToolTip || !kind_) return CodeEditor::event(event);
        CodeEditor::event(event);
        if(QToolTip::isVisible()) return true;
        const auto* help = static_cast<QHelpEvent*>(event);
        const QTextCursor cursor = cursorForPosition(viewport()->mapFrom(this, help->pos()));
        if(const auto member = script().at(cursor.position())) QToolTip::showText(help->globalPos(), described(*member), this);
        return true;
    }

private:
    ScriptApi::Script script() const { return {*kind_, toPlainText(), common_}; }

    QPoint cursorPoint(bool below) const {
        const QRect at = cursorRect();
        return viewport()->mapToGlobal(below ? at.bottomLeft() : at.topLeft());
    }

    void showNames(bool asked) {
        if(!kind_) return;
        const int position = textCursor().position();
        auto [start, member, key, items] = script().complete(position);
        const QString typed = toPlainText().sliced(start, position - start);
        // Само -- после точки и со второй буквы имени.
        if(!asked && !member && typed.size() < 2) return completer_->popup()->hide();
        QList<ScriptApi::Member> fits;
        for(const auto& item: items)
            if(item.name.startsWith(typed, Qt::CaseInsensitive)) fits << item;
        for(const auto& item: items)
            if(!typed.isEmpty() && !item.name.startsWith(typed, Qt::CaseInsensitive) && item.name.contains(typed, Qt::CaseInsensitive)) fits << item;
        // Набрано целиком -- Enter должен перевести строку, а не вписать то же самое.
        if(fits.isEmpty() || (!asked && fits.size() == 1 && fits.first().name == typed)) return completer_->popup()->hide();
        start_ = start;
        key_ = key;
        names_->reset(std::move(fits));
        auto* popup = completer_->popup();
        QRect at = cursorRect();
        at.setLeft(at.left() - fontMetrics().horizontalAdvance(typed) + viewport()->x());
        at.translate(0, viewport()->y());
        at.setWidth(std::clamp(popup->sizeHintForColumn(0) + popup->verticalScrollBar()->sizeHint().width() + 8, 160, 480));
        completer_->complete(at);
        popup->setCurrentIndex(completer_->completionModel()->index(0, 0));
        describe(0);
    }

    void describe(int row) {
        const auto member = names_->items.value(row);
        const auto* popup = completer_->popup();
        if(!popup->isVisible() || (member.text.isEmpty() && !member.function)) return note_->hide();
        note_->showAt(popup->mapToGlobal(QPoint{popup->width() + 2, 0}), described(member), false);
    }

    void insert(const ScriptApi::Member& member) {
        if(member.name.isEmpty()) return;
        QTextCursor cursor = textCursor();
        const int end = cursor.position();
        const QChar next = document()->characterAt(end);
        cursor.beginEditBlock();
        cursor.setPosition(start_);
        cursor.setPosition(end, QTextCursor::KeepAnchor);
        const bool call = member.function && !key_ && next != u'(';
        const bool empty = member.signature.endsWith(u"()");
        cursor.insertText(member.name + (key_ && next != u':' ? u": "_s : call ? u"()"_s : QString{}));
        if(call && !empty) cursor.movePosition(QTextCursor::Left);
        cursor.endEditBlock();
        setTextCursor(cursor);
        if(call && !empty) showHint();
    }

    void showHint() {
        const auto hint = kind_ ? script().hint(textCursor().position()) : std::nullopt;
        if(!hint) return hint_->hide();
        hint_->showAt(cursorPoint(false) - QPoint{0, 4}, described(hint->function, hint->argument), true);
    }

    const ScriptApi::Kind* kind_{};
    QString common_;
    QCompleter* completer_;
    Names* names_;
    Note* hint_; // подпись функции, над строкой
    Note* note_; // пояснение к строке списка
    int start_{};
    bool key_{};
};

QPointer<ScriptEditor>& instance() {
    static QPointer<ScriptEditor> window;
    return window;
}

constexpr int PathRole = Qt::UserRole;

} // namespace

////////////////////////////////////////////////////////////////////////////////

ScriptEditor* ScriptEditor::open(const QString& path) {
    // Класса главного окна здесь не видно, а окно такого вида в программе одно.
    QWidget* main{};
    for(QWidget* widget: QApplication::topLevelWidgets())
        if(qobject_cast<QMainWindow*>(widget)) main = widget;
    QWidget* modal = QApplication::activeModalWidget();
    auto& window = instance();
    if(!window) window = new ScriptEditor{main};
    QWidget* owner = modal && !window->isAncestorOf(modal) ? modal : main;
    if(window->parentWidget() != owner) {
        const bool visible = window->isVisible();
        const QByteArray geometry = visible ? window->saveGeometry() : QByteArray{};
        window->setParent(owner, Qt::Window);
        if(visible) window->restoreGeometry(geometry);
        if(auto* dialog = qobject_cast<QDialog*>(owner))
            connect(dialog, &QDialog::finished, window, [main] { // до удаления окна вместе с дочерними
                auto& window = instance();
                const bool visible = window->isVisible();
                const QByteArray geometry = window->saveGeometry();
                window->setParent(main, Qt::Window);
                window->restoreGeometry(geometry);
                if(visible) window->show();
            });
    }
    window->show();
    window->raise();
    window->activateWindow();
    window->showScript(path);
    return window;
}

bool ScriptEditor::canClose() {
    auto& window = instance();
    return !window || window->close();
}

ScriptEditor::ScriptEditor(QWidget* parent)
    : QWidget{parent, Qt::Window} {
    setObjectName(u"ScriptEditor"_s);
    setWindowTitle(tr("Script Editor"));
    setWindowIcon(QIcon::fromTheme(u"text-x-script"_s));
    Help::setTopic(this, u"help:gcode/editor.md"_s);

    auto* tools = new QToolBar{this};
    tools->setIconSize({24, 24});
    auto action = [this, tools](const QString& icon, const QString& text, const QKeySequence& key, auto&& slot) {
        auto* action = tools->addAction(QIcon::fromTheme(icon), text);
        if(!key.isEmpty()) {
            action->setShortcut(key);
            action->setToolTip(text + u" ("_s + key.toString(QKeySequence::NativeText) + u')');
        }
        connect(action, &QAction::triggered, this, slot);
        return action;
    };
    action(u"list-add"_s, tr("New Script"), QKeySequence::New, [this] { createScript(); });
    actSave_ = action(u"document-save"_s, tr("Save"), QKeySequence::Save, [this] { save(current_); });
    actRestore_ = action(u"edit-undo"_s, tr("Restore the Original"), {}, [this] { restoreScript(); });
    actDelete_ = action(u"edit-delete"_s, tr("Delete"), {}, [this] { deleteScript(); });
    tools->addSeparator();
    action(u"edit-find"_s, tr("Find and Replace"), QKeySequence::Find, [this] { edit_->showFind(!edit_->isReadOnly()); });
    tools->addSeparator();
    action(u"folder"_s, tr("Open the Folder"), {}, [this] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(current_.isEmpty() ? Paths::scripts() : QFileInfo{current_}.path()));
    });
    action(u"help-contents"_s, tr("Help on These Scripts"), {}, [this] {
        const auto* open = buffer(current_);
        Help::show(open ? open->kind->topic : u"help:gcode/editor.md"_s, window());
    });

    tree_ = new QTreeWidget{this};
    tree_->setObjectName(u"scripts"_s);
    tree_->setHeaderLabels({tr("Script"), tr("State")});
    tree_->header()->setStretchLastSection(false);
    tree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    connect(tree_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* item) {
        if(const QString path = item ? item->data(0, PathRole).toString() : QString{}; !path.isEmpty() && path != current_) showScript(path);
    });

    auto* pane = new QWidget{this};
    edit_ = new ScriptEdit{pane};
    edit_->setObjectName(u"scriptText"_s);
    lblPath_ = new QLabel{pane};
    lblPath_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    lblProblem_ = new QLabel{pane};
    lblProblem_->setObjectName(u"lblScriptProblem"_s);
    lblProblem_->setWordWrap(true);
    lblProblem_->setTextFormat(Qt::RichText);
    connect(lblProblem_, &QLabel::linkActivated, this, [this](const QString& line) {
        edit_->goTo(line.toInt());
        edit_->setFocus();
    });
    auto* paneLayout = new QVBoxLayout{pane};
    paneLayout->setContentsMargins({});
    paneLayout->setSpacing(4);
    paneLayout->addWidget(lblPath_);
    paneLayout->addWidget(edit_, 1);
    paneLayout->addWidget(lblProblem_);

    splitter_ = new QSplitter{Qt::Horizontal, this};
    splitter_->addWidget(tree_);
    splitter_->addWidget(pane);
    splitter_->setStretchFactor(1, 1);
    splitter_->setSizes({260, 840});
    splitter_->setChildrenCollapsible(false);

    auto* layout = new QVBoxLayout{this};
    layout->setContentsMargins(6, 0, 6, 6);
    layout->setSpacing(4);
    layout->addWidget(tools);
    layout->addWidget(splitter_, 1);

    syntaxTimer_ = new QTimer{this};
    syntaxTimer_->setSingleShot(true);
    syntaxTimer_->setInterval(400);
    connect(syntaxTimer_, &QTimer::timeout, this, &ScriptEditor::checkSyntax);

    watcher_ = new QFileSystemWatcher{this};
    diskTimer_ = new QTimer{this};
    diskTimer_->setSingleShot(true);
    diskTimer_->setInterval(200); // запись файла редко атомарна
    connect(diskTimer_, &QTimer::timeout, this, &ScriptEditor::diskChanged);
    connect(watcher_, &QFileSystemWatcher::fileChanged, diskTimer_, qOverload<>(&QTimer::start));
    connect(watcher_, &QFileSystemWatcher::directoryChanged, diskTimer_, qOverload<>(&QTimer::start));

    MySettings settings;
    settings.beginGroup(settingsGroup);
    if(!restoreGeometry(settings.value(u"geometry"_s).toByteArray())) resize(1100, 700);
    splitter_->restoreState(settings.value(u"splitter"_s).toByteArray());
    settings.endGroup();
    fillTree();
}

ScriptEditor::~ScriptEditor() = default;

ScriptEditor::Buffer* ScriptEditor::buffer(const QString& path) {
    const auto found = buffers_.find(path);
    return found == buffers_.end() ? nullptr : &found->second;
}

bool ScriptEditor::modified(const Buffer& buffer) const { return !buffer.exists || buffer.document->isModified(); }

ScriptEditor::Buffer& ScriptEditor::load(const QString& path, const ScriptApi::Kind& kind) {
    Buffer& buffer = buffers_[path];
    buffer.kind = &kind;
    buffer.exists = QFile::exists(path);
    buffer.disk = buffer.exists ? readFile(path) : kind.sample.toUtf8();
    buffer.crlf = buffer.disk.contains("\r\n");
    buffer.document = new QTextDocument{this};
    buffer.document->setDocumentLayout(new QPlainTextDocumentLayout{buffer.document});
    buffer.document->setPlainText(QString::fromUtf8(buffer.disk));
    buffer.document->setModified(false);
    (new SyntaxHighlighter{buffer.document, SyntaxHighlighter::JavaScript})->setApiNames(ScriptApi::Script::apiNames(kind));
    connect(buffer.document, &QTextDocument::modificationChanged, this, [this, path] { updateItem(path), updateState(); });
    connect(buffer.document, &QTextDocument::contentsChanged, syntaxTimer_, qOverload<>(&QTimer::start));
    if(buffer.exists) watcher_->addPath(path);
    return buffer;
}

void ScriptEditor::drop(const QString& path) {
    const auto found = buffers_.find(path);
    if(found == buffers_.end()) return;
    if(current_ == path) {
        // Показанный документ удалять нельзя: сначала -- пустой.
        auto* empty = new QTextDocument{edit_};
        empty->setDocumentLayout(new QPlainTextDocumentLayout{empty});
        edit_->showDocument(empty);
        static_cast<ScriptEdit*>(edit_)->setKind(nullptr, {});
        current_.clear();
    }
    watcher_->removePath(path);
    found->second.document->disconnect(this);
    found->second.document->deleteLater();
    buffers_.erase(found);
}

void ScriptEditor::showScript(const QString& path) {
    QString next = path.isEmpty() ? QString{} : QFileInfo{path}.absoluteFilePath();
    if(next.isEmpty()) {
        if(!current_.isEmpty()) return;
        MySettings settings;
        next = settings.value(settingsGroup + u"/file"_s).toString();
        if(!QFile::exists(next)) next = QDir{Paths::scripts()}.filePath(u"common_gcode.js"_s);
    }
    const auto* kind = ScriptApi::kindOf(next);
    // Скрипт генерации может лежать где угодно: путь к нему задают в настройках.
    if(!kind) kind = ScriptApi::kind(u"generate"_s);
    if(!kind) return;
    if(auto* old = buffer(current_)) {
        old->position = edit_->textCursor().position();
        old->scroll = edit_->verticalScrollBar()->value();
    }
    const bool fresh = !buffer(next);
    Buffer& open = fresh ? load(next, *kind) : *buffer(next);
    current_ = next;
    if(fresh) fillTree();
    if(open.item) {
        QSignalBlocker blocker{tree_};
        tree_->setCurrentItem(open.item);
    }

    QString common;
    if(!kind->common.isEmpty() && QFileInfo{next}.fileName() != kind->common) {
        common = QString::fromUtf8(readFile(QFileInfo{next}.dir().filePath(kind->common)));
        if(common.isEmpty()) common = QString::fromUtf8(readFile(QDir{Paths::scripts()}.filePath(kind->common)));
    }
    edit_->showDocument(open.document);
    static_cast<ScriptEdit*>(edit_)->setKind(kind, common);
    QTextCursor cursor{open.document};
    cursor.setPosition(std::min(open.position, open.document->characterCount() - 1));
    edit_->setTextCursor(cursor);
    edit_->verticalScrollBar()->setValue(open.scroll);
    edit_->setFocus();
    lblPath_->setText(QDir::toNativeSeparators(next));
    updateState();
    checkSyntax();
}

////////////////////////////////////////////////////////////////////////////////
// Список

void ScriptEditor::fillTree() {
    QSignalBlocker blocker{tree_};
    QSet<QString> closed;
    for(int i{}; i < tree_->topLevelItemCount(); ++i)
        if(!tree_->topLevelItem(i)->isExpanded()) closed << tree_->topLevelItem(i)->data(0, PathRole + 1).toString();
    tree_->clear();
    for(auto& [path, buffer]: buffers_) buffer.item = {};

    const QDir root{Paths::scripts()};
    QStringList folders;
    for(const auto& kind: ScriptApi::kinds()) {
        auto* top = new QTreeWidgetItem{tree_, {kind->title()}};
        QFont font = tree_->font();
        font.setBold(true);
        top->setFont(0, font);
        top->setFlags(Qt::ItemIsEnabled);
        top->setFirstColumnSpanned(true);
        top->setData(0, PathRole + 1, kind->id);

        const QDir dir{root.filePath(kind->dir)};
        QStringList files;
        QDirIterator it{dir.path(), {u"*.js"_s}, QDir::Files, kind->dir.isEmpty() ? QDirIterator::NoIteratorFlags : QDirIterator::Subdirectories};
        while(it.hasNext()) files << it.next();
        if(dir.exists()) folders << dir.path();
        // Новые и лежащие не в папке скриптов.
        for(const auto& [path, buffer]: buffers_)
            if(buffer.kind == kind.get() && !files.contains(path)) files << path;
        r::sort(files, [&dir](const QString& a, const QString& b) {
            const auto key = [&dir](const QString& path) { return std::pair{dir.relativeFilePath(path).count(u'/'), path.toLower()}; };
            return key(a) < key(b);
        });
        for(const QString& path: files) {
            const QString name = dir.relativeFilePath(path);
            auto* item = new QTreeWidgetItem{top, {name.startsWith(u"..") ? QFileInfo{path}.fileName() : name}};
            item->setData(0, PathRole, path);
            item->setToolTip(0, QDir::toNativeSeparators(path));
            if(auto* open = buffer(path)) open->item = item;
        }
        top->setExpanded(!closed.contains(kind->id));
    }
    for(QTreeWidgetItemIterator it{tree_}; *it; ++it)
        if(const QString path = (*it)->data(0, PathRole).toString(); !path.isEmpty()) {
            updateItem(path);
            if(path == current_) tree_->setCurrentItem(*it);
        }
    const QStringList watched = watcher_->directories();
    for(const QString& folder: folders)
        if(!watched.contains(folder)) watcher_->addPath(folder);
}

void ScriptEditor::updateItem(const QString& path) {
    for(QTreeWidgetItemIterator it{tree_}; *it; ++it) {
        if((*it)->data(0, PathRole).toString() != path) continue;
        const auto* open = buffer(path);
        const bool unsaved = open && modified(*open);
        const QString origin = Paths::scriptOrigin(path);
        const QByteArray text = open && open->exists ? open->disk : readFile(path);
        QString state;
        if(unsaved) state = tr("not saved");
        else if(origin.isEmpty()) state = tr("own");
        else if(text != readFile(origin)) state = tr("edited");
        QFont font = tree_->font();
        font.setBold(unsaved);
        (*it)->setFont(0, font);
        (*it)->setText(1, state);
        return;
    }
}

void ScriptEditor::updateState() {
    const auto* open = buffer(current_);
    const bool unsaved = open && modified(*open);
    const QString origin = open ? Paths::scriptOrigin(current_) : QString{};
    actSave_->setEnabled(unsaved);
    actRestore_->setEnabled(!origin.isEmpty() && (unsaved || open->disk != readFile(origin)));
    actDelete_->setEnabled(open && origin.isEmpty());
    setWindowTitle((open ? QFileInfo{current_}.fileName() + (unsaved ? u"* — "_s : u" — "_s) : QString{}) + tr("Script Editor"));
}

void ScriptEditor::checkSyntax() {
    syntaxTimer_->stop();
    const auto error = current_.isEmpty() ? std::nullopt : ScriptApi::syntaxError(edit_->toPlainText());
    if(error) showProblem(error->text, error->line);
    else showProblem({});
}

void ScriptEditor::showProblem(const QString& text, int line) {
    if(text.isEmpty() || line < 0) edit_->setErrors({});
    else edit_->setErrors({{line, -1, text}});
    lblProblem_->setVisible(!text.isEmpty());
    if(text.isEmpty()) return lblProblem_->clear();
    const QString shown = u"<span style='color:red'>%1</span>"_s.arg(text.toHtmlEscaped());
    lblProblem_->setText(line < 0 ? shown : u"<a href='%1'>%2</a> %3"_s.arg(line).arg(tr("Line %1:").arg(line + 1), shown));
}

////////////////////////////////////////////////////////////////////////////////
// Файлы

bool ScriptEditor::save(const QString& path) {
    auto* open = buffer(path);
    if(!open) return false;
    QByteArray text = open->document->toPlainText().toUtf8();
    if(open->crlf) text.replace('\n', "\r\n");
    QDir{}.mkpath(QFileInfo{path}.path());
    // Прямо в файл: через временный слежение у форм потеряло бы его.
    QFile file{path};
    if(!file.open(QFile::WriteOnly) || file.write(text) != text.size()) {
        QMessageBox::warning(this, tr("Script Editor"), tr("Cannot write the file %1:\n%2").arg(QDir::toNativeSeparators(path), file.errorString()));
        return false;
    }
    file.close();
    const bool created = !std::exchange(open->exists, true);
    open->disk = text;
    open->document->setModified(false);
    watcher_->addPath(path);
    if(created) fillTree();
    updateItem(path);
    updateState();

    if(path == current_) checkSyntax();
    if(path == current_ && !lblProblem_->isVisibleTo(this) && open->kind->check) {
        // Прочитать так же, как прочтёт программа: «файл:строка: текст».
        if(const QString problem = open->kind->check(path); !problem.isEmpty()) {
            static const QRegularExpression place{uR"(:(\d+): )"_s};
            const auto match = place.match(problem);
            const int line = match.hasMatch() ? match.captured(1).toInt() - 1 : -1;
            const bool here = problem.startsWith(QFileInfo{path}.fileName());
            showProblem(here && line >= 0 ? problem.sliced(match.capturedEnd()) : problem, here ? line : -1);
        }
    }
    if(open->kind->saved) open->kind->saved();
    emit scriptSaved(path);
    return true;
}

void ScriptEditor::diskChanged() {
    if(asking_) return diskTimer_->start();
    bool gone{};
    QStringList paths;
    for(const auto& [path, buffer]: buffers_) paths << path;
    for(const QString& path: paths) {
        auto* open = buffer(path);
        if(!open || !open->exists) continue;
        if(!QFile::exists(path)) { // удалили или переименовали: текст ещё здесь
            open->exists = false;
            gone = true;
            updateItem(path);
            continue;
        }
        if(!watcher_->files().contains(path)) watcher_->addPath(path);
        const QByteArray text = readFile(path);
        if(text == open->disk) continue;
        open->disk = text;
        if(open->document->isModified()) {
            showScript(path);
            asking_ = true;
            const bool take = QMessageBox::question(this, tr("Script Editor"), tr("%1 has been changed by another program. Load it and lose your changes?").arg(QFileInfo{path}.fileName())) == QMessageBox::Yes;
            asking_ = false;
            if(open = buffer(path); !open || !take) continue;
        }
        const int position = open->document == edit_->document() ? edit_->textCursor().position() : open->position;
        if(open->document == edit_->document()) edit_->replaceText(QString::fromUtf8(text), true);
        else {
            QTextCursor cursor{open->document};
            cursor.select(QTextCursor::Document);
            cursor.insertText(QString::fromUtf8(text));
            open->position = position;
        }
        open->document->setModified(false);
        updateItem(path);
    }
    fillTree();
    if(gone || !paths.isEmpty()) updateState();
}

bool ScriptEditor::maybeSave() {
    QStringList unsaved;
    for(const auto& [path, buffer]: buffers_)
        if(buffer.document->isModified() || (!buffer.exists && !buffer.disk.isEmpty() && buffer.document->toPlainText() != buffer.kind->sample)) unsaved << path;
    if(unsaved.isEmpty()) return true;
    QStringList names;
    for(const QString& path: unsaved) names << QDir{Paths::scripts()}.relativeFilePath(path);
    const auto answer = QMessageBox::question(this, tr("Script Editor"), tr("Save the changed scripts?") + u"\n\n"_s + names.join(u'\n'), QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if(answer == QMessageBox::Cancel) return false;
    if(answer == QMessageBox::Save) return r::all_of(unsaved, [this](const QString& path) { return save(path); });
    return true;
}

void ScriptEditor::closeEvent(QCloseEvent* event) {
    if(!maybeSave()) return event->ignore();
    MySettings settings;
    settings.beginGroup(settingsGroup);
    settings.QSettings::setValue(u"geometry"_s, saveGeometry());
    settings.QSettings::setValue(u"splitter"_s, splitter_->saveState());
    if(const auto* open = buffer(current_); open && open->exists) settings.QSettings::setValue(u"file"_s, current_);
    settings.endGroup();
    static_cast<ScriptEdit*>(edit_)->closeHints();
    // От брошенного не остаётся и следа: в следующий раз -- то, что в файле.
    QStringList paths;
    for(const auto& [path, buffer]: buffers_) paths << path;
    for(const QString& path: paths) drop(path);
    QWidget::closeEvent(event);
}

bool ScriptEditor::event(QEvent* event) {
    // Сам список подсказок -- тоже окно.
    if(event->type() == QEvent::WindowDeactivate && !QApplication::activePopupWidget()) static_cast<ScriptEdit*>(edit_)->closeHints();
    return QWidget::event(event);
}

////////////////////////////////////////////////////////////////////////////////
// Создать, вернуть, удалить

void ScriptEditor::createScript() {
    const auto* open = buffer(current_);
    QDialog dialog{this};
    dialog.setWindowTitle(tr("New Script"));
    auto* cbxKind = new QComboBox{&dialog};
    for(const auto& kind: ScriptApi::kinds()) cbxKind->addItem(kind->title(), kind->id);
    auto* cbxName = new QComboBox{&dialog};
    cbxName->setEditable(true);
    cbxName->setObjectName(u"cbxScriptName"_s);
    auto* chbxCopy = new QCheckBox{&dialog};
    auto* lblError = new QLabel{&dialog};
    lblError->setWordWrap(true);
    lblError->setStyleSheet(u"color: red;"_s);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog};
    auto* form = new QFormLayout{&dialog};
    form->addRow(tr("Kind:"), cbxKind);
    form->addRow(tr("Name:"), cbxName);
    form->addRow({}, chbxCopy);
    form->addRow(lblError);
    form->addRow(buttons);

    auto kind = [&] { return ScriptApi::kind(cbxKind->currentData().toString()); };
    auto path = [&] {
        QString name = cbxName->currentText().trimmed();
        if(name.endsWith(u".js", Qt::CaseInsensitive)) name.chop(3);
        return name.isEmpty() ? QString{} : QDir{QDir{Paths::scripts()}.filePath(kind()->dir)}.absoluteFilePath(name + u".js"_s);
    };
    auto check = [&] {
        QString error;
        const QString file = path();
        static const QRegularExpression bad{uR"([\\/:*?"<>|])"_s};
        if(cbxName->currentText().contains(bad)) error = tr("The name must not contain \\ / : * ? \" < > |");
        else if(!file.isEmpty() && (QFile::exists(file) || buffer(file))) error = tr("There is already such a script");
        lblError->setText(error);
        lblError->setVisible(!error.isEmpty());
        buttons->button(QDialogButtonBox::Ok)->setEnabled(error.isEmpty() && !file.isEmpty());
    };
    auto kindChanged = [&] {
        const QString typed = cbxName->currentText();
        cbxName->clear();
        if(kind()->fileNames) cbxName->addItems(kind()->fileNames());
        if(!kind()->fileNames) cbxName->setEditText(typed);
        const bool same = open && open->kind == kind();
        chbxCopy->setVisible(same);
        if(same) chbxCopy->setText(tr("Copy of %1").arg(QFileInfo{current_}.fileName()));
        else chbxCopy->setChecked(false);
        check();
    };
    connect(cbxKind, &QComboBox::currentIndexChanged, &dialog, kindChanged);
    connect(cbxName, &QComboBox::currentTextChanged, &dialog, check);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if(open) cbxKind->setCurrentIndex(cbxKind->findData(open->kind->id));
    kindChanged();
    cbxName->setFocus();
    if(dialog.exec() != QDialog::Accepted) return;

    const QString text = chbxCopy->isChecked() ? edit_->toPlainText() : kind()->sample;
    const QString file = path();
    showScript(file);
    if(edit_->toPlainText() != text) edit_->replaceText(text, true);
}

void ScriptEditor::restoreScript() {
    auto* open = buffer(current_);
    const QString origin = Paths::scriptOrigin(current_);
    if(!open || origin.isEmpty()) return;
    if(QMessageBox::question(this, tr("Script Editor"), tr("Return %1 to the version that comes with the program? Your version will be kept in the backup folder.").arg(QFileInfo{current_}.fileName())) != QMessageBox::Yes) return;
    if(open->document->isModified() && !save(current_)) return; // в копию -- и несохранённое
    if(open->exists && Paths::backupScript(current_).isEmpty()) {
        QMessageBox::warning(this, tr("Script Editor"), tr("Cannot save a copy of %1, so it is left as it is.").arg(QFileInfo{current_}.fileName()));
        return;
    }
    edit_->replaceText(QString::fromUtf8(readFile(origin)), true);
    save(current_);
}

void ScriptEditor::deleteScript() {
    const auto* open = buffer(current_);
    if(!open || !Paths::scriptOrigin(current_).isEmpty()) return;
    const QString path = current_;
    if(QMessageBox::question(this, tr("Script Editor"), tr("Delete %1?").arg(QFileInfo{path}.fileName()) + (open->exists ? u' ' + tr("A copy will be kept in the backup folder.") : QString{})) != QMessageBox::Yes) return;
    const auto* kind = open->kind;
    if(open->exists && (Paths::backupScript(path).isEmpty() || !QFile::remove(path))) {
        QMessageBox::warning(this, tr("Script Editor"), tr("Cannot delete the file %1").arg(QDir::toNativeSeparators(path)));
        return;
    }
    drop(path);
    lblPath_->clear();
    showProblem({});
    fillTree();
    updateState();
    if(kind->saved) kind->saved();
}
