#pragma once

#include "mainwindow.h"

#include <QDebug>
#include <app.h>
#include <csignal>
#include <cstdio>
#include <cxxabi.h>
#include <fstream>
#include <stacktrace>
#include <string>

#ifdef Q_OS_UNIX
    #include <execinfo.h> // linux
    #include <sys/wait.h> // linux
    #include <unistd.h>
#endif

using namespace std::literals;

// Обработчик фатального сигнала. Внутри него безопасно почти ничего: память и
// мьютексы могут быть в любом состоянии. Поэтому: без qCritical (он шлёт сигнал
// в окно лога -- мьютексы Qt, зависание вместо падения), без exit() (atexit и
// деструкторы статиков на испорченной памяти). Стек снимаем по возможности --
// процесс всё равно умирает, -- а повторный сигнал изнутри (упали, снимая стек)
// сразу уходит в обработку по умолчанию. В конце сигнал перевзводится штатно:
// ОС получает настоящий код завершения и core dump.
inline void death_signal(int signum) {
    static volatile std::sig_atomic_t inHandler = 0;
    if(inHandler) {
        std::signal(signum, SIG_DFL);
        std::raise(signum);
        return;
    }
    inHandler = 1;

    auto say = [](std::string_view text) {
    #ifdef Q_OS_UNIX
        [[maybe_unused]] auto n = ::write(STDERR_FILENO, text.data(), text.size());
    #else
        std::fwrite(text.data(), 1, text.size(), stderr);
    #endif
    };

    auto SIG = [signum] {
        switch(signum) {
        case SIGABRT: return "SIGABRT"sv;
        case SIGFPE : return "SIGFPE"sv;
        case SIGILL : return "SIGILL"sv;
        case SIGINT : return "SIGINT"sv;
        case SIGSEGV: return "SIGSEGV"sv;
        case SIGTERM: return "SIGTERM"sv;
#ifdef _MSVC_LANG
        case SIGABRT_COMPAT: return "SIGABRT_COMPAT"sv; // MSVC ONLY?
        case SIGBREAK      : return "SIGBREAK"sv;       // MSVC ONLY?
#endif
        default: return "signal"sv;
        }
    };
    say("\n*** "sv), say(SIG()), say(" ***\n"sv);

    // Дальше -- по возможности: аллокации и libbacktrace.
    const std::string str{std::to_string(std::stacktrace::current())};
    say(str), say("\n"sv);
    {
        std::ofstream stacktrace{std::format("stacktrace {}.log", std::chrono::system_clock::now().time_since_epoch().count())};
        stacktrace << SIG() << '\n' << str << '\n';
    }

    std::signal(signum, SIG_DFL);
    std::raise(signum);
}

inline const auto defaultMessageHandler = qInstallMessageHandler(nullptr);

inline void myMessageHandler(QtMsgType type, const QMessageLogContext& context, const QString& message) {
    QMessageLogContext& context_ = const_cast<QMessageLogContext&>(context);

    if(message == u"Painter path exceeds +/-32767 pixels.") return;
    if(message.startsWith(u"QBasicTimer::start")) return;

    if(context.file) {
        std::string_view file{context.file};
        static constexpr auto delim = R"(\/)"sv;
        if(auto last = file.find_last_of(delim); last != std::string_view::npos)
            if(last = file.find_last_of(delim, last - 1); last != std::string_view::npos)
                context_.file = file.data() + last;
    }

    if(App::mainWindowPtr())
        App::mainWindow().logMessage2(type, context, message);
    defaultMessageHandler(type, context, message);
}

inline void stacktraceAndOutput() {
    // setenv("QT_LOGGING_RULES", "debug=true", true);

    QLoggingCategory::defaultCategory()->setEnabled(QtDebugMsg, true);

    // QLoggingCategory::setFilterRules({}
    // u"*=true\n"
    // "driver.usb.debug=true"_s
    // );

    qInstallMessageHandler(myMessageHandler);
    qSetMessagePattern(
        "%{if-critical}\x1b[38;2;255;0;0m"
        "C %{endif}"
        "%{if-debug}\x1b[38;2;196;196;196m"
        "D %{endif}"
        "%{if-fatal}\x1b[1;38;2;255;0;0m"
        "F %{endif}"
        "%{if-info}\x1b[38;2;128;255;255m"
        "I %{endif}"
        "%{if-warning}\x1b[38;2;255;128;0m"
        "W %{endif}"
        // "%{time HH:mm:ss.zzz} "
        // "%{appname} %{pid} %{threadid} "
        // "%{type} "
        // "%{file}:%{line} %{function} "
        "%{if-category}%{category}%{endif}%{message} "
        "\x1b[38;2;64;64;64m <- %{function} <- %{file}:%{line}\x1b[0m"_L1);

    // QApplication::setStyle(QStyleFactory::create("Windows 11"));
    signal(SIGABRT, death_signal);
    signal(SIGFPE, death_signal);
    signal(SIGILL, death_signal);
    signal(SIGINT, death_signal);
    signal(SIGSEGV, death_signal);
    signal(SIGTERM, death_signal);
#ifdef _MSVC_LANG
    signal(SIGABRT_COMPAT, death_signal); // MSVC ONLY?
    signal(SIGBREAK, death_signal);       // MSVC ONLY?
#endif
}
