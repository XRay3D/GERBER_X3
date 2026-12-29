/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include <vector>

#include "serial.h"
#include "utils.h"
#include <QJsonObject>
#include <QObject>
#include <QPainterPath>

class QWidget;
class QIcon;

class Tool {
    friend QDebug operator<<(QDebug debug, const Tool& t);

public:
    enum class ID : int32_t {
        // Folder = -1,
        Null = 0,
        Folder = 0,
        Tool = +1
    };

    enum Type {
        Drill,
        EndMill,
        Engraver,
        Laser,
        ThreadMill,
        Group = 100
    };

private:
    struct {
        QString name{QObject::tr("Default")};
        QString note;
        double angle{.0};
        double diameter{1.};
        double feedRate{600.};
        double oneTurnCut{0.1};
        double passDepth{2.}; // max thread pitch
        double plungeRate{100.};
        double spindleSpeed{12000.};
        double stepover{0.5};
        double lenght{1.}; //
        // Скорость резания Vc, м/мин. 0 -- обороты задаются руками, иначе
        // они считаются по ней и диаметру: n = 1000·Vc/(π·D).
        double cuttingSpeed{0.};
        int flutes{1}; // число зубьев z: подача = съём на зуб · z · n
        ID id{ID::Null};
        Type type{EndMill};
        bool autoName{true};
    } data;

public:
    Tool() = default;
    Tool(double diameter) { data.diameter = diameter; }

    // name
    QString nameEnc() const;
    QString name() const { return data.name; }
    void setName(const QString& name) { hash_ = hash2_ = {}, data.name = name; }
    // note
    QString note() const { return data.note; }
    void setNote(const QString& note) { hash_ = hash2_ = {}, data.note = note; }
    // type
    Type type() const { return data.type; }
    void setType(int type) { hash_ = hash2_ = {}, data.type = static_cast<Type>(type); }
    // angle
    double angle() const { return data.angle; }
    void setAngle(double angle) { hash_ = hash2_ = {}, data.angle = angle; }
    // diameter
    double diameter() const { return data.diameter; }
    void setDiameter(double diameter) { hash_ = hash2_ = {}, data.diameter = diameter, updatePath(); }
    // feedRate
    double feedRate_mmPerSec() const { return data.feedRate / 60.0; }
    double feedRate() const { return data.feedRate; }
    void setFeedRate(double feedRate) { hash_ = hash2_ = {}, data.feedRate = feedRate; }
    // oneTurnCut
    double oneTurnCut() const { return data.oneTurnCut; }
    void setOneTurnCut(double oneTurnCut) { hash_ = hash2_ = {}, data.oneTurnCut = oneTurnCut; }
    // passDepth
    double passDepth() const { return data.passDepth; }
    void setPassDepth(double passDepth) { hash_ = hash2_ = {}, data.passDepth = passDepth; }
    // plungeRate
    double plungeRate() const { return data.plungeRate; }
    void setPlungeRate(double plungeRate) { hash_ = hash2_ = {}, data.plungeRate = plungeRate; }
    // spindleSpeed
    double spindleSpeed() const { return data.spindleSpeed; }
    void setSpindleSpeed(double spindleSpeed) { hash_ = hash2_ = {}, data.spindleSpeed = spindleSpeed; }
    // stepover
    double stepover() const { return data.stepover; }
    void setStepover(double stepover) { hash_ = hash2_ = {}, data.stepover = stepover; }
    // autoName
    bool autoName() const { return data.autoName; }
    void setAutoName(bool autoName) { hash_ = hash2_ = {}, data.autoName = autoName; }
    // lenght
    double lenght() const { return data.lenght; }
    void setLenght(double lenght) { hash_ = hash2_ = {}, data.lenght = lenght; }
    // Гравёр: большой диаметр конуса (хвостовик). Хранится не он, а длина
    // режущей кромки -- та, что нужна обработкам: одно из другого считается по
    // диаметру кончика и углу.
    double majorDiameter() const;
    void setMajorDiameter(double val);
    // Thread Hole Diam
    double holeDiam() const { return data.angle; }
    void setHoleDiam(double val) { hash_ = hash2_ = {}, data.angle = val; }
    // Пятно лазера: ширина -- diameter, высота -- lenght, поворот -- angle.
    // При угле 0 ширина идёт по X, высота по Y; угол -- против часовой.
    double spotHeight() const { return data.lenght; }
    void setSpotHeight(double val) { setLenght(val); }
    // Предел стороны пятна, мм. У лазеров из прежних версий в lenght лежит 1
    // по умолчанию: такой инструмент недействителен, пока высоту не зададут.
    static constexpr double spotLimit = 1.0;
    static bool isSpotSide(double side) { return side > 0.0 && side < spotLimit; }
    // Половина разницы сторон вдоль длинной: на столько концы вытянутого пятна
    // отстоят от его середины. mirrored -- плата снизу, УП зеркалится по X.
    // Ноль у круга и у всего, что не лазер.
    QPointF spotShift(bool mirrored = false) const;
    // cuttingSpeed (Vc)
    double cuttingSpeed() const { return data.cuttingSpeed; }
    void setCuttingSpeed(double vc) { hash_ = hash2_ = {}, data.cuttingSpeed = vc; }
    // flutes (z)
    int flutes() const { return data.flutes; }
    void setFlutes(int flutes) { hash_ = hash2_ = {}, data.flutes = flutes; }
    // ID
    ID id() const { return data.id; }
    void setId(ID id) { hash_ = hash2_ = {}, data.id = id; }

    double getDiameter(double depth) const;
    double getDepth() const;

    // Профиль режущей части в осевом сечении -- то, чем инструмент режет при
    // взгляде вдоль оси: profileHeight(r) -- на какой высоте над кончиком он
    // достигает радиуса r, profileRadius() -- наибольший радиус. Плоский торец
    // даёт ноль на всём радиусе, конус гравёра и заточка сверла -- наклонную,
    // шар даст дугу. Новому типу инструмента достаточно своей ветки здесь:
    // предпросмотр обработки знает только эту таблицу.
    double profileRadius() const;
    double profileHeight(double r) const;
    // Таблица profileHeight в samples точках от оси до profileRadius().
    std::vector<float> profile(int samples) const;

    void read(const QJsonObject& json);
    void write(QJsonObject& json) const;
    bool isValid() const;
    QIcon icon() const;
    QString errorStr() const;
    void errorMessageBox(QWidget* parent = nullptr) const;
    size_t hash() const;
    size_t hash2() const;

    QPainterPath path(const QPointF& pt = {}) const;
    void updatePath(double depth = 0.0);

private:
    [[= Serial::skip]] mutable size_t hash_{};
    [[= Serial::skip]] mutable size_t hash2_{};

    [[= Serial::skip]] QPainterPath path_;
};

using Tools = std::map<Tool::ID, Tool, std::greater<Tool::ID>>;

class ToolHolder {
    friend class ToolItem;
    friend class AbstractFilePlugin;

    Tools tools_;
    ToolHolder(const ToolHolder&) = delete;
    ToolHolder& operator=(const ToolHolder&) = delete;
    ToolHolder(ToolHolder&&) = delete;
    ToolHolder& operator=(ToolHolder&&) = delete;

public:
    ToolHolder() = default;

    const Tool& tool(Tool::ID id) const { return tools_.at(id); }
    const Tool* find(Tool::ID id) const {
        auto it = tools_.find(id);
        return it != tools_.end() ? &it->second : nullptr;
    }
    const Tools& tools() const { return tools_; }
    // Вернуть инструменты к снимку: отмена правок в окне базы.
    void setTools(Tools tools) { tools_ = std::move(tools); }
    void readTools();
    void readTools(const QJsonObject& json);
    void writeTools(QJsonObject& json) const;

    // Содержимое tools.json: из каталога настроек, иначе дефолтный рядом
    // с бинарником. writable == false -- файл настроек есть, но прочитать
    // его не вышло и отложить в сторону тоже: писать поверх нельзя.
    struct File {
        QJsonObject json;
        bool writable{true};
    };
    static File loadFile();
    static QString filePath();
};

Q_DECLARE_METATYPE(Tool)
Q_DECLARE_METATYPE(Tool::Type)
Q_DECLARE_METATYPE(Tool::ID)
