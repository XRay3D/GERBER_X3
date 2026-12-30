/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License:                                                                     *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

// https://help.autodesk.com/view/OARX/2020/RUS/?guid=GUID-235B22E0-A567-4CF6-92D3-38A2306D73F3
#include "abstract_file.h"
#include "dxf_block.h"
#include "dxf_codedata.h"
#include "dxf_model3d.h"
#include "dxf_types.h"
#include "gi_group.h"

#include <QDebug>
#include <QFile>
#include <QObject>
#include <QTextStream>
#include <QVector>
#include <algorithm>
#include <forward_list>

namespace Dxf {

class Layer;
class LayerModel;
class NodeLayer;
struct SectionParser;

class[[= Serial::name("Dxf")]] File : public AbstractFile {
    friend class LayerModel;
    friend class NodeLayer;
    friend class Plugin;
    friend struct SectionENTITIES;
    // NOTE use private crutch
    friend struct Serial::Adapter<Dxf::Layer*>;

public:
    explicit File();
    ~File();
    Layer* layer(const QString& name);
    HeaderData& header() { return header_; }

    const Layers& layers() const { return layers_; }
    Layers& layers() { return layers_; }

    Blocks& blocks() { return blocks_; }
    Styles& styles() { return styles_; }
    EntitiesUP& entities() { return entities_; }

    void setItemType(int type) override;
    int itemsType() const override;

    // Правка одного слоя -- из дерева и из окна слоёв; обновляет и то и другое.
    void setLayerVisible(const QString& name, bool visible);
    void setLayerItemsType(const QString& name, ItemsType type);
    // Обновляет строки слоёв в дереве, вложенные площадки в том числе.
    void layersChanged();

    // Настройки на момент создания файла -- одни на весь его разбор.
    const SettingsData& settings() const { return settings_; }

    M3d::Model& mesh() { return mesh_; }
    // Создаёт по слою на каждый включённый в настройках вид: силуэт 3D-модели с
    // этой стороны и её видимые контуры, -- и под ним по слою на каждую глубину,
    // где есть площадка. Вызывается один раз после разбора файла; при загрузке
    // проекта слои приходят уже готовыми из потока.
    void createProjectionLayers();
    // Единицы чертежа ($INSUNITS) -> миллиметры. Множитель и пересчёт всей
    // готовой графики; вызывается один раз после разбора, проект хранит уже
    // миллиметры.
    double unitsToMm() const;
    void applyUnits();
    // Глубина плоских объектов по их высоте Z; ноль -- из настроек. Чертёж, в
    // котором всё лежит на одной высоте, глубин не получает.
    void assignDepths();

private:
    // Разбор владеет секциями, блоками и стилями лишь пока идёт сам разбор:
    // всё, что нужно дальше, уже разложено по слоям. Сетка 3D тоже транзиент --
    // createProjectionLayers превращает её в слои и очищает.
    [[= Serial::skip]] Sections sections_;
    [[= Serial::skip]] M3d::Model mesh_;
    [[= Serial::skip]] Blocks blocks_;
    [[= Serial::skip]] Styles styles_;
    [[= Serial::skip]] SettingsData settings_{Settings::data()};

    // Высота, от которой считается глубина плоских объектов и вида сверху.
    [[= Serial::skip]] double zero_{};

    double modelHeight_{}; // высота 3D-модели, мм; 0 -- модели в чертеже нет
    HeaderData header_;
    Layers layers_;
    EntitiesUP entities_;

    mutable std::map<QString, bool> layersVisible_;

    // Слой при чтении цепляется к текущему файлу — крюк ДО чтения полей.
    static inline File* crutch;

    enum Group {
        CopperGroup,
        CutoffGroup,
    };
    const Geo::Polygons& groupedPaths(Group group = CopperGroup, bool fl = false);

    // AbstractFile interface
public:
    void serialize(Serial::Writer& sb) const override { Serial::writeInto(sb, *this); }
    // Свёрнутый файл держит видимость слоёв в layersVisible_; у развёрнутого она
    // живёт в самих слоях, и снять её надо до записи.
    void preSave() const;
    void preLoad() { crutch = this; }

    void initFrom(AbstractFile* file) override;
    FileTree::Node* node() override;
    uint32_t type() const override;
    void createGi() override;
    bool isVisible() const override;
    void setVisible(bool visible) override;
    std::vector<Geo::Polygon> keepOut(bool ignoreCopper) const override;
    Stock stock() const override;
    std::vector<GraphicObject> getDataForGC(std::span<Criteria> criterias, GCType gcType, bool test = {}) const override;
    QIcon icon() const override { return QIcon::fromTheme(u"crosshairs"_s); }

protected:
    Geo::Polygons merge() const override;
};

} // namespace Dxf
