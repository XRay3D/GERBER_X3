
/********************************************************************************
 * Author : Damir Bakiev                                                         *
 * Version : 1.1.0                                                               *
 * Date : December 21, 2026                                                      *
 * Website : na                                                                  *
 * Copyright : Damir Bakiev 2016-2026                                            *
 * License:                                                                      *
 * Use, modification & distribution is subject to Boost Software License Ver 1.  *
 * http://www.boost.org/LICENSE_1_0.txt                                          *
 ********************************************************************************/
// #include "a_pch.h"

#include "mainwindow.h"

#include "aboutform.h"
#include "updatecheck.h"
#include "gi.h"
#include "help.h"
#include "abstract_file.h"
#include "abstract_fileplugin.h"
#include "gc_plugin.h"
#include "gc_propertiesform.h"
#include "gc_simdialog.h"
#include "gcode.h"
#include "gi_datapath.h"
#include "gi_datasolid.h"
#include "gi_point.h"
#include "graphicsview.h"
#include "loadprogressdialog.h"
#include "plugindialog.h"
#include "project.h"
#include "scripteditor.h"
#include "settingsdialog.h"
#include "shape_ops.h"
#include "shapepluginin.h"
#include "tool_database.h"

// #include <QPdfWriter>
#include <QPrintPreviewDialog>
#include <QPrinter>
#include <QSaveFile>
#include <QDesktopServices>
// #include <QtWidgets>

// static auto PointConverter = QMetaType::registerConverter(&Point::toString); NOTE

inline constexpr auto G_CODE_PROPERTIES = "GCodeProperties"_hash32;

static const int id[]{
    qRegisterMetaType<QtMsgType>("QtMsgType"),
};

bool operator<(const QPair<Tool, Side>& p1, const QPair<Tool, Side>& p2) {
    return p1.first.hash() < p2.first.hash() || (!(p2.first.hash() < p1.first.hash()) && p1.second < p2.second);
}

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow{parent}
    , recentFiles{this, u"recentFiles"_s}
    , recentProjects{this, u"recentProjects"_s}
    , project_{new Project{this}}
    , actionGroup{this} {
    App::setMainWindow(this);
    App::setUndoStack(&undoStack_);
    setIconSize({24, 24});

    ui.setupUi(this);
    QFont f{};
    f.setStyleHint(QFont::Monospace);
    ui.statusbar->setFont(f);

    LayoutFrames* lfp;
    ui.grView->scene()->addItem(new Gi::Marker{Gi::Marker::Home});
    ui.grView->scene()->addItem(new Gi::Marker{Gi::Marker::Zero});

    App::setPin0(new Gi::Pin);
    App::setPin1(new Gi::Pin);
    App::setPin2(new Gi::Pin);
    App::setPin3(new Gi::Pin);

    ui.grView->scene()->addItem(&App::pin0());
    ui.grView->scene()->addItem(&App::pin1());
    ui.grView->scene()->addItem(&App::pin2());
    ui.grView->scene()->addItem(&App::pin3());
    ui.grView->scene()->addItem(lfp = new LayoutFrames());

    connect(ui.grView, &GraphicsView::fileDroped, this, &MainWindow::loadFile);

    connect(project_, &Project::homePosChanged, App::homePtr(), qOverload<const QPointF&>(&Gi::Marker::setPos));
    connect(project_, &Project::zeroPosChanged, App::zeroPtr(), qOverload<const QPointF&>(&Gi::Marker::setPos));
    connect(project_, &Project::pinsPosChanged, qOverload<const QPointF[4]>(&Gi::Pin::setPos));
    connect(project_, &Project::layoutFrameUpdate, lfp, &LayoutFrames::updateRect);
    connect(project_, &Project::changed, this, &MainWindow::documentWasModified);
    connect(project_, &Project::openListed, this, &MainWindow::projectListed);
    connect(project_, &Project::openFileRead, this, [this](int index) { projectRowDone(index, false); });
    connect(project_, &Project::openFilePlaced, this, [this](int index) { projectRowDone(index, true); });

    parserThread.start(QThread::HighestPriority);

    connect(ui.grView, &GraphicsView::mouseMove, this, [this](const QPointF& point) { // status bar
        auto gpoint = point - App::project().zeroPos();
        auto str = std::format("Origin: X{:8.3f}, Y{:8.3f} | Zeroed: X{:8.3f},Y{:8.3f}",
            point.x(), point.y(), gpoint.x(), gpoint.y());
        ui.statusbar->showMessage(QString::fromStdString(str));
        // ui.statusbar->showMessage(u"Origin: X = %1, Y = %2\tZeroed: X = %3, Y = %4"_s
        // .arg(point.x(), 8, 'f', 3)
        // .arg(point.y(), 8, 'f', 3)
        // .arg(gpoint.x(), 8, 'f', 3)
        // .arg(gpoint.y(), 8, 'f', 3));
    });

    ui.treeView->setModel(new FileTree::Model{ui.treeView});

    connect(ui.treeView, &FileTree::View::saveGCodeFile, this, &MainWindow::saveGCodeFile);
    connect(ui.treeView, &FileTree::View::editGCodeFile, this, &MainWindow::editGcFile);
    connect(ui.treeView, &FileTree::View::saveGCodeFiles, this, &MainWindow::saveGCodeFiles); // NOTE unused
    connect(ui.treeView, &FileTree::View::saveSelectedGCodeFiles, this, &MainWindow::saveSelectedGCodeFiles);

    connect(this, &MainWindow::logMessage, this, &MainWindow::loggingHandler, Qt::QueuedConnection); // thread safe logging
}

MainWindow::~MainWindow() {
    // Форма в доке принадлежит плагину: без closeEvent (выход из CLI-сценария)
    // док удалил бы её вместе с собой, а плагин -- ещё раз.
    if(dockWidget_) swapDockWidget(dockPlaceholder_);
    abandonLoading(); // иначе wait() ждал бы, пока дочитается большой файл
    parserThread.quit();
    parserThread.wait();
    // Узлы файлов в деструкторе убирают файл из проекта, а проект -- дочерний
    // объект окна, созданный раньше дерева, и удаляется первым. Без closeEvent
    // дерево надо закрыть здесь, пока проект жив.
    if(auto model = App::fileModelPtr()) model->closeProject();
    App::setMainWindow(nullptr);
}

void MainWindow::init() {
    for(auto& [type, ptr]: App::filePlugins()) { // connect plugins
        ptr->moveToThread(&parserThread);
        connect(ptr, &AbstractFilePlugin::fileError, this, &MainWindow::fileError, Qt::QueuedConnection);
        connect(ptr, &AbstractFilePlugin::fileProgress, this, &MainWindow::fileProgress, Qt::QueuedConnection);
        connect(ptr, &AbstractFilePlugin::fileCanceled, this, &MainWindow::fileCanceled, Qt::QueuedConnection);
        connect(ptr, &AbstractFilePlugin::fileReady, this, &MainWindow::addFileToPro, Qt::QueuedConnection);
        connect(ptr, &AbstractFilePlugin::setDockWidget, this, &MainWindow::setDockWidget);
        // Именно parseFileTask, а не parseFile: обёртка заводит область отмены,
        // без неё кнопка отмены у строки ничего не остановит.
        connect(this, &MainWindow::parseFile, ptr, &AbstractFilePlugin::parseFileTask, Qt::QueuedConnection);
        connect(project_, &Project::reloadFile, ptr, &AbstractFilePlugin::parseFileTask, Qt::QueuedConnection);
    }

    // Перезагрузку по изменению файла на диске инициирует Project, минуя
    // loadFile, -- строку в окне заводим здесь, иначе у неё не было бы ни
    // прогресса, ни кнопки отмены.
    connect(project_, &Project::reloadFile, this, [this](const QString& fileName, int type) {
        if(auto* plugin = App::filePlugin(static_cast<uint32_t>(type))) {
            loadingBy_[fileName] = plugin;
            loadProgress()->addTask(fileName);
        }
    });

    initWidgets();

    // FIXME GCode::PropertiesForm(); // init default vars;

    setCurrentFile(QString());
    loadSettings();
}

QMenu* MainWindow::createPopupMenu() {
    QMenu* menu = QMainWindow::createPopupMenu();
    menu->removeAction(dockWidget_->toggleViewAction());
    menu->removeAction(toolpathToolBar->toggleViewAction());
    menu->removeAction(ui.treeDockWidget->toggleViewAction());

    menu->addAction(tr("Icon size = 24"), this, [this]() { setToolBarIconSize(24); });
    menu->addAction(tr("Icon size = 48"), this, [this]() { setToolBarIconSize(48); });
    menu->addAction(tr("Icon size = 72"), this, [this]() { setToolBarIconSize(72); });

    qDebug() << menu->parent();

    return menu;
}

void MainWindow::setToolBarIconSize(int size) {
    setIconSize({size, size});
    // Панель без собственного размера при каждой смене стиля (а её вызывает и
    // открытие настроек) берёт размер из стиля, хотя у окна он прежний -- и
    // повторный выбор того же размера до неё уже не доходит.
    for(auto toolBar: findChildren<QToolBar*>(Qt::FindDirectChildrenOnly))
        toolBar->setIconSize({size, size});
}

const QDockWidget* MainWindow::dockWidget() const { return dockWidget_; }

QDockWidget* MainWindow::dockWidget() { return dockWidget_; }

void MainWindow::loggingHandler(QtMsgType type, const QStringList& context, const QString& message) {
    ui.loggingTextBrowser->setTextColor(QColor{128, 128, 128});
    enum {
        Category,
        File,
        Function,
        Line,
    };
    auto file = context[File].split(u'/').back();
    static constexpr QColor color[]{
        QColor{128, 128, 128}, // gray   QtDebugMsg
        QColor{255, 128, 000}, // orange QtWarningMsg
        QColor{255, 000, 000}, // red    QtCriticalMsg
        QColor{255, 000, 000}, // red    QtFatalMsg
        QColor{128, 128, 255}, // blue   QtInfoMsg
    };
    ui.loggingTextBrowser->setTextColor(color[type]);
    ui.loggingTextBrowser->insertPlainText(message);
    ui.loggingTextBrowser->setTextColor(*color);
    ui.loggingTextBrowser->insertPlainText(u" <- %1: %2 '%3'"_s.arg(file, context[Line], context[Function].split(u'(').front()));
    ui.loggingTextBrowser->append({});
    ui.loggingTextBrowser->moveCursor(QTextCursor::MoveOperation::End);
}

void MainWindow::loadFile(const QString& fileName) {
    if(!QFileInfo::exists(fileName)) return;
    lastPath = QFileInfo(fileName).absolutePath();
    if(fileName.endsWith(u".g2g"_s)) {
        if(openingProject_) return; // уже открывается -- второй запрос из очереди событий
        if(closeProject()) {
            // Окно на экране -- читаем в фоне и показываем ход; до show() (запуск,
            // командная строка) -- на месте: ждать там некому и нечего рисовать.
            const bool background = isVisible();
            if(background) {
                openingProject_ = true;
                qApp->installEventFilter(this);
                QGuiApplication::setOverrideCursor(Qt::BusyCursor);
            }
            const bool opened = project_->open(fileName, background);
            if(background) {
                QGuiApplication::restoreOverrideCursor();
                qApp->removeEventFilter(this);
                openingProject_ = false;
                for(const QString& row: std::as_const(projectRows_))
                    if(loadProgress_) loadProgress_->removeTask(row);
                projectRows_.clear();
            }
            if(!opened && project_->openCanceled()) {
                setCurrentFile({});
                statusBar()->showMessage(tr("Opening the project was canceled"), 5000);
                return;
            }
            if(!opened) {
                // Проект остаётся безымянным: с именем непрочитанного файла
                // следующее же «Сохранить» молча записало бы пустой проект
                // поверх оригинала.
                setCurrentFile({});
                statusBar()->showMessage(Project::tr("Project loading error"), 5000);
                if(!App::isDebug()) // headless/отладочный прогон не блокировать модальным окном
                    QMessageBox::warning(this, Project::tr("Project loading error"),
                        QDir::toNativeSeparators(fileName) + u"\n\n"_s + project_->lastError());
                return;
            }
            if(const auto& skipped = project_->skipped(); skipped.isEmpty())
                setCurrentFile(fileName);
            else {
                // Прочитано не всё: проект отвязан от файла, иначе «Сохранить»
                // молча стёрло бы непрочитанное.
                setCurrentFile({});
                const QFileInfo fi{fileName};
                suggestedName_ = fi.path() + u'/' + fi.completeBaseName() + u"_copy.g2g"_s;
                statusBar()->showMessage(tr("The project was not loaded completely"), 5000);
                if(!App::isDebug())
                    QMessageBox::warning(this, tr("The project was not loaded completely"),
                        tr("%1\n\nThese elements could not be loaded:\n%2\n\n"
                           "The project is left without a name so that saving does not erase them from the file.")
                            .arg(QDir::toNativeSeparators(fileName), skipped.join(u'\n')));
            }
            ui.treeView->selectionModel()->select(ui.treeView->model()->index(0, 0), QItemSelectionModel::Select);
            return;
        }
    } else {
        if(project_->contains(fileName) > -1
            && QMessageBox::question(this, tr("Warning"), //
                   tr("Do you want to reload file %1?").arg(QFileInfo(fileName).fileName()), QMessageBox::Ok | QMessageBox::Cancel)
                == QMessageBox::Cancel)
            return;
        for(auto& [type, ptr]: App::filePlugins()) {
            if(ptr->thisIsIt(fileName)) {
                // Строка в окне заводится СРАЗУ, а не по первому fileProgress:
                // разбор идёт в очереди одного parserThread, и до своего
                // прогресса файл может ждать сколько угодно -- всё это время
                // его надо и показывать, и давать отменить. Плюс прогресс
                // шлёт не всякий плагин.
                loadingBy_[fileName] = ptr;
                loadProgress()->addTask(fileName);
                ptr->beginTask(fileName);
                emit parseFile(fileName, int(type));
                return;
            }
        }
        // Никто не взялся: файл либо не открылся, либо неизвестного вида.
        QFile file{fileName};
        fileError(fileName, file.open(QFile::ReadOnly) ? tr("Unknown file format") : file.errorString());
        return;
    }
    qDebug() << fileName;
}

LoadProgressDialog* MainWindow::loadProgress() {
    if(!loadProgress_) {
        loadProgress_ = new LoadProgressDialog{this};
        connect(loadProgress_, &LoadProgressDialog::cancelRequested,
            this, &MainWindow::cancelLoading);
    }
    return loadProgress_;
}

void MainWindow::cancelLoading(const QString& fileName) {
    // Собственно остановкой занимается плагин: у него стоп-токен, который
    // видит парсер. Строку отсюда не убираем -- она исчезнет, когда плагин
    // отчитается (fileCanceled/fileProgress(1,1)), иначе окно врало бы об
    // остановке ещё не остановленного разбора.
    if(auto* plugin = loadingBy_.value(fileName)) plugin->requestCancel(fileName);
    // Строка файла из открываемого проекта: файлы проекта по одному не
    // отменить, останавливается всё открытие -- после файла, который читается.
    if(projectRows_.contains(fileName)) project_->cancelOpen();
}

void MainWindow::projectListed(const QStringList& names) {
    if(!openingProject_) return;
    for(int index{}; const QString& name: names) {
        // Ключ строки -- со своим номером: имена в проекте могут совпадать.
        const QString row = u"%1 \u2022 %2"_s.arg(++index).arg(name.isEmpty() ? tr("file %1").arg(index) : QFileInfo{name}.fileName());
        projectRows_ << row;
        loadProgress()->addTask(row);
        // Файлы читаются по очереди: бежит полоса только у того, что читается.
        loadProgress()->setTaskProgress(row, 2, 0);
    }
    if(!projectRows_.isEmpty()) loadProgress()->setTaskBusy(projectRows_.front());
}

void MainWindow::projectRowDone(int index, bool placed) {
    if(index < 0 || index >= projectRows_.size() || !loadProgress_) return;
    // Прочитан -- половина пути: дальше графика и сцена, уже в потоке окна.
    if(placed)
        loadProgress_->removeTask(projectRows_[index]);
    else {
        loadProgress_->setTaskProgress(projectRows_[index], 2, 1);
        if(index + 1 < projectRows_.size()) loadProgress_->setTaskBusy(projectRows_[index + 1]);
    }
}

void MainWindow::abandonLoading() {
    for(const auto& [fileName, plugin]: loadingBy_.asKeyValueRange()) {
        plugin->requestCancel(fileName);
        ++abandoned_[fileName];
        if(loadProgress_) loadProgress_->removeTask(fileName);
    }
    loadingBy_.clear();
}

void MainWindow::logMessage2(QtMsgType type, const QMessageLogContext& context, const QString& message) {
    emit logMessage(type, {
                              QString::fromUtf8(context.category),
                              QString::fromUtf8(context.file),
                              QString::fromUtf8(context.function),
                              QString::number(context.line),
                          },
        message);
}

void MainWindow::fileError(const QString& fileName, const QString& error) {
    if(abandoned_.contains(fileName)) return;
    qCritical() << u"fileError "_s << fileName << error;
    if(Cli::active()) return Cli::fail(fileName + u": "_s + error);

    ui.loggingDockWidget->show();
    ui.loggingTextBrowser->setTextColor(Qt::darkGray);
    ui.loggingTextBrowser->append(fileName);
    ui.loggingTextBrowser->setTextColor(Qt::darkRed);
    ui.loggingTextBrowser->append(error);
    ui.loggingTextBrowser->append({});
}

void MainWindow::fileProgress(const QString& fileName, int max, int value) {
    // Протокол плагинов: (max>0, value==0) -- старт, (1,1) -- конец, иначе шаг.
    // Строка уже заведена в loadFile, поэтому старт только уточняет максимум.
    //
    // Прежний код обращался к QMap::operator[] и на «конце»/«шаге» без старта
    // вставлял туда nullptr, который тут же разыменовывал. Путь был реальный:
    // пустой gerber шлёт fileProgress(name, 0, 0) сразу после fileError.
    const bool finished = max == 1 && value == 1;
    if(auto it = abandoned_.find(fileName); it != abandoned_.end()) {
        if(finished && !--*it) abandoned_.erase(it); // конец приходит последним
        return;
    }
    if(finished) {
        // Неудачная перезагрузка тоже закончилась: о следующем изменении
        // файла надо спросить снова.
        project_->reloadAborted(fileName);
        loadingBy_.remove(fileName);
        if(loadProgress_) loadProgress_->removeTask(fileName);
    } else if(loadProgress_)
        loadProgress_->setTaskProgress(fileName, max, value);
}

void MainWindow::fileCanceled(const QString& fileName) {
    qInfo() << "загрузка отменена:" << fileName;
    if(abandoned_.contains(fileName)) return;
    loadingBy_.remove(fileName);
    if(loadProgress_) loadProgress_->removeTask(fileName);
    // Отменяли перезагрузку -- снять пометку «этот файл уже перезагружается»,
    // её ставит watcher и снимает только успешный Project::reload.
    project_->reloadAborted(fileName);
}

void MainWindow::addFileToPro(AbstractFile* file) {
    if(abandoned_.contains(file->name())) { // разобран для уже закрытого проекта
        delete file;
        return;
    }
    if(project_->isUntitled() && suggestedName_.isEmpty()) {
        QString name(QFileInfo(file->name()).path());
        name += u'/' + name.split(u'/').back() + u".g2g"_s;
        // Занятое имя проекту не присваивается: Save молча затёр бы чужой файл.
        // Оно остаётся подсказкой для «Сохранить как», о замене спросит диалог.
        if(QFileInfo::exists(name))
            suggestedName_ = name;
        else
            setCurrentFile(name);
    }
    project_->addFile(file);
    recentFiles.prependToRecentFiles(file->name());
    // Толщину проекта не трогаем: заготовка на столе может быть другой.
    if(const auto stock = file->stock(); stock.board >= 0.001 && std::abs(stock.board - project_->boardThickness()) > 6e-4)
        statusBar()->showMessage(tr("%1: board thickness %2 mm. You can take it in the G-code properties")
                                     .arg(stock.source).arg(stock.board, 0, 'f', 3), 15000);
    // ui.grView->zoomFit();
}

void MainWindow::open() {
    auto extensions = v::join_with(App::filePlugins()
                              | v::transform(&FilePluginMap::value_type::second)
                              | v::transform(&AbstractFilePlugin::extension)
                              | v::filter(&QString::size),
                          u";;")
        | r::to<QString>();
    QStringList files{QFileDialog::getOpenFileNames(
        this, tr("Open File"), lastPath, tr("Any (*.*);;Project (*.g2g);;") + extensions)};

    if(files.isEmpty()) return;

    if(files.filter(QRegularExpression(u".+g2g$"_s)).size()) {
        loadFile(files.at(files.indexOf(QRegularExpression(u".+g2g$"_s))));
        return;
    } else {
        for(QString& fileName: files) loadFile(fileName);
    }
}

namespace {

// Есть ли у имени расширение. Просто искать точку нельзя: имена УП содержат
// диаметр инструмента («..._M-D1.9MM»), и «9MM» -- не расширение. Поэтому своим
// считается только короткий хвост, начинающийся с буквы (.tap, .ngc).
bool hasOwnSuffix(const QString& name) {
    const QString suffix = QFileInfo{name}.suffix();
    return 0 < suffix.size() && suffix.size() < 6 && suffix.front().isLetter()
        && r::all_of(suffix, [](QChar c) { return c.isLetterOrNumber(); });
}

// getSaveFileName, который не теряет расширение: системный диалог его может и не
// дописать. Дописанное имя диалог не видел, о замене файла спрашиваем сами.
// keepOther -- не трогать другое расширение, введённое пользователем.
QString getSaveName(QWidget* parent, const QString& title, QString name,
    const QString& filter, const QString& extension, bool keepOther) {
    const QString suffix = extension.isEmpty() ? QString{} : u'.' + extension;
    if(!name.endsWith(suffix)) name += suffix;
    for(;;) {
        name = QFileDialog::getSaveFileName(parent, title, name, filter);
        if(name.isEmpty() || name.endsWith(suffix) || (keepOther && hasOwnSuffix(name)))
            return name;
        name += suffix;
        if(!QFileInfo::exists(name)
            || QMessageBox::warning(parent, title,
                   QFileDialog::tr("%1 already exists.\nDo you want to replace it?").arg(QDir::toNativeSeparators(name)),
                   QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
                == QMessageBox::Yes)
            return name;
    }
}

} // namespace

bool MainWindow::save() {
    if(project_->isUntitled())
        return saveAs();
    else
        return saveFile(project_->name());
}

bool MainWindow::saveAs() {
    QString file(
        // Без .g2g проект потом не открыть: loadFile узнаёт его по расширению.
        getSaveName(this, tr("Open File"),
            suggestedName_.isEmpty() ? project_->name() : suggestedName_, tr("Project (*.g2g)"),
            u"g2g"_s, false));
    if(file.isEmpty())
        return false;
    return saveFile(file);
}

void MainWindow::about() {
    AboutForm a(this);
    a.exec();
}

void MainWindow::showReplacedScripts() {
    const QDir root{Paths::scripts()};
    QStringList names;
    for(const QString& path: Paths::replacedScripts()) names << root.relativeFilePath(path);
    // Не модальное: работа с проектом не прерывается.
    auto* box = new QMessageBox{QMessageBox::Information, tr("Scripts updated"),
        tr("This version of GGEasy has new versions of scripts you have edited. "
           "They have been replaced, your files are kept in %1:")
                .arg(QDir::toNativeSeparators(root.filePath(u"backup"_s)))
            + u"\n\n"_s + names.join(u'\n'),
        QMessageBox::Ok, this};
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setModal(false);
    box->show();
}

void MainWindow::checkForUpdates() {
    if(!UpdateCheck::enabled()) return;
    auto* check = new UpdateCheck{this};
    connect(check, &UpdateCheck::finished, this, [this, check](const UpdateCheck::Result& res) {
        check->deleteLater();
        // Неудачная проверка при запуске молчит: нет сети -- не повод для окна.
        QSettings settings;
        settings.beginGroup(u"Updates"_s);
        if(!res.newer || res.tag == settings.value(u"announced"_s).toString()) return;
        settings.setValue(u"announced"_s, res.tag);
        // Не модальное: работа с проектом не прерывается.
        auto* box = new QMessageBox{QMessageBox::Information, tr("New version"),
            tr("GGEasy %1 is out (you have %2).<br><br><a href=\"%3\">Release page</a> · "
               "<a href=\"%4\">All releases</a>")
                .arg(res.tag.toHtmlEscaped(), qApp->applicationVersion(), res.url, releasesUrl()),
            QMessageBox::Close, this};
        box->setTextFormat(Qt::RichText);
        box->setTextInteractionFlags(Qt::TextBrowserInteraction);
        box->setInformativeText(tr("The check at startup can be turned off in «Help › About»."));
        QPushButton* open = box->addButton(tr("Open page"), QMessageBox::AcceptRole);
        connect(open, &QPushButton::clicked, this, [url = res.url] { QDesktopServices::openUrl(QUrl{url}); });
        box->setAttribute(Qt::WA_DeleteOnClose);
        // show(), не open(): open() делает окно модальным к главному.
        box->setModal(false);
        box->show();
    });
    check->start();
}

bool MainWindow::closeProject() {
    if(!maybeSave()) return false;
    dropProject();
    return true;
}

void MainWindow::dropProject() {
    abandonLoading();
    dockWidget_->close();
    App::fileModel().closeProject();
    setCurrentFile(QString());
    project_->close();
    if(App::gcPropertiesFormPtr()) App::gcPropertiesForm().load();
}

void MainWindow::initWidgets() {
    createActions();
    setUnifiedTitleAndToolBarOnMac(true);
}

// Что попадёт на лист: видимое содержимое там, где оно стоит на сцене. Файл
// или фигура могут быть сдвинуты, и собственный прямоугольник объекта про это
// не знает. Направляющие -- разметка вида.
static QRectF pageRect(const QList<QGraphicsItem*>& items) {
    QRectF rect;
    for(const QGraphicsItem* item: items)
        if(item->isVisible() && item->type() != Gi::Type::Guide && !item->boundingRect().isNull()) {
            auto* gi = dynamic_cast<const Gi::Item*>(item);
            rect |= gi ? gi->contentRect() : item->sceneBoundingRect();
        }
    return rect;
}

void MainWindow::printDialog() {
    QPrinter printer{QPrinter::HighResolution};
    QPrintPreviewDialog preview{&printer, this};
    connect(&preview, &QPrintPreviewDialog::paintRequested, [](QPrinter* pPrinter) {
        // ScopedTrue sTrue(App::app_->drawPdf_);
        // NOTE App::setDrawPdf(true);
        const QRectF rect = pageRect(App::grView().scene()->items());
        QSizeF size(rect.size());

        QMarginsF margins{10, 10, 10, 10};
        QSizeF mSize(margins.left() + margins.right(), margins.top() + margins.bottom());
        pPrinter->setPageMargins(margins);
        pPrinter->setPageSize(QPageSize(size + mSize, QPageSize::Millimeter));
        pPrinter->setResolution(4800);
        QPainter painter{pPrinter};
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setTransform(QTransform().scale(1.0, -1.0));
        painter.translate(0, -(pPrinter->resolution() / 25.4) * size.height());
        App::grView().scene()->render(&painter,
            QRectF(0, 0, pPrinter->width(), pPrinter->height()),
            rect, Qt::KeepAspectRatio /*IgnoreAspectRatio*/);
        // NOTE App::setDrawPdf(false);
    });
    preview.exec();
}

void MainWindow::renderPdf() {
    QString curFile = QFileDialog::getSaveFileName(nullptr, tr("Save PDF file"), lastPath, tr("File(*.pdf)"));
    if(curFile.isEmpty())
        return;

    App::setDrawPdf(true);

    const QRectF rect = pageRect(ui.grView->scene()->items());

    // QRectF rect(ui.grView->scene()->itemsBoundingRect());
    // QRectF rect {App::layoutFrames().boundingRect()};

    QSizeF size(rect.size());

    QPdfWriter pdfWriter{curFile};
    // pdfWriter.setPageSizeMM(size);
    // pdfWriter.setMargins({0, 0, 0, 0});
    // pdfWriter.setResolution(1000000);
    QMarginsF margins{10, 10, 10, 10};
    QSizeF mSize(margins.left() + margins.right(), margins.top() + margins.bottom());
    pdfWriter.setPageMargins(margins);
    pdfWriter.setPageSize(QPageSize(size + mSize, QPageSize::Millimeter));
    pdfWriter.setResolution(4800);

    QPainter painter{&pdfWriter};
    if(!painter.isActive()) { // файл не открылся на запись
        App::setDrawPdf(false);
        QMessageBox::warning(this, tr("Warning"), tr("Cannot write file %1.").arg(QDir::toNativeSeparators(curFile)));
        return;
    }
    painter.setTransform(QTransform().scale(1.0, -1.0));
    painter.translate(0, -(pdfWriter.resolution() / 25.4) * size.height());
    ui.grView->scene()->render(&painter,
        QRectF(0, 0, pdfWriter.width(), pdfWriter.height()),
        rect, Qt::IgnoreAspectRatio);

    App::setDrawPdf(false);
}

void MainWindow::loadSettings() {
    QSettings settings;
    settings.beginGroup(u"MainWindow"_s);
    restoreGeometry(settings.value(u"geometry"_s, QByteArray()).toByteArray());
    restoreState(settings.value(u"state"_s, QByteArray()).toByteArray());
    lastPath = settings.value(u"lastPath"_s).toString();
    // restoreState() размер иконок не хранит. Границы -- от испорченного конфига.
    if(const int size = settings.value(u"iconSize"_s, 24).toInt(); 16 <= size && size <= 256)
        setToolBarIconSize(size);

    for(auto toolBar: findChildren<QToolBar*>()) {
        settings.beginReadArray(toolBar->objectName());
        int ctr{};
        for(auto action: toolBar->actions()) {
            settings.setArrayIndex(ctr++);
            action->setVisible(settings.value(u"actionIsVisible"_s, true).toBool());
        }
        settings.endArray();
    }

    if(App::isDebug())
        loadFile(settings.value(u"project"_s).toString());

    settings.endGroup();
}

void MainWindow::saveSettings() {
    QSettings settings;
    settings.beginGroup(u"MainWindow"_s);
    settings.setValue(u"geometry"_s, saveGeometry());
    settings.setValue(u"state"_s, saveState());
    settings.setValue(u"lastPath"_s, lastPath);
    settings.setValue(u"iconSize"_s, iconSize().width());
    settings.setValue(u"project"_s, project_->name());
    // toolBar actions visible
    for(auto toolBar: findChildren<QToolBar*>()) {
        settings.beginWriteArray(toolBar->objectName());
        int ctr{};
        for(auto action: toolBar->actions()) {
            settings.setArrayIndex(ctr++);
            settings.setValue(u"actionIsVisible"_s, action->isVisible());
        }
        settings.endArray();
    }
    settings.endGroup();
}

void MainWindow::selectAll() {
    auto data{actionGroup.checkedAction() ? actionGroup.checkedAction()->data() : QVariant{}};
    if(!data.isNull() && data.toBool()) {
        for(QGraphicsItem* item: App::grView().items(Gi::Type::Preview))
            item->setSelected(true);
    } else {
        for(QGraphicsItem* item: App::grView().items())
            if(item->isVisible() && item->opacity() > 0 && item->type() != Gi::Type::Guide)
                item->setSelected(true);
        Shapes::AbstractShape::dropSelectOrder(); // «Разница» считает от первой выделенной
    }
}

void MainWindow::deSelectAll() {
    if(dockWidget_->isVisible()) return;
    for(QGraphicsItem* item: App::grView().items())
        if(item->isVisible())
            item->setSelected(false);
}

void MainWindow::createActions() {
    dockWidget_ = new QDockWidget{this};
    dockWidget_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    // dockWidget_->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    dockWidget_->setObjectName(u"dwCreatePath"_s);
    dockWidget_->installEventFilter(this);
    // Пустышка на время, пока в доке нет формы: одна на всё время жизни окна.
    dockPlaceholder_ = new QWidget{dockWidget_};
    dockWidget_->setWidget(dockPlaceholder_);
    addDockWidget(Qt::RightDockWidgetArea, dockWidget_);

    QFont font;
    font.setBold(true);
    dockWidget_->setFont(font);

    // fileMenu
    createActionsFile();
    // zoomToolBar
    createActionsZoom();
    // fileEdit // Selection / Delete selected
    createActionsEdit();
    // serviceMenu
    createActionsService();
    // toolpathToolBar
    createActionsToolPath();
    // grafica
    createActionsShape();
    // helpMenu
    createActionsHelp();

    statusBar()->showMessage(tr("Ready"));
}

void MainWindow::createActionsFile() {
    fileMenu = menuBar()->addMenu(tr("&File"));
    fileMenu->setObjectName(u"fileMenu"_s);

    fileToolBar = addToolBar(tr("File"));
    fileToolBar->setObjectName(u"fileToolBar"_s);
    fileToolBar->setToolTip(tr("File"));

    fileToolBar->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(fileToolBar, &QToolBar::customContextMenuRequested, this, &MainWindow::customContextMenuForToolBar);
    QAction* action;
    // New
    action = fileMenu->addAction(QIcon::fromTheme(u"project-development-new-template"_s), tr("&New project"), this, &MainWindow::newFile);
    action->setShortcuts(QKeySequence::New);
    action->setStatusTip(tr("Create a new file"));
    fileToolBar->addAction(QIcon::fromTheme(u"project-development-new-template"_s), tr("&New project"), this, &MainWindow::newFile);

    // Open
    action = fileMenu->addAction(QIcon::fromTheme(u"document-open"_s), tr("&Open..."), this, &MainWindow::open);
    action->setShortcuts(QKeySequence::Open);
    action->setStatusTip(tr("Open an existing file"));
    fileToolBar->addAction(QIcon::fromTheme(u"document-open"_s), tr("&Open..."), this, &MainWindow::open);

    // Save
    action = fileMenu->addAction(QIcon::fromTheme(u"document-save"_s), tr("&Save project"), this, &MainWindow::save);
    action->setShortcuts(QKeySequence::Save);
    action->setStatusTip(tr("Save the document to disk"));
    fileToolBar->addAction(QIcon::fromTheme(u"document-save"_s), tr("&Save project"), this, &MainWindow::save);

    // Save As
    action = fileMenu->addAction(QIcon::fromTheme(u"document-save-as"_s), tr("Save project &As..."), this, &MainWindow::saveAs);
    action->setShortcuts(QKeySequence::SaveAs);
    action->setStatusTip(tr("Save the document under a new name"));
    fileToolBar->addAction(QIcon::fromTheme(u"document-save-as"_s), tr("Save project &As..."), this, &MainWindow::saveAs);

    // Close project
    closeAllAct_ = fileMenu->addAction(QIcon::fromTheme(u"document-close"_s), tr("&Close project \"%1\""), this, &MainWindow::closeProject);
    closeAllAct_->setShortcuts(QKeySequence::Close);
    closeAllAct_->setStatusTip(tr("Close project"));
    // closeAllAct_->setEnabled(false);
    fileToolBar->addAction(QIcon::fromTheme(u"document-close"_s), tr("&Close project \"%1\"").arg(u""), this, &MainWindow::closeProject);

    fileMenu->addSeparator();
    fileToolBar->addSeparator();

    // Save Selected Tool Paths
    action = fileMenu->addAction(QIcon::fromTheme(u"document-save-all"_s), tr("&Save Selected Tool Paths..."), this, &MainWindow::saveSelectedGCodeFiles);
    action->setStatusTip(tr("Save selected toolpaths"));
    fileToolBar->addAction(QIcon::fromTheme(u"document-save-all"_s), tr("&Save Selected Tool Paths..."), this, &MainWindow::saveSelectedGCodeFiles);

    // Export PDF
    action = fileMenu->addAction(QIcon::fromTheme(u"acrobat"_s), tr("&Export PDF..."), this, &MainWindow::renderPdf);
    action->setStatusTip(tr("Export to PDF file"));
    fileToolBar->addAction(QIcon::fromTheme(u"acrobat"_s), tr("&Export PDF..."), this, &MainWindow::renderPdf);

    fileMenu->addSeparator();
    fileMenu->addSeparator();

    recentFiles.createMenu(fileMenu, tr("Recent Files..."));
    recentProjects.createMenu(fileMenu, tr("Recent Projects..."));

    fileMenu->addSeparator();

    action = fileMenu->addAction(QIcon::fromTheme(u"document-print"_s), tr("P&rint"), this, &MainWindow::printDialog);
    action->setShortcuts(QKeySequence::Print);
    action->setStatusTip(tr("Print"));

    fileMenu->addSeparator();

    action = fileMenu->addAction(QIcon::fromTheme(u"application-exit"_s), tr("E&xit"), qApp, &QApplication::closeAllWindows);
    action->setShortcuts(QKeySequence::Quit);
    action->setStatusTip(tr("Exit the application"));
}

void MainWindow::createActionsEdit() {
    QMenu* editMenu = menuBar()->addMenu(tr("&Edit"));
    editMenu->setObjectName(u"editMenu"_s);
    QAction* action;
    action = editMenu->addAction(QIcon::fromTheme(u"edit-select-all"_s), tr("Select all"), this, &MainWindow::selectAll);
    action->setShortcut(QKeySequence::SelectAll);

    auto dsaShortcut = new QShortcut{this};                                      // Инициализируем объект
    dsaShortcut->setKey(Qt::Key_Escape);                                         // Устанавливаем код клавиши
    connect(dsaShortcut, &QShortcut::activated, this, &MainWindow::deSelectAll); // цепляем обработчик нажатия клавиши

    editMenu->addSeparator();

    // Не действия самого стека: рисуемой фигуры в нём ещё нет, и пока она
    // рисуется, отменяются её точки, а не правки других фигур.
    undoAct = editMenu->addAction(QIcon::fromTheme(u"edit-undo"_s), {}, this, [this] {
        if(auto* plugin = drawingPlugin()) plugin->undoPoint();
        else undoStack_.undo();
    });
    undoAct->setShortcut(QKeySequence::Undo);
    redoAct = editMenu->addAction(QIcon::fromTheme(u"edit-redo"_s), {}, &undoStack_, &QUndoStack::redo);
    redoAct->setShortcut(QKeySequence::Redo);

    connect(&undoStack_, &QUndoStack::indexChanged, this, &MainWindow::updateUndoActions);
    for(auto& [type, plugin]: App::shapePlugins())
        connect(plugin, &Shapes::Plugin::drawingChanged, this, &MainWindow::updateUndoActions);
    updateUndoActions();
}

Shapes::Plugin* MainWindow::drawingPlugin() const {
    for(auto& [type, plugin]: App::shapePlugins())
        if(plugin->isDrawing()) return plugin;
    return nullptr;
}

void MainWindow::updateUndoActions() {
    const bool drawing = drawingPlugin();
    undoAct->setEnabled(drawing || undoStack_.canUndo());
    undoAct->setText(drawing ? tr("Undo last point") : QString{tr("Undo") + u' ' + undoStack_.undoText()}.trimmed());
    redoAct->setEnabled(!drawing && undoStack_.canRedo());
    redoAct->setText(QString{tr("Redo") + u' ' + undoStack_.redoText()}.trimmed());
}

void MainWindow::createActionsService() {
    serviceMenu = menuBar()->addMenu(tr("&Service"));
    serviceMenu->setObjectName(u"serviceMenu"_s);

    toolpathToolBar = addToolBar(tr("Service"));
    toolpathToolBar->setObjectName(u"tbService"_s);
    toolpathToolBar->setToolTip(tr("Service"));

    toolpathToolBar->addAction(redoAct);
    toolpathToolBar->addAction(undoAct);
    toolpathToolBar->addSeparator();

    QAction* action;
    // Settings
    action = serviceMenu->addAction(QIcon::fromTheme(u"configure-shortcuts"_s), tr("&Settings"), [this] { SettingsDialog(this).exec(); });
    action->setStatusTip(tr("Show the application's settings box"));
    // Script editor
    action = serviceMenu->addAction(QIcon::fromTheme(u"text-x-script"_s), tr("Script &Editor"), [] { ScriptEditor::open(); });
    action->setStatusTip(tr("Edit toolpath scripts, postprocessors, hooks and shapes"));
    // Separator
    // toolpathToolBar->addSeparator();
    serviceMenu->addSeparator();
    // G-Code Properties
    serviceMenu->addAction(action = toolpathToolBar->addAction(QIcon::fromTheme(u"node"_s), tr("&G-Code Properties")));
    connect(action, &QAction::toggled, this, [pf = GCode::PropertiesForm::create(nullptr /*this*/), this](bool checked) {
        if(checked) setDockWidget(pf.get());
        // connect(gCodePlugin, &GCode::Plugin::setDockWidget, this, &MainWindow::setDockWidget);
    });
    // connect(action, &QAction::toggled, this, [=, this](bool checked) {
    // if(checked) setDockWidget(new GCode::PropertiesForm);
    // });
    action->setShortcut(QKeySequence(u"Ctrl+Shift+G"_s));
    action->setCheckable(true);
    toolpathActions.try_emplace(G_CODE_PROPERTIES, action);
    actionGroup.addAction(action);
    // Machining Preview
    serviceMenu->addAction(action = toolpathToolBar->addAction(QIcon::fromTheme(u"stock-preview"_s), tr("&Machining Preview"), [this] { GCode::SimDialog::showFor(this); }));
    action->setStatusTip(tr("Run all toolpaths of the project on the stock and see what is left"));
    action->setShortcut(QKeySequence(u"Ctrl+Shift+M"_s));
    // Tool Base
    serviceMenu->addAction(toolpathToolBar->addAction(QIcon::fromTheme(u"view-form"_s), tr("Tool Base"), [this] { ToolDatabase(this, {}).exec(); }));
    // Separator
    serviceMenu->addAction(toolpathToolBar->addSeparator());
    // Autoplace All Refpoints
    serviceMenu->addAction(toolpathToolBar->addAction(QIcon::fromTheme(u"snap-nodes-cusp"_s), tr("Autoplace All Refpoints"), [this] {
        if(updateRect()) {
            Gi::Pin::resetPos(false);
            App::home().resetPos(false);
            App::zero().resetPos(false);
        }
        ui.grView->zoomFit();
    }));
    // Separator
    serviceMenu->addAction(toolpathToolBar->addSeparator());
    // Snap to grid
    serviceMenu->addAction(action = toolpathToolBar->addAction(QIcon::fromTheme(u"snap-to-grid"_s), tr("Snap to grid"), [](bool checked) { App::settings().setSnap(checked); }));
    action->setCheckable(true);
    action->setChecked(App::settings().snap());
    // Separator
    serviceMenu->addAction(toolpathToolBar->addSeparator());
    serviceMenu->addAction(action = toolpathToolBar->addAction(QIcon::fromTheme(u"ruller-on"_s), tr("Ruller"), ui.grView, &GraphicsView::setRuler));
    action->setCheckable(true);
    // Resize
    if(App::isDebug() && 0) { // (need for debug)
        serviceMenu->addSeparator();
        toolpathToolBar->addSeparator();
        serviceMenu->addAction(toolpathToolBar->addAction(QIcon::fromTheme(u"snap-nodes-cusp"_s), tr("Resize"), [this] {
            setGeometry(QRect{0, 1080, 1024, 720});
        }));
    }
}

void MainWindow::createActionsHelp() {
    helpMenu = menuBar()->addMenu(tr("&Help"));
    helpMenu->setObjectName(u"helpMenu"_s);
    QAction* action;
    // Справка: F1 -- по элементу в фокусе, Shift+F1 -- указатель «?».
    Help::setTitle(tr("GGEasy Help"));
    Help::setStartTopic(u"help:ggeasy/index.md"_s);
    Help::installShortcuts(this);
    // Предмет на сцене -- справка его плагина (файл, УП, фигура).
    Help::addResolver([](QWidget* widget, QPoint pos) -> QString {
        auto* view = qobject_cast<QGraphicsView*>(widget ? widget->parentWidget() : nullptr);
        if(!view || view != &App::grView() || view->viewport() != widget) return {};
        for(auto* item: view->items(view->viewport()->mapFromGlobal(pos))) {
            const int type = item->type();
            if(type >= Gi::Type::ShapeBegin && type < Gi::Type::ShapeEnd)
                if(auto* plugin = App::shapePlugin(type)) return plugin->helpTopic();
            if(type < QGraphicsItem::UserType) continue;
            auto* gi = dynamic_cast<Gi::Item*>(item);
            if(!gi || !gi->file()) continue;
            const uint32_t fileType = gi->file()->type();
            if(auto* plugin = App::filePlugin(fileType)) return plugin->helpTopic();
            if(auto* plugin = App::gCodePlugin(fileType)) return plugin->helpTopic();
        }
        return u"help:ggeasy/view.md"_s;
    });
    // Своя панель: «Что это?» на панели масштаба терялось среди значков вида.
    auto helpToolBar = addToolBar(tr("Help"));
    helpToolBar->setObjectName(u"helpToolBar"_s);
    helpToolBar->setToolTip(tr("Help"));
    helpToolBar->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(helpToolBar, &QToolBar::customContextMenuRequested, this, &MainWindow::customContextMenuForToolBar);
    action = helpMenu->addAction(QIcon::fromTheme(u"help-contents"_s), tr("GGEasy &Help"), this, [this] { Help::show({}, this); });
    action->setShortcut(QKeySequence::HelpContents);
    action->setShortcutContext(Qt::WidgetShortcut); // само F1 -- Help::installShortcuts, по элементу
    action->setStatusTip(tr("Open the help"));
    helpToolBar->addAction(action);
    action = Help::whatsThisAction(this);
    helpMenu->addAction(action);
    helpToolBar->addAction(action);
    helpMenu->addSeparator();
    // About
    action = helpMenu->addAction(tr("&About"), this, &MainWindow::about);
    action->setStatusTip(tr("Show the application's About box"));
    // About Qt
    action = helpMenu->addAction(tr("About &Qt"), qApp, &QApplication::aboutQt);
    action->setStatusTip(tr("Show the Qt library's About box"));
    // Separator
    helpMenu->addSeparator();
    // About Plugins
    action = helpMenu->addAction(tr("About &Plugins…"), this, [this] { DialogAboutPlugins(this).exec(); });
    action->setStatusTip(tr("Show loaded plugins…"));
}

void MainWindow::createActionsZoom() {
    auto vievMenu = menuBar()->addMenu(tr("&Viev"));
    vievMenu->setObjectName(u"vievMenu"_s);

    zoomToolBar = addToolBar(tr("Zoom ToolBar"));
    zoomToolBar->setObjectName(u"zoomToolBar"_s);
    zoomToolBar->setToolTip(tr("Zoom ToolBar"));

    zoomToolBar->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(zoomToolBar, &QToolBar::customContextMenuRequested, this, &MainWindow::customContextMenuForToolBar);

    QAction* action;
    // Fit best
    zoomToolBar->addAction(QIcon::fromTheme(u"zoom-fit-best"_s), tr("Fit best"), ui.grView, &GraphicsView::zoomFit);
    action = vievMenu->addAction(QIcon::fromTheme(u"zoom-fit-best"_s), tr("Fit best"), ui.grView, &GraphicsView::zoomFit);
    // Не QKeySequence::FullScreen: в GNOME это Ctrl+F11, а справка и
    // привычка -- просто F11.
    action->setShortcut(Qt::Key_F11);

    // 100%
    zoomToolBar->addAction(QIcon::fromTheme(u"zoom-original"_s), tr("100%"), ui.grView, &GraphicsView::zoom100);
    action = vievMenu->addAction(QIcon::fromTheme(u"zoom-original"_s), tr("100%"), ui.grView, &GraphicsView::zoom100);
    action->setShortcut(tr("Ctrl+0"));
    vievMenu->addAction(action);

    // Zoom in
    zoomToolBar->addAction(QIcon::fromTheme(u"zoom-in"_s), tr("Zoom in"), ui.grView, &GraphicsView::zoomIn);
    action = vievMenu->addAction(QIcon::fromTheme(u"zoom-in"_s), tr("Zoom in"), ui.grView, &GraphicsView::zoomIn);
    action->setShortcut(QKeySequence::ZoomIn);
    vievMenu->addAction(action);

    // Zoom out
    zoomToolBar->addAction(QIcon::fromTheme(u"zoom-out"_s), tr("Zoom out"), ui.grView, &GraphicsView::zoomOut);
    action = vievMenu->addAction(QIcon::fromTheme(u"zoom-out"_s), tr("Zoom out"), ui.grView, &GraphicsView::zoomOut);
    action->setShortcut(QKeySequence::ZoomOut);
    vievMenu->addAction(action);

    // Separator
    zoomToolBar->addSeparator();
    vievMenu->addSeparator();

    // Zoom to selected
    zoomToolBar->addAction(QIcon::fromTheme(u"zoom-to-selected"_s), tr("Zoom to selected"), ui.grView, &GraphicsView::zoomToSelected);
    action = vievMenu->addAction(QIcon::fromTheme(u"zoom-to-selected"_s), tr("Zoom to selected"), ui.grView, &GraphicsView::zoomToSelected);
    action->setShortcut(QKeySequence(u"F12"_s));
    vievMenu->addAction(action);
}

void MainWindow::createActionsToolPath() {
    if(!App::gCodePlugins().size())
        return;

    // Wire up default JS script paths now, at plugin-load time, rather than
    // waiting for the user to open Settings (GCode::Tab::readSettings is the
    // only other caller) — otherwise a plugin whose toolpath is JS-only
    // (e.g. Threading) silently produces nothing until Settings is opened once.
    GCode::File::ensureDefaultScripts();

    QMenu* menu = menuBar()->addMenu(tr("&Paths"));
    menu->setObjectName(u"pathsMenu"_s);

    toolpathToolBar = addToolBar(tr("Toolpath"));
    toolpathToolBar->setObjectName(u"toolpathToolBar"_s);
    toolpathToolBar->setToolTip(tr("Toolpath"));

    addDockWidget(Qt::RightDockWidgetArea, dockWidget_);

    for(auto& [type, gCodePlugin]: App::gCodePlugins()) {
        auto action = gCodePlugin->addAction(menu, toolpathToolBar);
        action->setCheckable(true);
        Help::setTopic(action, gCodePlugin->helpTopic());
        actionGroup.addAction(action);
        toolpathActions.try_emplace(type, action);
        connect(gCodePlugin, &GCode::Plugin::setDockWidget, this, &MainWindow::setDockWidget);
    }
}

void MainWindow::createActionsShape() {
    if(App::shapePlugins().empty())
        return;

    QToolBar* toolBar = addToolBar(tr("Graphics Items"));
    toolBar->setObjectName(u"GraphicsItemsToolBar"_s);
    toolBar->setToolTip(tr("Graphics Items"));

    toolBar->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(toolBar, &QToolBar::customContextMenuRequested, this, &MainWindow::customContextMenuForToolBar);

    // for (auto& [type, gCodePlugin] : App::gCodePlugins()) {
    // auto action = gCodePlugin->addAction(menu, toolpathToolBar);
    // action->setCheckable(true);
    // actionGroup.addAction(action);
    // toolpathActions.emplace(type, action);
    // connect(gCodePlugin, &GCode::Plugin::setDockWidget, this, &MainWindow::setDockWidget);
    // }

    for(auto& [type, shPlugin]: App::shapePlugins()) {
        auto action = toolBar->addAction(shPlugin->icon(), shPlugin->name());
        action->setCheckable(true);
        Help::setTopic(action, shPlugin->helpTopic());
        // Заголовок док-панели берётся из windowTitle редактора, а редактор
        // создаётся раньше, чем плагину подложат description.json -- ставим здесь.
        if(auto* editor = shPlugin->editor()) editor->setWindowTitle(shPlugin->name());
        actionGroup.addAction(action);
        connect(shPlugin, &Shapes::Plugin::actionUncheck, action, &QAction::setChecked);
        // Двойной клик по фигуре: показать редактор и подсветить его кнопку в
        // тулбаре (exclusive-группа сама снимет выделение с прежнего типа).
        // Свойство -- одноразовый флаг для toggled ниже: highlight существующей
        // фигуры не должен включать режим вставки НОВОЙ (коннект мыши на
        // addPoint) -- иначе двойной клик по фигуре тут же начинал бы лепить
        // вторую поверх неё. setChecked() эмитит toggled() синхронно, так что
        // к setProperty(false) после него флаг уже прочитан (если вообще
        // менялся: если кнопка и так была активна, toggled не сработает --
        // тогда очистка ниже подчищает свойство, чтобы не осталось «залипшим»
        // до следующего настоящего клика).
        connect(shPlugin, &Shapes::Plugin::showEditor, this, [this, action](QWidget* editor) {
            setDockWidget(editor);
            action->setProperty("ggSkipInsert", true);
            action->setChecked(true);
            action->setProperty("ggSkipInsert", QVariant{});
        });
        // Рисуемое липнет к тому, что было выделено: сам щелчок выделение снимает.
        // Дорисованная фигура -- тоже опора для следующей.
        connect(shPlugin, &Shapes::Plugin::drawingChanged, this, [shPlugin = shPlugin, this] {
            if(ui.grView->isSnapping() && !shPlugin->isDrawing())
                QTimer::singleShot(0, this, [this] { ui.grView->addSnap(ui.grView->selectedItems<Gi::Item>()); });
        });
        auto startInsert = [shPlugin = shPlugin, this] {
            ui.grView->snapTo(ui.grView->selectedItems<Gi::Item>());
            connect(ui.grView, &GraphicsView::mouseClickL, shPlugin, &Shapes::Plugin::addPoint, Qt::UniqueConnection);
            connect(ui.grView, &GraphicsView::mouseClickR, shPlugin, &Shapes::Plugin::finalizeShape, Qt::UniqueConnection);
            connect(ui.grView, &GraphicsView::mouseMove, shPlugin, &Shapes::Plugin::updPoint, Qt::UniqueConnection);
        };
        // Подсвеченную двойным щелчком кнопку нажатие уже не переключает: в
        // exclusive-группе toggled не придёт, а triggered придёт.
        connect(action, &QAction::triggered, this, startInsert);
        connect(action, &QAction::toggled, [shPlugin = shPlugin, this, action, startInsert](bool checked) {
            if(checked) {
                if(!action->property("ggSkipInsert").toBool()) startInsert();
                setDockWidget(shPlugin->editor());
            } else {
                shPlugin->finalizeShape();
                ui.grView->stopSnap();
                disconnect(ui.grView, &GraphicsView::mouseClickL, shPlugin, &Shapes::Plugin::addPoint);
                disconnect(ui.grView, &GraphicsView::mouseClickR, shPlugin, &Shapes::Plugin::finalizeShape);
                disconnect(ui.grView, &GraphicsView::mouseMove, shPlugin, &Shapes::Plugin::updPoint);
            }
        });
    }

    // Опору меняют и посреди рисования -- в дереве файлов или «Выделить всё».
    connect(ui.grView->scene(), &QGraphicsScene::selectionChanged, this, [this] {
        if(!ui.grView->isSnapping() || ui.grView->inMouseEvent()) return;
        if(r::any_of(App::shapePlugins() | v::values, [](auto* plugin) { return plugin->isDrawing(); })) return;
        if(const auto items = ui.grView->selectedItems<Gi::Item>(); !items.empty()) ui.grView->snapTo(items);
    });
    connect(&undoStack_, &QUndoStack::indexChanged, ui.grView, &GraphicsView::refreshSnap);

    toolBar->addSeparator();

    // Операции над выделенным: причина отказа -- в строке состояния.
    auto addOperation = [toolBar, this](const QString& icon, const QString& text, auto&& operation) {
        auto* action = toolBar->addAction(QIcon::fromTheme(icon), text, this, [this, text, operation] {
            if(const QString reason = operation(text); !reason.isEmpty()) statusBar()->showMessage(reason, 5000);
        });
        Help::setTopic(action, u"help:shape/operations.md"_s);
        return action;
    };
    using enum Geo::BooleanOp_::ClipType;
    addOperation(u"path-union"_s, tr("Union"), [](const QString& text) { return Shapes::combine(Union, text); });
    addOperation(u"path-difference"_s, tr("Difference"), [](const QString& text) { return Shapes::combine(Difference, text); });
    addOperation(u"path-exclusion"_s, tr("Exclusion"), [](const QString& text) { return Shapes::combine(Xor, text); });
    addOperation(u"path-intersection"_s, tr("Intersection"), [](const QString& text) { return Shapes::combine(Intersection, text); });

    toolBar->addSeparator();

    addOperation(u"object-group"_s, tr("Group"), [](const QString&) { return Shapes::groupSelected(); })->setShortcut(QKeySequence{u"Ctrl+G"_s});
    addOperation(u"object-ungroup"_s, tr("Ungroup"), [](const QString&) { return Shapes::ungroupSelected(); })->setShortcut(QKeySequence{u"Ctrl+U"_s});

    // Рамку отпустили -- задетые частью группы выделяются целиком.
    connect(ui.grView, &GraphicsView::rubberBandChanged, this, [](QRect rect) {
        if(rect.isNull()) Shapes::AbstractShape::completeGroups();
    });
    connect(ui.grView, &GraphicsView::scaleChanged, this, &Shapes::AbstractShape::updateGrabMargins);
}

void MainWindow::customContextMenuForToolBar(const QPoint& pos) {
    auto toolBar = qobject_cast<QToolBar*>(sender());
    if(!toolBar)
        return;
    QMenu menu;
    for(auto actFromTb: toolBar->actions()) {
        if(actFromTb->isSeparator()) {
            menu.addSeparator();
            continue;
        }
        auto action = menu.addAction(actFromTb->icon(), actFromTb->text(), [actFromTb](bool checked) { actFromTb->setVisible(checked); });
        action->setCheckable(true);
        action->setChecked(actFromTb->isVisible());
    }
    menu.exec(toolBar->mapToGlobal(pos));
}

void MainWindow::saveGCodeFile(int32_t id) {
    if(project_->pinsPlacedMessage())
        return;
    auto* file = project_->file<GCode::File>(id);
    if(!GCode::Dialog::resolveStale(*file, this)) return;
    QString name(getSaveName(this, tr("Save GCode file"),
        GCode::File::getLastDir().append(file->shortName()),
        tr("GCode (*.%1)").arg(App::gcSettings().fileExtension()),
        App::gcSettings().fileExtension(), true));

    if(name.isEmpty())
        return;

    if(!file->save(name, true))
        QMessageBox::warning(this, tr("Warning"), tr("Cannot write file %1:\n%2.")
                .arg(QDir::toNativeSeparators(name), file->saveError()));
}

void MainWindow::saveGCodeFiles() { }

namespace {
// Суффикс стороны в имени УП; у файла без стороны (NullSide) -- пусто.
QString sideSuffix(Side side) {
    switch(side) {
    case Top   : return u"_TS"_s;
    case Bottom: return u"_BS"_s;
    default    : return {};
    }
}
} // namespace

void MainWindow::saveSelectedGCodeFiles() {

    if(project_->pinsPlacedMessage())
        return;

    // Выделенные в дереве УП, а если их нет -- все видимые на поле.
    std::vector<GCode::File*> gcFiles;
    for(const QModelIndex& index: ui.treeView->selectionModel()->selectedRows()) {
        const auto* node = static_cast<FileTree::Node*>(index.internalPointer());
        if(node->type_ != FileTree::File) continue; // id фигур нумеруются отдельно
        if(auto* file = dynamic_cast<GCode::File*>(project_->file(node->id())))
            gcFiles.push_back(file);
    }
    if(gcFiles.empty())
        gcFiles = project_->files<GCode::File>()
            | v::filter([](GCode::File* file) { return file->itemGroup()->isVisible(); })
            | r::to<std::vector>();

    using Key = std::pair<size_t, Side>;
    using GcFiles = QList<GCode::File*>;

    std::map<Key, GcFiles> gcFilesMap;
    // Правленные руками -- каждая своим файлом: где у них кончается шапка и
    // начинается концовка, уже не узнать.
    std::vector<GcFiles> groups;
    for(GCode::File* file: gcFiles)
        if(file->isTextEdited()) groups.push_back({file});
        else gcFilesMap[{file->tool().hash2(), file->side()}].append(file);
    groups.append_range(gcFilesMap | v::values);

    for(const auto& files: groups) {
        if(files.size() < 2) {
            for(GCode::File* file: files) {
                if(!GCode::Dialog::resolveStale(*file, this)) return;
                QString name(GCode::File::getLastDir().append(file->shortName()));
                if(!name.endsWith(App::gcSettings().fileExtension()))
                    name += sideSuffix(file->side());

                name = getSaveName(nullptr,
                    QObject::tr("Save GCode file"),
                    name,
                    QObject::tr("GCode (*.%1)").arg(App::gcSettings().fileExtension()),
                    App::gcSettings().fileExtension(), true);

                if(name.isEmpty())
                    return;
                if(!file->save(name, true)) {
                    QMessageBox::warning(this, tr("Warning"), tr("Cannot write file %1:\n%2.")
                            .arg(QDir::toNativeSeparators(name), file->saveError()));
                    return;
                }
                file->itemGroup()->setVisible(false); // сохранённое прячем: на экране остаётся несохранённое
            }
        } else {
            QString name(GCode::File::getLastDir().append(files.first()->tool().nameEnc()));
            if(!name.endsWith(App::gcSettings().fileExtension()))
                name += sideSuffix(files.first()->side());

            name = getSaveName(nullptr,
                QObject::tr("Save GCode file"),
                name,
                QObject::tr("GCode (*.%1)").arg(App::gcSettings().fileExtension()),
                App::gcSettings().fileExtension(), true);

            if(name.isEmpty())
                return;
            std::vector<QString> sl;
            QString error;

            sl.emplace_back(GCode::File::comment(tr("\tContains files:")));
            for(auto file: files)
                sl.push_back(GCode::File::comment(u"\t"_s + file->shortName()));
            // Шапка -- только у первого файла, концовка -- только у последнего:
            // один станочный файл, а не склейка нескольких.
            for(auto file: files) {
                unsigned sections = GCode::File::Body;
                if(file == files.front()) sections |= GCode::File::Header;
                if(file == files.back()) sections |= GCode::File::Footer;
                file->regenerate(sections);
                sl.append_range(file->gCodeText());
                if(error.isEmpty())
                    if(error = file->generationError(); !error.isEmpty())
                        error.prepend(file->shortName() + u'\n');
                file->regenerate(); // вернуть файлу его полный текст для предпросмотра и одиночного сохранения
            }
            if(!error.isEmpty()) { // как и File::save: с ошибкой в скрипте или посте не пишем
                QMessageBox::warning(this, tr("Warning"), tr("Cannot write file %1:\n%2.")
                        .arg(QDir::toNativeSeparators(name), error));
                return;
            }
            QSaveFile out_file{name};
            bool ok = out_file.open(QIODevice::WriteOnly | QIODevice::Text);
            if(ok) {
                QTextStream out{&out_file};
                out.setEncoding(QStringConverter::Utf8);
                out << GCode::File::renderText(sl);
                out.flush();
                ok = out.status() == QTextStream::Ok && out_file.commit();
            }
            if(!ok) {
                QMessageBox::warning(this, tr("Warning"), tr("Cannot write file %1:\n%2.")
                        .arg(QDir::toNativeSeparators(name), out_file.errorString()));
                return;
            }
            for(auto file: files)
                file->itemGroup()->setVisible(false);
        }
    }

    if(gcFilesMap.empty())
        QMessageBox::information(nullptr, {}, QObject::tr("No selected toolpath files."));
}

QString MainWindow::strippedName(const QString& fullFileName) {
    return QFileInfo(fullFileName).fileName();
}

void MainWindow::newFile() {
    if(closeProject())
        setCurrentFile(QString());
}

void MainWindow::documentWasModified() { setWindowModified(project_->isModified()); }

bool MainWindow::maybeSave() {
    if(!project_->isModified() && project_->size())
        return QMessageBox::warning(this, tr("Warning"), tr("Do you want to close this project?"), QMessageBox::Ok | QMessageBox::Cancel) == QMessageBox::Ok;
    else if(!project_->size())
        return true;

    const QMessageBox::StandardButton ret
        = QMessageBox::warning(this, tr("Warning"), tr("The document has been modified.\n"
                                                       "Do you want to save your changes?"),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    switch(ret) {
    case QMessageBox::Save  : return save();
    case QMessageBox::Cancel: return false;
    default                 : break;
    }
    return true;
}

void MainWindow::editGcFile(int32_t id) {
    auto* file = dynamic_cast<GCode::File*>(App::project().file(id));
    if(!file) return;
    auto* plugin = App::gCodePlugin(file->type());
    if(!plugin) return;
    // Отметить действие на панели: его toggled и покажет форму в доке. Если оно
    // уже отмечено, сигнал не придёт -- форму покажет сам plugin->editFile.
    if(auto it = toolpathActions.find(file->type()); it != toolpathActions.end())
        it->second->setChecked(true);
    plugin->editFile(file);
}

#if __has_include("xrstyle.h") && 0
    #include "xrstyle.h"
#endif

bool MainWindow::saveFile(const QString& fileName) {
    bool ok;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    if(ok = project_->save(fileName); ok) {
        setCurrentFile(fileName);
        statusBar()->showMessage(tr("File saved"), 2000);
    } else {
        QMessageBox::warning(this,
            tr("Warning"),
            tr("Cannot write file %1:\n%2.")
                .arg(QDir::toNativeSeparators(fileName))
                .arg(project_->lastError()));
    }
    QApplication::restoreOverrideCursor();

    return ok;
}

void MainWindow::setCurrentFile(const QString& fileName) {
    suggestedName_.clear();
    project_->setName(fileName);
    // Явный заголовок Qt предпочитает windowFilePath, поэтому имя проекта
    // ставим сами -- иначе так и стояло бы «Untitled».
    setWindowTitle(strippedName(project_->name()) + u"[*]"_s);
    project_->setModified(false);
    setWindowModified(false);
    if(!project_->isUntitled())
        recentProjects.prependToRecentFiles(project_->name());
    closeAllAct_->setText(tr(R"(&Close project "%1")").arg(strippedName(project_->name())));
    setWindowFilePath(project_->name());
}

void MainWindow::closeEvent(QCloseEvent* event) {

    saveSettings();
    if(!ScriptEditor::canClose()) return event->ignore();

    if(App::isDebug() || maybeSave()) {
        abandonLoading();
        resetToolPathsActions(); // форму плагина -- из дока; сам док уйдёт вместе с окном
        App::fileModel().closeProject();
        event->accept();
    } else {
        event->ignore();
    }
}

void MainWindow::showEvent(QShowEvent* event) {
    // toolpathActionList[G_CODE_PROPERTIES]->trigger();//////////////////////////////////////////////////////
    ///
    ui.treeView->reset();
    ui.treeView->updateTree();
    QMainWindow::showEvent(event);
}

void MainWindow::changeEvent(QEvent* event) {
    // В случае получения события изменения языка приложения
    if(event->type() == QEvent::LanguageChange)
        ui.retranslateUi(this); // переведём окно заново
    QMainWindow::changeEvent(event);
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    // Проект открывается: его читает рабочий поток, а цикл событий крутится,
    // чтобы окно жило. Ввод при этом пропускаем только в окно загрузки (там
    // отмена): проект наполовину пуст, и любое действие над ним -- мимо.
    if(openingProject_) {
        switch(event->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
        case QEvent::MouseButtonDblClick:
        case QEvent::Wheel:
        case QEvent::KeyPress:
        case QEvent::KeyRelease:
        case QEvent::Shortcut:
        case QEvent::ShortcutOverride:
        case QEvent::ContextMenu:
        case QEvent::DragEnter:
        case QEvent::DragMove:
        case QEvent::Drop:
        case QEvent::Close: {
            auto* widget = qobject_cast<QWidget*>(watched);
            if(watched->isWindowType()) break; // до виджета событие дойдёт отдельно
            if(widget && loadProgress_ && (widget == loadProgress_ || loadProgress_->isAncestorOf(widget))
                && event->type() != QEvent::Close)
                break;
            event->ignore();
            return true;
        }
        default: break;
        }
    }
    if(watched == dockWidget_ && event->type() == QEvent::Close)
        resetToolPathsActions();
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::Ui::setupUi(QMainWindow* MainWindow) {
    if(MainWindow->objectName().isEmpty())
        MainWindow->setObjectName(u"MainWindow"_s);
    MainWindow->resize(1600, 1000);
    MainWindow->setWindowTitle(u"[*] GGEasy"_s);
    MainWindow->setDockOptions(QMainWindow::AllowTabbedDocks);

    grView = new GraphicsView{MainWindow};
    grView->setObjectName(u"grView"_s);
    grView->setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    grView->setResizeAnchor(QGraphicsView::AnchorUnderMouse);

    // horizontalLayout->addWidget(grView);

    MainWindow->setCentralWidget(grView);
    menubar = new QMenuBar{MainWindow};
    menubar->setObjectName(u"menubar"_s);
    menubar->setGeometry(QRect(0, 0, 1600, 26));
    MainWindow->setMenuBar(menubar);
    statusbar = new QStatusBar{MainWindow};
    statusbar->setObjectName(u"statusbar"_s);
    MainWindow->setStatusBar(statusbar);

    loggingDockWidget = new QDockWidget{MainWindow};
    loggingDockWidget->setObjectName(u"loggingDockWidget"_s);
    loggingDockWidget->setWindowTitle(tr("Logging"));
    loggingDockWidget->setMinimumSize(QSize(100, 119));
    loggingDockWidget->setFeatures(QDockWidget::DockWidgetFloatable
        | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable);
    loggingDockWidget->setAllowedAreas(Qt::AllDockWidgetAreas);

    loggingTextBrowser = new QTextBrowser{loggingDockWidget}; // NOTE loggingTextBrowser
    loggingTextBrowser->setObjectName(u"loggingTextBrowser"_s);
    loggingTextBrowser->setReadOnly(true);
    loggingTextBrowser->setWordWrapMode(QTextOption::NoWrap);
    loggingTextBrowser->setCurrentFont(QFont{u"Monospace"_s});
    loggingDockWidget->setWidget(loggingTextBrowser);
    loggingDockWidget->setContentsMargins(3, 3, 3, 3);
    MainWindow->addDockWidget(Qt::RightDockWidgetArea, loggingDockWidget);

    treeDockWidget = new QDockWidget{MainWindow};
    treeDockWidget->setObjectName(u"treeDockWidget"_s);
    treeDockWidget->setMinimumSize(QSize(100, 119));
    treeDockWidget->setFeatures(QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetMovable);
    treeDockWidget->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);

    treeView = new FileTree::View{treeDockWidget};
    treeView->setObjectName(u"treeView"_s);
    treeView->setSelectionMode(QAbstractItemView::ExtendedSelection);

    // verticalLayout->addWidget(treeView);

    treeDockWidget->setWidget(treeView);
    MainWindow->addDockWidget(Qt::LeftDockWidgetArea, treeDockWidget);
    MainWindow->addDockWidget(Qt::LeftDockWidgetArea, loggingDockWidget);

    retranslateUi(MainWindow);

    QMetaObject::connectSlotsByName(MainWindow);
}

void MainWindow::Ui::retranslateUi(QMainWindow* MainWindow) {
    treeDockWidget->setWindowTitle(QCoreApplication::translate("MainWindow", "Files", nullptr));
    loggingDockWidget->setWindowTitle(QCoreApplication::translate("MainWindow", "Logging", nullptr));
    (void)MainWindow;
}

#include "moc_mainwindow.cpp"
