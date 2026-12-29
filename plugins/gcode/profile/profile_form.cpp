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
#include "profile_form.h"
#include "gcprofile_autogen/include/ui_profileform.h"
#include "profile.h"
#include "ui_profileform.h"

#include "gc_gi_bridge.h"
#include "geo/boolean.h"
#include "geo/path.h"
#include "geo/util.h"
#include "graphicsview.h"
#include "project.h"
#include "settings.h"
#include <QMessageBox>
#include <ranges>
#include <cmath>

namespace Profile {

Form::Form(GCode::Plugin* plugin)
    : GCode::Form{plugin, new Creator}
    , ui{new Ui::ProfileForm} {
    ui->setupUi(content);
    setWindowTitle(tr("Profile Toolpath"));

    ui->pbAddBridge->setIcon(QIcon::fromTheme(u"edit-cut"_s));

    ui->cbxBridgeAlignType->addItems({
        tr("Manually"),                    // Вручную.
        tr("Horizontally"),                // По Горизонтали.
        tr("Vertically"),                  // По Вертикали.
        tr("Horizontally and vertically"), // По Горизонтали и вертикали.
        tr("Through the distance"),        // Через расстояние.
        tr("Evenly around the perimeter"), // Равномерно по периметру.
        tr("Split"),                       // Разделить на Х частей.
    });

    // Порядок -- как в Creator::OpenLineSide.
    ui->cbxOpenSide->addItems({tr("All round"), tr("On the right"), tr("On the left")});

    // Рамкой выделяют по одному элементу: стрелки ждут конца.
    marksTimer_.setSingleShot(true);
    marksTimer_.setInterval(50);
    connect(&marksTimer_, &QTimer::timeout, this, &Form::updateSideMarks);

    MySettings settings;
    settings.beginGroup(u"Profile"_s);
    settings.getValue(ui->dsbxBridgeLenght, 1.0);
    settings.getValue(ui->dsbxBridgeHeight, 0.5);
    settings.getValue(ui->rbClimb);
    settings.getValue(ui->rbConventional);
    settings.getValue(ui->rbInside);
    settings.getValue(ui->rbOn);
    settings.getValue(ui->rbOutside);
    settings.getValue(ui->cbxTrimming);
    settings.getValue(ui->dsbxBridgeValue, 1.0);
    settings.getValue(ui->cbxBridgeAlignType, 1.0);
    settings.getValue(ui->cbxOpenSide, 0);
    readFinishing(settings);
    settings.getValue(ui->cbxSpiral, true);
    settings.getValue(varName(trimming_), 0);
    settings.endGroup();

    showFinishing(true);
    rb_clicked();

    // clang-format off
    connect(App::grViewPtr(),     &GraphicsView::mouseMove,      this, &Form::updateBridgePos);
    connect(dsbxDepth,            &DepthForm::valueChanged,      this, &Form::updateBridges);
    connect(ui->toolHolder,       &ToolSelectorForm::updateName, this, &Form::updateFinishing);
    connect(ui->cbxOpenSide,      &QComboBox::currentIndexChanged, this, &Form::updateSideMarks);
    connect(ui->dsbxBridgeLenght, &QDoubleSpinBox::valueChanged, this, &Form::updateBridges);
    connect(ui->pbAddBridge,      &QPushButton::clicked,         this, &Form::onAddBridgeClicked);
    connect(ui->pbClearBridges,   &QPushButton::clicked,         this, &Form::onAddBridgeClicked);
    connect(ui->rbClimb,          &QRadioButton::clicked,        this, &Form::rb_clicked);
    connect(ui->rbConventional,   &QRadioButton::clicked,        this, &Form::rb_clicked);
    connect(ui->rbInside,         &QRadioButton::clicked,        this, &Form::rb_clicked);
    connect(ui->rbOn,             &QRadioButton::clicked,        this, &Form::rb_clicked);
    connect(ui->rbOutside,        &QRadioButton::clicked,        this, &Form::rb_clicked);
    connect(ui->toolHolder,       &ToolSelectorForm::updateName, this, &Form::updateName);
    connect(ui->cbxTrimming,      &QCheckBox::toggled,           this, [this](bool checked) {
        if(side == GCode::On)
            checked ? trimming_ |= Trimming::Line : trimming_ &= ~Trimming::Line;
        else
            checked ? trimming_ |= Trimming::Corner : trimming_ &= ~Trimming::Corner;
    });
    // clang-format on
}

Form::~Form() {
    MySettings settings;
    settings.beginGroup(u"Profile"_s);
    settings.setValue(ui->dsbxBridgeLenght);
    settings.setValue(ui->dsbxBridgeHeight);
    settings.setValue(ui->rbClimb);
    settings.setValue(ui->rbConventional);
    settings.setValue(ui->rbInside);
    settings.setValue(ui->rbOn);
    settings.setValue(ui->rbOutside);
    settings.setValue(ui->cbxTrimming);
    settings.setValue(ui->cbxBridgeAlignType);
    settings.setValue(ui->dsbxBridgeValue);
    settings.setValue(ui->cbxOpenSide);
    writeFinishing(settings);
    settings.setValue(ui->cbxSpiral);
    settings.setValue(varName(trimming_));
    settings.endGroup();

    // На выходе из приложения вью уже разрушено вместе с мостиками.
    if(auto* view = App::grViewPtr())
        for(QGraphicsItem* giItem: view->items())
            if(giItem->type() == Gi::Type::Bridge)
                delete giItem;
    delete ui;
}

void Form::computePaths() {

    const auto tool{ui->toolHolder->tool()};
    if(!tool.isValid()) {
        tool.errorMessageBox(this);
        return;
    }

    if(!getNewGcpWithGi()) return;

    gcp.setConvent(ui->rbConventional->isChecked());
    gcp.setSide(side);
    gcp.tools.push_back(tool);
    gcp.params[GCode::Params::Depth] = dsbxDepth->value();

    gcp.params[GCode::Params::SpiralRamp] = ui->cbxSpiral->isChecked();

    if(side == GCode::On)
        gcp.params[Creator::TrimmingOpenPaths] = ui->cbxTrimming->isChecked();
    else
        gcp.params[Creator::TrimmingCorners] = ui->cbxTrimming->isChecked();
    if(side == GCode::Outer && ui->cbxOpenSide->currentIndex() != Creator::AllRound)
        gcp.params[Creator::OpenSide] = ui->cbxOpenSide->currentIndex();
    setFinishing(gcp);

    // Мостики: в расчёт уходят центры ok-мостов полилинией в supportCurvess
    // (сериализуется с проектом), длина и высота таба -- параметрами. Круги
    // реза по центрам строит File::saveMillingProfileBridges: их радиус
    // зависит от припуска, известного только там.
    updateBridges(); // статики моста -- к текущему инструменту и стороне
    Geo::Polyline bridgePts;
    for(Gi::Bridge* item: App::grView().items<Gi::Bridge>())
        if(item->ok()) bridgePts.emplace_back(item->pos());
    if(!bridgePts.empty()) {
        Geo::Polylines group;
        group.emplace_back(std::move(bridgePts));
        gcp.supportCurvess.emplace_back(std::move(group));
        gcp.params[Creator::BridgeLen] = ui->dsbxBridgeLenght->value();
        gcp.params[Creator::BridgeHeight] = ui->dsbxBridgeHeight->value();
    }

    fileCount = 1;
    emit createToolpath(&gcp);
}

void Form::updateName() {
    setDefaultName(names[side]);
    updateBridges();
}

void Form::resizeEvent(QResizeEvent* event) {
    updatePixmap();
    QWidget::resizeEvent(event);
}

void Form::showEvent(QShowEvent* event) {
    updatePixmap();
    if(!event->spontaneous())
        for(Gi::Bridge* bridge: App::grView().items<Gi::Bridge>())
            bridge->setVisible(true);
    // Базовая, а не QWidget: в GCode::Form::showEvent сбрасывается режим правки.
    GCode::Form::showEvent(event);
    if(event->spontaneous()) return;
    connect(App::grView().scene(), &QGraphicsScene::selectionChanged, &marksTimer_, qOverload<>(&QTimer::start), Qt::UniqueConnection);
    updateSideMarks();
}

// Мосты -- принадлежность формы: панель закрыли (или сменили на другую
// обработку) -- их на сцене не видно, открыли снова -- они на месте. Мост,
// ехавший за курсором, ещё не поставлен, и вместе с панелью уходит совсем.
void Form::hideEvent(QHideEvent* event) {
    GCode::Form::hideEvent(event);
    if(event->spontaneous()) return; // свернули окно -- сцену тоже не видно
    auto* view = App::grViewPtr(); // на выходе из приложения его уже нет
    if(!view) return;
    delete sideMarks_;
    disconnect(view->scene(), nullptr, &marksTimer_, nullptr);
    delete Gi::Bridge::moveBrPtr(); // деструктор сам обнулит указатель
    for(Gi::Bridge* bridge: view->items<Gi::Bridge>())
        bridge->setVisible(false);
}

void Form::onAddBridgeClicked() {
    if(sender() == ui->pbClearBridges) {
        qDeleteAll(App::grView().items<Gi::Bridge>());
        return;
    }

    updateBridges(); // статики моста -- к текущему инструменту и стороне

    const double value = ui->dsbxBridgeValue->value();
    // Место, которое мост занимает на контуре: перемычка плюс след фрезы.
    const double footprint = Gi::Bridge::lenght() + Gi::Bridge::toolDiam();

    // Мост в точке: добавить, прилипить, оставить -- если прилип и место
    // свободно. Свободу проверяем ПОСЛЕ прилипания: повторное нажатие кнопки
    // приводит мосты туда же, куда и в прошлый раз, но сырые точки у них
    // могли разойтись.
    auto addAt = [](QPointF pos) {
        auto* brItem = App::grView().addItem<Gi::Bridge>();
        brItem->setVisible(true);
        brItem->setOpacity(1.0);
        brItem->setPos(brItem->snapedPos(pos));
        if(!brItem->ok() || brItem->overlapsOther())
            delete brItem;
    };

    // Предпочтительные посадочные места -- СЕРЕДИНЫ прямых сегментов, где
    // мост помещается целиком: на прямой перемычка выходит ровной, а у дуги
    // и коротышки шансов меньше -- они на крайний случай.
    struct Candidate {
        double at;     // положение середины по длине дуги контура
        QPointF point; // сама середина
        bool used{};
    };
    auto candidatesOf = [footprint](const Geo::Polyline& curve) {
        std::vector<Candidate> candidates;
        double at{};
        for(auto&& [fr, to]: Geo::segments(curve)) {
            const double segLen = Geo::segmentLength(fr, to);
            if(!fr.isArc() && segLen >= footprint)
                candidates.push_back({at + segLen * 0.5, (fr + to) * 0.5});
            at += segLen;
        }
        return candidates;
    };

    // Точка на расстоянии length вдоль контура (по дуге, не по хорде).
    auto pointAtLength = [](const Geo::Polyline& curve, double length) {
        for(auto&& [fr, to]: Geo::segments(curve)) {
            const double segLen = Geo::segmentLength(fr, to);
            if(length > segLen) {
                length -= segLen;
                continue;
            }
            const double t = segLen > 0.0 ? length / segLen : 0.0;
            if(auto arc = Geo::arcOf(fr, to, fr.bulge)) return arc->pointAt(t);
            return QPointF{fr + (to - fr) * t};
        }
        return curve.empty() ? QPointF{} : QPointF{curve.back()};
    };

    // Вдоль контура: либо через каждые value мм, либо value штук на периметр.
    // Каждая цель притягивается к ближайшей свободной середине прямого
    // участка; не дальше полушага -- иначе место уже «чужое», и лучше дуга
    // точно в цели, чем прямая на другом конце контура.
    auto addAlong = [&](bool evenly) {
        for(Gi::Item* gi: App::grView().selectedItems<Gi::Item>())
            for(const Geo::Polyline& curve: gi->curves()) {
                const double perimeter = curve.perimeter();
                if(perimeter <= 0.0) continue;
                const int count = evenly ? int(value) : int(perimeter / value);
                if(count < 1) continue;
                const double step = evenly ? perimeter / count : value;
                auto candidates = candidatesOf(curve);
                for(int i{}; i < count; ++i) {
                    const double target = step * i;
                    Candidate* best{};
                    double bestDist = std::numeric_limits<double>::max();
                    for(Candidate& candidate: candidates) {
                        if(candidate.used) continue;
                        double dist = std::abs(candidate.at - target);
                        if(curve.closed) // по кольцу ближе бывает через шов
                            dist = std::min(dist, perimeter - dist);
                        if(dist < bestDist) bestDist = dist, best = &candidate;
                    }
                    if(best && bestDist <= step * 0.5) {
                        best->used = true;
                        addAt(best->point);
                    } else
                        addAt(pointAtLength(curve, target));
                }
            }
    };

    // Сетка по габариту выделенного: value линий по горизонтали/вертикали,
    // мост -- в пересечении линии с контуром, по возможности сдвинутый к
    // середине прямого сегмента, в который попал. Дуга проверяется хордой:
    // точную посадку на неё доводит snapedPos.
    auto addHorizontallyVertically = [&](BridgeAlign align) {
        for(Gi::Item* gi: App::grView().selectedItems<Gi::Item>()) {
            const auto curves = gi->curves();
            QRectF bounds;
            for(const Geo::Polyline& curve: curves)
                bounds |= curve.boundingRect();
            const double stepH = bounds.width() / (value + 1);
            const double stepV = bounds.height() / (value + 1);

            auto testAndAdd = [&](const QLineF& test, const Geo::Vertex& fr, const Geo::Vertex& to) {
                const QLineF srcline{fr, to};
                QPointF intersect;
                if(test.intersects(srcline, &intersect) != QLineF::BoundedIntersection) return;
                if(!fr.isArc() && srcline.length() >= footprint)
                    intersect = (fr + to) * 0.5; // середина прямого участка
                addAt(intersect);
            };

            for(int var = 1; var <= int(value); ++var) {
                const QLineF testLineH{
                    {bounds.left() + stepH * var, bounds.bottom() + 1},
                    {bounds.left() + stepH * var, bounds.top() - 1   }
                };
                const QLineF testLineV{
                    {bounds.left() - 1,  bounds.top() + stepV * var},
                    {bounds.right() + 1, bounds.top() + stepV * var}
                };
                for(const Geo::Polyline& curve: curves)
                    for(auto&& [fr, to]: Geo::segments(curve)) {
                        if(align & Horizontally) testAndAdd(testLineH, fr, to);
                        if(align & Vertically) testAndAdd(testLineV, fr, to);
                    }
            }
        }
    };

    switch(auto at = BridgeAlign(ui->cbxBridgeAlignType->currentIndex()); at) {
    case Manually: {
        if(Gi::Bridge::moveBrPtr()) break; // один уже едет за курсором
        auto brItem = new Gi::Bridge;
        App::grView().addItem(brItem);
        brItem->setVisible(true);
        brItem->setOpacity(1.0);
        Gi::Bridge::moveBrPtr() = brItem; // ездит за курсором до клика
    } break;
    case Horizontally:
    case Vertically:
    case HorizontallyVertically:
        addHorizontallyVertically(at);
        break;
    case ThroughTheDistance:
        addAlong(false);
        break;
    case EvenlyDround:
        addAlong(true);
        break;
    case Split:
        for(Gi::Item* gi: App::grView().selectedItems<Gi::Item>())
            for(auto&& curve: gi->curves()) {
                if(curve.size() != 2) continue;
                addAt(QLineF{curve.front(), curve.back()}.center());
            }
        break;
    default: break;
    }
}

void Form::updateBridges() {
    Gi::Bridge::lenght() = ui->dsbxBridgeLenght->value();
    Gi::Bridge::toolDiam() = ui->toolHolder->tool().getDiameter(dsbxDepth->value());
    Gi::Bridge::millingSide() = side;
    r::for_each(App::grView().items<Gi::Bridge>(), &Gi::Bridge::updatePath);
}

void Form::updatePixmap() {
    int size = qMin(ui->lblPixmap->height(), ui->lblPixmap->width());
    ui->lblPixmap->setPixmap(QIcon::fromTheme(pixmaps[side + direction * 3]).pixmap(QSize(size, size)));
}

void Form::rb_clicked() {
    if(ui->rbOn->isChecked()) {
        side = GCode::On;
        ui->cbxTrimming->setText(tr("Trimming"));
        ui->cbxTrimming->setChecked(trimming_ & Trimming::Line);
    } else if(ui->rbOutside->isChecked()) {
        side = GCode::Outer;
        ui->cbxTrimming->setText(tr("Corner Trimming"));
        ui->cbxTrimming->setChecked(trimming_ & Trimming::Corner);
    } else if(ui->rbInside->isChecked()) {
        side = GCode::Inner;
        ui->cbxTrimming->setText(tr("Corner Trimming"));
        ui->cbxTrimming->setChecked(trimming_ & Trimming::Corner);
    }

    if(ui->rbClimb->isChecked())
        direction = GCode::Climb;
    else if(ui->rbConventional->isChecked())
        direction = GCode::Conventional;

    updateName();
    updateButtonIconSize();
    updateFinishing();

    // Внутрь линию не сожмёшь, а поверху она одна.
    ui->lblOpenSide->setEnabled(side == GCode::Outer);
    ui->cbxOpenSide->setEnabled(side == GCode::Outer);
    updateSideMarks();

    updatePixmap();
}

double Form::finishDiameter() const {
    // При On контур не смещается вовсе, чистовому проходу неоткуда взяться.
    const Tool& tool = ui->toolHolder->tool();
    return side == GCode::On || tool.type() == Tool::Laser ? 0.0 : tool.getDiameter(dsbxDepth->value());
}

// Стрелка хода линии с кружком фрезы сбоку. Размер экранный: смысл в ней при
// любом масштабе один.
class SideMarks final : public QGraphicsObject {
public:
    SideMarks(const Geo::Polylines& lines, bool left) {
        setAcceptedMouseButtons(Qt::NoButton);
        setZValue(std::numeric_limits<double>::max());
        for(const Geo::Polyline& line: lines)
            if(line.perimeter() > 0.0) addMark(line, left);
    }
    QRectF boundingRect() const override { return {}; }
    void paint(QPainter*, const QStyleOptionGraphicsItem*, QWidget*) override { }

private:
    void addMark(const Geo::Polyline& line, bool left) {
        const auto [first, second] = Geo::splitAt(line, line.perimeter() * 0.5);
        const QPointF dir = Geo::tangentAt(second[0], second[1], 0.0);
        QPainterPath arrow;
        arrow.moveTo(-14, 0);
        arrow.lineTo(+14, 0);
        arrow.moveTo(+7, -5);
        arrow.lineTo(+14, 0);
        arrow.lineTo(+7, +5);
        QPainterPath mill;
        mill.addEllipse(QPointF{-4, left ? -10 : +10}, 5, 5);
        const QColor color = Qt::green; // как у мостиков: траектории белые
        for(const bool filled: {false, true}) {
            auto* item = new QGraphicsPathItem{filled ? mill : arrow, this};
            item->setFlag(ItemIgnoresTransformations);
            item->setAcceptedMouseButtons(Qt::NoButton);
            item->setPen(filled ? QPen{Qt::NoPen} : QPen{color, 2.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin});
            item->setBrush(filled ? QBrush{color} : QBrush{Qt::NoBrush});
            item->setPos(second.front());
            // На экране Y вниз, на сцене вверх.
            item->setRotation(qRadiansToDegrees(std::atan2(-dir.y(), dir.x())));
        }
    }
};

void Form::updateSideMarks() {
    delete sideMarks_;
    const bool shown = isVisible() && side == GCode::Outer && ui->cbxOpenSide->currentIndex() != Creator::AllRound;
    if(!shown || !App::grViewPtr()) return;

    // Те же линии и тем же порядком, что уйдут в расчёт (getNewGcpWithGi):
    // сшитая из кусков идёт так, как её повернула Geo::normalize.
    Geo::Polylines lines;
    for(Gi::Item* gi: selectedItems())
        for(Geo::Polyline& curve: gi->curves())
            if(!curve.isClosed()) lines.push_back(std::move(curve));
    if(lines.empty()) return;
    lines = Geo::normalize(std::move(lines), App::project().glue()).open;
    // Тысяча стрелок уже ничего не показывает, а сцену тормозит.
    lines.resize(std::min<std::size_t>(lines.size(), 1000));
    App::grView().scene()->addItem(sideMarks_ = new SideMarks{lines, ui->cbxOpenSide->currentIndex() == Creator::LeftSide});
}

void Form::updateBridgePos(QPointF pos) {
    if(Gi::Bridge::moveBrPtr())
        Gi::Bridge::moveBrPtr()->setPos(pos);
}

GCode::FormParams Form::ownParams() {
    using namespace GCode::Field;
    static const QStringList placement{u"horizontal"_s, u"vertical"_s, u"both"_s, u"distance"_s, u"count"_s, u"split"_s};
    GCode::FormParams params{
        tool(ui->toolHolder),
        choice(u"side"_s, u"side of the contour the tool goes along"_s, {{u"outside"_s, ui->rbOutside}, {u"inside"_s, ui->rbInside}, {u"on"_s, ui->rbOn}}),
        choice(u"direction"_s, u"milling direction"_s, {{u"climb"_s, ui->rbClimb}, {u"conventional"_s, ui->rbConventional}}),
        flag(u"trimming"_s, u"trim the corners, or the open lines with side=on"_s, ui->cbxTrimming),
        choice(u"open-side"_s, u"open lines: go around or along one side"_s, ui->cbxOpenSide, {u"around"_s, u"right"_s, u"left"_s}),
        flag(u"spiral"_s, u"go down along the contour instead of plunging"_s, ui->cbxSpiral),
        number(u"bridge-length"_s, u"length of a bridge, mm"_s, ui->dsbxBridgeLenght),
        number(u"bridge-height"_s, u"thickness of a bridge, mm"_s, ui->dsbxBridgeHeight),
        {{.name = u"bridges"_s, .value = u"<number>"_s, .help = u"put bridges on the selected contours; the number is read according to bridge-placement"_s, .byDefault = u"no bridges"_s}},
        {{.name = u"bridge-placement"_s, .value = placement.join(u'|'),
            .help = u"count: this many along the perimeter; distance: one every so many mm; horizontal, vertical, both: this many lines across the contour; split: in the middle of a single straight line"_s,
            .byDefault = u"count"_s}},
    };
    params.append_range(finishParams());
    return params;
}

void Form::applyParams(const Cli::Values& values) {
    // Мостики -- предметы сцены: от прошлой команды они остались на ней.
    ui->pbClearBridges->click();
    if(values.has(u"bridge-placement"_s) && !values.has(u"bridges"_s)) throw Cli::UsageError{u"bridge-placement needs bridges"_s};
    if(!values.has(u"bridges"_s)) return;

    // Порядок -- как у слов в ownParams.
    static constexpr BridgeAlign aligns[]{Horizontally, Vertically, HorizontallyVertically, ThroughTheDistance, EvenlyDround, Split};
    static const QStringList placement{u"horizontal"_s, u"vertical"_s, u"both"_s, u"distance"_s, u"count"_s, u"split"_s};
    ui->cbxBridgeAlignType->setCurrentIndex(aligns[Cli::toChoice(u"bridge-placement"_s, values.value(u"bridge-placement"_s, u"count"_s), placement)]);
    GCode::Field::number(u"bridges"_s, {}, ui->dsbxBridgeValue).set({values.value(u"bridges"_s)});
    ui->pbAddBridge->click();
    if(App::grView().items<Gi::Bridge>().empty()) throw Cli::Error{u"bridges: there is no room for them on the selected contours"_s};
}


void Form::editFile(GCode::File* file) {
    const GCode::Params& gcp = file->params();

    // Радиокнопки первыми: их rb_clicked() зовёт updateName() и updateFinishing(),
    // то есть перебивает и имя, и припуск. База ставит их после этого.
    if(gcp.params.contains(GCode::Params::Side))
        switch(gcp.side()) {
        case GCode::On   : ui->rbOn->setChecked(true); break;
        case GCode::Outer: ui->rbOutside->setChecked(true); break;
        case GCode::Inner: ui->rbInside->setChecked(true); break;
        }
    if(gcp.params.contains(GCode::Params::Convent))
        (gcp.convent() ? ui->rbConventional : ui->rbClimb)->setChecked(true);

    // Инструмент -- копия, снятая при расчёте: в базе инструментов его могло уже
    // не остаться, поэтому ставим как есть, не разыскивая по id.
    if(!gcp.tools.empty()) ui->toolHolder->setTool(gcp.tool());

    rb_clicked(); // setChecked не шлёт clicked: сторону и направление снимаем сами

    ui->cbxSpiral->setChecked(gcp.spiralRamp());

    auto value = [&gcp](const QString& key) {
        auto it = gcp.params.find(key);
        return it == gcp.params.end() ? GCode::Variant{} : it->second;
    };

    ui->cbxTrimming->setChecked(gcp.params.contains(Creator::TrimmingOpenPaths)
            ? value(Creator::TrimmingOpenPaths).toBool()
            : value(Creator::TrimmingCorners).toBool());

    if(side == GCode::Outer)
        ui->cbxOpenSide->setCurrentIndex(static_cast<int>(value(Creator::OpenSide).toInt()));

    // База ставит глубину, имя, чистовой, сторону платы и восстанавливает сцену.
    GCode::Form::editFile(file);

    // Мостики: восстановить по центрам из УП -- ПОСЛЕ базы, когда сцена
    // (видимость и выделение) уже восстановлена и снапу есть к чему липнуть.
    qDeleteAll(App::grView().items<Gi::Bridge>());
    if(auto it = gcp.params.find(Creator::BridgeLen); it != gcp.params.end())
        ui->dsbxBridgeLenght->setValue(it->second.toDouble());
    if(auto it = gcp.params.find(Creator::BridgeHeight); it != gcp.params.end())
        ui->dsbxBridgeHeight->setValue(it->second.toDouble());
    updateBridges();
    for(const Geo::Polylines& group: gcp.supportCurvess)
        for(const Geo::Polyline& centers: group)
            for(const Geo::Vertex& center: centers) {
                auto* brItem = App::grView().addItem<Gi::Bridge>();
                brItem->setVisible(true);
                brItem->setOpacity(1.0);
                brItem->setPos(brItem->snapedPos(center));
                if(!brItem->ok())
                    delete brItem;
            }
}

} // namespace Profile

#include "moc_profile_form.cpp"
