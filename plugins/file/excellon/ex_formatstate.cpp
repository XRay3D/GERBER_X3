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

void State::updatePos() {
    auto toPoint = [this](const Pos& raw) {
        QPointF point{Parser::parseNumber(raw.x, *this), Parser::parseNumber(raw.y, *this)};
        for(const Step& step: raw.steps)
            point += QPointF{Parser::parseNumber(step.x, *this), Parser::parseNumber(step.y, *this)} * step.count;
        return point;
    };

    pos = toPoint(rawPos);

    // Проекты прежних версий хранили лишь концы маршрута. Восстановить по ним
    // середину нельзя -- такой путь остаётся каким был.
    if(const bool hasArc = r::any_of(rawPosList, &Pos::arc); !hasArc && rawPosList.size() != path.size())
        return;

    path.clear();
    for(const Pos& raw: rawPosList)
        if(raw.arc)
            Parser::arcTo(path, toPoint(raw), Parser::parseNumber(raw.a, *this), static_cast<GCode>(raw.arc));
        else
            path.append(toPoint(raw));
}

double State::currentToolDiameter() const {
    return format->file->tool(toolId);
}

} // namespace Excellon
