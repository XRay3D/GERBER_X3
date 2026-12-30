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

#include "abstract_file.h"
#include "step_types.h"

namespace Step {

struct Model;

class[[= Serial::name("Step")]] File : public AbstractFile {
    friend class Plugin;

public:
    File();
    ~File() override = default;

    // Виды и отверстия тел, отмеченных в bodies; bodies -- по одному на каждое
    // тело модели. progress -- доля сделанного, 0…1.
    void build(const Model& model, Bodies bodies, const std::function<void(double)>& progress);

    const Layers& layers() const { return layers_; }
    const Bodies& bodies() const { return bodies_; }

    // Правка одного слоя -- из дерева и из команд.
    void setLayerVisible(const QString& name, bool visible);
    void setLayerItemsType(const QString& name, ItemsType type);
    void setLayerColor(const QString& name, const QColor& color);
    // Сторона -- у вида целиком, чей бы слой ни назвали.
    void setLayerSide(const QString& name, Side side);
    // Обновляет строки файла в дереве, вложенные в том числе.
    void rowsChanged();

    // AbstractFile interface
    void serialize(Serial::Writer& sb) const override { Serial::writeInto(sb, *this); }
    void initFrom(AbstractFile* file) override;
    FileTree::Node* node() override;
    uint32_t type() const override { return STEP; }
    void createGi() override;
    void setItemType(int type) override;
    void setSide(Side side) override; // у всех видов разом
    Side sideOf(const Gi::Item& item) const override;
    bool isVisible() const override { return visible_; }
    void setVisible(bool visible) override;
    bool backgroundDisposal() const override { return true; }
    std::vector<Geo::Polygon> keepOut(bool ignoreCopper) const override;
    Stock stock() const override;
    std::vector<GraphicObject> getDataForGC(std::span<Criteria> criterias, GCType gcType, bool test = {}) const override;
    QIcon icon() const override { return QIcon::fromTheme(u"crosshairs"_s); }

protected:
    Geo::Polygons merge() const override;
    QTransform groupTransform(size_t group) const override;

private:
    void sidesChanged();

    double modelHeight_{}; // отмеченных тел, мм
    Bodies bodies_;
    Layers layers_;
};

} // namespace Step
