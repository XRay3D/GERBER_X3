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
#pragma once

#include "commandline.h"

#include <QCommandLineParser>

class AbstractFile;
class MainWindow;

// Командная строка: разбор ключей и команд, очередь и исполнение. Что умеют
// команды, знают плагины и эта же программа -- см. commandline.h.
//
// Команды идут друг за другом: следующая начинается, когда прежняя кончила
// всё, что запустила, -- разбор файлов, расчёт УП. Времени никто не отмеряет.
class CommandLine {
public:
    // Ключи запуска. Нужны ещё до QApplication: от них зависят и платформа
    // (без окна), и графика, и то, что пойдёт в журнал.
    struct Options {
        bool batch{};     // без окна и с выходом в конце
        bool scripted{};  // --batch, -c, --script, --help <команда>: отвечать на вопросы некому
        bool keepGoing{}; // отказ одной команды не отменяет остальных
        bool verbose{};   // журнал программы -- в stderr
        QString help;     // справка по команде; "commands" -- перечень
    };
    static void declare(QCommandLineParser& parser);
    static Options options(int argc, char** argv);

    // Настройки на время сценария: те же, что у человека, но записанное в них
    // пропадает вместе с объектом, а полей форм в них нет -- незаданные
    // параметры команды берут стандартные значения, а не последние из окна.
    static void isolateSettings(const QString& dir);

    CommandLine(MainWindow& window, const Options& options, const QCommandLineParser& parser);

    // Есть что исполнять (одни лишь имена файлов -- не сценарий).
    bool empty() const { return lines_.empty() && options_.help.isEmpty(); }
    // Файлы, которые открывает само окно: сценария нет.
    const QStringList& files() const { return files_; }
    // Исполнить всё. Зовётся из цикла событий: внутри она ждёт расчётов.
    void run();

private:
    struct Line {
        QString text;
        QString where; // откуда строка, для сообщения об ошибке
    };
    MainWindow& window_;
    Options options_;
    std::vector<Line> lines_;
    QStringList files_;
    std::vector<Cli::Command> commands_;
    QStringList toolpaths_; // какие из них считают УП
    int exitCode_{};
    bool quit_{};
    bool ownTools_{}; // команда tools file=... заменила базу инструментов

    void addScript(const QString& path);

    std::vector<Cli::Command> commands();
    void execute(const QString& text);
    void printHelp();

    void open(const QStringList& files);
    void openProject(const QString& path);
    static void setArea(const QString& text);
    static void setView(const Cli::Values& values);
    void readTools(const QString& path);
    void waitLoading();
    void select(const Cli::Values& values);
    void setProperties(const Cli::Values& values);
    void saveGCode(const Cli::Values& values);
    static std::vector<Cli::Param> postParams();
    static void choosePost(const Cli::Values& values);
    static std::vector<Cli::Param> scriptParams();
    static void chooseScript(const Cli::Values& values);

    static std::vector<QString> split(const QString& text);
};
