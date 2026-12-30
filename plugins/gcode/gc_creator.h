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

#include "gc_job.h"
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
    bool isCancelled() const { return cancelled_; }

    // Стоп-токен идущего прогона; читает только расчётный поток.
    std::stop_token stopToken() const { return stopToken_; }

    // Идёт проверка фрезеруемости. Ставит расчётный поток, читает GUI.
    std::atomic_bool checkMillingFl{};

signals:
    // last -- больше файлов от этого прогона не будет: расчёт кончился или
    // оборвался, не дойдя до остальных инструментов.
    void fileReady(File* file, quint64 run, bool last);
    void errorOccurred(int = 0);

protected:
    // Сам расчёт: цепочка шагов (gc_steps.h) над заданием. Готовую УП цепочка
    // отдаёт через deliver(); не отдала ничего -- форма получит пустой прогон.
    virtual void create(Job& /*job*/) { }
    virtual uint32_t type() { return 0; }
    // Проверять ли перед расчётом, везде ли инструмент входит.
    virtual bool possibleTest() const { return false; }

    // УП очередной фрезы. Имя файла -- по инструменту.
    void deliver(File* file, const Tool& tool);
    // Фрез несколько: отдать форме посчитанное этой (или то, что ей работы не
    // осталось) и считать следующую. За последней не зовётся: её файл -- хоть
    // готовый, хоть пустой -- отправит сам createGc.
    void next();

private:
    void checkMilling(const Job& job);

    File* file_ = nullptr;
    QString error_;
    bool cancelled_{}; // прервали: файла не будет, и говорить не о чем
    quint64 run_{};

    void isContinueCalc();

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
