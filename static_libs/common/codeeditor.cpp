/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.1.0                                                           *
 * Date      :  December 30, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "codeeditor.h"
#include "settings.h"

#include <QtWidgets>

using namespace Qt::Literals;

namespace {

constexpr int Tab = 4;

const QString sizeKey = u"CodeEditor/fontSize"_s;
constexpr int DefaultSize = 11;

std::vector<CodeEditor*>& editors() {
    static std::vector<CodeEditor*> value;
    return value;
}

struct LineData final : QTextBlockUserData { // точка останова на строке
};

QColor withAlpha(QColor color, int alpha) {
    color.setAlpha(alpha);
    return color;
}

qsizetype leadingSpaces(QStringView text) {
    qsizetype count{};
    while(count < text.size() && text[count].isSpace()) ++count;
    return count;
}

} // namespace

class CodeEditor::Gutter final : public QWidget {
public:
    explicit Gutter(CodeEditor* editor)
        : QWidget{editor}
        , editor_{editor} { }
    QSize sizeHint() const override { return {editor_->gutterWidth(), 0}; }

protected:
    void paintEvent(QPaintEvent* event) override { editor_->paintGutter(event); }
    void mousePressEvent(QMouseEvent* event) override {
        if(event->button() != Qt::LeftButton) return;
        const int line = editor_->cursorForPosition({0, int(event->position().y())}).blockNumber();
        if(editor_->breakpointsEnabled_) editor_->toggleBreakpoint(line);
        else editor_->goTo(line, -1);
    }
    void wheelEvent(QWheelEvent* event) override { QCoreApplication::sendEvent(editor_->viewport(), event); }

private:
    CodeEditor* const editor_;
};

// Строка поиска и замены внизу редактора.
class CodeEditor::FindBar final : public QWidget {
public:
    explicit FindBar(CodeEditor* editor)
        : QWidget{editor}
        , editor_{editor} {
        setAutoFillBackground(true);
        setCursor(Qt::ArrowCursor);
        find = new QLineEdit{this};
        find->setPlaceholderText(CodeEditor::tr("Find"));
        find->setClearButtonEnabled(true);
        replace = new QLineEdit{this};
        replace->setPlaceholderText(CodeEditor::tr("Replace with"));
        matchCase = new QCheckBox{CodeEditor::tr("Match case"), this};
        auto button = [this](const QString& icon, const QString& text, const QString& tip, auto slot) {
            auto* tool = new QToolButton{this};
            tool->setAutoRaise(true);
            tool->setFocusPolicy(Qt::NoFocus);
            if(icon.isEmpty()) tool->setText(text);
            else tool->setIcon(QIcon::fromTheme(icon));
            tool->setToolTip(tip);
            connect(tool, &QToolButton::clicked, this, slot);
            return tool;
        };
        auto* previous = button(u"go-up"_s, {}, CodeEditor::tr("Previous (Shift+F3)"), [this] { search(true); });
        auto* next = button(u"go-down"_s, {}, CodeEditor::tr("Next (F3)"), [this] { search(false); });
        one = button({}, CodeEditor::tr("Replace"), CodeEditor::tr("Replace this one and go to the next"), [this] { replaceOne(); });
        all = button({}, CodeEditor::tr("Replace All"), CodeEditor::tr("Replace everywhere in the text"), [this] { replaceAll(); });
        auto* close = button(u"dialog-close"_s, {}, CodeEditor::tr("Close (Esc)"), [this] { done(); });

        auto* layout = new QGridLayout{this};
        layout->setContentsMargins(4, 2, 4, 2);
        layout->setSpacing(4);
        layout->addWidget(find, 0, 0);
        layout->addWidget(previous, 0, 1);
        layout->addWidget(next, 0, 2);
        layout->addWidget(matchCase, 0, 3);
        layout->addWidget(close, 0, 4);
        layout->addWidget(replace, 1, 0);
        layout->addWidget(one, 1, 1, 1, 2);
        layout->addWidget(all, 1, 3, Qt::AlignLeft);
        layout->setColumnStretch(0, 1);

        connect(find, &QLineEdit::textEdited, this, [this] {
            // Ищем с того же места, пока набирают слово.
            QTextCursor cursor = editor_->textCursor();
            cursor.setPosition(cursor.selectionStart());
            editor_->setTextCursor(cursor);
            search(false);
        });
        connect(find, &QLineEdit::returnPressed, this, [this] { search(QGuiApplication::keyboardModifiers() & Qt::ShiftModifier); });
        connect(replace, &QLineEdit::returnPressed, this, [this] { replaceOne(); });
        connect(matchCase, &QCheckBox::toggled, this, [this] { editor_->updateExtraSelections(); });
        hide();
    }

    void open(bool withReplace) {
        const QString selected = editor_->textCursor().selectedText();
        if(!selected.isEmpty() && !selected.contains(QChar::ParagraphSeparator)) find->setText(selected);
        const bool canReplace = withReplace && !editor_->isReadOnly();
        for(QWidget* widget: std::initializer_list<QWidget*>{replace, one, all}) widget->setVisible(canReplace);
        show();
        editor_->layoutPanes();
        find->setFocus();
        find->selectAll();
        editor_->updateExtraSelections();
    }

    void done() {
        hide();
        editor_->layoutPanes();
        editor_->updateExtraSelections();
        editor_->setFocus();
    }

    QTextDocument::FindFlags flags(bool backward) const {
        QTextDocument::FindFlags flags;
        flags.setFlag(QTextDocument::FindBackward, backward);
        flags.setFlag(QTextDocument::FindCaseSensitively, matchCase->isChecked());
        return flags;
    }

    bool search(bool backward) {
        if(find->text().isEmpty()) return false;
        const QTextDocument* document = editor_->document();
        QTextCursor found = document->find(find->text(), editor_->textCursor(), flags(backward));
        if(found.isNull()) { // по кругу
            QTextCursor edge{editor_->document()};
            if(backward) edge.movePosition(QTextCursor::End);
            found = document->find(find->text(), edge, flags(backward));
        }
        // Не нашлось -- красным: молчание выглядело бы как поломка.
        find->setStyleSheet(found.isNull() ? u"QLineEdit {color: #d03030}"_s : QString{});
        if(found.isNull()) return false;
        editor_->setTextCursor(found);
        editor_->centerCursor();
        return true;
    }

    void replaceOne() {
        QTextCursor cursor = editor_->textCursor();
        const auto sensitivity = matchCase->isChecked() ? Qt::CaseSensitive : Qt::CaseInsensitive;
        if(!find->text().isEmpty() && cursor.selectedText().compare(find->text(), sensitivity) == 0) {
            cursor.insertText(replace->text());
            editor_->setTextCursor(cursor);
        }
        search(false);
    }

    void replaceAll() {
        if(find->text().isEmpty()) return;
        QTextCursor edit{editor_->document()};
        edit.beginEditBlock();
        for(QTextCursor found = editor_->document()->find(find->text(), 0, flags(false)); !found.isNull();
            found = editor_->document()->find(find->text(), found, flags(false)))
            found.insertText(replace->text());
        edit.endEditBlock();
    }

    QLineEdit* find;
    QLineEdit* replace;
    QCheckBox* matchCase;

protected:
    void keyPressEvent(QKeyEvent* event) override {
        switch(event->key()) {
        case Qt::Key_Escape: return done();
        case Qt::Key_Return: // разобрано в returnPressed; дальше, к кнопкам окна, не пускаем
        case Qt::Key_Enter: return;
        case Qt::Key_F3: search(event->modifiers() & Qt::ShiftModifier); return;
        default: QWidget::keyPressEvent(event);
        }
    }

private:
    CodeEditor* const editor_;
    QToolButton* one;
    QToolButton* all;
};

CodeEditor::CodeEditor(QWidget* parent)
    : QPlainTextEdit{parent} {
    editors().push_back(this);
    gutter_ = new Gutter{this};
    findBar_ = new FindBar{this};
    setLineWrapMode(NoWrap);
    setCodeFontSize(0);

    connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEditor::layoutPanes);
    connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect& rect, int dy) {
        if(dy) gutter_->scroll(0, dy);
        else gutter_->update(0, rect.y(), gutter_->width(), rect.height());
    });
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, &CodeEditor::updateExtraSelections);
    connect(this, &QPlainTextEdit::selectionChanged, this, &CodeEditor::updateExtraSelections);
    layoutPanes();
    updateExtraSelections();
}

CodeEditor::~CodeEditor() { std::erase(editors(), this); }

void CodeEditor::setCurrentLineColor(const QColor& color) {
    currentLineColor_ = color;
    updateExtraSelections();
}

void CodeEditor::setCodeFontSize(int points) {
    MySettings settings;
    if(points > 0) settings.setValue(sizeKey, points = std::clamp(points, 6, 40));
    else points = std::clamp(settings.value(sizeKey, DefaultSize).toInt(), 6, 40);
    // Кегль таблицей стилей: программа задаёт его всем окнам своей таблицей, и
    // setFont() против неё не действует.
    const QString style = u"QPlainTextEdit {font-family: 'JetBrains Mono', 'Iosevka Extended', 'Consolas', 'Menlo', 'Monospace', 'monospace'; font-size: %1pt}"_s.arg(points);
    for(CodeEditor* editor: editors())
        if(editor->styleSheet() != style) editor->setStyleSheet(style);
}

void CodeEditor::changeEvent(QEvent* event) {
    QPlainTextEdit::changeEvent(event);
    if(event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange) {
        setTabStopDistance(QFontMetricsF{font()}.horizontalAdvance(u' ') * Tab);
        if(gutter_) layoutPanes();
    }
    if(event->type() == QEvent::PaletteChange && gutter_) updateExtraSelections();
}

void CodeEditor::showDocument(QTextDocument* document) {
    document->setDefaultFont(font());
    errors_.clear();
    executionLine_ = -1;
    setDocument(document);
    layoutPanes();
    updateExtraSelections();
}

void CodeEditor::replaceText(const QString& text, bool undoable) {
    const int line = currentLine();
    const int column = textCursor().positionInBlock();
    const int scroll = verticalScrollBar()->value();
    const QSet<int> points = breakpoints();
    if(undoable) {
        QTextCursor all{document()};
        all.select(QTextCursor::Document);
        all.insertText(text);
    } else setPlainText(text);
    if(!points.isEmpty()) setBreakpoints(points);
    const QTextBlock block = document()->findBlockByNumber(std::min(line, blockCount() - 1));
    QTextCursor cursor{block};
    cursor.setPosition(block.position() + std::min(column, block.length() - 1));
    setTextCursor(cursor);
    verticalScrollBar()->setValue(scroll);
}

void CodeEditor::respace(QTextDocument& document, const QStringList& lines, const QSet<int>& superfluous, int first, int last) {
    QTextCursor edit{&document};
    edit.beginEditBlock();
    for(int line = std::min({last, document.blockCount() - 1, int(lines.size()) - 1}); line >= first; --line) { // снизу: номера выше не сдвигаются
        const QTextBlock block = document.findBlockByNumber(line);
        if(superfluous.contains(line)) {
            // Точка останова -- у строки, с которой пустая сольётся: у верхней, а
            // над первой строки нет.
            const bool marked = !line && block.next().userData();
            edit.setPosition(line ? block.position() - 1 : 0);
            edit.setPosition(line ? block.position() + block.length() - 1 : block.next().position(), QTextCursor::KeepAnchor);
            edit.removeSelectedText();
            if(!line) document.begin().setUserData(marked ? new LineData : nullptr);
            continue;
        }
        const QString before = block.text(), &after = lines[line];
        struct Gap {
            qsizetype at, length;
            QString spaces;
        };
        std::vector<Gap> gaps;
        for(qsizetype i{}, k{}; i < before.size() || k < after.size(); ++i, ++k) {
            const qsizetype was = leadingSpaces(QStringView{before}.sliced(i)), now = leadingSpaces(QStringView{after}.sliced(k));
            if(QStringView{before}.sliced(i, was) != QStringView{after}.sliced(k, now)) gaps.push_back({i, was, after.sliced(k, now)});
            i += was;
            k += now;
            if(i >= before.size() || k >= after.size()) break;
        }
        for(const auto& [at, length, spaces]: gaps | std::views::reverse) {
            edit.setPosition(block.position() + int(at));
            edit.setPosition(block.position() + int(at + length), QTextCursor::KeepAnchor);
            edit.insertText(spaces);
        }
    }
    edit.endEditBlock();
}

void CodeEditor::goTo(int line, int column) {
    const QTextBlock block = document()->findBlockByNumber(line);
    if(!block.isValid()) return;
    QTextCursor cursor{block};
    if(column < 0) cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    else cursor.setPosition(block.position() + std::min(column, block.length() - 1));
    setTextCursor(cursor);
    centerCursor();
}

void CodeEditor::setErrors(QList<Mark> errors) {
    errors_ = std::move(errors);
    updateExtraSelections();
    gutter_->update();
}

////////////////////////////////////////////////////////////////////////////////
// Поле слева

int CodeEditor::gutterWidth() const {
    const int digits = std::max(3, int(QString::number(blockCount()).size()));
    const QFontMetrics metrics{font()};
    return metrics.horizontalAdvance(u'9') * digits + 10 + (breakpointsEnabled_ ? metrics.height() : 0);
}

void CodeEditor::paintGutter(QPaintEvent* event) {
    QPainter painter{gutter_};
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(event->rect(), palette().color(QPalette::AlternateBase));
    painter.setFont(font());
    const QColor text = palette().color(QPalette::Text);
    const int current = currentLine();
    const int size = fontMetrics().height();

    QSet<int> wrong;
    for(const Mark& error: errors_) wrong.insert(error.line);

    for(QTextBlock block = firstVisibleBlock(); block.isValid(); block = block.next()) {
        const QRectF rect = blockBoundingGeometry(block).translated(contentOffset());
        if(rect.top() > event->rect().bottom()) break;
        if(rect.bottom() < event->rect().top()) continue;
        const int line = block.blockNumber();
        const QRectF mark{2, rect.top(), double(size), double(size)};
        if(breakpointsEnabled_ && block.userData()) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor{0xE0, 0x40, 0x40});
            painter.drawEllipse(mark.adjusted(3, 3, -3, -3));
        }
        if(line == executionLine_) {
            painter.setPen(QPen{text, 1});
            painter.setBrush(QColor{0xF0, 0xC0, 0x30});
            const QRectF arrow = mark.adjusted(3, 4, -2, -4);
            painter.drawPolygon(QPolygonF{
                {arrow.left(), arrow.center().y() - arrow.height() / 5},
                {arrow.center().x(), arrow.center().y() - arrow.height() / 5},
                {arrow.center().x(), arrow.top()},
                {arrow.right(), arrow.center().y()},
                {arrow.center().x(), arrow.bottom()},
                {arrow.center().x(), arrow.center().y() + arrow.height() / 5},
                {arrow.left(), arrow.center().y() + arrow.height() / 5},
            });
        }
        painter.setPen(wrong.contains(line) ? QColor{0xE0, 0x40, 0x40} : withAlpha(text, line == current ? 255 : 120));
        painter.drawText(QRectF{0, rect.top(), gutter_->width() - 5.0, double(size)}, Qt::AlignRight | Qt::AlignVCenter, QString::number(line + 1));
    }
}

void CodeEditor::layoutPanes() {
    const int left = gutterWidth();
    const int bottom = findBar_->isHidden() ? 0 : findBar_->sizeHint().height();
    setViewportMargins(left, 0, 0, bottom);
    const QRect area = contentsRect();
    gutter_->setGeometry(area.left(), area.top(), left, viewport()->height());
    // Полоса прокрутки снизу -- между текстом и строкой поиска её не поставить,
    // поэтому поиск встаёт над ней.
    if(bottom) findBar_->setGeometry(area.left(), viewport()->geometry().bottom() + 1, left + viewport()->width(), bottom);
    gutter_->update();
}

void CodeEditor::resizeEvent(QResizeEvent* event) {
    QPlainTextEdit::resizeEvent(event);
    layoutPanes();
}

void CodeEditor::wheelEvent(QWheelEvent* event) {
    if(event->modifiers() & Qt::ControlModifier) {
        if(const int steps = event->angleDelta().y())
            setCodeFontSize(MySettings{}.value(sizeKey, DefaultSize).toInt() + (steps > 0 ? 1 : -1));
        event->accept();
        return;
    }
    QPlainTextEdit::wheelEvent(event);
}

////////////////////////////////////////////////////////////////////////////////
// Точки останова

void CodeEditor::setBreakpointsEnabled(bool enabled) {
    breakpointsEnabled_ = enabled;
    layoutPanes();
}

void CodeEditor::setBreakpoints(const QSet<int>& lines) {
    for(QTextBlock block = document()->begin(); block.isValid(); block = block.next())
        block.setUserData(lines.contains(block.blockNumber()) ? new LineData : nullptr);
    gutter_->update();
}

QSet<int> CodeEditor::breakpoints() const {
    QSet<int> lines;
    for(QTextBlock block = document()->begin(); block.isValid(); block = block.next())
        if(block.userData()) lines.insert(block.blockNumber());
    return lines;
}

void CodeEditor::toggleBreakpoint(int line) {
    QTextBlock block = document()->findBlockByNumber(line);
    if(!breakpointsEnabled_ || !block.isValid()) return;
    block.setUserData(block.userData() ? nullptr : new LineData);
    gutter_->update();
    emit breakpointsChanged();
}

void CodeEditor::setExecutionLine(int line) {
    executionLine_ = line;
    if(line >= 0) goTo(line);
    updateExtraSelections();
    gutter_->update();
}

////////////////////////////////////////////////////////////////////////////////
// Выделения

QTextCursor CodeEditor::lineCursor(int line) const { return QTextCursor{document()->findBlockByNumber(line)}; }

void CodeEditor::updateExtraSelections() {
    QList<QTextEdit::ExtraSelection> selections;
    auto add = [&](const QTextCursor& cursor, const QColor& color, bool wholeLine) {
        QTextEdit::ExtraSelection selection;
        selection.cursor = cursor;
        selection.format.setBackground(color);
        if(wholeLine) {
            selection.cursor.clearSelection();
            selection.format.setProperty(QTextFormat::FullWidthSelection, true);
        }
        selections << selection;
    };

    add(textCursor(), currentLineColor_.isValid() ? currentLineColor_ : withAlpha(palette().color(QPalette::Highlight), 32), true);
    if(executionLine_ >= 0) add(lineCursor(executionLine_), QColor{0xF0, 0xC0, 0x30, 70}, true);

    if(!findBar_->isHidden() && !findBar_->find->text().isEmpty()) {
        // Все совпадения; предел -- чтобы одна буква в длинной УП не вешала окно.
        QTextCursor found{document()};
        for(int count{}; count < 1000; ++count) {
            found = document()->find(findBar_->find->text(), found, findBar_->flags(false));
            if(found.isNull()) break;
            add(found, QColor{0xF0, 0xC0, 0x30, 90}, false);
        }
    }
    if(programming_) matchBracket(selections);

    for(const Mark& error: errors_) {
        QTextCursor cursor = lineCursor(error.line);
        if(cursor.isNull()) continue;
        const int length = cursor.block().length() - 1;
        if(error.column >= 0 && error.column < length) {
            cursor.setPosition(cursor.block().position() + error.column);
            if(!cursor.movePosition(QTextCursor::EndOfWord, QTextCursor::KeepAnchor)) cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
        } else {
            cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        }
        QTextEdit::ExtraSelection selection;
        selection.cursor = cursor;
        selection.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
        selection.format.setUnderlineColor(QColor{0xE0, 0x40, 0x40});
        selections << selection;
    }
    setExtraSelections(selections);
}

void CodeEditor::matchBracket(QList<QTextEdit::ExtraSelection>& selections) const {
    static const QString open = u"([{"_s, close = u")]}"_s;
    const int position = textCursor().position();
    // Скобка слева от курсора главнее той, что справа.
    for(const int at: {position - 1, position}) {
        const QChar bracket = at < 0 ? QChar{} : document()->characterAt(at);
        const bool forward = open.contains(bracket);
        if(bracket.isNull() || !(forward || close.contains(bracket))) continue;
        const QChar pair = forward ? close[open.indexOf(bracket)] : open[close.indexOf(bracket)];
        const int end = forward ? document()->characterCount() : -1;
        int depth{};
        for(int i = at, step = forward ? 1 : -1, left = 100'000; i != end && left; i += step, --left) {
            const QChar c = document()->characterAt(i);
            if(c == bracket) ++depth;
            else if(c == pair) --depth;
            if(depth) continue;
            for(const int position: {at, i}) {
                QTextEdit::ExtraSelection selection;
                selection.cursor = QTextCursor{const_cast<QTextDocument*>(document())};
                selection.cursor.setPosition(position);
                selection.cursor.setPosition(position + 1, QTextCursor::KeepAnchor);
                selection.format.setBackground(withAlpha(palette().color(QPalette::Highlight), 110));
                selections << selection;
            }
            return;
        }
    }
}

bool CodeEditor::event(QEvent* event) {
    if(event->type() == QEvent::ToolTip && !errors_.isEmpty()) {
        const auto* help = static_cast<QHelpEvent*>(event);
        const int line = cursorForPosition(viewport()->mapFromGlobal(help->globalPos())).blockNumber();
        for(const Mark& error: errors_)
            if(error.line == line) {
                QToolTip::showText(help->globalPos(), error.message, this);
                return true;
            }
    }
    // Свои клавиши забираем раньше ярлыков окна.
    if(event->type() == QEvent::ShortcutOverride) {
        const auto* key = static_cast<QKeyEvent*>(event);
        const bool control = key->modifiers() == Qt::ControlModifier;
        if((control && (key->key() == Qt::Key_F || key->key() == Qt::Key_H || key->key() == Qt::Key_Slash)) || key->key() == Qt::Key_F3
            || (key->key() == Qt::Key_F9 && breakpointsEnabled_)) {
            event->accept();
            return true;
        }
    }
    return QPlainTextEdit::event(event);
}

////////////////////////////////////////////////////////////////////////////////
// Клавиши

void CodeEditor::showFind(bool replace) { findBar_->open(replace); }

void CodeEditor::keyPressEvent(QKeyEvent* event) {
    const int key = event->key();
    if(event->modifiers() == Qt::ControlModifier) {
        if(key == Qt::Key_F || key == Qt::Key_H) return showFind(key == Qt::Key_H);
        if(key == Qt::Key_Slash && !isReadOnly()) return toggleComment();
        if(key == Qt::Key_0) return setCodeFontSize(DefaultSize);
    }
    if(key == Qt::Key_F3) return void(findBar_->search(event->modifiers() & Qt::ShiftModifier));
    if(key == Qt::Key_F9 && breakpointsEnabled_) return toggleBreakpoint(currentLine());
    if(key == Qt::Key_Escape && !findBar_->isHidden()) return findBar_->done();

    if(!isReadOnly() && programming_) {
        if(key == Qt::Key_Backtab) return indent(false);
        if(key == Qt::Key_Tab && !event->modifiers()) {
            if(textCursor().hasSelection()) return indent(true);
            const int column = textCursor().positionInBlock();
            return textCursor().insertText(QString(Tab - column % Tab, u' '));
        }
        if((key == Qt::Key_Return || key == Qt::Key_Enter) && !(event->modifiers() & ~(Qt::KeypadModifier | Qt::ShiftModifier))) return newLine();
        if(key == Qt::Key_Backspace && !event->modifiers() && !textCursor().hasSelection()) {
            // Пустая пара скобок стирается целиком.
            QTextCursor cursor = textCursor();
            const int position = cursor.position();
            const QString pair = QString{document()->characterAt(position - 1)} + document()->characterAt(position);
            if(position && (pair == u"()" || pair == u"[]" || pair == u"{}" || pair == u"\"\"" || pair == u"''")) {
                cursor.setPosition(position - 1);
                cursor.setPosition(position + 1, QTextCursor::KeepAnchor);
                return cursor.removeSelectedText();
            }
        }
        if(!(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) && closePair(event->text())) return;
    }
    QPlainTextEdit::keyPressEvent(event);
}

template <typename F>
void CodeEditor::forSelectedLines(F&& f) {
    const QTextCursor selection = textCursor();
    QTextBlock first = document()->findBlock(selection.selectionStart());
    QTextBlock last = document()->findBlock(selection.selectionEnd());
    // Выделено до начала строки -- сама она не выделена.
    if(last != first && last.position() == selection.selectionEnd()) last = last.previous();
    const int end = last.blockNumber();
    QTextCursor edit{first};
    edit.beginEditBlock();
    for(int line = first.blockNumber(); line <= end; ++line) f(document()->findBlockByNumber(line));
    edit.endEditBlock();
}

void CodeEditor::toggleComment() {
    if(lineComment_.isEmpty()) return;
    bool commented = true;
    forSelectedLines([&](const QTextBlock& block) {
        const QString text = block.text().trimmed();
        if(!text.isEmpty() && !text.startsWith(lineComment_)) commented = false;
    });
    forSelectedLines([&](const QTextBlock& block) {
        const QString text = block.text();
        const qsizetype begin = leadingSpaces(text);
        if(begin == text.size()) return;
        QTextCursor cursor{block};
        cursor.setPosition(block.position() + int(begin));
        if(!commented) return cursor.insertText(lineComment_ + u' ');
        const auto length = lineComment_.size() + (text.sliced(begin + lineComment_.size()).startsWith(u' ') ? 1 : 0);
        cursor.setPosition(cursor.position() + int(length), QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
    });
}

void CodeEditor::indent(bool deeper) {
    forSelectedLines([&](const QTextBlock& block) {
        QTextCursor cursor{block};
        if(deeper) {
            if(!block.text().isEmpty()) cursor.insertText(QString(Tab, u' '));
            return;
        }
        int count{};
        while(count < Tab && count < block.text().size() && block.text()[count] == u' ') ++count;
        if(!count && block.text().startsWith(u'\t')) count = 1;
        cursor.setPosition(block.position() + count, QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
    });
}

void CodeEditor::newLine() {
    QTextCursor cursor = textCursor();
    cursor.beginEditBlock();
    cursor.removeSelectedText();
    const QString before = cursor.block().text().first(cursor.positionInBlock());
    const QString after = cursor.block().text().sliced(cursor.positionInBlock());
    const QString base = before.first(leadingSpaces(before));
    const bool opened = before.trimmed().endsWith(u'{') || before.trimmed().endsWith(u'[') || before.trimmed().endsWith(u'(');
    cursor.insertText(u'\n' + base + (opened ? QString(Tab, u' ') : QString{}));
    if(opened && !after.isEmpty() && u")]}"_s.contains(after.front())) { // {|} -- закрывающая уходит ниже
        const int position = cursor.position();
        cursor.insertText(u'\n' + base);
        cursor.setPosition(position);
    }
    cursor.endEditBlock();
    setTextCursor(cursor);
    ensureCursorVisible();
}

bool CodeEditor::closePair(const QString& typed) {
    if(typed.size() != 1) return false;
    const QChar c = typed.front();
    QTextCursor cursor = textCursor();
    const QChar next = document()->characterAt(cursor.selectionEnd());
    const bool quote = c == u'"' || c == u'\'' || c == u'`';

    // Закрывающая уже стоит -- просто перешагнуть.
    if(!cursor.hasSelection() && next == c && (quote || u")]}"_s.contains(c))) {
        cursor.movePosition(QTextCursor::Right);
        setTextCursor(cursor);
        return true;
    }
    if(c == u'}' && !cursor.hasSelection() && cursor.block().text().first(cursor.positionInBlock()).trimmed().isEmpty() && cursor.positionInBlock() >= Tab) {
        // Закрывающая первой в строке -- на уровень левее.
        cursor.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, Tab);
        cursor.insertText(typed);
        return true;
    }
    static const QString open = u"([{\"'`"_s, close = u")]}\"'`"_s;
    const qsizetype index = open.indexOf(c);
    if(index < 0) return false;
    if(cursor.hasSelection()) { // взять выделенное в скобки
        const QString inside = cursor.selectedText();
        const int start = cursor.selectionStart();
        cursor.insertText(c + inside + close[index]);
        cursor.setPosition(start + 1);
        cursor.setPosition(start + 1 + int(inside.size()), QTextCursor::KeepAnchor);
        setTextCursor(cursor);
        return true;
    }
    // Перед словом пара мешала бы, а кавычка после буквы -- апостроф.
    if(next.isLetterOrNumber() || next == u'_' || next == u'$') return false;
    const QChar previous = cursor.position() ? document()->characterAt(cursor.position() - 1) : QChar{};
    if(quote && (previous.isLetterOrNumber() || previous == c || previous == u'\\')) return false;
    // В комментарии и строке парных не ставим.
    const QString before = cursor.block().text().first(cursor.positionInBlock());
    if(!lineComment_.isEmpty() && before.contains(lineComment_)) return false;
    if(before.count(u'"') % 2 || before.count(u'\'') % 2) return false;
    cursor.insertText(QString{c} + close[index]);
    cursor.movePosition(QTextCursor::Left);
    setTextCursor(cursor);
    return true;
}

#include "moc_codeeditor.cpp"
