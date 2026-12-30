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
#pragma once

#include "drill_file.h"
#include "gc_form.h"
#include "gc_holewatch.h"
#include "gc_plugin.h"
#include <QApplication>
#include <QComboBox>
#include <QLabel>
#include <QVBoxLayout>
#include <deque>

namespace Ui {
class DrillForm;
}

class QCheckBox;

namespace Drilling {

// using PosOrPath = std::variant<const QPointF, const QPolygonF>;
// using Key = std::tuple<int, double, bool, QString>;
// struct Val {
// std::vector<PosOrPath> posOrPath;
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
    Ui::DrillForm* ui;
    class Model* model = nullptr;
    GCode::HoleWatch* holeWatch{};
    void holesChanged(); // пока форма открыта
    int32_t sourceId() const;
    class AbstractFile* sourceFile() const;
    class Header* header;
    class QCheckBox* checkBox;
    GCType worckType = GCType::Drill;
    GCode::SideOfMilling side = GCode::Inner;
    // УП, пересчитанные за текущий показ формы: id проекта по источнику (файл из
    // cbxFile) и инструменту, чтобы повторный Create ЗАМЕНЯЛ их, а не плодил
    // дубли. Тем же сверлом по другому файлу -- другая УП. Две карты, а не одна --
    // ветка пазов (worckType == Drill) и ветка простых отверстий ("other",
    // тот же worckType) считают НЕЗАВИСИМЫЕ pathsMap и могут за один клик дать
    // по файлу на один toolId из каждой; смешивать их id в одном ключе нельзя.
    // Сбрасываются в showEvent() -- после закрытия/переоткрытия формы снова add-new.
    using CreatedFiles = std::map<std::tuple<int32_t, Tool::ID, double, Side>, int32_t>; // и глубине, если она «Авто», и стороне
    CreatedFiles createdSlotFileIds_;
    CreatedFiles createdDrillFileIds_;

    void initToolTable();

    void on_cbxFileCurrentIndexChanged();
    void on_doubleClicked(const QModelIndex& current);
    void on_selectionChanged(const QItemSelection& selected, const QItemSelection& deselected);
    void on_customContextMenuRequested(const QPoint& pos);
    void customContextMenuRequested(const QPoint& pos);
    void chooseToolForSelected();
    // Чем можно обработать строку: пазы -- только фреза, отверстия -- по режиму.
    std::vector<Tool::Type> suitableTools(bool slot) const;

    void pickUpTool();
    double rowDepth(const struct Row& row) const;
    void updateState();
    //////////
    void errorOccurred();

    QModelIndexList selectedIndexes() const;

    inline void zoomToSelected();

protected:
    // FormsUtil interface
    void computePaths() override;
    void updateAutoDepth() override;
    bool ownDepths() const override { return true; }
    double finishDiameter() const override;
    void updateName() override;
    GCode::FormParams ownParams() override;
    void applyParams(const Cli::Values& values) override;
    bool busy() const override { return GCode::Form::busy() || jobQueued_; }
    // Файлы, созданные чужим Creator'ом (Profile/PocketOffset), тоже должны
    // унести с собой строки таблицы -- поэтому обработчик расширяется.
    void fileHandler(GCode::File* file) override;

    // Строки таблицы с данными индексами -- в том виде, в каком их надо будет
    // восстановить при правке.
    std::vector<RowRef> rowRefs(const std::vector<int>& indexes) const;
    // Положить УП сверловки в проект: вместо посчитанной за этот показ формы
    // для того же инструмента (created), вместо открытой на правку, а если нет
    // ни той, ни другой -- новой. rows -- номера строк таблицы для имени.
    void storeFile(File* gcode, CreatedFiles& created, const QString& rows);
    // Строки текущего прогона: их нечем передать через Creator, поэтому лежат
    // здесь между emit createToolpath и приходом файла.
    std::vector<RowRef> pendingRows_;
    int32_t srcFileId_ = -1; // источник текущего прогона
    // Очередь прогонов Profile/Pocket: по одному на инструмент.
    struct Job {
        GCType type;
        GCode::Params gcp;
        std::vector<RowRef> rows;
        int32_t srcFileId;
    };
    std::deque<Job> jobs_;
    bool jobQueued_{}; // следующий прогон начнётся со следующим витком цикла событий
    void startNextJob();
    // QWidget interface
    void showEvent(QShowEvent* event) override {
        if(event->spontaneous()) return GCode::Form::showEvent(event); // окно развернули: таблица цела
        updateFiles();
        createdSlotFileIds_.clear();
        createdDrillFileIds_.clear();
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
    QIcon icon() const override { return QIcon::fromTheme(u"drill-path"_s); }
    QKeySequence keySequence() const override { return {u"Ctrl+Shift+D"_s}; }
    QWidget* createForm() override { return &form; }
    QString gcName() const override { return u"Drilling"_s; }
    bool canToShow() const override { return Form::canToShow(); }
    uint32_t type() const override { return DRILLING; }
    AbstractFile* loadFile(std::string_view json) const override { return Serial::load<File>(json); }
    std::string_view typeName() const override { return Serial::typeNameOf<File>(); }

    // AbstractFilePlugin interface
    AbstractFileSettings* createSettingsTab(QWidget* parent) override {
        class Tab : public AbstractFileSettings {
            QComboBox* cbxDrillRetract;

        public:
            Tab(QWidget* parent)
                : AbstractFileSettings{parent} {
                setWindowTitle(QApplication::translate("DrillSettings", "Drilling"));
                cbxDrillRetract = new QComboBox{this};
                cbxDrillRetract->setObjectName(u"cbxDrillRetract"_s);
                // Порядок -- как в GCode::Settings::DrillRetract.
                cbxDrillRetract->addItem(QApplication::translate("DrillSettings", "Full retract above the board (chip removal)"));
                cbxDrillRetract->addItem(QApplication::translate("DrillSettings", "Short retract in the hole (chip breaking)"));

                auto layout = new QVBoxLayout{this};
                layout->setContentsMargins(6, 6, 6, 6);
                layout->addWidget(new QLabel{QApplication::translate("DrillSettings", "Between drilling passes:"), this});
                layout->addWidget(cbxDrillRetract);
                layout->addStretch();
            }
            ~Tab() override = default;
            void readSettings(MySettings& settings) override {
                App::gcSettings().drillRetract_ = settings.getValue(cbxDrillRetract, App::gcSettings().drillRetract_);
            }
            void writeSettings(MySettings& settings) override {
                App::gcSettings().drillRetract_ = settings.setValue(cbxDrillRetract);
            }
        };
        return new Tab{parent};
    }
};

} // namespace Drilling

#include "app.h"
