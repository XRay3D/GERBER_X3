/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                          *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "openglcheck.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QSettings>
#include <QStandardPaths>
#include <QStringList>
#include <optional>
#include <ranges>
#include <string_view>

using namespace Qt::Literals;

namespace OpenGlCheck {

namespace {

constexpr auto settingsKey = "Viewer/openGlMode";
constexpr auto markerName = "opengl-startup.lock";

// Свойства QCoreApplication -- единственное состояние, общее для exe и плагинов.
constexpr auto propMode = "ggeasy_opengl_mode";
constexpr auto propAvailable = "ggeasy_opengl_available";
constexpr auto propProbed = "ggeasy_opengl_probed";
constexpr auto propDriver = "ggeasy_opengl_driver";
constexpr auto propReason = "ggeasy_opengl_reason";

Mode mode_{Mode::Auto};
bool available_{};
bool probed_{};
QString markerPath_;
QString driverInfo_;
// Исходная строка (QT_TRANSLATE_NOOP) и её аргументы. Режим выбирается ещё до
// QApplication и переводчиков, а язык меняют на ходу, поэтому причина
// переводится, только когда её показывают.
QStringList reason_;
QString unknownMode_; // что просили в --opengl / GGEASY_OPENGL, если режима такого нет

void setReason(const char* source, const QStringList& args = {}) {
    reason_ = QStringList{QString::fromLatin1(source)} + args;
}

QString toString(Mode m) {
    switch(m) {
    case Mode::Auto    : return u"auto"_s;
    case Mode::Desktop : return u"desktop"_s;
    case Mode::Software: return u"software"_s;
    case Mode::Off     : return u"off"_s;
    }
    return u"auto"_s;
}

std::optional<Mode> fromString(QStringView s) {
    const auto v = s.trimmed().toString().toLower();
    if(v == u"auto"_s) return Mode::Auto;
    if(v == u"desktop"_s || v == u"hardware"_s) return Mode::Desktop;
    if(v == u"software"_s || v == u"sw"_s) return Mode::Software;
    if(v == u"off"_s || v == u"none"_s || v == u"disabled"_s) return Mode::Off;
    return {};
}

// Порядок понижения: не завелось железо -- пробуем программный GL, не завёлся
// и он -- обходимся без GL совсем. Если рухнул даже режим без GL, виновата не
// видеокарта: возвращаемся к Auto, чтобы не сидеть на растре вечно.
Mode degrade(Mode attempted) {
    switch(attempted) {
    case Mode::Auto:
    case Mode::Desktop : return Mode::Software;
    case Mode::Software: return Mode::Off;
    case Mode::Off     : return Mode::Auto;
    }
    return Mode::Software;
}

std::optional<Mode> explicitMode(int argc, char** argv) {
    if(qEnvironmentVariableIsSet("GGEASY_OPENGL"))
        if(const QString value = qEnvironmentVariable("GGEASY_OPENGL"); auto m = fromString(value))
            return m;
        else
            unknownMode_ = value;

    QStringList args;
    args.reserve(argc);
    for(int i{}; i < argc; ++i)
        args << QString::fromLocal8Bit(argv[i]);

    const auto option = commandLineOption();
    QCommandLineParser parser;
    parser.addOption(option);
    // parse(), а не process(): QApplication ещё нет, а до остальных ключей и
    // до имён файлов нам дела нет -- parse() сложит их в unknownOptionNames,
    // разберёт что знает и вернёт управление, ничего не печатая и не выходя.
    parser.parse(args);
    if(!parser.isSet(option)) return {};
    auto m = fromString(parser.value(option));
    unknownMode_ = m ? QString{} : parser.value(option);
    return m;
}

} // namespace

QCommandLineOption commandLineOption() {
    return {u"opengl"_s, u"Graphics backend: auto|desktop|software|off"_s, u"mode"_s};
}

void selectMode(int argc, char** argv) {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    markerPath_ = dir + u'/' + QString::fromLatin1(markerName);

    QSettings settings;
    Mode m = fromString(settings.value(QString::fromLatin1(settingsKey)).toString()).value_or(Mode::Auto);

    if(const auto forced = explicitMode(argc, argv)) {
        // Заданный руками режим запоминаем: чтобы разово подобранный рабочий
        // вариант не приходилось указывать при каждом запуске, а --opengl=auto
        // сбрасывал накопленную деградацию.
        m = *forced;
        setReason(QT_TRANSLATE_NOOP("OpenGlCheck", "set explicitly (GGEASY_OPENGL / --opengl)"));
        settings.setValue(QString::fromLatin1(settingsKey), toString(m));
    } else if(QFile marker{markerPath_}; marker.exists()) {
        Mode attempted = m;
        if(marker.open(QIODevice::ReadOnly)) {
            if(auto parsed = fromString(QString::fromLatin1(marker.readAll().trimmed())))
                attempted = *parsed;
            marker.close();
        }
        m = degrade(attempted);
        setReason(QT_TRANSLATE_NOOP("OpenGlCheck", "the previous start failed while initializing the graphics (mode %1), lowered to %2"),
            {toString(attempted), toString(m)});
        settings.setValue(QString::fromLatin1(settingsKey), toString(m));
    } else if(m != Mode::Auto) {
        setReason(QT_TRANSLATE_NOOP("OpenGlCheck", "saved from previous starts"));
    }

    mode_ = m;

    switch(mode_) {
    case Mode::Software:
        qputenv("QT_OPENGL", "software");
        QCoreApplication::setAttribute(Qt::AA_UseSoftwareOpenGL);
        break;
    case Mode::Desktop:
        qputenv("QT_OPENGL", "desktop");
        QCoreApplication::setAttribute(Qt::AA_UseDesktopOpenGL);
        break;
    case Mode::Auto:
    case Mode::Off:
        break;
    }

    // Маркер кладём до первого обращения к драйверу: если он утащит процесс за
    // собой, следующий запуск об этом узнает.
    QDir{}.mkpath(dir);
    QFile marker{markerPath_};
    if(!marker.open(QIODevice::WriteOnly | QIODevice::Truncate)
        || marker.write(toString(mode_).toLatin1()) < 0 || !marker.flush())
        // Без маркера падение драйвера не будет замечено при следующем запуске.
        qWarning() << "OpenGlCheck: cannot write marker" << markerPath_ << marker.errorString();
}

static void probeImpl() {
    probed_ = true;

    if(mode_ == Mode::Off) {
        available_ = false;
        if(reason_.isEmpty()) setReason(QT_TRANSLATE_NOOP("OpenGlCheck", "turned off by the off mode"));
        return;
    }

    // Headless-плагины QPA закадровый контекст создают исправно, а вот
    // QOpenGLWidget в них не работает: Qt ругается в лог и рисует мимо.
    if(const auto platform = QGuiApplication::platformName();
        platform == u"offscreen"_s || platform == u"minimal"_s) {
        available_ = false;
        setReason(QT_TRANSLATE_NOOP("OpenGlCheck", "the %1 platform does not support QOpenGLWidget"), {platform});
        return;
    }

    QOpenGLContext ctx;
    if(!ctx.create()) {
        available_ = false;
        setReason(QT_TRANSLATE_NOOP("OpenGlCheck", "the driver did not create an OpenGL context"));
        return;
    }

    QOffscreenSurface surface;
    surface.setFormat(ctx.format());
    surface.create();
    if(!surface.isValid() || !ctx.makeCurrent(&surface)) {
        available_ = false;
        setReason(QT_TRANSLATE_NOOP("OpenGlCheck", "the OpenGL context could not be made current"));
        return;
    }

    if(auto* f = ctx.functions()) {
        f->initializeOpenGLFunctions();
        auto str = [f](GLenum name) {
            const auto* s = reinterpret_cast<const char*>(f->glGetString(name));
            return s ? QString::fromLatin1(s) : u"?"_s;
        };
        driverInfo_ = u"%1 / %2 / %3"_s.arg(str(GL_VENDOR), str(GL_RENDERER), str(GL_VERSION));
    }

    const auto version = ctx.format().version();
    ctx.doneCurrent();

    // QOpenGLWidget как viewport для QGraphicsView требует хотя бы GL 2.0.
    if(version.first < 2) {
        available_ = false;
        setReason(QT_TRANSLATE_NOOP("OpenGlCheck", "the driver provides OpenGL %1.%2, at least 2.0 is required"),
            {QString::number(version.first), QString::number(version.second)});
        return;
    }

    available_ = true;
}

// Итог проверки кладём в свойства QCoreApplication, а читаем только оттуда.
//
// Иначе не работает: common линкуется статически и в GGEasy, и в каждый плагин,
// поэтому у плагина своя копия статики этого файла -- probe() отработал в exe,
// а плагин видел бы "проверка не выполнялась" и прятал 3D-панель навсегда.
// Экземпляр QCoreApplication живёт в разделяемой QtCore и на процесс он один,
// на любой платформе -- в отличие от фокусов компоновщика вроде STB_GNU_UNIQUE,
// которых в PE под Windows попросту нет.
static void publish() {
    auto* app = QCoreApplication::instance();
    if(!app) return;
    app->setProperty(propMode, toString(mode_));
    app->setProperty(propAvailable, available_);
    app->setProperty(propProbed, probed_);
    app->setProperty(propDriver, driverInfo_);
    app->setProperty(propReason, reason_);
}

void probe() {
    probeImpl();
    publish();
    // Один отчёт на всю проверку: подробности из веток probeImpl уже в reason_.
    if(available_)
        qInfo().noquote() << "OpenGL:" << report();
    else
        qWarning().noquote() << "OpenGL:" << report();
}

bool available() {
    auto* app = QCoreApplication::instance();
    return app && app->property(propAvailable).toBool();
}

Mode mode() {
    if(auto* app = QCoreApplication::instance())
        if(auto m = fromString(app->property(propMode).toString())) return *m;
    return mode_;
}

QString report() {
    auto* app = QCoreApplication::instance();
    const auto value = [app](const char* name) { return app ? app->property(name) : QVariant{}; };

    QStringList parts{QCoreApplication::translate("OpenGlCheck", "mode: %1").arg(toString(mode()))};
    if(const QString driver = value(propDriver).toString(); !driver.isEmpty()) parts << driver;
    if(!available())
        parts << (value(propProbed).toBool() ? QCoreApplication::translate("OpenGlCheck", "hardware acceleration is off")
                                             : QCoreApplication::translate("OpenGlCheck", "not checked yet"));
    if(const auto reason = value(propReason).toStringList(); !reason.isEmpty()) {
        QString text = QCoreApplication::translate("OpenGlCheck", reason.front().toUtf8().constData());
        for(const QString& arg: reason | std::views::drop(1)) text = text.arg(arg);
        parts << text;
    }
    return parts.join(u"; "_s);
}

QString howToEnable() {
    // Software -- это тоже "ускорения нет": картинку считает процессор.
    if(available() && mode() != Mode::Software) return {};
    return QCoreApplication::translate("OpenGlCheck",
        "Hardware 3D acceleration is not used (%1).\n"
        "To turn it on, start the program with --opengl=desktop or with the environment variable GGEASY_OPENGL=desktop.\n"
        "The mode is remembered between starts; --opengl=auto brings back automatic detection. "
        "If the program does not start with acceleration, it lowers the mode by itself.")
        .arg(report());
}

void logStatus() {
    if(!unknownMode_.isEmpty())
        qWarning().noquote() << "OpenGL:" << QCoreApplication::translate("OpenGlCheck", "unknown mode \"%1\", use auto, desktop, software or off").arg(unknownMode_);
    if(const auto hint = howToEnable(); !hint.isEmpty())
        qWarning().noquote() << hint;
    else
        qInfo().noquote() << u"OpenGL: "_s + report();
}

void markStartupSucceeded() {
    if(markerPath_.isEmpty()) return;
    QFile::remove(markerPath_);
}

} // namespace OpenGlCheck
