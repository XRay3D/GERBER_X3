/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 21, 2026                                               *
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

// Номер сеанса правки: сливаются только шаги одного сеанса.
int editSession{};

struct Applying {
    Applying() { applying = true, ++editSession; }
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
        , mergeKey_{mergeKey}
        , session_{editSession} { }

    int id() const override { return mergeKey_; }
    bool mergeWith(const QUndoCommand* other) override {
        // Тот же mergeKey -- значит, тоже UndoEdit (других команд с id нет).
        const auto* edit = static_cast<const UndoEdit*>(other);
        const auto& next = edit->states_;
        if(edit->session_ != session_ || next.size() != states_.size()
            || !r::equal(next, states_, {}, &State::id, &State::id))
            return false;
        for(auto&& [state, newer]: v::zip(states_, next)) state.after = newer.after;
        // Вернули то, что было, -- шага нет, стек его уберёт.
        setObsolete(r::all_of(states_, [](const State& state) { return state.before == state.after; }));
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
    int session_;
    bool first_{true};

    void apply(std::string State::* json) {
        const Applying guard;
        std::map<Plugin*, AbstractShape*> touched;
        for(const State& state: states_) {
            auto* shape = App::project().shape(state.id); // могли удалить
            if(!shape) continue;
            // Видимость, редактируемость и выделение -- не правка, отмена их
            // не трогает. Выделение -- последним: его ставит setEditable().
            const bool visible = shape->isVisible(), editable = shape->isEditable(), selected = shape->isSelected();
            shape->curHandle = {};
            shape->deserialize(state.*json);
            shape->setVisible(visible);
            shape->setEditable(editable);
            shape->setSelected(selected);
            App::fileModel().updateNode(shape); // имя надписи и скрипта
            App::fileModel().placeShape(shape); // группа тоже в снимке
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
        , created_{created}
        , selected_{shape->isSelected()} { }

    void undo() override { created_ ? remove() : restore(); }
    void redo() override {
        if(!std::exchange(first_, false)) created_ ? restore() : remove();
    }

private:
    int32_t id_;
    uint32_t type_;
    std::string json_;
    bool created_;
    bool selected_;
    bool first_{true};

    void remove() {
        const Applying guard;
        if(auto* shape = App::project().shape(id_)) {
            json_ = shape->toJson(); // правки после создания тоже вернутся
            selected_ = shape->isSelected();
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
        shape->setSelected(selected_); // иначе редактор правил бы её вместе с выделенными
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

// Видимость и редактируемость -- не правка: снимок от них не зависит. Внутри
// строк JSON кавычки экранированы, так что поля с чужим текстом не спутать.
std::string AbstractShape::makeSnapshot() const {
    std::string json = toJson();
    for(auto&& [off, on]: {std::pair{R"("visible":false)"sv, R"("visible":true)"sv}, {R"("editable":false)"sv, R"("editable":true)"sv}})
        if(const auto pos = json.find(off); pos != json.npos) json.replace(pos, off.size(), on);
    return json;
}

void AbstractShape::syncSnapshot() {
    if(!snapshot_.empty()) snapshot_ = makeSnapshot();
}

void AbstractShape::newEditSession() { ++editSession; }

void AbstractShape::commitEdit(int mergeKey) {
    AbstractShape* const self = this;
    commitEdits(std::span{&self, 1}, mergeKey);
}

void AbstractShape::commitEdits(std::span<AbstractShape* const> shapes, int mergeKey) {
    if(applying || !App::undoStackPtr()) return;
    std::vector<UndoEdit::State> states;
    for(AbstractShape* shape: shapes) {
        if(shape->isDrawing()) continue; // войдёт в шаг «создана»
        std::string now = shape->makeSnapshot();
        if(now == shape->snapshot_) continue;
        states.push_back({shape->id(), std::exchange(shape->snapshot_, now), std::move(now)});
        App::fileModel().updateNode(shape); // имя надписи и скрипта
    }
    if(states.empty()) return;
    App::undoStack().push(new UndoEdit{std::move(states), mergeKey});
    App::project().setChanged();
}

void AbstractShape::pushCreated() {
    snapshot_ = makeSnapshot();
    if(!applying && App::undoStackPtr()) App::undoStack().push(new UndoLife{this, true});
}

void AbstractShape::beforeRemove() {
    if(!applying && !isDrawing() && App::undoStackPtr()) App::undoStack().push(new UndoLife{this, false});
}

} // namespace Shapes
