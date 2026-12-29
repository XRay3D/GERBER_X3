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
#include "tool.h"
#include "paths.h"
#include "reflection.h"
#include "settings.h"
#include <QApplication>
#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QtMath>
#include <app.h>

int toolId = qRegisterMetaType<Tool>("Tool");

QDebug operator<<(QDebug debug, const Tool& t) {
    QDebugStateSaver saver{debug};
    debug.nospace() << u"Tool(D "_s << t.data.diameter << u", ID "_s << +t.data.id << u", Ty "_s << t.data.type << ')';
    return debug;
}

QString Tool::nameEnc() const {
    switch(data.type) {
    case Tool::Drill     : return u"D-D%1MM"_s.arg(data.diameter);
    case Tool::EndMill   : return u"M-D%1MM"_s.arg(data.diameter);
    case Tool::Engraver  : return u"V-D%1MMA%2DEG"_s.arg(data.diameter).arg(data.angle);
    case Tool::Laser     :
        return spotShift().isNull()
            ? u"L-D%1MM"_s.arg(data.diameter)
            : u"L-W%1H%2A%3MM"_s.arg(data.diameter).arg(data.lenght).arg(data.angle);
    case Tool::ThreadMill: return u"T-D%1MM"_s.arg(data.diameter);
    default              : return {};
    }
}

double Tool::getDiameter(double depth) const {
    if(type() == Engraver && depth > 0.0 && angle() > 0.0 && angle() < 180.0) {
        double a = qDegreesToRadians(90 - angle() / 2);
        double d = depth * cos(a) / sin(a);
        return d * 2 + diameter();
    }
    // Ширина следа, которую лазер даёт под любым углом, -- меньшая сторона.
    if(type() == Laser && isSpotSide(spotHeight()))
        return std::min(diameter(), spotHeight());
    return diameter();
}

// tg половины угла конуса; 0 -- конуса нет (угол 0 или развёрнутый).
static double coneSlope(double angle) {
    return angle > 0.0 && angle < 180.0 ? tan(qDegreesToRadians(angle * 0.5)) : 0.0;
}

double Tool::majorDiameter() const { return data.diameter + 2.0 * data.lenght * coneSlope(data.angle); }

void Tool::setMajorDiameter(double val) {
    const double slope = coneSlope(data.angle);
    // Без конуса длину считать не из чего -- остаётся прежняя.
    if(slope > 0.0) setLenght(std::max(0.0, (val - data.diameter) / (2.0 * slope)));
}

QPointF Tool::spotShift(bool mirrored) const {
    if(type() != Laser || !isSpotSide(diameter()) || !isSpotSide(spotHeight())) return {};
    const double half = std::abs(diameter() - spotHeight()) * 0.5;
    if(half < 1e-6) return {};
    const double a = qDegreesToRadians(angle() + (spotHeight() > diameter() ? 90.0 : 0.0));
    // Вдоль оси -- ровно вдоль: шум cos(90°) дал бы геометрии волосяные щели.
    auto snap = [](double val) { return qFuzzyIsNull(val) ? 0.0 : val; };
    const double x = snap(half * std::cos(a));
    return {mirrored ? -x : x, snap(half * std::sin(a))};
}

double Tool::getDepth() const {
    switch(data.type) {
    case Tool::Drill: // без угла (0) или с плоским торцом (180) конуса нет
        if(data.angle <= 0.0 || data.angle >= 180.0) return 0.0;
        return data.diameter * 0.5 * tan(qDegreesToRadians((180.0 - data.angle) * 0.5));
    case Tool::EndMill :
    case Tool::Engraver:
    default            : return 0.0;
    }
}

double Tool::profileRadius() const {
    switch(data.type) {
    case Engraver: return std::max(data.diameter, majorDiameter()) * 0.5;
    case Laser   : return getDiameter(0.0) * 0.5; // след -- по меньшей стороне пятна
    default      : return data.diameter * 0.5;
    }
}

double Tool::profileHeight(double r) const {
    switch(data.type) {
    case Engraver: { // плоский кончик, дальше -- бок конуса
        const double slope = coneSlope(data.angle);
        return slope > 0.0 ? std::max(0.0, r - data.diameter * 0.5) / slope : 0.0;
    }
    case Drill: // заточка: вершина на оси, кромка поднимается к краю (см. getDepth)
        if(data.angle <= 0.0 || data.angle >= 180.0) return 0.0;
        return std::max(0.0, r) * tan(qDegreesToRadians((180.0 - data.angle) * 0.5));
    default: return 0.0; // торец концевой фрезы, вершины зубьев резьбовой, пятно лазера
    }
}

std::vector<float> Tool::profile(int samples) const {
    samples = std::max(samples, 2);
    const double radius = profileRadius();
    std::vector<float> table(samples);
    for(int i{}; i < samples; ++i)
        table[i] = float(profileHeight(radius * i / (samples - 1)));
    return table;
}

void Tool::read(const QJsonObject& json) {
    // Ключа нет (база из прежней версии) -- поле остаётся по умолчанию, а не
    // обнуляется: нулевое число зубьев дало бы нулевую подачу.
    for_each_field(data, [&json]<typename T>(T& field, std::string_view name) {
        if(const QJsonValue value = json[QLatin1StringView{name}]; !value.isUndefined())
            field = value.toVariant().value<T>();
    });
}

void Tool::write(QJsonObject& json) const {
    for_each_field(data, [&json]<typename T>(const T& field, std::string_view name) {
        if constexpr(std::is_enum_v<T>)
            json[QLatin1StringView{name}] = static_cast<qint64>(field);
        else
            json[QLatin1StringView{name}] = field;
    });
}

bool Tool::isValid() const {
    do {
        if(qFuzzyIsNull(data.diameter)) break;
        if(data.type == Laser && !(isSpotSide(diameter()) && isSpotSide(spotHeight()))) break;
        if(data.type != Laser && qFuzzyIsNull(data.passDepth)) break;
        if(data.type != Drill && qFuzzyIsNull(data.feedRate)) break;
        if(data.type != Drill && qFuzzyIsNull(data.stepover)) break;
        if(data.type != Laser && qFuzzyIsNull(data.plungeRate)) break;
        return true;
    } while(0);
    return false;
}

QIcon Tool::icon() const {
    switch(data.type) {
    case Tool::Drill     : return QIcon::fromTheme(u"drill"_s);
    case Tool::EndMill   : return QIcon::fromTheme(u"endmill"_s);
    case Tool::Engraver  : return QIcon::fromTheme(u"engraving"_s);
    case Tool::Laser     : return QIcon::fromTheme(u"laser"_s);
    case Tool::ThreadMill: return QIcon::fromTheme(u"thread_mill"_s);
    default              : return QIcon();
    }
}

QString Tool::errorStr() const {
    QString errorString;
    if(qFuzzyIsNull(data.diameter))
        errorString += u"Tool diameter = 0!\n"_s;
    if(type() == Laser) {
        if(diameter() >= spotLimit)
            errorString += QObject::tr("The laser spot width must be less than %1 mm.").arg(spotLimit) + u'\n';
        if(!isSpotSide(spotHeight()))
            errorString += QObject::tr("The laser spot height is not set: it must be greater than 0 and less than %1 mm. For a round spot, make it equal to the width.").arg(spotLimit) + u'\n';
    } else if(qFuzzyIsNull(data.passDepth)) {
        if(type() == Drill)
            errorString += u"Pass = 0!\n"_s;
        else
            errorString += u"Depth = 0!\n"_s;
    }
    if(qFuzzyIsNull(data.feedRate))
        errorString += u"Feed rate = 0\n"_s;
    if(qFuzzyIsNull(data.stepover))
        errorString += u"Stepover = 0\n"_s;
    if(type() != Laser && qFuzzyIsNull(data.plungeRate))
        errorString += u"Plunge rate = 0!\n"_s;
    return errorString;
}

void Tool::errorMessageBox(QWidget* parent) const {
    QMessageBox::warning(parent, QObject::tr("No valid tool...!!!"), errorStr());
}

size_t Tool::hash() const {
    if(hash_) return hash_;
    std::vector<char> hashData;
    hashData.append_range(data.name.toUtf8());
    hashData.append_range(data.note.toUtf8());
    auto push_back = [&hashData](auto&& arg) {
        using T = std::decay_t<decltype(arg)>;
        hashData.append_range(std::bit_cast<std::array<char, sizeof(T)>>(arg));
    };
    push_back(data.type);
    push_back(data.angle);
    push_back(data.diameter);
    push_back(data.feedRate);
    push_back(data.oneTurnCut);
    push_back(data.passDepth);
    push_back(data.plungeRate);
    push_back(data.spindleSpeed);
    push_back(data.stepover);
    push_back(data.cuttingSpeed);
    push_back(data.flutes);
    push_back(data.autoName);
    push_back(data.id);
    if(type() == Laser) push_back(data.lenght); // высота пятна
    return hash_ = qHash(hashData);
}

size_t Tool::hash2() const {
    // Свой признак готовности: сеттеры сбрасывают оба кеша, и hash()
    // между сеттером и hash2() не должен выдавать старый hash2_.
    if(hash2_)
        return hash2_;

    QByteArray hashData;
    auto push_back = [&hashData](auto&& arg) {
        using T = std::decay_t<decltype(arg)>;
        hashData.append(reinterpret_cast<const char*>(&arg), sizeof(T));
    };
    push_back(data.angle);
    push_back(data.diameter);
    push_back(data.stepover);
    push_back(data.passDepth);
    if(type() == Laser) push_back(data.lenght); // высота пятна
    hash2_ = qHash(hashData);
    return hash2_;
}

QPainterPath Tool::path(const QPointF& pt) const { return path_.translated(pt); }

void Tool::updatePath(double depth) {
    const double diameter = getDiameter(depth);
    const double lineKoeff = diameter * 0.7;
    path_ = QPainterPath();
    if(const QPointF shift = spotShift(); !shift.isNull()) { // вытянутое пятно лазера
        const double half = std::hypot(shift.x(), shift.y()) + diameter * 0.5;
        path_.addRoundedRect(QRectF{-half, -diameter * 0.5, 2 * half, diameter}, diameter * 0.5, diameter * 0.5);
        path_ = QTransform{}.rotateRadians(std::atan2(shift.y(), shift.x())).map(path_);
    } else
        path_.addEllipse({}, diameter * 0.5, diameter * 0.5);
    path_.moveTo(QPointF(0.0, +lineKoeff));
    path_.lineTo(QPointF(0.0, -lineKoeff));
    path_.moveTo(QPointF(+lineKoeff, 0.0));
    path_.lineTo(QPointF(-lineKoeff, 0.0));
}

///////////////////////////////////////////////////////
/// \brief ToolHolder::tools
///
QString ToolHolder::filePath() { return App::settingsPath() + u"/tools.json"_s; }

ToolHolder::File ToolHolder::loadFile() {
    const QString userPath = filePath();
    const std::array paths{userPath, QString{Paths::resources() + u"/tools.json"_s}};
    for(const QString& path: paths) {
        QFile file{path};
        if(!file.exists())
            continue;
        const bool isUser = path == userPath;
        if(!file.open(QIODevice::ReadOnly)) {
            qWarning().noquote() << QObject::tr("Cannot read tool database %1: %2").arg(path, file.errorString());
            if(isUser)
                return {.writable = false};
            continue;
        }
        QJsonParseError error;
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &error);
        file.close();
        if(doc.isObject())
            return {.json = doc.object()};
        qWarning().noquote() << QObject::tr("Tool database %1 is damaged: %2").arg(path, error.errorString());
        if(!isUser)
            continue;
        // Битый файл не отдаём пустым: ToolModel по OK в окне базы
        // записала бы пустую базу поверх него. Откладываем в сторону.
        const QString backup = path + u".broken-"_s + QDateTime::currentDateTime().toString(u"yyyyMMdd-hhmmss"_s);
        if(!QFile::rename(path, backup)) {
            qWarning().noquote() << QObject::tr("Cannot move it aside; the tool database will not be saved.");
            return {.writable = false};
        }
        qWarning().noquote() << QObject::tr("Damaged tool database moved to %1").arg(backup);
    }
    return {};
}

void ToolHolder::readTools() { readTools(loadFile().json); }

void ToolHolder::readTools(const QJsonObject& json) {
    QJsonArray toolArray = json[u"tools"_s].toArray();
    for(int treeIndex{}; treeIndex < toolArray.size(); ++treeIndex) {
        Tool tool;
        QJsonObject toolObject = toolArray[treeIndex].toObject();
        tool.read(toolObject);
        tool.setId(static_cast<Tool::ID>(toolObject[u"id"_s].toInt()));
        tool.updatePath();
        tools_.try_emplace(tool.id(), tool);
    }
}

void ToolHolder::writeTools(QJsonObject& json) const {
    QJsonArray toolArray;
    for(const auto& [id, tool]: tools_) {
        QJsonObject toolObject;
        tool.write(toolObject);
        toolObject[u"id"_s] = +id;
        toolArray.push_back(toolObject);
    }
    json[u"tools"_s] = QJsonValue{toolArray};
}
