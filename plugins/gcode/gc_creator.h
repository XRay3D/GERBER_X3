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
#pragma once

#include "ggcore_export.h"

#include "gc_pathutils.h"
#include "gc_types.h"
#include "gi_error.h"

#include "geo/boolean.h"
#include "geo/util.h"

#include <QObject>

#include "geo/cancel.h"

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <progress.h>
#include <stop_token>

namespace ranges = r;
namespace v = r::views;

// namespace Gi {
// class Error;
// }

void dbgPaths(Geo::Polylines ps,
    QAnyStringView fileName,
    QColor color = Qt::red,
    bool closed = false,
    const Tool& tool = {0.});

inline void dbgPaths(std::vector<Geo::Polylines> pss, QAnyStringView fileName, QColor color = Qt::red, bool closed = false, const Tool& tool = {0.}) {
    if(pss.empty())
        return;
    for(auto&& paths: pss | v::drop(1))
        pss.front().insert(pss.front().end(), paths.begin(), paths.end());
    dbgPaths(pss.front(), fileName, color, closed, tool);
}

namespace GCode {

class File;

class GGCORE_EXPORT Creator : public QObject, public Progress {
    Q_OBJECT

public:
    Creator();
    void reset();
    // Creator(const Paths& workingPaths, const bool convent, SideOfMilling side);
    ~Creator() override;

    File* file() const;

    std::pair<int, int> getProgress();

    // Разбор исходного региона на тела с отверстиями. PolyTree для этого больше
    // не нужен: Geo::Polygons и ЕСТЬ разобранная вложенность -- медь это его
    // собственные полигоны, а вырезы -- полигоны того, что осталось от рамки
    // после вычитания меди.
    std::vector<Geo::Polygon>& groupedPaths(Grouping group, double margin = 1.0, bool skipFrame = {});

    // Весь расчёт целиком. Зовётся из РАБОЧЕГО потока, а token -- его же
    // стоп-токен: под него ставится Geo::CancelScope, и отмена начинает
    // действовать на все операции Geo этого потока, включая те, что идут
    // внутри одного вызова (см. geo/cancel.h). Без токена считает до конца.
    // run -- номер прогона у формы; уходит обратно с fileReady, чтобы файлы
    // отменённого или прошлого прогона не приняли за результат нового.
    void createGc(Params&& gcp, std::stop_token token = {}, quint64 run = 0);

    // Ответ на вопрос, заданный isContinueCalc: расчётный поток спит, пока
    // GUI не нажмёт «Continue» или «Break». Зовётся ПРЯМО из GUI-потока и
    // только будит; отменяет («Break») стоп-токен, а не этот вызов.
    void continueCalc();

    // Надпись в прогрессбаре. Пишет её расчётный поток, читает GUI -- отсюда
    // мьютекс, а не голое поле: QString неявно разделяемая, и гонка на ней --
    // не мусор в надписи, а падение на счётчике ссылок.
    void setMsg(const QString& text);
    QString message() const;

    // Найденные checkMilling места. Владеет ими тот, кто забрал; не забранные
    // (расчёт отменили раньше, чем форма их показала) удаляет сам Creator.
    std::vector<Gi::Error*> takeErrors();

    // Почему расчёт оборвался; пусто -- дошёл до конца. Пишет расчётный поток до
    // последнего fileReady, читает форма после него.
    const QString& error() const { return error_; }

    // Идёт проверка фрезеруемости. Ставит расчётный поток, читает GUI.
    std::atomic_bool checkMillingFl{};

private:
    QRectF sourceExtent() const;
    void addRawPaths(Geo::Polylines&& paths);

    Params getGcp() const;
    void setGcp(const Params& gcp);

signals:
    // last -- больше файлов от этого прогона не будет: расчёт кончился или
    // оборвался, не дойдя до остальных инструментов.
    void fileReady(File* file, quint64 run, bool last);
    void errorOccurred(int = 0);

protected:
    bool checkMilling(SideOfMilling side);

    // Геометрия программы лежит в координатах файла, а снизу УП зеркалится по
    // X: там поворот пятна лазера берётся встречный, чтобы на станке оно
    // осталось таким, как задано в инструменте.
    QPointF spotShift(const Tool& tool) const { return tool.spotShift(gcp.mirrored()); }

    // Где может идти середина инструмента: Geo::Inflate, но у лазера с
    // вытянутым пятном -- с учётом его длины и поворота. delta -- полная ширина
    // (toolDiameter с запасами), знак -- наружу или внутрь.
    Geo::Polygons toolOffset(const Geo::Polygons& region, double delta, const Tool& tool) const {
        return Geo::InflateSpot(region, delta, spotShift(tool));
    }
    Geo::Polygons toolOffset(const Geo::Polylines& lines, double delta, const Tool& tool) const {
        return Geo::InflateSpot(lines, delta, spotShift(tool));
    }

    // Раскладывает замкнутые петли по группам «одна врезка -- один проход»:
    // вложенные друг в друга петли, отстоящие не дальше диаметра инструмента,
    // идут одной цепочкой и разворачиваются так, чтобы переезд между ними был
    // кратчайшим. Результат -- в returnPss.
    void stacking(Geo::Polylines& paths);

    // Чистовой проход по стенкам, общий для всех обработок. Порядок в create():
    //   1. takeAllowance -- нужен ли он вообще, и какой припуск;
    //   2. leaveAllowance -- отодвинуть стенки: черновые режимы считают как
    //      обычно и сами оставляют припуск (профилю незачем, он идёт одной
    //      линией и отступает сам);
    //   3. finishWalls -- когда черновое готово и лежит в returnPss.

    // tool -- та фреза, что пойдёт чистовой.
    bool takeAllowance(const Tool& tool, double depth);
    void leaveAllowance();
    // Обход исходных стенок фрезой takeAllowance: обходят её серединой, в
    // направлении, которое просит пользователь.
    Geo::Polylines wallContours() const;
    // Дописывает в returnPss черновой там, куда с припуском фреза не вошла, и
    // чистовой с подводами. contours -- куда ведёт чистовой, обход уже нужный;
    // swept -- что к этому времени выбрано. Возвращает заметённое этими путями.
    Geo::Polygons finishWalls(Geo::Polylines contours, const Geo::Polygons& swept);
    // Можно ли здесь подвести фрезу (над мостиком -- нельзя).
    virtual bool canLead(QPointF /*point*/) const { return true; }

    // Полоса, которую фреза сняла вдоль петель. Замкнутый контур для Inflate --
    // залитая фигура, а при счётных витках середина остаётся нетронутой: петли
    // размыкаются, повторив первую вершину в конце.
    // shift -- вытянутость пятна лазера, у фрезы ноль.
    static Geo::Polygons sweptAlong(Geo::Polylines loops, double diameter, QPointF shift = {});

    double allowance_{};      // припуск; ноль -- чистового нет
    double finishDiameter_{}; // фреза чистового
    Geo::Polygons wallSrc;    // closedSrc до leaveAllowance

    virtual void create() { }             /* = 0; */
    virtual uint32_t type() { return 0; } /* = 0; */
    virtual bool possibleTest() const { return false; }

    // inline static ClipperBase* clipperPtr_;
    // inline static bool cancel_;
    // static inline int //PROG  progressMax_;
    // static inline int //PROG progressVal_;

    File* file_ = nullptr;
    QString error_;
    // Замкнутое -- регион в точном домене, открытое -- просто набор линий:
    // площади у линии нет, и в CGAL ей делать нечего.
    Geo::Polygons closedSrc;
    Geo::Polylines openSrcPaths;
    Geo::Polylines returnPs;
    std::vector<Geo::Polylines> returnPss;
    std::vector<Geo::Polylines> supportPss;
    std::vector<Geo::Polygon> groupedPss;

    double toolDiameter{};
    QPointF toolShift; // spotShift текущего инструмента
    double dOffset{};
    double stepOver{};
    Params gcp;
    quint64 run_{};

    void isContinueCalc();

private:
    // Ожидание ответа на найденные ошибки: расчётный поток спит на cv, GUI
    // будит его из continueCalc. Поля именно ЭТОГО Creator'а, а не общие на
    // всех: форм с расчётом может идти несколько разом.
    std::mutex mutex;
    std::vector<Gi::Error*> items; // под mutex
    // _any: ждёт и стоп-токен прогона -- отмена или ~Form будят поток сами,
    // даже если ответ «Continue/Break» так и не пришёл.
    std::condition_variable_any cv;
    bool answered_{};
    std::stop_token stopToken_;

    mutable std::mutex msgMutex;
    QString msg_;
};

} // namespace GCode

// #include "app.h"
