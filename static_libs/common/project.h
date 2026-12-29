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
#pragma once

#include "ggcore_export.h"

#include "abstract_shape.h"
#include "serial.h"

#include "utils.h"

#include <QFileSystemWatcher>
#include <QGraphicsItem>
#include <QMutex>
#include <QMutexLocker>
#include <QObject>
#include <QRectF>
#include <memory>
#include <stop_token>
// #include <shape.h>

namespace GCode {
class File;
}

namespace Gi {
class Item;
}

namespace Shapes {
class AbstractShape;
}

class AbstractFile;
class QFile;
class QFileSystemWatcher;

using FilesMap = std::map<int, std::shared_ptr<AbstractFile>>;
// using ShapesMap = std::map<int, std::shared_ptr<Shapes::AbstractShape>>;
using ShapesMap = std::map<int, Shapes::AbstractShape*>;
using ItemMap = std::map<int, Gi::Item*>;

class GGCORE_EXPORT Project : public QObject {
    Q_OBJECT

public:
    explicit Project(QObject* parent = nullptr);
    ~Project();

    // AbstractFile
    template <typename T = AbstractFile>
    T* file(int32_t id) {
        QMutexLocker locker(&mutex);
        if(files_.contains(id))
            return static_cast<T*>(files_[id].get());
        return nullptr;
    }

    // Сам объект файла, а не то, что лежит под его id: после закрытия или
    // перечитывания с диска ссылка пуста.
    std::weak_ptr<AbstractFile> fileRef(int32_t id);

    template <typename T = AbstractFile>
    std::vector<T*> files() {
        QMutexLocker locker(&mutex);
        std::vector<T*> rfiles;
        for(const auto& [id, sp]: files_) {
            T* file = dynamic_cast<T*>(sp.get());
            if(file) rfiles.emplace_back(file);
        }
        return rfiles;
    }

    template <typename T = Shapes::AbstractShape>
    std::vector<T*> shapes(int type = -1) {
        QMutexLocker locker(&mutex);
        std::vector<T*> shapes;
        for(const auto& [id, sp]: shapes_) {
            if(type != -1 && sp->type() != type) continue;
            if(T* shape = dynamic_cast<T*>(sp); shape)
                shapes.emplace_back(shape);
        }
        return shapes;
    }

    int addFile(AbstractFile* const file);
    int addFile(GCode::File* const file);
    // Заменить УП с данным id новой, сохранив узел дерева, id и сторону.
    int replaceFile(int32_t id, GCode::File* file);
    bool contains(AbstractFile* file);
    std::vector<AbstractFile*> files(uint32_t type);
    std::vector<AbstractFile*> files(const std::vector<uint32_t>& types);
    void deleteFile(int32_t id);
    // QString fileNames();
    int contains(const QString& name);

    // Перезагрузка не состоялась -- отменили или разбор упал. Путь надо забыть:
    // в reloadPaths он держится ровно до успешного Project::reload и гасит
    // повторные срабатывания watcher'а, так что иначе о СЛЕДУЮЩЕМ изменении
    // этого файла не спросят уже никогда.
    void reloadAborted(const QString& path);

    // AbstractShape
    int addShape(Shapes::AbstractShape* const shape);
    // Вернуть фигуру под её прежним id (отмена удаления, повтор создания).
    void insertShape(Shapes::AbstractShape* const shape);
    Shapes::AbstractShape* shape(int32_t id);
    void deleteShape(int32_t id);

    // Item
    int addItem(Gi::Item* const item);
    Gi::Item* Item(int32_t id);
    void deleteItem(int32_t id);

    // Shape
    int makeShapeCircle(const QPointF& center, const QPointF& rad);
    int makeShapeRectangle(const QPointF& center, const QPointF& rect);

    // Project
    bool save(const QString& fileName);
    const QString& lastError() const { return lastError_; } // причина последнего неудачного save()/open()
    // background: файлы проекта читаются в рабочем потоке, а вызвавший ждёт в
    // своём цикле событий -- окно живо и показывает ход по сигналам open*.
    // Без него всё делается на месте, как раньше (запуск, командная строка).
    bool open(const QString& fileName, bool background = false);
    void cancelOpen() { openStop_.request_stop(); } // идущий open(…, true)
    bool openCanceled() const { return openCanceled_; }
    // Что последний open() прочитать не смог: сохранение поверх исходного файла
    // стёрло бы эти элементы.
    const QStringList& skipped() const { return skipped_; }
    void close();

    int size() const;

    bool isModified() const;
    void setModified(bool fl);

    QString name() const;
    void setName(const QString& name);
    void setChanged();
    bool pinsPlacedMessage();

    bool isUntitled() const;
    bool isPinsPlaced() const;
    void setUntitled(bool value);

    // Bounding Rect
    QRectF getBoundingRect();

    double spaceX() const;
    void setSpaceX(double value);

    double spaceY() const;
    void setSpaceY(double value);

    uint stepsX() const;
    void setStepsX(uint value);

    uint stepsY() const;
    void setStepsY(uint value);

    double safeZ() const;
    void setSafeZ(double safeZ);

    double boardThickness() const;
    void setBoardThickness(double boardThickness);

    double copperThickness() const;
    void setCopperThickness(double copperThickness);

    double clearence() const;
    void setClearence(double clearence);

    double plunge() const;
    void setPlunge(double plunge);

    double glue() const;
    void setGlue(double glue);

    QRectF worckRect() const;
    void setWorckRect(const QRectF& worckRect);

    QPointF homePos() const;
    void setHomePos(const QPointF& pos);

    QPointF zeroPos() const;
    void setZeroPos(const QPointF& pos);

    const QPointF* pinsPos() const;
    void setPinsPos(const QPointF pos[4]);

    bool pinUsed(int idx) const;
    void setPinUsed(bool used, int idx);

signals:
    // Ход open(): имена файлов проекта, затем по каждому -- «прочитан»
    // (из рабочего потока) и «стоит на сцене».
    void openListed(const QStringList& names);
    void openFileRead(int index);
    void openFilePlaced(int index);
    void changed();
    void homePosChanged(const QPointF&);
    void zeroPosChanged(const QPointF&);
    void pinsPosChanged(QPointF*);
    void worckRectChanged(const QRectF&);
    void layoutFrameUpdate(bool = false);
    // need for debuging
    void addFileDbg(GCode::File* file);
    // File Watcher
    void reloadFile(const QString& filename, int type);

private:
    bool reload(int32_t id, AbstractFile* file);

    // File Watcher
    QFileSystemWatcher watcher;
    // Одно окно на все изменившиеся файлы вместо модального вопроса на каждый.
    // Создаётся при первом изменении и дальше только прячется.
    class ReloadRequestDialog* reloadDialog_ = nullptr;
    ReloadRequestDialog* reloadDialog();

    FilesMap files_;
    // Разрушает данные закрытых файлов в своём потоке (см.
    // AbstractFile::backgroundDisposal). Заводится при первой надобности.
    class Reaper;
    std::unique_ptr<Reaper> reaper_;
    ShapesMap shapes_;
    // id удалённой фигуры в пределах проекта не выдаётся повторно: по нему её
    // помнит стек отмены.
    int32_t nextShapeId_{};
    ItemMap items_;

    QMutex mutex;

    std::set<QString> reloadPaths;
    // Файл проекта изменился на диске. Пока его нет (САПР удалила и пишет
    // заново), заглядываем ещё несколько раз.
    void changedOnDisk(const QString& path, int attempts = 20);

    QString fileName_;
    QString lastError_;
    QStringList skipped_;
    std::stop_source openStop_;
    bool openCanceled_{};
    bool isModified_{};
    bool isUntitled_ = true;
    bool isPinsPlaced_{};
    bool pinsUsed_[4]{true, true, true, true};
    QPointF pins_[4];
    QPointF home_;
    QPointF zero_;
    QRectF worckRect_;

    double safeZ_{};
    double boardThickness_{};
    double copperThickness_{};
    double clearence_{};
    double plunge_{};
    double glue_{0.05}; // как в форме свойств G-кода

    struct Tailing {
        double spacingX{};
        double spacingY{};
        uint stepsX{1};
        uint stepsY{1};
    } tailing;

    // Снимок шапки проекта для сериализации: поля Project раскиданы по классу
    // (и сам он QObject), а движку Serial нужен простой агрегат — объект
    // "ggeasy" пишется/читается рефлексией по этой структуре.
    struct Header {
        bool pinsPlaced{};
        Tailing tailing{};
        QPointF home;
        QPointF zero;
        QPointF pins[4];
        bool pinsUsed[4]{true, true, true, true};
        QRectF workRect;
        double safeZ{};
        double boardThickness{};
        double copperThickness{};
        double clearence{};
        double plunge{};
        double glue{0.05}; // в старом проекте ключа нет
        QRectF viewRect;
    };
    void applyHeader(const Header&); // применить всё, кроме viewRect

public:
    // Снимок шапки нужен и снаружи: gcode отдаёт его скрипту как
    // file.properties -- одним объектом, рефлексией по этой же структуре.
    Header header() const; // снимок (viewRect — из graphicsview)
};
