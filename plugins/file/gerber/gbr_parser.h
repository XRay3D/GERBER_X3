/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "gbr_attributes.h"
#include "gbr_types.h"
#include "gbrcomp_onent.h"

class AbstractFilePlugin;

namespace Gerber {

class AbstractAperture;
class ApBlock;

class Parser {
    AbstractFilePlugin* const afp;

public:
    Parser(AbstractFilePlugin* afp);

protected:
    void parseLines(const QString& gerberLines, const QString& fileName);

    std::vector<QString> cleanAndFormatFile(QString data);
    double arcAngle(double start, double stop);
    double toDouble(const QString& Str, bool scale = false, bool inchControl = true);

    enum class FormatDir {
        X,
        Y
    };
    bool parseNumber(QString Str, /*PType*/ double& val, FormatDir dir);

    // Законченный след или область и вспышка. Неверный примитив (нет такой
    // апертуры, битый контур) пропускается с записью в журнал: отвергать из-за
    // него весь файл незачем.
    void addPath();
    void addFlash();
    void storePath();
    void storeFlash();

    // Запись о пропущенном: одна причина -- одна строка журнала на файл.
    void skipped(const QString& reason);
    // Выполняет f; сбой, кроме отмены, уходит в skipped(), а не наружу.
    bool guarded(auto&& f);

    void reset();
    void resetStep();

    QPointF parsePosition(const QString& xyStr);

    // Чем построить заливку по контуру. Снимок состояния на момент записи:
    // считается она позже и в другом потоке, когда текущие апертура и масштаб
    // уже чужие.
    struct Brush {
        enum { Region, Round, Rect } kind = Region;
        double width{}, height{}; // у круглой апертуры -- диаметр в width
    };
    Brush brush(); // текущей апертурой; нет такой -- исключение
    static Geo::Polygons createFill(const Geo::Polyline& path, const Brush& brush);

    // Заливки объектов слоя строятся разом после разбора строк, по объекту на
    // поток: друг от друга они не зависят, а каждая -- точные булевы операции.
    // Объекты повтора и блока апертуры считаются сразу: их содержимое нужно уже
    // по ходу разбора.
    struct PendingFill {
        size_t index; // в File::graphicObjects_
        int lineNum;
        Brush brush;
    };
    std::vector<PendingFill> pendingFills_;
    void createFills();

    std::map<QString, QString> apertureMacro_;

    struct WorkingType {
        enum eWT {
            Normal,
            StepRepeat,
            ApertureBlock,
        };
        eWT workingType = Normal;
        int apertureBlockId{};
    };

    QStack<WorkingType> abSrIdStack_;

    Geo::Polyline path_;
    State state_;
    QString currentGerbLine_;

    int lineNum_{};
    int goId_{};
    bool quadrantGuessed_{}; // дуга без G74/G75 уже была -- предупреждение одно на файл

    StepRepeatStr stepRepeat_;
    QMap<QString, Comp::Component> components;
    QString refDes;
    QMap<int, Attr::Aperture> aperFunctionMap;
    QHash<QString, int32_t> netIds_;
    QStringList nets_;
    QSet<QString> skipped_;

    Attr::File attFile;
    Attr::Aperture attAper;

    bool parseAperture(const QString& gLine);
    bool parseApertureBlock(const QString& gLine);
    bool parseApertureMacros(const QString& gLine);
    bool parseAttributes(const QString& gLine);
    bool parseCircularInterpolation(const QString& gLine);
    bool parseDCode(const QString& gLine);
    bool parseEndOfFile(const QString& gLine);
    bool parseFormat(const QString& gLine);
    bool parseGCode(const QString& gLine);
    bool parseImagePolarity(const QString& gLine);
    bool parseLineInterpolation(const QString& gLine);
    bool parseLoadName(const QString& gLine);
    bool parseStepRepeat(const QString& gLine);
    bool parseTransformations(const QString& gLine);
    bool parseUnitMode(const QString& gLine);
    void closeStepRepeat();

    ApBlock* apBlock(int32_t id);
    AbstractAperture* aperture(); // текущая; нет такой -- исключение

    File* file = nullptr;
};

} // namespace Gerber
