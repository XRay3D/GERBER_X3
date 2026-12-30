/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 13, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include "gi.h"
#include "tool.h"

namespace Gi {

class Drill final : public Item {
    using Item::update;

public:
    Drill(const Geo::Polyline& path, double diameter, AbstractFile* file, Tool::ID toolId);
    ~Drill() override { }

    // QGraphicsItem interface
    void paintGeometry(QPainter* painter, const RenderState& st) override;
    int type() const override { return int(Type::Drill); }

    // Item interface
    // Paths paths(int alternate = {}) const override;
    void updateColors() override;

    bool isSlot() const;
    double diameter() const { return diameter_; }
    void setDiameter(double diameter);
    void updatePath(const Geo::Polyline& path, double diameter);

    Tool::ID toolId() const { return toolId_; }
    void setToolId(Tool::ID newToolId);

private:
    void create();
    double diameter_{};
    Geo::Polyline path_; // ось: точка у отверстия, проход у паза
    Tool::ID toolId_ = Tool::ID::Null;
};

} // namespace Gi
