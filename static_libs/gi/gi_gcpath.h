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
namespace GCode {
class File;
}

namespace Gi {

class GcPath final : public Item {
public:
    // GcPath(Path path, AbstractFile* file = nullptr);
    // GcPath(Paths paths, AbstractFile* file = nullptr);
    GcPath(Geo::Polylines curves, AbstractFile* file = nullptr);
    ~GcPath() override = default;
    QRectF boundingRect() const override;
    void paintGeometry(QPainter* painter, const RenderState& st) override;
    int type() const override;
    Geo::Polylines curves(int alternate = {}) const override;

private:
    QPainterPath arrows_;

protected:
    void updateColors() override { }
};
} // namespace Gi
