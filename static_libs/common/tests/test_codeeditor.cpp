// Редактор текста: клавиши, отступы, скобки, поиск, точки останова -- и
// подсветка и форматирование JavaScript.
#include "app.h"
#include "codeeditor.h"
#include "scriptformat.h"
#include "syntaxhighlighter.h"

#include <QDirIterator>
#include <QLineEdit>
#include <QRegularExpression>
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
        App::settings().guiColor(GuiColors::SyntaxFunction) = Qt::yellow;
        App::settings().guiColor(GuiColors::SyntaxField) = Qt::magenta;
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

    // Форматирование меняет одни пробелы: курсор и точки -- у своего кода.
    void respaceKeepsPlace() {
        CodeEditor editor;
        const QString text = u"\n\nif(a){\nb=c;\n\n\n\nd;\n}\n\n"_s, neat = u"if (a) {\n    b = c;\n\n    d;\n}\n"_s;
        const int place = int(text.indexOf(u'c'));
        prepare(editor, text, place + 1, place);
        editor.setBreakpointsEnabled(true);
        editor.setBreakpoints({2, 3, 7});
        const auto result = ScriptApi::format(text);
        QVERIFY(result);
        const int all = std::numeric_limits<int>::max();
        CodeEditor::respace(*editor.document(), result->lines, result->superfluous, 0, all);
        QCOMPARE(editor.toPlainText(), neat);
        QCOMPARE(editor.textCursor().selectedText(), u"c"_s);
        QCOMPARE(editor.breakpoints(), (QSet<int>{0, 1, 3}));
        editor.undo(); // одним шагом
        QCOMPARE(editor.toPlainText(), text);
        // Только выбранные строки.
        CodeEditor::respace(*editor.document(), result->lines, result->superfluous, 3, 4);
        QCOMPARE(editor.toPlainText(), u"\n\nif(a){\n    b = c;\n\n\n\nd;\n}\n\n"_s);
        // Уже ровный текст правкой не считается.
        editor.setPlainText(neat);
        editor.document()->setModified(false);
        const auto same = ScriptApi::format(neat);
        CodeEditor::respace(*editor.document(), same->lines, same->superfluous, 0, all);
        QVERIFY(!editor.document()->isModified() && !editor.document()->isUndoAvailable());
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

    void javaScriptNames() {
        QTextDocument document;
        SyntaxHighlighter highlighter{&document, SyntaxHighlighter::JavaScript};
        highlighter.setApiNames({u"file"_s});
        document.setPlainText(u"function cut(a) { return a.points.map(b) + Math.max (a.r, f); }\n"
                              "var x = { size: 1, default: 2, header: function(ctx) {}, go: (a, b) => a };\n"
                              "default: y = a ? b : c; [...file];\n"
                              "`a ${file.name + f(1)} b ${2}`; z\n"
                              "tail: g => g"_s);
        highlighter.rehighlight();
        auto line = [&](int number) { return document.findBlockByNumber(number); };
        QCOMPARE(painted(line(0), GuiColors::SyntaxFunction), (QStringList{u"cut"_s, u"map"_s, u"max"_s}));
        QCOMPARE(painted(line(0), GuiColors::SyntaxField), (QStringList{u"points"_s, u"r"_s}));
        QCOMPARE(painted(line(0), GuiColors::SyntaxApi), QStringList{u"Math"_s});
        QCOMPARE(painted(line(1), GuiColors::SyntaxField), (QStringList{u"size"_s, u"default"_s}));
        QCOMPARE(painted(line(1), GuiColors::SyntaxFunction), (QStringList{u"header"_s, u"go"_s}));
        QCOMPARE(painted(line(1), GuiColors::SyntaxKeyword), (QStringList{u"var"_s, u"function"_s}));
        QCOMPARE(painted(line(2), GuiColors::SyntaxKeyword), QStringList{u"default"_s});
        QCOMPARE(painted(line(2), GuiColors::SyntaxField), QStringList{});
        QCOMPARE(painted(line(2), GuiColors::SyntaxApi), QStringList{u"file"_s});
        QCOMPARE(painted(line(3), GuiColors::SyntaxString), (QStringList{u"`a "_s, u" b "_s, u"`"_s}));
        QCOMPARE(painted(line(3), GuiColors::SyntaxApi), QStringList{u"file"_s});
        QCOMPARE(painted(line(3), GuiColors::SyntaxFunction), QStringList{u"f"_s});
        QCOMPARE(painted(line(4), GuiColors::SyntaxFunction), QStringList{u"tail"_s});
    }

    static QStringList shippedScripts() {
        QStringList files;
        for(const QString folder: {u"plugins/gcode/scripts"_s, u"plugins/shape/script/scripts"_s, u"examples"_s})
            for(QDirIterator it{QStringLiteral(SOURCE_ROOT "/") + folder, {u"*.js"_s}, QDir::Files, QDirIterator::Subdirectories}; it.hasNext();) files << it.next();
        return files;
    }
    static QString textOf(const QString& path) {
        QFile file{path};
        return file.open(QFile::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString{};
    }
    static QString formatted(const QString& text) {
        const auto result = ScriptApi::format(text);
        return result ? result->text() : u"<не форматируется>"_s;
    }

    // Скрипты программы уже отформатированы, и форматирование их не трогает.
    void formatKeepsShipped() {
        const QStringList files = shippedScripts();
        QVERIFY(files.size() > 40);
        QStringList changed;
        for(const QString& path: files) {
            const QString before = textOf(path), after = formatted(before);
            if(before == after) continue;
            const QStringList a = before.split(u'\n'), b = after.split(u'\n');
            int line{};
            while(line < a.size() && line < b.size() && a[line] == b[line]) ++line;
            changed << u"%1:%2\n  было  |%3|\n  стало |%4|"_s.arg(path).arg(line + 1).arg(a.value(line), b.value(line));
        }
        QVERIFY2(changed.isEmpty(), qPrintable(changed.join(u'\n')));
    }

    // Испорченные отступы и пробелы: строки кода возвращаются на место, второй
    // раз менять уже нечего.
    void formatRestoresShipped() {
        for(const QString& path: shippedScripts()) {
            const QString text = textOf(path);
            QStringList flat = text.split(u'\n'), deep = flat;
            for(int i{}; i < flat.size(); ++i) {
                flat[i] = flat[i].trimmed();
                deep[i] = QString(i % 3, u'\t') + flat[i] + QString(i % 2, u' ');
            }
            for(const QString& spoiled: {flat.join(u'\n'), deep.join(u"\n\n\n"_s)}) {
                const QString once = formatted(spoiled);
                QVERIFY2(!once.contains(u'\t') && !once.startsWith(u'<'), qPrintable(path));
                QCOMPARE(formatted(once), once);
            }
            // Без отступов форма блоков видна по скобкам; продолжения строк свой сдвиг потеряли.
            const QStringList lines = formatted(flat.join(u'\n')).split(u'\n'), was = text.split(u'\n');
            static const QRegularExpression whole{uR"(^\s*(var|if|for|function|return|file|emit|\}).*[;{}]$)"_s};
            QCOMPARE(lines.size(), was.size());
            for(int i{}; i < was.size(); ++i)
                if(whole.match(was[i]).hasMatch()) QVERIFY2(lines[i] == was[i], qPrintable(u"%1:%2\n|%3|\n|%4|"_s.arg(path).arg(i + 1).arg(was[i], lines[i])));
        }
    }

    void format_data() {
        QTest::addColumn<QString>("before");
        QTest::addColumn<QString>("after");
        auto row = [](const char* name, const QString& before, const QString& after) { QTest::newRow(name) << before << after; };
        row("operators", u"var a=1+2*-b,c=!d&&e||f?g:-h ;"_s, u"var a = 1 + 2 * -b, c = !d && e || f ? g : -h;"_s);
        row("signs", u"a=b- -c+ +d;i ++;-- j;a>>>=2;a  **  b;x=a++ +b;"_s, u"a = b - -c + +d; i++; --j; a >>>= 2; a ** b; x = a++ + b;"_s);
        row("calls", u"f ( a,b )[ 0 ] . c( );new Foo( 1 );if(a){b( )}"_s, u"f(a, b)[0].c(); new Foo(1); if (a) { b() }"_s);
        row("objects", u"x={a:1,'b':[ 1,2 ],c:{},default:d?e:f};"_s, u"x = { a: 1, 'b': [1, 2], c: {}, default: d ? e : f };"_s);
        row("functions", u"var f=function(a){return a};var g=(a,b)=>a*b;function  h (x){}"_s, u"var f = function(a) { return a }; var g = (a, b) => a * b; function h(x) {}"_s);
        row("spread", u"f(... a);x=a?.b?. [0]??c;"_s, u"f(...a); x = a?.b?.[0] ?? c;"_s);
        row("regexp", u"if(a)/x  y/g.test(b);c=d/2/e;return/a b/;"_s, u"if (a) /x  y/g.test(b); c = d / 2 / e; return /a b/;"_s);
        row("strings", u"a='x  y'+\"1 ,2\"+`a  ${ b+c }  d`;"_s, u"a = 'x  y' + \"1 ,2\" + `a  ${ b+c }  d`;"_s);
        row("numbers", u"a=1.5e-3-0x1e-5;b=.5;"_s, u"a = 1.5e-3 - 0x1e - 5; b = .5;"_s);
        row("for", u"for(var i=0;i<n;++i)for(;;);"_s, u"for (var i = 0; i < n; ++i) for (;;);"_s);
        row("braceless", u"for(a in b)\nif(c)\nd()\nelse if(e)\nf()\nelse\ng()\nh()"_s,
            u"for (a in b)\n    if (c)\n        d()\n    else if (e)\n        f()\n    else\n        g()\nh()"_s);
        row("else", u"if(a){\nb;\n}else{\n// c\n}\ndo{\nd;\n}while(e);\nf;"_s, u"if (a) {\n    b;\n} else {\n    // c\n}\ndo {\n    d;\n} while (e);\nf;"_s);
        row("condition", u"{\nif(a\n    || b) {\nc;\n}\nd(function (e,\n    f) {\ng;\n});\n}"_s, u"{\n    if (a\n        || b) {\n        c;\n    }\n    d(function (e,\n        f) {\n        g;\n    });\n}"_s);
        row("same line", u"function a() { if(b){\nc;\n} }"_s, u"function a() { if (b) {\n    c;\n} }"_s);
        row("switch", u"switch(a){\ncase 1:\nb;\nbreak;\ndefault:\nc;\n}"_s, u"switch (a) {\ncase 1:\n    b;\n    break;\ndefault:\n    c;\n}"_s);
        row("try", u"try{\na;\n}catch(e){\nb;\n}finally{\nc;\n}"_s, u"try {\n    a;\n} catch (e) {\n    b;\n} finally {\n    c;\n}"_s);
        row("chain", u"  var a = b\n    .map(c)\n    .d();\n e"_s, u"var a = b\n  .map(c)\n  .d();\ne"_s);
        row("callback", u"a.forEach(function (b) {\nc({\nd: 1,\ne: 2\n});\n}, 5);"_s, u"a.forEach(function (b) {\n    c({\n        d: 1,\n        e: 2\n    });\n}, 5);"_s);
        row("list", u"var a = [\n1, 2,\n3\n];"_s, u"var a = [\n    1, 2,\n    3\n];"_s);
        row("allman", u"function a()\n{\nif(b)\n{\nc;\n}\n}"_s, u"function a()\n{\n    if (b)\n    {\n        c;\n    }\n}"_s);
        row("comments", u"a;// b\n/* c\n   d */\n{\ne; /* f */ g;\n// h\n}"_s, u"a; // b\n/* c\n   d */\n{\n    e; /* f */ g;\n    // h\n}"_s);
        row("columns", u"var a   =1;\nvar bcd =22;\n\nvar e   = 3;"_s, u"var a   = 1;\nvar bcd = 22;\n\nvar e = 3;"_s);
        row("notes", u"a=1;   // x\nbb=2;  // y\n       // z\n"_s, u"a = 1;  // x\nbb = 2; // y\n        // z\n"_s);
        row("blank", u"\n\na;  \n\n\n\nb;\n\n\n"_s, u"a;\n\nb;\n"_s);
        row("template", u"if(a){\nb=`\n  c\n\n\n d`;\ne;\n}"_s, u"if (a) {\n    b = `\n  c\n\n\n d`;\n    e;\n}"_s);
        row("broken", u"f(a;"_s, u"<не форматируется>"_s);
        row("empty", {}, {});
    }
    void format() {
        QFETCH(const QString, before);
        QFETCH(const QString, after);
        QCOMPARE(formatted(before), after);
        if(!after.startsWith(u'<')) QCOMPARE(formatted(after), after);
    }
};

QTEST_MAIN(TestCodeEditor)
#include "test_codeeditor.moc"
