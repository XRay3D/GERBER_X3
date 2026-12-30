/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "gc_form.h"
#include "gc_holewatch.h"
#include "gc_plugin.h"
#include "thr_file.h"

namespace Ui {
class ThreadForm;
}

class QCheckBox;

namespace Threading {

// using PosOrPath = std::variant<const QPointF, const QPolygonF>;
// using Key = std::tuple<int, double, bool, QString>;
// struct Val {
// mvector<PosOrPath> posOrPath;
// Paths64 draw;
// };
// using Preview = std::map<Key, Val>;

class Model;
class Header;

class Form final : public GCode::Form {
    Q_OBJECT

public:
    explicit Form(GCode::Plugin* plugin);
    ~Form() override;

    // keep -- файл, который остаётся выбранным, если отверстия в нём ещё есть.
    void updateFiles(int32_t keep = -2);
    static bool canToShow();

private:
    Ui::ThreadForm* ui;
    class Model* model = nullptr;
    GCode::HoleWatch* holeWatch{};
    void holesChanged(); // пока форма открыта
    int32_t sourceId() const;
    class AbstractFile* sourceFile() const;
    class Header* header;
    class QCheckBox* checkBox;
    GCode::SideOfMilling side = GCode::Inner;
    // УП, пересчитанные за текущий показ формы: id проекта по источнику (файл
    // из cbxFile), инструменту, глубине «Авто» и стороне, чтобы повторный
    // "Create" ЗАМЕНЯЛ их, а не плодил дубли. Сбрасывается в
    // showEvent() -- после закрытия/переоткрытия формы снова add-new.
    std::map<std::tuple<int32_t, Tool::ID, double, Side>, int32_t> createdFileIds_;

    void initToolTable();

    void on_cbxFileCurrentIndexChanged();
    void on_doubleClicked(const QModelIndex& current);
    void on_selectionChanged(const QItemSelection& selected, const QItemSelection& deselected);
    void on_customContextMenuRequested(const QPoint& pos);
    void customContextMenuRequested(const QPoint& pos);
    void chooseToolForSelected();

    void pickUpTool();
    double rowDepth(const struct Row& row) const;
    void updateState();
    void updateMilling(); // попутное или встречное -- при этих переключателях
    //////////
    void errorOccurred();

    QModelIndexList selectedIndexes() const;

    inline void zoomToSelected();

protected:
    // FormsUtil interface
    void computePaths() override;
    void updateName() override;
    void updateAutoDepth() override;
    bool ownDepths() const override { return true; }
    GCode::FormParams ownParams() override;
    void applyParams(const Cli::Values& values) override;
    // QWidget interface
    void showEvent(QShowEvent* event) override {
        if(event->spontaneous()) return GCode::Form::showEvent(event); // окно развернули: таблица цела
        updateFiles();
        createdFileIds_.clear();
        // Базовая, а не event->accept(): в GCode::Form::showEvent сбрасывается
        // режим правки, иначе форма молча перепишет УП из прошлого сеанса.
        GCode::Form::showEvent(event);
    }
    void hideEvent(QHideEvent* event) override;

public:
    void editFile(GCode::File* file) override;
};

class Plugin final : public GCode::Plugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID GCodeInterface_iid FILE "description.json")
    Q_INTERFACES(GCode::Plugin)

    // GCode::Plugin interface
    Form form{this};

public:
    QAction* addAction(QMenu* menu, QToolBar* toolbar) override {
        auto action = GCode::Plugin ::addAction(menu, toolbar);
        action->setData(true);
        return action;
    }
    QIcon icon() const override { return QIcon::fromTheme(u"thread-path"_s); }
    QKeySequence keySequence() const override { return {u"Ctrl+Shift+H"_s}; }
    QWidget* createForm() override { return &form; }
    QString gcName() const override { return u"Threading"_s; }
    bool canToShow() const override { return Form::canToShow(); }
    uint32_t type() const override { return THREAD; }
    AbstractFile* loadFile(std::string_view json) const override { return Serial::load<File>(json); }
    std::string_view typeName() const override { return Serial::typeNameOf<File>(); }
};

} // namespace Threading

#include "app.h"
