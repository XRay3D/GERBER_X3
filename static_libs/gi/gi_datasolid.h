/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  August 11, 2026                                                 *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once
#include "gi.h"

#include <memory>

namespace Gerber {
class File;
}

namespace Gi {

class DataFill final : public Item {

public:
    explicit DataFill(Geo::Polygons curves, AbstractFile* file);

    ~DataFill() override = default;

    // QGraphicsItem interface
    void paintGeometry(QPainter* painter, const RenderState& st) override;
    int type() const override;
    // Item interface
    void redraw() override;

    // Geo::Polygons& getCurvess();
    void setCurves(Geo::Polylines paths, int alternate = {}) override;
    Geo::Polygons region() const override;
    // Тот же регион в координатах самого элемента, без поворота и сдвига файла:
    // так его правят булевы операции, не пропуская через double.
    const Geo::Polygons& localRegion() const { return region_; }
    void setLocalRegion(Geo::Polygons region);

    // Ямы -- места в отверстиях заливки, где материала выше её глубины нет. Одни
    // на все заливки слоя. В свойстве элемента, а не полем: модуль, собранный
    // отдельно, работает и с программой, которая о ямах ещё не знает.
    using Pits = std::shared_ptr<const Geo::Polygons>;
    void setPits(const Pits& pits) { setData(PitsKey, QVariant::fromValue(pits)); }
    // region() без отверстий-ям: так обрабатывают площадку на своей глубине.
    // Отверстие, в котором материал торчит выше, остаётся.
    Geo::Polygons regionOverPits() const;

    // Item interface
    void updateColors() override;

private:
    static constexpr int PitsKey = 0x50697473; // "Pits"
    // Заливка -- единственный элемент, у которого вложенность известна точно:
    // она пришла из файла разобранным регионом. Плоские контуры (curves_) её
    // теряют, поэтому регион хранится отдельно, а не выводится из них.
    Geo::Polygons region_;
};
} // namespace Gi
