/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include "geo/geo_json.h"
#include "geo/polygon.h"
#include "md5.h"
#include "plugintypes.h"
#include "serial.h"

#include "gc_post.h"
#include "gc_skew.h"
#include "tool.h"

#include <QColor>
#include <QDebug>
#include <QMap>
#include <QTransform>
#include <QVariant>
#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <variant>

constexpr auto G_CODE = "GCode"_hash32;
constexpr auto GC_DBG_FILE = "GCDbgFile"_hash32;

namespace GCode {

// Координата в УП -- ЦЕЛОЕ число единиц вывода, а не double и не текст.
//
// Единица -- Geo::exitWeldTolerance, тот самый допуск, на котором точная
// геометрия считает две точки одной. Мельче писать нечего (для домена этой
// разницы нет), грубее нельзя (разница есть, а в тексте её не видно -- и
// целый ход пропадает молча). Один и тот же порог с обеих сторон -- это и
// значит, что сетка вывода и сетка геометрии совпадают.
//
// Тип -- int: при шаге 0.1 мкм это +-214 метра, чего станку хватит с любым
// запасом, а габарит УП, в него не влезающий, ловится заранее (fitsOutput).
using Units = int;

inline constexpr Units unitsPerMm = static_cast<Units>(1.0 / Geo::exitWeldTolerance + 0.5);
static_assert(unitsPerMm >= 10 && 1.0 / unitsPerMm == Geo::exitWeldTolerance,
    "единица вывода должна быть ровно допуском сварки и степенью десяти");

// Число дробных знаков, которые несёт единица, -- ими и печатается число.
inline constexpr int unitDecimals = [] {
    int decimals{};
    for(Units units = unitsPerMm; units > 1; units /= 10) ++decimals;
    return decimals;
}();

inline Units toUnits(double mm) { return static_cast<Units>(std::llround(mm * unitsPerMm)); }
inline double fromUnits(Units units) { return static_cast<double>(units) / unitsPerMm; }

// Влезет ли габарит в вывод. Проверяется ДО счёта: координата, не влезшая в
// Units, переполнилась бы молча и уехала на другой конец стола.
inline bool fitsOutput(const QRectF& rect) {
    constexpr double limit = std::numeric_limits<Units>::max() / static_cast<double>(unitsPerMm);
    for(double value: {rect.left(), rect.right(), rect.top(), rect.bottom()})
        if(!(std::abs(value) < limit)) return false; // NaN сюда же
    return true;
}

// enum GCodeType : int {
// Null = -1,

// Profile = 100, // FileType::GCode
// Pocket,
// Raster,
// Hatching,
// Voronoi,
// Thermal,
// Drill,
// LaserHLDI,

// GCodeProperties = 199,
//};

enum Code {
    GNull = -1,
    G00 = 0,
    G01 = 1,
    G02 = 2, // cw
    G03 = 3, // ccw
};

enum SideOfMilling {
    On,
    Outer,
    Inner,
};

enum Direction {
    Climb,
    Conventional
};

enum class Grouping {
    Copper,
    Cutoff,
};

using UsedItems = std::map<std::vector<int32_t>, std::vector<int32_t>>;

// QString -- последним: проекты, записанные до него, читаются как прежде.
using V = std::variant<qsizetype, double, UsedItems, QString>;

struct Variant : V {
    using V::V;

    qsizetype toInt() const {
        return std::visit([](auto&& val) -> qsizetype {
            using T = std::decay_t<decltype(val)>;
            if constexpr(!std::is_arithmetic_v<T>)
                return qsizetype{};
            else
                return qsizetype(val);
        },
            static_cast<const V&>(*this));
    }

    size_t toUInt() const {
        return std::visit([](auto&& val) -> size_t {
            using T = std::decay_t<decltype(val)>;
            if constexpr(!std::is_arithmetic_v<T>)
                return size_t{};
            else
                return size_t(val);
        },
            static_cast<const V&>(*this));
    }

    bool toBool() const {
        return std::visit([](auto&& val) -> bool {
            using T = std::decay_t<decltype(val)>;
            if constexpr(!std::is_arithmetic_v<T>)
                return bool{};
            else
                return bool(val);
        },
            static_cast<const V&>(*this));
    }

    double toDouble() const {
        return std::visit([](auto&& val) -> double {
            using T = std::decay_t<decltype(val)>;
            if constexpr(!std::is_arithmetic_v<T>)
                return {};
            else
                return double(val);
        },
            static_cast<const V&>(*this));
    }

    // Строка как есть, число -- текстом; у UsedItems текста нет.
    QString toString() const {
        return std::visit([](auto&& val) -> QString {
            using T = std::decay_t<decltype(val)>;
            if constexpr(std::is_same_v<T, QString>)
                return val;
            else if constexpr(std::is_arithmetic_v<T>)
                return QString::number(val);
            else
                return {};
        },
            static_cast<const V&>(*this));
    }
    bool isString() const { return std::holds_alternative<QString>(*this); }

    template <class T>
        requires std::is_enum_v<T>
    operator T() const { return static_cast<T>(toInt()); }

    template <std::unsigned_integral T>
    operator T() const { return static_cast<T>(toUInt()); }

    template <std::integral T>
    operator T() const { return static_cast<T>(toInt()); }

    template <std::floating_point T>
    operator T() const { return static_cast<T>(toDouble()); }

    template <class T>
    void setValue(T&& val) { *this = std::forward<T>(val); }

    template <class T>
    decltype(auto) value() const { return std::get<std::decay_t<T>>(*this); }
};

struct Params {
public:
    // Parameter keys are names, not an enum: each plugin can add its own
    // (see e.g. Profile::Creator::BridgeLen) without needing a shared numeric
    // range to avoid collisions, and a serialized/dumped Params reads as text.
    static inline const QString Convent = u"Convent"_s;
    static inline const QString Depth = u"Depth"_s;
    // Глубину дало «Авто»: в GrItems всё выделенное, и правка вернёт «Авто».
    // Значение -- хвост имени файла («_2.5mm»), пустой у единственной глубины.
    static inline const QString DepthAuto = u"DepthAuto"_s;
    static inline const QString GrItems = u"GrItems"_s;
    static inline const QString MultiToolIndex = u"MultiToolIndex"_s; // need for Pocket
    static inline const QString NotTile = u"NotTile"_s;               // не раскладывать если даже раскладка включена
    static inline const QString Side = u"Side"_s;
    static inline const QString FileSide = u"FileSide"_s;
    static inline const QString LeftHand = u"LeftHand"_s; // need for Threading
    static inline const QString Circle = u"Circle"_s;     // need for Threading
    static inline const QString Chamfer = u"Chamfer"_s;   // need for Threading
    static inline const QString Starts = u"Starts"_s;     // need for Threading
    // Сверловка: toolPathss -- пути фрезы по пазам, а не центры отверстий.
    static inline const QString SlotMilling = u"SlotMilling"_s;
    // Спиральное врезание. Ключ общий, а не плагинный: читает его
    // File::saveMillingProfile, который живёт здесь же, в общем слое.
    static inline const QString SpiralRamp = u"SpiralRamp"_s;
    // Чистовой проход по стенкам: припуск, мм, и чем его снимать (FinishPass).
    // Без FinishMode чистового нет: в прежних проектах один припуск означал
    // второй проход профиля, и он лежит среди обычных групп.
    static inline const QString Allowance = u"Allowance"_s;
    static inline const QString FinishMode = u"FinishMode"_s;
    // С какой группы toolPathss начинается чистовой; ставит Creator.
    static inline const QString FinishFrom = u"FinishFrom"_s;

    enum FinishPass : int {
        FullFlute,   // на всю режущую кромку
        FinishSteps, // шагами, как черновой
    };

    Params() {
        if(!params.contains(MultiToolIndex)) params[MultiToolIndex] = 0;
    }

    Params(const Tool& tool, double depth)
        : Params{} {
        tools.emplace_back(tool);
        params[Params::Depth] = depth;
    }

    // Params(const Tool& tool, double depth, Paths&& toolPaths)
    //     : Params{tool, depth} {
    //     toolPathss /*supportCurvess*/.emplace_back(toCurves(toolPaths));
    // }

    Params(const Tool& tool, double depth, Geo::Polylines&& toolPaths)
        : Params{tool, depth} {
        toolPathss.emplace_back(std::move(toolPaths));
    }

    std::vector<Tool> tools;
    std::map<QString, Variant> params;

    // GCodeType gcType = Null;
    [[= Serial::skip]] mutable int fileId = -1;
    // QColor color;

    // toolPathss и openCurves сохраняются наравне с исходной геометрией. Без них
    // у загруженной из проекта УП regenerate() вычищает текст до заголовка с
    // концовкой: генератор берёт траекторию именно из toolPathss. А regenerate()
    // зовётся не только из save(), но и при смене стороны платы в дереве -- то
    // есть УП молча превращалась в пустую от одного щелчка по «Сторона».
    explicit operator bool() const {
        return !openCurves.empty() || !closedCurves.empty();
    }

    // Индекс приходит и из файла проекта -- за границы не выходим.
    qsizetype toolIndex() const {
        const qsizetype last = std::ssize(tools) - 1;
        return std::clamp<qsizetype>(params.at(MultiToolIndex).toInt(), 0, std::max<qsizetype>(last, 0));
    }
    const Tool& tool() const { return tools.at(toolIndex()); }

    SideOfMilling side() const { return static_cast<SideOfMilling>(params.at(Side).toInt()); }
    bool convent() const { return params.at(Convent).toBool(); }
    // Глубина -- double: у V-фрезы диаметр зависит от неё и на долях мм.
    double getToolDiameter() const { return tool().getDiameter(getDepth()); }
    double getDepth() const { return params.at(Depth).toDouble(); }

    bool leftHand() const { return params.contains(LeftHand) && params.at(LeftHand).toBool(); }
    bool circle() const { return params.contains(Circle) && params.at(Circle).toBool(); }
    bool chamfer() const { return params.contains(Chamfer) && params.at(Chamfer).toBool(); }
    int starts() const { return params.contains(Starts) ? std::max(1, static_cast<int>(params.at(Starts).toInt())) : 1; }
    bool slotMilling() const { return params.contains(SlotMilling) && params.at(SlotMilling).toBool(); }
    bool finishing() const { return params.contains(FinishMode); }
    FinishPass finishPass() const { return finishing() ? static_cast<FinishPass>(params.at(FinishMode).toInt()) : FinishSteps; }
    double allowance() const { return params.contains(Allowance) ? params.at(Allowance).toDouble() : 0.0; }
    std::size_t finishFrom() const {
        return params.contains(FinishFrom) ? std::min(params.at(FinishFrom).toUInt(), toolPathss.size()) : toolPathss.size();
    }
    // Отсутствие ключа == спираль включена: проекты, сохранённые до её
    // появления, ведут себя как раньше.
    bool spiralRamp() const { return !params.contains(SpiralRamp) || params.at(SpiralRamp).toBool(); }

    // Надо ли развернуть контур, пришедший из точного домена, чтобы обход стал
    // тем, что просит пользователь.
    //
    // Geo::Polygons::contours() отдаёт канон: внешняя граница против часовой,
    // дырки по часовой -- то есть регион ВСЕГДА слева по ходу. Фрезеровать же
    // надо попутно или встречно, а это зависит ещё и от стороны: снаружи
    // детали попутный ход -- один обход, внутри -- обратный.
    //
    // Правило это для контуров, построенных ОТ ДЕТАЛИ (Profile::Creator::
    // orderContours). Петлям кармана оно не годится: те приходят границами
    // области, которую фреза выбирает, и сторону материала выражает уже сама
    // их ориентация -- см. Creator::stacking.
    //
    // Живёт здесь, а не в плагине, потому что от направления обхода зависят
    // вещи, которые ломаются МОЛЧА: подрезка углов
    // ищет внутренние стыки по 90 или 270 градусам, и стоит развернуть обход
    // в одном месте, забыв про другое, -- она просто перестаёт что-либо
    // находить, без единой жалобы.
    bool reversedTravel() const { return (side() == Outer) ^ convent(); }

    void setSide(SideOfMilling val) { params[Side] = val; }

    // Глубина в имени файла: у «Авто» их бывает несколько на программу.
    QString depthTag() const { return params.contains(DepthAuto) ? params.at(DepthAuto).toString() : QString{}; }
    // Плата снизу: вывод зеркалит программу по X (File::mirrorAndOffsetCurves).
    bool mirrored() const { return params.contains(FileSide) && params.at(FileSide).toInt() == Bottom; }
    void setConvent(bool val) { params[Convent] = val; }
    void setLeftHand(bool val) { params[LeftHand] = val; }
    void setCircle(bool val) { params[Circle] = val; }
    void setChamfer(bool val) { params[Chamfer] = val; }
    void setStarts(int val) { params[Starts] = val; }

    // Замкнутое -- регион в точном домене: над ним и идут булевы с офсетом.
    // Открытое -- просто набор линий, площади у них нет.
    Geo::Polygons closedCurves; // pocketAreaPaths
    Geo::Polylines openCurves;
    // Траектории -- наборы линий, сгруппированные по проходам, а не регионы.
    std::vector<Geo::Polylines> supportCurvess;
    std::vector<Geo::Polylines> toolPathss;
    // Медь, которую нельзя задеть (термобарьеры), в координатах файла, и
    // перенос её на плату. Нужна только на время расчёта.
    [[= Serial::skip]] std::vector<Geo::Polygon> keepOut;
    [[= Serial::skip]] QTransform keepOutTransform;

    const Geo::Polygons& pocketAreaCurves() const { return closedCurves; }
    void setPocketAreaCurves(Geo::Polygons&& arg) { closedCurves = std::move(arg); }

    auto feedRate() const -> double { return tool().feedRate(); }
    auto plungeRate() const -> double { return tool().plungeRate(); }
    auto spindleSpeed() const -> int { return tool().spindleSpeed(); }
    auto toolType() const -> int { return tool().type(); }
};

class Settings {
public:
    bool info_{true};
    bool sameFolder_{true};

    // Диалект станка -- пост scripts/posts/<postId_>.js; см. gc_post.h.
    QString postId_{u"generic"_s};
    QMap<QString, QString> scriptPaths_; // gcName -> JS script file path

    // Выход сверла между проходами. Здесь, а не в плагине: программу сверления
    // штифтов создаёт ядро (gi_point.cpp). Порядок -- как в списке на вкладке.
    enum DrillRetract : int {
        FullRetract,  // вывод над платой -- убрать стружку
        ShortRetract, // отскок в отверстии -- только сломать стружку
    };
    int drillRetract_{FullRetract};

    // Перекос осей. Сверлят и засвечивают нередко на разных станках, поэтому
    // порознь: фреза со сверлом -- одно, лазер -- другое.
    Skew millSkew_;
    Skew laserSkew_;
    const Skew& skew(bool laser) const { return laser ? laserSkew_ : millSkew_; }

    bool info() const { return info_; }
    bool sameFolder() const { return sameFolder_; }

    // Пост загружается лениво и перечитывается, если сменился id или файл.
    Post& post();
    QString fileExtension() { return post().extension(); }

    QString scriptPath(const QString& gcName) const { return scriptPaths_.value(gcName); }
    void setScriptPath(const QString& gcName, const QString& path) { scriptPaths_[gcName] = path; }

private:
    std::unique_ptr<Post> post_;
};

} // namespace GCode

// Variant — наследник std::variant: рефлексией не взять, поэтому Adapter.
// Объект с одним ключом-дискриминатором: {"i": целое} | {"f": число} |
// {"u": UsedItems массивом пар} | {"s": строка}. Явный тег вместо угадывания по виду
// значения — JSON размывает int и double (1 против 1.0).
template <>
struct Serial::Adapter<GCode::Variant> {
    static void write(Writer& sb, const GCode::Variant& var) {
        sb.start_object();
        switch(var.index()) {
        case 0:
            sb.append_raw("\"i\":");
            sb.append(static_cast<int64_t>(std::get<0>(var)));
            break;
        case 1:
            sb.append_raw("\"f\":");
            Serial::write(sb, std::get<1>(var)); // NaN → null
            break;
        case 2:
            sb.append_raw("\"u\":");
            Serial::write(sb, std::get<2>(var));
            break;
        case 3:
            sb.append_raw("\"s\":");
            Serial::write(sb, std::get<3>(var));
            break;
        }
        sb.end_object();
    }

    static simdjson::error_code read(simdjson::ondemand::value& val, GCode::Variant& var) {
        simdjson::ondemand::object obj;
        if(auto err = val.get_object().get(obj); err) return err;
        for(auto field: obj) {
            std::string_view key;
            if(auto err = field.unescaped_key().get(key); err) return err;
            simdjson::ondemand::value v;
            if(auto err = field.value().get(v); err) return err;
            if(key == "i") {
                int64_t i{};
                if(auto err = v.get_int64().get(i); err) return err;
                var.emplace<0>(static_cast<qsizetype>(i));
            } else if(key == "f") {
                double d{};
                if(auto err = Serial::read(v, d); err) return err;
                var.emplace<1>(d);
            } else if(key == "u") {
                GCode::UsedItems u;
                if(auto err = Serial::read(v, u); err) return err;
                var.emplace<2>(std::move(u));
            } else if(key == "s") {
                QString s;
                if(auto err = Serial::read(v, s); err) return err;
                var.emplace<3>(std::move(s));
            }
        }
        return simdjson::SUCCESS;
    }
};

Q_DECLARE_METATYPE(GCode::Params*)
