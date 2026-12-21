/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  March 25, 2023                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2023                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "ex_types.h"

class AbstractFile;
class AbstractFilePlugin;

namespace Excellon {

class Parser {
    class AbstractFilePlugin* const afp;

public:
    explicit Parser(class AbstractFilePlugin* const afp);
    AbstractFile* parseFile(const QString& fileName);
    static double parseNumber(QString Str, const State& state);
    // Дуга радиуса radius от последней точки path до end, ломаной.
    static void arcTo(QPolygonF& path, QPointF end, double radius, GCode gCode);

private:
    bool parseComment(QString line);
    bool parseGCode(const QString& line);
    bool parseMCode(const QString& line);
    bool parseTCode(const QString& line);
    bool parsePos(const QString& line);
    bool parseSlot(const QString& line);
    bool parseRepeat(const QString& line);
    bool parseFormat(const QString& line);
    bool parseNumber(QString Str, double& val);
    // Координаты кадра, отсутствующая -- пустая строка: в абсолютном режиме
    // (G90) это место, в относительном (G91) -- сдвиг от текущего.
    void moveTo(const QString& x, const QString& y);

    static QPolygonF arc(QPointF p1, QPointF p2, QPointF center, GCode gCode);

    // Список "; Holesize" задаёт инструменты без команд T: отверстия идут по
    // порядку списка, а M00 между ними переходит к следующему.
    bool holesizeOrder_{};
    bool incremental_{}; // между G91 и G90
    // Единицы и нули, заданные файлом явно (METRIC/INCH, M71/M72): FMAT их
    // не перекрывает, а лишь подставляет, если их не было.
    bool unitsExplicit_{};
    bool zerosExplicit_{};

protected:
    File* file = nullptr;
    State state_;
};

} // namespace Excellon
