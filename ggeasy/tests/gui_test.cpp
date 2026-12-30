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
#include "project.h"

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
