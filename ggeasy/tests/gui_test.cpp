// Проверка окон изнутри программы, см. CMakeLists.txt. Что проверять, говорит
// переменная GUI_TEST; первая же ошибка завершает программу с кодом 1.
#include "app.h"
#include "codeeditor.h"
#include "ft_model.h"
#include "ft_view.h"
#include "gc_creator.h"
#include "gc_file.h"
#include "gc_plugin.h"
#include "gc_post.h"
#include "gc_programdialog.h"
#include "gc_generator.h"
#include "gc_options.h"
#include "gc_steps_js.h"
#include "gi_point.h"
#include "graphicsview.h"
#include "help.h"
#include "helpregistry.h"
#include "jsdebugger.h"
#include "paths.h"
#include "project.h"
#include "scriptapi.h"
#include "scripteditor.h"
#include "scriptgeo.h"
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
// Результат -- спросили ли уже.
std::shared_ptr<bool> answer(const QString& text) {
    auto answered = std::make_shared<bool>();
    auto* timer = new QTimer{qApp};
    QObject::connect(timer, &QTimer::timeout, timer, [timer, text, answered] {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if(!box) return;
        timer->deleteLater();
        auto* press = button(box, text);
        if(!press) fail(u"no button "_s + text + u" in: "_s + box->text(), __LINE__);
        *answered = true;
        press->click();
    });
    timer->start(50);
    return answered;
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
    typeIs("generate", u"function generate(file) { var pathss = file.getToolPaths(0, 0); var start = pathss[0][1].points[0]; start| }"_s, u"Point"_s);
    typeIs("generate", u"function generate(file) { var cut = geo.lines(file.getToolPaths(0, 0)[0]).subtract(geo.circle(0, 0, 5)); cut| }"_s, u"Lines"_s);
    typeIs("generate", u"function generate(file) { var part = geo.region(geo.rectangle(0, 0, 9, 9)).exclude(geo.circle(0, 0, 5)); part| }"_s, u"Region"_s);
    typeIs("generate", u"function generate(file) { var ext = file.ext; var piece = ext.chain(file.getToolPaths(0, 0)[0][0])[1]; piece.bridge| }"_s, u"bool"_s);
    typeIs("generate", u"function generate(file) { file.properties.home| }"_s, u"Position"_s);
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
    CHECK(Place(u"shapes"_s, u"var options = [ { name: 'teeth', type: 'number', default: 20 }, { name: 'bore', type: 'bool' } ];\nfunction build(p, sh) { p.| }"_s).names() == QStringList({u"bore"_s, u"teeth"_s}));
    const QStringList around = Place(u"toolpaths"_s, u"var limit = 1; function other() { var hidden; } "_s + build.arg(u"var near = 2; |"_s)).names();
    for(const auto& name: {u"limit"_s, u"other"_s, u"build"_s, u"near"_s, u"p"_s, u"tp"_s, u"Math"_s, u"return"_s}) CHECK(around.contains(name));
    CHECK(!around.contains(u"hidden"));
    CHECK(Place(u"generate"_s, u"function generate(file) { | }"_s).names().contains(u"forEachTile"));
    // Поля описаний -- кроме уже названных.
    const QStringList fields = Place(u"toolpaths"_s, u"var options = [ { name: 'a', type: 'bool', | } ];"_s).names();
    CHECK(fields.contains(u"label") && !fields.contains(u"name") && !fields.contains(u"tp"));
    CHECK(Place(u"posts"_s, u"var post = { name: 'x', | };"_s).names().contains(u"header"));
    CHECK(Place(u"shapes"_s, u"var options = [ { | } ];"_s).names().contains(u"decimals"));

    // F1: страница о том, что под курсором; об убранном имени -- «Переименования».
    auto topicIs = [](const char* kind, const QString& text, const QString& topic) {
        const Place place{QString::fromLatin1(kind), text};
        if(const QString found = place.script.topic(place.position); found != u"help:scripting/"_s + topic) fail(u"%1: %2, not %3"_s.arg(text, found, topic), __LINE__);
    };
    topicIs("toolpaths", build.arg(u"tp.source().off|set(2);"_s), u"region.md#offsetdelta"_s);
    topicIs("toolpaths", build.arg(u"tp.source().bod|ies();"_s), u"region.md#form"_s);
    topicIs("toolpaths", build.arg(u"var a = tp.source(); a|"_s), u"region.md"_s);
    topicIs("hooks", u"function loops(lines, p, tp) { return lines.subt|ract(geo.circle(0, 0, 1)); }"_s, u"lines.md#subtractregion"_s);
    topicIs("generate", u"function generate(file) { file.path|Lines(1); }"_s, u"file.md#pathlinespath-depth"_s);
    topicIs("generate", u"function generate(file) { mill|ingProfileTile(file); }"_s, u"common.md"_s);
    topicIs("generate", u"function generate(file) { file.toolDia|meter; }"_s, u"renames.md"_s);
    topicIs("toolpaths", build.arg(u"tp.source().un|ion(1);"_s), u"renames.md"_s);
    topicIs("posts", u"var post = { drill: (ctx, holes) => holes.pe|ck };"_s, u"ctx.md#holes"_s);
    topicIs("shapes", u"function build(p, sh) { sh.ad|d(1); }"_s, u"shape.md#addwhat"_s);
    topicIs("shapes", u"function build(p, sh) { geo.unit|e(1, 2); }"_s, u"geo.md#unitea-b"_s);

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
// Справка о скриптах против самой программы

const QString root = qEnvironmentVariable("GUI_TEST_ROOT");

QString docText(const QString& language, const QString& page) { return QString::fromUtf8(fileText(root + u"/ggeasy/scripting/doc/"_s + language + u'/' + page)); }

bool apiHas(const QString& type, const QString& name) {
    return r::any_of(ScriptApi::kinds(), [&](const auto& kind) { return kind->types.contains(type) && r::contains(ScriptApi::members(*kind, type), name, &ScriptApi::Member::name); });
}

// Указатели строятся из того же, из чего подсказки, поэтому с программой не
// расходятся. UPDATE=1 gui_test.sh записывает их в исходники.
QString indexPage(bool ru, bool functions) {
    static const QString prefix = u"help:scripting/"_s;
    struct Entry {
        QString name, owner, text, topic;
    };
    std::map<QString, Entry> entries;             // подпись и тип -- без повторов у разных видов
    std::map<QString, std::pair<QString, QStringList>> classes; // тип -> раздел и где доступен
    const std::vector<std::pair<QString, QString>> kinds{
        {u"generate"_s,  ru ? u"[генерация УП](generate.md)"_s : u"[G-code generation](generate.md)"_s  },
        {u"posts"_s,     ru ? u"[постпроцессоры](postprocessor.md)"_s : u"[postprocessors](postprocessor.md)"_s},
        {u"hooks"_s,     ru ? u"[вставки](hooks.md)"_s : u"[hook scripts](hooks.md)"_s                  },
        {u"toolpaths"_s, ru ? u"[сценарии](toolpaths.md)"_s : u"[toolpath scripts](toolpaths.md)"_s     },
        {u"shapes"_s,    ru ? u"[фигуры](shapes.md)"_s : u"[shapes](shapes.md)"_s                       },
    };
    auto add = [&](const ScriptApi::Member& member, const QString& owner, const QString& ownerPage) {
        const QString topic = member.topic.sliced(prefix.size());
        if(topic.section(u'#', 0, 0) != ownerPage.section(u'#', 0, 0)) return; // tp.offset() -- это region.offset()
        const QString sentence = member.text.section(QRegularExpression{u"(?<=[.])\\s"_s}, 0, 0);
        const QString key = member.name.toLower() + u' ' + member.name + u' ' + owner;
        entries.try_emplace(key, Entry{QString{member.signature}.replace(u'|', u"\\|"_s), u"[%1](%2)"_s.arg(owner, ownerPage), QString{sentence}.replace(u'|', u"\\|"_s), topic});
    };
    for(const auto& [id, label]: kinds) {
        const auto& kind = *ScriptApi::kind(id);
        for(const auto& [name, list]: kind.types) {
            QString type = name; // TpTool -- тот же Tool, Properties.tiling -- часть Properties
            if(const auto parent = kind.parents.find(name); parent != kind.parents.end()) type = parent->second;
            type = type.section(u'.', 0, 0);
            const QString topic = ScriptApi::topicOf(kind, type);
            if(topic.isEmpty()) continue;
            CHECK(topic.startsWith(prefix));
            auto& [page, where] = classes[type];
            page = topic.sliced(prefix.size());
            if(!where.contains(label)) where << label;
            for(const auto& member: ScriptApi::members(kind, name))
                if(!member.topic.isEmpty()) add(member, type, page);
        }
    }
    const auto& generate = *ScriptApi::kind(u"generate"_s);
    const QString common = QString::fromUtf8(fileText(Paths::scripts() + u'/' + generate.common)), empty = u"function generate(file) {  }"_s;
    for(const auto& item: ScriptApi::Script{generate, empty, common}.complete(int(empty.size()) - 2).items)
        if(item.topic.startsWith(prefix + u"common.md")) add(item, generate.common, u"common.md"_s);

    QString out;
    if(functions) {
        out = ru ? u"# Все функции и свойства\n\nПо алфавиту. Имя ведёт к описанию, класс — на его страницу.\n"_s
                 : u"# All functions and properties\n\nIn alphabetical order. The name leads to the description, the class to its page.\n"_s;
        QChar letter;
        for(const auto& [key, entry]: entries) {
            if(const QChar first = key[0].toUpper(); first != letter) {
                letter = first;
                out += u"\n## %1\n\n"_s.arg(letter) + (ru ? u"| Имя | Класс | Что это |\n"_s : u"| Name | Class | What it is |\n"_s) + u"|---|---|---|\n"_s;
            }
            out += u"| [`%1`](%2) | %3 | %4 |\n"_s.arg(entry.name, entry.topic, entry.owner, entry.text);
        }
        return out;
    }
    out = ru ? u"# Все классы\n\nПо алфавиту. Готовые функции скриптов генерации — отдельно, в [common_gcode.js](common.md).\n\n| Класс | Что это | Где доступен |\n|---|---|---|\n"_s
             : u"# All classes\n\nIn alphabetical order. The ready functions for generation scripts are apart, in [common_gcode.js](common.md).\n\n| Class | What it is | Available in |\n|---|---|---|\n"_s;
    for(const auto& [type, description]: classes) {
        // Первый абзац под заголовком этого типа.
        const QStringList lines = docText(ru ? u"ru"_s : u"en"_s, description.first.section(u'#', 0, 0)).split(u'\n');
        qsizetype i{};
        while(i < lines.size() && !(lines[i].startsWith(u'#') && lines[i].section(u' ', 1) == type)) ++i;
        while(++i < lines.size() && lines[i].isEmpty()) { }
        if(i >= lines.size() || lines[i].startsWith(u'<') || lines[i].startsWith(u'|') || lines[i].startsWith(u'#')) fail(u"no description of the class "_s + type, __LINE__);
        out += u"| [%1](%2) | %3 | %4 |\n"_s.arg(type, description.first, lines[i].section(QRegularExpression{u"(?<=[.])\\s"_s}, 0, 0), description.second.join(u", "_s));
    }
    return out;
}

void testScriptDocs() {
    auto& help = Help::Registry::instance();
    const QString language = help.language();
    // Объекты, как их пишут в тексте.
    const std::map<QString, QString> objects{
        {u"tool"_s, u"Tool"_s}, {u"file"_s, u"File"_s}, {u"properties"_s, u"Properties"_s}, {u"ext"_s, u"Bridges"_s}, {u"path"_s, u"Path"_s}, {u"point"_s, u"Point"_s},
        {u"tp"_s, u"Tp"_s}, {u"sh"_s, u"Shape"_s}, {u"region"_s, u"Region"_s}, {u"lines"_s, u"Lines"_s}, {u"geo"_s, u"Geo"_s},
    };
    static const QRegularExpression code{u"`([^`]+)`"_s}, member{uR"(^(\w+)\.(\w+))"_s};
    for(const auto& item: ScriptApi::removed())
        for(const auto& name: item.now.split(u", "_s))
            if(const auto now = member.match(name); now.hasMatch() && !apiHas(objects.at(now.captured(1)), now.captured(2))) fail(name, __LINE__);

    for(const QString& language: {u"ru"_s, u"en"_s}) {
        help.setLanguage(language);
        for(const bool functions: {false, true}) {
            const QString name = functions ? u"functions.md"_s : u"classes.md"_s, text = indexPage(language == u"ru", functions);
            const QString path = (qEnvironmentVariableIsSet("UPDATE") ? QString{root + u"/ggeasy/scripting/doc/"_s + language + u"/"_s} : QString{out + u"/"_s + language + u"-"_s}) + name;
            QFile file{path};
            CHECK(file.open(QFile::WriteOnly) && file.write(text.toUtf8()) > 1000);
            file.close();
            if(docText(language, name) != text) fail(language + u'/' + name + u" is out of date: run ggeasy/tests/gui_test.sh with UPDATE=1"_s, __LINE__);
        }

        // «Переименования»: каждое убранное имя, и ничего лишнего.
        std::set<std::pair<QString, QString>> told;
        const QString renames = docText(language, u"renames.md"_s);
        for(const QString& line: renames.split(u'\n')) {
            if(!line.startsWith(u"| `")) continue;
            const QStringList cells = line.split(u" | "_s);
            for(const auto& match: code.globalMatch(cells[0])) {
                const QString text = match.captured(1);
                if(text == u"path[i]") told.emplace(u"Path"_s, u"0"_s);
                else if(text.startsWith(u"var params")) told.emplace(u"Script"_s, u"params"_s);
                else if(const auto old = member.match(text); old.hasMatch()) {
                    const QString type = objects.at(old.captured(1)), name = old.captured(2);
                    if(ScriptApi::isRemoved(type, name)) told.emplace(type, name);
                    else if(!apiHas(type, name)) fail(language + u"/renames.md: "_s + text + u" has never been removed"_s, __LINE__); // сменился смысл
                } else fail(text, __LINE__);
            }
            for(const auto& match: code.globalMatch(cells[1]))
                if(const auto now = member.match(match.captured(1)); now.hasMatch() && !apiHas(objects.at(now.captured(1)), now.captured(2))) fail(match.captured(1), __LINE__);
        }
        for(const auto& item: ScriptApi::removed())
            if(!told.contains({item.type, item.name})) fail(language + u"/renames.md: nothing about "_s + item.type + u'.' + item.name, __LINE__);

        // Готовые функции описаны все.
        const QString common = QString::fromUtf8(fileText(Paths::scripts() + u"/common_gcode.js"_s)), described = docText(language, u"common.md"_s);
        static const QRegularExpression function{uR"(^function (\w+)\(([^)]*)\))"_s, QRegularExpression::MultilineOption};
        int count{};
        for(const auto& match: function.globalMatch(common)) {
            if(!described.contains(u"| `"_s + match.captured(1) + u'(' + match.captured(2) + u")` |"_s)) fail(language + u"/common.md: "_s + match.captured(0), __LINE__);
            ++count;
        }
        CHECK(count > 8 && described.count(u"\n| `"_s) == count);

        // Примеры -- те же файлы.
        const QString examples = docText(language, u"examples.md"_s);
        QDirIterator it{root + u"/examples/scripts"_s, {u"*.js"_s}, QDir::Files, QDirIterator::Subdirectories};
        while(it.hasNext()) {
            const QString path = it.next(), name = path.section(u'/', -2);
            const qsizetype at = examples.indexOf(u'`' + name + u'`'), begin = examples.indexOf(u"```js\n"_s, at) + 6;
            CHECK(at > 0 && begin > 6);
            if(examples.sliced(begin, examples.indexOf(u"```"_s, begin) - begin) != QString::fromUtf8(fileText(path))) fail(language + u"/examples.md: another text of "_s + name, __LINE__);
        }
    }
    // Окно справки: открытая страница выделена в содержании.
    help.setLanguage(language);
    for(const auto& page: {u"index"_s, u"region"_s, u"functions"_s, u"examples"_s}) {
        Help::show(u"help:scripting/"_s + page + u".md"_s, nullptr);
        QTextBrowser* browser{};
        for(QWidget* widget: QApplication::allWidgets())
            if(auto* text = qobject_cast<QTextBrowser*>(widget); text && text->isVisible() && text->source().toString().contains(u"scripting")) browser = text;
        CHECK(browser);
        browser->window()->resize(1100, 900);
        QTest::qWait(100);
        browser->window()->grab().save(out + u"/help-"_s + page + u".png"_s);
        const auto trees = browser->window()->findChildren<QTreeWidget*>();
        CHECK(r::any_of(trees, [&](auto* tree) { return tree->currentItem() && tree->currentItem()->data(0, Qt::UserRole).toString().startsWith(u"help:scripting/"_s + page + u".md"_s); }));
    }
}

void write(const QString& path, const QString& text) {
    QFile file{path};
    CHECK(file.open(QFile::WriteOnly) && file.write(text.toUtf8()) > 0);
}

// Примеры из справки, убранные имена и булевы операции -- на деле.
void testExamples() {
    const QString scripts = Paths::scripts(), examples = root + u"/examples/scripts/"_s;
    auto& settings = App::gcSettings();
    auto* file = program(u"one"_s);
    const QString operation = App::gCodePlugin(file->type())->gcName(), builtIn = settings.scriptPath(operation);
    const QString before = file->lines2();
    auto generated = [&](const QString& text) {
        const QString path = scripts + u"/example.js"_s;
        write(path, text);
        settings.setScriptPath(operation, path);
        GCode::regenerateGCodeFiles();
        settings.setScriptPath(operation, builtIn);
        return file->lines2();
    };
    auto example = [&](const QString& name) { return QString::fromUtf8(fileText(examples + name)); };
    auto lifts = [](const QString& text) { return text.count(u"\nG0Z10\n"_s); };

    // Генерация.
    const QString simple = generated(example(u"generate/simple.js"_s));
    write(out + u"/simple.nc"_s, simple);
    CHECK(simple.contains(u"path 1, ") && lifts(simple) == 6 && !simple.contains(u"ERROR"));
    const QString corner = generated(example(u"generate/corner-start.js"_s));
    write(out + u"/corner.nc"_s, corner);
    CHECK(!corner.contains(u"ERROR") && lifts(corner) == lifts(before) && corner != before);
    const QString clamp = generated(example(u"generate/clamp.js"_s));
    write(out + u"/clamp.nc"_s, clamp);
    CHECK(!clamp.contains(u"ERROR") && lifts(clamp) > lifts(before));

    // Путь, прошедший через скрипт, пишется так же, как свой: любой пост, перекос осей.
    const QString rebuilt = uR"js(function generate(file) {
        forEachTile(file, function (file, groups) {
            millingProfileTile(file, groups.map(function (paths) { return paths.map(function (path) {
                return geo.path(path.points.map(function (v) { return [v.x, v.y, v.bulge]; }), path.closed);
            }); }), file.getDepths());
        });
    })js"_s;
    const QString plain = u"function generate(file) { forEachTile(file, function (file, groups) { millingProfileTile(file, groups, file.getDepths()); }); }"_s;
    const auto straight = settings.millSkew_;
    std::set<QString> texts;
    for(const auto& post: {u"generic"_s, u"heidenhain_iso"_s, u"klipper"_s})
        for(const double angle: {0.0, 0.4}) {
            settings.postId_ = post;
            // Диагонали прямоугольника 100 x 100, как их намерили бы на таком станке.
            const double sine = std::sin(angle * std::numbers::pi / 180.0);
            settings.millSkew_ = {.diagonal1 = angle ? 100.0 * std::sqrt(2.0 + 2.0 * sine) : 0.0, .diagonal2 = angle ? 100.0 * std::sqrt(2.0 - 2.0 * sine) : 0.0};
            const QString own = generated(plain);
            CHECK(!own.contains(u"ERROR") && own.size() > 200 && texts.insert(own).second);
            CHECK(generated(rebuilt) == own);
        }
    settings.millSkew_ = straight;

    // Пост.
    write(scripts + u"/posts/my-grbl.js"_s, example(u"posts/my-grbl.js"_s));
    CHECK(r::contains(GCode::Post::available(), u"My grbl"_s, &GCode::Post::Info::name));
    settings.postId_ = u"my-grbl"_s;
    GCode::regenerateGCodeFiles();
    CHECK(file->lines2().contains(u"\nG4 P3\n") && file->lines2().contains(u"\nM30") && !file->lines2().contains(u"ERROR"));
    settings.postId_ = u"generic"_s;
    GCode::regenerateGCodeFiles();
    CHECK(file->lines2() == before);

    // Геометрия: одна и та же у всех скриптов, поэтому хватает одного движка.
    QJSEngine engine;
    ScriptGeo geo{engine, 0.01};
    auto js = [&](const QString& text) { return engine.evaluate(text); };
    auto isTrue = [&](const char* text) {
        if(const QJSValue result = js(QString::fromLatin1(text)); !result.isBool() || !result.toBool()) fail(QString::fromLatin1(text) + u" -- "_s + result.toString(), __LINE__);
    };
    js(uR"js(
        var a = geo.region(geo.rectangle(0, 0, 10, 10)), b = geo.rectangle(5, 0, 10, 10), c = geo.circle(0, 0, 4);
        function near(x, y) { return Math.abs(x - y) < 1e-6; }
        function fails(f) { try { f(); } catch (e) { return e.message.length > 5; } return false; }
    )js"_s);
    isTrue("near(a.unite(b).area, 150) && a.unite(b).count === 1");
    isTrue("near(a.subtract(b).area, 50) && near(a.intersect(b).area, 50)");
    isTrue("near(a.exclude(b).area, 100) && a.exclude(b).count === 2");
    isTrue("near(a.area, 100)"); // исходная не тронута
    isTrue("a.unite(geo.rectangle(10, 0, 10, 10)).count === 1"); // общая сторона
    isTrue("near(a.unite(geo.rectangle(10, 10, 10, 10)).area, 200)"); // касание углом
    isTrue("a.intersect(geo.rectangle(30, 0, 10, 10)).empty && a.intersect(geo.rectangle(30, 0, 10, 10)).area === 0");
    isTrue("a.subtract(a).empty && a.subtract(geo.rectangle(0, 0, 20, 20)).count === 0");
    isTrue("near(a.subtract(c).area, 100 - 4 * Math.PI) && a.subtract(c).count === 1 && a.subtract(c).toArray()[0].holes.length === 1");
    isTrue("near(a.subtract(c).unite(geo.circle(0, 0, 2)).area, 100 - 3 * Math.PI)"); // остров в отверстии
    isTrue("near(geo.region([geo.circle(0, 0, 20), geo.circle(0, 0, 10)]).area, 75 * Math.PI)"); // вложенность
    isTrue("near(geo.region(a.subtract(c).toArray()).area, a.subtract(c).area)");
    isTrue("near(a.subtract([geo.circle(-2, 0, 2), geo.circle(2, 0, 2)]).area, 100 - 2 * Math.PI)");
    isTrue("near(a.intersect([geo.circle(-2, 0, 2), geo.circle(2, 0, 2)]).area, 2 * Math.PI)"); // массив складывается
    isTrue("near(geo.unite(a, b, c).area, 150) && near(geo.unite([a, b, c]).area, 150)");
    isTrue("near(geo.subtract(geo.rectangle(0, 0, 10, 10), b).area, 50) && near(geo.intersect(a, b).area, 50) && near(geo.exclude(a, b).area, 100)");
    // Дуги остаются дугами: половина круга -- дуга и отрезок.
    isTrue("(function () { var half = geo.region(geo.circle(0, 0, 10)).subtract(geo.rectangle(0, -10, 20, 20)).contours().toArray();"
           " return half.length === 1 && half[0].points.length <= 4 && half[0].points.some(function (v) { return v.bulge !== 0; }) && near(Math.abs(half[0].area), 12.5 * Math.PI); })()");
    isTrue("a.contains(4, 4) && a.contains({ x: 0, y: 0 }) && !a.contains(6, 0) && !a.subtract(c).contains(0, 0)");
    isTrue("near(a.offset(2).area, 100 + 40 + Math.PI) && near(a.offset(-2).area, 64) && a.offset(-20).empty");
    isTrue("a.subtract(c).solid().area === a.area && a.exclude(b).bodies().length === 2");
    js(u"var line = geo.lines(geo.path([[-20, 0], [20, 0]], false));"_s);
    isTrue("line.subtract(a).count === 2 && near(line.subtract(a).length, 30) && near(line.intersect(a).length, 10)");
    isTrue("line.subtract(geo.rectangle(0, 50, 1, 1)).count === 1 && line.intersect(geo.rectangle(0, 50, 1, 1)).empty");
    isTrue("fails(function () { a.subtract(line); }) && fails(function () { geo.region(geo.path([[0, 0], [1, 1]], false)); }) && fails(function () { a.unite(5); })");
    isTrue("near(geo.arcCenter({ x: 1, y: 0, bulge: geo.bulge(1, 0, 0, 1, 0, 0) }, { x: 0, y: 1 }).x, 0) && geo.arcCenter({ x: 1, y: 0 }, { x: 0, y: 1 }) === null");

    // Сценарий и вставка -- на детали 40 x 20 с отверстием.
    const Tool tool = file->tool(); // «mill 1»
    GCode::Creator creator;
    auto job = [&] {
        GCode::Params params{tool, 1.0};
        params.params[GCode::Params::Side] = GCode::Outer;
        params.params[GCode::Params::Convent] = 0;
        return std::make_unique<GCode::Job>(creator, std::move(params), geo.region(js(u"geo.region(geo.rectangle(0, 0, 40, 20)).subtract(geo.circle(0, 0, 8))"_s)), GCode::Lines{});
    };
    auto build = [&](const QString& script, const QVariantMap& values) {
        try {
            return GCode::runBuild(*job(), tool, script, values);
        } catch(const std::exception& e) {
            fail(script + u": "_s + QString::fromUtf8(e.what()), __LINE__);
        }
    };
    write(scripts + u"/toolpaths/clear-around.js"_s, example(u"toolpaths/clear-around.js"_s));
    CHECK(ScriptApi::kind(u"toolpaths"_s)->check(scripts + u"/toolpaths/clear-around.js"_s).isEmpty());
    const auto built = build(scripts + u"/toolpaths/clear-around.js"_s, {{u"margin"_s, 5.0}});
    CHECK(built.strategy == u"pocket" && !built.cut.passes.empty() && !built.cut.swept.empty());
    engine.globalObject().setProperty(u"cleared"_s, geo.wrap(built.cut.passes | std::views::join | r::to<GCode::Lines>()));
    isTrue("cleared.count > 3 && cleared.intersect(geo.region(geo.rectangle(0, 0, 40, 20)).offset(0.98)).empty"); // деталь не задета
    isTrue("cleared.bounds.width > 49 && cleared.bounds.width < 50.1");

    write(scripts + u"/hooks/pocketoffset.js"_s, example(u"hooks/pocketoffset.js"_s));
    const auto hooked = job();
    GCode::ScriptTaps taps{*hooked, scripts + u"/hooks/pocketoffset.js"_s, {}};
    GCode::Lines loops = geo.lines(js(u"[geo.circle(0, 0, 10), geo.circle(0, 0, 1)]"_s));
    taps.tap("loops", loops);
    CHECK(loops.size() == 1);

    // Убранные имена: каждое -- ошибка с новым.
    auto probe = [](const QStringList& types, const QString& objects, const QString& report) {
        QStringList names;
        for(const auto& item: ScriptApi::removed())
            if(types.contains(item.type)) names << u"[%1, '%2']"_s.arg(item.type, item.name);
        CHECK(names.size() > 1);
        return u"%1; var left = []; [%2].forEach(function (item) { try { item[0][item[1]]; left.push(item[1]); } catch (e) { if (!/ is gone, use /.test(e.message)) left.push(e.message); } }); %3"_s.arg(objects, names.join(u", "_s), report);
    };
    const QString path = scripts + u"/toolpaths/old.js"_s;
    const QString values = u"var Region = geo.region(geo.rectangle(0, 0, 9, 9)), Lines = Region.contours(), Path = Lines.toArray()[0], Point = Path.points[0]"_s;
    write(path, u"function build(p, tp) { %1 }"_s.arg(probe({u"Tool"_s, u"Tp"_s, u"Region"_s, u"Lines"_s, u"Path"_s, u"Point"_s}, values + u", Tool = tp.tool, Tp = tp"_s, u"if (left.length) tp.error(left.join()); tp.cut(Lines);"_s)));
    build(path, {});
    const QString olds = generated(u"function generate(file) { %1 }"_s.arg(probe({u"Tool"_s, u"Properties"_s, u"File"_s, u"Bridges"_s, u"Path"_s, u"Point"_s, u"Region"_s, u"Lines"_s},
        u"var Region = geo.region(geo.rectangle(0, 0, 9, 9)), Lines = Region.contours(), Path = file.getToolPaths(0, 0)[0][0], Point = Path.points[0], Tool = file.tool, Properties = file.properties, File = file, Bridges = file.ext"_s, u"file.addLine('left:' + left.join());"_s)));
    if(!olds.contains(u"\nleft:\n")) fail(olds.left(2000), __LINE__);
    // Непойманная ошибка -- вместо УП, и такая не сохраняется.
    const QString wrong = generated(u"function generate(file) {\n    file.addLine(\"\" + file.tool.lenght);\n}\n"_s);
    if(!wrong.contains(u"ERROR: example.js:2: Error: tool.lenght is gone, use tool.length")) fail(wrong, __LINE__);
    settings.setScriptPath(operation, scripts + u"/example.js"_s);
    GCode::regenerateGCodeFiles();
    CHECK(!file->save(out + u"/wrong.nc"_s) && !QFile::exists(out + u"/wrong.nc"_s));
    settings.setScriptPath(operation, builtIn);
    write(scripts + u"/posts/old.js"_s, u"var post = { name: 'old', extension: 'nc', comment: ';', arcs: 'ij', format: { milling: { linear: 'G?X?Y?Z?F?S?', arc: 'G?X?Y?I+J+Z?F?S?' }, laser: { linear: 'G?X?Y?F?S?', arc: 'G?X?Y?I+J+F?S?' } }, footer: [], header: function (ctx) { %1 } };"_s.arg(probe({u"Tool"_s, u"Properties"_s}, u"var Tool = ctx.tool, Properties = ctx.properties"_s, u"return ['left:' + left.join()];"_s)));
    settings.postId_ = u"old"_s;
    GCode::regenerateGCodeFiles();
    if(!file->lines2().startsWith(u"left:\n")) fail(file->lines2().left(500), __LINE__);
    settings.postId_ = u"generic"_s;
    GCode::regenerateGCodeFiles();
    CHECK(file->lines2() == before);

    // Фигуры -- на месте встроенной: программа перечитывает её сама.
    Shapes::Plugin* shapes{};
    for(auto& [type, plugin]: App::shapePlugins())
        if(plugin->typeName() == "Script") shapes = plugin;
    CHECK(shapes);
    auto* shape = shapes->createShape();
    shapes->addNewShape(shape);
    CHECK(shape->boundingRect().width() > 30);
    // Габарит и площадь того, что нарисовано.
    auto draws = [&](const QString& text, double width, double height, double area) {
        write(scripts + u"/shapes/gear.js"_s, text);
        const QString drawn = u"[drawn.bounds.width, drawn.bounds.height, geo.region(drawn).area].map(function (x) { return x.toFixed(3); }).join(' ')"_s;
        const QString expected = u"%1 %2 %3"_s.arg(width, 0, 'f', 3).arg(height, 0, 'f', 3).arg(area, 0, 'f', 3);
        auto now = [&] {
            engine.globalObject().setProperty(u"drawn"_s, geo.wrap(shape->curves()));
            return js(drawn).toString();
        };
        if(!QTest::qWaitFor([&] { return now() == expected; }, 10'000)) fail(now() + u", not "_s + expected, __LINE__);
    };
    constexpr double pi = std::numbers::pi;
    draws(example(u"shapes/flange.js"_s), 40, 40, pi * (20 * 20 - 6 * 1.6 * 1.6 - 2 * 2) - 10 * 4);
    // Значения фигуры лежат по именам: hole остался от фланца.
    draws(example(u"shapes/bracket.js"_s), 76, 16, 60 * 16 + pi * (8 * 8 - 2 * 1.6 * 1.6) - 30 * 16.0 / 3);
    draws(u"function build(p, sh) { %1 }"_s.arg(probe({u"Shape"_s, u"Region"_s, u"Lines"_s, u"Path"_s, u"Point"_s}, values + u", Shape = sh"_s, u"sh.rectangle(0, 0, 30 + left.length, 7);"_s)), 30, 7, 210);
    // Сто отверстий булевой операцией, и фигуру тянут мышью: каждое движение
    // не должно быть заметно.
    draws(u"function build(p, sh) { var holes = []; for (var i = 0; i < 100; ++i) holes.push(geo.circle(i % 10 * 5 - 22.5, Math.floor(i / 10) * 5 - 22.5, 3)); sh.add(geo.region(geo.rectangle(0, 0, 50, 50)).subtract(holes)); }"_s, 50, 50, 2500 - 100 * pi * 2.25);
    QElapsedTimer timer;
    timer.start();
    for(int i{}; i < 50; ++i) shape->redraw();
    const double move = timer.nsecsElapsed() / 50e6;
    say(u"100 holes: %1 ms"_s.arg(move, 0, 'f', 1));
    CHECK(move < 50);
    write(scripts + u"/shapes/old.js"_s, u"var params = { a: 1 };\nfunction build(p, sh) { }\n"_s);
    CHECK(ScriptApi::kind(u"shapes"_s)->check(scripts + u"/shapes/old.js"_s).contains(u"var params is gone, use var options"));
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

    // Форматирование: кнопкой -- весь текст или выделенные строки, с ошибкой -- ничего.
    auto* format = scriptAction(window, u"Format"_s);
    const QString neat = text->toPlainText();
    format->trigger();
    CHECK(text->toPlainText() == neat && !text->document()->isModified());
    text->moveCursor(QTextCursor::End);
    text->insertPlainText(u"function a( ){\nb=1\n}\nfunction c( ){}\n"_s);
    text->goTo(text->blockCount() - 5, -1);
    format->trigger();
    CHECK(text->toPlainText() == neat + u"function a() {\nb=1\n}\nfunction c( ){}\n");
    text->goTo(0);
    format->trigger();
    CHECK(text->toPlainText() == neat + u"function a() {\n    b = 1\n}\nfunction c() {}\n");
    text->undo();
    text->moveCursor(QTextCursor::End);
    text->insertPlainText(u"(("_s);
    const QString broken = text->toPlainText();
    format->trigger();
    CHECK(text->toPlainText() == broken && problem->isVisible());
    text->undo();
    auto* onSave = format->menu()->actions().first();
    CHECK(!onSave->isChecked());
    onSave->trigger();
    scriptAction(window, u"Save"_s)->trigger();
    CHECK(fileText(post).endsWith("function a() {\n    b = 1\n}\nfunction c() {}\n") && !text->document()->isModified());
    onSave->trigger();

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
    CHECK(popup->isVisible() && popup->currentIndex().data().toString().startsWith(u"so"));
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
    const auto asked = answer(u"No"_s);
    write(own, "function build(p, tp) { return; }\n");
    WAIT(*asked);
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
// Параметры скриптов в настройках и высота строк

// Окно настроек, открытое на вкладке обработки.
struct Settings {
    SettingsDialog dialog;
    QWidget* tab{};
    QLineEdit* path{};
    GCode::OptionsView* view{};

    explicit Settings(const QString& operation) {
        dialog.show();
        for(auto* page: dialog.findChildren<QTabWidget*>(u"tabwMain"_s)) page->setCurrentWidget(dialog.findChild<QWidget*>(u"tabGCode"_s));
        tab = dialog.findChild<QWidget*>(u"tab_"_s + operation);
        CHECK(tab);
        for(auto* pages: dialog.findChild<QWidget*>(u"tabGCode"_s)->findChildren<QTabWidget*>())
            if(pages->indexOf(tab) >= 0) pages->setCurrentWidget(tab);
        CHECK(tab->isVisible());
        path = tab->findChild<QLineEdit*>(u"script_"_s + operation);
        view = dynamic_cast<GCode::OptionsView*>(tab->findChild<QTreeView*>(u"options"_s));
        CHECK(path && view);
    }
    void ok() {
        dialog.hide(); // у видимого окна «ОК» ждёт фокуса, а он без экрана не ходит
        dialog.accept();
    }
    QStringList names() const {
        QStringList list;
        for(const auto& option: view->options()) list << option.name;
        return list;
    }
    // Показанный текст значения.
    QString text(int row) const { return view->model()->index(row, GCode::OptionsView::Value).data().toString(); }
};

// Открытый проект вписан в поле и остаётся вписанным, пока вид не тронули.
void checkFitted() {
    auto& view = App::grView();
    auto share = [&view] { // какую часть поля занимает содержимое по тесной стороне
        QTest::qWait(100);
        QRectF rect;
        for(auto* item: view.scene()->items())
            if(auto* gi = dynamic_cast<Gi::Item*>(item); gi && gi->isVisible() && gi->type() != Gi::Type::Guide) rect |= gi->contentRect();
        const QRectF shown = view.getViewRect();
        CHECK(!rect.isEmpty() && shown.contains(rect));
        return std::max(rect.width() / shown.width(), rect.height() / shown.height());
    };
    QWidget* main = view.window();
    CHECK(share() > 0.7);
    main->resize(700, 500);
    CHECK(share() > 0.7);
    main->resize(1300, 900);
    CHECK(share() > 0.7);
    view.zoomIn(); // тронули -- размер окна масштаба больше не меняет
    QTest::qWait(600);
    const double scale = view.getScale();
    main->resize(1000, 700);
    QTest::qWait(100);
    CHECK(std::abs(view.getScale() - scale) < 1e-9);
}

// Окружности DXF, записанные дугами, -- отверстия для сверловки и резьбы.
void checkCirclesOfArcs() {
    const auto& files = App::project().files();
    const auto file = r::find_if(files, [](AbstractFile* f) { return f->shortName() == u"circles.dxf"; });
    CHECK(file != files.end());
    Criteria stamps[]{{std::vector{GraphicObject::FlStamp}}};
    auto check = [&](int type, const std::map<int, double>& expected) {
        (*file)->setItemType(type);
        std::map<int, double> holes; // X -> диаметр
        const auto found = (*file)->getDataForGC(stamps, GCType::Drill);
        for(const GraphicObject& go: found) {
            const double diameter = std::any_cast<double>(go.raw);
            say(u"type %1: hole %2 at %3"_s.arg(type).arg(diameter).arg(go.pos.x()));
            CHECK(go.path.empty() && std::abs(go.pos.y()) < 1e-6);
            CHECK(std::abs(go.fill.boundingRect().width() - diameter) < 1e-3);
            holes[qRound(go.pos.x())] = std::round(diameter * 1e6) * 1e-6;
        }
        CHECK(found.size() == holes.size()); // нарисованная дважды -- одно отверстие
        CHECK(holes == expected);
    };
    // Заливка -- вместе с толщиной линии, контуры -- по её оси; сплошная точка целиком в обоих.
    check(0, {{0, 4.1}, {10, 3.0}, {20, 2.0}, {30, 5.0}, {40, 6.0}, {80, 1.0}, {90, 2.1}, {100, 4.2}, {110, 1.0}});
    check(1, {{0, 4.0}, {10, 3.0}, {20, 2.0}, {30, 5.0}, {40, 6.0}, {80, 1.0}, {90, 2.0}, {100, 4.0}, {110, 1.0}});
    check(0, {{0, 4.1}, {10, 3.0}, {20, 2.0}, {30, 5.0}, {40, 6.0}, {80, 1.0}, {90, 2.1}, {100, 4.2}, {110, 1.0}});
}

void testOptions() {
    checkCirclesOfArcs();
    // Списки прежних версий стали параметрами скриптов: выбранное перенесено (см. gui_test.sh).
    CHECK(GCode::Generator::optionValues(u"Drilling"_s).value(u"retract"_s).toString() == u"short");
    CHECK(GCode::Generator::optionValues(u"Profile"_s).value(u"order"_s).toString() == u"parts");
    CHECK(!QSettings{}.contains(u"GCode/cbxDrillRetract"_s) && !QSettings{}.contains(u"GCode/cbxProfileSort"_s));
    {
        Settings settings{u"Drilling"_s};
        CHECK(settings.names() == QStringList{u"retract"_s} && settings.text(0) == u"short retract in the hole");
        QTest::qWait(100);
        settings.dialog.grab().save(out + u"/drilling.png"_s);
    }

    // Свой скрипт с параметрами всех видов -- у каждой обработки.
    const QString scripts = Paths::scripts(), own = scripts + u"/own.js"_s;
    const QString text = uR"js(var options = [
    { name: "flag", label: { en: "Flag", ru: "Флаг" } },
    { group: "More", options: [
        { name: "size", type: "number", min: 0, max: 9, default: 2.5 },
        { name: "kind", type: "choice", values: ["off", { value: "b", label: { en: "Big", ru: "Большой" } }] },
        { name: "note", type: "text", default: "hi" },
    ] },
];
function generate(file) { var o = file.options; file.addLine("OWN " + [o.flag, o.size, o.kind, o.note, o.speed].join(" ")); }
)js"_s;
    write(own, text);
    const QStringList all{u"flag"_s, u"size"_s, u"kind"_s, u"note"_s};
    int count{};
    for(auto* plugin: App::gCodePlugins() | v::values) {
        const QString operation = plugin->gcName();
        if(operation.isEmpty()) continue;
        CHECK(GCode::Generator::read(App::gcSettings().scriptPath(operation)).ok());
        Settings settings{operation};
        settings.path->setText(own);
        CHECK(settings.names() == all);
        CHECK(settings.view->setValue(u"size"_s, ++count % 9));
        settings.ok();
        CHECK(App::gcSettings().scriptPath(operation) == own);
    }
    CHECK(count >= 9);
    count = 0;
    for(auto* plugin: App::gCodePlugins() | v::values) // у каждой своё, хотя скрипт один
        if(!plugin->gcName().isEmpty()) CHECK(GCode::Generator::optionValues(plugin->gcName()).value(u"size"_s) == ++count % 9);

    // Значения доходят до УП сразу после «ОК», а «Отмена» их не трогает.
    auto* file = program(u"one"_s);
    {
        Settings settings{u"Profile"_s};
        settings.view->setValue(u"size"_s, 3);
        settings.view->setValue(u"kind"_s, u"b"_s);
        settings.view->setValue(u"flag"_s, true);
        CHECK(settings.view->model()->index(1, 0, settings.view->model()->index(1, 0)).siblingAtColumn(1).data().toString() == u"Big");
        // Другой скрипт и обратно -- набранное на месте; ошибка скрипта видна.
        settings.path->setText(scripts + u"/voronoi.js"_s);
        CHECK(settings.names().isEmpty() && !settings.view->isVisible());
        write(scripts + u"/bad.js"_s, u"var options = ["_s);
        settings.path->setText(scripts + u"/bad.js"_s);
        auto* error = settings.tab->findChild<QLabel*>(u"lblScriptError"_s);
        CHECK(error && error->isVisible() && error->text().contains(u"bad.js"));
        settings.path->setText(own);
        CHECK(!error->isVisible() && settings.view->values().value(u"size"_s) == 3);
        QTest::qWait(100);
        settings.dialog.grab().save(out + u"/own.png"_s);
        settings.ok();
    }
    CHECK(file->lines2().contains(u"OWN true 3 b hi"));
    {
        Settings settings{u"Profile"_s};
        settings.view->setValue(u"size"_s, 7);
        settings.dialog.reject();
    }
    CHECK(file->lines2().contains(u"OWN true 3 b hi"));

    // Общие параметры -- в common_gcode.js, на вкладке перед своими.
    const QString common = scripts + u"/common_gcode.js"_s, before = QString::fromUtf8(fileText(common));
    write(common, before + u"\nvar options = [{ name: 'speed', type: 'number', default: 5 }];\n"_s);
    CHECK(Settings{u"Profile"_s}.names() == QStringList{u"speed"_s} + all);
    CHECK(Settings{u"Thermal"_s}.names() == QStringList{u"speed"_s} + all);
    GCode::regenerateGCodeFiles();
    CHECK(file->lines2().contains(u"OWN true 3 b hi 5"));
    write(common, before);

    // Высота строк таблиц и деревьев -- не меньше текстового поля, в каждой теме.
    for(const int theme: {0, 1, 2}) {
        {
            SettingsDialog dialog;
            dialog.findChild<QComboBox*>(u"cbxTheme"_s)->setCurrentIndex(theme);
            dialog.accept();
        }
        CHECK(App::settings().theme() == theme);
        QWidget page;
        QLineEdit edit{&page};
        QTreeWidget tree{&page};
        QTableWidget table{2, 2, &page};
        QListWidget list{&page};
        auto *item = new QTreeWidgetItem{&tree, {u"a"_s}}, *picture = new QTreeWidgetItem{&tree, {u"b"_s}};
        tree.setIconSize({24, 24});
        picture->setIcon(0, QIcon::fromTheme(u"profile-path"_s));
        list.addItem(u"a"_s);
        page.show();
        const int height = std::max(26, edit.sizeHint().height());
        say(u"theme %1: height %2, icon %3 %6, tree %4, table %5, list %7"_s.arg(theme).arg(height).arg(tree.visualItemRect(picture).height()).arg(tree.visualItemRect(item).height()).arg(table.rowHeight(0)).arg(picture->icon(0).isNull() ? u"null"_s : u"ok"_s).arg(list.sizeHintForRow(0)));
        CHECK(!picture->icon(0).isNull() && tree.visualItemRect(picture).height() == height);
        CHECK(tree.visualItemRect(item).height() == height && table.rowHeight(0) == height && list.sizeHintForRow(0) == height);

        // Строки чередуются, и чередование видно; у выпадающего списка -- нет.
        CHECK(tree.alternatingRowColors() && table.alternatingRowColors() && list.alternatingRowColors());
        CHECK(page.palette().color(QPalette::Base) != page.palette().color(QPalette::AlternateBase));
        QComboBox combo{&page};
        combo.addItems({u"a"_s, u"b"_s});
        combo.show();
        combo.showPopup();
        CHECK(!combo.view()->alternatingRowColors());
        combo.hidePopup();
    }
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
    if(name == u"program") checkFitted(), testProgram();
    else if(name == u"scriptapi") testScriptApi();
    else if(name == u"scriptdocs") testScriptDocs();
    else if(name == u"examples") testExamples();
    else if(name == u"scripteditor") testScriptEditor();
    else if(name == u"debugger") testDebugger();
    else if(name == u"options") testOptions();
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
