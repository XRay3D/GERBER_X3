/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2025                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2025                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include "datastream.h"
#include "md5.h"
#include "myclipper.h"

#include "tool.h"

#include <QColor>
#include <QDebug>
#include <QVariant>
#include <variant>

constexpr auto G_CODE = md5::hash32("GCode");
constexpr auto GC_DBG_FILE = md5::hash32("GCDbgFile");

namespace GCode {

// enum GCodeType : int {
//     Null = -1,

//    Profile = 100, // FileType::GCode
//    Pocket,
//    Raster,
//    Hatching,
//    Voronoi,
//    Thermal,
//    Drill,
//    LaserHLDI,

//    GCodeProperties = 199,
//};

enum Code {
    GNull = -1,
    G00 = 0,
    G01 = 1,
    G02 = 2,
    G03 = 3,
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

using UsedItems = std::map<std::pair<int, int>, std::vector<int>>;
using V = std::variant<int, double, UsedItems, quint64>;

struct Variant : V {
    using V::V;

    friend QDataStream& operator>>(QDataStream& stream, V& v) {
        uint8_t index;
        stream >> index;
        using Init = V& (*)(V&);
        static std::unordered_map<uint8_t, Init> map{
            {0, [](V& v) -> V& { return v = int{}; }      },
            {1, [](V& v) -> V& { return v = double{}; }   },
            {2, [](V& v) -> V& { return v = UsedItems{}; }},
            {3, [](V& v) -> V& { return v = quint64{}; }  },
        };
        std::visit([&stream]<typename T>(T& val) {
            if constexpr(std::is_same_v<UsedItems, T>)
                stream >> val;
            else
                stream.readRawData(reinterpret_cast<char*>(&val), sizeof(T));
        },
            map[index](v));
        return stream;
    }

    friend QDataStream& operator<<(QDataStream& stream, const V& v) {
        stream << uint8_t(v.index());
        std::visit([&stream]<typename T>(const T& val) {
            if constexpr(std::is_same_v<UsedItems, T>)
                stream << val;
            else
                stream.writeRawData(reinterpret_cast<const char*>(&val), sizeof(T));
        },
            v);
        return stream;
    }

    Variant() {}

    template <class T>
    Variant(const T& val)
        : V{val} {}

    int toInt() const {
        return std::visit([](auto&& val) -> int {
            using T = std::decay_t<decltype(val)>;
            if constexpr (std::is_same_v<T, UsedItems>)
                return int{};
            else
                return int(val); }, (V&)*this);
    }

    quint64 toUquint64() const {
        return std::visit([](auto&& val) -> quint64 {
            using T = std::decay_t<decltype(val)>;
            if constexpr (std::is_same_v<T, UsedItems>)
                return quint64{};
            else
                return quint64(val); }, (V&)*this);
    }

    bool toBool() const {
        return std::visit([](auto&& val) -> bool {
            using T = std::decay_t<decltype(val)>;
            if constexpr (std::is_same_v<T, UsedItems>)
                return bool{};
             else
                return bool(val); }, (V&)*this);
    }

    double toDouble() const {
        return std::visit([](auto&& val) -> double {
            using T = std::decay_t<decltype(val)>;
            if constexpr (std::is_same_v<T, UsedItems>)
                return {};
             else
                return double(val); }, (V&)*this);
    }

    template <class T>
    void setValue(const T& val) {*this = val; }

    template <class T>
    void setValue(T&& val) {*this = val; }

    template <class T>
    decltype(auto) value() const { return std::get<std::decay_t<T>>(*this); }
};

struct Params {
    Q_GADGET
public:
    enum Param : uint32_t {
        //        Node,
        //        AccDistance, // need for LaserHLDI
        //        BridgeLen, // need for Profile
        //        Bridges,   // need for Profile
        //        CornerTrimming, // need for Profile
        //        Fast,
        //        FileId,
        //        FrameOffset, // need for Voronoi
        //        HathStep      // need for Hatching
        //        IgnoreCopper, // need for Thermal
        //        Pass, // need for Raster and LaserHLDI profile
        //        Steps,     // need for Pocket
        //        Tolerance, // need for Voronoi
        //        Trimming,       // need for Profile
        //        UseAngle, // need for Raster and LaserHLDI
        //        UseRaster,
        //        VorT,      // need for Voronoi
        //        Width,     // need for Voronoi
        Convent,
        Depth,
        GrItems,
        MultiToolIndex, // need for Pocket
        NotTile,        // не раскладывать если даже раскладка включена
        Side,

        UserParam = 100
    };

    Q_ENUM(Param)

    Params() {
        if(!params.contains(MultiToolIndex))
            params[MultiToolIndex] = 0;
    }

    Params(const Tool& tool, double depth /*, uint32_t type*/)
        : Params{} {
        tools.emplace_back(tool);
        params[Params::Depth] = depth;
        //        gcType = type;
    }

    std::vector<Tool> tools;
    std::map<std::underlying_type_t<Param>, Variant> params;

    //    GCodeType gcType = Null;
    mutable int fileId = -1;
    //    QColor color;

    friend QDataStream& operator>>(QDataStream& stream, Params& type) {
        stream >> type.tools;
        stream >> type.params;
        //        stream >> type.gcType;
        return stream;
    }

    friend QDataStream& operator<<(QDataStream& stream, const Params& type) {
        stream << type.tools;
        stream << type.params;
        //        stream << type.gcType;
        return stream;
    }

    const Tool& getTool() const { return tools[params.at(MultiToolIndex).toInt()]; }

    SideOfMilling side() const { return static_cast<SideOfMilling>(params.at(Side).toInt()); }
    bool convent() const { return params.at(Convent).toBool(); }
    double getToolDiameter() const { return tools.at(params.at(MultiToolIndex).toInt()).getDiameter(params.at(Depth).toInt()); }
    double getDepth() const { return params.at(Depth).toDouble(); }

    void setSide(SideOfMilling val) { params[Side] = val; }
    void setConvent(bool val) { params[Convent] = val; }

    Curves closedCurves;
    Curves openCurves;
    Curvess supportCurvess;

    //    void addCurves(Curves& val) { curves.append(val); }
    //    void addCurves(Curves&& val) { curves.append(std::move(val)); }
    //    void addRawCurves(Curves& val) { rawCurves.append(val); }
    //    void addRawCurves(Curves&& val) { rawCurves.append(std::move(val)); }
    //    void addSupportCurves(Curvess val) { supportCurves = val; }
};

class Settings {
    // protected:
public:
    /*static inline*/ QString fileExtension_{u"tap"_s};
    /*static inline*/ QString formatMilling_{u"G?X?Y?Z?F?S?"_s};
    /*static inline*/ QString formatLaser_{u"G?X?Y?Z?F?S?"_s};
    /*static inline*/ QString laserConstOn_{u"M3"_s};
    /*static inline*/ QString laserDynamOn_{u"M4"_s};
    /*static inline*/ QString spindleLaserOff_{u"M5"_s};
    /*static inline*/ QString spindleOn_{u"M3"_s};

    /*static inline*/ QString start_{u"G21 G17 G90\nM3 S?"_s};
    /*static inline*/ QString end_{u"M5\nM30"_s};

    /*static inline*/ QString laserStart_{u"G21 G17 G90"_s};
    /*static inline*/ QString laserEnd_{u"M30"_s};

    /*static inline*/ bool info_{true};
    /*static inline*/ bool sameFolder_{true};

public:
    /*static*/ QString fileExtension() { return fileExtension_; }
    /*static*/ QString formatMilling() { return formatMilling_; }
    /*static*/ QString formatLaser() { return formatLaser_; }
    /*static*/ QString laserConstOn() { return laserConstOn_; }
    /*static*/ QString laserDynamOn() { return laserDynamOn_; }

    /*static*/ QString spindleLaserOff() { return spindleLaserOff_; }
    /*static*/ QString spindleOn() { return spindleOn_; }

    /*static*/ QString laserStart() { return laserStart_; }
    /*static*/ QString laserEnd() { return laserEnd_; }

    /*static*/ QString start() { return start_; }
    /*static*/ QString end() { return end_; }

    /*static*/ bool info() { return info_; }
    /*static*/ bool sameFolder() { return sameFolder_; }
};

} // namespace GCode

Q_DECLARE_METATYPE(GCode::Params*)
