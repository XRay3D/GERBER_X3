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

#include "geo/polygon.h"
#include <QJSValue>
#include <QObject>

class QJSEngine;

namespace GCode {

class File;

class GcFileProxy : public QObject {
    Q_OBJECT

    // Инструмент целиком, полями как они лежат в Tool: name, note, angle,
    // diameter, feedRate, oneTurnCut, passDepth, plungeRate, spindleSpeed,
    // stepover, lenght, id, type, autoName. Список берётся рефлексией, так что
    // новое поле у Tool появляется здесь само.
    //
    // Это СЫРЫЕ поля, и они не заменяют свойства ниже: toolDiameter -- это
    // эффективный диаметр на глубине (у гравера конус), а threadPitch и
    // threadHoleDiam -- переиспользованные passDepth и angle.
    Q_PROPERTY(QJSValue tool READ toolObject CONSTANT FINAL)

    // Tool and feed properties
    Q_PROPERTY(bool laser READ laser CONSTANT FINAL)
    Q_PROPERTY(double toolDiameter READ toolDiameter CONSTANT FINAL)
    Q_PROPERTY(double toolLength READ toolLength CONSTANT FINAL)
    Q_PROPERTY(double toolOneTurnCut READ toolOneTurnCut CONSTANT FINAL)
    Q_PROPERTY(double feedRate READ feedRate CONSTANT FINAL)
    Q_PROPERTY(double plungeRate READ plungeRate CONSTANT FINAL)
    Q_PROPERTY(int spindleSpeed READ spindleSpeed CONSTANT FINAL)
    Q_PROPERTY(QString strFeed READ strFeed CONSTANT FINAL)
    Q_PROPERTY(QString strPlungeFeed READ strPlungeFeed CONSTANT FINAL)
    Q_PROPERTY(QString strSpindle READ strSpindle CONSTANT FINAL)

    // Threading (Tool::ThreadMill) properties
    Q_PROPERTY(bool inside READ inside CONSTANT FINAL)                   // true: internal thread (hole), false: external thread (rod)
    Q_PROPERTY(bool climb READ climb CONSTANT FINAL)                     // true: climb milling, false: conventional milling
    Q_PROPERTY(bool leftHand READ leftHand CONSTANT FINAL)               // true: left-hand thread
    Q_PROPERTY(double threadPitch READ threadPitch CONSTANT FINAL)       // Tool::passDepth() repurposed as thread pitch P
    Q_PROPERTY(double threadHoleDiam READ threadHoleDiam CONSTANT FINAL) // Tool::holeDiam(), pre-machined hole/rod diameter m
    Q_PROPERTY(bool spiralRamp READ spiralRamp CONSTANT FINAL)           // ramp down along the contour instead of plunging
    Q_PROPERTY(bool fullRetract READ fullRetract CONSTANT FINAL)         // drilling: leave the hole between passes (plugin setting)
    Q_PROPERTY(bool slotMilling READ slotMilling CONSTANT FINAL)         // drilling: tool paths are slots to mill, not hole centres
    Q_PROPERTY(bool circle READ circle CONSTANT FINAL)                   // add a full circle pass at thread bottom
    Q_PROPERTY(bool chamfer READ chamfer CONSTANT FINAL)                 // cut a chamfer with the thread mill after threading
    Q_PROPERTY(int starts READ starts CONSTANT FINAL)                    // number of thread starts N (multi-start thread)

    // Свойства проекта (форма GCode::Properties) одним объектом -- снимок
    // Project::Header рефлексией: safeZ, clearence, plunge, boardThickness,
    // copperThickness, glue, tailing{spacingX, spacingY, stepsX, stepsY},
    // workRect{x, y, width, height}, home{x, y}, zero{x, y}, pins[], pinsUsed[].
    // Новое поле шапки проекта появляется здесь само.
    Q_PROPERTY(QJSValue properties READ properties CONSTANT FINAL)

    // Номер первой чистовой группы в getToolPaths(): дальше идут пути чистового
    // прохода (Params::FinishFrom). Чистового нет -- число всех групп.
    Q_PROPERTY(int finishFrom READ finishFrom CONSTANT FINAL)

    // Не раскладывать по тайлам, даже если раскладка включена (Params::NotTile).
    Q_PROPERTY(bool notTile READ notTile CONSTANT FINAL)
    Q_PROPERTY(QString name READ name CONSTANT FINAL)
    Q_PROPERTY(QString programName READ programName CONSTANT FINAL)

    // Несколько витков спирали одной строкой дуги: `P<витки>` в её конце. Станок
    // это умеет не всякий (post.helix), и под поправкой перекоса дуг уже нет.
    Q_PROPERTY(bool arcTurns READ arcTurns CONSTANT FINAL)

    // Current depth (updated by savePath spiral logic)
    Q_PROPERTY(double z READ zVal WRITE setZ FINAL)

public:
    explicit GcFileProxy(File* file, QJSEngine* engine, QObject* parent = nullptr);

    QJSValue toolObject() const;
    bool laser() const;
    bool spiralRamp() const;
    bool fullRetract() const;
    double toolDiameter() const;
    double toolLength() const;
    double toolOneTurnCut() const;
    double feedRate() const;
    double plungeRate() const;
    int spindleSpeed() const;
    QString strFeed() const;
    QString strPlungeFeed() const;
    QString strSpindle() const;
    bool inside() const;
    bool climb() const;
    bool leftHand() const;
    double threadPitch() const;
    double threadHoleDiam() const;
    bool slotMilling() const;
    bool circle() const;
    bool chamfer() const;
    int starts() const;
    QJSValue properties() const;
    int finishFrom() const;
    bool notTile() const;
    QString name() const;
    QString programName() const;
    bool arcTurns() const;
    double zVal() const;
    void setZ(double z);

    // Return all tool paths transformed for tile offset (ox, oy).
    // Result: array[pathssIdx][pathIdx][vertexIdx] = {x, y, type, cx, cy}
    // Each inner array also has .closed (bool) and .perimeter (double) properties.
    Q_INVOKABLE QJSValue getToolPaths(double ox, double oy);

    // Return array of cut depths (negative values, deepest last).
    // Параметр УП по имени ключа (GCode::Params::params): число, строка или
    // undefined, если такого нет. Свои ключи обработки читаются так.
    Q_INVOKABLE QJSValue param(const QString& key) const;
    Q_INVOKABLE QJSValue getDepths() const;
    // Проходы до своей глубины (положительной, от поверхности): шагом фрезы.
    Q_INVOKABLE QJSValue getDepthsTo(double depth) const;
    // The same for the finishing pass: by the cutting edge length or by steps.
    Q_INVOKABLE QJSValue getFinishDepths() const;

    // Emit G0 rapid to (x, y), plunge, and touch Z0 surface (updates file z_).
    Q_INVOKABLE void startPath(double x, double y);

    // Lift tool to clearance height.
    Q_INVOKABLE void endPath();

    // Append a raw gcode line to the output.
    Q_INVOKABLE void addLine(const QString& line);

    // Диалект поста: комментарий и коды шпинделя/лазера.
    Q_INVOKABLE QString comment(const QString& text) const;
    Q_INVOKABLE QString spindleOn() const;
    Q_INVOKABLE QString spindleOff() const;
    Q_INVOKABLE QString laserOn(bool dynamic) const;
    Q_INVOKABLE QString laserOff() const;

    // Generate gcode lines for one curve from the last getToolPaths() result.
    // pathssIdx / pathIdx select the Geo::Polygons[i][j] curve.
    // reversed = true uses the curve in reverse direction (zigzag alternate pass).
    // perimeter > 0 && depth != 0 enables spiral ramp; otherwise flat cut.
    // Returns JS array of strings.
    Q_INVOKABLE QJSValue savePathLines(int pathssIdx, int pathIdx, bool reversed, double perimeter, double depth);

    // May the tool go from (x1, y1) to (x2, y2) in a straight line without lifting?
    // True when its whole track lies within what the paths of the group cut anyway.
    // Points are those of getToolPaths().
    Q_INVOKABLE bool linkIsFree(int pathssIdx, double x1, double y1, double x2, double y2) const;

    // Drill the holes with the canned cycles of the controller: moves to the first
    // of them, writes what the post says (post.drill) and leaves the drill at the
    // clearance height. False - the post has no cycle for this case and nothing is
    // written.
    Q_INVOKABLE bool drillCycle(const QJSValue& points, const QJSValue& depths, bool fullRetract);

    // Format a list of gcode tokens, suppressing unchanged values per format flags.
    // parts: JS array of strings such as [g0(), fmtX(1.0), fmtY(2.0)].
    Q_INVOKABLE QString formatted(const QJSValue& parts);

    Q_INVOKABLE QString g0();
    Q_INVOKABLE QString g1();
    Q_INVOKABLE QString g2();
    Q_INVOKABLE QString g3();
    Q_INVOKABLE QString fmtX(double v);
    Q_INVOKABLE QString fmtY(double v);
    Q_INVOKABLE QString fmtZ(double v);
    Q_INVOKABLE QString fmtI(double v);
    Q_INVOKABLE QString fmtJ(double v);
    Q_INVOKABLE QString fmtS(int v);
    Q_INVOKABLE QString fmtF(double v);

    // Для расширений (file.ext): траектории последнего getToolPaths(), его
    // смещение тайла и вывод произвольной полилинии тем же savePath.
    const std::vector<Geo::Polylines>& cachedPathss() const { return cachedPathss_; }
    QPointF offset() const { return offset_; }
    QJSValue linesFor(const Geo::Polyline& curve, double perimeter, double depth, bool idle = {});
    File* file() const { return file_; }
    QJSEngine* engine() const { return engine_; }

    // Снимок Project::Header как JS-объект на заданном движке.
    static QJSValue propertiesValue(QJSEngine& engine);

private:
    File* file_;
    QJSEngine* engine_;
    QPointF offset_;
    std::vector<Geo::Polylines> cachedPathss_;
};

} // namespace GCode
