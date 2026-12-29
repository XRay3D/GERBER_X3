/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License:                                                                     *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "dxf_codedata.h"
#include "dxf_graphicobject.h"
#include "dxf_types.h"
#include "section/dxf_sectionparser.h"
#include <QLineF>
#include <QObject>
#include <QPolygonF>
#include <qmath.h>
#include <optional>
#include <tuple>

namespace Dxf {

struct InsertEntity;
struct Placement;

class File;

struct Entity {
    Q_GADGET

public:
    enum Type : int {
        NULL_ENT = -1,
        ACAD_PROXY_ENTITY,
        ARC,
        ATTDEF,
        ATTRIB,
        BODY,
        CIRCLE,
        DIMENSION,
        ELLIPSE,
        FACE3D, // 3DFACE, спец-обработка имени в toType()/typeName() — цифра не может быть первым символом Q_ENUM ключа
        HATCH,
        HELIX,
        IMAGE,
        INSERT,
        LEADER,
        LIGHT,
        LINE,
        LWPOLYLINE,
        MESH,
        MLEADER,
        MLEADERSTYLE,
        MLINE,
        MTEXT,
        OLE2FRAME,
        OLEFRAME,
        POINT,
        POLYLINE,
        RAY,
        REGION,
        SECTION,
        SEQEND,
        SHAPE,
        SOLID,
        SPLINE,
        SUN,
        SURFACE,
        TABLE,
        TEXT,
        TOLERANCE,
        TRACE,
        UNDERLAY,
        VERTEX,
        VIEWPORT,
        WIPEOUT,
        XLINE,
        // 3DSOLID, // бинарные данные ACIS — не реализовано
    };
    Q_ENUM(Type)
    static Type toType(const QString& key);

    SectionParser* sp = nullptr;
    Entity(SectionParser* sp);
    virtual ~Entity();
    // at -- куда попадает содержимое блока; nullptr -- элемент лежит в чертеже сам.
    virtual void draw(const Placement* at = nullptr) const;
    void drawUnchecked(const Placement* at) const;

    virtual void parse(CodeData& code);
    virtual Type type() const = 0;
    virtual DxfGo toGo() const = 0;
    // Высота Z элемента в чертеже (или в блоке, где он лежит). Пусто -- элемент
    // наклонён, и одной высоты у него нет.
    virtual std::optional<double> elevation() const;

    static QString typeName(int key);
    QString name() const;
    QColor color() const;
    void attachToLayer(DxfGo&& go, const QString& name) const;

    QString layerName;
    QString handle;
    QString softPointerID;
    double lineWeight{};
    int16_t colorNumber{};
    int32_t id{};
    // Z направления выдавливания. Отрицательный -- элемент начерчен "снизу",
    // и X его координат (ОСК) смотрит в обратную сторону. Заполняют только те
    // элементы, чьи координаты заданы в ОСК.
    double extrusionZ{1.0};
    // Встреченные при разборе Z. Не заданная в файле -- ноль.
    struct ZRange {
        double min{}, max{};
        bool set{}, tilted{};
        void add(double z) {
            min = set ? std::min(min, z) : z;
            max = set ? std::max(max, z) : z;
            set = true;
        }
        bool isFlat() const { return !tilted && max - min < 1e-6; }
    };
    [[= Serial::skip]] ZRange zRange;
    // Элемент листа (рамка, штамп) или скрытый: на плате его нет.
    [[= Serial::skip]] bool hidden{};

#ifdef QT_DEBUG
    static constexpr double u = 10.;
    static constexpr double d = 0.1;
#else
    static constexpr double u = 100.;
    static constexpr double d = 0.01;
#endif
    enum DataEnum {
        EntityName = -1, // Приложение: имя объекта (изменяется при каждом открытии чертежа)
        // не пропускается
        EntityType = 0, // Тип объекта
        // не пропускается
        Handle = 5, // Дескриптор
        // не пропускается

        // E102 = 102,
        // // Начало определенной в приложении группы
        // // u"{имя_приложения"_s (необязательно)
        // // без значения по умолчанию
        // // коды, определенные в приложении
        // // Коды и значения в группах с кодом 102 определяются в приложении (необязательно)
        // // без значения по умолчанию
        // E102 = 102,
        // // Конец группы, u"}"_s (необязательно)
        // // без значения по умолчанию
        // E102 = 102,
        // // u"{ACAD_REACTORS"_s обозначает начало группы постоянных реакторов AutoCAD. Эта группа присутствует, только если постоянные реакторы были присоединены к данному объекту (необязательно)
        // // без значения по умолчанию

        SoftPointerID = 330, // Идентификатор/дескриптор символьного указателя на словарь владельца (необязательно)
        // без значения по умолчанию

        // E102 = 102,        // Конец группы, u"}"_s (необязательно)
        // // без значения по умолчанию
        // E102 = 102,        // u"{ACAD_XDICTIONARY"_s обозначает начало группы словаря расширения. Эта группа присутствует, только если словарь расширения был прикреплен к объекту (необязательно)
        // // без значения по умолчанию

        HardOwnerID = 360, // Идентификатор/дескриптор жесткого указателя на словарь владельца (необязательно)
        // без значения по умолчанию
        // E102 = 102,
        // // Конец группы, u"}"_s (необязательно)
        // без значения по умолчанию
        // E330 = 330,        // Идентификатор/дескриптор символьного указателя на объект BLOCK_RECORD владельца
        // // не пропускается

        SubclassMarker = 100, // Маркер подкласса (AcDbEntity)
        // не пропускается
        E67 = 67, // Отсутствие значения или ноль указывают на наличие объекта в пространстве модели. 1 указывает на наличие объекта в пространстве листа (необязательно).
        // E0 = 0,
        E410 = 410,
        // Приложение: имя вкладки листа
        // не пропускается
        LayerName = 8, // Имя слоя
        // не пропускается
        LineType = 6, // Имя типа линий (присутствует, если значение — не ПОСЛОЮ). Специальное имя ПОБЛОКУ указывает на плавающий тип линий (необязательно)
        // ПОСЛОЮ
        E347 = 347, // Идентификатор/дескриптор жесткого указателя объекта материала (присутствует, если значение — не ПОСЛОЮ)
        // ПОСЛОЮ
        ColorNumber = 62, // Номер цвета (присутствует, если значение — не ПОСЛОЮ); ноль указывает на цвет ПОБЛОКУ (плавающий); 256 указывает на цвет ПОСЛОЮ; отрицательное значение указывает на то, что слой отключен (необязательно)
        // ПОСЛОЮ
        LineWeight = 370, // Значение перечня веса линий. Сохраняется и перемещается как 16-разрядное целое число.
        // не пропускается
        LineTypeScale = 48, // Масштаб типа линий (необязательно)
        // 1.0
        Visibility = 60, // Видимость объекта (необязательно):
        // 0 = видимые
        // 1 = невидимые
        // 0,
        NumberOfBytes = 92, // Количество байтов в графике объекта прокси, представленной в последующих группах с кодом 310, которые являются записями двоичного уровня (необязательно)
        // без значения по умолчанию
        BinaryChunk = 310, // Графика объекта прокси (несколько строк; макс. 256 символов в каждой строке) (необязательно)
        // без значения по умолчанию
        A24bitColor = 420, // Цветовое 24-битное значение, рассматриваемое в контексте байтов со значением от 0 до 255. Младшим байтом является синее значение, средним байтом — зеленое, а третьему байту соответствует красное значение. Высшим байтом всегда является 0. Групповой код нельзя использовать в пользовательских объектах для собственных данных, так как групповой код зарезервирован для цветовых данных уровня класса AcDbEntity и данных прозрачности уровня класса AcDbEntity
        // без значения по умолчанию
        ColorName = 430, // Имя цвета. Групповой код нельзя использовать в пользовательских объектах для собственных данных, так как групповой код зарезервирован для цветовых данных уровня класса AcDbEntity и данных прозрачности уровня класса AcDbEntity
        // без значения по умолчанию
        TransparencyValue = 440, // Значение прозрачности. Групповой код нельзя использовать в пользовательских объектах для собственных данных, так как групповой код зарезервирован для цветовых данных уровня класса AcDbEntity и данных прозрачности уровня класса AcDbEntity
        // без значения по умолчанию
        PlotStyleID = 390, // Идентификатор/дескриптор объекта стиля печати
        // без значения по умолчанию
        ShadowMode = 284, // Режим теней
        // 0 = отображение отбрасываемой и падающей теней
        // 1 = отображение отбрасываемой тени
        // 2 = отображение падающей тени
        // 3 = игнорирование теней
        // Прим.: Это свойство является устаревшим в программных продуктах на базе AutoCAD начиная с версии 2016. Тем не менее оно поддерживается для обеспечения обратной совместимости с предыдущими версиями.
        // без значения по умолчанию
    };
    Q_ENUM(DataEnum)
    static DataEnum toDataEnum(const QString& key);

    enum Points {
        PrimaryX = 10,
        Other1X = 11,
        Other2X = 12,
        Other3X = 13,
        Other4X = 14,
        Other5X = 15,
        Other6X = 16,
        Other7X = 17,
        Other8X = 18,

        PrimaryY = 20,
        Other1Y = 21,
        Other2Y = 22,
        Other3Y = 23,
        Other4Y = 24,
        Other5Y = 25,
        Other6Y = 26,
        Other7Y = 27,
        Other8Y = 28,

        PrimaryZ = 30,
        Other1Z = 31,
        Other2Z = 32,
        Other3Z = 33,
        Other4Z = 34,
        Other5Z = 35,
        Other6Z = 36,
        Other7Z = 37,
        Other8Z = 38,
    };
};

std::shared_ptr<Entity> createEntity(Entity::Type key, Blocks& blocks, SectionParser* sp);

} // namespace Dxf
