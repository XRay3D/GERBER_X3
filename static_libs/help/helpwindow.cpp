/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "helpwindow.h"
#include "helpbrowser.h"
#include "helpregistry.h"

#include <QtWidgets>
#include <algorithm>
#include <ranges>

using namespace Qt::Literals;
namespace r = std::ranges;

namespace Help {

namespace {
constexpr auto SettingsGroup = "HelpWindow"_L1;
constexpr int TopicRole = Qt::UserRole;

QString pageKey(const Page& page) { return page.module->id + u'/' + page.name; }
QString topicOf(const Page& page, const QString& anchor = {}) {
    return u"help:"_s + pageKey(page) + (anchor.isEmpty() ? QString{} : u'#' + anchor);
}
} // namespace

QString Window::title;
QString Window::startTopic;

// Окно закрыли -- оно удалено, и следующий показ создаёт новое.
Window* Window::instance(QWidget* parent) {
    static QPointer<Window> window;
    if(!window) {
        // Главное окно программы, а не диалог, из которого справку открыли:
        // с ним справка и закрывается.
        QWidget* main = parent ? parent->window() : QApplication::activeWindow();
        while(main && main->parentWidget()) main = main->parentWidget()->window();
        window = new Window{main};
    }
    return window;
}

// Справка -- самостоятельное окно, без хозяина: главное окно её не держит под
// собой, его можно поднять поверх справки и работать в нём, не закрывая её.
Window::Window(QWidget* mainWindow)
    : QMainWindow{nullptr, Qt::Window}
    , mainWindow_{mainWindow} {
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowModality(Qt::NonModal);
    if(mainWindow) mainWindow->installEventFilter(this);
    setObjectName(u"HelpWindow"_s);
    setWindowTitle(title.isEmpty() ? tr("Help") : title);

    ui.browser = new Browser{this};
    ui.browser->setObjectName(u"helpBrowser"_s);

    ui.contents = new QTreeWidget{this};
    ui.contents->setObjectName(u"helpContents"_s);
    ui.contents->setHeaderHidden(true);

    auto searchPage = new QWidget{this};
    ui.searchEdit = new QLineEdit{searchPage};
    ui.searchEdit->setObjectName(u"helpSearch"_s);
    ui.searchEdit->setPlaceholderText(tr("Search the help"));
    ui.searchEdit->setToolTip(tr("Sections with all the words; a phrase in \"quotes\" as a whole"));
    ui.searchEdit->setClearButtonEnabled(true);
    ui.searchEdit->addAction(QIcon::fromTheme(u"edit-find"_s), QLineEdit::LeadingPosition);
    ui.searchResults = new QTreeWidget{searchPage};
    ui.searchResults->setObjectName(u"helpSearchResults"_s);
    ui.searchResults->setHeaderHidden(true);
    ui.searchResults->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); // длинные названия -- с «…»
    ui.searchResults->setTextElideMode(Qt::ElideMiddle);
    auto searchLayout = new QVBoxLayout{searchPage};
    searchLayout->setContentsMargins({});
    searchLayout->addWidget(ui.searchEdit);
    searchLayout->addWidget(ui.searchResults);

    ui.sideTabs = new QTabWidget{this};
    ui.sideTabs->addTab(ui.contents, tr("Contents"));
    ui.sideTabs->addTab(searchPage, tr("Search"));

    ui.splitter = new QSplitter{this};
    ui.splitter->addWidget(ui.sideTabs);
    ui.splitter->addWidget(ui.browser);
    ui.splitter->setStretchFactor(1, 1);
    ui.splitter->setChildrenCollapsible(false);
    setCentralWidget(ui.splitter);
    statusBar();

    // Панель инструментов
    static constexpr auto icon = [](const QString& name) { return QIcon::fromTheme(name); };
    auto toolBar = addToolBar(tr("Help"));
    toolBar->setObjectName(u"HelpToolBar"_s);
    toolBar->setMovable(false);
    toolBar->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);

    ui.sideAction = toolBar->addAction(tr("Hide"), this, [this] { setSideVisible(!ui.sideTabs->isVisible()); });
    ui.sideAction->setToolTip(tr("Hide or show the contents"));
    auto backAction = toolBar->addAction(icon(u"go-previous"_s), tr("Back"), ui.browser, &QTextBrowser::backward);
    backAction->setShortcut(QKeySequence::Back);
    backAction->setEnabled(false);
    auto forwardAction = toolBar->addAction(icon(u"go-next"_s), tr("Forward"), ui.browser, &QTextBrowser::forward);
    forwardAction->setShortcut(QKeySequence::Forward);
    forwardAction->setEnabled(false);
    toolBar->addAction(icon(u"go-home"_s), tr("Start"), this, [this] { open({}); });
    toolBar->addSeparator();
    toolBar->addAction(icon(u"zoom-out"_s), tr("Smaller"), QKeySequence::ZoomOut, ui.browser, [this] { ui.browser->zoomOut(); });
    toolBar->addAction(icon(u"zoom-in"_s), tr("Larger"), QKeySequence::ZoomIn, ui.browser, [this] { ui.browser->zoomIn(); });
    toolBar->addSeparator();
    toolBar->addAction(icon(u"edit-find"_s), tr("Search"), QKeySequence::Find, this, [this] {
        setSideVisible(true);
        ui.sideTabs->setCurrentIndex(1);
        ui.searchEdit->setFocus();
        ui.searchEdit->selectAll();
    });
    auto next = new QAction{this};
    next->setShortcut(QKeySequence::FindNext);
    connect(next, &QAction::triggered, this, [this] { findNext(false); });
    auto previous = new QAction{this};
    previous->setShortcut(QKeySequence::FindPrevious);
    connect(previous, &QAction::triggered, this, [this] { findNext(true); });
    addActions({next, previous});
    toolBar->addAction(icon(u"document-save-as"_s), tr("PDF"), this, [this] {
        const QString file = QFileDialog::getSaveFileName(this, tr("Save the page as PDF"),
            windowTitle().section(u" — "_s, -1) + u".pdf"_s, tr("PDF (*.pdf)"));
        if(file.isEmpty()) return;
        QPdfWriter writer{file};
        writer.setPageSize(QPageSize{QPageSize::A4});
        writer.setTitle(windowTitle());
        ui.browser->document()->print(&writer);
        message(tr("Saved: %1").arg(QDir::toNativeSeparators(file)));
    })->setToolTip(tr("Save the page as PDF"));
    // Справка с диска (HELP_DIR) правится на ходу: перечитать без перезапуска.
    if(!Registry::instance().searchPaths().empty())
        toolBar->addAction(icon(u"view-refresh"_s), tr("Reload"), QKeySequence::Refresh, this, [this] {
            const QString topic = currentTopic();
            Registry::instance().reload();
            buildContents();
            originals_.clear();
            preparedRevision_ = -1;
            ui.browser->clearHistory();
            open(topic);
            runSearch();
        });
    connect(ui.browser, &QTextBrowser::backwardAvailable, backAction, &QAction::setEnabled);
    connect(ui.browser, &QTextBrowser::forwardAvailable, forwardAction, &QAction::setEnabled);
    connect(ui.browser, &Browser::brokenLink, this, [this](const QString& target) { message(tr("No such page: %1").arg(target)); });
    connect(ui.browser, qOverload<const QUrl&>(&QTextBrowser::highlighted), this, [this](const QUrl& url) {
        if(url.isEmpty()) statusBar()->clearMessage();
        else statusBar()->showMessage(url.toDisplayString());
    });

    // Переходы по содержанию и результатам поиска
    auto openItem = [this](QTreeWidgetItem* item) {
        if(const QString topic = item->data(0, TopicRole).toString(); !topic.isEmpty()) open(topic);
    };
    connect(ui.contents, &QTreeWidget::itemClicked, this, openItem);
    connect(ui.contents, &QTreeWidget::itemActivated, this, openItem);

    auto searchTimer = new QTimer{this};
    searchTimer->setSingleShot(true);
    searchTimer->setInterval(200);
    connect(searchTimer, &QTimer::timeout, this, &Window::runSearch);
    connect(ui.searchEdit, &QLineEdit::textChanged, searchTimer, qOverload<>(&QTimer::start));
    connect(ui.searchEdit, &QLineEdit::returnPressed, this, [this, searchTimer] {
        searchTimer->stop();
        runSearch();
        if(auto* first = ui.searchResults->topLevelItem(0); first && first->childCount()) {
            ui.searchResults->setCurrentItem(first->child(0));
            emit ui.searchResults->itemActivated(first->child(0), 0);
        }
    });
    auto openResult = [this](QTreeWidgetItem* item) {
        const QString topic = item->data(0, TopicRole).toString();
        if(topic.isEmpty()) return; // модуль или «Ничего не найдено»
        open(topic);
        // Первое вхождение в разделе -- выделить.
        const QString anchor = topic.section(u'#', 1);
        auto section = r::find(sections_, anchor, &Section::anchor);
        const int from = section != sections_.end() ? section->position : 0;
        if(auto it = r::find_if(found_, [from](auto& m) { return m.first >= from; }); it != found_.end()) {
            QTextCursor cursor{ui.browser->document()};
            cursor.setPosition(it->first);
            cursor.setPosition(it->second, QTextCursor::KeepAnchor);
            ui.browser->setTextCursor(cursor);
            ui.browser->ensureCursorVisible();
        }
    };
    connect(ui.searchResults, &QTreeWidget::itemClicked, this, openResult);
    connect(ui.searchResults, &QTreeWidget::itemActivated, this, openResult);

    // Подсветка текущего раздела в содержании при прокрутке
    connect(ui.browser->verticalScrollBar(), &QScrollBar::valueChanged, this, &Window::syncContents);

    // Снимки подгоняются под ширину окна; при изменении размера -- с задержкой
    auto fitTimer = new QTimer{this};
    fitTimer->setSingleShot(true);
    fitTimer->setInterval(150);
    connect(fitTimer, &QTimer::timeout, this, &Window::fitImages);
    ui.browser->resized = [fitTimer] { fitTimer->start(); };

    // Страница (пере)загружена: переход, «Назад»/«Вперёд», смена темы.
    connect(ui.browser, &QTextBrowser::sourceChanged, this, [this](const QUrl& url) {
        shown_ = url;
        if(ui.browser->document()->revision() != preparedRevision_) prepareDocument();
        if(const Page* page = Registry::instance().pageAt(url))
            setWindowTitle((title.isEmpty() ? tr("Help") : title) + u" — "_s + page->title);
        if(url.hasFragment()) {
            // Сам QTextBrowser к якорю с кириллицей не прокручивает; «Назад»/«Вперёд»
            // после этого сигнала всё равно восстанавливают сохранённую позицию.
            const QString anchor = url.fragment(QUrl::FullyDecoded);
            if(r::find(sections_, anchor, &Section::anchor) == sections_.end())
                message(tr("No section «%1» on this page").arg(anchor));
            else ui.browser->scrollToAnchor(anchor);
        }
        highlight();
        syncContents();
    });
    // Значки в тексте берутся из темы: при смене светлой/тёмной схемы перечитать
    connect(qApp->styleHints(), &QStyleHints::colorSchemeChanged, ui.browser, &QTextBrowser::reload);

    resize(1100, 750);
    ui.splitter->setSizes({300, 800});
    QSettings settings;
    settings.beginGroup(SettingsGroup);
    restoreGeometry(settings.value("geometry"_L1).toByteArray());
    ui.splitter->restoreState(settings.value("splitter"_L1).toByteArray());
    setSideVisible(settings.value("sideVisible"_L1, true).toBool());
    settings.endGroup();

    buildContents();
}

Window::~Window() {
    if(mainWindow_) mainWindow_->removeEventFilter(this);
    if(QWidget* owner = parentWidget()) owner->removeEventFilter(this);
}

void Window::open(const QString& topic) {
    stayUsable();
    QUrl url = Registry::instance().url(topic.isEmpty() ? startTopic : topic);
    if(!url.isValid() && !topic.isEmpty()) {
        message(tr("No such page: %1").arg(topic));
        if(!ui.browser->source().isEmpty()) return;
        url = Registry::instance().url(startTopic);
    }
    if(!url.isValid()) { // и начальной нет -- первая страница содержания
        const auto& pages = Registry::instance().pages();
        if(pages.empty()) {
            ui.browser->setPlainText(tr("No help is installed."));
            return;
        }
        url = Registry::instance().url(topicOf(pages.front()));
    }
    if(url == ui.browser->source()) {
        // та же страница и тот же якорь: QTextBrowser не перейдёт, прокручиваем сами
        if(url.hasFragment()) ui.browser->scrollToAnchor(url.fragment(QUrl::FullyDecoded));
        else ui.browser->verticalScrollBar()->setValue(0);
        return;
    }
    ui.browser->setSource(url);
}

QString Window::currentTopic() const { return Registry::instance().topic(ui.browser->source()); }

void Window::closeEvent(QCloseEvent* event) {
    QSettings settings;
    settings.beginGroup(SettingsGroup);
    settings.setValue("geometry"_L1, saveGeometry());
    settings.setValue("splitter"_L1, ui.splitter->saveState());
    settings.setValue("sideVisible"_L1, ui.sideTabs->isVisible());
    settings.endGroup();
    QMainWindow::closeEvent(event);
}

// Модальный диалог блокирует все окна, кроме своих: справку, открытую из него,
// на это время отдаём ему, а когда он закроется -- снова отпускаем.
void Window::stayUsable() {
    QWidget* modal = QApplication::activeModalWidget();
    setOwner(modal && modal != this && !isAncestorOf(modal) ? modal : nullptr);
}

void Window::setOwner(QWidget* owner) {
    if(parentWidget() == owner) return;
    const QRect geometry = this->geometry();
    const bool visible = isVisible();
    if(parentWidget()) parentWidget()->removeEventFilter(this);
    setParent(owner, windowFlags());
    setGeometry(geometry);
    if(owner) owner->installEventFilter(this);
    if(visible) show();
}

bool Window::eventFilter(QObject* watched, QEvent* event) {
    if(event->type() == QEvent::Hide && !event->spontaneous()) {
        if(watched == parentWidget()) // диалог закрывается и может быть удалён вместе со своими окнами
            setOwner(nullptr);
        else if(watched == mainWindow_) // программу закрывают -- справку вместе с ней
            close();
    }
    return QMainWindow::eventFilter(watched, event);
}

void Window::setSideVisible(bool visible) {
    ui.sideTabs->setVisible(visible);
    ui.sideAction->setText(visible ? tr("Hide") : tr("Show"));
    ui.sideAction->setIcon(QIcon::fromTheme(visible ? u"sidebar-collapse-left"_s : u"sidebar-expand-left"_s));
}

void Window::message(const QString& text) { statusBar()->showMessage(text, 6000); }

// Содержание: группа -> модуль -> страница -> разделы. У модуля из одной
// страницы разделы -- прямо под ним.
void Window::buildContents() {
    ui.contents->clear();
    items_.clear();
    auto& registry = Registry::instance();
    const auto& pages = registry.pages();
    QTreeWidgetItem* groupItem{};
    QString group;
    for(const auto& module: registry.modules()) {
        if(!groupItem || module->group != group) {
            group = module->group;
            groupItem = group.isEmpty() ? nullptr : new QTreeWidgetItem{ui.contents, {group}};
            if(groupItem) {
                QFont font = groupItem->font(0);
                font.setBold(true);
                groupItem->setFont(0, font);
            }
        }
        auto* moduleItem = groupItem ? new QTreeWidgetItem{groupItem, {module->title}} : new QTreeWidgetItem{ui.contents, {module->title}};
        auto modulePages = pages | std::views::filter([&](const Page& p) { return p.module == module.get(); });
        const bool single = r::distance(modulePages) == 1;
        for(const Page& page: modulePages) {
            auto* pageItem = single ? moduleItem : new QTreeWidgetItem{moduleItem, {page.title}};
            pageItem->setData(0, TopicRole, topicOf(page));
            pageItem->setToolTip(0, page.title);
            items_.insert(pageKey(page), pageItem);
            if(moduleItem->data(0, TopicRole).isNull()) moduleItem->setData(0, TopicRole, topicOf(page));
            std::array<QTreeWidgetItem*, 7> parents{};
            parents[1] = pageItem;
            for(const Section& s: page.sections) {
                if(s.level < 2 || s.anchor.isEmpty() || s.anchor == u"содержание"_s) continue; // оглавление в тексте дублирует дерево
                QTreeWidgetItem* parent{};
                for(int l = s.level - 1; l > 0 && !parent; --l) parent = parents[l];
                auto* item = new QTreeWidgetItem{parent, {s.title}};
                item->setData(0, TopicRole, topicOf(page, s.anchor));
                item->setToolTip(0, s.title);
                items_.insert(pageKey(page) + u'#' + s.anchor, item);
                parents[s.level] = item;
                std::fill(parents.begin() + s.level + 1, parents.end(), nullptr);
            }
        }
    }
    ui.contents->expandToDepth(0);
}

// Заголовкам -- якоря как на GitHub (ссылки страниц ведут на них).
void Window::prepareDocument() {
    auto doc = ui.browser->document();
    doc->setUndoRedoEnabled(false);
    sections_ = sections(*doc);
    QTextCursor cursor{doc};
    cursor.beginEditBlock();
    for(const Section& s: sections_) {
        if(s.level == 0) continue;
        const QTextBlock block = doc->findBlock(s.position);
        cursor.setPosition(block.position());
        cursor.setPosition(block.position() + block.length() - 1, QTextCursor::KeepAnchor);
        QTextCharFormat format;
        format.setAnchor(true);
        format.setAnchorNames({s.anchor});
        cursor.mergeCharFormat(format);
    }
    cursor.endEditBlock();
    fitImages(); // обновляет preparedRevision_
}

// Снимки окон -- не шире области просмотра, с плавным масштабированием.
void Window::fitImages() {
    auto doc = ui.browser->document();
    const qreal dpr = ui.browser->devicePixelRatioF();
    const qreal available = std::max(200.0, ui.browser->viewport()->width() - 2 * doc->documentMargin() - 8);

    struct Image {
        int position;
        QTextImageFormat format;
    };
    std::vector<Image> images;
    for(auto block = doc->begin(); block.isValid(); block = block.next())
        for(auto it = block.begin(); !it.atEnd(); ++it)
            if(const auto fragment = it.fragment(); fragment.charFormat().isImageFormat())
                if(auto format = fragment.charFormat().toImageFormat(); !format.name().endsWith(".svg"_L1))
                    images.push_back({fragment.position(), format});

    QTextCursor cursor{doc};
    cursor.beginEditBlock();
    for(auto& [position, format]: images) {
        const QString name = format.name();
        const QString key = doc->baseUrl().resolved(QUrl{name}).toString();
        auto it = originals_.find(key);
        if(it == originals_.end()) it = originals_.insert(key, QImage{ui.browser->localPath(QUrl{name})});
        const QImage& original = *it;
        if(original.isNull()) continue;

        const QSizeF natural = QSizeF{original.size()} / Browser::ImageScale;
        const qreal width = std::min(natural.width(), available);
        const QSizeF size{width, natural.height() * width / natural.width()};
        if(QSizeF{format.width(), format.height()} == size && dpr == lastDpr_) continue;

        QImage scaled = original.scaled((size * dpr).toSize(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        scaled.setDevicePixelRatio(dpr);
        doc->addResource(QTextDocument::ImageResource, QUrl{name}, scaled);
        doc->addResource(QTextDocument::ImageResource, doc->baseUrl().resolved(QUrl{name}), scaled);

        format.setWidth(size.width());
        format.setHeight(size.height());
        cursor.setPosition(position);
        cursor.setPosition(position + 1, QTextCursor::KeepAnchor);
        cursor.setCharFormat(format);
    }
    cursor.endEditBlock();
    lastDpr_ = dpr;
    preparedRevision_ = doc->revision();
}

const Section* Window::sectionAt(int position) const {
    auto it = r::upper_bound(sections_, position, {}, &Section::position);
    return it == sections_.begin() ? nullptr : &*std::prev(it);
}

void Window::syncContents() {
    const Page* page = Registry::instance().pageAt(shown_);
    if(!page) return;
    const Section* section = sectionAt(ui.browser->cursorForPosition({4, 4}).position());
    QTreeWidgetItem* item = section && !section->anchor.isEmpty() ? items_.value(pageKey(*page) + u'#' + section->anchor) : nullptr;
    if(!item) item = items_.value(pageKey(*page));
    QSignalBlocker blocker{ui.contents};
    if(item) {
        ui.contents->setCurrentItem(item);
        ui.contents->scrollToItem(item);
    } else {
        ui.contents->clearSelection();
    }
}

void Window::search(const QString& text) {
    setSideVisible(true);
    ui.sideTabs->setCurrentIndex(1);
    ui.searchEdit->setText(text);
    runSearch();
}

// По всей справке: модули с найденными разделами, внутри -- разделы с числом
// вхождений, во всплывающей подсказке -- фрагмент текста.
void Window::runSearch() {
    ui.searchResults->clear();
    query_ = parseQuery(ui.searchEdit->text());
    highlight();
    if(query_.empty()) return;

    const auto hits = Help::search(Registry::instance().pages(), query_);
    QHash<const Module*, QTreeWidgetItem*> modules;
    for(const Hit& hit: hits) {
        QTreeWidgetItem*& top = modules[hit.page->module];
        if(!top) {
            top = new QTreeWidgetItem{ui.searchResults, {hit.page->module->title}};
            QFont font = top->font(0);
            font.setBold(true);
            top->setFont(0, font);
        }
        const QString where = hit.section->title.isEmpty() ? hit.page->title : hit.section->title;
        auto* item = new QTreeWidgetItem{top, {u"%1 (%2)"_s.arg(where).arg(hit.count)}};
        item->setData(0, TopicRole, topicOf(*hit.page, hit.section->anchor));
        item->setToolTip(0, hit.page->title + (hit.snippet.isEmpty() ? QString{} : u"\n"_s + hit.snippet));
    }
    for(auto* top: modules) top->setText(0, u"%1 (%2)"_s.arg(top->text(0)).arg(top->childCount()));
    if(hits.empty()) new QTreeWidgetItem{ui.searchResults, {tr("Nothing found")}};
    ui.searchResults->expandAll();
}

// Все вхождения запроса на открытой странице -- подсветкой.
void Window::highlight() {
    found_.clear();
    QList<QTextEdit::ExtraSelection> selections;
    if(!query_.empty()) {
        found_ = matches(ui.browser->document()->toRawText(), query_);
        QTextCharFormat format;
        format.setBackground(QColor{255, 220, 0});
        format.setForeground(Qt::black);
        for(auto [from, to]: found_) {
            QTextCursor cursor{ui.browser->document()};
            cursor.setPosition(from);
            cursor.setPosition(to, QTextCursor::KeepAnchor);
            selections.push_back({cursor, format});
        }
    }
    ui.browser->setExtraSelections(selections);
}

void Window::findNext(bool backward) {
    if(found_.empty()) return;
    const QTextCursor current = ui.browser->textCursor();
    // Следующее после выделения или предыдущее до него, по кругу.
    auto it = found_.cbegin();
    if(backward) {
        auto rit = r::find_if(found_ | std::views::reverse, [&](auto& m) { return m.first < current.selectionStart(); });
        it = rit == found_.crend() ? std::prev(found_.cend()) : std::prev(rit.base());
    } else {
        it = r::find_if(found_, [&](auto& m) { return m.first >= current.selectionEnd(); });
        if(it == found_.cend()) it = found_.cbegin();
    }
    QTextCursor cursor{ui.browser->document()};
    cursor.setPosition(it->first);
    cursor.setPosition(it->second, QTextCursor::KeepAnchor);
    ui.browser->setTextCursor(cursor);
    ui.browser->ensureCursorVisible();
}

} // namespace Help

#include "moc_helpwindow.cpp"
