// Справка: разбор страниц, реестр модулей, ссылки, поиск, тема элемента, окно.
// Данные -- tests/data: модуль А (только русский, привязки, повторы
// заголовков) и модуль Б (русский и английский).
#include "help.h"
#include "helpbrowser.h"
#include "helpdoc.h"
#include "helpregistry.h"
#include "helpsearch.h"
#include "helpwindow.h"

#include <QtTest>
#include <QtWidgets>

using namespace Qt::Literals;

class TestForm : public QWidget {
    Q_OBJECT
public:
    using QWidget::QWidget;
};

class TestHelp : public QObject {
    Q_OBJECT
    Help::Registry& reg = Help::Registry::instance();

private slots:
    void initTestCase() {
        reg.addSearchPath(QFINDTESTDATA("data"));
        reg.setLanguage(u"ru"_s);
    }

    void anchors() {
        QCOMPARE(Help::headingAnchor(u"Вкладка «Измерения»"_s), u"вкладка-измерения"_s);
        QCOMPARE(Help::headingAnchor(u"Шаг 1. Начало"_s), u"шаг-1-начало"_s);
        QCOMPARE(Help::headingAnchor(u"A_b c-d"_s), u"a_b-c-d"_s);
        QCOMPARE(Help::headingAnchor(u"Ёж"_s), u"ёж"_s); // ё в якоре -- как на GitHub
    }

    void parsePage() {
        QFile file{QFINDTESTDATA("data/a/doc/ru/index.md")};
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto sections = Help::parsePage(QString::fromUtf8(file.readAll()));
        QStringList anchors;
        for(auto& s: sections) anchors += s.anchor;
        QCOMPARE(anchors, (QStringList{u"модуль-а"_s, u"поле-ввода"_s, u"повтор"_s, u"повтор-1"_s}));
        QCOMPARE(sections[1].keys, (QStringList{u"TestForm/edit"_s, u"TestForm/box"_s, u"QMainWindow/panel"_s}));
        QVERIFY(!sections[1].text.contains(u"help-widget"_s)); // метка -- не текст
        QVERIFY(sections[1].text.contains(u"Здесь вводится значение"_s));
        QVERIFY(sections[0].text.contains(u"ёлка"_s));
    }

    void preprocessDropsBindings() {
        const QString md = u"# А\n<!-- help-widget: X/y -->\nтекст\n"_s;
        QVERIFY(!Help::preprocess(md).contains(u"help-widget"_s));
        QTextDocument doc;
        doc.setMarkdown(Help::preprocess(md, true));
        Help::removeMarkers(doc);
        QCOMPARE(doc.toPlainText().trimmed(), u"А\nтекст"_s);
    }

    void preprocessDropsComments() {
        const QString md = u"# А\n<!-- снимок: x.png -->\nтекст <!-- заметка\nавтора --> дальше\n"_s;
        QTextDocument doc;
        doc.setMarkdown(Help::preprocess(md));
        QCOMPARE(doc.toPlainText().trimmed(), u"А\nтекст  дальше"_s);
    }

    void links() {
        QFile file{QFINDTESTDATA("data/a/doc/ru/index.md")};
        QVERIFY(file.open(QIODevice::ReadOnly));
        QStringList targets;
        for(auto& l: Help::links(QString::fromUtf8(file.readAll()))) targets += (l.image ? u"!"_s : QString{}) + l.target;
        QCOMPARE(targets, (QStringList{u"second.md#второй-раздел"_s, u"help:modb/index.md#раздел-б"_s, u"!images/shot.png"_s}));
    }

    void modulesAndPages() {
        QCOMPARE(reg.modules().size(), size_t(2)); // data/notdoc -- не doc/
        QCOMPARE(reg.modules()[0]->id, u"modb"_s); // order 10 раньше 20
        QCOMPARE(reg.modules()[1]->title, u"Модуль А"_s);
        QCOMPARE(reg.module(u"moda"_s)->pages, (QStringList{u"index.md"_s, u"second.md"_s, u"extra.md"_s}));
        QVERIFY(reg.problems().isEmpty());
        QCOMPARE(reg.page(u"moda"_s, u"second.md"_s)->title, u"Вторая страница"_s);
    }

    void urls() {
        const QUrl url = reg.url(u"help:modb/index.md#раздел-б"_s);
        QVERIFY(url.isValid());
        QVERIFY(url.toLocalFile().endsWith(u"b/doc/ru/index.md"_s));
        QCOMPARE(url.fragment(QUrl::FullyDecoded), u"раздел-б"_s);
        QCOMPARE(reg.url(u"modb"_s), reg.url(u"help:modb/index.md"_s)); // без страницы -- index.md
        QVERIFY(!reg.url(u"help:nomodule/index.md"_s).isValid());
        QVERIFY(!reg.url(u"help:moda/nopage.md"_s).isValid());
        QCOMPARE(reg.topic(url), u"help:modb/index.md#раздел-б"_s);
    }

    void languageFallback() {
        reg.setLanguage(u"en"_s);
        QCOMPARE(reg.module(u"moda"_s)->title, u"Module A"_s);
        QVERIFY(reg.url(u"modb"_s).toLocalFile().endsWith(u"b/doc/en/index.md"_s));
        QVERIFY(reg.url(u"moda"_s).toLocalFile().endsWith(u"a/doc/ru/index.md"_s)); // английской нет
        reg.setLanguage(u"ru"_s);
    }

    void bindings() {
        QCOMPARE(reg.bindings().value(u"TestForm/edit"_s), u"help:moda/index.md#поле-ввода"_s);
        QCOMPARE(reg.bindings().value(u"TestForm"_s), u"help:moda/second.md#второй-раздел"_s);
    }

    void search() {
        auto hits = Help::search(reg.pages(), Help::parseQuery(u"ЕЛКА"_s)); // ё/е, регистр
        QCOMPARE(hits.size(), size_t(2));
        hits = Help::search(reg.pages(), Help::parseQuery(u"мостики реку"_s)); // все слова
        QCOMPARE(hits.size(), size_t(1));
        QCOMPARE(hits[0].section->anchor, u"раздел-б"_s);
        QCOMPARE(hits[0].count, 3);
        QVERIFY(hits[0].snippet.contains(u"Мостики через реку"_s));
        QCOMPARE(Help::search(reg.pages(), Help::parseQuery(u"\"точная фраза\""_s)).size(), size_t(1));
        QCOMPARE(Help::search(reg.pages(), Help::parseQuery(u"\"фраза точная\""_s)).size(), size_t(0));
        // Совпадение в заголовке -- выше.
        hits = Help::search(reg.pages(), Help::parseQuery(u"второй"_s));
        QVERIFY(hits.size() >= 2);
        QVERIFY(hits[0].inTitle);
        QVERIFY(Help::parseQuery(u"а"_s).empty()); // одна буква не ищется
        const auto found = Help::matches(u"Ёлка и ёлка"_s, Help::parseQuery(u"елка"_s));
        QCOMPARE(found, (QList<std::pair<int, int>>{{0, 4}, {7, 11}}));
    }

    void topicAt() {
        TestForm form;
        auto box = new QGroupBox{&form};
        auto edit = new QLineEdit{box};
        edit->setObjectName(u"edit"_s);
        auto other = new QLineEdit{box};
        QCOMPARE(Help::topicAt(edit), u"help:moda/index.md#поле-ввода"_s);
        QCOMPARE(Help::topicAt(other), u"help:moda/second.md#второй-раздел"_s); // форма целиком
        box->setObjectName(u"box"_s);
        QCOMPARE(Help::topicAt(other), u"help:moda/index.md#поле-ввода"_s);   // именованный родитель
        Help::setTopic(box, u"help:modb"_s);
        QCOMPARE(Help::topicAt(other), u"help:modb"_s);                       // свойство важнее привязок
        QCOMPARE(Help::topicAt(edit), u"help:modb"_s);
        QVERIFY(Help::topicAt(new QLineEdit{}).isEmpty());

        // Форма в привязанной по имени панели: поле без своей привязки берёт
        // раздел формы (ближайший), а не панели.
        QMainWindow main;
        auto panel = new QWidget{&main};
        panel->setObjectName(u"panel"_s);
        auto inner = new TestForm{panel};
        auto plain = new QLineEdit{new QGroupBox{inner}};
        QCOMPARE(Help::topicAt(plain), u"help:moda/second.md#второй-раздел"_s);
        QCOMPARE(Help::topicAt(new QLineEdit{panel}), u"help:moda/index.md#поле-ввода"_s);

        auto button = new QToolButton{&form};
        auto action = new QAction{u"Действие"_s, &form};
        Help::setTopic(action, u"help:moda/second.md"_s);
        button->setDefaultAction(action);
        QCOMPARE(Help::topicAt(button), u"help:moda/second.md"_s);

        Help::addResolver([button](QWidget* w, QPoint) { return w == button ? u"help:modb/index.md"_s : QString{}; });
        QCOMPARE(Help::topicAt(button), u"help:modb/index.md"_s);
    }

    void browser() {
        Help::Browser browser;
        QSignalSpy broken{&browser, &Help::Browser::brokenLink};
        browser.setSource(QUrl{u"help:modb/index.md"_s});
        QVERIFY(browser.source().toLocalFile().endsWith(u"b/doc/ru/index.md"_s));
        QVERIFY(browser.toPlainText().contains(u"Мостики через реку"_s));
        browser.setSource(QUrl{u"help:modb/nopage.md"_s});
        QCOMPARE(broken.size(), 1);
        QVERIFY(browser.source().toLocalFile().endsWith(u"b/doc/ru/index.md"_s)); // осталась на месте
        browser.setSource(QUrl{u"nopage.md"_s});
        QCOMPARE(broken.size(), 2);
    }

    void window() {
        Help::setStartTopic(u"help:moda"_s);
        Help::show(u"help:moda/second.md#второй-раздел"_s);
        auto* w = Help::Window::instance();
        QVERIFY(w->isVisible());
        QCOMPARE(w->currentTopic(), u"help:moda/second.md#второй-раздел"_s);
        // Якоря на заголовках: переход по ним из текста работает.
        w->open(u"help:moda/index.md#повтор-1"_s);
        QCOMPARE(w->currentTopic(), u"help:moda/index.md#повтор-1"_s);
        QVERIFY(!w->browser()->toPlainText().contains(u"help-widget"_s));
        // Ссылка на чужой модуль из текста.
        w->browser()->setSource(QUrl{u"help:modb/index.md#раздел-б"_s});
        QCOMPARE(w->currentTopic(), u"help:modb/index.md#раздел-б"_s);
        w->browser()->backward();
        QCOMPARE(w->currentTopic(), u"help:moda/index.md#повтор-1"_s);
        // Содержание: группа -> модули -> разделы.
        auto* contents = w->findChild<QTreeWidget*>(u"helpContents"_s);
        QCOMPARE(contents->topLevelItemCount(), 1);
        QCOMPARE(contents->topLevelItem(0)->text(0), u"Первая"_s);
        QCOMPARE(contents->topLevelItem(0)->childCount(), 2);
        // Поиск: результаты по модулям, подсветка на открытой странице.
        w->search(u"мостики"_s);
        auto* results = w->findChild<QTreeWidget*>(u"helpSearchResults"_s);
        QCOMPARE(results->topLevelItemCount(), 2);
        emit results->itemActivated(results->topLevelItem(0)->child(0), 0);
        QVERIFY(!w->browser()->extraSelections().isEmpty());
        QVERIFY(w->browser()->textCursor().hasSelection());
        w->close();
    }

    // Справка -- самостоятельное немодальное окно: без хозяина, при закрытии
    // удаляется, на время модального диалога уходит к нему, закрывается вместе
    // с главным окном.
    void windowLifetime() {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete); // окно прошлого теста
        QMainWindow main;
        main.show();
        Help::show(u"help:moda"_s, &main);
        QPointer<Help::Window> w = Help::Window::instance();
        QVERIFY(w->isVisible());
        QCOMPARE(w->parentWidget(), nullptr);
        QCOMPARE(w->windowModality(), Qt::NonModal);

        QDialog dialog{&main};
        dialog.open();
        Help::show(u"help:modb"_s, &dialog);
        QCOMPARE(w->parentWidget(), &dialog);
        dialog.close();
        QCOMPARE(w->parentWidget(), nullptr);
        QVERIFY(w->isVisible());

        w->close();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(w.isNull());

        Help::show(u"help:moda"_s, &main);
        w = Help::Window::instance();
        QVERIFY(w->isVisible());
        main.close();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(w.isNull());
    }
};

QTEST_MAIN(TestHelp)
#include "test_help.moc"
