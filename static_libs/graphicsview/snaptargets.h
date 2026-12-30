/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 30, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "geo/polyline.h"

#include <optional>
#include <unordered_map>

namespace Gi {
class Item;
}

// К чему липнет курсор: вершины и границы элементов, выделенных к началу
// рисования. Контуры снимаются с элементов один раз -- искать среди них
// приходится на каждое движение мыши.
class SnapTargets {
    struct Line {
        QRectF bounds;
        Geo::Polyline curve;
    };
    std::unordered_map<const Gi::Item*, std::vector<Line>> items_;

public:
    struct Hit {
        QPointF point;
        bool vertex; // вершина или центр окружности, иначе -- место на границе
    };

    void add(const std::vector<Gi::Item*>& items);
    void forget(const Gi::Item* item) { items_.erase(item); }
    void refresh(); // элементы могли измениться
    void clear() { items_.clear(); }

    // Ближайшая точка не дальше radius. Вершина важнее границы: до границы у
    // вершины всегда не дальше, чем до неё самой.
    std::optional<Hit> find(QPointF pos, double radius) const;
};
