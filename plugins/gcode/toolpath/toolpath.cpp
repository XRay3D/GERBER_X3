/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.1.0                                                           *
 * Date      :  December 29, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "toolpath.h"

#include "gc_steps_js.h"

namespace Toolpath {

void Creator::create(GCode::Job& job) {
    const Tool& tool = job.tools().front();
    const QString script = job.value(Script).toString();
    // Имя -- только имя: сценарии лежат в одной папке.
    if(script.isEmpty() || QFileInfo{script}.fileName() != script)
        throw std::runtime_error{"no toolpath script is chosen"};

    GCode::Built built = GCode::runBuild(job, tool, GCode::toolpathsDir() + u'/' + script, GCode::loadOptions(job.params(), Script));
    if(built.cut.empty()) return;

    // Лазеру стратегия не нужна: у него она одна.
    if(built.strategy.isEmpty()) built.strategy = strategies.front();
    if(!strategies.contains(built.strategy))
        throw std::runtime_error{u"%1: tp.strategy \"%2\" is not one of %3"_s.arg(script, built.strategy, strategies.join(u", "_s)).toStdString()};
    if(!GCode::File::bricks(built.view))
        throw std::runtime_error{u"%1: tp.view \"%2\" is not made of %3"_s.arg(script, built.view, GCode::File::brickNames().join(u", "_s)).toStdString()};
    job.setParam(Strategy, built.strategy);
    job.setParam(View, built.view);
    if(!built.depths.empty()) {
        QStringList depths;
        for(const double depth: built.depths) depths << QString::number(depth, 'g', QLocale::FloatingPointShortest);
        job.setParam(Depths, depths.join(u' '));
    }

    // Областью на сцене становится то, что сценарий назвал снятым (tp.area), а
    // не выделенное: без этого карман закрасил бы саму медь.
    deliver(new File{job.result(std::move(built.cut))}, tool);
}

File::File()
    : GCode::File() { }

// Текст УП здесь не строится: конструктор зовёт Creator из рабочего потока.
File::File(GCode::Params&& newGcp)
    : GCode::File{std::move(newGcp)} { }

void File::createGi() {
    auto text = [this](const QString& key) {
        const auto it = gcp.params.find(key);
        return it == gcp.params.end() ? QString{} : it->second.toString();
    };
    const QString strategy = text(Creator::Strategy);
    if(const auto view = bricks(text(Creator::View)); view && !view->empty())
        createGiFrom(*view);
    else if(toolType() == Tool::Laser)
        createGiFrom({Brick::Trace, Brick::Paths, Brick::RapidsAll});
    else if(strategy == u"pocket")
        createGiPocket();
    else if(strategy == u"raster")
        createGiRaster();
    else
        createGiProfile();
    itemGroup()->setVisible(true);
}

} // namespace Toolpath
