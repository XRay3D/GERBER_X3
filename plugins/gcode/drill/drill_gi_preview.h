#pragma once

#include "drill_form.h"
#include "drill_model.h"
#include "gi_preview.h"

namespace Drilling {

namespace Gi {

class Preview final : public ::Gi::AbstractPreview {
    Curve path_;
    Row& row;
    int toolId_{-1};

public:
    explicit Preview(Curve&& hv, double diameter, int toolId, Row& row, const Curves& draw_ = {});

    // AbstractPreview interface
    void updateTool() override;
    Curves curves() const override;
    bool fit(double depth) const override;

    // AbstractDrillPrGI interface
    int toolId() const override;

    // QGraphicsItem interface
    int type() const override;
    bool isSlot() const;

    Curves offset() const;
    QPointF pos() const { return ~path_.front(); }; // NOTE shadow base class pos func
    Curve hv() const { return path_; };              // NOTE shadow base class pos func

    // private:
    //     static Curves offset(const Curve& path, double offset);
};
}

} // namespace Drilling::Gi
