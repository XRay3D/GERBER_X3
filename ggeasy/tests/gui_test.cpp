// Проверка окон изнутри программы, см. CMakeLists.txt. Что проверять, говорит
// переменная GUI_TEST; первая же ошибка завершает программу с кодом 1.
#include "app.h"
#include "codeeditor.h"
#include "ft_model.h"
#include "ft_view.h"
#include "gc_file.h"
#include "gc_programdialog.h"
#include "gi_point.h"
#include "graphicsview.h"
#include "helpregistry.h"
#include "jsdebugger.h"
#include "paths.h"
#include "project.h"
#include "scriptapi.h"
#include "scripteditor.h"
#include "settingsdialog.h"
#include "shapepluginin.h"
#include "tool_selectorform.h"

#include <QtTest>
#include <QtWidgets>
#include <cstdio>

using namespace Qt::Literals;

namespace {

void say(const QString& text) {
    std::fprintf(stdout, "GUI: %s\n", qPrintable(text));
    std::fflush(stdout);
}

[[noreturn]] void fail(const QString& text, int line) {
    say(u"FAIL gui_test.cpp:%1: %2"_s.arg(line).arg(text));
    std::_Exit(1);
}

#define CHECK(condition) \
    do { \
        if(!(condition)) fail(QStringLiteral(#condition), __LINE__); \
    } while(false)

// Ждать, пока условие не выполнится.
#define WAIT(condition) \
    do { \
        if(!QTest::qWaitFor([&] { return bool(condition); }, 20'000)) fail(QStringLiteral("no wait: " #condition), __LINE__); \
    } while(false)

template <typename T>
T* window() {
    for(QWidget* widget: QApplication::topLevelWidgets())
        if(auto* found = dynamic_cast<T*>(widget); found && found->isVisible()) return found;
    return nullptr;
}

QAbstractButton* button(QWidget* parent, const QString& text) {
    for(auto* item: parent->findChildren<QAbstractButton*>())
        if(item->text().remove(u'&') == text && item->isVisibleTo(parent)) return item;
    return nullptr;
}

// Ответить на следующий вопрос этой кнопкой: вопрос крутит свой цикл событий.
void answer(const QString& text) {
    auto* timer = new QTimer{qApp};
    QObject::connect(timer, &QTimer::timeout, timer, [timer, text] {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if(!box) return;
        timer->deleteLater();
        auto* press = button(box, text);
        if(!press) fail(u"no button "_s + text + u" in: "_s + box->text(), __LINE__);
        press->click();
    });
    timer->start(50);
}

GCode::File* program(const QString& name) {
    for(auto* file: App::project().files<GCode::File>())
        if(file->programName() == name) return file;
    return nullptr;
}

QString treeText(GCode::File* file) { return file->node()->index(0).data().toString(); }

QByteArray fileText(const QString& path) {
    QFile file{path};
    return file.open(QFile::ReadOnly) ? file.readAll() : QByteArray{};
}

const QString out = qEnvironmentVariable("GUI_TEST_OUT");

////////////////////////////////////////////////////////////////////////////////
// Правка УП в окне просмотра

void testProgram() {
    auto* file = program(u"one"_s);
    CHECK(file && !file->isTextEdited());
    const QString calculated = file->lines2();
    auto* dialog = GCode::Dialog::showFor(file->id(), calculated, file->name(), nullptr);
    auto* text = dialog->findChild<CodeEditor*>();
    CHECK(text && text->toPlainText() == calculated && text->isReadOnly());
    QTest::keyClicks(text, u"G0"_s); // только чтение
    CHECK(text->toPlainText() == calculated);

    // Правка сразу у файла, отмена всего -- правки нет.
    auto* edit = button(dialog, u"Edit"_s);
    CHECK(edit);
    edit->click();
    text->goTo(5);
    QTest::keyClicks(text, u"G4 P1"_s);
    QTest::keyClick(text, Qt::Key_Return);
    CHECK(file->isTextEdited() && !file->isTextStale());
    WAIT(file->lines2() == text->toPlainText());
    CHECK(file->lines().at(5) == u"G4 P1");
    CHECK(treeText(file).endsWith(u"[edited]"));
    CHECK(App::project().isModified());
    while(text->document()->isUndoAvailable()) text->undo();
    WAIT(!file->isTextEdited());
    CHECK(file->lines2() == calculated && !treeText(file).contains(u'['));

    dialog->resize(1300, 600);
    dialog->grab().save(out + u"/program.png"_s);

    // Правка переживает пересборку, а смена нуля делает её устаревшей.
    text->goTo(5);
    QTest::keyClicks(text, u"G4 P2"_s);
    QTest::keyClick(text, Qt::Key_Return);
    WAIT(file->lines().at(5) == u"G4 P2");
    const QString edited = file->lines2();
    GCode::regenerateGCodeFiles();
    CHECK(file->lines2() == edited && !file->isTextStale());
    const QPointF zero = App::zero().pos();
    App::zero().setPos(zero + QPointF{1, 1});
    GCode::regenerateGCodeFiles();
    CHECK(file->lines2() == edited && file->isTextStale());
    CHECK(treeText(file).endsWith(u"[outdated edit]"));
    CHECK(button(dialog, u"Keep"_s));
    CHECK(!file->save(out + u"/stale.nc"_s) && !QFile::exists(out + u"/stale.nc"_s));
    App::zero().setPos(zero);
    GCode::regenerateGCodeFiles();
    CHECK(!file->isTextStale() && !button(dialog, u"Keep"_s));

    // Записывается правленый текст; имя файла правку не старит.
    const QString label = file->name();
    CHECK(file->save(out + u"/edited.nc"_s));
    CHECK(fileText(out + u"/edited.nc"_s).contains("\nG4 P2\n"));
    GCode::regenerateGCodeFiles();
    CHECK(!file->isTextStale());
    file->setFileName(label); // имя -- в комментарии расчётного текста

    // «Оставить» при новых настройках.
    App::zero().setPos(zero + QPointF{1, 1});
    GCode::regenerateGCodeFiles();
    button(dialog, u"Keep"_s)->click();
    CHECK(file->isTextEdited() && !file->isTextStale() && file->lines2() == edited);
    App::zero().setPos(zero);
    GCode::regenerateGCodeFiles();
    CHECK(file->isTextStale());

    // Вопрос перед записью: как есть и расчётный.
    answer(u"Save as Is"_s);
    CHECK(GCode::Dialog::resolveStale(*file, dialog) && file->isTextEdited());
    answer(u"Cancel"_s);
    CHECK(!GCode::Dialog::resolveStale(*file, dialog));

    // Проект хранит правку вместе с её состоянием.
    CHECK(App::project().save(out + u"/edited.g2g"_s));
    answer(u"Take the Calculated"_s);
    CHECK(GCode::Dialog::resolveStale(*file, dialog));
    CHECK(!file->isTextEdited() && file->lines2() == calculated && text->toPlainText() == calculated);
    App::project().setModified(false);
    answer(u"OK"_s); // закрыть прежний
    emit App::grView().fileDroped(out + u"/edited.g2g"_s);
    WAIT(program(u"one"_s) && program(u"one"_s)->isTextEdited());
    file = program(u"one"_s);
    CHECK(file->lines2() == edited && file->isTextStale());
    CHECK(!program(u"two"_s)->isTextEdited());
    file->revertEditedText();
    CHECK(file->lines2() == calculated);
}

////////////////////////////////////////////////////////////////////////////////
// Подсказки по API скриптов

// В тексте курсор обозначен чертой.
struct Place {
    QString text;
    int position;
    ScriptApi::Script script;
    Place(const QString& kind, QString marked)
        : text{QString{marked}.remove(u'|')}
        , position{int(marked.indexOf(u'|'))}
        , script{*ScriptApi::kind(kind), text, commonOf(kind)} { }
    static QString commonOf(const QString& kind) {
        const QString common = ScriptApi::kind(kind)->common;
        return common.isEmpty() ? QString{} : QString::fromUtf8(fileText(Paths::scripts() + u'/' + common));
    }
    QStringList names() const {
        QStringList names;
        for(const auto& item: script.complete(position).items) names << item.name;
        return names;
    }
    QString type() const { // тип имени под чертой
        const auto member = script.at(position);
        return member ? member->type : QString{};
    }
    QString hint() const {
        const auto hint = script.hint(position);
        return hint ? hint->function.signature + u" #"_s + QString::number(hint->argument) : QString{};
    }
};

void testScriptApi() {
    // Всё, что даёт программа, описано в справке, и наоборот.
    QStringList problems;
    auto& help = Help::Registry::instance();
    const QString language = help.language();
    for(const QString& code: {u"ru"_s, u"en"_s}) {
        help.setLanguage(code);
        for(const auto& kind: ScriptApi::kinds())
            for(const QString& problem: ScriptApi::problems(*kind)) problems << code + u' ' + problem;
    }
    help.setLanguage(language);
    for(const QString& problem: problems) say(problem);
    CHECK(problems.isEmpty());
    CHECK(ScriptApi::kinds().size() == 5);

    // Тип выражения -- по тому, что в нём есть.
    auto typeIs = [](const char* kind, const QString& text, const QString& type) {
        const Place place{QString::fromLatin1(kind), text};
        if(place.type() != type) fail(u"%1: %2, not %3"_s.arg(text, place.type(), type), __LINE__);
    };
    const QString build = u"function build(p, tp) { %1 }"_s;
    typeIs("toolpaths", build.arg(u"var a = tp.source().offset(tp.tool.diameter); a|"_s), u"Region"_s);
    typeIs("toolpaths", build.arg(u"var a = tp.source().offset(2).contours().order(); a|"_s), u"Lines"_s);
    typeIs("toolpaths", build.arg(u"tp.source().bodies().forEach(function (body) { body| });"_s), u"Region"_s);
    typeIs("toolpaths", build.arg(u"tp.open().map(function (path) { path.points.forEach(function (v) { v| }); return path; });"_s), u"Point"_s);
    typeIs("toolpaths", build.arg(u"tp.open().map(path => path.bounds|);"_s), u"Bounds"_s);
    typeIs("toolpaths", build.arg(u"var out = []; out.push({ x: 1, y: 'a' }); out.forEach(function (o) { o.y| });"_s), u"string"_s);
    typeIs("toolpaths", build.arg(u"var i = 0; for (var body of tp.source().bodies()) body|;"_s), u"Region"_s);
    typeIs("toolpaths", build.arg(u"helper(tp.open(), p); } function helper(what, p) { return what|;"_s), u"Lines"_s);
    typeIs("toolpaths", u"function area(t) { return t.source().area; } function build(p, tp) { var x = area(tp); x| }"_s, u"number"_s);
    typeIs("toolpaths", u"function adjust(p, tool) { tool| }"_s, u"Tool"_s);
    typeIs("hooks", u"function loops(lines, p, tp) { lines| }"_s, u"Lines"_s);
    typeIs("hooks", u"function passes(groups, p, tp) { return groups.map(function (g) { return g|; }); }"_s, u"Lines"_s);
    typeIs("generate", u"function generate(file) { var pathss = file.getToolPaths(0, 0); var start = pathss[0][1][0]; start| }"_s, u"Vertex"_s);
    typeIs("generate", u"function generate(file) { var ext = file.ext; var piece = ext.chain(0, 0)[1]; piece.bridge| }"_s, u"bool"_s);
    typeIs("generate", u"function generate(file) { file.properties.home| }"_s, u"Point"_s);
    typeIs("posts", u"var post = { header: function(ctx) { ctx.tool.note| } };"_s, u"string"_s);
    typeIs("posts", u"var post = { drill: (ctx, holes) => holes.points[0].x| };"_s, u"string"_s);
    typeIs("shapes", u"function build(p, sh) { var pl = sh.begin(0, 0); pl.lineTo(1, 1).arcTo|(1, 2, 1); }"_s, u"Builder"_s);

    // Список: то, что есть у этого значения, и ничего чужого.
    Place region{u"toolpaths"_s, build.arg(u"tp.source().off|"_s)};
    CHECK(region.names().contains(u"offset") && region.names().contains(u"contours") && !region.names().contains(u"order"));
    CHECK(region.script.complete(region.position).start == region.position - 3);
    CHECK(Place(u"toolpaths"_s, build.arg(u"tp.source().offset(1).contours().|"_s)).names().contains(u"order"));
    CHECK(Place(u"toolpaths"_s, build.arg(u"tp\n        .source().|\n    var x = 1;"_s)).names().contains(u"offset"));
    // Недописанное посередине текста.
    CHECK(Place(u"toolpaths"_s, build.arg(u"var c = tp.source(); if (c.|\n    tp.cut(c);"_s)).names().contains(u"offset"));
    CHECK(Place(u"toolpaths"_s, build.arg(u"var s = \"tp.|\";"_s)).names().isEmpty());
    CHECK(Place(u"toolpaths"_s, build.arg(u"// tp.|"_s)).names().isEmpty());
    CHECK(Place(u"toolpaths"_s, build.arg(u"var x = 12.|"_s)).names().isEmpty());
    // Свои параметры скрипта и имена вокруг.
    const QString options = u"var options = [ { name: 'walls', type: 'choice', values: ['a', 'b'], label: { en: 'Walls', ru: 'Стенки' } }, { group: 'More', options: [ { name: 'angle', type: 'number' } ] } ];\n"_s;
    CHECK(Place(u"toolpaths"_s, options + build.arg(u"p.|"_s)).names() == QStringList({u"angle"_s, u"walls"_s}));
    typeIs("toolpaths", options + build.arg(u"p.walls|"_s), u"string"_s);
    CHECK(Place(u"posts"_s, u"var post = { options: [ { name: 'pause', type: 'number' } ], header: function(ctx) { return ctx.options.|; } };"_s).names() == QStringList{u"pause"_s});
    CHECK(Place(u"shapes"_s, u"var params = { teeth: { value: 20, min: 4 }, bore: 6 };\nfunction build(p, sh) { p.| }"_s).names() == QStringList({u"bore"_s, u"teeth"_s}));
    const QStringList around = Place(u"toolpaths"_s, u"var limit = 1; function other() { var hidden; } "_s + build.arg(u"var near = 2; |"_s)).names();
    for(const auto& name: {u"limit"_s, u"other"_s, u"build"_s, u"near"_s, u"p"_s, u"tp"_s, u"Math"_s, u"return"_s}) CHECK(around.contains(name));
    CHECK(!around.contains(u"hidden"));
    CHECK(Place(u"generate"_s, u"function generate(file) { | }"_s).names().contains(u"forEachTile"));
    // Поля описаний -- кроме уже названных.
    const QStringList fields = Place(u"toolpaths"_s, u"var options = [ { name: 'a', type: 'bool', | } ];"_s).names();
    CHECK(fields.contains(u"label") && !fields.contains(u"name") && !fields.contains(u"tp"));
    CHECK(Place(u"posts"_s, u"var post = { name: 'x', | };"_s).names().contains(u"header"));
    CHECK(Place(u"shapes"_s, u"var params = { a: { | } };"_s).names().contains(u"decimals"));

    // Подпись функции и который параметр набирают.
    CHECK(Place(u"toolpaths"_s, build.arg(u"tp.source().loops(1, |"_s)).hint() == u"loops(step, limit, base) #1");
    CHECK(Place(u"toolpaths"_s, build.arg(u"tp.cut(tp.source().contours().order(), |)"_s)).hint() == u"cut(lines, depth) #1");
    CHECK(Place(u"toolpaths"_s, build.arg(u"tp.offset(|)"_s)).hint() == u"offset(region, delta) #0");
    CHECK(Place(u"generate"_s, u"function generate(file) { depthsOf(1, |) }"_s).hint() == u"depthsOf(depths, i) #1");
    CHECK(Place(u"toolpaths"_s, build.arg(u"var a = [1, |"_s)).hint().isEmpty());

    // Ошибка синтаксиса -- на своей строке; встроенные скрипты без ошибок.
    CHECK(!ScriptApi::syntaxError(u"var a = 1;\nfunction f() { return a; }\n"_s));
    const auto error = ScriptApi::syntaxError(u"var a = 1;\nvar b = ;\nvar c;"_s);
    CHECK(error && error->line == 1 && !error->text.isEmpty());
    int scripts{};
    QDirIterator it{Paths::scripts(), {u"*.js"_s}, QDir::Files, QDirIterator::Subdirectories};
    while(it.hasNext()) {
        const QString path = it.next(), text = QString::fromUtf8(fileText(path));
        const auto* kind = ScriptApi::kindOf(path);
        CHECK(kind);
        if(const auto wrong = ScriptApi::syntaxError(text)) fail(path + u':' + QString::number(wrong->line + 1) + u' ' + wrong->text, __LINE__);
        if(const QString wrong = kind->check(path); !wrong.isEmpty()) fail(path + u": "_s + wrong, __LINE__);
        // В любом месте любого скрипта разбор кончается, и быстро.
        const ScriptApi::Script script{*kind, text, Place::commonOf(kind->id)};
        for(int position{}; position < text.size(); position += 97) script.complete(position), script.hint(position), script.at(position);
        // Сам себя новый скрипт тоже проходит.
        CHECK(!ScriptApi::syntaxError(kind->sample));
        ++scripts;
    }
    say(u"%1 scripts"_s.arg(scripts));
    CHECK(scripts > 25);
}

////////////////////////////////////////////////////////////////////////////////
// Окно редактора скриптов

QTreeWidgetItem* scriptItem(ScriptEditor* window, const QString& path) {
    for(QTreeWidgetItemIterator it{window->findChild<QTreeWidget*>(u"scripts"_s)}; *it; ++it)
        if((*it)->data(0, Qt::UserRole).toString() == path) return *it;
    return nullptr;
}

QAction* scriptAction(ScriptEditor* window, const QString& text) {
    for(auto* action: window->findChild<QToolBar*>()->actions())
        if(action->text() == text) return action;
    fail(u"no action "_s + text, __LINE__);
}

// Заполнить следующее окно «Новый скрипт».
void answerNewScript(const QString& kind, const QString& name, const QString& shot = {}) {
    QTimer::singleShot(100, qApp, [=] {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        CHECK(dialog);
        auto* cbxKind = dialog->findChildren<QComboBox*>().constFirst();
        cbxKind->setCurrentIndex(cbxKind->findData(kind));
        auto* cbxName = dialog->findChild<QComboBox*>(u"cbxScriptName"_s);
        cbxName->setEditText(u"a/b"_s);
        auto* ok = dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
        CHECK(!ok->isEnabled());
        cbxName->setEditText(name);
        CHECK(ok->isEnabled());
        if(!shot.isEmpty()) dialog->grab().save(out + shot);
        ok->click();
    });
}

void testScriptEditor() {
    const QString scripts = Paths::scripts();
    const QString post = scripts + u"/posts/generic.js"_s, own = scripts + u"/toolpaths/mine.js"_s;
    auto* window = ScriptEditor::open(post);
    auto* text = window->editor();
    auto* popup = [&]() -> QAbstractItemView* {
        for(QWidget* widget: QApplication::allWidgets())
            if(widget->objectName() == u"scriptNames") return qobject_cast<QAbstractItemView*>(widget);
        return nullptr;
    }();
    CHECK(popup && window->currentPath() == post && !text->isReadOnly());
    CHECK(text->toPlainText().toUtf8() == fileText(post));
    CHECK(scriptItem(window, post)->text(1).isEmpty() && !scriptAction(window, u"Restore the Original"_s)->isEnabled());

    // Правка поста: на диске -- только после «Сохранить», а УП -- сразу за ней.
    auto* file = program(u"one"_s);
    App::project().setModified(false);
    const QString before = file->lines2();
    CHECK(before.contains(u"M30") || before.contains(u"M2"));
    text->goTo(0);
    text->replaceText(text->toPlainText() + u"\npost.footer = [\"M5\", \"M400\", \"M30\"];\n"_s, true);
    CHECK(scriptItem(window, post)->text(1) == u"not saved" && !fileText(post).contains("M400"));
    CHECK(window->windowTitle().startsWith(u"generic.js*"));
    scriptAction(window, u"Save"_s)->trigger();
    CHECK(fileText(post).contains("M400") && scriptItem(window, post)->text(1) == u"edited");
    CHECK(file->lines2().contains(u"M400"));

    // Ошибка: видна сразу, программа -- с ошибкой, исправили -- всё прежнее.
    auto* problem = window->findChild<QLabel*>(u"lblScriptProblem"_s);
    CHECK(!problem->isVisible());
    text->goTo(2);
    QTest::keyClicks(text, u"var = ;"_s);
    WAIT(problem->isVisible() && problem->text().contains(u"Line 3"));
    while(text->document()->isModified()) text->undo();
    WAIT(!problem->isVisible());
    CHECK(text->toPlainText().contains(u"M400"));

    // Вернуть исходный; прежний -- в копии.
    answer(u"Yes"_s);
    scriptAction(window, u"Restore the Original"_s)->trigger();
    CHECK(!fileText(post).contains("M400") && scriptItem(window, post)->text(1).isEmpty());
    CHECK(file->lines2() == before);
    bool kept{};
    for(QDirIterator it{scripts + u"/backup"_s, {u"generic.js*"_s}, QDir::Files, QDirIterator::Subdirectories}; it.hasNext();) kept |= fileText(it.next()).contains("M400");
    CHECK(kept);

    // Новый скрипт с автоподстановкой.
    answerNewScript(u"toolpaths"_s, u"mine"_s, u"/new-script.png"_s);
    scriptAction(window, u"New Script"_s)->trigger();
    CHECK(window->currentPath() == own && !QFile::exists(own) && scriptItem(window, own)->text(1) == u"not saved");
    text->selectAll();
    QTest::keyClick(text, Qt::Key_Delete);
    QTest::keyClicks(text, u"function build(p, tp) {"_s);
    QTest::keyClick(text, Qt::Key_Return);
    QTest::keyClicks(text, u"var a = tp.so"_s);
    CHECK(popup->isVisible() && popup->currentIndex().data().toString() == u"solid");
    QTest::keyClick(popup, Qt::Key_Down);
    window->grab().save(out + u"/editor.png"_s);
    popup->grab().save(out + u"/names.png"_s);
    while(popup->currentIndex().data().toString() != u"source") QTest::keyClick(popup, Qt::Key_Down);
    QTest::keyClick(popup, Qt::Key_Return);
    CHECK(!popup->isVisible() && text->toPlainText().contains(u"tp.source()"));
    QTest::keyClicks(text, u".offs"_s);
    CHECK(popup->isVisible());
    QTest::keyClick(popup, Qt::Key_Tab);
    QTest::keyClicks(text, u"2"_s);
    CHECK(text->toPlainText().contains(u"tp.source().offset(2)"));
    QTest::keyClicks(text, u").contours();"_s);
    QTest::keyClick(text, Qt::Key_Return);
    QTest::keyClicks(text, u"tp.cut"_s);
    QTest::keyClick(popup, Qt::Key_Escape);
    CHECK(!popup->isVisible());
    QTest::keyClicks(text, u"(a);"_s);
    CHECK(text->toPlainText() == u"function build(p, tp) {\n    var a = tp.source().offset(2).contours();\n    tp.cut(a);\n}");
    QTest::keyClick(text, Qt::Key_S, Qt::ControlModifier);
    if(!QFile::exists(own)) scriptAction(window, u"Save"_s)->trigger(); // без оконной системы сочетания молчат
    CHECK(fileText(own).contains("tp.cut(a);") && scriptItem(window, own)->text(1) == u"own");
    CHECK(!problem->isVisible());
    // Без build() обработки нет.
    text->replaceText(u"var a = 1;\n"_s, true);
    scriptAction(window, u"Save"_s)->trigger();
    CHECK(problem->isVisible() && problem->text().contains(u"build()"));

    // Изменили снаружи: без своих правок -- перечитать, со своими -- спросить.
    auto write = [](const QString& path, const QByteArray& data) {
        QFile file{path};
        CHECK(file.open(QFile::WriteOnly) && file.write(data) == data.size());
    };
    write(own, "function build(p, tp) { }\n");
    WAIT(text->toPlainText() == u"function build(p, tp) { }\n");
    CHECK(!text->document()->isModified());
    QTest::keyClicks(text, u"/"_s);
    answer(u"No"_s);
    write(own, "function build(p, tp) { return; }\n");
    QTest::qWait(700);
    CHECK(text->toPlainText().startsWith(u"/") || text->toPlainText().contains(u"/"));

    // Закрытие с несохранённым.
    answer(u"Cancel"_s);
    CHECK(!ScriptEditor::canClose() && window->isVisible());
    answer(u"Discard"_s);
    CHECK(ScriptEditor::canClose() && !window->isVisible());
    CHECK(fileText(own) == "function build(p, tp) { return; }\n");
    window = ScriptEditor::open(own);
    CHECK(text->toPlainText() == u"function build(p, tp) { return; }\n");
    answer(u"Yes"_s);
    scriptAction(window, u"Delete"_s)->trigger();
    CHECK(!QFile::exists(own) && !scriptItem(window, own) && window->currentPath().isEmpty());

    // Из модального окна настроек: редактор работает поверх него и переживает его.
    {
        SettingsDialog dialog;
        QTimer::singleShot(200, &dialog, [&] {
            auto* edit = dialog.findChild<QPushButton*>(u"btnEditPost"_s);
            CHECK(edit);
            edit->click();
            CHECK(window->isVisible() && window->parentWidget() == &dialog && window->currentPath().contains(u"/posts/"));
            QTest::keyClicks(window->editor(), u"// "_s);
            CHECK(window->editor()->document()->isModified());
            dialog.reject();
        });
        dialog.exec();
        CHECK(window->isVisible() && window->parentWidget() != &dialog && window->editor()->document()->isModified());
    }
    window->showScript(scripts + u"/toolpaths/chamfer.js"_s);
    window->resize(1200, 760);
    text->goTo(30);
    QTest::qWait(300);
    window->grab().save(out + u"/chamfer.png"_s);
    answer(u"Discard"_s);
    CHECK(ScriptEditor::canClose());
}

////////////////////////////////////////////////////////////////////////////////
// Отладчик

// Что делать на следующих остановках, по порядку. Остановка главного потока --
// это цикл событий внутри вызова скрипта, поэтому ждать её снаружи нельзя.
std::deque<std::function<void()>> stops;

void watchStops() {
    QObject::connect(&JsDebugger::instance(), &JsDebugger::paused, qApp, [] {
        QTimer::singleShot(50, qApp, [] {
            if(stops.empty()) fail(u"unexpected stop at "_s + ScriptEditor::open()->currentPath() + u':' + QString::number(ScriptEditor::open()->editor()->currentLine() + 1), __LINE__);
            const auto stop = std::move(stops.front());
            stops.pop_front();
            stop();
        });
    });
}

int lineOf(const QString& path, const QByteArray& text) {
    const auto lines = fileText(path).split('\n');
    for(int i{}; i < lines.size(); ++i)
        if(lines[i].contains(text)) return i;
    fail(QString::fromUtf8(text), __LINE__);
}

void testDebugger() {
    if(!JsDebugger::available()) return say(u"no debugger in this build"_s);
    watchStops();
    auto& debugger = JsDebugger::instance();
    const QString scripts = Paths::scripts();
    const QString post = scripts + u"/posts/generic.js"_s;
    auto* file = program(u"one"_s);
    CHECK(App::gcSettings().post().id() == u"generic");
    GCode::regenerateGCodeFiles();
    const QString before = file->lines2();

    auto* window = ScriptEditor::open(post);
    window->resize(1200, 800);
    auto* text = window->editor();
    auto* values = window->findChild<QTreeWidget*>(u"scriptValues"_s);
    auto* stack = window->findChild<QListWidget*>(u"scriptStack"_s);
    auto* console = window->findChild<QPlainTextEdit*>(u"scriptConsole"_s);
    auto* expression = window->findChild<QLineEdit*>(u"scriptExpression"_s);
    CHECK(values && stack && console && expression && !values->isVisible() && !JsDebugger::enabled());
    auto press = [&](const char* name) {
        auto* action = scriptAction(window, QString::fromLatin1(name));
        if(!action->isEnabled()) fail(QString::fromLatin1(name), __LINE__);
        action->trigger();
    };
    auto value = [&](const QString& name) -> QTreeWidgetItem* {
        for(QTreeWidgetItemIterator it{values}; *it; ++it)
            if((*it)->text(0) == name) return *it;
        return nullptr;
    };
    auto evaluate = [&](const QString& what) {
        const int lines = console->blockCount();
        expression->setText(what);
        QTest::keyClick(expression, Qt::Key_Return);
        WAIT(console->blockCount() > lines);
        return console->toPlainText().section(u'\n', -1).mid(what.size() + 3);
    };

    // Точка включает отладку сама.
    const int header = lineOf(post, "var lines = [");
    text->goTo(header);
    QTest::keyClick(text, Qt::Key_F9);
    CHECK(JsDebugger::enabled() && debugger.breakpoints(post) == QSet{header});
    CHECK(values->isVisible() && !scriptAction(window, u"Step Over"_s)->isEnabled());
    QWidget* main = App::grView().window();

    // Главный поток: пост.
    stops = {
        [&] {
            CHECK(JsDebugger::holdsGui() && window->currentPath() == post && text->currentLine() == header);
            CHECK(stack->count() == 1 && stack->item(0)->text().startsWith(u"header() — generic.js:"));
            CHECK(value(u"ctx"_s) && value(u"lines"_s) && value(u"lines"_s)->text(1) == u"undefined");
            value(u"ctx"_s)->setExpanded(true);
            WAIT(value(u"spindleSpeed"_s));
            CHECK(evaluate(u"ctx.spindleSpeed + 1"_s) == QString::number(value(u"spindleSpeed"_s)->text(1).toInt() + 1));
            CHECK(evaluate(u"nothing.at.all"_s).contains(u"ReferenceError"));
            // Остальная программа ждёт.
            CHECK(!main->close() && main->isVisible());
            text->replaceText(text->toPlainText() + u"\n"_s, true);
            CHECK(!scriptAction(window, u"Save"_s)->isEnabled());
            text->undo();
            press("Step Over");
        },
        [&] {
            CHECK(text->currentLine() == header + 1 && value(u"lines"_s)->text(1).startsWith(u"[1]"));
            window->grab().save(out + u"/debugger.png"_s);
            press("Step Out"); // звала программа, а не скрипт: идёт дальше
        },
        [&] { // вторая программа
            CHECK(window->currentPath() == post && text->currentLine() == header);
            press("Stop");
        },
    };
    press("Run Again");
    CHECK(stops.empty() && !JsDebugger::enabled() && !JsDebugger::holdsGui());
    WAIT(file->lines2() == before && program(u"two"_s)->lines().size() > 5);
    WAIT(!values->isVisible() && stack->count() == 0);

    // Точка осталась, но без отладки не мешает.
    GCode::regenerateGCodeFiles();
    CHECK(file->lines2() == before);

    // Фигура; закрыли окно на остановке -- скрипт доработал.
    const QString gear = scripts + u"/shapes/gear.js"_s;
    Shapes::Plugin* shapes{};
    for(auto& [type, plugin]: App::shapePlugins())
        if(plugin->typeName() == "Script") shapes = plugin;
    CHECK(shapes);
    window->showScript(gear);
    const int radius = lineOf(gear, "var rp = m * z / 2;"), inner = lineOf(gear, "var t = Math.cbrt(3 * v);");
    text->toggleBreakpoint(radius);
    text->toggleBreakpoint(inner);
    CHECK(JsDebugger::enabled());
    stops = {
        [&] {
            CHECK(window->currentPath() == gear && text->currentLine() == radius && value(u"z"_s)->text(1).toInt() > 3);
            press("Continue");
        },
        [&] {
            CHECK(text->currentLine() == inner && stack->count() == 2 && value(u"v"_s) && value(u"rb"_s)); // и внешняя функция
            stack->setCurrentRow(1);
            CHECK(text->currentLine() == lineOf(gear, "var tTipPointed = solveInv"));
            CHECK(!window->close() && window->isVisible());
        },
    };
    auto* shape = shapes->createShape();
    shapes->addNewShape(shape);
    CHECK(stops.empty());
    WAIT(!window->isVisible());
    CHECK(!JsDebugger::enabled() && shape->boundingRect().width() > 30);

    // Поток расчёта: сценарий обработки.
    window = ScriptEditor::open(scripts + u"/toolpaths/profile.js"_s);
    auto* combo = [] {
        for(QWidget* widget: QApplication::allWidgets())
            if(widget->objectName() == u"cbxScript") return qobject_cast<QComboBox*>(widget);
        fail(u"no form"_s, __LINE__);
    }();
    QWidget* form = combo;
    while(!form->findChild<QPushButton*>(u"pbCreate"_s)) form = form->parentWidget();
    auto* create = form->findChild<QPushButton*>(u"pbCreate"_s);
    for(auto* action: main->findChildren<QAction*>())
        if(action->isCheckable() && action->text().remove(u'&').contains(u"Scripted")) action->trigger();
    WAIT(form->isVisible());
    combo->setCurrentText(u"profile.js"_s);
    for(const auto& [id, tool]: App::toolHolder().tools())
        if(tool.name() == u"mill 1") form->findChild<ToolSelectorForm*>()->setTool(tool);
    auto choose = [] {
        for(auto* item: App::grView().items())
            if(auto* gi = dynamic_cast<Gi::Item*>(item); gi && gi->file() && gi->file()->name().endsWith(u"outline.gbr")) gi->setSelected(true);
    };
    // Карандаш открывает выбранный в списке, а не новый с похожим именем.
    window->showScript(post);
    form->findChild<QToolButton*>(u"pbEdit"_s)->click();
    CHECK(window->currentPath() == scripts + u"/toolpaths/profile.js"_s);
    choose();
    const int programs = int(App::project().files<GCode::File>().size());
    const int source = lineOf(window->currentPath(), "var contours = tp.side");
    text->toggleBreakpoint(source);
    debugger.setBreakpoints(post, {}); // текст УП делается сразу после расчёта
    CHECK(JsDebugger::enabled() && !scriptAction(window, u"Run Again"_s)->isEnabled());
    stops = {
        [&] {
            CHECK(!JsDebugger::holdsGui() && text->currentLine() == source);
            WAIT(value(u"source"_s) && value(u"p"_s) && value(u"tp"_s));
            CHECK(value(u"source"_s)->text(1).startsWith(u"Region"));
            value(u"source"_s)->setExpanded(true);
            WAIT(value(u"area"_s) && value(u"area"_s)->text(1).toDouble() > 1);
            // Подсказки знают ровно то, что у tp есть на самом деле.
            QStringList names;
            for(const auto& member: ScriptApi::kind(u"toolpaths"_s)->types.at(u"Tp"_s)) names << u'"' + member.name + u'"';
            CHECK(names.size() > 30);
            const QString known = u'[' + names.join(u',') + u']';
            CHECK(evaluate(known + u".filter(function (n) { return !(n in tp); }).join()"_s) == u"\"\"");
            CHECK(evaluate(u"Object.keys(tp).filter(function (n) { return "_s + known + u".indexOf(n) < 0; }).join()"_s) == u"\"\"");
            window->grab().save(out + u"/debugger-toolpath.png"_s);
            press("Step Over");
        },
        [&] { // выражение на двух строках -- две остановки
            CHECK(text->currentLine() == source + 1);
            press("Step Over");
        },
        [&] {
            CHECK(text->currentLine() == source + 2);
            WAIT(value(u"contours"_s) && value(u"contours"_s)->text(1).startsWith(u"Lines"));
            press("Continue");
        },
    };
    create->click();
    WAIT(stops.empty() && int(App::project().files<GCode::File>().size()) == programs + 1);
    WAIT(create->text() != u"Cancel");

    // «Обновить» той же УП; точки -- на верхнем уровне файла, на заголовке
    // функции и на комментарии: с него остановка съезжает на строку ниже.
    const QString path = window->currentPath();
    const int uses = lineOf(path, "var uses ="), build = lineOf(path, "function build(p, tp)"), comment = lineOf(path, "// Open lines are followed");
    debugger.setBreakpoints(path, {uses, build, comment});
    auto stopAt = [&](int line) {
        return [&, line] {
            if(text->currentLine() != line) fail(u"stopped at %1, not %2"_s.arg(text->currentLine() + 1).arg(line + 1), __LINE__);
            press("Continue");
        };
    };
    stops = {stopAt(uses), stopAt(build), stopAt(comment + 1)};
    answer(u"Replace"_s);
    create->click();
    WAIT(stops.empty() && create->text() != u"Cancel");
    CHECK(int(App::project().files<GCode::File>().size()) == programs + 1);
    debugger.setBreakpoints(path, {source});

    // «Стоп» -- без программы и без сообщений, «Отмена» в форме -- тоже.
    for(const bool stop: {true, false}) {
        debugger.setEnabled(true);
        choose();
        stops = {[&] { stop ? press("Stop") : create->click(); }};
        create->click();
        WAIT(stops.empty() && create->text() != u"Cancel" && !debugger.isPaused());
        QTest::qWait(300);
        CHECK(int(App::project().files<GCode::File>().size()) == programs + 1);
    }

    // Остановка на ошибке, console.log.
    const QString own = scripts + u"/toolpaths/mine.js"_s;
    {
        QFile script{own};
        CHECK(script.open(QFile::WriteOnly) && script.write("function build(p, tp) {\n    console.log(\"hello\");\n    var a = 5;\n    tp.missing();\n}\n"));
    }
    WAIT(combo->findText(u"mine.js"_s) >= 0);
    combo->setCurrentText(u"mine.js"_s);
    debugger.setEnabled(true);
    choose();
    stops = {[&] {
        CHECK(window->currentPath() == own && text->currentLine() == 3);
        WAIT(value(u"a"_s) && value(u"a"_s)->text(1) == u"5");
        const QString said = console->toPlainText();
        CHECK(said.contains(u"hello") && said.contains(u"TypeError"));
        press("Continue");
    }};
    answer(u"OK"_s); // сообщение об ошибке -- как без отладчика
    create->click();
    WAIT(stops.empty() && create->text() != u"Cancel" && !QApplication::activeModalWidget());
    CHECK(ScriptEditor::canClose() && !JsDebugger::enabled());
}

// Вопрос, на который проверка не отвечает, иначе висел бы до конца времени.
void watchQuestions() {
    static QPointer<QWidget> seen;
    static int ticks;
    auto* timer = new QTimer{qApp};
    QObject::connect(timer, &QTimer::timeout, timer, [] {
        QWidget* modal = QApplication::activeModalWidget();
        ticks = modal && modal == seen ? ticks + 1 : 0;
        seen = modal;
        if(ticks < 10) return;
        const auto* box = qobject_cast<QMessageBox*>(modal);
        fail(u"unexpected window: %1 %2"_s.arg(QString::fromLatin1(modal->metaObject()->className()), box ? box->text() : modal->windowTitle()), __LINE__);
    });
    timer->start(500);
}

void run() {
    watchQuestions();
    const QString name = qEnvironmentVariable("GUI_TEST");
    WAIT(program(u"two"_s));
    QTest::qWait(300);
    if(name == u"program") testProgram();
    else if(name == u"scriptapi") testScriptApi();
    else if(name == u"scripteditor") testScriptEditor();
    else if(name == u"debugger") testDebugger();
    else fail(u"no test "_s + name, __LINE__);
    say(u"done"_s);
    std::_Exit(0);
}

// Заставка крутит цикл событий раньше, чем появится программа.
void setup() {
    QTimer::singleShot(200, qApp, [] {
        if(App::grViewPtr() && App::grView().isVisible()) run();
        else setup();
    });
}

} // namespace

Q_COREAPP_STARTUP_FUNCTION(setup)
