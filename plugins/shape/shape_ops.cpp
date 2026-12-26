/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.14                                                          *
 * Date      :  December 26, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "shape_ops.h"

#include "abstract_shape.h"
#include "ft_model.h"
#include "project.h"
#include "shapepluginin.h"

#include <QUndoStack>
#include <set>

namespace Shapes {

namespace {

std::vector<AbstractShape*> selectedShapes() {
    return {std::from_range, App::project().shapes() | v::filter([](const AbstractShape* s) { return s->isSelected() && s->isVisible(); })};
}

// Рисуемая фигура входит в операцию такой, какая она сейчас на экране.
void finishDrawing() {
    for(auto& [type, plugin]: App::shapePlugins())
        if(plugin->isDrawing()) plugin->finalizeShape();
}

int32_t freeGroup() {
    int32_t last{};
    for(const AbstractShape* shape: App::project().shapes()) last = std::max(last, shape->group());
    return last + 1;
}

void setGroup(const std::vector<AbstractShape*>& shapes, int32_t group) {
    for(AbstractShape* shape: shapes) shape->setGroup(group);
    AbstractShape::commitEdits(shapes);
    for(AbstractShape* shape: shapes) App::fileModel().placeShape(shape);
}

} // namespace

QString groupSelected() {
    finishDrawing();
    const std::vector<AbstractShape*> shapes = selectedShapes();
    if(shapes.size() < 2) return QObject::tr("Select at least two shapes");
    if(const int32_t group = shapes.front()->group(); group && r::all_of(shapes, [group](const AbstractShape* s) { return s->group() == group; }))
        return QObject::tr("The shapes are already grouped");
    App::undoStack().beginMacro(QObject::tr("Group shapes"));
    setGroup(shapes, freeGroup());
    App::undoStack().endMacro();
    return {};
}

QString ungroupSelected() {
    finishDrawing();
    std::set<int32_t> groups;
    for(const AbstractShape* shape: selectedShapes())
        if(shape->group()) groups.insert(shape->group());
    if(groups.empty()) return QObject::tr("Select a group");
    ungroup(std::vector<int32_t>{std::from_range, groups});
    return {};
}

void ungroup(std::span<const int32_t> groups) {
    const std::vector<AbstractShape*> shapes{std::from_range, App::project().shapes() | v::filter([groups](const AbstractShape* s) { return s->group() && r::contains(groups, s->group()); })};
    if(shapes.empty()) return;
    App::undoStack().beginMacro(QObject::tr("Ungroup shapes"));
    setGroup(shapes, 0);
    App::undoStack().endMacro();
}

} // namespace Shapes
