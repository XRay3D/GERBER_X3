// Редактор текста: клавиши, отступы, скобки, поиск, точки останова -- и
// подсветка JavaScript.
#include "app.h"
#include "codeeditor.h"
#include "syntaxhighlighter.h"

#include <QLineEdit>
#include <QStandardPaths>
#include <QTest>
#include <QTextLayout>

using namespace Qt::Literals;

class TestCodeEditor : public QObject {
    Q_OBJECT

    static void prepare(CodeEditor& editor, const QString& text, int position, int anchor = -1) {
        editor.setProgramming(true);
        editor.setLineComment(u"//"_s);
        editor.setPlainText(text);
        QTextCursor cursor = editor.textCursor();
        cursor.setPosition(anchor < 0 ? position : anchor);
        cursor.setPosition(position, anchor < 0 ? QTextCursor::MoveAnchor : QTextCursor::KeepAnchor);
        editor.setTextCursor(cursor);
    }

    // Куски строки, покрашенные этим цветом.
    static QStringList painted(const QTextBlock& block, GuiColors::Name color) {
        QStringList pieces;
        for(const auto& range: block.layout()->formats())
            if(range.format.foreground().color() == App::settings().guiColor(color)) pieces << block.text().sliced(range.start, range.length);
        return pieces;
    }

private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(u"GGEasyTest"_s);
        static App app; // цвета живут в нём
        // У ключевых слов и команд M цвет по умолчанию один -- для проверки развести.
        App::settings().guiColor(GuiColors::SyntaxKeyword) = Qt::blue;
        App::settings().guiColor(GuiColors::SyntaxString) = Qt::red;
        App::settings().guiColor(GuiColors::SyntaxApi) = Qt::cyan;
    }

    void newLineIndents() {
        CodeEditor editor;
        prepare(editor, u"    if(x) {}"_s, 10);
        QTest::keyClick(&editor, Qt::Key_Return); // перед скобкой
        QCOMPARE(editor.toPlainText(), u"    if(x) \n    {}"_s);
        prepare(editor, u"    if(x) {}"_s, 11);
        editor.moveCursor(QTextCursor::End);
        editor.moveCursor(QTextCursor::Left);
        QTest::keyClick(&editor, Qt::Key_Return);
        QCOMPARE(editor.toPlainText(), u"    if(x) {\n        \n    }"_s);
        QCOMPARE(editor.currentLine(), 1);
        QCOMPARE(editor.textCursor().positionInBlock(), 8);
        editor.undo();
        QCOMPARE(editor.toPlainText(), u"    if(x) {}"_s);
    }

    void pairs() {
        CodeEditor editor;
        prepare(editor, {}, 0);
        QTest::keyClicks(&editor, u"f(\"a"_s);
        QCOMPARE(editor.toPlainText(), u"f(\"a\")"_s);
        QTest::keyClicks(&editor, u"\")"_s); // перешагнуть
        QCOMPARE(editor.toPlainText(), u"f(\"a\")"_s);
        QCOMPARE(editor.textCursor().position(), 6);
        prepare(editor, u"abc"_s, 0);
        QTest::keyClicks(&editor, u"("_s); // перед словом пары нет
        QCOMPARE(editor.toPlainText(), u"(abc"_s);
        prepare(editor, u"abc"_s, 3, 0);
        QTest::keyClicks(&editor, u"["_s);
        QCOMPARE(editor.toPlainText(), u"[abc]"_s);
        prepare(editor, u"()"_s, 1);
        QTest::keyClick(&editor, Qt::Key_Backspace);
        QCOMPARE(editor.toPlainText(), QString{});
        prepare(editor, u"// don"_s, 6);
        QTest::keyClicks(&editor, u"'t ("_s);
        QCOMPARE(editor.toPlainText(), u"// don't ("_s);
    }

    void commentAndIndent() {
        CodeEditor editor;
        const QString text = u"a\n    b\n\nc"_s;
        prepare(editor, text, int(text.size()), 0);
        QTest::keyClick(&editor, Qt::Key_Slash, Qt::ControlModifier);
        QCOMPARE(editor.toPlainText(), u"// a\n    // b\n\n// c"_s);
        editor.selectAll();
        QTest::keyClick(&editor, Qt::Key_Slash, Qt::ControlModifier);
        QCOMPARE(editor.toPlainText(), text);
        editor.selectAll();
        QTest::keyClick(&editor, Qt::Key_Tab);
        QCOMPARE(editor.toPlainText(), u"    a\n        b\n\n    c"_s);
        editor.selectAll();
        QTest::keyClick(&editor, Qt::Key_Backtab);
        QCOMPARE(editor.toPlainText(), text);
        // Только чтение -- ничего не меняется.
        editor.setReadOnly(true);
        QTest::keyClick(&editor, Qt::Key_Slash, Qt::ControlModifier);
        QCOMPARE(editor.toPlainText(), text);
    }

    void findReplace() {
        CodeEditor editor;
        prepare(editor, u"foo Foo\nbar foo"_s, 0);
        editor.resize(600, 300);
        editor.show();
        editor.showFind(true);
        const auto fields = editor.findChildren<QLineEdit*>();
        QCOMPARE(fields.size(), 2);
        QTest::keyClicks(fields[0], u"foo"_s);
        QCOMPARE(editor.textCursor().selectionStart(), 0);
        QTest::keyClick(fields[0], Qt::Key_Return);
        QCOMPARE(editor.textCursor().selectionStart(), 4);
        QTest::keyClick(fields[0], Qt::Key_Return);
        QCOMPARE(editor.currentLine(), 1);
        QTest::keyClick(fields[0], Qt::Key_Return); // по кругу
        QCOMPARE(editor.textCursor().selectionStart(), 0);
        QTest::keyClicks(fields[1], u"x"_s);
        QTest::keyClick(fields[1], Qt::Key_Return);
        QCOMPARE(editor.toPlainText(), u"x Foo\nbar foo"_s);
        QTest::keyClick(fields[0], Qt::Key_Escape);
        QVERIFY(!fields[0]->isVisible());
    }

    void breakpointsFollowText() {
        CodeEditor editor;
        prepare(editor, u"a\nb\nc"_s, 0);
        editor.setBreakpointsEnabled(true);
        editor.setBreakpoints({1});
        QTest::keyClick(&editor, Qt::Key_Return); // строка сверху
        QCOMPARE(editor.breakpoints(), QSet<int>{2});
        QTest::keyClick(&editor, Qt::Key_F9);
        QCOMPARE(editor.breakpoints(), (QSet<int>{1, 2}));
    }

    void replaceKeepsPlace() {
        CodeEditor editor;
        prepare(editor, u"one\ntwo\nthree"_s, 6);
        editor.replaceText(u"1\n22222\n3"_s);
        QCOMPARE(editor.currentLine(), 1);
        QCOMPARE(editor.textCursor().positionInBlock(), 2);
        editor.replaceText(u"1"_s);
        QCOMPARE(editor.currentLine(), 0);
    }

    void javaScript() {
        QTextDocument document;
        SyntaxHighlighter highlighter{&document, SyntaxHighlighter::JavaScript};
        highlighter.setApiNames({u"file"_s});
        document.setPlainText(u"let a = file.name / 2 + b.of / 3; // file\n"
                              "x = y.match(/\"\\/[/]/g) + 'let\\'s' + 0x1F;\n"
                              "/* let\n"
                              "let */ return `${a}\n"
                              "let` + 1.5e-3"_s);
        highlighter.rehighlight();
        auto line = [&](int number) { return document.findBlockByNumber(number); };
        QCOMPARE(painted(line(0), GuiColors::SyntaxKeyword), QStringList{u"let"_s});
        QCOMPARE(painted(line(0), GuiColors::SyntaxApi), QStringList{u"file"_s});
        QCOMPARE(painted(line(0), GuiColors::SyntaxNumber), (QStringList{u"2"_s, u"3"_s}));
        QCOMPARE(painted(line(0), GuiColors::SyntaxComment), QStringList{u"// file"_s});
        QCOMPARE(painted(line(1), GuiColors::SyntaxString), (QStringList{u"/\"\\/[/]/g"_s, u"'let\\'s'"_s}));
        QCOMPARE(painted(line(1), GuiColors::SyntaxNumber), QStringList{u"0x1F"_s});
        QCOMPARE(painted(line(2), GuiColors::SyntaxComment), QStringList{u"/* let"_s});
        QCOMPARE(painted(line(3), GuiColors::SyntaxKeyword), QStringList{u"return"_s});
        QCOMPARE(painted(line(4), GuiColors::SyntaxString), QStringList{u"let`"_s});
        QCOMPARE(painted(line(4), GuiColors::SyntaxNumber), QStringList{u"1.5e-3"_s});
    }
};

QTEST_MAIN(TestCodeEditor)
#include "test_codeeditor.moc"
