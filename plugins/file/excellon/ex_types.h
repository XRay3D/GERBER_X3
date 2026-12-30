/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once
#include "geo/geo_json.h"
#include "md5.h"
#include "plugintypes.h"
#include "tool.h"
#include <numbers>
#include <type_traits>

namespace Gi {
class Drill;
}

namespace Excellon {

constexpr auto EXCELLON = "Excellon"_hash32;

using Tools = std::map<unsigned, double>;

enum UnitMode {
    Inches,
    Millimeters,
};

enum ZeroMode {
    LeadingZeros,
    TrailingZeros,
};

enum WorkMode {
    DrillMode,
    RouteMode,
};

/*
FMAT 1      FMAT 2  Explanation
G81         G05     turn on drill mode.
M02         M00     End of Program
M24         M01     End of Pattern
M26         M02     Repeat Pattern Offset (this is followed by a #X#Y to indicate the number of repeats in X and Y
M01         M06     Optional Stop
M27         M08     End of Step and Repeat
M00         M09     Stop for Inspection
M26X#Y#M21  M02X#Y#M80
M26X#Y#M22  M02X#Y#M90
R#M26       R#M22
*/

enum MCode {
    M_NULL = -1,
    M00 = 0, // End of Program - No Rewind (X#Y#)
    M01 = 1, // End of Pattern
    M02 = 2, // Repeat Pattern Offset ((M02)X#Y#)
    // M02 = 2, // Swap Axes ((M02)XYM70)
    // M02 = 2, // Mirror Image X Axis ((M02)XYM80)
    // M02 = 2, // Mirror Image Y Axis ((M02)XYM90)
    M06 = 6,  // Optional Stop (X#Y#)
    M08 = 8,  // End of Step and Repeat
    M09 = 9,  // Stop for Inspection (X#Y#)
    M14 = 14, // Z Axis Route Position With Depth Controlled Contouring
    M15 = 15, // Z Axis Route Position
    M16 = 16, // Retract With Clamping - вытянуть с фиксацией.
    M17 = 17, // Retract Without Clamping
    M18 = 18, // Command tool tip check
    M25 = 25, // Beginning of Pattern
    M30 = 30, // End of Program Rewind (X#Y#)
    M45 = 45, // Long Operator message on multiple\ part program lines (,long message\)
    M47 = 47, // Operator Message (,text)
    M48 = 48, // The beginning of a header
    M50 = 50, // Vision Step and Repeat Pattern Start (,#)
    M51 = 51, // Vision Step and Repeat Rewind (,#)
    M52 = 52, // Vision Step and Repeat Offset Counter Control (#)
    M60 = 60, // Reference Scaling enable
    M61 = 61, // Reference Scaling disable
    M62 = 62, // Turn on peck drilling
    M63 = 63, // Turn off peck drilling
    M71 = 71, // Metric Measuring Mode
    M72 = 72, // Inch Measuring Mode
    M95 = 95, // % end header
    M97 = 97, // Canned Text (,text)
    M98 = 98, // Canned Text (,text)
    M99 = 99, // User Defined Stored Pattern (,subprogram)
};

enum GCode {
    G_NULL = -1,
    G00 = 0,  // Route Mode (X#Y#) перемещение.
    G01 = 1,  // Linear (Straight Line) Mode
    G02 = 2,  // Circular CW Mode
    G03 = 3,  // Circular CCW Mode
    G04 = 4,  // X# Variable Dwell
    G05 = 5,  // Drill Mode
    G07 = 7,  // Override current tool feed or speed
    G32 = 32, // Routed Circle Canned Cycle (X#Y#A#)
    // CCW G34,#(,#) Select Vision Tool
    // CW G33X#Y#A# Routed Circle Canned Cycle
    G35 = 35, // Single Point Vision Offset (Relative to Work Zero)  (X#Y#)
    G36 = 36, // Multipoint Vision Translation (Relative to Work Zero)  (X#Y#)
    G37 = 37, // Cancel Vision Translation or Offset (From G35 or G36)
    G38 = 38, // Vision Corrected Single Hole Drilling (Relative to Work Zero)  (X#Y#)
    G39 = 39, // Vision System Autocalibration  (X#Y#)
    G40 = 40, // Cutter Compensation Off
    G41 = 41, // Cutter Compensation Left
    G42 = 42, // Cutter Compensation Right
    G45 = 45, // Single Point Vision Offset (Relative to G35 or G36)  (X#Y#)
    G46 = 46, // Multipoint Vision Translation (Relative to G35 or G36)  (X#Y#)
    G47 = 47, // Cancel Vision Translation or Offset (From G45 or G46)
    G48 = 48, // Vision Corrected Single Hole Drilling (Relative to G35 or G36)  (X#Y#)
    G82 = 82, // Dual In Line Package  (G81)
    G83 = 83, // Eight Pin L Pack
    G84 = 84, // Circle
    G85 = 85, // Slot
    G87 = 87, // Routed Step Slot Canned Cycle
    G90 = 90, // Absolute Mode
    G91 = 91, // Incremental Input Mode
    G93 = 93, // Zero Set (X#Y#)
};

/*
G90// Absolute Mode
G05// Drill Mode
T04
G00X0022665Y-021561  // Route Mode (X#Y#) перемещение.
M15                  // Z Axis Route Position
G01Y-0212854         // Linear (Straight Line) Mode
M16                  // Retract With Clamping
G00X0055735Y-0212854 // Route Mode (X#Y#) перемещение.
M15                  // Z Axis Route Position
G01Y-021561          // Linear (Straight Line) Mode
M16                  // Retract With Clamping
G00X0136221Y0297752  // Route Mode (X#Y#) перемещение.
M15                  // Z Axis Route Position
G01Y0300508          // Linear (Straight Line) Mode
M16                  // Retract With Clamping
G00X0163779Y0300508  // Route Mode (X#Y#) перемещение.
M15                  // Z Axis Route Position
G01Y0297752          // Linear (Straight Line) Mode
M16                  // Retract With Clamping
T05
G00X003044Y-0202814  // Route Mode (X#Y#) перемещение.
M15                  // Z Axis Route Position
G01Y-0202027         // Linear (Straight Line) Mode
M16                  // Retract With Clamping
G00X004796Y-0202027  // Route Mode (X#Y#) перемещение.
M15                  // Z Axis Route Position
G01Y-0202814         // Linear (Straight Line) Mode
M16                  // Retract With Clamping
T07
G00X0100247Y-0195311 // Route Mode (X#Y#) перемещение.
M15                  // Z Axis Route Position
G01Y-0201217         // Linear (Straight Line) Mode
M16                  // Retract With Clamping
G00X0163554Y-0195311 // Route Mode (X#Y#) перемещение.
M15                  // Z Axis Route Position
G01Y-0201217         // Linear (Straight Line) Mode
M16                  // Retract With Clamping
M17
M30
*/

class File;

// Указатель на файл движок сериализации пропускает сам (Serial::detail::
// isSkipped) -- связь рантаймовая, её восстанавливает File::postLoad.
struct Format {
    Format(File* file = nullptr)
        : file{file} { }
    ZeroMode zeroMode = LeadingZeros;
    UnitMode unitMode = Millimeters;
    int decimal{};
    int integer{};
    File* /*const*/ file = nullptr;
};

struct State {
    double currentToolDiameter() const;

    void reset(Format* f) {
        format = f;
        gCode = G_NULL;
        mCode = M_NULL;
        path.clear();
        pos = QPointF();
        rawPos.clear();
        rawPosList.clear();
        toolId = {};
        wm = DrillMode;
    }
    void updatePos();
    void rebuildPath(); // path заново по rawPosList
    // Ось прохода: паз -- его путь, сверление -- одна точка.
    Geo::Polyline axis() const { return path.empty() ? Geo::Polyline{Geo::Vertex{pos}} : path; }

    // Сдвиги кадра повтора R#X#Y#: сколько раз и на сколько, как в файле.
    struct Step {
        QString x;
        QString y;
        int count{};
    };

    // Координаты как в файле. Из них updatePos() пересчитывает положение,
    // когда пользователь меняет единицы или формат чисел.
    struct Pos {
        QString a;
        QString x;
        QString y;
        QList<Step> steps{};
        int arc{}; // вершина -- конец дуги G02/G03 радиусом a, иначе 0
        void clear() { *this = {}; }
        void setX(const QString& val) {
            x = val;
            for(Step& step: steps) step.x.clear();
        }
        void setY(const QString& val) {
            y = val;
            for(Step& step: steps) step.y.clear();
        }
        // Относительное перемещение (G91). Каждый сдвиг отдельным шагом рос бы
        // вместе с файлом в каждом отверстии, поэтому сдвиги одной записи
        // сводятся в один: единица младшего разряда и сколько их набралось.
        // Значение числа при любом формате пропорционально его цифрам, пока
        // длина записи та же, так что пересчёт под другой формат верен.
        void shiftBy(const QString& dx, const QString& dy) {
            addUnits(dx, &Step::x);
            addUnits(dy, &Step::y);
        }

        void addUnits(QString val, QString Step::* axis) {
            const bool negative = val.startsWith(u'-');
            if(negative || val.startsWith(u'+')) val.remove(0, 1);
            bool ok{};
            int units = QString{val}.remove(u'.').toInt(&ok);
            if(ok && !units) return;
            if(ok) {
                for(QChar& digit: val)
                    if(digit != u'.') digit = u'0';
                val[val.size() - (val.endsWith(u'.') ? 2 : 1)] = u'1';
            } else if(!val.isEmpty())
                units = 1; // цифр больше, чем вмещает счётчик -- как есть
            if(negative) units = -units;

            auto same = [&](const Step& step) {
                return step.*axis == val && (step.x.isEmpty() || step.y.isEmpty());
            };
            if(auto it = r::find_if(steps, same); it != steps.end()) {
                it->count += units;
                return;
            }
            Step step{.count = units};
            step.*axis = val;
            steps.append(step);
        }
    };

    Pos rawPos;
    QList<Pos> rawPosList; // вершины path, как в файле
    Format* format = nullptr;
    GCode gCode = G05 /*G_NULL*/;
    MCode mCode = M_NULL;
    WorkMode wm = DrillMode;
    unsigned toolId{};
    QPointF pos;
    Geo::Polyline path; // дуги точные, прогибом
};

class Hole {
public:
    Hole() = default;
    Hole(const State& state, File* file)
        : file{file}
        , state(state) {
    }

    // QList<T>::node_construct() -> *reinterpret_cast<T*>(n) = t; uses operator=(const Hole&),
    // but it's deleted, because field u"file"_s is u"const"_s,
    // so, remove u"const"_s
    // const File* const file = nullptr;
    // Оба указателя движок сериализации пропускает сам: файл и элемент сцены --
    // рантаймовая связь, её восстанавливают File::postLoad и File::createGi.
    File* file = nullptr;
    State state;
    Gi::Drill* item = nullptr;
};

class Settings {
protected:
    static inline Format format_;

    static inline QString parseZeroMode_;
    static inline QString parseUnitMode_;
    static inline QString parseDecimalAndInteger_;

public:
    static inline void setformat(const Format& format) { format_ = format; }

    static inline Format format() { return format_; }

    static QString parseZeroMode() { return parseZeroMode_; }
    static QString parseUnitMode() { return parseUnitMode_; }
    static QString parseDecimalAndInteger() { return parseDecimalAndInteger_; }
};

} // namespace Excellon
