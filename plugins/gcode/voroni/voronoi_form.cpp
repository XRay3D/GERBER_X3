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

#include "voronoi_form.h"
#include "ui_voronoiform.h"
#include "voronoi.h"

#include "graphicsview.h"
#include "settings.h"
#include <QMessageBox>

namespace Voronoi {

Form::Form(GCode::Plugin* plugin)
    : GCode::Form{plugin, new Creator}
    , ui(new Ui::VoronoiForm) {
    ui->setupUi(content);

    setWindowTitle(tr("Voronoi Toolpath"));

    ui->cbxSolver->setCurrentIndex(-1);

    MySettings settings;
    settings.beginGroup(u"VoronoiForm"_s);
    settings.getValue(ui->dsbxPrecision, 0.1);
    settings.getValue(ui->dsbxWidth);
    settings.getValue(ui->dsbxOffset, 1.0);
    settings.getValue(ui->cbxSolver);
    settings.getValue(ui->chbxNarrow);
    settings.getValue(ui->dsbxNarrowGap);
#ifdef _USE_CGAL_
#else
    // ui->cbxSolver->setCurrentIndex(0);
    // ui->cbxSolver->setEnabled(false);
#endif
    settings.endGroup();

    connect(dsbxDepth, &DepthForm::valueChanged, this, &Form::setWidth);
    //
    connect(ui->dsbxWidth, &QDoubleSpinBox::valueChanged, this, &Form::setWidth);
    connect(ui->toolHolder, &ToolSelectorForm::updateName, this, &Form::updateName);
    connect(ui->chbxNarrow, &QCheckBox::toggled, this, &Form::updateNarrow);

    updateNarrow();
    updateName();
    updateButtonIconSize();
}

Form::~Form() {
    MySettings settings;
    settings.beginGroup(u"VoronoiForm"_s);
    settings.setValue(ui->dsbxPrecision);
    settings.setValue(ui->dsbxWidth);
    settings.setValue(ui->cbxSolver);
    settings.setValue(ui->chbxNarrow);
    settings.setValue(ui->dsbxNarrowGap);
    settings.setValue(ui->dsbxOffset);
    settings.endGroup();
    delete ui;
}

void Form::computePaths() {
    const auto tool{ui->toolHolder->tool()};
    if(!tool.isValid()) {
        tool.errorMessageBox(this);
        return;
    }

    if(!getNewGcpWithGi()) return;

    gcp.setConvent(true);
    gcp.setSide(GCode::Outer);
    gcp.tools.push_back(tool);
    gcp.params[GCode::Params::Depth] = dsbxDepth->value();
    gcp.params[FrameOffset] = ui->dsbxOffset->value();
    gcp.params[Tolerance] = ui->dsbxPrecision->value();
    gcp.params[VoronoiType] = ui->cbxSolver->currentIndex();
    // При «Авто» диаметр у каждой глубины свой, и поле под него не правят.
    double width = ui->dsbxWidth->value();
    if(dsbxDepth->isAuto() && width > 0.0) width = std::max(width, tool.getDiameter(dsbxDepth->value()) + 0.05);
    gcp.params[Width] = width + 0.001;
    gcp.params[NarrowOnly] = ui->chbxNarrow->isChecked();
    gcp.params[NarrowGap] = ui->dsbxNarrowGap->value();

    emit createToolpath(&gcp);
}

void Form::updateName() {
    setDefaultName(tr("Voronoi"));
    setWidth(0.0);
}

QString Form::emptyMessage() const {
    return ui->chbxNarrow->isChecked()
        ? tr("There are no gaps that narrow between the selected items.")
        : GCode::Form::emptyMessage();
}

void Form::updateNarrow() {
    const bool narrow = ui->chbxNarrow->isChecked();
    ui->labelNarrowGap->setVisible(narrow);
    ui->dsbxNarrowGap->setVisible(narrow);
    ui->label_5->setEnabled(!narrow);
    ui->dsbxWidth->setEnabled(!narrow);
    setWidth(0.0); // пока поле не действовало, инструмент могли сменить
}

void Form::setWidth(double) {
    if(ui->chbxNarrow->isChecked()) return; // расширение не участвует
    if(dsbxDepth->isAuto()) return;          // глубина идёт за выделением -- см. computePaths
    const auto tool{ui->toolHolder->tool()};
    const double d = tool.getDiameter(dsbxDepth->value());
    if(ui->dsbxWidth->value() > 0.0 && (qFuzzyCompare(ui->dsbxWidth->value(), d) || ui->dsbxWidth->value() < d)) {
        QMessageBox::warning(this, tr("Warning"), tr("The width must be larger than the tool diameter!"));
        ui->dsbxWidth->setValue(d + 0.05);
    }
}

GCode::FormParams Form::ownParams() {
    using namespace GCode::Field;
    return {
        tool(ui->toolHolder),
        choice(u"solver"_s, u"library that builds the diagram"_s, ui->cbxSolver, {u"boost"_s, u"jc"_s}),
        number(u"precision"_s, u"accuracy of the diagram, mm"_s, ui->dsbxPrecision),
        number(u"frame"_s, u"distance from the contours to the outer frame, mm"_s, ui->dsbxOffset),
        flag(u"narrow"_s, u"only the gaps not wider than narrow-gap"_s, ui->chbxNarrow),
        number(u"narrow-gap"_s, u"width of a narrow gap, mm; 0 - the tool diameter"_s, ui->dsbxNarrowGap),
        number(u"width"_s, u"widen the isolation to this width, mm; 0 - one pass"_s, ui->dsbxWidth),
    };
}

void Form::editFile(GCode::File* file) {
    const GCode::Params& gcp = file->params();
    // Инструмент -- копия, снятая при расчёте: в базе его могло уже не остаться.
    if(!gcp.tools.empty()) ui->toolHolder->setTool(gcp.tool());
    if(auto it = gcp.params.find(VoronoiType); it != gcp.params.end())
        ui->cbxSolver->setCurrentIndex(static_cast<int>(it->second.toInt()));
    if(auto it = gcp.params.find(Tolerance); it != gcp.params.end())
        ui->dsbxPrecision->setValue(it->second.toDouble());
    if(auto it = gcp.params.find(FrameOffset); it != gcp.params.end())
        ui->dsbxOffset->setValue(it->second.toDouble());
    if(auto it = gcp.params.find(NarrowGap); it != gcp.params.end())
        ui->dsbxNarrowGap->setValue(it->second.toDouble());
    GCode::Form::editFile(file); // глубина -- до ширины: setWidth сверяет её с диаметром
    if(auto it = gcp.params.find(Width); it != gcp.params.end())
        ui->dsbxWidth->setValue(it->second.toDouble() - 0.001); // computePaths прибавляет 0.001
    // Флажок -- после ширины: снимая его, форма сверяет её с диаметром. В УП
    // прежних версий его нет, это обычный режим.
    const auto narrow = gcp.params.find(NarrowOnly);
    ui->chbxNarrow->setChecked(narrow != gcp.params.end() && narrow->second.toBool());
}

} // namespace Voronoi

#include "moc_voronoi_form.cpp"
