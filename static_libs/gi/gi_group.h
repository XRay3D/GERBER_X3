/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2025                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include "gi.h"

namespace Gi {

class Group : public std::vector<std::unique_ptr<Item>> {
public:
    // ~Group();
    void push_back(Item* item);
    void setVisible(bool visible);
    void setSelected(const std::vector<int>& ids);
    bool isVisible() const { return visible_; }
    void addToScene(QGraphicsScene* scene = nullptr);
    QColor brushColor() const { return brushColor_; }
    QPen pen() const { return pen_; }
    void setBrushColor(const QColor& color);
    void setPen(const QPen& pen);
    void setBrushColorP(QColor* col);
    void setPenColor(QColor* col);
    void setZValue(double z);
    void setPos(QPointF offset);

private:
    bool visible_{};
    QPen pen_;
    QColor brushColor_;
};

} // namespace Gi
