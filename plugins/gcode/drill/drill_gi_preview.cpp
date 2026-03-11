/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2025                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2025                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "drill_gi_preview.h"
#include "utils.h"

namespace Drilling {
namespace Gi {
Preview::Preview(Curve&& path, double diameter, int toolId, Row& row, const Curves& draw_)
    : path_{std::move(path)}
    , row{row}
    , toolId_{toolId} {
    sourceDiameter_ = diameter;
    if(path_.size() > 1) {
        Timer<mS> t{__FUNCTION__};
        for(auto&& path_: Inflate(Curves{path_}, sourceDiameter_ * uScale, JoinType::Round, EndType::Round, uScale)
            /*offset(path_, sourceDiameter_)*/)
            sourceCurve_.addPolygon(~path_);
    } else {
        for(auto&& path_: draw_)
            sourceCurve_.addPolygon(~path_);
        //        setPos(hv_.front());
    }
    row.items.emplace_back(this);
    update();
}

void Preview::updateTool() {
    if(toolId() > -1) {
        colorState |= Tool;
        if(path_.size() > 1)
            toolCurve_ = [this](const QPolygonF& val) {
                QPainterCurve painterCurve;
                auto& tool(App::toolHolder().tool(toolId()));
                const double diameter = tool.getDiameter(tool.getDepth());
                const double lineKoeff = diameter * 0.7;
                for(Curve& path_: Inflate(Curves{path_}, diameter * uScale, JoinType::Round, EndType::Round, uScale)) {
                    path_.push_back(path_.front());
                    painterCurve.addPolygon(~path_);
                }
                QPolygonF path_(val);
                if(path_.size()) {
                    for(QPointF point: path_) {
                        painterCurve.moveTo(point - QPointF(0.0, lineKoeff));
                        painterCurve.lineTo(point + QPointF(0.0, lineKoeff));
                        painterCurve.moveTo(point - QPointF(lineKoeff, 0.0));
                        painterCurve.lineTo(point + QPointF(lineKoeff, 0.0));
                    }
                    painterCurve.addPolygon(path_);
                }
                return painterCurve;
            }(~path_);
        else
            toolCurve_ = [this](const QPointF& val) {
                QPainterCurve painterCurve;
                auto& tool(App::toolHolder().tool(toolId()));
                const double diameter = tool.getDiameter(tool.getDepth());
                const double lineKoeff = diameter * 0.7;
                painterCurve.moveTo(-QPointF(0.0, lineKoeff));
                painterCurve.lineTo(+QPointF(0.0, lineKoeff));
                painterCurve.moveTo(-QPointF(lineKoeff, 0.0));
                painterCurve.lineTo(+QPointF(lineKoeff, 0.0));
                painterCurve.addEllipse({}, diameter * .5, diameter * .5);
                return painterCurve.translated(val);
            }(~path_.front());
    } else {
        colorState &= ~Tool;
        toolCurve_ = {};
    }
    changeColor();
}

Curves Preview::curves() const {
    if(path_.size() > 1)
        return {path_};
    else
        return ~sourceCurve_.toSubpathPolygons();
}

bool Preview::fit(double depth) const {
    const auto diameter = App::toolHolder().tool(toolId()).getDiameter(depth);
    return sourceDiameter_ > diameter && !qFuzzyCompare(sourceDiameter_, diameter);
}

int Preview::toolId() const {
    return toolId_ < 0 ? row.toolId : toolId_;
}

// Curves Preview::offset(const Curve& path_, double offset) {
////    ClipperOffset cOffset;
////    // cpOffset.AddCurve(path_, JoinType::Round, EndType::Round);
////    cOffset.AddCurve(path_, JoinType::Round, EndType::Round);
////    Curves retCurves = cOffset.Execute(offset * uScale);
////    for (Curve& path_ : retCurves)
////        path_.push_back(path_.front());
////    qDebug() << __FUNCTION__ << retCurves.size();
////    ReverseCurves(retCurves);
//    return {}/*retCurves*/;
//}

int Preview::type() const { return int(::Gi::Type::Preview) + (path_.size() > 1); }

bool Preview::isSlot() const { return path_.size() > 1; }

Curves Preview::offset() const {
    return ~sourceCurve_.toSubpathPolygons(); /*Inflate(Curves {hv_}, sourceDiameter_ * uScale, JoinType::Round, EndType::Round, uScale);*/
}

}

} // namespace Drilling::Gi
