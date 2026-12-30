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
#include "gc_creator.h"
#include "gc_steps_js.h"

#include "geo/boolean.h"
#include "geo/parallel.h"
#include "geo/path.h"
// #include "gc_file.h"
#include "gc_file.h"
#include "gc_steps.h"
#include "gc_types.h"

#include "app.h"
#include "gi.h"
#include "gi_datapath.h"
#include "gi_dbg.h"
#include "gi_error.h"
#include "gi_gcpath.h"
#include "gi_point.h"
#include "md5.h"

#include "project.h"
#include "utils.h"
#ifdef Q_OS_UNIX
    #undef emit
    #include <execution>
    #define emit
#endif
#include <forward_list>
#include <numbers>
#include <set>
#include <stdexcept>

class GCDbgFile final : public GCode::File {
    QColor color;

public:
    explicit GCDbgFile(GCode::Params&& gcp, QColor color)
        : GCode::File{std::move(gcp)}
        , color{color} { } // создаётся в рабочем потоке; текста у отладочного файла нет
    void serialize(Serial::Writer& /*sb*/) const override { } // отладочный, не сохраняется
    void initFrom(AbstractFile* /*file*/) override { qWarning(__FUNCTION__); }
    QIcon icon() const override { return QIcon::fromTheme(u"crosshairs"_s); }
    uint32_t type() const override { return GC_DBG_FILE; }
    void createGi() override {
        Gi::Item* item = new Gi::GcPath{gcp.pocketAreaCurves().contours(), this};
        // item->setPen(QPen(color, gcp.getToolDiameter(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        // item->setPenColorPtr(&color);
        itemGroup()->push_back(item);
        // for(int i{}; i < pocketAreaPaths_.size() - 1; ++i)
        // g0path_.emplace_back(Geo::Polyline{pocketAreaPaths_[i].back(), pocketAreaPaths_[i + 1].front()});
        // item = new Gi::GcPath{g0path_};
        // item->setPenColorPtr(&App::settings().guiColor(GuiColors::G0));
        // itemGroup()->push_back(item);
        itemGroup()->setVisible(true);
    }
    // AbstractFile interface
};

void dbgPaths(Geo::Polylines ps, QAnyStringView fileName, QColor color, bool close, const Tool& tool) {
    std::erase_if(ps, [](const Geo::Polyline& path) { return path.size() < 2; });
    if(ps.empty())
        return;
    if(close)
        r::for_each(ps, [](Geo::Polyline& p) { p.close(); });
    GCode::Params gcp{tool, 0.0, std::move(ps)};
    auto file = new GCDbgFile{std::move(gcp), color};
    file->setFileName(fileName.toString());
    emit App::project().addFileDbg(file);
};

namespace GCode {

Creator::Creator() { }

void Creator::reset() {
    Progress::reset();

    file_ = nullptr;
    error_.clear();
    cancelled_ = false;
}

Creator::~Creator() {
    qDeleteAll(takeErrors());
    Progress::reset();
}

std::vector<Gi::Error*> Creator::takeErrors() {
    std::lock_guard lk{mutex};
    return std::exchange(items, {});
}

void Creator::createGc(Params&& gcp, std::stop_token token, quint64 run) {
    qDebug(__FUNCTION__);
    run_ = run;
    stopToken_ = token;

    // Отмена -- на весь расчёт разом: под этой областью её видят и наши
    // проверки (Geo::checkCancelled), и сами операции Geo, включая рабочие
    // потоки, которые они заводят себе внутри.
    Geo::CancelScope cancelScope{std::move(token)};

    reset();

    try {
        // Под try и подготовка: склейка контуров тоже бросает Cancelled, а из
        // рабочего потока исключение выпускать нельзя -- это std::terminate.
        //
        // Замкнутое -- регион в точном домене, открытое -- просто набор линий:
        // площади у линии нет, и в CGAL ей делать нечего.
        Region closed = gcp.closedCurves;
        Lines open;
        if(!gcp.openCurves.empty()) {
            // Чертёж приходит без канона: ориентация обхода произвольна, а контур
            // разрезан на сущности. Geo::normalize склеивает обрывки по клею проекта и
            // собирает замкнутое по EVEN-ODD -- прежний Geo::Polygons{closed} читал
            // контур, обойдённый по часовой, как пустоту, и тот пропадал вовсе.
            auto [region, rest] = Geo::normalize(Geo::Polylines{gcp.openCurves}, App::project().glue());
            open = std::move(rest);
            if(!region.empty()) closed |= region;
        }

        Job job{*this, std::move(gcp), std::move(closed), std::move(open)};

        // Вставки сценария в точках цепочки -- если форма их назначила. Движок
        // их живёт до конца расчёта и умирает в этом же потоке.
        const std::unique_ptr<ScriptTaps> taps = ScriptTaps::create(job);
        job.setTaps(taps.get());
        job.tapSource();

        // Габарит проверяется ПЕРВЫМ делом: координаты УП пишутся целыми (см.
        // GCode::Units), и то, что в них не влезло, переполнилось бы молча --
        // фреза уехала бы на другой конец стола. Считать такое незачем.
        // Открытые пути идут наравне с замкнутыми: профиль по разомкнутой
        // линии -- такая же траектория.
        QRectF extent = job.closed().boundingRect();
        for(const Geo::Polyline& path: job.open())
            extent = extent.united(path.boundingRect());
        if(!fitsOutput(extent))
            throw std::runtime_error{
                u"Габарит %1 x %2 мм не представим в выводе"_s
                    .arg(extent.width())
                    .arg(extent.height())
                    .toStdString()};

        if(possibleTest() && (Cli::active() || !App::isDebug())) {
            checkMillingFl = true;
            checkMilling(job);
            checkMillingFl = false;
        }
        // «Break» в таблице ошибок отменяет весь прогон, а не одну проверку.
        Geo::checkCancelled();
        setMsg(tr("createGc"));
        Timer t{"createGc"};
        create(job);
        qWarning() << u"Creator finish"_s << file_;
    } catch(const Geo::Cancelled&) {
        cancelled_ = true;
        qWarning() << u"Creator canceled"_s;
    } catch(const std::exception& e) {
        error_ = QString::fromUtf8(e.what());
        qWarning() << u"Creator exeption:"_s << error_;
    } catch(...) {
        error_ = u"unknown exception"_s;
        qWarning() << u"Creator exeption:"_s << errno;
    }
    checkMillingFl = false;
    // Файл отдают всегда -- хоть готовый, хоть пустой: без последнего форма
    // прогон не закроет. Отменённый прогон
    // она узнаёт сама и присланное выбрасывает.
    emit fileReady(file_, run_, true);
}

void Creator::deliver(File* file, const Tool& tool) {
    file->setFileName(tool.nameEnc());
    file_ = file;
}

// Файл прошлой фрезы больше не наш: не обнулив его, пустая последняя итерация
// отправила бы его вторично -- createGc в конце шлёт file_ как есть.
void Creator::next() { emit fileReady(std::exchange(file_, nullptr), run_, false); }

File* Creator::file() const { return file_; }

void Creator::setMsg(const QString& text) {
    std::lock_guard lk{msgMutex};
    msg_ = text;
}

QString Creator::message() const {
    std::lock_guard lk{msgMutex};
    return msg_;
}

std::pair<int, int> Creator::getProgress() {
    return {max(), current()};
}

void Creator::isContinueCalc() {
    {
        std::lock_guard lk{mutex};
        answered_ = false;
    }
    emit errorOccurred(); // очередью в GUI-поток: там покажут таблицу ошибок
    std::unique_lock lk{mutex};
    // Отмена будит и без ответа; дальше поток упрётся в Geo::checkCancelled.
    cv.wait(lk, stopToken_, [this] { return answered_; });
    lk.unlock();
    qDeleteAll(takeErrors());
}

// Мьютекс тут обязателен: без него «answered_ = true» может лечь между
// проверкой предиката и засыпанием, и пробуждение потеряется -- расчётный
// поток уснёт навсегда, а с ним и весь прогон.
//
// Отмену («Break») этот вызов НЕ делает -- её просят у стоп-токена, и делает
// это форма перед тем, как разбудить: проснувшийся поток упрётся в ближайшую
// Geo::checkCancelled и свернётся сам.
void Creator::continueCalc() {
    {
        std::lock_guard lk{mutex};
        answered_ = true;
    }
    cv.notify_all();
}

void Creator::checkMilling(const Job& job) {
    qDebug(__FUNCTION__);
    Timer t(__FUNCTION__);

    // Диаметр -- в миллиметрах: uScale ушёл вместе с целочисленным клиппером.
    const Cutter cutter = job.cutter(job.tools().back());
    const double toolDiameter = cutter.diameter;

    const QString last{message()};
    setMsg(tr("Check milling for errors"));
    qDeleteAll(takeErrors()); // остались, если прошлую проверку отменили на полпути

    // Морфологическое открытие: сжать на диаметр инструмента и раздуть обратно.
    // Что при этом не восстановилось -- туда фреза не входит. Обе операции
    // точные и идут, не выходя из CGAL, так что промежуточного огрубления нет.
    auto opening = [&](const Geo::Polygons& region) {
        return Steps::offset(Steps::offset(region, cutter, -toolDiameter), cutter, +toolDiameter);
    };

    // За ошибку считается только то, что заметно больше пятна инструмента:
    // разница площадей описанного прямоугольника и самого пятна.
    const QPointF shift = cutter.shift;
    const double testArea = (toolDiameter + 2.0 * std::abs(shift.x())) * (toolDiameter + 2.0 * std::abs(shift.y()))
        - toolDiameter * (toolDiameter * std::numbers::pi / 4.0 + 2.0 * std::hypot(shift.x(), shift.y()));

    auto report = [this](const Geo::Polygon& polygon) {
        auto* item = new Gi::Error{polygon.contours(), polygon.area()};
        std::lock_guard lk{mutex};
        items.push_back(item);
    };

    const Geo::Polygons& closedSrc = job.closed();
    switch(job.side()) {
    case Outer: {
        Timer t{"Outer"};
        if(closedSrc.empty()) break;

        // Замыкание: раздуть и сжать обратно. Всё, что при этом ПРИБАВИЛОСЬ к
        // меди, -- материал в щелях уже самой фрезы, выбрать его нечем.
        const Geo::Polygons closing = Steps::offset(Steps::offset(closedSrc, cutter, +toolDiameter), cutter, -toolDiameter);
        const Geo::Polygons nonCut = closing - closedSrc;

        const auto& polygons = nonCut.all();
        setMax(polygons.size());
        setCurrent();
        for(const Geo::Polygon& polygon: polygons) {
            incCurrent();
            Geo::checkCancelled();
            if(polygon.area() >= testArea)
                report(polygon);
        }
    } break;
    case Inner: {
        Timer t{"Inner"};
        const Bodies& groupedPss = closedSrc.all();

        setMax(groupedPss.size());
        setCurrent();
        for(const Geo::Polygon& group: groupedPss) {
            incCurrent();
            Geo::checkCancelled();

            const Geo::Polygons body{group};
            const Geo::Polygons reachable = opening(body);

            if(reachable.empty()) // фреза не входит вовсе
                report(group);
            else if(reachable.size() > 1) // проход разрывается на куски
                for(const Geo::Polygon& polygon: (body - reachable).all())
                    if(polygon.area() >= testArea)
                        report(polygon);
        }
    } break;
    case On: break;
    }
    setMsg(last);

    if(items.size())
        isContinueCalc();
}

} // namespace GCode

// #include "moc_gc_creator.cpp"
