/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "abstract_fileplugin.h"
#include "gc_plugin.h"
#include "gc_types.h"
#include "mainwindow.h"
#include "openglcheck.h"
#include "settingsdialog.h"
#include "shapepluginin.h"
#include "stacktrace_and_logs.h"
#include "tool_database.h"
#include "version.h"

#include <QCommandLineParser>
#include <QDir>
#include <QPluginLoader>
#include <QStandardPaths>
#include <QTimer>

int main(int argc, char* argv[]) {
    stacktraceAndOutput();

    QApplication::setAttribute(Qt::AA_Use96Dpi);

    qputenv("QT_ENABLE_HIGHDPI_SCALING", "0"_ba);

    // qputenv("QT_QPA_PLATFORM", "windows:darkmode=1"_ba); // 1|2

    Q_INIT_RESOURCE(resources);

    // Имена нужны до QApplication: по ним OpenGlCheck ищет QSettings и каталог
    // для маркера незавершённого старта.
    QApplication::setApplicationName(u"GGEasy"_s);
    QApplication::setOrganizationName(VER_COMPANYNAME_STR);
    QApplication::setApplicationVersion(VER_PRODUCTVERSION_STR);

    // Выбор режима OpenGL. Только до QApplication: атрибуты Qt::AA_Use*OpenGL
    // и QT_OPENGL читаются при её конструировании.
    OpenGlCheck::selectMode(argc, argv);

    QApplication app{argc, argv};
#if !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
    // Значок окон и панели задач. В Windows он берётся из ресурса exe, в macOS
    // из GGEasy.app (там setWindowIcon подменил бы значок в Dock), в Linux
    // его задают сами; имя .desktop-файла -- для Wayland и панелей, которые
    // ищут значок по нему (packaging/linux/ggeasy.desktop).
    QApplication::setWindowIcon(QIcon{u":/256.png"_s});
    QGuiApplication::setDesktopFileName(u"ggeasy"_s);
#endif

    // Разбор -- сразу за QApplication: --help и --version печатают своё и
    // выходят, не показав заставку и не загрузив плагины. Переводы ещё не
    // поставлены, поэтому текст -- английский, как у ключей самого Qt.
    QCommandLineParser parser;
    parser.setApplicationDescription(uR"(Gerber, Excellon and DXF to G-code converter.

Script commands (for automated runs, written after the files, without dashes;
run one after another about 15 s apart):
  OpenProject=<path>  open a .g2g project
  Post=<name>         use this postprocessor for the run (grbl, linuxcnc, ...)
  SaveGCode=<dir>     write all toolpaths of the project into the directory
  SaveProject=<path>  save the project
  Quit                close the program

Example:
  GGEasy OpenProject=board.g2g Post=grbl SaveGCode=out Quit)"_s);
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(u"files"_s, u"Gerber, Excellon or DXF files, or a .g2g project, to open."_s, u"[files...]"_s);
    parser.addPositionalArgument(u"commands"_s, u"Script commands, see above."_s, u"[commands...]"_s);
    // Значение читает OpenGlCheck::selectMode ещё до QApplication; здесь ключ
    // объявлен, чтобы process() не отверг его как неизвестный и чтобы он попал
    // в --help.
    parser.addOption(OpenGlCheck::commandLineOption());
    // process() сам завершает процесс на --help, --version и ошибке ключей.
    // Графику при этом никто не трогал: маркер незавершённого старта надо
    // снять, иначе следующий запуск понизит режим OpenGL.
    if(!parser.parse(app.arguments()) || parser.isSet(u"help"_s) || parser.isSet(u"help-all"_s) || parser.isSet(u"version"_s))
        OpenGlCheck::markStartupSucceeded();
    parser.process(app);

    // #ifdef Q_OS_WIN
    // QSettings settings{u"HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"_s, QSettings::NativeFormat};
    // if (settings.value(u"AppsUseLightTheme"_s) == 0) {
    // qApp->setStyleSheet(u"QToolTip { color: #ffffff; background-color: #2a82da; border: 1px solid white; }"_s);
    // }
    // #endif

    [[maybe_unused]] App appSingleton;
    [[maybe_unused]] GCode::Settings gcSingleton;
    App::setGcSettings(&gcSingleton);
    App::settingsPath() = QStandardPaths::standardLocations(QStandardPaths::AppDataLocation).constFirst();
    App::toolHolder().readTools();

    if(QDir dir(App::settingsPath()); !dir.exists())
        dir.mkpath(App::settingsPath());

    // Закадровая проверка драйвера -- до первого QOpenGLWidget: он создаётся
    // уже в конструкторе GraphicsView внутри MainWindow.
    OpenGlCheck::probe();
    // QSettings::setDefaultFormat(QSettings::IniFormat);
    // QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, {});

    // WTF ??? QGLFormat glf = QGLFormat::defaultFormat();
    // glf.setSampleBuffers(true);
    // glf.setSamples(16);
    // QGLFormat::setDefaultFormat(glf);

    { // Splash Screen
        auto splash = new QSplashScreen{QPixmap{u":/256.png"_s}};
        splash->setAttribute(Qt::WA_DeleteOnClose);
        splash->show();
        splash->connect(splash, &QObject::destroyed, splash, [] { App::setSplashScreen(nullptr); });
        App::setSplashScreen(splash);
    }

    { // Translate
        QSettings settings;
        settings.beginGroup(u"MainWindow"_s);
        QString locale(settings.value(u"locale"_s).toString());
        if(locale.isEmpty())
            locale = QLocale().name().left(2);
        settings.setValue(u"locale"_s, locale);
        settings.endGroup();
        MainWindow::translate(locale);
    }

    if(0) return ToolDatabase{}.exec();

    // Инстансы плагинов удаляются ЗДЕСЬ, а не статическим деструктором Qt
    // (QLibraryStore::cleanup при __cxa_finalize): тот срабатывает уже после
    // разрушения QApplication, и деструкторы форм/редакторов плагинов
    // (QSettings, QWidget) падают. Объявлено до mainWin, чтобы разрушиться
    // после неё: сцена и модели ещё держат объекты плагинов и ходят в них.
    // Сами .so при этом не выгружаются (см. комментарий после app.exec()).
    struct PluginHolder {
        std::vector<std::unique_ptr<QPluginLoader>> loaders;
        ~PluginHolder() {
            for(auto& loader: loaders)
                if(loader->isLoaded()) delete loader->instance();
        }
    } pluginHolder;
    auto& loaders = pluginHolder.loaders;

    MainWindow mainWin;
    mainWin.setObjectName(u"MainWindow"_s);

    /*
    Platform        Valid suffixes
    Windows         .dll, .DLL
    Unix/Linux      .so
    AIX             .a
    HP-UX           .sl, .so (HP-UXi)
    macOS and iOS .dylib, .bundle, .so
    */
#ifdef Q_OS_MACOS
    const auto suffix = u"*.dylib"_s;
#elif defined(Q_OS_UNIX)
    const auto suffix = u"*.so"_s;
#elif defined(Q_OS_WIN)
    const auto suffix = u"*.dll"_s;
#else
    static_assert(false, u"Select OS"_s);
#endif

    // load plugins
    QDir dir(Paths::plugins());
    if(dir.exists()) { // Поиск всех файлов в папке u"plugins"_s
        QStringList listFiles(dir.entryList(QStringList(suffix), QDir::Files));
        auto text = QObject::tr("Load plugin %1\n\n\n");
        for(const auto& str: listFiles) { // Проход по всем файлам
            App::splashScreen().showMessage(text.arg(str),
                Qt::AlignBottom | Qt::AlignHCenter, Qt::white);
            loaders.emplace_back(std::make_unique<QPluginLoader>(dir.absolutePath() + u"/"_s + str));
            if(auto* pobj = loaders.back()->instance(); pobj) { // Загрузка плагина
                // Второй плагин того же типа (две копии .so) не регистрируем:
                // иначе его метаданные перетрут первые, а работать будет первый.
                auto registered = [&](auto& map, auto* plugin) -> PluginData* {
                    auto [it, inserted] = map.try_emplace(plugin->type(), plugin);
                    if(!inserted) qWarning() << str << "duplicate plugin type" << plugin->type() << "-- skipped";
                    return inserted ? it->second : nullptr;
                };
                // Project::open ищет плагин по хешу имени типа из файла проекта:
                // разойдись он с type() -- элементы молча не загрузятся.
                auto checkType = [&str](const AbstractFilePlugin* plugin) {
                    if(const auto name = plugin->typeName(); !name.empty() && md5::hash32(name) != plugin->type())
                        qCritical() << str << "type() is not the hash of" << QLatin1StringView{name}
                                    << "-- its files will not load from projects";
                };
                PluginData* pd{};
                if(auto* gCode = qobject_cast<GCode::Plugin*>(pobj))
                    checkType(gCode), pd = registered(App::gCodePlugins(), gCode);
                else if(auto* file = qobject_cast<AbstractFilePlugin*>(pobj))
                    checkType(file), pd = registered(App::filePlugins(), file);
                else if(auto* shape = qobject_cast<Shapes::Plugin*>(pobj))
                    pd = registered(App::shapePlugins(), shape);
                if(!pd) continue;
                pd->setInfo(loaders.back()
                        ->metaData()
                        .value(u"MetaData"_s)
                        .toObject());
            } else {
                qDebug() << str << loaders.back()->errorString();
                loaders.pop_back();
            }
        }
    }

    SettingsDialog();
    App::grView().applyColors(); // вид создан раньше, чем прочитаны настройки
    MainWindow::updateTheme();
    mainWin.init(); // connect plugins

    // argc/argv держит QApplication по ссылке: не трогаем, берём копию без argv[0].
    std::vector<std::string_view> cli{
        std::from_range, std::span{argv + 1, static_cast<size_t>(argc > 0 ? argc - 1 : 0)}
    };
    const bool scripted = mainWin.cli(cli);

    for(const QString& fileName: parser.positionalArguments())
        mainWin.loadFile(fileName);

    mainWin.show();
    App::splashScreen().finish(&mainWin);

    // Только теперь: окно с логом появилось вместе с mainWin, а проверка
    // графики отработала задолго до неё.
    OpenGlCheck::logStatus();

    // Маркер снимаем с задержкой: контекст GL создаётся и первый кадр рисуется
    // уже после show(), и валится драйвер обычно именно там. Снять маркер
    // раньше -- значит не заметить падение и загрузиться так же в следующий раз.
    QTimer::singleShot(5000, &mainWin, [] { OpenGlCheck::markStartupSucceeded(); });

    // О новой версии -- только человеку: не сценарию из командной строки и не
    // прогону без экрана (offscreen/minimal), чтобы проверки не ходили в сеть.
    // Явно заданный GGEASY_UPDATE_URL -- просьба проверить и без экрана.
    const auto platform = QGuiApplication::platformName();
    const bool headless = platform == u"offscreen"_s || platform == u"minimal"_s;
    if(!scripted && (!headless || qEnvironmentVariableIsSet("GGEASY_UPDATE_URL")))
        mainWin.checkForUpdates();

    int retCode = app.exec();
    // Вышли штатно раньше таймера -- драйвер не падал, понижать режим не за что.
    OpenGlCheck::markStartupSucceeded();

    // Плагины на выходе НЕ выгружаются: в сцене и моделях к этому моменту
    // ещё живут объекты с vtable из .so (шейпы, элементы файлов), и dlclose
    // до их разрушения — гарантированный крэш. Процесс завершается, ОС
    // освободит библиотеки сама.

    return retCode;
}
