/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  December 2026                                                   *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
// Отмена для фигур -- на JSON-снимках той же сериализации, что и проект:
// одна команда на правку любого типа фигуры и две на её жизнь (создание,
// удаление). Фигуры команды помнят по id: сама фигура живёт меньше команды
// (удалена, возвращена другим объектом), а id при возврате прежний.
#include "abstract_shape.h"
#include "ft_model.h"
#include "project.h"

#include <QUndoStack>
#include <map>

namespace Shapes {

namespace {

// Команда сейчас применяет снимок: её собственные правки и удаления не
// должны записывать новых шагов.
bool applying{};

struct Applying {
    Applying() { applying = true; }
    ~Applying() { applying = false; }
};

// Редактор один на тип фигур: перечитать его хватит по одной фигуре типа.
void notifyEditors(const std::map<Plugin*, AbstractShape*>& touched) {
    for(auto [plugin, shape]: touched)
        if(auto* editor = plugin->editor(); editor && editor->isVisible()) editor->geometryChanged();
}

} // namespace

// Правка: снимки «до» и «после» каждой фигуры.
struct UndoEdit final : QUndoCommand {
    struct State {
        int32_t id;
        std::string before, after;
    };

    UndoEdit(std::vector<State>&& states, int mergeKey)
        : QUndoCommand{QObject::tr("Edit shape")}
        , states_{std::move(states)}
        , mergeKey_{mergeKey} { }

    int id() const override { return mergeKey_; }
    bool mergeWith(const QUndoCommand* other) override {
        // Тот же mergeKey -- значит, тоже UndoEdit (других команд с id нет).
        const auto& next = static_cast<const UndoEdit*>(other)->states_;
        if(next.size() != states_.size()
            || !r::equal(next, states_, {}, &State::id, &State::id))
            return false;
        for(auto&& [state, newer]: v::zip(states_, next)) state.after = newer.after;
        return true;
    }
    void undo() override { apply(&State::before); }
    // Первый redo приходит из push(): правка уже сделана.
    void redo() override {
        if(!std::exchange(first_, false)) apply(&State::after);
    }

private:
    std::vector<State> states_;
    int mergeKey_;
    bool first_{true};

    void apply(std::string State::* json) {
        const Applying guard;
        std::map<Plugin*, AbstractShape*> touched;
        for(const State& state: states_) {
            auto* shape = App::project().shape(state.id); // могли удалить
            if(!shape) continue;
            // Видимость и редактируемость -- не правка: снимок их хранит, но
            // отмена геометрии их не трогает.
            const bool visible = shape->isVisible(), editable = shape->isEditable();
            shape->curHandle = {};
            shape->deserialize(state.*json);
            shape->setVisible(visible);
            shape->setEditable(editable);
            shape->snapshot_ = state.*json;
            touched[shape->plugin] = shape;
        }
        notifyEditors(touched);
        App::project().setChanged();
    }
};

// Создание (alive после redo) или удаление фигуры.
struct UndoLife final : QUndoCommand {
    UndoLife(const AbstractShape* shape, bool created)
        : QUndoCommand{created ? QObject::tr("Add shape") : QObject::tr("Delete shape")}
        , id_{shape->id()}
        , type_{shape->type()}
        , json_{shape->toJson()}
        , created_{created} { }

    void undo() override { created_ ? remove() : restore(); }
    void redo() override {
        if(!std::exchange(first_, false)) created_ ? restore() : remove();
    }

private:
    int32_t id_;
    uint32_t type_;
    std::string json_;
    bool created_;
    bool first_{true};

    void remove() {
        const Applying guard;
        if(auto* shape = App::project().shape(id_)) {
            json_ = shape->toJson(); // правки после создания тоже вернутся
            App::fileModel().removeNode(shape);
        }
    }
    void restore() {
        const Applying guard;
        auto* plugin = App::shapePlugin(int(type_));
        if(!plugin || App::project().shape(id_)) return;
        auto* shape = plugin->createShape({std::nan(""), std::nan("")});
        shape->deserialize(json_); // postLoad ставит id, видимость, снимок
        App::project().insertShape(shape);
        notifyEditors({{plugin, shape}});
    }
};

std::string AbstractShape::toJson() const {
    Serial::Writer sb;
    sb.start_object();
    sb.append_raw("\"type\":");
    sb.escape_and_append_with_quotes(plugin->typeName());
    serialize(sb);
    sb.end_object();
    std::string_view view;
    if(sb.view().get(view)) return {};
    return std::string{view};
}

void AbstractShape::commitEdit(int mergeKey) {
    AbstractShape* const self = this;
    commitEdits(std::span{&self, 1}, mergeKey);
}

void AbstractShape::commitEdits(std::span<AbstractShape* const> shapes, int mergeKey) {
    if(applying || !App::undoStackPtr()) return;
    std::vector<UndoEdit::State> states;
    for(AbstractShape* shape: shapes) {
        std::string now = shape->toJson();
        if(now == shape->snapshot_) continue;
        states.push_back({shape->id(), std::exchange(shape->snapshot_, now), std::move(now)});
    }
    if(!states.empty()) App::undoStack().push(new UndoEdit{std::move(states), mergeKey});
}

void AbstractShape::pushCreated() {
    snapshot_ = toJson();
    if(!applying && App::undoStackPtr()) App::undoStack().push(new UndoLife{this, true});
}

void AbstractShape::beforeRemove() {
    if(!applying && App::undoStackPtr()) App::undoStack().push(new UndoLife{this, false});
}

} // namespace Shapes
