#pragma once

#include "mainwindow.h"

#include <QDebug>
#include <app.h>
#include <csignal>
#include <cstdio>
#include <cstdlib>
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
inline volatile std::sig_atomic_t deathSignal = 0; // от какого сигнала умираем

#ifdef Q_OS_UNIX
// Снять стек не вышло за отведённое время: умираем от исходного сигнала, без
// стека. Он заблокирован, пока его обработчик не вернулся, -- снимаем запрет.
inline void death_timeout(int) {
    constexpr std::string_view text{"*** no stacktrace: timeout ***\n"};
    [[maybe_unused]] auto n = ::write(STDERR_FILENO, text.data(), text.size());
    const int signum = deathSignal;
    std::signal(signum, SIG_DFL);
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, signum);
    pthread_sigmask(SIG_UNBLOCK, &set, nullptr);
    std::raise(signum);
}
#endif

// Стек словами. В libstdc++ для macOS нет std::stacktrace -- там стек отдаёт
// сама система: без номеров строк, но с именами функций.
inline std::string currentStack() {
#ifdef __cpp_lib_stacktrace
    return std::to_string(std::stacktrace::current());
#else
    std::string str;
    void* frames[128];
    const int count = ::backtrace(frames, int(std::size(frames)));
    if(char** symbols = ::backtrace_symbols(frames, count)) {
        for(int i{}; i < count; ++i)
            (str += symbols[i]) += '\n';
        std::free(symbols);
    }
    return str;
#endif
}

inline void death_signal(int signum) {
    static volatile std::sig_atomic_t inHandler = 0;
    if(inHandler) {
        std::signal(signum, SIG_DFL);
        std::raise(signum);
        return;
    }
    inHandler = 1;
    deathSignal = signum;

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
        case SIGSEGV: return "SIGSEGV"sv;
#ifdef _MSVC_LANG
        case SIGABRT_COMPAT: return "SIGABRT_COMPAT"sv; // MSVC ONLY?
#endif
        default: return "signal"sv;
        }
    };
    say("\n*** "sv), say(SIG()), say(" ***\n"sv);

#ifdef Q_OS_UNIX
    // Упасть могли и внутри malloc -- портят кучу чаще всего именно так. Её
    // замок тогда держит этот же поток, и первая аллокация ниже встала бы
    // навсегда: окно висит вместо падения. На весь стек -- несколько секунд.
    std::signal(SIGALRM, death_timeout);
    sigset_t alarmSet;
    sigemptyset(&alarmSet);
    sigaddset(&alarmSet, SIGALRM);
    pthread_sigmask(SIG_UNBLOCK, &alarmSet, nullptr);
    ::alarm(10);
#endif

    // Дальше -- по возможности: аллокации и libbacktrace.
    const std::string str{currentStack()};
    say(str), say("\n"sv);
    {
        std::ofstream stacktrace{std::format("stacktrace {}.log", std::chrono::system_clock::now().time_since_epoch().count())};
        stacktrace << SIG() << '\n' << str << '\n';
    }

    std::signal(signum, SIG_DFL);
    std::raise(signum);
}

inline const auto defaultMessageHandler = qInstallMessageHandler(nullptr);

// Сценарий без --verbose: в stderr -- только ошибки команд, а не ход расчёта.
inline bool quietLog = false;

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
    if(!quietLog || type == QtFatalMsg) defaultMessageHandler(type, context, message);
}

inline void stacktraceAndOutput() {
    // setenv("QT_LOGGING_RULES", "debug=true", true);

    QLoggingCategory::defaultCategory()->setEnabled(QtDebugMsg, true);

    // console.log скриптов. Qt дистрибутива бывает настроена молчать обо всём
    // отладочном (qtlogging.ini), а это сообщения самого пользователя.
    QLoggingCategory::setFilterRules(u"js.debug=true"_s);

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
        "%{if-category}%{category}: %{endif}%{message} "
        "\x1b[38;2;64;64;64m <- %{function} <- %{file}:%{line}\x1b[0m"_L1);

    // QApplication::setStyle(QStyleFactory::create("Windows 11"));
    signal(SIGABRT, death_signal);
    signal(SIGFPE, death_signal);
    signal(SIGILL, death_signal);
    signal(SIGSEGV, death_signal);
    // SIGINT, SIGTERM и SIGBREAK -- просьба завершиться, а не падение: ни стека,
    // ни файла с ним не нужно, хватает обработки по умолчанию.
#ifdef _MSVC_LANG
    signal(SIGABRT_COMPAT, death_signal); // MSVC ONLY?
#endif
}
