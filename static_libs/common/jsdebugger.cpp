/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.1.0                                                           *
 * Date      :  December 30, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
// Единственный файл программы с внутренними заголовками Qt: их состав меняется от
// версии к версии. Собирается отдельно, вне общей сборки и PCH (CMakeLists.txt).
#include "jsdebugger.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QJSEngine>
#include <QPointer>
#include <QThread>
#include <QUrl>
#include <QWidget>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <unordered_map>

#ifdef GG_JS_DEBUGGER
    #include <private/qjsvalue_p.h>
    #include <private/qv4context_p.h>
    #include <private/qv4debugging_p.h>
    #include <private/qv4engine_p.h>
    #include <private/qv4function_p.h>
    #include <private/qv4scopedvalue_p.h>
    #include <private/qv4script_p.h>
    #include <private/qv4stackframe_p.h>
    #include <private/qv4string_p.h>
    #if !QT_CONFIG(qml_debug)
        #undef GG_JS_DEBUGGER
    #endif
#endif

using namespace Qt::Literals;

struct JsDebugger::State {
    std::atomic_bool enabled{};
    std::atomic_bool pauseOnErrors{true};
    std::atomic_int version{}; // точки сменились

    mutable std::mutex mutex; // всё, что ниже
    std::map<QString, QSet<int>> breakpoints;
    Hook* holder{}; // кто стоит; второй в это время не останавливается
    std::deque<std::function<void()>> jobs;
    std::optional<Step> verdict;
    std::condition_variable wake;

    std::atomic_bool holdsGui{};
    QEventLoop* loop{};
};

JsDebugger::State& JsDebugger::state() {
    static State state;
    return state;
}

namespace {

QtMessageHandler previousHandler{};

// console.log движка -- сообщения раздела js: в журнал, как всегда, и в окно.
void messageHandler(QtMsgType type, const QMessageLogContext& context, const QString& text) {
    if(context.category && !qstrcmp(context.category, "js")) emit JsDebugger::instance().printed(text, type == QtWarningMsg || type == QtCriticalMsg);
    if(previousHandler) previousHandler(type, context, text);
}

} // namespace

#ifdef GG_JS_DEBUGGER

class JsDebugger::Hook final : public QV4::Debugging::Debugger {
public:
    explicit Hook(QJSEngine& js)
        : js_{js}
        , engine_{js.handle()} {
        const Busy busy{busy_};
        helper_ = js_.evaluate(QString{helper}, u"debugger"_s);
        for(const QString& name: js_.fromScriptValue<QStringList>(helper_.property(u"globals"_s).call())) known_ << name;
        known_ << u"console"_s;
    }

    bool stopped() const { return stopped_; }

    bool pauseAtNextOpportunity() const override { return JsDebugger::enabled() && !stopped_; }

    void maybeBreakAtInstruction() override {
        if(busy_ || !JsDebugger::enabled() || stopped_) return;
        const auto* frame = engine_->currentStackFrame;
        const QString& path = pathOf(frame);
        if(path.isEmpty()) return;
        const int line = std::abs(frame->lineNumber()) - 1;
        // На одной строке бывает несколько мест остановки: они -- одно, пока
        // скрипт не вернулся на неё снова.
        const bool arrived = frame != lastFrame_ || line != lastLine_ || frame->instructionPointer <= lastInstruction_;
        lastFrame_ = frame;
        lastLine_ = line;
        lastInstruction_ = frame->instructionPointer;
        if(!arrived) return;
        bool stop = pointsOf(frame->v4Function, path).contains(line);
        if(!stop && step_ != Continue) {
            const int now = depth();
            stop = step_ == Into || (step_ == Over && now <= stepDepth_) || (step_ == Out && now < stepDepth_);
        }
        if(stop) hold({});
    }
    void enteringFunction() override { }
    void leavingFunction(const QV4::ReturnedValue&) override { }

    void aboutToThrow() override {
        if(busy_ || !JsDebugger::enabled() || stopped_ || !state().pauseOnErrors || !engine_->hasException || js_.isInterrupted()) return;
        // Пока смотрят, исключения как бы нет: иначе движок не вычислит ничего.
        QV4::Scope scope{engine_};
        QV4::StackTrace trace;
        QV4::ScopedValue thrown{scope, engine_->catchException(&trace)};
        if(!frames().empty()) {
            const Busy busy{busy_};
            hold(QJSValuePrivate::fromReturnedValue(thrown->asReturnedValue()).toString());
        }
        *engine_->exceptionValue = thrown;
        engine_->exceptionStackTrace = trace;
        engine_->hasException = true;
    }

    // Дальше -- только на остановке, в потоке движка.

    QList<Value> locals(int number) {
        const Busy busy{busy_};
        const auto stack = frames();
        if(number < 0 || number >= int(stack.size())) return {};
        QList<Value> out;
        QV4::Scope scope{engine_};
        QV4::ScopedContext context{scope, stack[number]->context()};
        while(context) {
            const auto type = context->d()->type;
            if(type == QV4::Heap::ExecutionContext::Type_CallContext || type == QV4::Heap::ExecutionContext::Type_BlockContext) {
                const auto* names = context->internalClass();
                for(uint i{}; i < names->size; ++i) {
                    QV4::ScopedValue key{scope, names->keyAt(i)};
                    const QString name = key->toQString();
                    // Ближнее закрывает дальнее; служебные имена движка -- не для людей.
                    if(name.isEmpty() || !(name[0].isLetter() || name[0] == u'_' || name[0] == u'$') || std::ranges::contains(out, name, &Value::name)) continue;
                    QV4::ScopedString id{scope, engine_->newString(name)};
                    QV4::ScopedValue value{scope, context->getProperty(id)};
                    if(engine_->hasException) { // let до своей строки
                        engine_->catchException();
                        continue;
                    }
                    if(value->isEmpty()) continue;
                    out << describe(name, QJSValuePrivate::fromReturnedValue(value->asReturnedValue()));
                }
            }
            context = context->d()->outer;
        }
        // var и функции верхнего уровня: функции видны в тексте, их не показываем.
        const QJSValue global = js_.globalObject();
        for(const QString& name: js_.fromScriptValue<QStringList>(helper_.property(u"globals"_s).call()))
            if(!known_.contains(name) && !std::ranges::contains(out, name, &Value::name))
                if(const QJSValue value = global.property(name); !value.isCallable()) out << describe(name, value);
        return out;
    }

    QList<Value> members(int handle) {
        const Busy busy{busy_};
        if(handle < 0 || handle >= int(values_.size())) return {};
        const QJSValue object = values_[handle];
        const QJSValue pairs = helper_.property(u"members"_s).call({object});
        QList<Value> out;
        const uint count = pairs.property(u"length"_s).toUInt();
        for(uint i{}; i + 1 < count; i += 2) out << describe(pairs.property(i).toString(), pairs.property(i + 1));
        return out;
    }

    QList<Value> evaluate(int number, const QString& expression) {
        const Busy busy{busy_};
        const auto stack = frames();
        if(number < 0 || number >= int(stack.size())) return {};
        QV4::Scope scope{engine_};
        QV4::ScopedContext context{scope, stack[number]->context()};
        QV4::Script script{context, QV4::Compiler::ContextType::Eval, expression};
        script.setStrictMode(stack[number]->v4Function->isStrict());
        script.setInheritContext(true);
        script.parse();
        QV4::ScopedValue value{scope};
        if(!engine_->hasException) value = script.run();
        if(engine_->hasException) {
            QV4::ScopedValue error{scope, engine_->catchException()};
            return {
                {{}, error->toQStringNoThrow(), -1}
            };
        }
        return {describe(expression, QJSValuePrivate::fromReturnedValue(value->asReturnedValue()))};
    }

private:
    struct Busy { // своё исполнение остановок не ждёт
        bool& busy;
        const bool was;
        explicit Busy(bool& busy)
            : busy{busy}
            , was{std::exchange(busy, true)} { }
        ~Busy() { busy = was; }
    };

    // Имена глобального объекта и поля значения парами: свои и вычисляемые
    // свойства прототипа (у региона -- area, count...).
    static constexpr QLatin1StringView helper{R"js((function () {
    var plain = [Object.prototype, Array.prototype, Function.prototype, String.prototype];
    function members(object) {
        var out = [], seen = {};
        function add(name, owner) {
            if (seen["$" + name] || out.length > 2000) return;
            seen["$" + name] = true;
            var value;
            try { value = object[name]; } catch (error) { value = error; }
            if (typeof value !== "function") out.push(name, value);
        }
        // h -- номер значения ядра у Region и Lines, скрипту он ни к чему.
        var own = plain.indexOf(Object.getPrototypeOf(object)) < 0;
        Object.getOwnPropertyNames(object).forEach(function (name) {
            if (Array.isArray(object) ? name !== "length" : !own || name !== "h") add(name);
        });
        for (var p = Object.getPrototypeOf(object); p && plain.indexOf(p) < 0; p = Object.getPrototypeOf(p))
            Object.getOwnPropertyNames(p).forEach(function (name) {
                var property = Object.getOwnPropertyDescriptor(p, name);
                if (property && property.get) add(name);
            });
        return out;
    }
    var root = this;
    return {
        members: members,
        globals: function () { return Object.getOwnPropertyNames(root); },
        kind: function (object) { var c = object.constructor; return c && c !== Object && c.name ? c.name : ""; },
    };
}).call(this))js"};

    std::vector<const QV4::CppStackFrame*> frames() {
        std::vector<const QV4::CppStackFrame*> list;
        for(const auto* frame = engine_->currentStackFrame; frame; frame = frame->parentFrame())
            if(!pathOf(frame).isEmpty()) list.push_back(frame);
        return list;
    }
    int depth() const {
        int depth{};
        for(const auto* frame = engine_->currentStackFrame; frame; frame = frame->parentFrame()) ++depth;
        return depth;
    }
    // Файл скрипта; пусто -- служебный код программы, в него не заходим.
    const QString& pathOf(const QV4::CppStackFrame* frame) {
        const auto [at, fresh] = paths_.try_emplace(frame->v4Function);
        if(fresh)
            if(const QString path = QUrl{frame->source()}.toLocalFile(); QFileInfo{path}.isAbsolute()) at->second = QDir::cleanPath(path);
        return at->second;
    }
    // Точка на строке, где выполнять нечего (комментарий, пустая), -- на
    // ближайшей ниже, где есть.
    const QSet<int>& pointsOf(const QV4::Function* function, const QString& path) {
        auto& common = state();
        if(const int version = common.version; version != pointsVersion_) {
            const std::lock_guard lock{common.mutex};
            points_ = common.breakpoints;
            pointsVersion_ = version;
            placed_.clear();
        }
        const auto* unit = function->executableCompilationUnit();
        const auto [at, fresh] = placed_.try_emplace(unit);
        if(const auto points = points_.find(path); fresh && points != points_.end()) {
            std::set<int> lines;
            for(const QV4::Function* each: unit->runtimeFunctions) {
                const auto* table = each->compiledFunction->lineAndStatementNumberTable();
                uint count = each->compiledFunction->nLineAndStatementNumbers;
                // Скобка после return: туда не доходят. Возврат -- с отрицательным номером.
                if(count > 2 && table[count - 3].line < 0) --count;
                for(uint i{}; i < count; ++i) lines.insert(std::abs(int(table[i].line)) - 1);
            }
            for(int point: points->second)
                if(const auto line = lines.lower_bound(point); line != lines.end()) at->second << *line;
        }
        return at->second;
    }

    Value describe(const QString& name, const QJSValue& value) {
        Value out{.name = name, .text = brief(value, true)};
        if(value.isObject() && !value.isCallable()) {
            out.handle = int(values_.size());
            values_.push_back(value);
        }
        return out;
    }
    QString brief(const QJSValue& value, bool open) {
        if(value.isString()) {
            QString text = value.toString();
            if(text.size() > 200) text = text.first(200) + u'…';
            return u'"' + text + u'"';
        }
        if(value.isCallable()) return u"function"_s;
        if(value.isError() || !value.isObject()) return value.toString();
        const QString kind = value.isArray() ? u"[%1]"_s.arg(value.property(u"length"_s).toUInt()) : helper_.property(u"kind"_s).call({value}).toString();
        if(!open) return kind.isEmpty() ? u"{…}"_s : kind;
        // Начало содержимого -- чтобы не раскрывать каждую точку.
        const QJSValue pairs = helper_.property(u"members"_s).call({value});
        const uint count = pairs.property(u"length"_s).toUInt();
        QStringList parts;
        for(uint i{}; i + 1 < count && parts.size() < 5; i += 2) {
            const QString text = brief(pairs.property(i + 1), false);
            parts << (value.isArray() ? text : pairs.property(i).toString() + u": "_s + text);
        }
        if(count > 10) parts << u"…"_s;
        return kind + (kind.isEmpty() ? QString{} : u" "_s) + (value.isArray() ? u'[' : u'{') + parts.join(u", "_s) + (value.isArray() ? u']' : u'}');
    }

    void hold(const QString& error) {
        auto& common = state();
        {
            const std::lock_guard lock{common.mutex};
            if(common.holder) return;
            common.holder = this;
            common.verdict.reset();
            common.jobs.clear();
        }
        const Busy busy{busy_};
        Pause pause{.stack = {}, .error = error};
        for(const auto* frame: frames()) {
            const QString name = frame->function();
            pause.stack << Frame{name == u"%entry" ? QString{} : name, pathOf(frame), std::abs(frame->lineNumber()) - 1};
        }
        auto& window = JsDebugger::instance();
        const Step verdict = QThread::isMainThread() ? waitGui(pause) : waitThread(pause);
        values_.clear();
        {
            const std::lock_guard lock{common.mutex};
            common.holder = {};
            common.jobs.clear();
        }
        emit window.resumed();

        step_ = verdict == Stop ? Continue : verdict;
        stepDepth_ = depth();
        if(verdict == Stop) {
            stopped_ = true;
            js_.setInterrupted(true);
        }
    }

    Step waitGui(const Pause& pause) {
        auto& common = state();
        auto& window = JsDebugger::instance();
        QEventLoop loop;
        common.loop = &loop;
        common.holdsGui = true;
        qApp->installEventFilter(&window);
        QMetaObject::invokeMethod(&window, [&window, pause] { emit window.paused(pause); }, Qt::QueuedConnection);
        while(!verdict()) {
            loop.exec();
            if(!verdict() && QCoreApplication::closingDown()) break;
        }
        qApp->removeEventFilter(&window);
        common.holdsGui = false;
        common.loop = {};
        return verdict().value_or(Stop);
    }
    Step waitThread(const Pause& pause) {
        auto& common = state();
        auto& window = JsDebugger::instance();
        QMetaObject::invokeMethod(&window, [&window, pause] { emit window.paused(pause); }, Qt::QueuedConnection);
        std::unique_lock lock{common.mutex};
        while(!common.verdict) {
            if(!common.jobs.empty()) {
                const auto job = std::move(common.jobs.front());
                common.jobs.pop_front();
                lock.unlock();
                job();
                lock.lock();
                continue;
            }
            // «Отмена» расчёта прерывает движок -- ждать больше нечего.
            if(js_.isInterrupted()) return Continue;
            common.wake.wait_for(lock, std::chrono::milliseconds{100});
        }
        return *common.verdict;
    }
    static std::optional<Step> verdict() {
        const std::lock_guard lock{state().mutex};
        return state().verdict;
    }

    QJSEngine& js_;
    QV4::ExecutionEngine* engine_;
    QJSValue helper_;
    QSet<QString> known_; // глобальные имена самого языка
    std::vector<QJSValue> values_; // то, что можно раскрыть на этой остановке
    std::unordered_map<const void*, QString> paths_;
    std::map<QString, QSet<int>> points_;
    std::unordered_map<const void*, QSet<int>> placed_; // по единицам компиляции
    int pointsVersion_{-1};
    const QV4::CppStackFrame* lastFrame_{};
    int lastLine_{-1}, lastInstruction_{-1};
    Step step_{Continue};
    int stepDepth_{};
    bool busy_{};
    std::atomic_bool stopped_{};
};

bool JsDebugger::available() { return true; }

void JsDebugger::attach(QJSEngine& engine) {
    // Движок хозяин отладчика и сам его удалит.
    if(enabled()) engine.handle()->setDebugger(new Hook{engine});
}

bool JsDebugger::stopped(const QJSEngine& engine) {
    const auto* hook = dynamic_cast<const Hook*>(engine.handle()->debugger());
    return hook && hook->stopped();
}

#else

class JsDebugger::Hook {
public:
    QList<Value> locals(int) { return {}; }
    QList<Value> members(int) { return {}; }
    QList<Value> evaluate(int, const QString&) { return {}; }
};

bool JsDebugger::available() { return false; }
void JsDebugger::attach(QJSEngine&) { }
bool JsDebugger::stopped(const QJSEngine&) { return false; }

#endif

////////////////////////////////////////////////////////////////////////////////

JsDebugger::JsDebugger() { qRegisterMetaType<Pause>(); }

// Живёт до конца программы: движки в потоках расчёта переживают окна.
JsDebugger& JsDebugger::instance() {
    static auto* debugger = [] {
        auto* debugger = new JsDebugger;
        if(qApp) debugger->moveToThread(qApp->thread());
        return debugger;
    }();
    return *debugger;
}

bool JsDebugger::enabled() { return state().enabled; }
bool JsDebugger::holdsGui() { return state().holdsGui; }

void JsDebugger::setEnabled(bool enabled) {
    enabled &= available();
    if(state().enabled.exchange(enabled) == enabled) return;
    if(enabled) previousHandler = qInstallMessageHandler(messageHandler);
    else qInstallMessageHandler(previousHandler);
    if(!enabled && isPaused()) resume(Continue);
    emit enabledChanged(enabled);
}

void JsDebugger::setPauseOnErrors(bool pause) { state().pauseOnErrors = pause; }

void JsDebugger::setBreakpoints(const QString& path, const QSet<int>& lines) {
    {
        const std::lock_guard lock{state().mutex};
        const QString key = QDir::cleanPath(path);
        if(lines.isEmpty()) state().breakpoints.erase(key);
        else state().breakpoints[key] = lines;
    }
    ++state().version;
}

QSet<int> JsDebugger::breakpoints(const QString& path) const {
    const std::lock_guard lock{state().mutex};
    const auto found = state().breakpoints.find(QDir::cleanPath(path));
    return found == state().breakpoints.end() ? QSet<int>{} : found->second;
}

bool JsDebugger::isPaused() const {
    const std::lock_guard lock{state().mutex};
    return state().holder && !state().verdict;
}

void JsDebugger::resume(Step step) {
    {
        const std::lock_guard lock{state().mutex};
        if(!state().holder || state().verdict) return;
        state().verdict = step;
        if(state().loop) state().loop->quit();
    }
    state().wake.notify_all();
}

void JsDebugger::ask(std::function<QList<Value>(Hook&)> job, Values answer) {
    auto& common = state();
    Hook* hook{};
    {
        const std::lock_guard lock{common.mutex};
        if(!common.holder || common.verdict) return;
        hook = common.holder;
        if(!common.holdsGui) {
            common.jobs.push_back([this, job = std::move(job), answer = std::move(answer), hook] {
                const auto values = job(*hook);
                QMetaObject::invokeMethod(this, [answer, values] { answer(values); }, Qt::QueuedConnection);
            });
        }
    }
    if(common.holdsGui) answer(job(*hook)); // стоит этот же поток
    else common.wake.notify_all();
}

void JsDebugger::locals(int frame, Values answer) {
    ask([frame](Hook& hook) { return hook.locals(frame); }, std::move(answer));
}
void JsDebugger::members(int handle, Values answer) {
    ask([handle](Hook& hook) { return hook.members(handle); }, std::move(answer));
}
void JsDebugger::evaluate(int frame, const QString& expression, Values answer) {
    ask([frame, expression](Hook& hook) { return hook.evaluate(frame, expression); }, std::move(answer));
}

// Стоит главный поток: ввод -- только окну отладчика и тому, что над ним.
bool JsDebugger::eventFilter(QObject* object, QEvent* event) {
    switch(event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::MouseButtonDblClick:
    case QEvent::Wheel:
    case QEvent::KeyPress:
    case QEvent::KeyRelease:
    case QEvent::ShortcutOverride:
    case QEvent::Shortcut:
    case QEvent::ContextMenu:
    case QEvent::TouchBegin:
    case QEvent::DragEnter:
    case QEvent::Drop:
    case QEvent::Close: break;
    default: return false;
    }
    QWidget* widget{};
    for(QObject* owner = object; owner && !widget; owner = owner->parent()) widget = qobject_cast<QWidget*>(owner);
    if(!widget) return false; // окна системы: событие ещё дойдёт до виджета
    for(; widget; widget = widget->parentWidget())
        if(widget == window_) return false;
    event->ignore();
    return true;
}
