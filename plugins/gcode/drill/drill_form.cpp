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
#include "drill_form.h"
#include "abstract_shape.h"
#include "drill_gi_preview.h"
#include "drill_header.h"
#include "drill_model.h"
#include "gi_point.h"
#include "tool_database.h"
#include "ui_drillform.h"

// #include "file.h"
// #include "gi_point.h"
// #include "gi_preview.h"
#include "graphicsview.h"
// #include "project.h"
// #include "settings.h"
// #include "tool_pch.h"


#include <QHeaderView>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QThread>
#include <QTimer>
#include <QToolBar>
#include <QWidget>
#include <set>
#include <set>

namespace Drilling {

// Путь центра фрезы по пазу. slack -- насколько паз шире инструмента: кромка
// пути отстоит от оси на его половину, а delta у Geo::Inflate -- ПОЛНАЯ ширина,
// так что это он сам и есть. Паз по ширине инструмента (и уже него) проходится
// по оси: контура из неё не получить.
Geo::Polylines slotPaths(const Geo::Polyline& axis, double slack) {
    if(slack > Geo::exitWeldTolerance)
        if(auto contours = Geo::Inflate(Geo::Polylines{axis}, slack).contours(); !contours.empty())
            return contours;
    return {axis};
}

/////////////////////////////////////////////

Form::Form(GCode::Plugin* plugin)
    : GCode::Form{plugin, new Creator}
    , ui(new Ui::DrillForm) {
    ui->setupUi(content);
    // Другая толщина платы -- другая глубина у отверстий, которые своей не знают.
    connect(&App::project(), &Project::changed, this, [this] { updateAutoDepth(); });
    // Файлов в программе по одному на инструмент: имя файла -- по инструменту
    // и номерам строк таблицы.
    fileNameFormat_ = u"{name}_{tool}_T{rows}"_s;

    grid->setRowStretch(2, 1);
    grid->setRowStretch(7, 0);

    initToolTable();

    pbCreate->setEnabled(false);
    ui->rb_drilling->setChecked(true);

    {
        MySettings settings;
        settings.beginGroup(u"DrillForm"_s);
        settings.getValue(ui->rbConventional, true);
        settings.getValue(ui->rb_drilling, true);
        settings.getValue(ui->rb_in, true);
        settings.getValue(ui->rb_on);
        settings.getValue(ui->rb_out);
        settings.getValue(ui->rb_pocket);
        settings.getValue(ui->rb_profile);
        settings.getValue(ui->rbClimb);
        settings.getValue(ui->chbxZoomToSelected);
        readFinishing(settings);
        settings.endGroup();
    }

    //
    connect(ui->pbPickUpTools, &QPushButton::clicked, this, &Form::pickUpTool);
    connect(ui->rb_drilling, &QRadioButton::clicked, this, &Form::updateState);
    connect(ui->rb_in, &QRadioButton::clicked, this, &Form::updateState);
    connect(ui->rb_on, &QRadioButton::clicked, this, &Form::updateState);
    connect(ui->rb_out, &QRadioButton::clicked, this, &Form::updateState);
    connect(ui->rb_pocket, &QRadioButton::clicked, this, &Form::updateState);
    connect(ui->rb_profile, &QRadioButton::clicked, this, &Form::updateState);

    updateButtonIconSize();
    updateState();
    updateFiles();
    setWindowTitle(tr("GCType::Drill Toolpath"));
    App::setDrillForm(this);
}

Form::~Form() {
    App::setDrillForm(nullptr);

    MySettings settings;
    settings.beginGroup(u"DrillForm"_s);
    settings.setValue(ui->rbClimb);
    settings.setValue(ui->rbConventional);
    settings.setValue(ui->rb_drilling);
    settings.setValue(ui->rb_in);
    settings.setValue(ui->rb_on);
    settings.setValue(ui->rb_out);
    settings.setValue(ui->rb_pocket);
    settings.setValue(ui->rb_profile);
    settings.setValue(ui->chbxZoomToSelected);
    writeFinishing(settings);
    settings.endGroup();

    // for (auto* var : App::grView().items<Gi::DataSolid>())
    // delete var;

    delete ui;
}

using GrTy = GraphicObject::Type;
Criteria criterias[]{
    {
        std::vector{GraphicObject::FlStamp} //
    },
};

// В списке id, а не указатели: файл могли закрыть или перечитать с диска, пока
// форма открыта. У кругов, нарисованных в проекте, файла нет.
enum : int32_t { ShapesId = -1 };

int32_t Form::sourceId() const {
    const QVariant id = ui->cbxFile->currentData();
    return id.isValid() ? id.toInt() : ShapesId - 1;
}

AbstractFile* Form::sourceFile() const { return sourceId() < 0 ? nullptr : App::project().file(sourceId()); }

void Form::updateFiles(int32_t keep) {
    disconnect(ui->cbxFile, &QComboBox::currentIndexChanged, this, &Form::on_cbxFileCurrentIndexChanged);
    ui->cbxFile->clear();

    // Сверловки (Excellon) -- первыми: ради них форму обычно и открывают, и
    // по умолчанию выбирается первая. Остальные -- в порядке проекта.
    auto files = App::project().files()
        | std::views::filter([](AbstractFile* file) { return !file->getDataForGC(criterias, GCType::Drill, true).empty(); })
        | r::to<std::vector>();
    r::stable_partition(files, [](AbstractFile* file) { return file->type() == "Excellon"_hash32; });
    for(AbstractFile* file: files)
        ui->cbxFile->addItem(file->icon(), file->shortName(), file->id());

    if(auto shapes = App::project().shapes(::Gi::Type::ShCircle); shapes.size()) {
        ui->cbxFile->addItem(shapes.front()->icon(), shapes.front()->name(), ShapesId);
    }

    if(const int kept = ui->cbxFile->findData(keep); kept >= 0) ui->cbxFile->setCurrentIndex(kept);
    on_cbxFileCurrentIndexChanged();
    if(!holeWatch) holeWatch = new GCode::HoleWatch{this, criterias, [this] { holesChanged(); }};
    holeWatch->sync();

    connect(ui->cbxFile, &QComboBox::currentIndexChanged, this, &Form::on_cbxFileCurrentIndexChanged);
}

void Form::holesChanged() {
    if(editMode_ || busy()) return; // таблица принадлежит правящейся УП или идущему расчёту
    // Выбранные инструменты и галочки остаются у тех же отверстий.
    struct Choice {
        Tool::ID tool;
        bool use;
    };
    std::map<QStringList, Choice> choices;
    if(model)
        for(int i{}; const auto& row: model->data()) choices.try_emplace(row.name, model->toolId(i), model->useForCalc(i)), ++i;
    updateFiles(sourceId());
    if(!model) return;
    for(int i{}; const auto& row: model->data()) {
        if(const auto it = choices.find(row.name); it != choices.end()) {
            if(it->second.tool > Tool::ID::Null) model->setToolId(i, it->second.tool);
            model->setCreate(i, it->second.use);
        }
        ++i;
    }
    header->onChecked();
}

bool Form::canToShow() {
    // if (App::project().files(FileType::Excellon).size() > 0)
    return true;

    // QComboBox cbx;
    // for (auto type : {FileType::Gerber_, FileType::Dxf_}) {
    // for (auto file : App::project().files(type)) {
    // App::filePlugin(int(file->type()))->addToGcForm(file, &cbx);
    // if (cbx.count())
    // return true;
    // }
    // }
    // QMessageBox::information(nullptr, {}, tr("No data to process."));
    // return false;
}

void Form::initToolTable() {
    ui->toolTable->setIconSize(QSize(IconSize, IconSize));
    ui->toolTable->setContextMenuPolicy(Qt::CustomContextMenu);
    ui->toolTable->horizontalHeader()->setContextMenuPolicy(Qt::CustomContextMenu);
    ui->toolTable->setWordWrap(false);
    ui->toolTable->horizontalHeader()->setMinimumHeight(ui->toolTable->verticalHeader()->defaultSectionSize());

    connect(ui->toolTable, &QTableView::customContextMenuRequested, this, &Form::on_customContextMenuRequested);

    connect(ui->toolTable->horizontalHeader(), &QHeaderView::customContextMenuRequested, this, &Form::customContextMenuRequested);
    connect(ui->toolTable, &QTableView::doubleClicked, this, &Form::on_doubleClicked);

    // Общая галочка живёт в угловой кнопке таблицы. Нет кнопки (другой стиль
    // или версия Qt) -- галочка остаётся скрытой, строки отмечаются по одной.
    auto cornerButton = ui->toolTable->findChild<QAbstractButton*>();
    header = new Header{Qt::Vertical, ui->toolTable};
    ui->toolTable->setVerticalHeader(header);
    checkBox = new QCheckBox{cornerButton ? static_cast<QWidget*>(cornerButton) : ui->toolTable};
    checkBox->setFocusPolicy(Qt::NoFocus);
    if(cornerButton)
        checkBox->setGeometry(Header::getRect(cornerButton->rect()));
    else {
        qWarning() << "Drilling::Form: corner button not found";
        checkBox->hide();
    }
    connect(checkBox, &QCheckBox::clicked, [this](bool checked) {
        if(1) { // NOTE CheckBox behavior #112
            Qt::CheckState state = header->checkBoxState;
            header->setAll(checked ? (state == Qt::Unchecked ? 1 : 0) : 0);
        } else {
            // qWarning() << checkBox->isChecked() << checkBox->isTristate() << checkBox->checkState() << checked;
            // header->setAll((checkBox->checkState() == Qt::PartiallyChecked) ^ checked);
            // header->setAll((checkBox->checkState() == Qt::PartiallyChecked) ^ checked);
            checkBox->setChecked(!!checkBox->checkState());
            header->setAll(!checkBox->checkState());
        }
    });
    connect(header, &Header::onChecked, [this](int /*idx*/) {
        if(model) {
            int fl{};
            for(int i{}; i < model->rowCount(); ++i)
                if(model->useForCalc(i)) ++fl;
            if(1) { // NOTE CheckBox behavior #112
                header->checkBoxState = !fl ? Qt::Unchecked : (fl == model->rowCount() ? Qt::Checked : Qt::PartiallyChecked);
                checkBox->setCheckState(header->checkBoxState);
            } else {
                checkBox->setCheckState(!fl ? Qt::Unchecked
                                            : (fl == model->rowCount() ? Qt::Checked
                                                                       : Qt::PartiallyChecked));
            }
            pbCreate->setEnabled(fl);
        }
    });
}

void Form::on_cbxFileCurrentIndexChanged() {
    auto execFile = [this](AbstractFile* file) {
        // auto peview = std::any_cast<Preview>(App::filePlugin(int(file->type()))->getDataForGC(file, plugin));
        // auto peview = ui->cbxFile->currentData().value<std::vector<const GraphicObject*>>();
        // for (auto* var : peview)
        // qDebug() << var->name << var->pos;

        // Одинаковые отверстия на разной глубине -- разные строки.
        using Key = std::tuple<QString, bool, int64_t>;
        using Val = std::vector<const GraphicObject*>;
        std::map<Key, Val> map;

        static std::vector<GraphicObject> gos;
        gos = file->getDataForGC(criterias, GCType::Drill);

        for(auto& var: gos) {
            // if(var.raw.has_value())
            // qWarning() << std::any_cast<double>(var.raw);
            map[Key{var.name, var.path.size() > 1, var.depth > 0.0 ? std::llround(var.depth * 1000.0) : 0}].emplace_back(&var);
        }

        model = new Model{map.size(), ui->toolTable};
        auto& data = model->data();

        QColor color{App::settings().theme() == DarkTheme ? Qt::white : Qt::black};

        for(int i{}; auto& [key, val]: map) {
            auto& row = data[i++];
            const auto& [name, slot, depth] = key;
            row.icon = !slot ? drawIcon(val.front()->fill, color) : drawDrillIcon(Qt::red);
            row.name = name.split(u'|');
            if(depth) row.depth = depth * 0.001;
            // Глубину в имя строки -- если без неё строки не различить.
            if(r::count_if(map | v::keys, [&](const Key& k) { return std::get<0>(k) == name && std::get<1>(k) == slot; }) > 1)
                row.name << (depth ? tr("%1 mm deep").arg(row.depth) : tr("no depth"));
            row.name.back() += u": Ø"_s + QString::number(std::any_cast<double>(val.front()->raw));
            row.diameter = std::any_cast<double>(val.front()->raw);
            row.isSlot = slot;
            row.side = val.front()->side;
            for(auto* go: val)
                new Gi::Preview{
                    (go->path.size() > 1 ? Geo::Polyline{go->path} : Geo::Polyline{Geo::Vertex{go->pos}}),
                    row.diameter,
                    row.toolId,
                    row,
                    go->fill.contours()};
        }
    };
    auto execShapes = [this] {
        // Список -- свежий: с заполнения cbxFile фигуры могли удалить.
        const auto shapes = App::project().shapes(::Gi::Type::ShCircle);

        using Key = std::pair<QString, double>;
        using Val = std::vector<Shapes::AbstractShape*>;
        std::map<Key, Val> map;

        // Отверстие -- любая фигура, которая им назвалась (Shapes::AbstractShape::hole).
        for(auto* shape: shapes)
            if(const auto hole = shape->hole(); hole && shape->isVisible())
                map[Key{shape->name(), hole->diameter}].emplace_back(shape);

        model = new Model{map.size(), ui->toolTable};
        auto& data = model->data();

        QColor color{App::settings().theme() == DarkTheme ? Qt::white : Qt::black};

        for(int i{}; auto& [key, shapes]: map) {
            auto& row = data[i++];
            row.icon = shapes.front()->icon();
            row.name = QString(key.first).split(u'|');
            row.diameter = key.second;
            row.name.back() += u": Ø%1"_s.arg(row.diameter);
            row.isSlot = false;
            for(auto* shape: shapes)
                new Gi::Preview{
                    Geo::Polyline{Geo::Vertex{shape->hole()->center}},
                    row.diameter,
                    row.toolId,
                    row,
                    Geo::fromPath(shape->shape())};
        }
    };
    // Новая модель строится в model; при сбое её выбрасываем (строки владеют
    // превью -- уйдут вместе с ней) и возвращаем ту, что показывает таблица.
    auto rollback = [this](const char* what) {
        qWarning() << "Drilling::Form:" << what;
        if(model != ui->toolTable->model()) delete model;
        model = qobject_cast<Model*>(ui->toolTable->model());
    };
    try {
        if(AbstractFile* file = sourceFile()) execFile(file);
        else if(sourceId() == ShapesId) execShapes();
        else if(ui->toolTable->model()) model = new Model{0, ui->toolTable}; // отверстий больше нет
        App::grView().scene()->update();
    } catch(const std::exception& exc) {
        return rollback(exc.what());
    } catch(...) {
        return rollback("unknown exception");
    }
    if(!model || model == ui->toolTable->model()) return; // файл уже не в проекте -- строить нечего

    pickUpTool();

    // setModel не удаляет ни прежнюю модель, ни её selectionModel.
    QAbstractItemModel* oldModel = ui->toolTable->model();
    QItemSelectionModel* oldSelection = ui->toolTable->selectionModel();
    ui->toolTable->setModel(model);
    delete oldSelection;
    delete oldModel;
    connect(model, &Model::set, header, &Header::set);
    connect(model, &Model::set, this, [this] { updateAutoDepth(), updateFinishing(); });
    updateAutoDepth();
    updateFinishing();
    ui->toolTable->resizeColumnsToContents();
    ui->toolTable->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    ui->toolTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    ui->toolTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    connect(ui->toolTable->selectionModel(), &QItemSelectionModel::selectionChanged, this, &Form::on_selectionChanged);

    header->onChecked();
}

void Form::on_doubleClicked(const QModelIndex& current) {
    if(current.column() == 1) {
        ToolDatabase tdb(this, suitableTools(model->isSlot(current.row())));
        if(tdb.exec()) {
            const Tool tool(tdb.tool());
            model->setToolId(current.row(), tool.id());
        }
    }
}

void Form::on_selectionChanged(const QItemSelection& selected, const QItemSelection& deselected) {
    for(auto&& index: selected.indexes())
        for(auto&& item: model->data()[index.row()].items)
            item->setSelected(true);
    for(auto&& index: deselected.indexes())
        for(auto&& item: model->data()[index.row()].items)
            item->setSelected(false);
    zoomToSelected();
}

// Пазам -- только фреза, отверстиям -- сверло или фреза (для профиля/кармана
// ещё гравёр и лазер).
std::vector<Tool::Type> Form::suitableTools(bool slot) const {
    if(slot) return {Tool::EndMill};
    if(worckType == GCType::Drill) return {Tool::Drill, Tool::EndMill};
    return {Tool::Drill, Tool::EndMill, Tool::Engraver, Tool::Laser};
}

// Выбор инструмента для выделенных строк.
void Form::chooseToolForSelected() {
    // Выделение -- по ячейкам: одна строка встречается по разу на колонку.
    std::set<int> rows;
    for(const QModelIndex& i: selectedIndexes()) rows.insert(i.row());
    const bool allSlots = r::all_of(rows, [this](int row) { return model->isSlot(row); });

    ToolDatabase tdb(this, suitableTools(allSlots));
    if(!tdb.exec()) return;
    const Tool tool(tdb.tool());
    for(const int row: rows) {
        if(model->isSlot(row)) {
            if(tool.type() == Tool::EndMill)
                model->setToolId(row, tool.id());
            else
                QMessageBox::information(this, {},
                    tr("\"%1\" is not suitable for slot %2.").arg(tool.name(), model->data(model->index(row, 0)).toString()));
        } else {
            if(model->toolId(row) > Tool::ID::Null && !model->useForCalc(row))
                continue;
            model->setToolId(row, tool.id());
        }
    }
}

void Form::on_customContextMenuRequested(const QPoint& pos) {
    if(selectedIndexes().isEmpty())
        return;
    QMenu menu;
    menu.addAction(QIcon::fromTheme(u"view-form"_s), tr("&Select Tool"), this, &Form::chooseToolForSelected);

    if(r::any_of(selectedIndexes(), [this](const QModelIndex& i) { return model->toolId(i.row()) != Tool::ID::Null; }))
        menu.addAction(QIcon::fromTheme(u"list-remove"_s), tr("&Remove Tool"), [this] {
            for(const QModelIndex& current: selectedIndexes())
                model->setToolId(current.row(), Tool::ID::Null);
        });

    menu.exec(ui->toolTable->viewport()->mapToGlobal(pos));
}

void Form::customContextMenuRequested(const QPoint& pos) {
    if(!model) return;
    QMenu menu;
    menu.addAction(QIcon::fromTheme(u"view-form"_s), tr("&Choose a Tool for everyone"), [this] {
        ui->toolTable->selectAll();
        chooseToolForSelected();
    });
    menu.addAction(QIcon::fromTheme(u"list-remove"_s), tr("&Remove Tool for everyone"), [this] {
        ui->toolTable->selectAll();
        for(const QModelIndex& current: selectedIndexes())
            model->setToolId(current.row(), Tool::ID::Null);
    });
    menu.exec(ui->toolTable->horizontalHeader()->mapToGlobal(pos));
}

// Строкам без инструмента -- ближайший по диаметру из подходящих, но не дальше
// 5 %. Из равных отверстию достаётся сверло, а не фреза.
void Form::pickUpTool() {
    if(!model) return;

    const double k = 0.05; // 5%
    for(int i{}; const auto& row: model->data()) {
        const int rowIndex = i++;
        if(model->toolId(rowIndex) >= Tool::ID::Tool) continue;

        auto best = Tool::ID::Null;
        double bestError = row.diameter * k;
        for(auto& [id, tool]: App::toolHolder().tools()) {
            if(tool.type() != Tool::EndMill && (row.isSlot || tool.type() != Tool::Drill)) continue;
            const double error = std::abs(tool.getDiameter(rowDepth(row)) - row.diameter);
            const bool same = best != Tool::ID::Null && std::abs(error - bestError) < 1e-6;
            if(same ? tool.type() == Tool::Drill && App::toolHolder().tool(best).type() != Tool::Drill
                    : error <= bestError) {
                best = id;
                bestError = error;
            }
        }
        if(best != Tool::ID::Null) model->setToolId(rowIndex, best);
    }
}

double Form::rowDepth(const Row& row) const {
    if(!dsbxDepth->isAuto()) return dsbxDepth->value();
    return row.depth > 0.0 ? row.depth : App::project().boardThickness();
}

void Form::updateAutoDepth() {
    if(!dsbxDepth->isAuto()) return;
    std::set<double> depths;
    if(model)
        for(const bool used: {true, false}) { // не отмечено ничего -- по всей таблице
            for(const Row& row: model->data())
                if(row.useForCalc || !used) depths.insert(rowDepth(row));
            if(!depths.empty()) break;
        }
    if(depths.empty()) return dsbxDepth->setAutoDepth(std::numeric_limits<double>::quiet_NaN());
    QStringList list;
    for(double depth: depths) list << QString::number(depth);
    dsbxDepth->setAutoDepth(*depths.rbegin(),
        tr("Each hole has its own depth; without one it is the thickness of the board.\nDepths of the holes, mm: %1.").arg(list.join(u", "_s)));
}

void Form::updateState() {
    worckType = ui->rb_drilling->isChecked() ? GCType::Drill : (ui->rb_profile->isChecked() ? GCType::Profile : GCType::Pocket);
    ui->grbxSide->setEnabled(worckType == GCType::Profile);
    ui->grbxDirection->setEnabled(worckType == GCType::Profile || worckType == GCType::Pocket);
    side = ui->rb_on->isChecked() ? GCode::On : (ui->rb_out->isChecked() ? GCode::Outer : GCode::Inner);
    showFinishing(worckType != GCType::Drill);
    updateFinishing();
    updateName();
}

// Отверстия каждой фрезы проходит она сама, так что припуск ограничен по самой
// тонкой из таблицы.
double Form::finishDiameter() const {
    if(!model || (worckType == GCType::Profile && side == GCode::On)) return 0.0;
    double diameter{};
    for(const Row& row: model->data()) {
        if(row.toolId <= Tool::ID::Null || !App::toolHolder().find(row.toolId)) continue;
        const Tool& tool = App::toolHolder().tool(row.toolId);
        if(tool.type() == Tool::Drill || tool.type() == Tool::Laser) continue;
        if(const double d = tool.getDiameter(rowDepth(row)); diameter == 0.0 || d < diameter) diameter = d;
    }
    return diameter;
}

void Form::errorOccurred() {
    [[maybe_unused]] auto tpc = (GCode::Creator*)sender();
    // tpc->continueCalc(ErrorDialog(std::move(tpc->items), this).exec());
}

QModelIndexList Form::selectedIndexes() const { return ui->toolTable->selectionModel()->selectedIndexes(); }

void Form::zoomToSelected() {
    if(ui->chbxZoomToSelected->isChecked())
        App::grView().zoomToSelected();
}

// Профиль/карман по нескольким инструментам -- по одному прогону на
// инструмент, строго по очереди: новый запуск останавливает идущий поток
// (startCompute -> stopWorker), так что запускать их в цикле подряд нельзя --
// результат дал бы только последний.
void Form::startNextJob() {
    jobQueued_ = false;
    if(jobs_.empty()) return;
    Job job = std::move(jobs_.front());
    jobs_.pop_front();
    pendingRows_ = std::move(job.rows);
    srcFileId_ = job.srcFileId;
    gcp = std::move(job.gcp);
    gcp.params[Creator::HoleMilling] = job.type == GCType::Profile ? Creator::Profile : Creator::Pocket;
    fileCount = 1;
    emit createToolpath(&gcp);
}

void Form::computePaths() {
    jobs_.clear();
    if(!model) return;
    model->dropMissingTools();
    AbstractFile* const file = sourceFile();
    auto indexes = [](const auto& range) {
        QString indexes;
        for(int32_t id: range) {
            if(indexes.size())
                indexes += u","_s;
            indexes += QString::number(id);
        }
        return indexes;
    };

    // «Авто»: УП на каждую глубину. Если их несколько, глубина идёт и в имя, а
    // у правящейся УП там и остаётся.
    const bool tagged = editMode_ && !gcp.depthTag().isEmpty();
    std::set<double> depths;
    for(const Row& row: *model)
        if(row.toolId > Tool::ID::Null && row.useForCalc) depths.insert(rowDepth(row));
    auto markDepth = [&](GCode::Params& params) {
        if(dsbxDepth->isAuto()) params.params[GCode::Params::DepthAuto] = depths.size() < 2 && !tagged ? QString{} : u"_%1mm"_s.arg(params.getDepth());
    };

    // УП -- на каждый инструмент, глубину и сторону.
    using Key = std::tuple<Tool::ID, double, Side>;
    auto keyOf = [&](const Row& row) { return Key{row.toolId, rowDepth(row), row.side != NullSide ? row.side : file ? file->side() : Top}; };

    if(worckType == GCType::Drill) { // slots only
        struct Data {
            Geo::Polylines paths;
            Geo::Polyline drillPath; // сверлом паз не фрезеруется -- только его концы
            std::vector<int> toolsApertures;
        };

        std::map<Key, Data> pathsMap;

        // i -- номер строки модели: растёт на КАЖДОЙ строке, не только на
        // посчитанной, иначе ссылки на строки и снятые галочки съезжают.
        for(int i{}; auto&& row: *model) {
            if(row.toolId > Tool::ID::Null && row.useForCalc && row.isSlot) {
                pathsMap[keyOf(row)].toolsApertures.push_back(i);
                for(auto& item: row.items) {
                    if(!item->isUsed()) continue;
                    const Geo::Polyline axis = item->paths().front();
                    const Tool& tool = App::toolHolder().tool(row.toolId);
                    if(tool.type() == Tool::Drill) {
                        pathsMap[keyOf(row)].drillPath.emplace_back(QPointF{axis.front()});
                        pathsMap[keyOf(row)].drillPath.emplace_back(QPointF{axis.back()});
                    } else
                        pathsMap[keyOf(row)].paths.append_range(slotPaths(axis, item->sourceDiameter() - tool.diameter()));
                }
                model->setCreate(i, false);
            }
            ++i;
        }

        for(auto& [key, data]: pathsMap) {
            const auto [usedToolId, depth, boardSide] = key;
            const bool milling = data.paths.size();
            if(milling || data.drillPath.size()) {
                GCode::Params params{
                    App::toolHolder().tool(usedToolId),
                    depth,
                    milling ? std::move(data.paths) : Geo::Polylines{std::move(data.drillPath)},
                };
                if(milling) params.params[GCode::Params::SlotMilling] = true;
                markDepth(params);
                auto* gcode = new File{std::move(params)};
                gcode->setRows(rowRefs(data.toolsApertures));
                gcode->setWorckType(static_cast<int>(worckType));
                gcode->setSrcFileId(file ? file->id() : ShapesId);
                gcode->setSide(boardSide);

                storeFile(gcode, createdSlotFileIds_, indexes(data.toolsApertures));
            }
        }
    }

    { // other
        struct Data {
            Geo::Polyline drillPath;
            Geo::Polylines paths;
            std::vector<int> toolsApertures;
        };

        std::map<Key, Data> pathsMap;

        for(int i{}; auto&& row: *model) {
            bool created{};
            if(row.toolId > Tool::ID::Null && row.useForCalc) {
                pathsMap[keyOf(row)].toolsApertures.push_back(i);
                for(auto& item: row.items) {
                    if(!item->isUsed()) continue;
                    // if (item->isSlot())
                    // continue;
                    switch(worckType) {
                    case GCType::Profile:
                        // Профиль при любом расположении идёт от контура: у
                        // паза paths() отдаёт осевую, и «Поверху» вело фрезу по
                        // ней, а не по краю паза.
                        if(App::toolHolder().tool(row.toolId).type() != Tool::Drill) {
                            pathsMap[keyOf(row)].paths.append_range(item->offset());
                            created = true;
                        }
                        break;
                    case GCType::Pocket:
                        if(App::toolHolder().tool(row.toolId).type() != Tool::Drill) {
                            // if (App::toolHolder().tool(row.toolId).type() != Tool::Drill && item->fit(dsbxDepth->value())) {
                            pathsMap[keyOf(row)].paths.append_range(item->offset());
                            created = true;
                            // }
                        }
                        break;
                    case GCType::Drill:
                        if(const auto type = App::toolHolder().tool(row.toolId).type(); type != Tool::Engraver && type != Tool::Laser) {
                            pathsMap[keyOf(row)].drillPath.emplace_back(item->pos());
                            created = true;
                        }
                        break;
                    default:;
                    }
                }
            }
            if(created)
                model->setCreate(i, false);
            ++i;
        }

        for(auto& [key, val]: pathsMap) {
            const auto [toolId, depth, boardSide] = key;
            if(val.drillPath.size()) {
                GCode::sortByProximity(val.drillPath, App::home().pos());
                // Центры отверстий едут одной полилинией: saveDrill читает их
                // из toolPathss, а не как контур -- полигоном тут ничего не
                // задаётся, у набора точек нет ни площади, ни обхода.
                GCode::Params params{App::toolHolder().tool(toolId), depth, Geo::Polylines{std::move(val.drillPath)}};
                markDepth(params);
                auto* gcode = new File{std::move(params)};

                gcode->setRows(rowRefs(val.toolsApertures));
                gcode->setWorckType(static_cast<int>(worckType));
                gcode->setSrcFileId(file ? file->id() : ShapesId);
                gcode->setSide(boardSide);

                storeFile(gcode, createdDrillFileIds_, indexes(val.toolsApertures));
            }
            if(val.paths.size() && (worckType == GCType::Profile || worckType == GCType::Pocket)) {
                Job job{.type = worckType, .gcp = {}, .rows = rowRefs(val.toolsApertures), .srcFileId = file ? file->id() : ShapesId};
                job.gcp.setConvent(ui->rbConventional->isChecked());
                job.gcp.setSide(worckType == GCType::Profile ? side : GCode::Inner);
                job.gcp.tools = {App::toolHolder().tool(toolId)};
                job.gcp.params[GCode::Params::Depth] = depth;
                markDepth(job.gcp);
                job.gcp.params[GCode::Params::FileSide].setValue(boardSide);
                job.gcp.closedCurves = Geo::Polygons{val.paths};
                setFinishing(job.gcp);
                jobs_.push_back(std::move(job));
            }
        }
        startNextJob();
    }

    QTimer::singleShot(1, Qt::CoarseTimer, [this] { header->onChecked(); });
}

void Form::storeFile(File* gcode, CreatedFiles& created, const QString& rows) {
    const GCode::Params& params = gcode->params();
    const CreatedFiles::key_type key{sourceId(), params.tool().id(), params.params.contains(GCode::Params::DepthAuto) ? params.getDepth() : 0.0, gcode->side()};
    const auto it = created.find(key);
    // Занятую в этом же прогоне не трогаем: инструментов могло стать больше,
    // чем было файлов, и второй затёр бы первый.
    auto taken = [this](const auto& ids) { return r::contains(ids | v::values, fileId); };
    created[key] = placeFile(gcode, {{u"tool", gcode->params().tool().nameEnc()}, {u"rows", rows}},
        it != created.end() ? it->second : -1, taken(createdSlotFileIds_) || taken(createdDrillFileIds_));
}

std::vector<RowRef> Form::rowRefs(const std::vector<int>& indexes) const {
    std::vector<RowRef> refs;
    if(!model) return refs;
    const auto& rows = model->data();
    for(int i: indexes)
        if(0 <= i && std::cmp_less(i, rows.size()))
            // Сюда приходят только посчитанные строки, а свою галку каждая уже
            // потеряла: расчёт её снимает. Читать её из модели нельзя.
            refs.emplace_back(rows[i].name.join(u'|'), rows[i].toolId, true, rows[i].diameter, rows[i].depth > 0.0 ? rows[i].depth : 0.0);
    return refs;
}

void Form::fileHandler(GCode::File* file_) {
    // Фрезеровку отверстий считает Creator, а строки таблицы -- у формы.
    if(auto* drillFile = dynamic_cast<File*>(file_); drillFile) {
        drillFile->setRows(std::move(pendingRows_));
        drillFile->setWorckType(static_cast<int>(worckType));
        drillFile->setSrcFileId(srcFileId_);
    }
    pendingRows_.clear();
    GCode::Form::fileHandler(file_);
    // Следующий инструмент -- после возврата из обработчика сигнала Creator'а.
    if(jobQueued_ = !jobs_.empty(); jobQueued_)
        QTimer::singleShot(0, this, &Form::startNextJob);
}

GCode::FormParams Form::ownParams() {
    using namespace GCode::Field;
    GCode::FormParams params{
        choice(u"operation"_s, u"drill, or mill the holes"_s, {{u"drill"_s, ui->rb_drilling}, {u"pocket"_s, ui->rb_pocket}, {u"profile"_s, ui->rb_profile}}),
        choice(u"side"_s, u"operation=profile: side of the hole edge"_s, {{u"inside"_s, ui->rb_in}, {u"outside"_s, ui->rb_out}, {u"on"_s, ui->rb_on}}),
        choice(u"direction"_s, u"milling direction"_s, {{u"climb"_s, ui->rbClimb}, {u"conventional"_s, ui->rbConventional}}),
        GCode::sourceFileParam(ui->cbxFile, u"file with the holes; circles - the drawn circles"_s),
        {{.name = u"holes"_s, .value = u"<diameters>"_s, .help = u"only the holes of these diameters: 0.8,1.0"_s, .byDefault = u"all"_s}},
        {{.name = u"tool"_s, .value = u"<name|id>"_s, .help = u"one tool for all the holes"_s, .byDefault = u"by the diameter, within 5 %"_s}},
        {{.name = u"tool.<diameter>"_s, .value = u"<name|id>"_s, .help = u"tool for the round holes of this diameter: tool.0.8=5"_s, .many = true}},
        {{.name = u"slot.<diameter>"_s, .value = u"<name|id>"_s, .help = u"end mill for the slots of this width"_s, .many = true}},
        {{.name = u"missing"_s, .value = u"error|skip"_s, .help = u"holes no tool is found for"_s, .byDefault = u"error"_s}},
    };
    params.append_range(finishParams());
    return params;
}

void Form::applyParams(const Cli::Values& values) {
    updateState();
    on_cbxFileCurrentIndexChanged(); // подбор по диаметру зависит от глубины: гравёр, фреза с конусом
    if(!model || !model->rowCount()) throw Cli::Error{u"there are no holes"_s};

    const auto& rows = model->data();
    QStringList all; // какие отверстия есть -- для сообщений
    for(const Row& row: rows) all << (row.isSlot ? u"slot."_s : QString{}) + Cli::number(std::round(row.diameter * 1000) / 1000);
    auto exists = [&](const QString& name, double diameter, std::optional<bool> slot) {
        if(r::none_of(rows, [&](const Row& row) { return GCode::sameDiameter(row.diameter, diameter) && row.isSlot == slot.value_or(row.isSlot); }))
            throw Cli::UsageError{u"%1: there are no such holes; there are: %2"_s.arg(name, all.join(u", "_s))};
    };

    std::vector<double> only;
    if(values.has(u"holes"_s)) {
        only = GCode::toDiameters(u"holes"_s, values.value(u"holes"_s));
        for(double diameter: only) exists(u"holes=%1"_s.arg(Cli::number(diameter)), diameter, {});
    }
    // Инструмент строки: свой для диаметра, иначе общий, иначе подобранный.
    std::map<std::pair<bool, int>, const Tool*> own;
    for(const auto& [name, value]: values.items)
        for(const bool slot: {false, true}) {
            const QString prefix = slot ? u"slot."_s : u"tool."_s;
            if(!name.startsWith(prefix)) continue;
            const double diameter = Cli::toNumber(name, name.sliced(prefix.size()));
            exists(name, diameter, slot);
            const Tool& tool = GCode::findTool(name, value);
            for(int i{}; const Row& row: rows) {
                if(row.isSlot == slot && GCode::sameDiameter(row.diameter, diameter)) own[{slot, i}] = &tool;
                ++i;
            }
        }
    const Tool* common = values.has(u"tool"_s) ? &GCode::findTool(u"tool"_s, values.value(u"tool"_s)) : nullptr;

    QStringList missing;
    for(int i{}; i < model->rowCount(); ++i) {
        const bool slot = model->isSlot(i);
        const bool taken = only.empty() || r::any_of(only, [&](double d) { return GCode::sameDiameter(d, rows[i].diameter); });
        const auto it = own.find({slot, i});
        if(const Tool* tool = it != own.end() ? it->second : common; tool && taken) {
            if(!r::contains(suitableTools(slot), tool->type()))
                throw Cli::UsageError{u"%1 is not suitable for %2"_s.arg(tool->name(), all[i])};
            model->setToolId(i, tool->id());
        }
        if(taken && model->toolId(i) <= Tool::ID::Null) missing << all[i];
        model->setCreate(i, taken);
    }
    header->onChecked();
    const bool skip = Cli::toChoice(u"missing"_s, values.value(u"missing"_s, u"error"_s), {u"error"_s, u"skip"_s}) == 1;
    if(!missing.isEmpty() && !skip)
        throw Cli::Error{u"no tool for the holes %1; name it (tool.<diameter>=, slot.<diameter>=) or use missing=skip"_s.arg(missing.join(u", "_s))};
}

void Form::editFile(GCode::File* file_) {
    auto* drillFile = dynamic_cast<File*>(file_);
    if(!drillFile) return GCode::Form::editFile(file_);

    // Режим -- первым: от него зависит, какие столбцы и кнопки вообще активны.
    switch(static_cast<GCType>(drillFile->worckType())) {
    case GCType::Profile: ui->rb_profile->setChecked(true); break;
    case GCType::Pocket : ui->rb_pocket->setChecked(true); break;
    default             : ui->rb_drilling->setChecked(true); break;
    }
    updateState();

    // Таблица строится по выбранному в cbxFile файлу: без него имена строк не с
    // чем сопоставлять. Смена индекса перестраивает модель синхронно.
    if(drillFile->srcFileId() > -1)
        for(int i{}; i < ui->cbxFile->count(); ++i)
            if(ui->cbxFile->itemData(i).toInt() == drillFile->srcFileId()) {
                ui->cbxFile->setCurrentIndex(i);
                break;
            }

    if(model) {
        // Восстанавливаются ТОЛЬКО свои строки: у остальных галка снимается,
        // иначе повторный расчёт захватил бы чужое.
        std::map<QString, const RowRef*> byName;
        for(const RowRef& ref: drillFile->rows()) byName.emplace(ref.name, &ref);

        auto& rows = model->data();
        const bool translated = r::none_of(rows, [&](const Row& row) { return byName.contains(row.name.join(u'|')); });
        for(size_t i{}; i < rows.size(); ++i) {
            auto it = byName.find(rows[i].name.join(u'|'));
            if(translated)
                it = r::find_if(byName, [&](const auto& named) {
                    const RowRef& ref = *named.second;
                    return ref.depth > 0.0 && std::abs(ref.depth - rows[i].depth) < 1e-3 && std::abs(ref.diameter - rows[i].diameter) < 1e-3;
                });
            const bool mine = it != byName.end();
            if(mine && it->second->toolId > Tool::ID::Null)
                model->setToolId(static_cast<int>(i), it->second->toolId);
            // useForCalc не смотрим: в прежних проектах он всегда записан снятым.
            model->setCreate(static_cast<int>(i), mine);
        }
        header->onChecked();
    }

    GCode::Form::editFile(file_);
}

void Form::updateName() {
    switch(worckType) {
    case GCType::Pocket : setDefaultName(tr("Hole Pocket")); break;
    case GCType::Profile: setDefaultName(tr("Hole Profile")); break;
    default             : setDefaultName(tr("Drilling")); break;
    }
}

void Form::hideEvent(QHideEvent* event) { // NOTE clean and hide pr gi
    if(event->spontaneous()) return; // окно программы свернули: форма ещё понадобится
    // setModel не удаляет ни модель, ни её selectionModel -- удаляем сами.
    QItemSelectionModel* oldSelection = ui->toolTable->selectionModel();
    ui->toolTable->setModel(nullptr);
    delete oldSelection;
    delete model;
    model = nullptr;
    event->accept();
}

} // namespace Drilling

#include "moc_drill_form.cpp"
