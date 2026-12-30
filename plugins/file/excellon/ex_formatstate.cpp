/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "ex_file.h"
#include "ex_parser.h"
#include "ex_types.h"

namespace Excellon {

static QPointF toPoint(const State::Pos& raw, const State& state) {
    auto parse = [&](const QString& x, const QString& y) {
        return QPointF{Parser::parseNumber(x, state), Parser::parseNumber(y, state)};
    };
    QPointF point = parse(raw.x, raw.y);
    for(const State::Step& step: raw.steps)
        point += parse(step.x, step.y) * step.count;
    return point;
}

void State::updatePos() {
    pos = toPoint(rawPos, *this);
    rebuildPath();
}

void State::rebuildPath() {
    // Проекты прежних версий хранили лишь концы маршрута. Восстановить по ним
    // середину нельзя -- такой путь остаётся каким был.
    if(const bool hasArc = r::any_of(rawPosList, &Pos::arc); !hasArc && rawPosList.size() != std::ssize(path))
        return;

    path.clear();
    for(const Pos& raw: rawPosList)
        if(raw.arc)
            Parser::arcTo(path, toPoint(raw, *this), Parser::parseNumber(raw.a, *this), static_cast<GCode>(raw.arc));
        else
            path.emplace_back(toPoint(raw, *this));
}

double State::currentToolDiameter() const {
    return format->file->tool(toolId);
}

} // namespace Excellon
