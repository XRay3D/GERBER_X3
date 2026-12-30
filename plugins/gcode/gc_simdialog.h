/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.0.1                                                           *
 * Date      :  December 29, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include "ggcore_export.h"

#include <QDialog>
#include <QElapsedTimer>
#include <QRgb>
#include <QVector3D>

#include <QColor>
#include <vector>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QSlider;
class QTimer;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace GCode {

class File;
class Viewer3d;

// Предпросмотр обработки: все УП проекта исполняются на заготовке.
//
// Исполняется ТЕКСТ программ -- то, что получит станок, с раскладкой, постом и
// поправкой перекоса; ходы переводятся обратно в систему платы
// (File::boardFromMachine), нижняя сторона -- на нижнюю грань заготовки.
// Заготовка: план -- маркер габаритов, толщина и медь -- из параметров G-кода.
// Материал снимает StockSim в 3D-виде; здесь -- список программ, шкала времени
// и проигрывание.
class GGCORE_EXPORT SimDialog : public QDialog {
    Q_OBJECT

public:
    // Окно одно на программу. only -- отметить единственную УП с этим id.
    static void showFor(QWidget* parent, int32_t only = -1);
    // Что-то из показанного сменилось: текст УП, состав проекта, заготовка.
    // Пересчёт отложенный и один на пачку вызовов; окна нет -- ничего.
    static void projectChanged();

    ~SimDialog() override;

private:
    explicit SimDialog(QWidget* parent);

    // Прямой ход в системе вида (плата минус ноль, z нижней стороны развёрнут).
    struct Chord {
        QVector3D from;
        QVector3D to;
        double begin{}; // от начала программы, с
        double end{};
        float lead{};   // винтовой ход резьбовой фрезы: подъём за оборот, мм
        quint8 flags{}; // StockSim::Flag
        // Доля шапки на концах (StockSim::Sweep): меньше единицы там, где ход
        // без остановки продолжен соседним.
        float capFrom{1.f};
        float capTo{1.f};
    };

    struct Program {
        int32_t id{-1};
        QString name;
        QString tool;
        QRgb color{};
        int side{};
        int starts{1};
        float radius{};
        std::vector<float> profile;
        std::vector<Chord> chords;
        double seconds{}; // вся программа
        double start{};   // место на шкале времени
        bool checked{true};
        bool laser{};
    };

    void refresh();
    Program build(File& file, const QPointF& zero, double thickness) const;
    void fillTree();
    // Шкала времени и траектории по отмеченным программам; рез -- заново.
    void rebuildTimeline(bool toEnd);
    void setTime(double seconds);
    void setPlaying(bool playing);
    void setSpeedIndex(int index);
    void applyLook();
    void pickStockColor();
    void updateTimeLabels();
    Program* programOf(const QTreeWidgetItem* item);

    std::vector<Program> programs_;
    double total_{};
    double time_{};
    // Докуда дорезано: программа и ход в ней.
    size_t cutProgram_{};
    size_t cutChord_{};
    double cutTime_{};
    bool cutReset_{true};
    double thickness_{1.5};

    int speedIndex_{2};
    int32_t only_{-1};
    bool checkClicked_{};
    bool filling_{};

    QTimer* refreshTimer_{};
    QTimer* playTimer_{};
    QElapsedTimer clock_;

    Viewer3d* viewer_{};
    QTreeWidget* tree_{};
    QLabel* lblNotice_{};
    QLabel* lblTime_{};
    QLabel* lblSpeed_{};
    QSlider* slider_{};
    QPushButton* btnPlay_{};
    QDoubleSpinBox* dsbxRapid_{};
    QCheckBox* chbxPaths_{};
    QCheckBox* chbxByProgram_{};
    QCheckBox* chbxNoCopper_{};
    QPushButton* btnStockColor_{};
    QColor stockColor_;
    QComboBox* cbxDetail_{};
};

} // namespace GCode
