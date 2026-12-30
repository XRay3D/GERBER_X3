/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.0.1                                                           *
 * Date      :  December 29, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "cli.h"

#include "abstract_file.h"
#include "abstract_shape.h"
#include "gc_file.h"
#include "gc_form.h"
#include "gc_generator.h"
#include "gc_plugin.h"
#include "gc_post.h"
#include "gc_types.h"
#include "gi.h"
#include "gi_point.h"
#include "graphicsview.h"
#include "mainwindow.h"
#include "project.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTimer>
#include <cstdio>

using namespace Qt::Literals;

namespace {

QString quoted(QString value) { return u'"' + value.remove(u'"') + u'"'; }

void printError(const QString& text) {
    const QByteArray line = "GGEasy: " + text.toLocal8Bit() + '\n';
    std::fwrite(line.constData(), 1, size_t(line.size()), stderr);
    std::fflush(stderr);
}

} // namespace

//------------------------------------------------------------------------------
// Запуск

void CommandLine::declare(QCommandLineParser& parser) {
    parser.addOptions({
        {u"batch"_s,                         u"Run the commands without a window and exit."_s                                       },
        {QStringList{u"c"_s, u"command"_s},  u"Run one command, see below; can be repeated."_s, u"command"_s                        },
        {u"script"_s,                        u"Run the commands from a file, one per line; \"-\" is the standard input."_s, u"file"_s},
        {u"keep-going"_s,                    u"Go on after a failed command; the exit code is that of the first failure."_s         },
        {u"verbose"_s,                       u"With commands: write the log of the program to the standard error output."_s         },
    });
}

CommandLine::Options CommandLine::options(int argc, char** argv) {
    QStringList args;
    for(int i{}; i < argc; ++i) args << QString::fromLocal8Bit(argv[i]);
    QCommandLineParser parser;
    declare(parser);
    parser.addOption(QCommandLineOption{QStringList{u"h"_s, u"help"_s, u"help-all"_s, u"v"_s, u"version"_s}});
    parser.parse(args); // ключи Qt и --opengl останутся неизвестными, их разберут потом
    Options options;
    options.batch = parser.isSet(u"batch"_s);
    options.verbose = parser.isSet(u"verbose"_s);
    options.keepGoing = parser.isSet(u"keep-going"_s);
    if(parser.isSet(u"help"_s)) { // справке и версии экран не нужен
        options.help = parser.positionalArguments().value(0);
        options.batch = true;
    }
    options.scripted = options.batch || parser.isSet(u"command"_s) || parser.isSet(u"script"_s);
    return options;
}

void CommandLine::isolateSettings(const QString& dir) {
    // Группы, в которых формы обработок хранят последние значения полей:
    // конструкторы форм и DepthForm (по имени обработки).
    static const QStringList forms{
        u"Profile"_s, u"PocketOffset"_s, u"PocketRasterForm"_s, u"PocketRaster"_s, u"HatchingForm"_s, u"CrossHatch"_s,
        u"VoronoiForm"_s, u"Voronoi"_s, u"Thermal"_s, u"DrillForm"_s, u"Drilling"_s, u"ThreadForm"_s, u"Threading"_s};
    const QSettings user;
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir);
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, dir);
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings copy;
    for(const QString& key: user.allKeys())
        if(!forms.contains(key.section(u'/', 0, 0)) && key != u"MainWindow/project")
            copy.setValue(key, user.value(key));
}

CommandLine::CommandLine(MainWindow& window, const Options& options, const QCommandLineParser& parser)
    : window_{window}
    , options_{options} {
    files_ = parser.positionalArguments();
    if(!options.help.isEmpty()) {
        files_.clear();
        return;
    }

    if(options.scripted && !files_.isEmpty()) {
        QString text = u"open"_s;
        for(const QString& file: files_) text += u" file="_s + quoted(file);
        lines_.push_back({text, u"files"_s});
        files_.clear();
    }
    // В том порядке, в котором ключи стоят в командной строке.
    QStringList commands = parser.values(u"command"_s), scripts = parser.values(u"script"_s);
    for(const QString& name: parser.optionNames())
        if((name == u"c" || name == u"command") && !commands.isEmpty()) {
            const QString text = commands.takeFirst();
            lines_.push_back({text, text});
        } else if(name == u"script" && !scripts.isEmpty())
            addScript(scripts.takeFirst());
    if(options.batch) lines_.push_back({u"quit"_s, {}});
}

void CommandLine::addScript(const QString& path) {
    QFile file{path};
    if(path == u"-" ? !file.open(stdin, QFile::ReadOnly) : !file.open(QFile::ReadOnly)) {
        lines_.push_back({{}, u"%1: %2"_s.arg(path, file.errorString())});
        return;
    }
    const QString text = QString::fromUtf8(file.readAll());
    for(int number{}; const QString& line: text.split(u'\n')) {
        ++number;
        const QString command = line.trimmed();
        if(command.isEmpty() || command.startsWith(u'#')) continue;
        lines_.push_back({command, u"%1:%2: %3"_s.arg(path).arg(number).arg(command)});
    }
}

// Слова через пробел; в кавычках, двойных или одинарных, пробел -- часть слова.
// Обратная косая черта ничего не значит: в Windows она стоит в путях.
std::vector<QString> CommandLine::split(const QString& text) {
    std::vector<QString> words;
    QString word;
    QChar quote;
    bool inside{};
    for(const QChar c: text)
        if(!quote.isNull()) {
            if(c == quote) quote = {};
            else word += c;
        } else if(c == u'"' || c == u'\'') {
            quote = c;
            inside = true; // "" -- тоже слово
        } else if(c.isSpace()) {
            if(inside) words.push_back(std::exchange(word, {}));
            inside = false;
        } else {
            word += c;
            inside = true;
        }
    if(!quote.isNull()) throw Cli::UsageError{u"the quote %1 is not closed"_s.arg(quote)};
    if(inside) words.push_back(word);
    return words;
}

void CommandLine::run() {
    commands_ = commands();
    if(!options_.help.isEmpty()) {
        printHelp();
        return QCoreApplication::exit(exitCode_);
    }
    for(const Line& line: lines_) {
        try {
            if(line.text.isEmpty()) throw Cli::Error{line.where};
            execute(line.text);
            Cli::check();
        } catch(const Cli::Error& error) {
            printError(line.text.isEmpty() ? line.where : line.where + u": "_s + error.message());
            if(!exitCode_) exitCode_ = dynamic_cast<const Cli::UsageError*>(&error) ? 2 : 1;
            if(!options_.keepGoing) break;
        }
        if(quit_) break;
    }
    window_.resetToolPathsActions(); // форма последней команды -- из дока
    if(ownTools_ && !quit_) { // и база инструментов в оставшемся окне -- снова его, а не сценария
        App::toolHolder().setTools({});
        App::toolHolder().readTools();
    }
    if(quit_ || options_.batch)
        QCoreApplication::exit(exitCode_);
    else if(options_.scripted)
        Cli::stop(); // окно остаётся человеку
}

void CommandLine::execute(const QString& text) {
    const std::vector<QString> words = split(text);
    if(words.empty()) return;
    const auto command = r::find(commands_, words.front(), &Cli::Command::name);
    if(command == commands_.end())
        throw Cli::UsageError{u"unknown command \"%1\"; \"GGEasy --help commands\" lists them"_s.arg(words.front())};

    Cli::Values values;
    for(const QString& word: words | v::drop(1)) {
        // Имя параметра -- до первого «=». Слово без него -- значение первого.
        const qsizetype equal = word.indexOf(u'=');
        const QString name = equal < 0 ? QString{} : word.first(equal);
        const auto param = r::find_if(command->params, [&name](const Cli::Param& param) { return param.matches(name); });
        if(param == command->params.end()) {
            if(equal > 0 || command->params.empty())
                throw Cli::UsageError{u"unknown parameter \"%1\"; \"GGEasy --help %2\" lists them"_s.arg(name.isEmpty() ? word : name, command->name)};
            values.items.emplace_back(command->params.front().name, word);
        } else
            values.items.emplace_back(name, word.sliced(equal + 1));
    }
    for(const Cli::Param& param: command->params) {
        const auto count = values.all(param.name).size();
        if(count > 1 && !param.many) throw Cli::UsageError{u"%1 is given twice"_s.arg(param.name)};
        if(!count && param.required) throw Cli::UsageError{u"%1 is required: %1=%2"_s.arg(param.name, param.value)};
    }
    // Форма прошлой команды уходит из дока: показанная заново, она перечитает
    // проект -- списки файлов и отверстий строятся при показе.
    window_.resetToolPathsActions();
    // Рабочая область, о которой сценарий не сказал: без неё нижняя сторона
    // зеркалилась бы от случайной оси, а копии платы легли бы друг на друга.
    if(toolpaths_.contains(command->name) && App::project().worckRect().isEmpty()) setArea(u"all"_s);
    command->run(values);
}

//------------------------------------------------------------------------------
// Общие команды

std::vector<Cli::Command> CommandLine::commands() {
    using Cli::Command, Cli::Values;
    const QString yes = u"yes|no"_s;
    std::vector<Command> list{
        {u"open"_s, u"Open files or a .g2g project"_s,
         {{.name = u"file"_s, .value = u"<path>"_s, .help = u"file to open"_s, .required = true, .many = true}},
         [this](const Values& values) { open(values.all(u"file"_s)); }},
        {u"select"_s, u"Select items on the field; toolpaths are made from the selected"_s,
         {
             {.name = u"file"_s, .value = u"<name>|all|none|shapes"_s, .help = u"items of this file, * and ? are allowed; shapes - the drawn shapes"_s, .required = true, .many = true},
             {.name = u"type"_s, .value = u"<type>"_s, .help = u"only the files of this type: gerber, excellon, dxf, step..."_s},
             {.name = u"add"_s, .value = yes, .help = u"keep the previous selection"_s, .byDefault = u"no"_s},
         },
         [this](const Values& values) { select(values); }},
        {u"view"_s, u"Choose what of a Gerber, DXF or STEP file is on the field and can be selected"_s,
         {
             {.name = u"file"_s, .value = u"<name>|all"_s, .help = u"name of the file, * and ? are allowed"_s, .required = true, .many = true},
             {.name = u"as"_s, .value = u"areas|lines"_s, .help = u"areas - filled shapes, lines take their width; lines - the bare lines"_s, .required = true},
         },
         [](const Values& values) { setView(values); }},
        {u"set"_s, u"Heights, thicknesses and layout of the project"_s,
         {
             {.name = u"safe-z"_s, .value = u"<mm>"_s, .help = u"height of rapid moves between the parts"_s},
             {.name = u"clearance"_s, .value = u"<mm>"_s, .help = u"height of rapid moves within a part"_s},
             {.name = u"plunge"_s, .value = u"<mm>"_s, .help = u"height where the rapid descent ends"_s},
             {.name = u"board"_s, .value = u"<mm>"_s, .help = u"thickness of the board"_s},
             {.name = u"copper"_s, .value = u"<mm>"_s, .help = u"thickness of the copper"_s},
             {.name = u"glue"_s, .value = u"<mm>"_s, .help = u"largest gap closed when joining lines"_s},
             {.name = u"area"_s, .value = u"selected|all|<x1,y1,x2,y2>"_s, .help = u"work area: the bottom side is mirrored about its middle, the copies stand next to it"_s, .byDefault = u"all the files, set by the first toolpath"_s},
             {.name = u"home"_s, .value = u"<x,y>|auto"_s, .help = u"point where the toolpath starts and ends; auto - by the work area, as in the settings"_s},
             {.name = u"zero"_s, .value = u"<x,y>|auto"_s, .help = u"origin of the G-code; auto - by the work area, as in the settings"_s},
             {.name = u"steps"_s, .value = u"<x,y>"_s, .help = u"number of copies of the board: 2,3"_s},
             {.name = u"space"_s, .value = u"<x,y>"_s, .help = u"gap between the copies, mm"_s},
         },
         [this](const Values& values) { setProperties(values); }},
        {u"post"_s, u"Choose the postprocessor and its options"_s, postParams(), [](const Values& values) { choosePost(values); }},
        {u"gcode-script"_s, u"Options of the script that writes the G-code of an operation, or another script for it"_s, scriptParams(), [](const Values& values) { chooseScript(values); }},
        {u"save-gcode"_s, u"Write the toolpaths, one file for each"_s,
         {
             {.name = u"dir"_s, .value = u"<directory>"_s, .help = u"where to write; created if needed"_s, .required = true},
             {.name = u"toolpath"_s, .value = u"<name>"_s, .help = u"only these toolpaths, * and ? are allowed"_s, .byDefault = u"all"_s, .many = true},
             {.name = u"post"_s, .value = u"<post>"_s, .help = u"postprocessor, like the \"post\" command"_s},
         },
         [this](const Values& values) { saveGCode(values); }},
        {u"save-project"_s, u"Save the project"_s,
         {{.name = u"file"_s, .value = u"<path.g2g>"_s, .help = u"file to write"_s, .required = true}},
         [](const Values& values) {
             const QString path = values.value(u"file"_s);
             if(!App::project().save(path)) throw Cli::Error{u"cannot write %1: %2"_s.arg(path, App::project().lastError())};
             Cli::print(u"saved: "_s + path);
         }},
        {u"list"_s, u"Print the files and the toolpaths of the project"_s, {},
         [](const Values&) {
             for(auto* file: App::project().files())
                 Cli::print(u"%1\t%2"_s.arg(dynamic_cast<GCode::File*>(file) ? u"toolpath"_s : u"file"_s, file->shortName()));
         }},
        {u"tools"_s, u"Print the tool database (id, type, diameter, name) or take another one"_s,
         {{.name = u"file"_s, .value = u"<path>"_s, .help = u"tools.json to use in this run instead of the tool database of the program"_s}},
         [this](const Values& values) {
             if(values.has(u"file"_s)) return readTools(values.value(u"file"_s));
             static constexpr QStringView types[]{u"drill", u"end-mill", u"engraver", u"laser", u"thread-mill"};
             for(const auto& [id, tool]: App::toolHolder().tools())
                 if(tool.type() < std::ssize(types))
                     Cli::print(u"%1\t%2\t%3\t%4"_s.arg(int(id)).arg(types[tool.type()].toString(), Cli::number(tool.diameter()), tool.name()));
         }},
        {u"quit"_s, u"Close the program without questions"_s, {}, [this](const Values&) { quit_ = true; }},
    };

    std::vector<AbstractFilePlugin*> plugins{std::from_range, App::filePlugins() | v::values};
    plugins.append_range(App::gCodePlugins() | v::values);
    std::vector<Command> own;
    for(auto* plugin: plugins) own.append_range(plugin->commands());
    for(const auto& plugin: App::gCodePlugins() | v::values)
        for(const Command& command: plugin->commands()) toolpaths_ << command.name;
    r::sort(own, {}, &Command::name);
    list.append_range(std::move(own));
    return list;
}

void CommandLine::readTools(const QString& path) {
    QFile file{path};
    if(!file.open(QIODevice::ReadOnly)) throw Cli::Error{u"cannot open %1: %2"_s.arg(path, file.errorString())};
    const QJsonObject json = QJsonDocument::fromJson(file.readAll()).object();
    if(json[u"tools"_s].toArray().isEmpty()) throw Cli::Error{u"%1: there are no tools in the file"_s.arg(path)};
    App::toolHolder().setTools({});
    App::toolHolder().readTools(json);
    ownTools_ = true;
}

void CommandLine::waitLoading() {
    Cli::wait([this] { return window_.loadingBy_.isEmpty(); });
}

void CommandLine::openProject(const QString& path) {
    window_.dropProject();
    auto& project = App::project();
    if(!project.open(path)) throw Cli::Error{u"cannot open %1: %2"_s.arg(path, project.lastError())};
    if(!project.skipped().isEmpty())
        throw Cli::Error{u"%1 was not loaded completely: %2"_s.arg(path, project.skipped().join(u"; "_s))};
    window_.setCurrentFile(path);
}

void CommandLine::open(const QStringList& files) {
    for(const QString& file: files) {
        if(const QFileInfo info{file}; !info.isFile() || !info.isReadable())
            throw Cli::Error{u"cannot open %1: there is no such file"_s.arg(file)};
        if(file.endsWith(u".g2g"_s, Qt::CaseInsensitive))
            openProject(file);
        else
            window_.loadFile(file);
    }
    waitLoading();
    Cli::check();
    for(const QString& file: files)
        if(!file.endsWith(u".g2g"_s, Qt::CaseInsensitive) && App::project().contains(file) < 0)
            throw Cli::Error{u"cannot open %1"_s.arg(file)};
}

void CommandLine::select(const Cli::Values& values) {
    auto* scene = App::grView().scene();
    if(!Cli::toBool(u"add"_s, values.value(u"add"_s, u"no"_s))) scene->clearSelection();

    std::optional<uint32_t> type;
    if(values.has(u"type"_s)) {
        QStringList names;
        for(const auto& [id, plugin]: App::filePlugins()) {
            const auto name = QString::fromUtf8(plugin->typeName()).toLower();
            if(name.isEmpty()) continue;
            names << name;
            if(name == values.value(u"type"_s).toLower()) type = id;
        }
        if(!type) throw Cli::UsageError{u"type: \"%1\", expected one of: %2"_s.arg(values.value(u"type"_s), names.join(u", "_s))};
    }

    for(const QString& mask: values.all(u"file"_s)) {
        if(mask == u"none") continue;
        const bool all = mask == u"all", shapes = mask == u"shapes";
        int count{};
        for(QGraphicsItem* item: scene->items()) {
            // Как «Выделить всё», но без готовых УП: из них новые не делают.
            auto* gi = dynamic_cast<Gi::Item*>(item);
            if(!gi || !gi->isVisible() || gi->opacity() <= 0 || gi->type() == Gi::Type::Guide || !(gi->flags() & QGraphicsItem::ItemIsSelectable)) continue;
            const AbstractFile* file = gi->file();
            if(file && (dynamic_cast<const GCode::File*>(file) || (type && file->type() != *type))) continue;
            const bool shape = gi->type() >= Gi::Type::ShapeBegin && gi->type() < Gi::Type::ShapeEnd;
            if(!file && !shape) continue;
            const bool taken = shape ? shapes || (all && !type) : all || (!shapes && Cli::fits(mask, file->shortName()));
            if(!taken) continue;
            gi->setSelected(true);
            ++count;
        }
        if(!count) throw Cli::Error{u"%1: there is nothing to select"_s.arg(mask)};
    }
    Shapes::AbstractShape::dropSelectOrder(); // «Разница» считает от первой выделенной
}

void CommandLine::setView(const Cli::Values& values) {
    // Порядок -- как у первых двух видов каждого файла: Normal, Paths.
    const int type = Cli::toChoice(u"as"_s, values.value(u"as"_s), {u"areas"_s, u"lines"_s});
    for(const QString& mask: values.all(u"file"_s)) {
        int count{};
        for(auto* file: App::project().files()) {
            if(file->displayedTypes().size() < 2 || (mask != u"all" && !Cli::fits(mask, file->shortName()))) continue;
            file->setItemType(type);
            ++count;
        }
        if(!count) throw Cli::Error{u"%1: there is no Gerber, DXF or STEP file with this name"_s.arg(mask)};
    }
}

void CommandLine::setArea(const QString& text) {
    QRectF rect;
    if(text == u"selected" || text == u"all") {
        for(QGraphicsItem* item: App::grView().scene()->items()) {
            auto* gi = dynamic_cast<Gi::Item*>(item);
            if(!gi || !gi->isVisible() || dynamic_cast<const GCode::File*>(gi->file())) continue;
            if(text == u"all" ? gi->file() != nullptr : gi->isSelected()) rect |= gi->fillBoundingRect();
        }
        if(rect.isEmpty()) throw Cli::Error{u"area=%1: there is nothing on the field to take it from"_s.arg(text)};
    } else {
        const QStringList numbers = text.split(u',');
        if(numbers.size() != 4) throw Cli::UsageError{u"area: \"%1\", expected selected, all or x1,y1,x2,y2"_s.arg(text)};
        auto number = [&](int i) { return Cli::toNumber(u"area"_s, numbers[i]); };
        rect = QRectF{QPointF{number(0), number(1)}, QPointF{number(2), number(3)}}.normalized();
        if(rect.isEmpty()) throw Cli::UsageError{u"area: the work area is empty"_s};
    }
    App::project().setWorckRect(rect);
    App::layoutFrames().updateRect();
    Gi::Pin::resetPos(false); // ось зеркала нижней стороны -- посередине между штифтами
}

void CommandLine::setProperties(const Cli::Values& values) {
    if(values.items.empty()) throw Cli::UsageError{u"nothing to set"_s};
    auto& project = App::project();
    auto positive = [&values](const QString& name, double byDefault) {
        if(!values.has(name)) return byDefault;
        const double value = Cli::toNumber(name, values.value(name));
        if(value <= 0.0) throw Cli::UsageError{u"%1 must be greater than zero"_s.arg(name)};
        return value;
    };
    const double safeZ = positive(u"safe-z"_s, project.safeZ());
    const double clearance = positive(u"clearance"_s, project.clearence());
    const double plunge = positive(u"plunge"_s, project.plunge());
    // В окне эти поля подтягивают друг друга; здесь молча менять нельзя.
    if(plunge > clearance || clearance > safeZ)
        throw Cli::UsageError{u"the heights must go up: plunge %1, clearance %2, safe-z %3"_s
                .arg(Cli::number(plunge), Cli::number(clearance), Cli::number(safeZ))};
    project.setSafeZ(safeZ);
    project.setClearence(clearance);
    project.setPlunge(plunge);
    project.setBoardThickness(positive(u"board"_s, project.boardThickness()));
    project.setCopperThickness(positive(u"copper"_s, project.copperThickness()));
    project.setGlue(positive(u"glue"_s, project.glue()));

    auto pair = [&values](const QString& name) { return Cli::toPair(name, values.value(name)); };
    // Число копий и зазор двигают дом и ноль на места из настроек -- уже
    // заданные сценарием остаются, где были.
    const QPointF homePos = App::home().pos(), zeroPos = App::zero().pos();
    if(values.has(u"steps"_s)) {
        const auto [x, y] = pair(u"steps"_s);
        if(x < 1 || y < 1 || x > 1000 || y > 1000 || x != std::floor(x) || y != std::floor(y)) throw Cli::UsageError{u"steps: whole numbers from 1 expected"_s};
        project.setStepsX(uint(x));
        project.setStepsY(uint(y));
    }
    if(values.has(u"space"_s)) {
        const auto [x, y] = pair(u"space"_s);
        if(x < 0 || y < 0) throw Cli::UsageError{u"space must not be negative"_s};
        project.setSpaceX(x);
        project.setSpaceY(y);
    }
    App::home().setPos(homePos);
    App::zero().setPos(zeroPos);
    if(values.has(u"area"_s)) setArea(values.value(u"area"_s));
    auto place = [&](const QString& name, Gi::Marker& marker) {
        if(!values.has(name)) return;
        if(values.value(name) == u"auto") {
            if(project.worckRect().isEmpty()) setArea(u"all"_s);
            marker.resetPos(false);
        } else {
            marker.setPos({pair(name).first, pair(name).second});
        }
    };
    place(u"home"_s, App::home());
    place(u"zero"_s, App::zero());
    project.setHomePos(App::home().pos());
    project.setZeroPos(App::zero().pos());
    GCode::regenerateGCodeFiles();
}

namespace {

using GCode::kebab, GCode::Option;

// Параметры у каждого скрипта свои, а команда одна: в справке они все, с именами
// постов или обработок, у которых они есть.
void addOptions(std::vector<Cli::Param>& params, const QString& id, const std::vector<Option>& options) {
    for(const Option& option: options) {
        const QString name = kebab(option.name);
        if(const auto it = r::find(params, name, &Cli::Param::name); it != params.end()) {
            it->help.insert(it->help.indexOf(u':'), u", "_s + id);
            continue;
        }
        const QString values[]{u"yes|no"_s, u"<%1...%2>"_s.arg(Cli::number(option.min), Cli::number(option.max)),
            option.values.join(u'|'), u"<text>"_s};
        QString byDefault = option.byDefault.toString();
        if(option.type == Option::Bool) byDefault = option.byDefault.toBool() ? u"yes"_s : u"no"_s;
        if(option.type == Option::Number) byDefault = Cli::number(option.byDefault.toDouble());
        params.push_back({.name = name, .value = values[option.type], .help = id + u": "_s + (option.pathEnglish + QStringList{option.english}).join(u" / "_s) + (option.type == Option::Text ? u"; \\n starts a new line"_s : QString{}), .byDefault = byDefault});
    }
}

// Названные в команде параметры -- в настройки этого запуска. owner -- чьи они,
// known -- параметры самой команды.
void setOptions(const Cli::Values& values, const QStringList& known, const QString& group, const std::vector<Option>& options, const QString& owner) {
    QVariantMap given;
    for(const auto& [name, text]: values.items) {
        if(known.contains(name)) continue;
        const auto option = r::find(options, name, [](const Option& option) { return kebab(option.name); });
        if(option == options.end()) throw Cli::UsageError{u"%1 has no option %2"_s.arg(owner, name)};
        given[option->name] = GCode::optionValue(*option, name, text);
    }
    GCode::writeOptions(group, options, given);
}

// Имя обработки в командах -- как у команды, которая её строит.
std::map<QString, GCode::Plugin*> operations() {
    std::map<QString, GCode::Plugin*> list;
    for(auto* plugin: App::gCodePlugins() | v::values)
        if(const auto commands = plugin->commands(); !plugin->gcName().isEmpty() && commands.size()) list[commands.front().name] = plugin;
    return list;
}

} // namespace

std::vector<Cli::Param> CommandLine::postParams() {
    std::vector<Cli::Param> params{
        {.name = u"name"_s, .value = u"<post>"_s, .help = u"file name of the post without .js: grbl, grblhal, linuxcnc..."_s, .required = true}
    };
    for(const auto& info: GCode::Post::available()) addOptions(params, info.id, info.options);
    return params;
}

void CommandLine::choosePost(const Cli::Values& values) {
    using GCode::Post;
    const QString id = values.value(u"name"_s);
    const auto posts = Post::available();
    const auto info = r::find(posts, id, &Post::Info::id);
    if(info == posts.end()) {
        QStringList ids;
        for(const auto& post: posts) ids << post.id;
        throw Cli::UsageError{u"there is no post \"%1\"; there are: %2"_s.arg(id, ids.join(u", "_s))};
    }
    setOptions(values, {u"name"_s}, Post::optionsGroup(id), info->options, u"the post "_s + id);
    App::gcSettings().postId_ = id;
    Post& post = App::gcSettings().post();
    post.readOptionValues();
    if(const QString error = post.error(); !error.isEmpty()) throw Cli::Error{error};
    GCode::regenerateGCodeFiles();
}

std::vector<Cli::Param> CommandLine::scriptParams() {
    std::vector<Cli::Param> params{
        {.name = u"operation"_s, .value = u"<operation>"_s, .help = u"name of the command that builds it: profile, drilling, pocket-offset..."_s, .required = true},
        {.name = u"file"_s, .value = u"<path>"_s, .help = u"another script to write the G-code of this operation"_s, .byDefault = u"as in the settings"_s},
    };
    for(const auto& [name, plugin]: operations())
        addOptions(params, name, GCode::Generator::read(App::gcSettings().scriptPath(plugin->gcName())).options);
    params.push_back({.name = u"<option>"_s, .value = u"<value>"_s, .help = u"an option declared by your own script, its name with dashes: lead-in=0.5"_s});
    return params;
}

void CommandLine::chooseScript(const Cli::Values& values) {
    const QString name = values.value(u"operation"_s);
    const auto known = operations();
    const auto operation = known.find(name);
    if(operation == known.end())
        throw Cli::UsageError{u"there is no operation \"%1\"; there are: %2"_s.arg(name, (known | v::keys | r::to<QStringList>()).join(u", "_s))};
    const QString gcName = operation->second->gcName();
    if(values.has(u"file"_s)) App::gcSettings().setScriptPath(gcName, QFileInfo{values.value(u"file"_s)}.absoluteFilePath());
    const auto info = GCode::Generator::read(App::gcSettings().scriptPath(gcName));
    if(!info.ok()) throw Cli::Error{info.error};
    setOptions(values, {u"operation"_s, u"file"_s}, GCode::Generator::optionsGroup(gcName), info.options, u"the script of %1"_s.arg(name));
    GCode::regenerateGCodeFiles();
}

void CommandLine::saveGCode(const Cli::Values& values) {
    if(values.has(u"post"_s)) execute(u"post "_s + quoted(values.value(u"post"_s)));

    auto files = App::project().files<GCode::File>();
    if(const QStringList masks = values.all(u"toolpath"_s); !masks.isEmpty())
        std::erase_if(files, [&masks](GCode::File* file) {
            return r::none_of(masks, [file](const QString& mask) { return Cli::fits(mask, file->shortName()) || Cli::fits(mask, file->programName()); });
        });
    if(files.empty()) throw Cli::Error{u"there are no toolpaths to write"_s};

    const QString dir = values.value(u"dir"_s);
    if(!QDir{}.mkpath(dir)) throw Cli::Error{u"cannot create the directory %1"_s.arg(dir)};
    std::set<QString> names;
    for(auto* file: files) {
        const QString path = dir + u'/' + file->shortName() + u'.' + App::gcSettings().fileExtension();
        if(!names.insert(path.toLower()).second)
            throw Cli::Error{u"two toolpaths are named \"%1\": give them different names (name=)"_s.arg(file->shortName())};
        const QString label = file->name(); // запись переименовала бы УП в путь файла
        const bool ok = file->save(path);
        file->setFileName(label);
        if(!ok) throw Cli::Error{u"cannot write %1: %2"_s.arg(path, file->saveError())};
        Cli::print(u"saved: "_s + path);
    }
}

//------------------------------------------------------------------------------
// Справка

void CommandLine::printHelp() {
    auto width = [](const auto& items, auto name) {
        qsizetype width{};
        for(const auto& item: items) width = std::max(width, std::invoke(name, item).size());
        return int(width) + 2;
    };
    if(options_.help == u"commands") {
        const int column = width(commands_, &Cli::Command::name);
        for(const Cli::Command& command: commands_)
            Cli::print(u"  "_s + command.name.leftJustified(column) + command.help);
        Cli::print(u"\nParameters of a command: GGEasy --help <command>"_s);
        return;
    }
    const auto command = r::find(commands_, options_.help, &Cli::Command::name);
    if(command == commands_.end()) {
        printError(u"unknown command \"%1\"; \"GGEasy --help commands\" lists them"_s.arg(options_.help));
        exitCode_ = 2;
        return;
    }
    Cli::print(command->name + u" - "_s + command->help);
    const auto text = [](const Cli::Param& param) -> QString { return param.name + u'=' + param.value; };
    const int column = std::min(width(command->params, text), 40);
    for(const Cli::Param& param: command->params) {
        QString line = u"  "_s + text(param).leftJustified(column);
        if(text(param).size() >= column) line += u"\n  "_s + QString{column, u' '};
        line += param.help;
        QStringList notes;
        if(param.required) notes << u"required"_s;
        if(param.many) notes << u"can be repeated"_s;
        if(!param.byDefault.isEmpty()) notes << u"default: "_s + param.byDefault;
        if(!notes.isEmpty()) line += u" ("_s + notes.join(u", "_s) + u')';
        Cli::print(line);
    }
}
