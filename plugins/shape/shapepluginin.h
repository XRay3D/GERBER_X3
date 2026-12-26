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

#include "ggcore_export.h"

#include "abstract_shape.h"
#include "ft_view.h"
#include "plugindata.h"

namespace Shapes {
class Node;

// Поле редактора: Ctrl+Z и «Повторить» отменяют правки фигур, а не набор в
// самом поле, а взятый полем фокус начинает новый сеанс правки.
GGCORE_EXPORT void watchField(QWidget* field);

struct Editor : QWidget {
    virtual void add(class AbstractShape* shape) = 0;
    virtual void remove(class AbstractShape* shape) = 0;
    virtual void updateData() = 0;
    // Выделенную фигуру изменили мимо редактора: мышью, отменой, координатами
    // ручки. Выбор фигур прежний -- новы только числа и, может быть, их набор.
    virtual void geometryChanged() { updateData(); }
};

class GGCORE_EXPORT Plugin : public QObject, public PluginData {
    Q_OBJECT

    // std::atomic<AbstractShape*> item {};
    friend class AbstractShape;
    AbstractShape* item{};
    void setItem(AbstractShape* shape);
    void requestEditor() { emit showEditor(editor()); }
    void finishShape();
    static void selectOnly(AbstractShape* shape);

public:
    explicit Plugin();
    virtual ~Plugin() = default;

    void addPoint(const QPointF& point);
    void updPoint(const QPointF& point);
    void finalizeShape();
    bool isDrawing() const { return item; }
    // Отмена, пока фигура рисуется: снять последнюю поставленную точку, а с
    // первой -- и саму фигуру. Рисование остаётся включённым.
    void undoPoint();
    // Фигура с кнопки «Add New» редактора: готова сразу, без щелчков.
    void addNewShape(AbstractShape* shape);

    virtual QIcon icon() const = 0;
    [[nodiscard]] virtual AbstractShape* createShape(const QPointF& point = {}) = 0;
    virtual uint32_t type() const = 0;
    // Стабильное имя типа для "type" в JSON-проекте: "Circle", "Rectangle"...
    // Диспетчеризация при загрузке — сканом App::shapePlugins() по этому имени
    // (у шейпов type() — маленький int из Gi::Type, а не хэш имени).
    [[nodiscard]] virtual std::string_view typeName() const { return {}; }
    virtual Editor* editor() = 0;

    void createMainMenu(QMenu& menu, FileTree::View* tv);
    QString folderName() const;

signals:
    void actionUncheck(bool = false);
    void drawingChanged(); // фигуру начали или закончили рисовать
    void showEditor(QWidget*);

protected:
    enum {
        IconSize = 24
    };
};

} // namespace Shapes

#define ShapePlugin_iid "ru.xray3d.XrSoft.GGEasy.Plugin"

Q_DECLARE_INTERFACE(Shapes::Plugin, ShapePlugin_iid)
