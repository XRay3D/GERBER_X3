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

#include "model3d.h"
#include "md5.h"
#include "plugintypes.h"
#include "serial.h"
#include "utils.h"

#include <QColor>
#include <QCoreApplication>
#include <QTransform>

#include <limits>
#include <mutex>

namespace Gi {
class Group;
}

namespace Step {

constexpr auto STEP = md5::hash32("Step");

// Контекст перевода у всего модуля один.
struct StepObj {
    Q_DECLARE_TR_FUNCTIONS(Step)
};

constexpr double NoDepth = std::numeric_limits<double>::quiet_NaN();

// Что показывать у слоя; порядок -- как у первых видов прочих файлов.
enum class ItemsType {
    Normal, // заливка
    Paths,  // контуры
    Both
};

struct Line {
    double depth{NoDepth};
    Geo::Polyline path;
};

// Отверстие, доступное с этой стороны.
struct Hole {
    QPointF pos;
    double diameter{};
    double depth{}; // от поверхности, где считается ноль
    bool through{};
    HoleThread thread;
};

// Слой -- вид модели с одной стороны либо площадка или эскиз этого вида.
struct Layer {
    QString parent; // вид, которому принадлежит площадка или эскиз
    bool sketch{}; // эскиз: одни линии, показывают их отдельно от площадок
    double depth{NoDepth};
    Geo::Polygons region;
    Geo::Polygons pits; // места внутри площадки, где под ней только глубже
    std::vector<Line> lines; // видимые контуры или эскиз; у площадки контуры дают границы региона
    std::vector<Hole> holes;
    ItemsType itemsType{ItemsType::Normal};
    bool visible{true};
    Side side{Top}; // с какой стороны обрабатывают; одна у вида и всего, что под ним
    QColor fillColor, lineColor; // на них смотрят элементы сцены

    // Геометрия слоя -- как её видно с этой стороны. Вид «Низ» лежит на поле, как
    // нижний слой платы, -- на просвет: УП потом зеркалится обратно.
    QTransform laid() const { return side == Bottom ? QTransform::fromScale(-1.0, 1.0) : QTransform{}; }

    [[= Serial::skip]] Gi::Group* fill{};
    [[= Serial::skip]] Gi::Group* contours{};

    QColor color() const { return itemsType == ItemsType::Normal ? fillColor : lineColor; }
    void setColor(const QColor& color);
    // Показать группы по типу; shown -- виден ли сам файл.
    void apply(bool shown);
};

using Layers = std::map<QString, Layer>;

// Тело сборки, как его назвал файл, и входит ли оно в модель.
struct Body {
    QString name;
    bool on{true};
    bool operator==(const Body&) const = default;
};
using Bodies = std::vector<Body>;

// Имена для показа: безымянному -- номер, тёзкам -- номер в скобках.
QStringList displayNames(const Bodies& bodies);

struct SettingsData {
    uint8_t views{M3d::AllViews}; // битовая маска M3d::viewBit
    // От какой высоты модели считать глубину вида сверху.
    enum DepthZero : uint8_t {
        ZeroHighest, // самая высокая точка
        ZeroModel,   // Z = 0 модели
    };
    uint8_t depthZero{ZeroHighest};
};

// Меняет настройки окно, а читает разбор в своём потоке: наружу -- только копия.
class Settings {
    static inline std::mutex mutex_;
    static inline SettingsData data_;

protected:
    static void setData(SettingsData data) {
        std::lock_guard lock{mutex_};
        data_ = data;
    }

public:
    static SettingsData data() {
        std::lock_guard lock{mutex_};
        return data_;
    }
};

} // namespace Step
