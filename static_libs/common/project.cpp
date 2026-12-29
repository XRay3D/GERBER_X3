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
#include <project.h>

#include "abstract_file.h"
#include "abstract_fileplugin.h"
#include "ft_model.h"
#include "gc_file.h"
#include "gc_plugin.h"
#include "gi.h"
#include "graphicsview.h"
#include "reloadrequestdialog.h"
#include "shapepluginin.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileDialog>
#include <QIcon>
#include <QLabel>
#include <QMessageBox>
#include <QSaveFile>
#include <QTimer>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>
#if __has_include(<malloc.h>)
#include <malloc.h>
#endif

const int isadfsdfg = qRegisterMetaType<AbstractFile*>("AbstractFile*");

Project::Project(QObject* parent)
    : QObject{parent}
    , watcher(this) {
    connect(&watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString& path) { changedOnDisk(path); });

    connect(this, &Project::addFileDbg, this, qOverload<GCode::File*>(&Project::addFile), Qt::QueuedConnection);

    App::setProject(this);
}

// Точная геометрия большой платы -- миллионы мелких блоков в куче: вернуть их
// стоит секунд. Графику файла убирает поток GUI, остальное -- этот поток.
class Project::Reaper {
    std::mutex mutex_;
    std::condition_variable_any wake_;
    std::vector<std::shared_ptr<AbstractFile>> queue_;
    std::jthread thread_{[this](std::stop_token stop) { run(stop); }}; // последним: остальное уже готово

    void run(std::stop_token stop) {
        for(;;) {
            decltype(queue_) batch;
            {
                std::unique_lock lock{mutex_};
                wake_.wait(lock, stop, [this] { return !queue_.empty(); });
                if(queue_.empty()) return; // просят остановиться, а работы нет
                batch.swap(queue_);
            }
            batch.clear();
#if defined(__GLIBC__)
            // glibc освобождённое держит у себя: после закрытия большого
            // проекта программа так и занимала бы гигабайты.
            const bool idle = [this] { return std::lock_guard{mutex_}, queue_.empty(); }();
            if(idle) malloc_trim(0);
#endif
        }
    }

public:
    void take(std::shared_ptr<AbstractFile>&& file) {
        {
            std::lock_guard _{mutex_};
            queue_.emplace_back(std::move(file));
        }
        wake_.notify_one();
    }
};

Project::~Project() {
    // Поток доработает очередь: код разрушаемых файлов живёт в плагинах, и
    // выгрузить их раньше нельзя.
    reaper_.reset();
    App::setProject(nullptr);
}

void Project::changedOnDisk(const QString& path, int attempts) {
    if(contains(path) < 0) return; // файл уже закрыли
    if(!QFileInfo::exists(path)) {
        if(attempts) QTimer::singleShot(250, this, [=, this] { changedOnDisk(path, attempts - 1); });
        return;
    }
    // Сохранение через временный файл и переименование подменяет сам файл, и
    // за новым watcher уже не следит -- вернуть слежение надо ДО отсечки ниже.
    if(!watcher.files().contains(path)) watcher.addPath(path);
    if(!reloadPaths.emplace(path).second) return;
    // Не модальный вопрос на каждый файл, а строка в общем окне:
    // пересборка платы в САПР переписывает все слои разом.
    reloadDialog()->addRequest(path);
}

ReloadRequestDialog* Project::reloadDialog() {
    if(!reloadDialog_) {
        // Родитель -- главное окно, чтобы диалог не терялся за ним и уходил
        // вместе с приложением. Берём его через вид: MainWindow объявлен в
        // ggeasy, куда common не смотрит, а GraphicsView -- обычный QWidget,
        // и его window() и есть главное окно.
        auto* view = App::grViewPtr();
        reloadDialog_ = new ReloadRequestDialog{view ? view->window() : nullptr};
        connect(reloadDialog_, &ReloadRequestDialog::reloadRequested, this, [this](const QString& path) {
            const int id = contains(path);
            if(id < 0) { // файл успели закрыть, пока висел вопрос
                reloadPaths.erase(path);
                return;
            }
            // reloadPaths чистит Project::reload, когда разобранный файл придёт
            // обратно: до тех пор повторные срабатывания watcher'а по этому
            // пути гасятся, иначе САПР, дописывающий файл кусками, наплодил бы
            // строк.
            const auto type = files_[id]->type();
            if(auto* plugin = App::filePlugin(type)) plugin->beginTask(path); // до постановки в очередь
            emit reloadFile(path, static_cast<int>(type));
        });
        connect(reloadDialog_, &ReloadRequestDialog::skipRequested, this, [this](const QString& path) {
            // Забыли про этот файл -- о следующем его изменении спросим снова.
            reloadPaths.erase(path);
        });
    }
    return reloadDialog_;
}

Project::Header Project::header() const {
    Header h{
        .pinsPlaced = isPinsPlaced_,
        .tailing = tailing,
        .home = home_,
        .zero = zero_,
        .workRect = worckRect_,
        .safeZ = safeZ_,
        .boardThickness = boardThickness_,
        .copperThickness = copperThickness_,
        .clearence = clearence_,
        .plunge = plunge_,
        .glue = glue_,
        .viewRect = App::grView().getViewRect(),
    };
    std::ranges::copy(pins_, h.pins);
    std::ranges::copy(pinsUsed_, h.pinsUsed);
    return h;
}

void Project::applyHeader(const Header& h) {
    isPinsPlaced_ = h.pinsPlaced;
    tailing = h.tailing;
    home_ = h.home;
    zero_ = h.zero;
    worckRect_ = h.workRect;
    safeZ_ = h.safeZ;
    boardThickness_ = h.boardThickness;
    copperThickness_ = h.copperThickness;
    clearence_ = h.clearence;
    plunge_ = h.plunge;
    glue_ = h.glue;
    std::ranges::copy(h.pins, pins_);
    std::ranges::copy(h.pinsUsed, pinsUsed_);
}

bool Project::save(const QString& fileName) {
    lastError_.clear();
    // QSaveFile: при сбое записи прежний файл проекта остаётся целым.
    QSaveFile file{fileName};
    if(!file.open(QFile::WriteOnly)) {
        lastError_ = file.errorString();
        qWarning() << lastError_;
        return false;
    }
    try {
        // Шапка — рефлексией по срезу полей проекта (см. Header в project.h).
        Serial::Writer sb;
        sb.start_object();
        sb.append_raw("\"ggeasy\":");
        Serial::write(sb, header());

        sb.append_raw(",\"files\":[");
        bool first = true;
        for(const auto& [id, filePtr]: files_) {
            const uint32_t type = filePtr->type();
            if(type == G_CODE || !type) continue; // база УП без операции не пишется (как раньше)
            std::string_view typeName;
            if(App::gCodePlugins().contains(type))
                typeName = App::gCodePlugin(type)->typeName();
            else if(App::filePlugins().contains(type))
                typeName = App::filePlugin(type)->typeName();
            if(typeName.empty()) {
                qWarning() << "file id" << id << "type" << type << "без typeName — пропущен";
                continue;
            }
            if(!first) sb.append_comma();
            first = false;
            sb.start_object();
            sb.append_raw("\"type\":");
            sb.escape_and_append_with_quotes(typeName);
            filePtr->serialize(sb); // поля конкретного класса, flatten
            sb.end_object();
        }

        sb.append_raw("],\"shapes\":[");
        first = true;
        for(const auto& [id, shape]: shapes_) {
            if(!shape) continue;
            std::string_view typeName;
            if(auto* plugin = App::shapePlugin(int(shape->type())); plugin)
                typeName = plugin->typeName();
            if(typeName.empty()) {
                qWarning() << "shape id" << id << "type" << shape->type() << "без typeName — пропущен";
                continue;
            }
            if(!first) sb.append_comma();
            first = false;
            sb.start_object();
            sb.append_raw("\"type\":");
            sb.escape_and_append_with_quotes(typeName);
            shape->serialize(sb);
            sb.end_object();
        }
        sb.append_raw("]");
        sb.end_object();

        std::string_view view;
        if(auto err = sb.view().get(view); err) {
            lastError_ = QString::fromUtf8(simdjson::error_message(err));
            qCritical() << lastError_;
            return false;
        }
        if(file.write(view.data(), qint64(view.size())) != qint64(view.size()) || !file.commit()) {
            lastError_ = file.errorString();
            qWarning() << lastError_;
            return false;
        }
        isModified_ = false;
        emit changed();
        return true;
    } catch(const std::exception& ex) {
        lastError_ = QString::fromUtf8(ex.what());
    } catch(...) {
        lastError_ = u"Project::save failed"_s;
    }
    qWarning() << lastError_;
    return false;
}

bool Project::open(const QString& fileName, bool background) {
    lastError_.clear();
    skipped_.clear();
    openCanceled_ = false;
    openStop_ = {};
    QFile file{fileName};
    if(!file.open(QFile::ReadOnly)) {
        lastError_ = file.errorString();
        qWarning() << fileName << lastError_;
        return false;
    }
    const QByteArray raw = file.readAll();

    // Открытие идёт в две половины. Первая -- чтение: разбор JSON и
    // восстановление точной геометрии файлов; на большой плате это десятки
    // секунд, и к GUI оно не привязано, поэтому может идти в рабочем потоке.
    // Вторая -- графика, сцена, дерево проекта: только поток GUI.
    struct ReadFile {
        std::shared_ptr<AbstractFile> file;
        bool isFilePlugin{};
        int index{}; // номер элемента в "files" -- он же строка в окне хода
    };
    struct ReadShape {
        Shapes::Plugin* plugin{};
        std::string typeName;
        std::string json;
    };
    struct Read {
        bool ok{};
        bool canceled{};
        QString error;
        QStringList skipped;
        std::optional<Header> header;
        std::vector<ReadFile> files;
        std::vector<ReadShape> shapes;
    } read;

    const std::stop_token stop = openStop_.get_token();
    auto readAll = [&]() noexcept {
        auto skip = [&](std::string_view type, const QString& reason) {
            read.skipped << (type.empty() ? reason : QString::fromUtf8(type) + u": "_s + reason);
            qWarning() << "Project::open: skipped" << read.skipped.back();
        };
        // Сам элемент прочитан, но внутри него что-то потеряно. Перечень длинным не
        // делаем -- он идёт в окно, а полный есть в журнале.
        auto skipParts = [&](std::string_view type, const QStringList& issues) {
            static constexpr qsizetype maxShown = 5;
            for(const QString& issue: issues.first(std::min(issues.size(), maxShown)))
                read.skipped << QString::fromUtf8(type) + u": "_s + issue;
            if(const auto rest = issues.size() - maxShown; rest > 0)
                read.skipped << QString::fromUtf8(type) + u": "_s + tr("and %1 more").arg(rest);
        };
        // Тип и текст элемента массива; nullopt -- элемент пропущен.
        struct Element {
            std::string_view slice; // сырой текст элемента — им же кормится плагин
            std::string typeName;
            QString name;
        };
        auto element = [&](auto&& elem) -> std::optional<Element> {
            simdjson::ondemand::value v;
            if(elem.get(v)) return skip({}, tr("damaged element")), std::nullopt;
            Element el;
            if(simdjson::to_json_string(v).get(el.slice)) return skip({}, tr("damaged element")), std::nullopt;
            Serial::Parsed peek{el.slice};
            simdjson::ondemand::object obj;
            if(peek.error || peek.doc.get_object().get(obj)) return skip({}, tr("damaged element")), std::nullopt;
            std::string_view typeName;
            if(obj["type"].get_string().get(typeName)) return skip({}, tr("element without a type")), std::nullopt;
            el.typeName = typeName; // копия: буфер peek живёт только здесь
            if(std::string_view name; !obj["name"].get_string().get(name))
                el.name = QString::fromUtf8(name.data(), qsizetype(name.size()));
            return el;
        };
        try {
            Serial::Parsed parsed{
                std::string_view{raw.constData(), size_t(raw.size())}
            };
            simdjson::ondemand::object root;
            if(parsed.error || parsed.doc.get_object().get(root)) {
                read.error = tr("The file is not a JSON project\n"
                                "(the old binary format is not supported)\n"
                                "or is corrupted.");
                return;
            }

            {
                simdjson::ondemand::object headerObj;
                if(!root["ggeasy"].get_object().get(headerObj)) {
                    Header h;
                    const Serial::IssueScope scope;
                    Serial::readFields(headerObj, h);
                    skipParts("ggeasy", scope.issues());
                    read.header = h;
                }
            }

            {
                simdjson::ondemand::array arr;
                if(!root["files"].get_array().get(arr)) {
                    std::vector<Element> elements;
                    for(auto elem: arr)
                        if(auto el = element(elem)) elements.push_back(*el);
                    if(background) {
                        QStringList names;
                        for(const Element& el: elements) names << el.name;
                        emit openListed(names);
                    }
                    for(int index{}; const Element& el: elements) {
                        if(stop.stop_requested()) return void(read.canceled = true);
                        const uint32_t type = md5::hash32(el.typeName);
                        AbstractFile* loaded{};
                        bool isFilePlugin{};
                        const Serial::IssueScope scope;
                        if(App::gCodePlugins().contains(type))
                            loaded = App::gCodePlugin(type)->loadFile(el.slice);
                        else if(App::filePlugins().contains(type))
                            loaded = App::filePlugin(type)->loadFile(el.slice), isFilePlugin = true;
                        else // неизвестный тип: элемент просто пропускается
                            skip(el.typeName, tr("no plugin for this type"));
                        if(loaded) {
                            skipParts(el.typeName, scope.issues());
                            read.files.emplace_back(std::shared_ptr<AbstractFile>{loaded}, isFilePlugin, index);
                        } else if(App::gCodePlugins().contains(type) || App::filePlugins().contains(type))
                            skip(el.typeName, tr("could not be read"));
                        // Пропущенный тоже отмечается: строка в окне хода у него есть.
                        if(background) emit openFileRead(index);
                        if(background && !loaded) emit openFilePlaced(index);
                        ++index;
                    }
                }
            }

            {
                simdjson::ondemand::array arr;
                if(!root["shapes"].get_array().get(arr))
                    for(auto elem: arr) {
                        auto el = element(elem);
                        if(!el) continue;
                        // У шейпов type() — маленький int (Gi::Type), не хэш имени:
                        // плагин ищется сканом реестра по typeName.
                        Shapes::Plugin* plugin{};
                        for(auto& [t, p]: App::shapePlugins())
                            if(p->typeName() == std::string_view{el->typeName}) {
                                plugin = p;
                                break;
                            }
                        if(!plugin) { // неизвестный тип: элемент просто пропускается
                            skip(el->typeName, tr("no plugin for this type"));
                            continue;
                        }
                        // Сама фигура -- графика: её создаёт поток GUI.
                        read.shapes.emplace_back(plugin, el->typeName, std::string{el->slice});
                    }
            }
            read.ok = true;
        } catch(const QString& ex) {
            read.error = ex;
        } catch(const std::exception& ex) {
            read.error = QString::fromUtf8(ex.what());
        } catch(...) {
            read.error = u"Project::open failed"_s;
        }
    };

    if(background) {
        // Ждём в своём цикле событий: окно перерисовывается и показывает ход.
        // Пользовательский ввод на это время глушит вызвавший (MainWindow).
        QEventLoop loop;
        std::jthread reader{[&] {
            AbstractFile::deferGraphics() = true; // графику достроит поток GUI
            readAll();
            QMetaObject::invokeMethod(&loop, &QEventLoop::quit, Qt::QueuedConnection);
        }};
        loop.exec();
    } else
        readAll();

    skipped_ = read.skipped;
    try {
        if(read.canceled) throw tr("Opening was canceled");
        if(!read.ok) throw read.error;

        QRectF sceneRect;
        if(read.header) {
            applyHeader(*read.header);
            sceneRect = read.header->viewRect;
        }

        for(auto& [filePtr, isFilePlugin, index]: read.files) {
            if(filePtr->graphicsPending()) filePtr->finishLoad();
            if(isFilePlugin && !watcher.files().contains(filePtr->name()))
                watcher.addPath(filePtr->name());
            filePtr->addToScene();
            files_.emplace(filePtr->id(), std::move(filePtr));
            if(background) {
                emit openFilePlaced(index);
                // Графика большого файла -- секунды: дать окну перерисоваться.
                QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
            }
        }
        read.files.clear();

        for(const ReadShape& rs: read.shapes) {
            try {
                auto* shape = rs.plugin->createShape({std::nan(""), std::nan("")});
                const Serial::IssueScope scope;
                shape->deserialize(rs.json);
                static constexpr qsizetype maxShown = 5;
                const QStringList issues = scope.issues();
                for(const QString& issue: issues.first(std::min(issues.size(), maxShown)))
                    skipped_ << QString::fromUtf8(rs.typeName) + u": "_s + issue;
                if(const auto rest = issues.size() - maxShown; rest > 0)
                    skipped_ << QString::fromUtf8(rs.typeName) + u": "_s + tr("and %1 more").arg(rest);
                shapes_.emplace(shape->id(), shape);
            } catch(const std::exception& ex) {
                skipped_ << QString::fromUtf8(rs.typeName) + u": "_s + QString::fromUtf8(ex.what());
                qWarning() << "Project::open: skipped" << skipped_.back();
            } catch(...) {
                skipped_ << QString::fromUtf8(rs.typeName) + u": "_s + tr("could not be read");
                qWarning() << "Project::open: skipped" << skipped_.back();
            }
        }

        for(const auto& [id, filePtr]: files_)
            App::fileModel().addFile(filePtr.get());

        // Иерархия УП не пишется в файл отдельно: она однозначно выводится из
        // имён программ. Многофайловая (несколько инструментов за один запуск)
        // складывается обратно в подпапку своего имени, одиночная остаётся
        // рядом со всеми -- ровно то же правило, что и при расчёте.
        {
            std::map<QString, std::vector<FileTree::Node*>> programs;
            for(const auto& [id, filePtr]: files_)
                if(auto* gc = dynamic_cast<GCode::File*>(filePtr.get()); gc && !gc->programName().isEmpty())
                    programs[gc->programName()].push_back(gc->node());
            for(const auto& [name, nodes]: programs)
                App::fileModel().groupProgram(name, nodes);
        }

        for(const auto& [id, shPtr]: shapes_)
            App::fileModel().addShape(shPtr);

        emit homePosChanged(home_);
        emit zeroPosChanged(zero_);
        emit pinsPosChanged(pins_);
        emit worckRectChanged(worckRect_);

        isModified_ = false;

        App::grView().setViewRectDeferred(sceneRect);

        return true;
    } catch(const QString& ex) {
        lastError_ = ex;
    } catch(const std::exception& ex) {
        lastError_ = QString::fromUtf8(ex.what());
    } catch(...) {
        lastError_ = u"Project::open failed"_s;
    }
    openCanceled_ = read.canceled;
    if(!read.canceled) qWarning() << fileName << lastError_;
    // Сорвались посреди загрузки: уже прочитанные файлы стоят на сцене и в
    // files_, но не в дереве -- закрыть их оттуда нечем, убираем здесь.
    App::fileModel().closeProject();
    if(const auto paths = watcher.files(); !paths.isEmpty()) watcher.removePaths(paths);
    files_.clear();
    return false;
}

void Project::close() {
    setWorckRect({});
    setStepsX(1);
    setStepsY(1);
    setSpaceX(0.0);
    setSpaceY(0.0);
    isPinsPlaced_ = false;
    isModified_ = false;
    nextShapeId_ = 0;
    App::undoStack().clear(); // команды помнят фигуры закрытого проекта по id
    if(reloadDialog_) reloadDialog_->close(); // спрашивать больше не о чем
    reloadPaths.clear();
    for(auto& fl: pinsUsed_)
        fl = true;
    App::grView().zoom100();
    emit changed();
}

void Project::deleteFile(int32_t id) {
    std::lock_guard _{mutex};
    if(auto it = files_.find(id); it != files_.end()) {
        watcher.removePath(it->second->name());
        auto file = std::move(it->second);
        files_.erase(it);
        if(file->backgroundDisposal()) {
            file->dropGraphics();
            if(!reaper_) reaper_ = std::make_unique<Reaper>();
            reaper_->take(std::move(file));
        }
        file.reset(); // остальные разрушаются здесь, как раньше
        setChanged();
        // Данных стало меньше -- корневой прямоугольник BSP пора ужать.
        if(auto* view = App::grViewPtr()) view->scheduleSceneRectUpdate();
    } else
        qWarning() << u"Error id"_s << id << u"File not found"_s;
    isPinsPlaced_ = false;
}

void Project::deleteShape(int32_t id) {
    std::lock_guard _{mutex};
    try {
        if(shapes_.contains(id)) {
            shapes_.erase(id);
            setChanged();
            if(auto* view = App::grViewPtr()) view->scheduleSceneRectUpdate();
        } else
            qWarning() << u"Error id"_s << id << u"AbstractShape not found"_s;
    } catch(const std::exception& ex) {
        qWarning() << ex.what();
    }
    isPinsPlaced_ = false;
}

int Project::addItem(Gi::Item* const item) {
    std::lock_guard _{mutex};
    if(!item)
        return -1;
    isPinsPlaced_ = false;
    item->id_ = items_.size() ? (--items_.end())->first + 1 : 0;
    item->setToolTip(QString::number(item->id_));
    item->setZValue(item->id_);

    App::grView().addItem(item);
    item->setColor(Qt::white);
    item->setVisible(true);

    items_.try_emplace(item->id_, item);
    App::fileModel().addItem(item);
    setChanged();
    return item->id_;
}

Gi::Item* Project::Item(int32_t id) {
    std::lock_guard _{mutex};
    auto it = items_.find(id); // operator[] вставил бы nullptr под чужой id
    return it == items_.end() ? nullptr : it->second;
}

void Project::deleteItem(int32_t id) {
    std::lock_guard _{mutex};
    try {
        if(items_.contains(id)) {
            items_.erase(id);
            setChanged();
        } else
            qWarning() << u"Error id"_s << id << u"Gi::Item not found"_s;
    } catch(const std::exception& ex) {
        qWarning() << ex.what();
    }
    isPinsPlaced_ = false;
}

int Project::size() const { return int(files_.size() + shapes_.size()); }

bool Project::isModified() const { return isModified_; }

void Project::setModified(bool fl) { isModified_ = fl; }

QRectF Project::getBoundingRect() {
    std::lock_guard _{mutex};
    QRectF rect;
    for(const auto& [id, filePtr]: files_) {
        if(filePtr && filePtr->itemGroup()->isVisible()) {
            for(auto&& item: *filePtr->itemGroup()) {
                for(const Geo::Polyline& curve: item->curves()) {
                    if(rect.isNull())
                        rect = curve.boundingRect();
                    else
                        rect |= curve.boundingRect();
                }
            }
        }
    }
    return rect;
}

// QString Project::fileNames() {
// std::lock_guard _{mutex};
// QString fileNames;
// for (const auto& [id, sp] : files_) {
// AbstractFile* item = sp.get();
// if (sp && (item && (item->type() == FileType::Gerber_ || item->type() == FileType::Excellon_)))
// fileNames.append(item->name()).push_back(u'|');
// }
// return fileNames;
// }

int Project::contains(const QString& name) {
    // std::lock_guard _{mutex};
    // if(reloadPaths.contains(name))
    // return -1;
    for(const auto& [id, sp]: files_) {
        AbstractFile* item = sp.get();
        // if (sp && (item->type() == FileType::Gerber_ || item->type() == FileType::Excellon_ || item->type() == FileType::Dxf_))
        // Полный путь, а не имя: два Top.gbr из разных папок -- разные файлы,
        // по имени второй заменил бы первый.
        if(item && QFileInfo(item->name()).absoluteFilePath() == QFileInfo(name).absoluteFilePath())
            return item->id();
    }
    return -1;
}

void Project::reloadAborted(const QString& path) { reloadPaths.erase(path); }

bool Project::reload(int32_t id, AbstractFile* file) {
    reloadPaths.erase(file->name());
    if(files_.contains(id)) {
        file->initFrom(files_[id].get());
        files_[id].reset(file);
        // Плагины g-кода лежат в отдельной карте: App::filePlugin() для них
        // возвращает нуль, и разыменование роняло бы замену УП на месте.
        AbstractFilePlugin* plugin = App::filePlugin(file->type());
        if(!plugin) plugin = App::gCodePlugin(file->type());
        if(plugin) plugin->updateFileModel(file);
        setChanged();
        return true;
    }
    return false;
}

// Заменить УП на месте: узел дерева, id и сторона остаются прежними, меняется
// только содержимое. Отдельно от addFile, потому что там проверка на дубль имени
// отключена намеренно и попасть в ветку reload оттуда нельзя.
int Project::replaceFile(int32_t id, GCode::File* file) {
    std::lock_guard _{mutex};
    if(!file) return -1;
    isPinsPlaced_ = false;
    file->createGi();
    file->addToScene();
    file->setVisible(true);
    if(!reload(id, file)) return -1;
    return file->id();
}

std::vector<AbstractFile*> Project::files(uint32_t type) {
    std::lock_guard _{mutex};
    std::vector<AbstractFile*> rfiles;
    rfiles.reserve(files_.size());
    for(const auto& [id, sp]: files_)
        if(sp && sp->type() == type)
            rfiles.push_back(sp.get());
    rfiles.shrink_to_fit();
    return rfiles;
}

std::vector<AbstractFile*> Project::files(const std::vector<uint32_t>& types) {
    std::lock_guard _{mutex};
    std::vector<AbstractFile*> rfiles;
    rfiles.reserve(files_.size());
    for(auto type: types) {
        for(const auto& [id, sp]: files_)
            if(sp && sp->type() == type)
                rfiles.push_back(sp.get());
    }
    rfiles.shrink_to_fit();
    return rfiles;
}

std::weak_ptr<AbstractFile> Project::fileRef(int32_t id) {
    std::lock_guard _{mutex};
    auto it = files_.find(id);
    return it == files_.end() ? std::weak_ptr<AbstractFile>{} : it->second;
}

Shapes::AbstractShape* Project::shape(int32_t id) {
    std::lock_guard _{mutex};
    auto it = shapes_.find(id); // operator[] вставил бы nullptr, shapes<T>() его разыменует
    return it == shapes_.end() ? nullptr : it->second;
}

int Project::addFile(AbstractFile* file) {
    std::lock_guard _{mutex};
    if(!file) return -1;
    isPinsPlaced_ = false;
    file->createGi();
    file->addToScene();
    file->setVisible(true);
    const int32_t id = contains(file->name());
    if(id > -1 && files_[id]->type() == file->type()) {
        const bool visible = files_[id]->isVisible();
        reload(id, file);
        file->setVisible(visible); // спрятанный в дереве спрятанным и остаётся
    } else if(file->id() == -1) {
        const int newId = files_.size() ? (--files_.end())->first + 1 : 0;
        file->setId(newId);
        files_.try_emplace(newId, file);
        App::fileModel().addFile(file);
        setChanged();
        watcher.addPath(file->name());
    }
    return file->id();
}

int Project::addFile(GCode::File* file) {
    std::lock_guard _{mutex};
    if(!file) return -1;
    isPinsPlaced_ = false;
    file->createGi();
    file->addToScene();
    file->setVisible(true);
    // УП не перезагружаются с диска: её имя -- метка программы, а не путь,
    // поэтому ни поиска двойника, ни слежения watcher'ом.
    if(file->id() == -1) {
        const int newId = files_.size() ? (--files_.end())->first + 1 : 0;
        file->setId(newId);
        files_.try_emplace(newId, file);
        App::fileModel().addFile(file);
        setChanged();
    }
    return file->id();
}

void Project::insertShape(Shapes::AbstractShape* const shape) {
    std::lock_guard _{mutex};
    if(!shape) return;
    isPinsPlaced_ = false;
    const int32_t id = shape->id();
    nextShapeId_ = std::max(nextShapeId_, id + 1);
    shapes_.insert_or_assign(id, shape);
    App::fileModel().addShape(shape);
    setChanged();
    if(auto* view = App::grViewPtr()) view->scheduleSceneRectUpdate();
}

int Project::addShape(Shapes::AbstractShape* const shape) {
    std::lock_guard _{mutex};
    if(!shape)
        return -1;
    isPinsPlaced_ = false;
    const int newId = std::max(nextShapeId_, shapes_.size() ? (--shapes_.end())->first + 1 : 0);
    nextShapeId_ = newId + 1;
    shape->id_ = newId;
    shape->setToolTip(QString::number(newId));
    shape->setZValue(newId);
    shapes_.try_emplace(newId, shape); // NOTE destroy on filetree model
    App::fileModel().addShape(shape);
    setChanged();
    // Как у файлов: фигура за краем сцены -- дальше края вид не прокрутить.
    if(auto* view = App::grViewPtr()) view->scheduleSceneRectUpdate();
    return newId;
}

int Project::makeShapeCircle(const QPointF& center, const QPointF& rad) {
    int type = Gi::Type::ShCircle;
    if(App::shapePlugins().contains(type)) {
        Shapes::AbstractShape* item = App::shapePlugin(type)->createShape(center);
        item->setPt(rad);
        addShape(item);
        item->setSelected(true);
        return 1;
    }
    return 0;
}

int Project::makeShapeRectangle(const QPointF& center, const QPointF& rect) {
    int type = Gi::Type::ShRectangle;
    if(App::shapePlugins().contains(type)) {
        Shapes::AbstractShape* item = App::shapePlugin(type)->createShape(center);
        item->setPt(rect);
        addShape(item);
        item->setSelected(true);
        return 1;
    }
    return 0;
}

bool Project::contains(AbstractFile* file) {
    for(const auto& [id, sp]: files_)
        if(sp.get() == file)
            return true;
    return false;
}

QString Project::name() const { return fileName_; }

void Project::setName(const QString& name) {
    setUntitled(name.isEmpty());
    if(isUntitled_)
        fileName_ = QObject::tr("Untitled") + u".g2g"_s;
    else
        fileName_ = name;
}

void Project::setChanged() {
    isModified_ = true;
    changed();
}

bool Project::pinsPlacedMessage() {

    if(isPinsPlaced_ == false) {
        QMessageBox msgbx(QMessageBox::Information,
            {},
            QObject::tr("Board dimensions may have changed.\n"
                        "It is advisable to perform automatic placement of the pins\n"
                        "by selecting the necessary work items.\n\n"
                        "Continue saving?"),
            QMessageBox::Yes | QMessageBox::No, nullptr);
        {
            auto label(msgbx.findChild<QLabel*>());
            label->setPixmap(QIcon::fromTheme(u"snap-nodes-cusp"_s).pixmap(label->size()));
        }
        return msgbx.exec() == QMessageBox::No;
    }
    return false;
    /* Размеры платы могли измениться.
     * Выполните автоматическое размещение штифтов, выбрав необходимые рабочие элементы.
     * Продолжить сохранение?
     */
}

bool Project::isUntitled() const { return isUntitled_; }

bool Project::isPinsPlaced() const { return isPinsPlaced_; }

void Project::setUntitled(bool value) {
    isUntitled_ = value;
    emit layoutFrameUpdate();
    setChanged();
}

double Project::spaceX() const { return tailing.spacingX; }
void Project::setSpaceX(double value) {
    tailing.spacingX = value;
    emit layoutFrameUpdate(true);
    setChanged();
}

double Project::spaceY() const { return tailing.spacingY; }
void Project::setSpaceY(double value) {
    tailing.spacingY = value;
    emit layoutFrameUpdate(true);
    setChanged();
}

uint Project::stepsX() const { return tailing.stepsX; }
void Project::setStepsX(uint value) {
    tailing.stepsX = value;
    emit layoutFrameUpdate(true);
    setChanged();
}

uint Project::stepsY() const { return tailing.stepsY; }
void Project::setStepsY(uint value) {
    tailing.stepsY = value;
    emit layoutFrameUpdate(true);
    setChanged();
}

QRectF Project::worckRect() const { return worckRect_; }
void Project::setWorckRect(const QRectF& worckRect) {
    worckRect_ = worckRect;
    isPinsPlaced_ = true;
    emit layoutFrameUpdate();
    setChanged();
}

QPointF Project::homePos() const { return home_; }
void Project::setHomePos(const QPointF& pos) {
    home_ = pos;
    setChanged();
}

QPointF Project::zeroPos() const { return zero_; }
void Project::setZeroPos(const QPointF& pos) {
    zero_ = pos;
    setChanged();
}

const QPointF* Project::pinsPos() const { return pins_; }
void Project::setPinsPos(const QPointF pos[4]) {
    pins_[0] = pos[0];
    pins_[1] = pos[1];
    pins_[2] = pos[2];
    pins_[3] = pos[3];
    setChanged();
}

bool Project::pinUsed(int idx) const { return pinsUsed_[idx]; }
void Project::setPinUsed(bool used, int idx) {
    pinsUsed_[idx] = used;
    setChanged();
}

double Project::safeZ() const { return safeZ_; }
void Project::setSafeZ(double safeZ) {
    safeZ_ = safeZ;
    setChanged();
}

double Project::boardThickness() const { return boardThickness_; }
void Project::setBoardThickness(double boardThickness) {
    boardThickness_ = boardThickness;
    setChanged();
}

double Project::copperThickness() const { return copperThickness_; }
void Project::setCopperThickness(double copperThickness) {
    copperThickness_ = copperThickness;
    setChanged();
}

double Project::clearence() const { return clearence_; }
void Project::setClearence(double clearence) {
    clearence_ = clearence;
    setChanged();
}

double Project::plunge() const { return plunge_; }
void Project::setPlunge(double plunge) {
    plunge_ = plunge;
    setChanged();
}

double Project::glue() const { return glue_; }
void Project::setGlue(double glue) {
    glue_ = glue;
    setChanged();
}

#include "moc_project.cpp"
