/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.0.0                                                           *
 * Date      :  December 29, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "gc_simdialog.h"
#include "gc_file.h"
#include "gc_moves.h"
#include "gc_viewer3d.h"
#include "gc_viewerpane.h"

#include "app.h"
#include "gi_point.h"
#include "project.h"
#include "settings.h"

#include <QBoxLayout>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QDropEvent>
#include <QHeaderView>
#include <QLabel>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QSlider>
#include <QSplitter>
#include <QTimer>
#include <QVector2D>
#include <QTreeWidget>

#include <numbers>
#include <set>

using namespace Qt::Literals;

namespace GCode {

namespace {

QPointer<SimDialog>& instance() {
    static QPointer<SimDialog> dialog;
    return dialog;
}

const QString simSettingsGroup = u"GCodeSimDialog"_s;
const QString simGeometryKey = u"geometry"_s;
const QString simSplitterKey = u"splitter"_s;
const QString simSpeedKey = u"speed"_s;
const QString simRapidKey = u"rapidFeed"_s;
const QString simPathsKey = u"toolpaths"_s;
const QString simByProgramKey = u"byProgram"_s;
const QString simDetailKey = u"detail"_s;
const QString simNoCopperKey = u"noCopper"_s;
const QString simStockColorKey = u"stockColor"_s;

constexpr QColor aluminium{190, 194, 200};

// Ряд скоростей проигрывания: ×1 -- как на станке.
constexpr double speeds[]{0.25, 0.5, 1.0, 2.0, 5.0, 10.0, 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0};
constexpr int detailSizes[]{2048, 4096, 8192};
constexpr int sliderSteps = 100000;
// Прогиб хорды дуги: мельче текселя карты при любой разумной плате.
constexpr double chordTolerance = 0.005;

enum Column {
    ColName,
    ColSide,
    ColTool,
    ColTime,
};

QString clock(double seconds) {
    const qint64 total = qRound64(seconds);
    return u"%1:%2:%3"_s.arg(total / 3600).arg(total / 60 % 60, 2, 10, u'0').arg(total % 60, 2, 10, u'0');
}

QIcon swatch(QRgb color) {
    QPixmap pixmap{12, 12};
    pixmap.fill(Qt::transparent);
    QPainter painter{&pixmap};
    painter.setPen(QColor{0, 0, 0, 90});
    painter.setBrush(QColor::fromRgb(color));
    painter.drawRect(0, 0, 11, 11);
    return pixmap;
}

// Строки списка перетаскиваются: порядок в нём -- порядок исполнения.
class ProgramTree : public QTreeWidget {
public:
    using QTreeWidget::QTreeWidget;
    std::function<void()> reordered;

protected:
    void dropEvent(QDropEvent* event) override {
        QTreeWidget::dropEvent(event);
        if(reordered) reordered();
    }
};

} // namespace

void SimDialog::showFor(QWidget* parent, int32_t only) {
    auto& dialog = instance();
    if(!dialog) {
        dialog = new SimDialog{parent};
        dialog->setAttribute(Qt::WA_DeleteOnClose);
    }
    dialog->only_ = only;
    dialog->refresh();
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
}

void SimDialog::projectChanged() {
    if(auto& dialog = instance(); dialog) dialog->refreshTimer_->start();
}

SimDialog::SimDialog(QWidget* parent)
    : QDialog{parent} {
    setWindowTitle(tr("Machining Preview"));

    MySettings settings;
    settings.beginGroup(simSettingsGroup);
    if(!restoreGeometry(settings.value(simGeometryKey).toByteArray())) resize(1300, 760);

    // --- список программ
    auto listPane = new QWidget{this};
    auto tree = new ProgramTree{listPane};
    tree_ = tree;
    tree_->setObjectName(u"treePrograms"_s);
    tree_->setHeaderLabels({tr("Program"), tr("Side"), tr("Tool"), tr("Time")});
    tree_->setRootIsDecorated(false);
    tree_->setUniformRowHeights(true);
    tree_->setSelectionMode(QAbstractItemView::SingleSelection);
    tree_->setDragDropMode(QAbstractItemView::InternalMove);
    tree_->setToolTip(tr("Programs run from top to bottom: drag a row to change the order.\n"
                         "A click moves the time to the start of the program."));
    // Все столбцы -- по содержимому: имя программы не должно сжиматься в ноль
    // ради инструмента; не поместилось -- список прокручивается.
    tree_->header()->setStretchLastSection(false);
    tree_->header()->setSectionResizeMode(QHeaderView::ResizeToContents);

    auto btnAll = new QPushButton{tr("All"), listPane};
    btnAll->setObjectName(u"pbAll"_s);
    btnAll->setToolTip(tr("Run all programs"));
    auto btnOnly = new QPushButton{tr("Only this"), listPane};
    btnOnly->setObjectName(u"pbOnly"_s);
    btnOnly->setToolTip(tr("Run the selected program alone"));
    // Заготовка -- не обязательно плата: у детали из листа меди нет, а цвет свой.
    chbxNoCopper_ = new QCheckBox{tr("No copper"), listPane};
    chbxNoCopper_->setObjectName(u"chbxNoCopper"_s);
    chbxNoCopper_->setToolTip(tr("The stock is of one material: a sheet of metal, plastic or wood"));
    chbxNoCopper_->setChecked(settings.value(simNoCopperKey, false).toBool());
    btnStockColor_ = new QPushButton{listPane};
    btnStockColor_->setObjectName(u"pbStockColor"_s);
    btnStockColor_->setToolTip(tr("Color of the stock without copper"));
    btnStockColor_->setFixedSize(btnAll->sizeHint().height(), btnAll->sizeHint().height());
    stockColor_ = settings.value(simStockColorKey, aluminium).value<QColor>();
    if(!stockColor_.isValid()) stockColor_ = aluminium;
    lblNotice_ = new QLabel{listPane};
    lblNotice_->setWordWrap(true);
    lblNotice_->hide();
    {
        auto buttons = new QHBoxLayout;
        buttons->addWidget(btnAll);
        buttons->addWidget(btnOnly);
        buttons->addStretch();
        buttons->addWidget(chbxNoCopper_);
        buttons->addWidget(btnStockColor_);
        auto layout = new QVBoxLayout{listPane};
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(tree_, 1);
        layout->addLayout(buttons);
        layout->addWidget(lblNotice_);
    }

    // --- вид
    auto viewPane = new ViewerPane{true, this};
    viewer_ = viewPane->viewer();
    chbxPaths_ = new QCheckBox{tr("Toolpaths"), viewPane};
    chbxPaths_->setObjectName(u"chbxPaths"_s);
    chbxPaths_->setToolTip(tr("Show the tool trajectories over the stock"));
    chbxPaths_->setChecked(settings.value(simPathsKey, true).toBool());
    chbxPaths_->setFocusPolicy(Qt::NoFocus);
    chbxByProgram_ = new QCheckBox{tr("By program"), viewPane};
    chbxByProgram_->setObjectName(u"chbxByProgram"_s);
    chbxByProgram_->setToolTip(tr("Paint what is cut with the colour of the program that cut it"));
    chbxByProgram_->setChecked(settings.value(simByProgramKey, false).toBool());
    chbxByProgram_->setFocusPolicy(Qt::NoFocus);
    cbxDetail_ = new QComboBox{viewPane};
    cbxDetail_->setObjectName(u"cbxDetail"_s);
    cbxDetail_->addItems({tr("Coarse"), tr("Normal"), tr("Fine")});
    cbxDetail_->setToolTip(tr("Detail of the stock: the long side of the board in 2048, 4096 or 8192 cells.\n"
                              "Finer detail takes more video memory."));
    cbxDetail_->setCurrentIndex(std::clamp(settings.value(simDetailKey, 1).toInt(), 0, 2));
    cbxDetail_->setFocusPolicy(Qt::NoFocus);
    viewPane->addToolWidget(chbxPaths_);
    viewPane->addToolWidget(chbxByProgram_);
    viewPane->addToolWidget(cbxDetail_);

    // --- проигрывание
    // Кнопки -- как у ракурсов над видом: той же высоты, квадратные, значки из темы программы.
    // Имена -- литералами в setObjectName: по ним справка привязана к виджетам (help_check).
    const int side = btnAll->sizeHint().height();
    auto iconButton = [this, side](const QString& icon, const QString& tip) {
        auto button = new QPushButton{QIcon::fromTheme(icon), {}, this};
        button->setToolTip(tip);
        button->setFixedSize(side, side);
        button->setFocusPolicy(Qt::NoFocus);
        return button;
    };
    auto btnStart = iconButton(u"media-skip-backward"_s, tr("To the start: the whole stock"));
    btnStart->setObjectName(u"tbStart"_s);
    btnPlay_ = iconButton(u"media-playback-start"_s, tr("Play / pause"));
    btnPlay_->setObjectName(u"tbPlay"_s);
    auto btnEnd = iconButton(u"media-skip-forward"_s, tr("To the end: the result"));
    btnEnd->setObjectName(u"tbEnd"_s);
    slider_ = new QSlider{Qt::Horizontal, this};
    slider_->setObjectName(u"sliderTime"_s);
    slider_->setRange(0, sliderSteps);
    slider_->setPageStep(sliderSteps / 20);
    lblTime_ = new QLabel{this};
    lblTime_->setToolTip(tr("Elapsed / total machining time"));
    auto btnSlower = iconButton(u"list-minus"_s, tr("Slower"));
    btnSlower->setObjectName(u"tbSlower"_s);
    auto btnFaster = iconButton(u"list-add"_s, tr("Faster"));
    btnFaster->setObjectName(u"tbFaster"_s);
    lblSpeed_ = new QLabel{this};
    lblSpeed_->setAlignment(Qt::AlignCenter);
    lblSpeed_->setMinimumWidth(fontMetrics().horizontalAdvance(u"×1000 "_s));
    lblSpeed_->setToolTip(tr("Playback speed: ×1 is the real speed of the machine"));
    dsbxRapid_ = new QDoubleSpinBox{this};
    dsbxRapid_->setObjectName(u"dsbxRapid"_s);
    dsbxRapid_->setRange(1.0, 100000.0);
    dsbxRapid_->setDecimals(0);
    dsbxRapid_->setSingleStep(100.0);
    dsbxRapid_->setSuffix(tr(" mm/min"));
    dsbxRapid_->setToolTip(tr("Speed of rapid moves (G0): the program does not say it, the machine decides.\n"
                              "It only affects the time."));
    dsbxRapid_->setValue(settings.value(simRapidKey, 1000.0).toDouble());
    dsbxRapid_->setKeyboardTracking(false);

    auto playLayout = new QHBoxLayout;
    playLayout->addWidget(btnStart);
    playLayout->addWidget(btnPlay_);
    playLayout->addWidget(btnEnd);
    playLayout->addWidget(slider_, 1);
    playLayout->addWidget(lblTime_);
    playLayout->addSpacing(8);
    playLayout->addWidget(btnSlower);
    playLayout->addWidget(lblSpeed_);
    playLayout->addWidget(btnFaster);
    playLayout->addSpacing(8);
    playLayout->addWidget(new QLabel{tr("Rapids:"), this});
    playLayout->addWidget(dsbxRapid_);

    auto splitter = new QSplitter{Qt::Horizontal, this};
    splitter->setObjectName(u"splitter"_s);
    splitter->addWidget(listPane);
    splitter->addWidget(viewPane);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 3);
    splitter->setSizes({420, 880});
    splitter->restoreState(settings.value(simSplitterKey).toByteArray());

    auto layout = new QVBoxLayout{this};
    layout->setContentsMargins(6, 6, 6, 6);
    layout->addWidget(splitter, 1);
    layout->addLayout(playLayout);

    speedIndex_ = std::clamp(settings.value(simSpeedKey, 2).toInt(), 0, int(std::size(speeds)) - 1);
    settings.endGroup();
    setSpeedIndex(speedIndex_);

    refreshTimer_ = new QTimer{this};
    refreshTimer_->setSingleShot(true);
    refreshTimer_->setInterval(0);
    connect(refreshTimer_, &QTimer::timeout, this, &SimDialog::refresh);
    playTimer_ = new QTimer{this};
    playTimer_->setInterval(16);
    connect(playTimer_, &QTimer::timeout, this, [this] {
        const double step = clock_.restart() * 1e-3 * speeds[speedIndex_];
        setTime(time_ + step);
        if(time_ >= total_) setPlaying(false);
    });

    connect(btnStart, &QPushButton::clicked, this, [this] { setPlaying(false), setTime(0.0); });
    connect(btnEnd, &QPushButton::clicked, this, [this] { setPlaying(false), setTime(total_); });
    connect(btnPlay_, &QPushButton::clicked, this, [this] { setPlaying(!playTimer_->isActive()); });
    connect(btnSlower, &QPushButton::clicked, this, [this] { setSpeedIndex(speedIndex_ - 1); });
    connect(btnFaster, &QPushButton::clicked, this, [this] { setSpeedIndex(speedIndex_ + 1); });
    connect(slider_, &QSlider::valueChanged, this, [this](int value) { setTime(total_ * value / sliderSteps); });
    connect(dsbxRapid_, &QDoubleSpinBox::valueChanged, this, [this] { refreshTimer_->start(); });
    connect(chbxPaths_, &QCheckBox::toggled, this, &SimDialog::applyLook);
    connect(chbxByProgram_, &QCheckBox::toggled, this, &SimDialog::applyLook);
    connect(chbxNoCopper_, &QCheckBox::toggled, this, &SimDialog::applyLook);
    connect(btnStockColor_, &QPushButton::clicked, this, &SimDialog::pickStockColor);
    connect(cbxDetail_, &QComboBox::currentIndexChanged, this, [this] { refreshTimer_->start(); });

    connect(btnAll, &QPushButton::clicked, this, [this] {
        for(Program& program: programs_) program.checked = true;
        fillTree();
        rebuildTimeline(true);
    });
    connect(btnOnly, &QPushButton::clicked, this, [this] {
        const Program* current = programOf(tree_->currentItem());
        if(!current) return;
        const int32_t id = current->id;
        for(Program& program: programs_) program.checked = program.id == id;
        fillTree();
        rebuildTimeline(true);
    });
    connect(tree_, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem* item, int column) {
        Program* program = programOf(item);
        if(filling_ || column != ColName || !program) return;
        const bool checked = item->checkState(ColName) == Qt::Checked;
        if(program->checked == checked) return;
        program->checked = checked;
        // Щелчок по галке -- не «перейти к программе».
        checkClicked_ = true;
        QTimer::singleShot(0, this, [this] { checkClicked_ = false; });
        rebuildTimeline(time_ >= total_);
    });
    connect(tree_, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item) {
        const Program* program = programOf(item);
        if(checkClicked_ || !program || !program->checked) return;
        setPlaying(false);
        setTime(program->start);
    });
    tree->reordered = [this] {
        // Порядок строк -- порядок исполнения.
        std::vector<Program> ordered;
        ordered.reserve(programs_.size());
        for(int row{}; row < tree_->topLevelItemCount(); ++row)
            if(Program* program = programOf(tree_->topLevelItem(row))) ordered.push_back(std::move(*program));
        if(ordered.size() != programs_.size()) return;
        programs_ = std::move(ordered);
        rebuildTimeline(time_ >= total_);
    };

    if(viewer_) {
        connect(viewer_, &Viewer3d::lineSelected, this, [this](int index) {
            if(index < 0 || index >= tree_->topLevelItemCount()) return;
            tree_->setCurrentItem(tree_->topLevelItem(index));
        });
        connect(viewer_, &Viewer3d::simulationReady, this, [this](StockSim::Level level) {
            if(level != StockSim::None) return;
            lblNotice_->setText(tr("The video card gives neither OpenGL 3.3 nor OpenGL ES 3.0: "
                                   "the stock is not shown, only the toolpaths."));
            lblNotice_->show();
        });
    }
    // Габарит двигают на сцене, толщину -- в параметрах G-кода.
    connect(&App::project(), &Project::layoutFrameUpdate, refreshTimer_, qOverload<>(&QTimer::start));
    applyLook();
}

SimDialog::~SimDialog() {
    MySettings settings;
    settings.beginGroup(simSettingsGroup);
    settings.setValue(simGeometryKey, saveGeometry());
    if(auto splitter = findChild<QSplitter*>(u"splitter"_s)) settings.setValue(simSplitterKey, splitter->saveState());
    settings.setValue(simSpeedKey, speedIndex_);
    settings.setValue(simRapidKey, dsbxRapid_->value());
    settings.setValue(simPathsKey, chbxPaths_->isChecked());
    settings.setValue(simByProgramKey, chbxByProgram_->isChecked());
    settings.setValue(simDetailKey, cbxDetail_->currentIndex());
    settings.setValue(simNoCopperKey, chbxNoCopper_->isChecked());
    settings.setValue(simStockColorKey, stockColor_);
    settings.endGroup();
}

SimDialog::Program* SimDialog::programOf(const QTreeWidgetItem* item) {
    if(!item) return nullptr;
    const int32_t id = item->data(ColName, Qt::UserRole).toInt();
    const auto it = std::ranges::find(programs_, id, &Program::id);
    return it == programs_.end() ? nullptr : &*it;
}

void SimDialog::applyLook() {
    btnStockColor_->setIcon(swatch(stockColor_.rgb()));
    btnStockColor_->setEnabled(chbxNoCopper_->isChecked());
    if(!viewer_) {
        chbxNoCopper_->hide();
        btnStockColor_->hide();
        return;
    }
    viewer_->setPathsVisible(chbxPaths_->isChecked());
    StockSim::Look& look = viewer_->stockLook();
    look.byProgram = chbxByProgram_->isChecked();
    look.bare = chbxNoCopper_->isChecked();
    look.substrate = look.bare ? stockColor_ : StockSim::Look{}.substrate;
    viewer_->update();
}

void SimDialog::pickStockColor() {
    const QColor before = stockColor_;
    QColorDialog dialog{before, this};
    dialog.setWindowTitle(tr("Stock color"));
    // Цвет виден на самой заготовке, пока его выбирают.
    connect(&dialog, &QColorDialog::currentColorChanged, this, [this](const QColor& color) {
        stockColor_ = color;
        applyLook();
    });
    if(dialog.exec()) return;
    stockColor_ = before;
    applyLook();
}

SimDialog::Program SimDialog::build(File& file, const QPointF& zero, double thickness) const {
    Program program;
    program.id = file.id();
    program.name = file.name();
    program.side = file.side() == Bottom ? StockSim::Bottom : StockSim::Top;
    const bool hasTool = !file.params().tools.empty();
    const Tool tool = hasTool ? file.tool() : Tool{};
    const bool laser = hasTool && tool.type() == Tool::Laser;
    const bool threadMill = hasTool && tool.type() == Tool::ThreadMill;
    program.tool = hasTool ? tool.name() : QString{};
    program.radius = float(hasTool ? tool.profileRadius() : 0.0);
    if(hasTool) program.profile = tool.profile(256);
    program.starts = file.params().starts();
    program.laser = laser;

    const QTransform board = file.boardFromMachine() * QTransform::fromTranslate(-zero.x(), -zero.y());
    const bool bottom = program.side == StockSim::Bottom;
    auto place = [&](const QVector3D& p) {
        const QPointF xy = board.map(QPointF{p.x(), p.y()});
        return QVector3D{float(xy.x()), float(xy.y()), bottom ? float(-thickness) - p.z() : p.z()};
    };

    const double rapidFeed = dsbxRapid_->value();
    std::set<std::pair<qint64, qint64>> holes; // оси резьб, до микрона
    double lead{};
    double time{};
    for(const PathMove& move: parseProgram(file.lines2())) {
        const double travel = moveSeconds(move, rapidFeed) - move.dwell;
        quint8 flags{};
        float moveLead{};
        if(move.rapid) flags |= StockSim::Rapid;
        // Лазер жжёт только на рабочем ходу и только с мощностью: перелёты идут
        // той же подачей, но с S0.
        if(laser && !move.rapid && move.power != 0.f) flags |= StockSim::Burn;
        if(threadMill && move.isArc() && move.plane == 0 && move.from.z() != move.to.z()) {
            // Винтовой ход: шаг винта -- подъём за оборот. Правая резьба идёт
            // вверх против часовой; зеркало нижней стороны переворачивает и
            // обход, и подъём, так что рука остаётся той же.
            const double rise = move.to.z() - move.from.z();
            moveLead = float(std::abs(rise) * 2.0 * std::numbers::pi / std::abs(move.sweep));
            flags |= StockSim::Thread;
            if(rise * move.sweep < 0.0) flags |= StockSim::LeftHand;
            lead = moveLead;
            holes.emplace(qRound64(move.center.x() * 1e3), qRound64(move.center.y() * 1e3));
        }
        const int steps = move.isArc() ? arcSteps(move, chordTolerance) : 1;
        QVector3D prev = place(move.from);
        for(int i{1}; i <= steps; ++i) {
            const QVector3D next = place(i == steps ? move.to : arcPoint(move, double(i) / steps));
            program.chords.push_back(Chord{
                .from{prev},
                .to{next},
                .begin = time + travel * (i - 1) / steps,
                .end = time + travel * i / steps,
                .lead = moveLead,
                .flags = flags,
            });
            prev = next;
        }
        time += travel + move.dwell;
    }
    program.seconds = time;

    // Стык двух ходов: шапку на нём почти целиком накрывает сосед
    // (StockSim::jointCap). У хорд дуги от неё остаётся почти ноль, и ходы
    // перестают сотни раз перекрашивать одно и то же место. Полная шапка --
    // там, где соседа нет или он другого рода: у остановки (пауза), на границе
    // рабочего и холостого хода, у луча лазера, который рядом выключен.
    // Обрезается только конец, где ход не мельче, чем на другом своём конце.
    auto depth = [&](const QVector3D& p) { return laser ? 0.f : bottom ? p.z() + float(thickness) : -p.z(); };
    for(size_t i{1}; i < program.chords.size(); ++i) {
        Chord &a = program.chords[i - 1], &b = program.chords[i];
        if(a.to != b.from || a.flags != b.flags || b.begin > a.end + 1e-9) continue;
        const float cap = StockSim::jointCap(QVector2D{a.to - a.from}, QVector2D{b.to - b.from});
        if(depth(a.to) >= depth(a.from)) a.capTo = cap;
        if(depth(b.from) >= depth(b.to)) b.capFrom = cap;
    }

    if(!holes.empty() && lead > 0.0)
        program.tool += tr(", pitch %1 mm, %2 pcs.").arg(lead / program.starts, 0, 'g', 4).arg(holes.size());
    return program;
}

void SimDialog::refresh() {
    refreshTimer_->stop();
    const bool wasAtEnd = programs_.empty() || time_ >= total_;

    // Галки и порядок переживают пересчёт: файл узнаётся по id.
    std::map<int32_t, bool> checked;
    std::vector<int32_t> order;
    for(const Program& program: programs_) {
        checked[program.id] = program.checked;
        order.push_back(program.id);
    }

    const QPointF zero = App::zero().pos();
    thickness_ = std::max(App::project().boardThickness(), 0.01);

    std::vector<File*> files = App::project().files<File>();
    std::ranges::stable_sort(files, {}, [&order](const File* file) {
        return std::ranges::find(order, file->id()) - order.begin(); // новые -- в конец, по порядку проекта
    });

    programs_.clear();
    programs_.reserve(files.size());
    for(File* file: files) {
        Program program = build(*file, zero, thickness_);
        // Цвет программы -- по её id: при пересчёте и перестановке он тот же.
        program.color = QColor::fromHsv(int(quint32(program.id) * 47u % 360u), 190, 235).rgb();
        if(only_ > -1) program.checked = program.id == only_;
        else if(const auto it = checked.find(program.id); it != checked.end()) program.checked = it->second;
        programs_.push_back(std::move(program));
    }
    only_ = -1;

    if(viewer_) {
        // Заготовка: план -- маркер габаритов. Нет его -- то, что обработано, с полем.
        QRectF plan = App::layoutFramesPtr() ? App::layoutFrames().boundingRect().normalized() : QRectF{};
        plan.translate(-zero);
        if(plan.width() < 0.1 || plan.height() < 0.1) {
            QPolygonF cut;
            for(const Program& program: programs_)
                for(const Chord& chord: program.chords)
                    if(!(chord.flags & StockSim::Rapid)) cut << chord.from.toPointF() << chord.to.toPointF();
            plan = cut.isEmpty() ? QRectF{0.0, 0.0, 100.0, 100.0} : cut.boundingRect().adjusted(-5.0, -5.0, 5.0, 5.0);
        }
        StockSim* sim = viewer_->simulation();
        sim->setStock({.rect = plan, .thickness = thickness_, .copper = std::max(App::project().copperThickness(), 0.0)},
            detailSizes[cbxDetail_->currentIndex()]);
        std::vector<StockSim::Cutter> cutters;
        cutters.reserve(programs_.size());
        for(const Program& program: programs_) cutters.push_back({program.radius, program.profile});
        sim->setTools(std::move(cutters));
        viewer_->setExtraBounds({float(plan.left()), float(plan.top()), float(-thickness_)},
            {float(plan.right()), float(plan.bottom()), 0.f});
    }

    fillTree();
    rebuildTimeline(wasAtEnd);
}

void SimDialog::fillTree() {
    filling_ = true;
    const Program* current = programOf(tree_->currentItem());
    const int32_t currentId = current ? current->id : -1;
    tree_->clear();
    const QStringList sides = tr("Top|Bottom").split(u'|');
    for(const Program& program: programs_) {
        auto item = new QTreeWidgetItem{tree_};
        item->setFlags((item->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsDragEnabled) & ~Qt::ItemIsDropEnabled);
        item->setData(ColName, Qt::UserRole, program.id);
        item->setCheckState(ColName, program.checked ? Qt::Checked : Qt::Unchecked);
        item->setIcon(ColName, swatch(program.color));
        item->setText(ColName, program.name);
        item->setText(ColSide, sides.value(program.side));
        item->setText(ColTool, program.tool);
        item->setText(ColTime, clock(program.seconds));
        item->setTextAlignment(ColTime, Qt::AlignRight | Qt::AlignVCenter);
        if(program.id == currentId) tree_->setCurrentItem(item);
    }
    filling_ = false;
}

void SimDialog::rebuildTimeline(bool toEnd) {
    total_ = 0.0;
    for(Program& program: programs_) {
        program.start = total_;
        if(program.checked) total_ += program.seconds;
    }

    if(viewer_) {
        // Траектории: хорды отмеченных программ; метка хода -- строка списка.
        std::vector<PathMove> moves;
        size_t count{};
        for(const Program& program: programs_)
            if(program.checked) count += program.chords.size();
        moves.reserve(count);
        for(int row{}; const Program& program: programs_) {
            if(program.checked)
                for(const Chord& chord: program.chords)
                    moves.push_back(PathMove{.from{chord.from}, .to{chord.to}, .lineNo = row, .rapid = bool(chord.flags & StockSim::Rapid)});
            ++row;
        }
        viewer_->setMoves(std::move(moves));
    }

    cutReset_ = true;
    setTime(toEnd ? total_ : std::min(time_, total_));
}

void SimDialog::setTime(double seconds) {
    time_ = std::clamp(seconds, 0.0, total_);

    if(viewer_) {
        StockSim* sim = viewer_->simulation();
        // Назад карта не отматывается: режем заново с начала.
        if(cutReset_ || time_ < cutTime_) {
            sim->clear();
            cutProgram_ = cutChord_ = 0;
            cutReset_ = false;
        }
        cutTime_ = time_;

        std::vector<StockSim::Sweep> sweeps;
        std::optional<Viewer3d::ToolMarker> marker;
        const Program* at{};
        QVector3D tip;
        // whole -- ход срезан до конца; у части шапка на конце полная.
        auto cut = [&](const Program& program, size_t index, const Chord& chord, const QVector3D& to, bool whole) {
            const bool bottom = program.side == StockSim::Bottom;
            auto depth = [&](float z) { return bottom ? z + float(thickness_) : -z; };
            const float d0 = depth(chord.from.z()), d1 = depth(to.z());
            if(program.radius <= 0.f) return;
            if(program.laser) {
                if(!(chord.flags & StockSim::Burn)) return; // луч выключен
            } else if(d0 <= 0.f && d1 <= 0.f) {
                return; // над заготовкой
            }
            sweeps.push_back(StockSim::Sweep{
                .from{chord.from.x(), chord.from.y(), d0},
                .to{to.x(), to.y(), d1},
                .color = program.color,
                .lead = chord.lead,
                .cutter = quint16(index),
                .side = quint8(program.side),
                .flags = chord.flags,
                .starts = quint8(std::clamp(program.starts, 1, 255)),
                .capFrom = chord.capFrom,
                .capTo = whole ? chord.capTo : 1.f,
            });
        };

        for(; cutProgram_ < programs_.size(); ++cutProgram_, cutChord_ = 0) {
            const Program& program = programs_[cutProgram_];
            if(!program.checked) continue;
            const double local = time_ - program.start;
            bool here{};
            for(; cutChord_ < program.chords.size(); ++cutChord_) {
                const Chord& chord = program.chords[cutChord_];
                if(chord.end <= local) {
                    cut(program, cutProgram_, chord, chord.to, true);
                    continue;
                }
                // Ход, на котором стоит время: срезана его часть. Дорезается он
                // позже целиком -- повторный рез карте не вредит.
                tip = chord.from;
                if(chord.begin < local) {
                    tip = chord.from + (chord.to - chord.from) * float((local - chord.begin) / (chord.end - chord.begin));
                    cut(program, cutProgram_, chord, tip, false);
                }
                here = true;
                break;
            }
            if(!here && local < program.seconds && !program.chords.empty()) { // пауза в конце программы
                tip = program.chords.back().to;
                here = true;
            }
            if(here) {
                at = &program;
                break;
            }
        }

        if(!sweeps.empty()) sim->cut(sweeps);
        if(at && time_ < total_)
            marker = Viewer3d::ToolMarker{.tip = tip, .radius = at->radius, .profile = at->profile, .fromBelow = at->side == StockSim::Bottom};
        viewer_->setToolMarker(std::move(marker));
        viewer_->update();
    }

    updateTimeLabels();
}

void SimDialog::updateTimeLabels() {
    lblTime_->setText(clock(time_) + u" / "_s + clock(total_));
    const QSignalBlocker blocker{slider_};
    slider_->setValue(total_ > 0.0 ? int(std::lround(time_ / total_ * sliderSteps)) : 0);
}

void SimDialog::setPlaying(bool playing) {
    if(playing && total_ <= 0.0) playing = false;
    if(playing == playTimer_->isActive()) return;
    if(playing) {
        if(time_ >= total_) setTime(0.0); // с конца -- сначала
        clock_.start();
        playTimer_->start();
    } else {
        playTimer_->stop();
    }
    btnPlay_->setIcon(QIcon::fromTheme(playing ? u"media-playback-pause"_s : u"media-playback-start"_s));
}

void SimDialog::setSpeedIndex(int index) {
    speedIndex_ = std::clamp(index, 0, int(std::size(speeds)) - 1);
    lblSpeed_->setText(u'×' + QLocale{}.toString(speeds[speedIndex_]));
}

} // namespace GCode

#include "moc_gc_simdialog.cpp"
