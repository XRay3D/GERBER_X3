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
#include "thr_form.h"
#include "abstract_shape.h"
#include "gi_point.h"
#include "thr_delegate.h"
#include "thr_gi_preview.h"
#include "thr_header.h"
#include "thr_model.h"
#include "tool_database.h"
#include "ui_thrform.h"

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
#include <set>
#include <QToolBar>
#include <QWidget>
#include <cmath>

namespace Threading {

/////////////////////////////////////////////

Form::Form(GCode::Plugin* plugin)
    : GCode::Form{plugin, nullptr}
    , ui(new Ui::ThreadForm) {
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
    ui->rbInside->setChecked(true);

    {
        MySettings settings;
        settings.beginGroup(u"ThreadForm"_s);
        settings.getValue(ui->rbTop, true);
        settings.getValue(ui->rbBottom);
        settings.getValue(ui->rbInside, true);
        settings.getValue(ui->rbOutside);
        settings.getValue(ui->rbLeft);
        settings.getValue(ui->rbRight, true);
        settings.getValue(ui->chbxZoomToSelected);
        settings.getValue(ui->chbxCircle);
        settings.getValue(ui->chbxChamfer);
        settings.getValue(ui->sbxStarts, 1);
        settings.endGroup();
    }

    //
    connect(ui->pbPickUpTools, &QPushButton::clicked, this, &Form::pickUpTool);
    connect(ui->rbRight, &QRadioButton::clicked, this, &Form::updateState);
    connect(ui->rbLeft, &QRadioButton::clicked, this, &Form::updateState);
    connect(ui->rbTop, &QRadioButton::clicked, this, &Form::updateState);
    connect(ui->rbBottom, &QRadioButton::clicked, this, &Form::updateState);
    connect(ui->rbOutside, &QRadioButton::clicked, this, &Form::updateState);
    connect(ui->rbInside, &QRadioButton::clicked, this, &Form::updateState);
    connect(ui->rbOutside, &QRadioButton::toggled, this, [this](bool outside) { if(model) model->setOutside(outside); });
    // toggled: при правке УП переключает не пользователь.
    for(auto* button: {ui->rbRight, ui->rbTop, ui->rbInside}) connect(button, &QRadioButton::toggled, this, &Form::updateMilling);
    updateMilling();

    updateButtonIconSize();
    updateState();
    updateFiles();
    setWindowTitle(tr("Thread"));
    // FIXME App::setDrillForm(this);
}

Form::~Form() {
    MySettings settings;
    settings.beginGroup(u"ThreadForm"_s);
    settings.setValue(ui->rbTop);
    settings.setValue(ui->rbBottom);
    settings.setValue(ui->rbInside);
    settings.setValue(ui->rbOutside);
    settings.setValue(ui->rbLeft);
    settings.setValue(ui->rbRight);
    settings.setValue(ui->chbxZoomToSelected);
    settings.setValue(ui->chbxCircle);
    settings.setValue(ui->chbxChamfer);
    settings.setValue(ui->sbxStarts);
    settings.endGroup();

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

    for(auto file: App::project().files()) {
        auto gos = file->getDataForGC(criterias, GCType::Drill, true);
        if(gos.size())
            ui->cbxFile->addItem(file->icon(), file->shortName(), file->id());
    }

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
    auto* delegate = new Delegate{this};
    ui->toolTable->setItemDelegateForColumn(Model::Correction, delegate);
    ui->toolTable->setItemDelegateForColumn(Model::HoleDiameter, delegate);
    checkBox = new QCheckBox{cornerButton ? static_cast<QWidget*>(cornerButton) : ui->toolTable};
    checkBox->setFocusPolicy(Qt::NoFocus);
    if(cornerButton)
        checkBox->setGeometry(Header::getRect(cornerButton->rect()));
    else {
        qWarning() << "Threading::Form: corner button not found";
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
        // auto peview = ui->cbxFile->currentData().value<mvector<const GraphicObject*>>();
        // for (auto* var : peview)
        // qDebug() << var->name << var->pos;

        // Номинал и шаг резьбы, имя, глубина; размеры в мкм. Резьба -- выше
        // прочих отверстий.
        using Key = std::tuple<int64_t, int64_t, QString, int64_t>;
        using Val = std::vector<const GraphicObject*>;
        std::map<Key, Val> map;

        static std::vector<GraphicObject> gos;
        gos = file->getDataForGC(criterias, GCType::Drill);

        for(auto& var: gos) {
            // if(var.raw.has_value())
            // qWarning() << std::any_cast<double>(var.raw);
            auto microns = [](double mm) { return mm > 0.0 ? std::llround(mm * 1000.0) : 0; };
            const HoleThread& thread = var.thread;
            map[Key{-microns(thread.diameter), microns(thread.pitch), var.name, microns(thread.exists() ? thread.bottom : var.depth)}].emplace_back(&var);
        }

        model = new Model{map.size(), ui->toolTable};
        auto& data = model->data();

        QColor color{App::settings().theme() == DarkTheme ? Qt::white : Qt::black};

        for(int i{}; auto& [key, val]: map) {
            auto& row = data[i++];
            row.icon = drawIcon(val.front()->fill, color);
            const auto& [nominal, pitch, name, depth] = key;
            row.name = name.split(u'|');
            row.depth = depth * 0.001;
            row.drilled = row.diameter = std::any_cast<double>(val.front()->raw);
            if(row.thread = val.front()->thread; row.thread.exists()) {
                row.name[0] = u"M%1×%2"_s.arg(row.thread.diameter).arg(row.thread.pitch);
                row.diameter = row.thread.diameter;
                row.holeDiameter = row.drilled;
            }
            // Глубину в имя строки -- если без неё строки не различить.
            if(r::count_if(map | v::keys, [&](const Key& k) { return std::tie(std::get<0>(k), std::get<1>(k), std::get<2>(k)) == std::tie(nominal, pitch, name); }) > 1)
                row.name << (depth ? tr("%1 mm deep").arg(row.depth) : tr("no depth"));
            row.name.back() += u": Ø"_s + QString::number(std::round(row.drilled * 1000) / 1000);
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
            row.drilled = row.diameter = key.second;
            row.name.back() += u": Ø%1"_s.arg(row.diameter);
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
        qWarning() << "Threading::Form:" << what;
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

    model->setOutside(ui->rbOutside->isChecked());
    pickUpTool();

    // setModel не удаляет ни прежнюю модель, ни её selectionModel.
    QAbstractItemModel* oldModel = ui->toolTable->model();
    QItemSelectionModel* oldSelection = ui->toolTable->selectionModel();
    ui->toolTable->setModel(model);
    delete oldSelection;
    delete oldModel;
    connect(model, &Model::set, header, &Header::set);
    connect(model, &Model::set, this, [this] { updateAutoDepth(); });
    updateAutoDepth();
    ui->toolTable->resizeColumnsToContents();
    ui->toolTable->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    ui->toolTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    ui->toolTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    ui->toolTable->horizontalHeader()->setSectionResizeMode(Model::Correction, QHeaderView::ResizeToContents);
    ui->toolTable->horizontalHeader()->setSectionResizeMode(Model::HoleDiameter, QHeaderView::ResizeToContents);
    {   // Инструмент делит остаток ширины: без запаса столбец схлопнулся бы или ушёл за край.
        const auto* columns = ui->toolTable->horizontalHeader();
        int width = header->sizeHint().width() + 2 * ui->toolTable->frameWidth() + fontMetrics().horizontalAdvance(Model::tr("Select Tool")) + IconSize / 2;
        for(int column: {int(Model::Name), int(Model::Correction), int(Model::HoleDiameter)}) width += columns->sectionSize(column);
        ui->toolTable->setMinimumWidth(width);
    }
    connect(ui->toolTable->selectionModel(), &QItemSelectionModel::selectionChanged, this, &Form::on_selectionChanged);

    header->onChecked();
}

void Form::on_doubleClicked(const QModelIndex& current) {
    if(current.column() == 1) {
        ToolDatabase tdb{this, std::array{Tool::ThreadMill}};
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

void Form::chooseToolForSelected() {
    ToolDatabase tdb{this, std::array{Tool::ThreadMill}};
    if(!tdb.exec()) return;
    std::set<int> rows; // выделение по ячейкам: строка -- по разу на колонку
    for(const QModelIndex& i: selectedIndexes()) rows.insert(i.row());
    for(const int row: rows)
        model->setToolId(row, tdb.tool().id());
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

void Form::pickUpTool() {
    if(!model) return;

    // Резьбофреза подбирается по полю «M» инструмента (Tool::holeDiam()) --
    // номиналу резьбы, на который она рассчитана, -- а не по своему диаметру:
    // одной фрезой Ø2.35 режут и M3, и M4, диаметр тут ни о чём не говорит.
    // Апертура приходит из float-геометрии, отсюда допуск, а не строгое ==.
    // Файл назвал свои резьбы -- прочие отверстия в нём без резьбы. Шаг тогда
    // тоже известен, а из подходящих фрез берётся самая длинная.
    const bool named = r::any_of(model->data(), [](const Row& row) { return row.thread.exists(); });
    for(int i{}; const auto& row: model->data()) {
        const int rowIndex = i++;
        if(model->toolId(rowIndex) >= Tool::ID::Tool || named != row.thread.exists()) continue;
        const Tool* best{};
        for(auto& [id, tool]: App::toolHolder().tools())
            if(tool.type() == Tool::ThreadMill && std::abs(tool.holeDiam() - row.diameter) < 1e-3
                && (!named || std::abs(tool.passDepth() - row.thread.pitch) < 1e-3)
                && (!best || (named && tool.lenght() > best->lenght()))) best = &tool;
        if(best) model->setToolId(rowIndex, best->id());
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
        tr("Each thread goes down to its own end in the model; if the file has none, to the bottom of the hole or of the board.\nDepths of the threads, mm: %1.").arg(list.join(u", "_s)));
}

void Form::updateState() { updateName(); }

void Form::updateMilling() {
    // Правую резьбу внутри попутно режут снизу вверх, снаружи -- сверху вниз; у
    // левой наоборот. Шпиндель -- по часовой (M3).
    const bool climb = (ui->rbInside->isChecked() == ui->rbBottom->isChecked()) == ui->rbRight->isChecked();
    ui->lblMilling->setText(climb ? tr("Milling: climb") : tr("Milling: conventional"));
    ui->lblMilling->setToolTip(tr("Follows from the type, the start and the side of the thread. Climb milling leaves a cleaner surface."));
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

void Form::computePaths() {
    if(!model) return;
    model->dropMissingTools();
    auto indexes = [](const auto& range) {
        QString indexes;
        for(int32_t id: range) {
            if(indexes.size())
                indexes += u","_s;
            indexes += QString::number(id);
        }
        return indexes;
    };

    struct Data {
        Geo::Polylines paths;
        std::vector<int> toolsApertures;
    };

    // «Авто»: УП на каждую глубину. Если их несколько, глубина идёт и в имя, а
    // у правящейся УП там и остаётся.
    const bool tagged = editMode_ && !gcp.depthTag().isEmpty();
    std::set<double> depths;
    for(const Row& row: *model)
        if(row.toolId > Tool::ID{} && row.useForCalc) depths.insert(rowDepth(row));

    // УП -- на каждый инструмент, глубину и сторону.
    using Key = std::tuple<Tool::ID, double, Side>;
    std::map<Key, Data> pathsMap;
    auto keyOf = [this, file = sourceFile()](const Row& row) {
        return Key{row.toolId, rowDepth(row), row.side != NullSide ? row.side : file ? file->side() : Top};
    };
    QStringList notes;

    // Each thread mark is encoded as a 3-point path: {center, center + (M/2, 0),
    // center + (0, holeD/2)}. The threading.js script derives the hole/rod
    // center, its nominal thread diameter M and its pre-drilled hole diameter
    // from that triple; none of it is otherwise available per-point.
    for(int i{}; auto&& row: *model) {
        const int rowIndex = i++; // счётчик строк -- по каждой строке, не только по отмеченным
        if(row.toolId > Tool::ID{} && row.useForCalc) {
            pathsMap[keyOf(row)].toolsApertures.push_back(rowIndex);
            // Глубже своей длины фреза упирается хвостовиком в стенку.
            if(const Tool& tool = App::toolHolder().tool(row.toolId); row.thread.exists() && rowDepth(row) - row.thread.top > tool.lenght() + 1e-3)
                notes << tr("%1: the thread is %2 mm long, but the mill \"%3\" reaches only %4 mm.").arg(row.name.value(0)).arg(rowDepth(row) - row.thread.top).arg(tool.name()).arg(tool.lenght());
            int skipped{};
            for(auto& item: row.items) {
                if(!item->isUsed()) continue;
                if(item->isSlot()) { // резьбу в вытянутом отверстии не нарезать
                    ++skipped;
                    continue;
                }
                const QPointF center{item->pos()};
                // Поправка -- на диаметр, до которого доходит зуб: внутри это
                // номинал, снаружи -- дно канавок, а стержень остаётся какой есть.
                const bool outside = ui->rbOutside->isChecked();
                const double radius{(row.diameter + (outside ? 0.0 : row.correction)) * 0.5};
                const double holeRadius{(row.holeDiameter + (outside ? row.correction : 0.0)) * 0.5};
                pathsMap[keyOf(row)].paths.push_back(Geo::Polyline{
                    Geo::Vertex{center},
                    Geo::Vertex{QPointF{center.x() + radius, center.y()}},
                    Geo::Vertex{QPointF{center.x(), center.y() + holeRadius}}
                });
            }
            if(skipped) qWarning().noquote() << tr("Threading: %1 slot(s) skipped in row \"%2\"").arg(skipped).arg(row.name.join(u' '));
            model->setCreate(rowIndex, false); // строка ушла в расчёт -- снять отметку
        }
    }

    for(auto& [used, data]: pathsMap) {
        const auto [usedToolId, depth, boardSide] = used;
        if(data.paths.size()) {
            GCode::Params gcp{App::toolHolder().tool(usedToolId), depth, std::move(data.paths)};
            if(dsbxDepth->isAuto()) gcp.params[GCode::Params::DepthAuto] = depths.size() < 2 && !tagged ? QString{} : u"_%1mm"_s.arg(gcp.getDepth());
            gcp.setSide(ui->rbInside->isChecked() ? GCode::Inner : GCode::Outer);
            // Для резьбы Convent -- это не попутный/встречный (тот однозначно
            // задан геометрией винтовой линии), а сторона старта: rbTop ->
            // climb -> идём сверху вниз, rbBottom -> convent -> снизу вверх.
            // См. threading.js.
            gcp.setConvent(!ui->rbTop->isChecked());
            gcp.setLeftHand(ui->rbLeft->isChecked());
            gcp.setCircle(ui->chbxCircle->isChecked());
            gcp.setChamfer(ui->chbxChamfer->isChecked());
            gcp.setStarts(ui->sbxStarts->value());

            GCode::File* gcode = new File{std::move(gcp)};
            gcode->setSide(boardSide);

            // Повторный Create для уже пересчитанного в этом показе формы
            // инструмента -- заменить его УП на месте (тот же id/узел дерева),
            // а не плодить дубли; при правке -- встать на место правящейся,
            // если её ещё не занял другой инструмент этого прогона.
            const std::tuple key{sourceId(), usedToolId, dsbxDepth->isAuto() ? depth : 0.0, boardSide};
            const auto it = createdFileIds_.find(key);
            createdFileIds_[key] = placeFile(gcode,
                {{u"tool", App::toolHolder().tool(usedToolId).nameEnc()}, {u"rows", indexes(data.toolsApertures)}},
                it != createdFileIds_.end() ? it->second : -1, r::contains(createdFileIds_ | v::values, fileId));
        }
    }

    QTimer::singleShot(1, Qt::CoarseTimer, [this] { header->onChecked(); });
    warn(notes);
}

void Form::updateName() {
    setDefaultName(ui->rbInside->isChecked() ? tr("Internal Thread") : tr("External Thread"));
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

GCode::FormParams Form::ownParams() {
    using namespace GCode::Field;
    return {
        choice(u"side"_s, u"thread in a hole or on a rod"_s, {{u"inside"_s, ui->rbInside}, {u"outside"_s, ui->rbOutside}}),
        choice(u"hand"_s, u"right-hand or left-hand thread"_s, {{u"right"_s, ui->rbRight}, {u"left"_s, ui->rbLeft}}),
        choice(u"start"_s, u"cut from the top down or from the bottom up"_s, {{u"top"_s, ui->rbTop}, {u"bottom"_s, ui->rbBottom}}),
        number(u"starts"_s, u"number of thread starts"_s, ui->sbxStarts),
        flag(u"circle"_s, u"full circle at the bottom"_s, ui->chbxCircle),
        flag(u"chamfer"_s, u"chamfer at the top"_s, ui->chbxChamfer),
        GCode::sourceFileParam(ui->cbxFile, u"file with the holes; circles - the drawn circles"_s),
        {{.name = u"holes"_s, .value = u"<threads|diameters>"_s, .help = u"only these: M5 or M5x0.8 - threads named in the file, 3,4 - holes of these diameters"_s, .byDefault = u"all that have a tool"_s}},
        {{.name = u"tool"_s, .value = u"<name|id>"_s, .help = u"thread mill for all of them"_s, .byDefault = u"by the diameter and the pitch of the thread"_s}},
        {{.name = u"tool.<thread|diameter>"_s, .value = u"<name|id>"_s, .help = u"thread mill for these: tool.M5=12, tool.3=12"_s, .many = true}},
        {{.name = u"correction"_s, .value = u"<-1...1>"_s, .help = u"correction of the thread diameter, mm"_s, .byDefault = u"0"_s}},
        {{.name = u"hole"_s, .value = u"<mm>"_s, .help = u"diameter of the drilled hole; outside - of the thread root. With holes=<diameters> the thread named in the file is ignored: its diameter is that of the hole plus correction"_s, .byDefault = u"from the file or by the thread pitch"_s}},
    };
}

void Form::applyParams(const Cli::Values& values) {
    updateState();
    on_cbxFileCurrentIndexChanged();
    if(!model || !model->rowCount()) throw Cli::Error{u"there are no holes"_s};

    const auto& rows = model->data();
    QStringList all;
    for(const Row& row: rows) {
        const QString hole = Cli::number(std::round(row.drilled * 1000) / 1000);
        all << (row.thread.exists() ? u"M%1x%2 (%3)"_s.arg(row.thread.diameter).arg(row.thread.pitch).arg(hole) : hole);
    }
    // Отверстие называют резьбой из файла -- M5, M5x0.8 -- или диаметром.
    struct Which {
        double diameter{}, pitch{};
        bool thread{};
        bool operator()(const Row& row) const {
            return thread ? row.thread.exists() && GCode::sameDiameter(row.thread.diameter, diameter) && (pitch == 0.0 || std::abs(row.thread.pitch - pitch) < 1e-3)
                          : GCode::sameDiameter(row.drilled, diameter);
        }
    };
    auto toWhich = [](const QString& name, const QString& value) {
        if(!value.startsWith(u'M')) return Which{.diameter = Cli::toNumber(name, value)};
        const QStringList parts = value.sliced(1).split(QRegularExpression{u"[x×]"_s});
        if(parts.size() > 2) throw Cli::UsageError{u"%1: %2 is not a thread, write M5 or M5x0.8"_s.arg(name, value)};
        return Which{Cli::toNumber(name, parts.front()), parts.size() > 1 ? Cli::toNumber(name, parts.back()) : 0.0, true};
    };
    auto exists = [&](const QString& name, const Which& which) {
        if(r::none_of(rows, which))
            throw Cli::UsageError{u"%1: there are no such holes; there are: %2"_s.arg(name, all.join(u", "_s))};
    };
    auto threadMill = [](const QString& name, const QString& value) {
        const Tool& tool = GCode::findTool(name, value);
        if(tool.type() != Tool::ThreadMill) throw Cli::UsageError{u"%1: %2 is not a thread mill"_s.arg(name, tool.name())};
        return tool.id();
    };

    std::vector<Which> only;
    if(values.has(u"holes"_s)) {
        for(const QString& part: values.value(u"holes"_s).split(u',')) {
            only.push_back(toWhich(u"holes"_s, part.trimmed()));
            exists(u"holes=%1"_s.arg(part.trimmed()), only.back());
        }
    }
    std::vector<std::pair<Which, Tool::ID>> own;
    for(const auto& [name, value]: values.items)
        if(static const QString prefix = u"tool."_s; name.startsWith(prefix)) {
            own.emplace_back(toWhich(name, name.sliced(prefix.size())), threadMill(name, value));
            exists(name, own.back().first);
        }
    const auto common = values.has(u"tool"_s) ? threadMill(u"tool"_s, values.value(u"tool"_s)) : Tool::ID::Null;
    auto limited = [&values](const QString& name, double min, double max) {
        const double value = Cli::toNumber(name, values.value(name));
        if(value < min || value > max) throw Cli::UsageError{u"%1: %2 is out of range %3 ... %4"_s.arg(name, values.value(name), Cli::number(min), Cli::number(max))};
        return value;
    };

    QStringList missing;
    for(int i{}; i < model->rowCount(); ++i) {
        auto here = [&](const Which& which) { return which(rows[i]); };
        const auto named = r::find_if(only, here);
        const bool taken = only.empty() || named != only.end();
        const auto it = r::find_if(own, here, &std::pair<Which, Tool::ID>::first);
        if(const auto id = it != own.end() ? it->second : common; id != Tool::ID::Null && taken) model->setToolId(i, id);
        if(taken && !only.empty() && model->toolId(i) <= Tool::ID::Null) missing << all[i];
        // Диаметр и отверстие названы сами -- резьба из файла ни при чём.
        if(named != only.end() && !named->thread && values.has(u"hole"_s)) model->dropThread(i);
        if(taken && model->wrongPitch(i))
            throw Cli::UsageError{u"the pitch of %1 is not that of the thread %2"_s.arg(App::toolHolder().tool(model->toolId(i)).name(), all[i])};
        model->setCreate(i, taken);
        if(values.has(u"correction"_s)) model->setCorrection(i, limited(u"correction"_s, -1.0, 1.0));
        if(values.has(u"hole"_s)) model->setHoleDiameter(i, limited(u"hole"_s, 0.0, 100.0));
    }
    header->onChecked();
    if(!missing.isEmpty()) throw Cli::Error{u"no thread mill for %1; name it: tool.<thread|diameter>="_s.arg(missing.join(u", "_s))};
    if(!pbCreate->isEnabled()) throw Cli::Error{u"no thread mill for any of the holes: %1; name it: tool="_s.arg(all.join(u", "_s))};
}

void Form::editFile(GCode::File* file) {
    // Строки таблицы и инструменты по ним форма строит из исходного файла
    // заново; из УП восстанавливаем общие настройки резьбы.
    const GCode::Params& gcp = file->params();
    if(gcp.params.contains(GCode::Params::Side))
        (gcp.side() == GCode::Inner ? ui->rbInside : ui->rbOutside)->setChecked(true);
    // Convent здесь -- сторона старта: climb (не convent) -- сверху, см. computePaths.
    if(gcp.params.contains(GCode::Params::Convent))
        (gcp.convent() ? ui->rbBottom : ui->rbTop)->setChecked(true);
    (gcp.leftHand() ? ui->rbLeft : ui->rbRight)->setChecked(true);
    ui->chbxCircle->setChecked(gcp.circle());
    ui->chbxChamfer->setChecked(gcp.chamfer());
    ui->sbxStarts->setValue(gcp.starts());
    GCode::Form::editFile(file);
}

} // namespace Threading

#include "moc_thr_form.cpp"
