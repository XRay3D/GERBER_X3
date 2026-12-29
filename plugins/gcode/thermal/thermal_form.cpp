/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "thermal_form.h"
#include "geo/polygon.h"
#include "ui_thermalform.h"

#include "thermal.h"
#include "thermal_delegate.h"
#include "thermal_model.h"
#include "thermal_node.h"
#include "thermal_previewitem.h"
#include <QScopedValueRollback>

#include "graphicsview.h"

namespace Thermal {

enum {
    Size = 24
};

Form::Form(GCode::Plugin* plugin)
    : GCode::Form{plugin, new Creator}
    , ui(new Ui::ThermalForm) {
    ui->setupUi(content);
    dsbxDepth->setAutoAvailable(false); // обрабатывают площадки из дерева
    ui->treeView->setIconSize(QSize(Size, Size));

    grid->setRowStretch(2, 1);
    grid->setRowStretch(7, 0);

    MySettings settings;
    settings.beginGroup(u"Thermal"_s);
    settings.getValue("angle", par.angle, 0.0);
    settings.getValue("count", par.count, 4);
    settings.getValue("tickness", par.tickness, 0.5);
    lastMax = settings.getValue(ui->dsbxAreaMax, 10.0);
    lastMin = settings.getValue(ui->dsbxAreaMin);
    settings.getValue(ui->chbxIgnoreCopper);
    settings.getValue(ui->chbxAperture, true);
    settings.getValue(ui->chbxPath);
    settings.getValue(ui->chbxPour);
    settings.endGroup();
    setWindowTitle(tr("Thermal Insulation Toolpath"));

    connect(ui->chbxAperture, &QCheckBox::toggled, this, &Form::updateThermalGi);
    connect(ui->chbxPath, &QCheckBox::toggled, this, &Form::updateThermalGi);
    connect(ui->chbxPour, &QCheckBox::toggled, this, &Form::updateThermalGi);
    connect(ui->toolHolder, &ToolSelectorForm::updateName, this, &Form::updateName);
    // Глубина задаёт диаметр V-фрезы: без перерисовки перемычки остались бы от
    // прежнего кольца, новое не пересекли, и пад вырезало бы целиком.
    connect(dsbxDepth, &DepthForm::valueChanged, this, &Form::onDsbxDepthValueChanged);
    connect(ui->treeView, &QTreeView::clicked, ui->treeView, qOverload<const QModelIndex&>(&QTreeView::edit));

    connect(ui->dsbxAreaMin, &QDoubleSpinBox::editingFinished, this, &Form::onDsbxAreaMinEditingFinished);
    connect(ui->dsbxAreaMax, &QDoubleSpinBox::editingFinished, this, &Form::onDsbxAreaMaxEditingFinished);

    updateName();
    updateButtonIconSize();

    if(0) {
        chbx = new QCheckBox{{}, ui->treeView};
        chbx->setMinimumHeight(ui->treeView->header()->height() - 4);
        chbx->setEnabled(false);
        auto lay = new QGridLayout{ui->treeView->header()};
        lay->addWidget(chbx, 0, 0, 1, 1, Qt::AlignLeft | Qt::AlignTop);
        lay->setContentsMargins(3, 0, 0, 0);
    }

    // Вид настраивается всегда: форма -- член плагина и создаётся при его
    // загрузке, когда файлов в проекте ещё нет, а делегат с пределами полей
    // нужен и потом.
    ui->treeView->setUniformRowHeights(true);
    ui->treeView->header()->setMinimumHeight(Size);
    ui->treeView->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    ui->treeView->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    ui->treeView->header()->setStretchLastSection(false);
    // ui->treeView->hideColumn(1);
    ui->treeView->setItemDelegate(new Delegate{this});

    updateFiles();
}

Form::~Form() {
    MySettings settings;
    settings.beginGroup(u"Thermal"_s);
    if(model) par = model->thParam();
    settings.setValue("angle", par.angle);
    settings.setValue("count", par.count);
    settings.setValue("tickness", par.tickness);
    settings.setValue(ui->dsbxAreaMax);
    settings.setValue(ui->dsbxAreaMin);
    settings.setValue(ui->chbxIgnoreCopper);
    settings.setValue(ui->chbxAperture);
    settings.setValue(ui->chbxPath);
    settings.setValue(ui->chbxPour);
    settings.endGroup();
    delete ui;
}

void Form::updateFiles() {
    disconnect(ui->cbxFile, qOverload<int>(&QComboBox::currentIndexChanged), this, &Form::updateThermalGi);
    ui->cbxFile->clear();

    updateCriterias();
    for(auto file: App::project().files()) {
        auto gos = file->getDataForGC(criterias, GCType::Profile, true);
        if(gos.size())
            ui->cbxFile->addItem(file->icon(), file->shortName(), file->id());
    }

    if(ui->cbxFile->count())
        updateThermalGi();

    widget()->setEnabled(ui->cbxFile->count());

    connect(ui->cbxFile, &QComboBox::currentIndexChanged, this, &Form::updateThermalGi);
}

// В списке id, а не указатели: файл могли закрыть или перечитать с диска, пока
// форма открыта.
AbstractFile* Form::sourceFile() const {
    const QVariant id = ui->cbxFile->currentData();
    return id.isValid() ? App::project().file(id.toInt()) : nullptr;
}


void Form::computePaths() {
    if(!tool.isValid()) {
        tool.errorMessageBox(this);
        return;
    }
    AbstractFile* srcFile = sourceFile();
    if(!srcFile) return; // нет ни одного подходящего файла или его закрыли

    // Вопросы о совпавшем имени и то, какую УП заменить, -- до расчёта: свой
    // gcp форма собирает сама, мимо getNewGcpWithGi().
    if(!resolveFileName()) return;

    gcp = {};

    // Пады -- одним слиянием, а не цепочкой |=: пообъектное объединение
    // квадратично по числу точных свипов (см. рамку в thermal.cpp).
    std::vector<Geo::Polygon> fills;
    for(auto& item: items_) {
        if(item->isValid()) {
            fills.append_range(item->fill().all());
            if(const Geo::Polygons& bridge = item->bridge(); !bridge.empty())
                gcp.supportCurvess.emplace_back(bridge.contours());
        }
    }
    gcp.closedCurves = Geo::Polygons{std::span<const Geo::Polygon>{fills}};

    gcp.setConvent(true);
    gcp.setSide(GCode::Outer);
    gcp.tools.push_back(tool);
    gcp.params[GCode::Params::Depth] = dsbxDepth->value();
    gcp.params[GCode::Params::FileSide].setValue(srcFile->side());
    gcp.params[Creator::FileId] = srcFile->id();
    gcp.params[Creator::IgnoreCopper] = ui->chbxIgnoreCopper->isChecked();
    // Медь уходит в расчёт копией: сам файл можно закрыть, пока он идёт.
    gcp.keepOut = srcFile->keepOut(ui->chbxIgnoreCopper->isChecked());
    gcp.keepOutTransform = srcFile->transform();
    fileCount = 1;
    emit createToolpath(&gcp);
}

void Form::updateName() {
    tool = ui->toolHolder->tool();
    setDefaultName(tr("Thermal"));
    redraw();
}

void Form::hideEvent(QHideEvent* event) { // NOTE clean and hide pr gi
    if(event->spontaneous()) return; // окно программы свернули: форма ещё понадобится
    setTreeModel(nullptr);
    items_.clear();
    event->accept();
}

// setModel() заводит новую модель выделения, а старую не удаляет -- она
// копилась бы на каждой пересборке вместе со своей связкой onSelectionChanged.
void Form::setTreeModel(Model* newModel) {
    if(model) par = model->thParam(); // строка «Все» переживает пересборку и закрытие
    QItemSelectionModel* oldSelection = ui->treeView->selectionModel();
    Model* oldModel = model;
    model = newModel;
    ui->treeView->setModel(newModel);
    delete oldSelection;
    delete oldModel;
    if(newModel)
        connect(ui->treeView->selectionModel(), &QItemSelectionModel::selectionChanged, this, &Form::onSelectionChanged);
}

void Form::updateThermalGi() {
    AbstractFile* file = sourceFile();
    if(!file)
        return;
    // Ниже крутится processEvents: флажки и поля формы при этом живы и снова
    // зовут сюда же -- вложенный вызов перестроил бы thPaths и items_ прямо
    // под циклом. Да и hideEvent может прийти посреди сборки.
    if(updating_)
        return;
    QScopedValueRollback guard{updating_, true};

    depth_ = dsbxDepth->value();

    setTreeModel(nullptr);
    items_.clear();

    auto* newModel = new Model{ui->treeView};
    newModel->appendRow(QIcon(), tr("All"), par);
    boardSide = file->side();

    updateCriterias();
    thPaths.clear();
    for(auto&& var: file->getDataForGC(criterias, GCType::Profile))
        thPaths[var.name].emplace_back(var.fill, var.pos);

    int count = std::accumulate(thPaths.begin(), thPaths.end(),
        0, [](int i, auto& val) { return i + int(val.second.size()); });

    QProgressDialog pd{u"create th"_s, {}, 0, count, this};
    pd.setWindowModality(Qt::WindowModal);
    pd.setCancelButton(nullptr);
    count = 0;
    { // create Preview Items
        QColor color{App::settings().theme() == DarkTheme ? Qt::white : Qt::black};

        for(const auto& [keyId, valVec]: thPaths) {
            if(valVec.empty())
                continue;
            auto node = newModel->appendRow(drawIcon(valVec.front().first, color), keyId, par);
            for(const auto& [paths, pos]: valVec) {
                auto tprItem = items_.emplace_back(std::make_shared<PreviewItem>(paths, pos, tool, depth_));
                tprItem->setVisible(true);
                tprItem->setOpacity(1.0);
                node->append(new Node{drawIcon(paths), {}, par, pos, tprItem.get(), newModel});
            }
            qApp->processEvents();
            pd.setValue(++count);
        }

        for(auto& item: items_) {
            App::grView().addItem(item.get());
            connect(item.get(), &AbstractThermPrGi::selectionChanged, this, &Form::setSelection);
        }
    }

    if(!isVisible()) { // форму закрыли, пока шла сборка
        delete newModel;
        items_.clear();
        return;
    }
    setTreeModel(newModel);
    // Обычно разрывают все найденные площадки, а не выбирают по одной:
    // строка «Все» отмечает группы, те -- свои площадки, площадки красятся.
    newModel->setData(newModel->index(0, 0, {}), Qt::Checked, Qt::CheckStateRole);
    if(0 && App::isDebug())
        ui->treeView->expandAll();
}

void Form::onSelectionChanged(const QItemSelection& selected, const QItemSelection& deselected) {
    for(const auto& index: selected.indexes()) {
        auto* node = static_cast<Node*>(index.internalPointer());
        auto* item = node->item();
        if(item)
            item->setSelected(true);
        else
            for(int i{}; i < node->childCount(); ++i)
                ui->treeView->selectionModel()->select(model->createIndex(i, 0, node->child(i)), QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }
    for(const auto& index: deselected.indexes()) {
        auto* node = static_cast<Node*>(index.internalPointer());
        auto* item = node->item();
        if(item)
            item->setSelected(false);
        else
            for(int i{}; i < node->childCount(); ++i)
                ui->treeView->selectionModel()->select(model->createIndex(i, 0, node->child(i)), QItemSelectionModel::Deselect | QItemSelectionModel::Rows);
    }
}

void Form::setSelection(const QModelIndex& selected, const QModelIndex& deselected) {
    if(selected.isValid())
        ui->treeView->selectionModel()->select(selected, QItemSelectionModel::Select | QItemSelectionModel::Rows);
    if(deselected.isValid())
        ui->treeView->selectionModel()->select(deselected, QItemSelectionModel::Deselect | QItemSelectionModel::Rows);
}

void Form::updateCriterias() {
    criterias.clear();
    if(ui->chbxAperture->isChecked())
        criterias.emplace_back(
            std::vector{GraphicObject::FlStamp} //
        );
    // Площади -- в мм²: Criteria::test сверяет их с go.fill.area(), прежний
    // множитель uScale² ушёл вместе с целочисленным клиппером.
    if(ui->chbxPath->isChecked())
        criterias.emplace_back(
            std::vector{GraphicObject::Line, GraphicObject::PolyLine},
            Range{ui->dsbxAreaMin->value(), ui->dsbxAreaMax->value()} //
        );
    if(ui->chbxPour->isChecked())
        criterias.emplace_back(
            std::vector{GraphicObject::Polygon, GraphicObject::Composite},
            Range{ui->dsbxAreaMin->value(), ui->dsbxAreaMax->value()} //
        );
}

void Form::redraw() {
    for(auto item: items_) item->redraw();
}

void Form::onDsbxDepthValueChanged(double arg1) {
    depth_ = arg1;
    redraw();
}

GCode::FormParams Form::ownParams() {
    using namespace GCode::Field;
    auto plain = [](const QString& name, const QString& value, const QString& help, const QString& byDefault) {
        return GCode::FormParam{
            {.name = name, .value = value, .help = help, .byDefault = byDefault}
        };
    };
    const ThParam standard;
    GCode::FormParam names = plain(u"names"_s, u"<name>"_s, u"only the pads with this aperture name, * and ? are allowed; can be repeated"_s, u"all"_s);
    names.many = true;
    return {
        GCode::Field::tool(ui->toolHolder),
        GCode::sourceFileParam(ui->cbxFile, u"Gerber file with the pads"_s),
        flag(u"aperture"_s, u"take flashed apertures"_s, ui->chbxAperture),
        flag(u"path"_s, u"take lines"_s, ui->chbxPath),
        flag(u"pour"_s, u"take copper pours"_s, ui->chbxPour),
        number(u"area-min"_s, u"smallest line or pour to take, mm²"_s, ui->dsbxAreaMin),
        number(u"area-max"_s, u"largest line or pour to take, mm²"_s, ui->dsbxAreaMax),
        flag(u"ignore-copper"_s, u"do not keep away from the other copper of the file"_s, ui->chbxIgnoreCopper),
        std::move(names),
        plain(u"angle"_s, u"<0...360>"_s, u"angle of the spokes, degrees"_s, Cli::number(standard.angle)),
        plain(u"thickness"_s, u"<0...10>"_s, u"width of a spoke, mm"_s, Cli::number(standard.tickness)),
        plain(u"count"_s, u"<0...16>"_s, u"number of the spokes"_s, QString::number(standard.count)),
    };
}

void Form::applyParams(const Cli::Values& values) {
    if(!sourceFile()) throw Cli::Error{u"there are no files with suitable pads"_s};
    // Пределы -- как у полей таблицы (Delegate::createEditor).
    auto limited = [&values](const QString& name, double max, double byDefault) {
        if(!values.has(name)) return byDefault;
        const double value = Cli::toNumber(name, values.value(name));
        if(value < 0.0 || value > max) throw Cli::UsageError{u"%1: %2 is out of range 0 ... %3"_s.arg(name, values.value(name), Cli::number(max))};
        return value;
    };
    const ThParam standard;
    ThParam param{
        .angle = limited(u"angle"_s, 360.0, standard.angle),
        .tickness = limited(u"thickness"_s, 10.0, standard.tickness),
        .count = standard.count,
    };
    if(values.has(u"count"_s)) param.count = Cli::toInt(u"count"_s, values.value(u"count"_s));
    limited(u"count"_s, 16.0, 0.0);

    setTreeModel(nullptr); // она вернула бы в par свою строку «Все»
    par = param;
    lastMin = ui->dsbxAreaMin->value();
    lastMax = ui->dsbxAreaMax->value();
    updateThermalGi();
    if(!model) return;

    const QStringList names = values.all(u"names"_s);
    if(names.isEmpty()) return;
    QStringList all;
    int taken{};
    for(int row = 1; row < model->rowCount({}); ++row) { // нулевая -- «Все»
        const QModelIndex index = model->index(row, 0, {});
        const QString name = index.data().toString();
        all << name;
        const bool fits = r::any_of(names, [&name](const QString& mask) { return Cli::fits(mask, name); });
        taken += fits;
        if(!fits) model->setData(index, Qt::Unchecked, Qt::CheckStateRole);
    }
    if(!taken) throw Cli::UsageError{u"names: nothing fits; there are: %1"_s.arg(all.join(u", "_s))};
}

void Form::editFile(GCode::File* file) {
    const GCode::Params& gcp = file->params();
    // Инструмент -- копия, снятая при расчёте: в базе его могло уже не остаться.
    if(!gcp.tools.empty()) ui->toolHolder->setTool(gcp.tool());
    if(auto it = gcp.params.find(Creator::IgnoreCopper); it != gcp.params.end())
        ui->chbxIgnoreCopper->setChecked(it->second.toBool());
    // Исходный файл -- по id; список пересобирает дерево термобарьеров.
    // Настройки отдельных падов в УП не сохраняются: их форма строит заново.
    if(auto it = gcp.params.find(Creator::FileId); it != gcp.params.end()) {
        const auto id = static_cast<int32_t>(it->second.toInt());
        for(int i{}; i < ui->cbxFile->count(); ++i)
            if(ui->cbxFile->itemData(i).toInt() == id) {
                ui->cbxFile->setCurrentIndex(i);
                break;
            }
    }
    GCode::Form::editFile(file);
}

void Form::onDsbxAreaMinEditingFinished() {
    if(lastMin != ui->dsbxAreaMin->value()) // skip if dsbxAreaMin hasn't changed
        lastMin = ui->dsbxAreaMin->value(), updateThermalGi();
}

void Form::onDsbxAreaMaxEditingFinished() {
    if(lastMax != ui->dsbxAreaMax->value()) // skip if dsbAreaMax hasn't changed
        lastMax = ui->dsbxAreaMax->value(), updateThermalGi();
}

} // namespace Thermal

#include "moc_thermal_form.cpp"
