/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 13, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include "gc_moves.h"
#include "gc_stocksim.h"

#include <QMatrix4x4>
#include <QOpenGLBuffer>
#include <QOpenGLExtraFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QOpenGLWidget>
#include <QRectF>
#include <QVector3D>

#include <memory>
#include <optional>
#include <vector>

class QPropertyAnimation;

namespace GCode {

// Отрезок траектории инструмента: концы в миллиметрах и номер строки УП
// (нумерация с нуля, совпадает с номером блока QTextDocument), из которой
// отрезок получен. Дуги разбиваются на несколько отрезков с одним и тем же
// lineNo, поэтому lineNo по вектору не убывает — на этом построен поиск
// диапазона подсветки.
struct PathSegment {
    QVector3D from;
    QVector3D to;
    int lineNo;
    bool rapid; // G0 — холостой ход
};

// Просмотрщик управляющей программы в 3D в духе Candle.
// Все цвета берутся из настроек приложения (GuiColors):
//   Background — фон, ToolPath — рабочие ходы, G0 — холостые ходы,
//   Grid01/Grid05/Grid10 — сетка, CutArea — габаритный параллелепипед,
//   Pin — подсветка выбранных строк УП,
//   Home — маркер положения инструмента в начале подсвеченного участка.
//   SyntaxX/SyntaxY/SyntaxZ — стрелки осей в начале координат: те же цвета у
//   букв X, Y, Z в тексте УП, так стрелки читаются заодно с ним.
//
// Дуги G2/G3 рисуются одним из двух способов. Если видеокарта даёт контекст
// OpenGL 4.0 core, дуга уходит на GPU одним патчем и разбивается тесселятором
// под экранную длину — кривая гладкая на любом увеличении. Иначе дуга бьётся на
// хорды на CPU, а разбиение пересчитывается при изменении масштаба, чтобы
// прогиб хорды оставался меньше пикселя. Способ выбирается в конструкторе:
// формат контекста нужно запросить до создания окна.
class Viewer3d : public QOpenGLWidget, protected QOpenGLExtraFunctions {
    Q_OBJECT
    // Точка интереса камеры вынесена в свойство ради QPropertyAnimation:
    // плавный подвод к подсвеченному месту -- это её анимация.
    Q_PROPERTY(QVector3D cameraCenter READ cameraCenter WRITE setCameraCenter FINAL)

public:
    enum ViewPreset {
        Isometric,
        Top,
        Front,
        Left,
    };
    Q_ENUM(ViewPreset)

    explicit Viewer3d(QWidget* parent = nullptr);
    ~Viewer3d() override;

    // Разобрать текст УП и построить траекторию. Камера вписывается только в
    // первую: пересчитанная УП показывается с того же места.
    void setProgramText(const QString& text);
    // Готовые ходы вместо текста: несколько программ в одной системе координат
    // (предпросмотр обработки). lineNo здесь -- любая неубывающая метка, её
    // вернёт lineSelected.
    void setMoves(std::vector<PathMove> moves);

    // Слой заготовки (снятие материала). Включается до первого показа окна;
    // рисуется под траекторией. Уровень показа известен после создания
    // контекста -- о нём скажет simulationReady.
    StockSim* enableSimulation();
    StockSim* simulation() const { return sim_.get(); }
    StockSim::Look& stockLook() { return stockLook_; }
    // Габарит, который камера вписывает вместе с траекторией: заготовка.
    void setExtraBounds(const QVector3D& min, const QVector3D& max);

    // Инструмент в точке tip: каркас по профилю (Tool::profile). У нижней
    // стороны платы фреза подходит снизу.
    struct ToolMarker {
        QVector3D tip;
        float radius{};
        std::vector<float> profile;
        bool fromBelow{};
    };
    void setToolMarker(std::optional<ToolMarker> marker);

    void setPathsVisible(bool visible);
    bool pathsVisible() const { return pathsVisible_; }
    // Подсветить отрезки, полученные из строк [first, last] текста УП.
    // Отрицательный first снимает подсветку.
    void setHighlightedLines(int first, int last);
    // Перечитать цвета из настроек и перестроить буферы.
    void updateColors();

    void fitToView();
    void setViewPreset(ViewPreset preset);

    QVector3D cameraCenter() const { return center_; }
    void setCameraCenter(const QVector3D& center);

    // Подвести камеру к началу подсвеченного участка, не меняя ни ракурса, ни
    // масштаба. Плавно или рывком -- по настройке "Smooth scaling / shearing".
    // Без подсветки не делает ничего.
    void centerOnHighlight();
    void setRapidsVisible(bool visible);
    bool rapidsVisible() const { return rapidsVisible_; }

    // Перспективная или ортогональная проекция; состояние запоминается в
    // настройках приложения.
    void setPerspective(bool enabled);
    bool perspective() const { return perspective_; }

    // Дуги считает GPU (аппаратная тесселяция), а не CPU.
    bool hardwareTessellation() const { return tessellation_; }

signals:
    // Пользователь ткнул мышью в отрезок траектории.
    void lineSelected(int lineNo);
    // Контекст создан: слой заготовки знает, чем его покажут.
    void simulationReady(GCode::StockSim::Level level);

protected:
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void paintGL() override;

    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    // Вершина с собственным цветом; раскладка совпадает с атрибутами шейдера.
    struct Vertex;
    // Отрезок одного цвета -- две вершины в out.
    static void appendLine(std::vector<Vertex>& out, QVector3D a, QVector3D b, const QColor& c);
    struct Vertex {
        float x, y, z;
        float r, g, b, a;
    };

    // Патч дуги для аппаратной тесселяции: одна вершина на дугу.
    struct ArcVertex {
        float cx, cy, cz; // центр
        float r, g, b, a; // цвет
        float start;      // начальный угол, рад
        float sweep;      // разворот со знаком, рад
        float radius;     //
        float plane;      // индекс плоскости дуги
        float n0, n1;     // координата по нормальной оси: начало и конец
    };

    void buildPathVertices();
    void addArcPatch(std::vector<ArcVertex>& out, const PathMove& move, const QColor& color);
    void buildAuxVertices();
    void buildGizmoVertices();
    void buildHighlightVertices();
    void buildToolVertices();
    // Габариты, вспомогательная геометрия и камера под новые moves_.
    void movesChanged();
    // moves_ -> segments_ с заданным допуском на прогиб хорды, мм.
    void tessellate(double tolerance);
    // Пересчитать разбиение дуг под текущий масштаб (только программный режим).
    void updateTessellation();
    // Размер экранного пикселя в мм на расстоянии точки интереса.
    float worldPerPixel() const;

    void drawVertices(QOpenGLBuffer& buffer, const std::vector<Vertex>& data, bool& dirty);
    void drawArcs(QOpenGLBuffer& buffer, const std::vector<ArcVertex>& data, bool& dirty);
    // Единичный вектор от точки интереса к камере.
    QVector3D cameraDir() const;
    QMatrix4x4 mvpMatrix() const;
    // Номер строки ближайшего к точке pos отрезка или -1.
    int pickLine(QPointF pos) const;

    std::vector<PathMove> moves_;          // разобранная УП
    std::vector<PathSegment> segments_;    // разбиение moves_ на хорды: пикинг и линии
    std::vector<Vertex> pathVertices_;     // траектория
    std::vector<Vertex> auxVertices_;      // сетка и габариты
    std::vector<Vertex> gizmoVertices_;    // стрелки осей с буквами
    std::vector<Vertex> hlVertices_;       // подсветка + маркер инструмента
    std::vector<Vertex> toolVertices_;     // каркас инструмента (предпросмотр обработки)
    std::vector<ArcVertex> arcVertices_;   // дуги траектории (патчи)
    std::vector<ArcVertex> hlArcVertices_; // подсвеченные дуги (патчи)

    QOpenGLShaderProgram program_;
    QOpenGLShaderProgram arcProgram_; // с тесселяцией; пуста в программном режиме
    QOpenGLVertexArrayObject vao_;
    QOpenGLBuffer pathBuffer_{QOpenGLBuffer::VertexBuffer};
    QOpenGLBuffer auxBuffer_{QOpenGLBuffer::VertexBuffer};
    QOpenGLBuffer gizmoBuffer_{QOpenGLBuffer::VertexBuffer};
    QOpenGLBuffer hlBuffer_{QOpenGLBuffer::VertexBuffer};
    QOpenGLBuffer toolBuffer_{QOpenGLBuffer::VertexBuffer};
    QOpenGLBuffer arcBuffer_{QOpenGLBuffer::VertexBuffer};
    QOpenGLBuffer hlArcBuffer_{QOpenGLBuffer::VertexBuffer};
    bool pathDirty_{true};
    bool auxDirty_{true};
    bool gizmoDirty_{true};
    bool hlDirty_{true};
    bool toolDirty_{true};
    bool arcDirty_{true};
    bool hlArcDirty_{true};

    bool tessellation_{};     // дуги считает GPU
    double tessTolerance_{};  // текущий допуск программного разбиения, мм
    float lineWidthMax_{1.f}; // предел glLineWidth у контекста

    // Габариты траектории.
    QVector3D bbMin_{};
    QVector3D bbMax_{};
    float sceneRadius_{10.f};
    QRectF framed_; // план траектории, на которую наведена камера

    // Камера: точка интереса, азимут/возвышение в градусах и удаление.
    QVector3D center_{};
    float yaw_{-45.f};
    float pitch_{30.f};
    float distance_{50.f};
    static constexpr float fov_{45.f};

    // Подсвеченные строки УП.
    int hlFirstLine_{-1};
    int hlLastLine_{-1};
    // Начало подсвеченного участка -- туда же поставлен маркер инструмента и
    // туда ведёт centerOnHighlight. Считается в buildHighlightVertices, чтобы
    // не искать нужные перемещения второй раз.
    QVector3D hlAnchor_{};
    bool hlAnchorValid_{};
    // Одна анимация на всё время жизни: перезапуск на каждом шаге курсора
    // дешевле, чем плодить объекты, и старая анимация не тянет камеру назад.
    QPropertyAnimation* centerAnimation_{};

    std::unique_ptr<StockSim> sim_;
    StockSim::Look stockLook_;
    std::optional<ToolMarker> toolMarker_;
    QVector3D extraMin_{};
    QVector3D extraMax_{};
    bool extraBounds_{};
    bool pathsVisible_{true};

    bool rapidsVisible_{true};
    bool perspective_{true};
    bool viewTouched_{}; // пока камеру не крутили руками, вписываем при resize
    QPoint lastMousePos_;
    QPoint pressPos_;
    bool dragged_{};
};

} // namespace GCode
