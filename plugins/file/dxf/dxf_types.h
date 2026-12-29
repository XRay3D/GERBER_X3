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

#include "dxf_model3d.h"
#include "entities/dxf_graphicobject.h"
#include "md5.h"
#include "serial.h"
#include "utils.h" // using namespace Qt::Literals

#include <QColor>
#include <QVariant>

#include <map>
#include <memory>
#include <mutex>
#include <numbers>
#include <vector>

namespace Dxf {

constexpr auto DXF = md5::hash32("Dxf");

class DxfObj : public QObject {
    Q_OBJECT
public:
    DxfObj() { }
    virtual ~DxfObj() { }
};

enum class ItemsType {
    Null = -1,
    Normal,
    Paths,
    Both
};

struct Color : QColor {
    constexpr Color(double r, double g, double b)
        : QColor{
              static_cast<int>(r * 255),
              static_cast<int>(g * 255),
              static_cast<int>(b * 255),
          } { }
};

extern const Color dxfColors[];
// Цвет по номеру ACI. Отрицательный -- тот же цвет у выключенного слоя.
QColor dxfColor(int number);

class Layer;
struct AbstractTable;
struct Block;
struct SectionParser;
struct Style;

using GraphicObjects = std::vector<DxfGo>;
using EntitiesUP = std::vector<std::shared_ptr<Entity>>;
using Entities = std::vector<Entity*>;

using Blocks = std::map<QString, Block*>;
using HeaderData = std::map<QString, std::map<int, QVariant>>;
using Layers = std::map<QString, Layer*>;
using Sections = std::map<int, SectionParser*>;
using Styles = std::map<QString, Style*>;
using Tables = std::map<int, std::vector<std::unique_ptr<AbstractTable>>>;

struct SettingsData {
    QString defaultFont{u"Arial"_s};
    bool boldFont{};
    bool italicFont{};
    bool overrideFonts{};
    // Битовая маска видов (Dxf::viewBit), для которых строятся проекционные слои.
    uint8_t views{AllViews};
    // Как рисовать POINT: крестиком (открытый путь) или залитым кружком
    // (штамп -- годится и для сверловки).
    enum PointStyle : uint8_t {
        PointCross,
        PointDot,
    };
    uint8_t pointStyle{PointCross};
    // От какой высоты чертежа считать глубину объектов.
    enum DepthZero : uint8_t {
        ZeroHighest, // самая высокая точка
        ZeroDrawing, // Z = 0 чертежа
    };
    uint8_t depthZero{ZeroHighest};
};

// Меняет настройки окно, а читает разбор в своём потоке. Поэтому наружу отдаётся
// только копия целиком: File берёт её при создании, и чертёж от начала до конца
// разбирается с одними и теми же настройками.
class Settings {
    static inline std::mutex mutex_;
    static inline SettingsData data_;

protected:
    static void setData(SettingsData&& data) {
        std::lock_guard lock{mutex_};
        data_ = std::move(data);
    }

public:
    static SettingsData data() {
        std::lock_guard lock{mutex_};
        return data_;
    }
};

} // namespace Dxf

// Адаптеры полиморфных членов File объявлены ЗДЕСЬ, а не рядом со своими
// классами: File::serialize инстанцирует движок прямо в dxf_file.h, и к тому
// месту специализация должна быть уже видна, иначе Serial::write уходит в общую
// ветку и падает static_assert'ом на указателе.

// Слои живут в File по указателю (Dxf::Layers -- map<QString, Layer*>): писать
// разыменованный объект, а при чтении заводить новый слой, привязанный к
// текущему файлу (крюк File::crutch, как у апертур Gerber).
// Тела в dxf_layer.cpp.
template <>
struct Serial::Adapter<Dxf::Layer*> {
    static void write(Writer& sb, Dxf::Layer* const& layer);
    static simdjson::error_code read(simdjson::ondemand::value& val, Dxf::Layer*& layer);
};

// Полиморфные сущности: {"type":<Entity::Type>, <поля flatten>}. Тип числовой --
// именно значение и есть ключ фабрики createEntity; поля пишет рефлексия по
// КОНКРЕТНОМУ классу, отсюда switch-диспетчер в dxf_entity.cpp -- двойник
// createEntity. Тела там же.
template <>
struct Serial::Adapter<std::shared_ptr<Dxf::Entity>> {
    static void write(Writer& sb, const std::shared_ptr<Dxf::Entity>& entity);
    static simdjson::error_code read(simdjson::ondemand::value& val, std::shared_ptr<Dxf::Entity>& entity);
};

// Значения секции HEADER после загрузки нужны только окну просмотра, а оно
// показывает их строкой (см. TreeWidget в dxf_node.cpp), -- строкой они и
// хранятся, без исходного типа кода группы.
template <>
struct Serial::Adapter<QVariant> {
    static void write(Writer& sb, const QVariant& v) {
        Serial::Adapter<QString>::write(sb, v.toString());
    }
    static simdjson::error_code read(simdjson::ondemand::value& val, QVariant& v) {
        QString s;
        if(auto err = Serial::Adapter<QString>::read(val, s); err) return err;
        return v = s, simdjson::SUCCESS;
    }
};
