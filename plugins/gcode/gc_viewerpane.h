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

#include <QWidget>

class QHBoxLayout;

namespace GCode {

class Viewer3d;

// 3D-вид с рядом кнопок над ним: ракурсы, холостые ходы, перспектива. Общий
// для просмотра одной УП и для предпросмотра обработки. Без рабочего OpenGL
// вместо вида -- пояснение, а viewer() и toolLayout() пусты.
class ViewerPane : public QWidget {
    Q_OBJECT

public:
    // stock -- со слоем заготовки (снятие материала).
    explicit ViewerPane(bool stock, QWidget* parent = nullptr);

    Viewer3d* viewer() const { return viewer_; }
    // Ряд кнопок: окно дописывает сюда свои, перед растяжкой в конце.
    void addToolWidget(QWidget* widget);

private:
    Viewer3d* viewer_{};
    QHBoxLayout* toolLayout_{};
};

} // namespace GCode
