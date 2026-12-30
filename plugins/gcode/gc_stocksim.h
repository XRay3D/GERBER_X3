/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.1.0                                                           *
 * Date      :  December 29, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include "ggcore_export.h"

#include <QColor>
#include <QMatrix4x4>
#include <QOpenGLBuffer>
#include <QOpenGLExtraFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QRectF>
#include <QSize>
#include <QRect>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>

#include <span>
#include <vector>

namespace GCode {

// Снятие материала с заготовки на видеокарте.
//
// Заготовка -- брусок: план rect, толщина thickness, верхняя грань на z = 0.
// Что с неё снято, хранят две карты глубин, сверху и снизу: тексель -- самый
// глубокий рез над ним. Ход инструмента рисуется в карту «капсулой», глубину в
// каждом текселе считает шейдер по профилю инструмента, тест глубины оставляет
// самое глубокое. Поэтому порядок ходов не важен, а повторный рез ничего не
// портит: карту можно дорисовывать по мере проигрывания.
//
// Показ -- две сетки, смещённые по картам: аппаратной тесселяцией или, без
// неё, вершинным шейдером. Там, где резы сверху и снизу встретились, дыра.
//
// Все вызовы, кроме setStock/setTools/clear/cut, -- при текущем контексте GL.
class GGCORE_EXPORT StockSim : protected QOpenGLExtraFunctions {
public:
    enum Level {
        None,         // контекст беден: материала нет
        Grid,         // постоянная сетка, смещение в вершинном шейдере
        Tessellation, // патчи, разбиение по экранному размеру
    };

    enum Side : quint8 {
        Top,
        Bottom,
    };

    enum Flag : quint8 {
        Rapid = 1,    // холостой ход: режет -- значит врезание
        Burn = 2,     // лазер: след на поверхности, материал на месте
        Thread = 4,   // винтовой ход резьбовой фрезы: на стенке рисуются витки
        LeftHand = 8, // левая резьба
    };

    struct Stock {
        QRectF rect;             // план, мм
        double thickness{1.5};   // мм
        double copper{0.035};    // толщина меди на гранях, мм
        bool operator==(const Stock&) const = default;
    };

    // Режущая часть: наибольший радиус и высота над кончиком по радиусу --
    // равномерная таблица от оси до radius (Tool::profile).
    struct Cutter {
        float radius{};
        std::vector<float> profile;
    };

    // Прямой ход в системе заготовки: xy -- мм, z -- глубина кончика от своей
    // грани, вниз положительная (у нижней стороны -- вверх, в материал).
    struct Sweep {
        QVector3D from;
        QVector3D to;
        QRgb color{};     // цвет программы
        float lead{};     // резьба: подъём винта за оборот, мм
        quint16 cutter{}; // индекс в setTools
        quint8 side{};
        quint8 flags{};
        quint8 starts{1}; // резьба: число заходов
        // Доля полукруглой «шапки» на концах хода, 0..1 от радиуса. Соседние
        // хорды дуги перекрываются шапками почти целиком; где ход продолжен
        // следующим под углом a, хватает tg(a / 2) -- остальное срежет сосед
        // (jointCap). Обрезать можно только тот конец, где ход глубже всего:
        // у наклонного хода под шапкой мелкого конца режет ещё и сам ход.
        float capFrom{1.f};
        float capTo{1.f};
    };

    struct Look {
        QColor copper{184, 115, 51};
        QColor substrate{96, 124, 62};
        bool bare{}; // меди на заготовке нет: вся она -- цвета substrate
        QColor alarm{230, 30, 30};
        bool byProgram{}; // красить снятое цветом программы
    };

    StockSim();
    ~StockSim();

    // Доля шапки (Sweep::capFrom, capTo) на стыке двух ходов, идущих в плане
    // вдоль before и after: tg половины угла поворота, с малым запасом. Годится
    // ходам одной программы с одинаковыми флагами, и только концу, где ход не
    // мельче, чем на другом своём конце.
    static float jointCap(const QVector2D& before, const QVector2D& after);

    // Собрать шейдеры под контекст. tessellation -- пробовать аппаратную
    // тесселяцию (нужен OpenGL 4.0 или ES 3.2); не вышло -- постоянная сетка.
    Level init(bool tessellation);
    Level level() const { return level_; }
    // Освободить всё, что живёт в контексте.
    void destroy();

    // Заготовка и размер карты по длинной стороне, текселей. Карты очищаются.
    void setStock(const Stock& stock, int resolution);
    const Stock& stock() const { return stock_; }
    void setTools(std::vector<Cutter> cutters);
    // Вернуть заготовку целой; ходы, ждущие реза, отбрасываются.
    void clear();
    // Добавить ходы: срежутся при ближайшем render().
    void cut(std::span<const Sweep> sweeps);
    bool pending() const { return clear_ || !queue_[Top].empty() || !queue_[Bottom].empty(); }

    // Срезать накопленное и нарисовать заготовку в targetFbo. Большая очередь
    // режется частями, по куску на кадр: одно задание на секунды занимает
    // видеокарту целиком, и замирает не только это окно. Пока pending(), кадр
    // надо повторять.
    // eye: при w = 1 -- точка камеры, при w = 0 -- направление на камеру
    // (параллельная проекция, где точки камеры нет).
    void render(const QMatrix4x4& mvp, const QVector4D& eye, QSize viewport, GLuint targetFbo, const Look& look);

    // Размер текселя карты, мм.
    double texel() const { return texel_; }
    QSize mapSize() const { return mapSize_; }
    // Проба: карта глубин стороны, мм, построчно снизу вверх. Только обычный
    // OpenGL (у ES глубину из буфера не прочесть); накопленное перед этим режется.
    std::vector<float> readDepth(Side side);

private:
    struct Map {
        GLuint fbo{};
        GLuint depth{};
        GLuint color{};
        GLuint aux{};
        GLuint pyramid{};    // усреднённые глубины с уровнями -- для дальнего вида
        GLuint pyramidFbo{}; // рисование в её нулевой уровень
    };
    struct Instance;

    bool buildPrograms(bool tessellation);
    void createMaps();
    void destroyMaps();
    void uploadTools();
    void buildMesh();
    void flush(bool everything = false);
    void markRelief(const Sweep& sweep, float d0, float d1);
    void uploadRelief();
    void updatePyramids();
    void drawFace(QOpenGLShaderProgram& program, int face);

    Level level_{None};
    bool es_{};
    Stock stock_;
    int resolution_{4096};
    QSize mapSize_;
    double texel_{};
    bool mapsDirty_{true};
    bool toolsDirty_{true};
    bool meshDirty_{true};
    bool clear_{true};

    std::vector<Cutter> cutters_;
    std::vector<bool> flatCutter_; // торец плоский: глубина реза не зависит от расстояния до оси
    std::vector<Sweep> queue_[2];
    size_t done_[2]{};       // сколько ходов очереди уже срезано
    double budget_{4e6};     // фрагментов реза на кадр; подстраивается под видеокарту
    std::vector<Instance> instances_;

    Map maps_[2];
    GLuint profileTex_{};
    int profileRows_{};

    // Тесселяция дробит мелко только клетки, где рельеф: стенка, скос, кромка.
    // Нетронутая клетка и ровное дно остаются одним четырёхугольником.
    struct Cell {
        float cover{}; // самый глубокий ровный рез, накрывший клетку целиком, мм
        float touch{}; // самый глубокий из задевших её
        bool flat() const { return touch <= cover + 1e-4f; }
    };
    std::vector<Cell> cells_[2]; // по сторонам, построчно
    QSize patches_;
    std::vector<quint8> relief_; // отметки клеток, построчно
    GLuint reliefTex_{};
    bool reliefDirty_{true};

    QSize pyramidSize_; // нулевой уровень пирамид: половина карты
    bool pyramids_{};
    QRect dirty_;       // что в картах изменилось с последнего пересчёта пирамид, тексели

    QOpenGLShaderProgram cutProgram_;
    QOpenGLShaderProgram pyramidProgram_;
    QOpenGLShaderProgram showProgram_;
    QOpenGLVertexArrayObject cutVao_;
    QOpenGLVertexArrayObject screenVao_; // пустой: треугольник на весь кадр строит шейдер
    QOpenGLVertexArrayObject meshVao_;
    QOpenGLVertexArrayObject wallVao_;
    QOpenGLBuffer cornerBuffer_{QOpenGLBuffer::VertexBuffer};
    QOpenGLBuffer instanceBuffer_{QOpenGLBuffer::VertexBuffer};
    QOpenGLBuffer meshBuffer_{QOpenGLBuffer::VertexBuffer};
    QOpenGLBuffer meshIndex_{QOpenGLBuffer::IndexBuffer};
    QOpenGLBuffer wallBuffer_{QOpenGLBuffer::VertexBuffer};
    int meshIndices_{};
    float maxTessLevel_{64.f};
};

} // namespace GCode
