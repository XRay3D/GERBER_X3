/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "gc_form.h"
#include "gc_options.h"
#include "gc_steps_js.h"

#include "abstract_file.h"
#include "app.h"
#include "doublespinbox.h"
#include "ft_model.h"
#include "geo/boolean.h"
#include "gi_datasolid.h"
#include "gi_error.h"
#include "gi_group.h"
#include "graphicsview.h"
#include "project.h"
#include "scripteditor.h"
#include "settings.h"

#include <QAbstractTableModel>
#include <QHeaderView>
#include <QIcon>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QTableView>
#include <QtWidgets>
#include <span>
#include <vector>

// #include <condition_variable>
// #include <mutex>
// #include <ranges>
// #include <sstream>

// static const int id1 = qRegisterMetaType<GCode::Params>("GCode::Params");
// static const int id2 = qRegisterMetaType<GCode::Params&>("GCode::Params&");
static const int id3 = qRegisterMetaType<GCode::File*>("GCode::File*");

namespace GCode {

inline QIcon errorIcon(const QPainterPath& path) {

    const QRectF rect = path.boundingRect();

    double scale = static_cast<double>(IconSize) / std::max(rect.width(), rect.height());

    double ky = rect.bottom() * scale;
    double kx = rect.left() * scale;
    if(rect.width() > rect.height())
        ky += (static_cast<double>(IconSize) - rect.height() * scale) / 2;
    else
        kx -= (static_cast<double>(IconSize) - rect.width() * scale) / 2;

    QPixmap pixmap{IconSize, IconSize};
    pixmap.fill(Qt::transparent);
    QPainter painter;
    painter.begin(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(App::settings().theme() == DarkTheme ? Qt::white : Qt::black);
    // painter.translate(tr);
    painter.translate(-kx, ky);
    painter.scale(scale, -scale);
    painter.drawPath(path);
    return pixmap;
}

class ErrorModel : public QAbstractTableModel {
    std::vector<Gi::Error*> items;

public:
    ErrorModel(std::vector<Gi::Error*>&& items, QObject* parent = nullptr)
        : QAbstractTableModel{parent}
        , items(std::move(items)) {
    }
    virtual ~ErrorModel() { qDeleteAll(items); }

    // QAbstractItemModel interface
public:
    int rowCount(const QModelIndex&) const override { return static_cast<int>(items.size()); }
    int columnCount(const QModelIndex&) const override { return 2; }
    QVariant data(const QModelIndex& index, int role) const override {
        switch(role) {
        case Qt::DisplayRole:
            if(index.column() == 0) {
                auto pos{items[index.row()]->boundingRect().center()};
                return u"X = %1\nY = %2"_s.arg(pos.x()).arg(pos.y());
            }
            return items[index.row()]->area();
        case Qt::UserRole: return QVariant::fromValue(items[index.row()]);
        case Qt::DecorationRole:
            if(index.column() == 0)
                return errorIcon(items[index.row()]->shape());
            return {};
        case Qt::TextAlignmentRole:
            if(index.column() == 0)
                return Qt::AlignVCenter;
            return Qt::AlignCenter;
        default: break;
        }
        return {};
    }

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override {
        if(orientation == Qt::Horizontal && role == Qt::DisplayRole) {
            if(section == 0)
                return QObject::tr("Position");
            else
                return QObject::tr("Area mm²");
        }
        return QAbstractTableModel::headerData(section, orientation, role);
    }

    void updateScene() {
        QRectF rect;
        for(auto item: items)
            if(item->isSelected())
                rect = rect.united(item->boundingRect());
        App::grView().fitInView(rect);
        // App::grView().zoomOut();
    }
};

class TableView : public QTableView {
    // Q_OBJECT
public:
    TableView(QWidget* parent)
        : QTableView{parent} {
        horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        setSelectionBehavior(QAbstractItemView::SelectRows);
        setSelectionMode(QAbstractItemView::ExtendedSelection);
        setIconSize({IconSize, IconSize});
    }
    virtual ~TableView() { }

    // QAbstractItemView interface
protected slots:
    void selectionChanged(const QItemSelection& selected, const QItemSelection& deselected) override {
        QTableView::selectionChanged(selected, deselected);
        for(auto& var: selected.indexes())
            var.data(Qt::UserRole).value<Gi::Error*>()->setSelected(true);
        for(auto& var: deselected.indexes())
            var.data(Qt::UserRole).value<Gi::Error*>()->setSelected(false);
        static_cast<ErrorModel*>(model())->updateScene();
    }

    // QWidget interface
protected:
    void showEvent(QShowEvent* event) override {
        QTableView::showEvent(event);
        resizeRowsToContents();
    }
};

Form::Form(Plugin* plugin, Creator* tpc)
    : /*QWidget{this}
    ,*/
    plugin{plugin} {

    auto vLayout = new QVBoxLayout{this};
    vLayout->addWidget(ctrWidget = new QWidget{this});
    vLayout->addWidget(errWidget = new QWidget{this});
    vLayout->setContentsMargins(0, 0, 0, 0);

    { // Creator
        content = new QWidget{ctrWidget};

        dsbxDepth = new DepthForm{plugin->gcName(), ctrWidget};
        dsbxDepth->setObjectName(u"dsbxDepth"_s);

        leName = new QLineEdit{ctrWidget};
        leName->setObjectName(u"leName"_s);
        connect(leName, &QLineEdit::textChanged, this, [this](const QString& name) { fileName_ = name; });

        pbClose = new QPushButton{tr("Close"), ctrWidget};
        pbClose->setIcon(QIcon::fromTheme(u"window-close"_s));
        pbClose->setObjectName(u"pbClose"_s);

        pbCreate = new QPushButton{tr("Create"), ctrWidget};
        pbCreate->setIcon(QIcon::fromTheme(u"document-export"_s));
        pbCreate->setObjectName(u"pbCreate"_s);
        // На время счёта эта же кнопка становится «Cancel»: место одно, а
        // состояния взаимоисключающие -- пока считаем, запускать нечего.
        connect(pbCreate, &QPushButton::clicked, this, [this] {
            computing_ ? cancel() : create();
        });

        // Прогресс лежит ПОВЕРХ кнопки «Close»: он её ребёнок, и растянут по
        // ней своей компоновкой -- кнопка ездит вместе с доком, а полоса за
        // ней сама. В сетку формы полоса не входит вовсе, так что зазоры между
        // кнопками остаются те же, что были. На время счёта она закрывает
        // кнопку собой -- заодно и от нажатия.
        progressBar = new QProgressBar{pbClose};
        progressBar->setObjectName(u"progressBar"_s);
        progressBar->setTextVisible(true);
        progressBar->setVisible({});

        auto closeLayout = new QHBoxLayout{pbClose};
        closeLayout->setContentsMargins({});
        closeLayout->addWidget(progressBar);

        auto line = [this] {
            auto line = new QFrame{ctrWidget};
            line->setFrameShadow(QFrame::Plain);
            line->setFrameShape(QFrame::HLine);
            return line;
        };

        grid = new QGridLayout{ctrWidget};
        grid->setContentsMargins(6, 6, 6, 6);
        grid->setSpacing(6);

        createFinishing();
        auto body = new QVBoxLayout;
        body->addWidget(content, 1);
        body->addWidget(grbxFinish);
        createHook();
        body->addWidget(hookBox);

        int row{};
        constexpr int rowSpan{1}, columnSpan{2};
        // clang-format off
        grid->addWidget(dsbxDepth,                       row, 0, rowSpan, columnSpan); // row 0
        grid->addWidget(line(),                        ++row, 0, rowSpan, columnSpan); // row 1
        grid->addLayout(body,                          ++row, 0, rowSpan, columnSpan); // row 2
        grid->addWidget(line(),                        ++row, 0, rowSpan, columnSpan); // row 3
        grid->addWidget(new QLabel{tr("Name:"), this}, ++row, 0);                      // row 4
        grid->addWidget(leName,                          row, 1);                      // row 4
        grid->addWidget(pbCreate,                      ++row, 0, rowSpan, columnSpan); // row 5
        grid->addWidget(pbClose,                       ++row, 0, rowSpan, columnSpan); // row 6
        grid->addWidget(new QWidget{this},             ++row, 0, rowSpan, columnSpan); // row 7
        // clang-format on
        grid->setRowStretch(row, 1);
    }
    { // On Error
        auto grid = new QVBoxLayout{errWidget};
        grid->addWidget(errTable = new TableView{errWidget});
        grid->addWidget(errBtnBox = new QDialogButtonBox{errWidget});

        errBtnBox->setObjectName(u"errBtnBox"_s);
        errBtnBox->setOrientation(Qt::Horizontal);
        errBtnBox->setStandardButtons(QDialogButtonBox::Cancel | QDialogButtonBox::Ok);

        errBtnBox->button(QDialogButtonBox::Ok)->setText(tr("Continue"));
        errBtnBox->button(QDialogButtonBox::Cancel)->setText(tr("Break"));

        connect(errBtnBox->button(QDialogButtonBox::Ok),
            &QAbstractButton::clicked, this, &Form::errContinue);
        connect(errBtnBox->button(QDialogButtonBox::Cancel),
            &QAbstractButton::clicked, this, &Form::errBreak);
        errWidget->setVisible({});
    }

    // Рамкой выделяют по одному элементу: поле глубины ждёт конца.
    depthTimer_.setSingleShot(true);
    depthTimer_.setInterval(50);
    connect(&depthTimer_, &QTimer::timeout, this, [this] {
        if(isVisible()) updateAutoDepth();
    });
    connect(dsbxDepth, &DepthForm::autoRequested, this, &Form::updateAutoDepth);

    // Связка «нажали Create -> считаем» от Creator'а не зависит и живёт
    // ровно столько, сколько форма. В setCreator ей не место: drill меняет
    // Creator на ходу, и связка удваивалась бы с каждой сменой -- а с ней и
    // сам расчёт.
    connect(this, &Form::createToolpath, this, &Form::startCompute);

    // Форма -- поле плагина и живёт дольше окна: ~Form срабатывает уже после
    // main, а сцена, проект и настройки, к которым обращается расчёт, к тому
    // времени удалены. Поэтому при выходе поток останавливают и дожидаются
    // здесь, пока всё на месте.
    connect(qApp, &QCoreApplication::aboutToQuit, this, &Form::stopWorker);

    setCreator(tpc);
}

Form::~Form() {
    // Поток может спать в isContinueCalc, ожидая ответа по найденным ошибкам:
    // его ожидание смотрит и на стоп-токен, так что request_stop в
    // stopWorker будит его без ответа.
    stopWorker();
    delete creator_;
    qDebug(__FUNCTION__);
}

// Группа без галки -- одна подпись, без рамки. Ни setFlat, ни снятый
// SC_GroupBoxFrame во всех стилях её не убирают.
class FoldingGroupBox final : public QGroupBox {
public:
    using QGroupBox::QGroupBox;

protected:
    void paintEvent(QPaintEvent* event) override {
        if(isChecked()) return QGroupBox::paintEvent(event);
        QStyleOptionGroupBox group;
        initStyleOption(&group);
        QStylePainter painter{this};
        QStyleOptionButton box;
        box.QStyleOption::operator=(group);
        box.rect = style()->subControlRect(QStyle::CC_GroupBox, &group, QStyle::SC_GroupBoxCheckBox, this);
        painter.drawPrimitive(QStyle::PE_IndicatorCheckBox, box);
        painter.drawItemText(style()->subControlRect(QStyle::CC_GroupBox, &group, QStyle::SC_GroupBoxLabel, this),
            Qt::TextShowMnemonic | Qt::AlignCenter, palette(), isEnabled(), title(), foregroundRole());
    }
};

void Form::createFinishing() {
    grbxFinish = new FoldingGroupBox{tr("Finishing pass"), ctrWidget};
    grbxFinish->setObjectName(u"grbxFinish"_s);
    grbxFinish->setCheckable(true);
    grbxFinish->setChecked(false);
    grbxFinish->setToolTip(tr("Roughing leaves an allowance at the walls, and one more pass takes it off."));
    grbxFinish->hide();

    auto fields = new QWidget{grbxFinish};

    dsbxAllowance = new DoubleSpinBox{fields};
    dsbxAllowance->setObjectName(u"dsbxAllowance"_s);
    dsbxAllowance->setDecimals(3);
    dsbxAllowance->setSingleStep(0.01);
    dsbxAllowance->setMinimum(0.001);
    dsbxAllowance->setSuffix(tr(" mm"));
    dsbxAllowance->setToolTip(tr("Stock left by the roughing pass for the finishing pass."));

    cbxFinishMode = new QComboBox{fields};
    cbxFinishMode->setObjectName(u"cbxFinishMode"_s);
    // Порядок -- как в Params::FinishPass.
    cbxFinishMode->addItems({tr("Full cutting edge"), tr("By depth steps")});
    cbxFinishMode->setToolTip(tr("Full cutting edge: one lap per cutting edge length (the \"Length\" of the tool).\nBy depth steps: a lap per roughing step."));

    auto form = new QFormLayout{fields};
    form->setContentsMargins({});
    form->addRow(tr("Allowance:"), dsbxAllowance);
    form->addRow(tr("Pass:"), cbxFinishMode);

    auto layout = new QVBoxLayout{grbxFinish};
    layout->setContentsMargins(6, 6, 6, 6);
    layout->addWidget(fields);

    // Без галки от группы остаётся одна строка.
    auto fold = [this, layout, fields](bool on) {
        fields->setVisible(on);
        const int margin = on ? 6 : 0;
        layout->setContentsMargins(margin, margin, margin, margin);
        QStyleOptionGroupBox option;
        option.initFrom(grbxFinish);
        option.text = grbxFinish->title();
        option.subControls = QStyle::SC_GroupBoxCheckBox | QStyle::SC_GroupBoxLabel;
        option.rect.setSize(grbxFinish->sizeHint());
        auto bottom = [&](QStyle::SubControl part) {
            return grbxFinish->style()->subControlRect(QStyle::CC_GroupBox, &option, part, grbxFinish).bottom() + 1;
        };
        grbxFinish->setMaximumHeight(on ? QWIDGETSIZE_MAX : std::max(bottom(QStyle::SC_GroupBoxCheckBox), bottom(QStyle::SC_GroupBoxLabel)));
    };
    fold(false);
    connect(grbxFinish, &QGroupBox::toggled, this, fold);
    connect(dsbxDepth, &DepthForm::valueChanged, this, &Form::onDepthChanged);
}

void Form::readFinishing(MySettings& settings) {
    const double allowance = settings.value(dsbxAllowance->objectName()).toDouble();
    if(allowance > 0.0) dsbxAllowance->setValue(allowance);
    // Прежде чистовой включался самим припуском, и ноль был отказом от него.
    grbxFinish->setChecked(settings.value(grbxFinish->objectName(), allowance > 0.0).toBool());
    settings.getValue(cbxFinishMode, Params::FullFlute);
}

void Form::writeFinishing(MySettings& settings) const {
    settings.setValue(dsbxAllowance);
    settings.setValue(grbxFinish->objectName(), grbxFinish->isChecked());
    settings.setValue(cbxFinishMode);
}

void Form::updateFinishing() {
    const double diameter = finishDiameter();
    grbxFinish->setEnabled(diameter > 0.0);
    // «Авто», а глубины ещё нет: у гравёра от неё зависит и диаметр.
    finishStale_ = dsbxDepth->isAuto() && dsbxDepth->value() <= 0.0;
    if(diameter <= 0.0 || finishStale_) return;

    // Больше четверти диаметра за один проход не снять -- это уже не зачистка,
    // а второй черновой.
    dsbxAllowance->setMaximum(std::max(diameter * 0.25, dsbxAllowance->minimum()));

    // Новой фрезе -- не больше двадцатой доли диаметра; то, что задано для этой
    // же, не трогаем.
    const double previous = std::exchange(finishDiameter_, diameter);
    if(qFuzzyCompare(previous, diameter)) return;
    const double sane = diameter * 0.05;
    const bool unset = dsbxAllowance->value() <= dsbxAllowance->minimum();
    if(unset || (previous > 0.0 && dsbxAllowance->value() > sane)) dsbxAllowance->setValue(sane);
}

// Глубина «Авто» скачет вслед за выделением и по очереди прогонов: заданный
// припуск она не трогает, лишнее срежет setFinishing.
void Form::onDepthChanged() {
    if(!dsbxDepth->isAuto() || finishStale_) return updateFinishing();
    const double diameter = finishDiameter();
    grbxFinish->setEnabled(diameter > 0.0);
    dsbxAllowance->setMaximum(std::max(diameter * 0.25, dsbxAllowance->maximum()));
}

bool Form::finishing() const { return !grbxFinish->isHidden() && grbxFinish->isChecked() && finishDiameter() > 0.0; }

void Form::setFinishing(Params& params) const {
    if(!finishing()) return;
    params.params[Params::Allowance] = std::min(dsbxAllowance->value(), std::max(finishDiameter() * 0.25, dsbxAllowance->minimum()));
    params.params[Params::FinishMode] = cbxFinishMode->currentIndex();
}

namespace {

QString hookSettings(const QString& file) { return u"GCode/Hooks/"_s + file; }

} // namespace

QString Form::hookFile() const { return plugin->gcName().toLower() + u".js"_s; }

void Form::createHook() {
    hookBox = new QWidget{ctrWidget};
    hookBox->setObjectName(u"hookBox"_s);
    hookBox->hide();

    lblHook = new QLabel{hookBox};
    lblHook->setObjectName(u"lblHook"_s);
    lblHook->setWordWrap(true);
    lblHook->setTextInteractionFlags(Qt::TextSelectableByMouse);

    auto pbFolder = new QToolButton{hookBox};
    pbFolder->setObjectName(u"pbHookFolder"_s);
    pbFolder->setIcon(QIcon::fromTheme(u"folder"_s));
    pbFolder->setToolTip(tr("Open the folder of hook scripts"));
    connect(pbFolder, &QToolButton::clicked, this, [] { QDesktopServices::openUrl(QUrl::fromLocalFile(hooksDir())); });

    auto pbEdit = new QToolButton{hookBox};
    pbEdit->setObjectName(u"pbHookEdit"_s);
    pbEdit->setIcon(QIcon::fromTheme(u"document-edit"_s));
    pbEdit->setToolTip(tr("Edit the hook script"));
    connect(pbEdit, &QToolButton::clicked, this, [this] { ScriptEditor::open(hooksDir() + u'/' + hookFile()); });

    hookOptions = new OptionsView{hookBox};
    hookOptions->setObjectName(u"hookOptions"_s);

    auto top = new QHBoxLayout;
    top->addWidget(lblHook, 1);
    top->addWidget(pbEdit);
    top->addWidget(pbFolder);
    auto layout = new QVBoxLayout{hookBox};
    layout->setContentsMargins({});
    layout->addLayout(top);
    layout->addWidget(hookOptions);

    // Файл появился, пропал или его поправили -- строка и параметры идут следом.
    QDir{}.mkpath(hooksDir());
    hookWatcher_ = new QFileSystemWatcher{this};
    hookWatcher_->addPath(hooksDir());
    auto later = [this] { QTimer::singleShot(150, this, &Form::refreshHook); }; // запись файла редко атомарна
    connect(hookWatcher_, &QFileSystemWatcher::directoryChanged, this, later);
    connect(hookWatcher_, &QFileSystemWatcher::fileChanged, this, later);
    // Настройки и слежение -- пока программа жива: ~Form срабатывает после main.
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
        if(!Cli::active()) saveHookValues();
        delete std::exchange(hookWatcher_, nullptr);
    });
}

void Form::saveHookValues() const {
    if(hookShown_.isEmpty()) return;
    QSettings settings;
    settings.beginGroup(hookSettings(hookShown_));
    settings.remove(QString{});
    const QVariantMap values = hookOptions->values();
    for(const Option& option: hookOptions->options())
        if(const QVariant value = values.value(option.name); value != option.byDefault) settings.setValue(option.name, value);
}

void Form::refreshHook() {
    const QString file = hookFile();
    const QString path = hooksDir() + u'/' + file;
    if(!Cli::active()) saveHookValues();
    hookShown_.clear();
    const bool present = QFile::exists(path);
    hookBox->setVisible(present);
    if(!present) return;
    if(hookWatcher_ && !hookWatcher_->files().contains(path)) hookWatcher_->addPath(path);

    const ScriptInfo info = ScriptInfo::read(path);
    lblHook->setText(info.ok() ? tr("Hook script: %1").arg(file) : info.error);
    lblHook->setToolTip(info.ok() ? tr("Functions: %1").arg(info.functions.join(u", "_s)) : QString{});
    QPalette palette;
    if(!info.ok()) palette.setColor(QPalette::WindowText, Qt::red);
    lblHook->setPalette(palette);

    // Значения прошлых запусков сценарий команды не читает: у него умолчания.
    QVariantMap stored;
    if(!Cli::active()) {
        QSettings settings;
        settings.beginGroup(hookSettings(file));
        for(const QString& key: settings.childKeys()) stored[key] = settings.value(key);
    }
    hookOptions->setOptions(info.options, optionValues(info.options, stored));
    hookOptions->setVisible(!info.options.empty());
    hookShown_ = file;
}

// Вставка уходит в параметры УП: по ним её найдёт расчёт, а правка УП вернёт
// значения в дерево.
void Form::applyHook(Params& params) {
    std::erase_if(params.params, [](const auto& item) { return item.first.startsWith(ScriptTaps::Key); });
    const QString file = hookFile();
    if(hooksOff_ || !QFile::exists(hooksDir() + u'/' + file)) return;
    if(hookShown_ != file) refreshHook();
    params.params[ScriptTaps::Key] = file;
    storeOptions(params, ScriptTaps::Key, hookOptions->values());
}

int64_t Form::depthOf(const Gi::Item* gi) {
    return std::isnan(gi->depth()) ? 0 : std::max<int64_t>(std::llround(gi->depth() * 1000.0), 0);
}

void Form::updateAutoDepth() {
    if(!dsbxDepth->isAuto() || collecting_) return;
    std::set<int64_t> depths;
    r::for_each(App::grView().selectedItems<Gi::Item>(), [&depths](const Gi::Item* gi) { depths.insert(depthOf(gi)); });
    depths.erase(0);
    if(depths.empty())
        return dsbxDepth->setAutoDepth(std::numeric_limits<double>::quiet_NaN(), tr("No objects with a depth are selected"));
    QStringList list;
    for(int64_t depth: depths) list << QString::number(depth * 0.001);
    dsbxDepth->setAutoDepth(*depths.rbegin() * 0.001,
        depths.size() == 1 ? QString{} : tr("Depths of the selected objects, mm: %1.\nA toolpath is made for each.").arg(list.join(u", "_s)));
}

void Form::create() {
    jobs_.clear();
    notes_.clear();
    runDepth_.clear();
    if(!dsbxDepth->isAuto() || ownDepths()) return computePaths();

    std::set<int64_t> depths;
    int flat{};
    for(const auto* gi: selectedItems())
        if(const int64_t depth = depthOf(gi); depth) depths.insert(depth);
        else ++flat;
    if(depths.empty()) {
        const QString message = tr("No objects with a depth are selected: select them or set the depth yourself.");
        return Cli::active() ? Cli::fail(message) : void(QMessageBox::warning(this, tr("Warning"), message));
    }
    if(flat) notes_ << tr("Skipped objects lying on the surface or without a depth: %1.").arg(flat);

    // Плагин заполняет параметры так же, как при обычном запуске, -- по полю
    // «Глубина» и элементам этой глубины. Считать начнём, когда собраны все.
    collecting_ = true;
    for(int64_t depth: depths) {
        onlyDepth_ = depth;
        dsbxDepth->setAutoDepth(depth * 0.001);
        const size_t before = jobs_.size();
        computePaths();
        if(jobs_.size() == before) { // отказ: инструмент, имя -- сообщение уже было
            jobs_.clear();
            break;
        }
        jobs_.back().depth = QString::number(depth * 0.001);
    }
    collecting_ = false;
    onlyDepth_ = 0;
    updateAutoDepth();
    if(jobs_.empty()) return;

    if(jobs_.size() == 1) jobs_.front().depth.clear();
    // Файлы разных глубин отличаются только ею: без неё в имени при сохранении
    // они легли бы друг на друга.
    for(Job& job: jobs_)
        job.params.params[Params::DepthAuto] = job.depth.isEmpty() ? QString{} : u'_' + job.depth + u"mm"_s;
    fileMade_ = false;
    nextJob();
}

void Form::nextJob() {
    if(jobs_.empty()) return;
    Job job = std::move(jobs_.front());
    jobs_.erase(jobs_.begin());
    fileCount = job.files;
    runDepth_ = std::move(job.depth);
    launch(std::move(job.params));
}

void Form::warn(const QStringList& notes) {
    notes_ << notes;
    showNotes();
}

void Form::showNotes() {
    if(notes_.isEmpty()) return;
    const QString text = std::exchange(notes_, {}).join(u'\n');
    if(Cli::active())
        Cli::print(u"note: "_s + text);
    else
        QMessageBox::information(this, tr("Warning"), text);
}

// Запуск расчёта: своё состояние потоку отдают ЦЕЛИКОМ (Params переезжают в
// лямбду), так что делить с ним после старта нечего.
void Form::startCompute(Params* newGcp) {
    if(creator_ == nullptr) return;
    applyHook(*newGcp);
    if(collecting_) return void(jobs_.emplace_back(std::move(*newGcp), fileCount, QString{}));
    fileMade_ = false;
    launch(std::move(*newGcp));
}

void Form::launch(Params&& params) {
    // Прошлый прогон мог ещё доживать свои мгновения после отмены. Ждать его
    // здесь -- единственное место, где GUI замирает, и ровно на то время,
    // которое отменённому счёту нужно, чтобы упереться в ближайшую точку.
    stopWorker();

    startProgress();

    const quint64 run = ++runId_;
    worker = std::jthread{[this, run, gcp = std::move(params)](std::stop_token token) mutable {
        creator_->createGc(std::move(gcp), std::move(token), run);
    }};
}

// Попросить остановиться и дождаться. Ровно это делает и деструктор jthread,
// но здесь оно нужно по имени -- перед перезапуском и перед сменой Creator'а.
void Form::stopWorker() { worker = {}; }

void Form::setCreator(Creator* newCreator) {
    // qDebug() << __FUNCTION__ << creator_ << newCreator;
    stopWorker();
    Progress::reset();
    if(creator_ != newCreator && newCreator) {
        delete creator_;
        creator_ = newCreator;
        // Creator остаётся в GUI-потоке: принадлежность нужна тому, кто
        // сигналы ПОЛУЧАЕТ, а ему их никто не шлёт. Свои же он посылает из
        // рабочего потока, и Qt доставит их сюда очередью -- как раз потому,
        // что живёт эта форма здесь.
        connect(creator_, &Creator::errorOccurred, this, &Form::errorHandler);
        connect(creator_, &Creator::fileReady, this, [this](File* file, quint64 run, bool last) {
            if(run != runId_) { // отменённый или прошлый прогон -- не наш
                delete file;
                return;
            }
            if(last) fileCount = 1; // оборвался раньше: остальных файлов не будет
            fileHandler(file);
        });
    } else if(creator_ && !newCreator) {
        creator_ = nullptr;
    }
}

void Form::fileHandler(File* file) {
    qDebug() << __FUNCTION__ << file;

    // Файлы отменённых прогонов сюда не доходят: их отсеивает связка с
    // Creator::fileReady по номеру прогона (см. setCreator).
    const bool done = --fileCount == 0;
    const QString error = !file && creator_ ? creator_->error() : QString{};
    // «Отмена» сюда не доходит, а «Стоп» отладчика -- да: сообщать не о чем.
    const bool stopped = !file && creator_ && creator_->isCancelled();
    if(!error.isEmpty() || stopped) jobs_.clear(); // повторилась бы на каждой глубине
    const bool last = done && jobs_.empty();
    if(last) stopProgress();
    // Следующая глубина -- когда с этим файлом закончим; отмена её снимет.
    if(done && !last)
        QMetaObject::invokeMethod(this, [this, run = runId_] { if(run == runId_) nextJob(); }, Qt::QueuedConnection);

    if(file == nullptr) {
        // Последнему инструменту могло не остаться работы, но программу прогон
        // всё же дал: её прежние УП посчитаны по старому контуру. Если же не
        // вышло ничего -- прежняя программа остаётся. Уборка -- до сообщения:
        // под ним крутится цикл событий.
        if(last && fileMade_) finishRun();
        if(stopped) return notes_.clear();
        const QString message = error.isEmpty() ? emptyMessage() : error;
        if(error.isEmpty() && !runDepth_.isEmpty()) { // одна глубина из многих: скажем в конце
            notes_ << tr("Depth %1 mm: %2").arg(runDepth_, message);
            if(last) showNotes();
            return;
        }
        if(last && error.isEmpty()) showNotes();
        if(Cli::active()) // одной из фрез могло не остаться работы -- решит runCommand
            error.isEmpty() ? void(emptyRun_ = message) : Cli::fail(message);
        else if(App::isDebug())
            qDebug() << __FUNCTION__ << message;
        else
            QMessageBox::information(this, tr("Warning"), message);
        return;
    }

    fileMade_ = true;
    file->setProgramName(fileName_);
    file->setVisibility(visibility_);
    file->setFileName(fileName_ + file->params().depthTag() + u"_"_s + file->name());
    // Сторону задаёт файл: её вычислило голосование по выделенным элементам в
    // getNewGcpWithGi и применил конструктор File, а при замене на месте её
    // перенесёт initFrom со старого файла. Форма сторону только отражает.
    boardSide = file->side();

    // Пока шёл счёт, прежнюю УП могли удалить из дерева -- место пусто.
    std::erase_if(replacedIds_, [](int32_t id) { return !App::project().file(id); });
    if(!replacedIds_.empty()) {
        App::project().replaceFile(replacedIds_.front(), file);
        replacedIds_.erase(replacedIds_.begin());
    } else
        App::project().addFile(file);

    // Текст УП строится здесь, в GUI-потоке: Creator создаёт файл в рабочем,
    // а генерации нужны QJSEngine поста и буфер обмена. И после всего: в текст
    // идут имя, программа и сторона, а сторону при замене даёт прежний файл.
    if(file->canGenerate())
        file->regenerate();

    if(!last) return;
    finishRun();
    showNotes();
}

QString Form::emptyMessage() const { return tr("The tool doesn`t fit in the Working items!"); }

void Form::finishRun() {
    // Прежних файлов под этим именем могло быть больше, чем новых -- скажем, у
    // PocketOffset убрали инструмент. Лишние убираем вместе с их строками в
    // дереве: файл живёт ровно столько, сколько его узел.
    for(int32_t id: std::exchange(replacedIds_, {}))
        if(auto* stale = App::project().file(id); stale)
            App::fileModel().removeNode(stale->node());

    // Многофайловая УП уезжает в подпапку своего имени, одиночная остаётся
    // рядом со всеми. Порядок важен: лишние узлы уже убраны, так что счёт
    // здесь -- окончательный.
    const std::vector<int32_t> ids = programIds(fileName_);
    std::vector<FileTree::Node*> nodes;
    for(int32_t id: ids)
        if(auto* f = App::project().file(id); f) nodes.push_back(f->node());
    App::fileModel().groupProgram(fileName_, nodes);

    // Форма остаётся в режиме правки: повторный расчёт под тем же именем снова
    // перезапишет ту же УП, не задавая вопросов. Открытая на правку могла
    // оказаться среди лишних -- дальше правим оставшуюся.
    if(fileId < 0)
        setEditMode(false);
    else if(!App::project().file(fileId) && !ids.empty())
        fileId = ids.front();
}

void Form::editFile(File* file) {
    setEditMode(true);
    fileId = file->id();
    gcp = file->params();
    // Сторону задаёт файл, форма её только отражает.
    boardSide = file->side();

    if(auto it = gcp.params.find(Params::Depth); it != gcp.params.end()) {
        // «Авто» -- пока с глубиной этого файла, а выделение вернёт restoreContext.
        const bool byItems = gcp.params.contains(Params::DepthAuto) && dsbxDepth->isAutoAvailable();
        if(byItems) dsbxDepth->setSource(DepthForm::Auto);
        byItems ? dsbxDepth->setAutoDepth(it->second.toDouble()) : dsbxDepth->setValue(it->second.toDouble());
    }

    // После глубины: смена фрезы и глубины подбирает припуск заново. У УП из
    // прежних версий чистовой узнаётся по припуску, и шёл он шагами.
    grbxFinish->setChecked(gcp.finishing() || gcp.allowance() > 0.0);
    if(grbxFinish->isChecked()) {
        updateFinishing();
        dsbxAllowance->setValue(gcp.allowance());
        cbxFinishMode->setCurrentIndex(gcp.finishPass());
    }

    // Параметры вставки -- те, с которыми УП считали.
    refreshHook();
    if(!hookShown_.isEmpty() && gcp.params.contains(ScriptTaps::Key))
        for(const auto& [name, value]: loadOptions(gcp, ScriptTaps::Key).asKeyValueRange()) hookOptions->setValue(name, value);

    // Имя ставится последним: у плагинов rb_clicked() дёргает updateName(), и
    // тот перебил бы его именем по умолчанию для выбранной стороны.
    fileName_ = file->programName();
    leName->setText(fileName_);
    autoName_.clear();

    restoreContext(file);
    updateAutoDepth();
}

//------------------------------------------------------------------------------
// Сценарий

FormParams Form::finishParams() {
    FormParam finish{
        {.name = u"finish"_s, .value = u"yes|no"_s, .help = u"finishing pass along the walls"_s, .byDefault = u"no"_s}
    };
    finish.set = [this](const QStringList& values) { grbxFinish->setChecked(Cli::toBool(u"finish"_s, values.last())); };
    finish.reset = [this] { grbxFinish->setChecked(false); };
    finish.widget = grbxFinish;

    FormParam allowance = Field::number(u"allowance"_s, u"stock left for the finishing pass, mm; up to a quarter of the tool diameter"_s, dsbxAllowance);
    allowance.value = u"<mm>"_s;
    allowance.byDefault = u"1/20 of the tool diameter"_s;
    allowance.reset = [this] {
        dsbxAllowance->setValue(dsbxAllowance->minimum());
        finishDiameter_ = 0.0;
        updateFinishing();
    };

    FormParam mode = Field::choice(u"finish-mode"_s, u"finishing pass by the full cutting edge or by the depth steps"_s, cbxFinishMode, {u"edge"_s, u"steps"_s});
    return {finish, allowance, mode};
}

// Строится при первом обращении: поля ещё в стандартных значениях -- настроек
// прошлых запусков форма сценария не читает, -- они и становятся умолчаниями.
const FormParams& Form::commandParams() {
    if(!commandParams_.empty()) return commandParams_;
    commandParams_.push_back(Field::depth(dsbxDepth, minDepth()));
    commandParams_.append_range(ownParams());

    FormParam errors{
        {.name = u"allow-errors"_s, .value = u"yes|no"_s, .help = u"go on when the tool does not fit in some places"_s, .byDefault = u"no"_s}
    };
    errors.set = [this](const QStringList& values) { allowErrors_ = Cli::toBool(u"allow-errors"_s, values.last()); };
    errors.reset = [this] { allowErrors_ = false; };
    commandParams_.push_back(std::move(errors));

    FormParam hooks{
        {.name = u"hooks"_s, .value = u"yes|no"_s, .help = u"apply the hook script scripts/hooks/%1, if there is one"_s.arg(hookFile()), .byDefault = u"yes"_s}
    };
    hooks.set = [this](const QStringList& values) { hooksOff_ = !Cli::toBool(u"hooks"_s, values.last()); };
    hooks.reset = [this] { hooksOff_ = false; };
    commandParams_.push_back(std::move(hooks));
    // Свои параметры вставки -- какие объявил её файл; значения разбирает runCommand.
    commandParams_.push_back({
        {.name = u"hook-<option>"_s, .value = u"<value>"_s, .help = u"an option declared by the hook script"_s}
    });

    FormParam name{
        {.name = u"name"_s, .value = u"<text>"_s, .help = u"name of the toolpath"_s, .byDefault = u"by the settings"_s}
    };
    name.set = [this](const QStringList& values) { leName->setText(values.last()); };
    name.reset = [this] { leName->setText(defaultName_); };
    commandParams_.push_back(std::move(name)); // последним: имя меняют и другие поля
    return commandParams_;
}

void Form::runCommand(const Cli::Values& values) {
    const FormParams& params = commandParams();
    refreshHook(); // параметры вставки -- в умолчания её файла
    // Сначала всё в стандартное: от прошлой команды остались её значения, и
    // пока поля меняются по одному, они могут не сойтись с новыми.
    for(const FormParam& param: params)
        if(param.reset && !values.has(param.name)) param.reset();
    try {
        Cli::check();
    } catch(const Cli::Error&) { }

    for(const FormParam& param: params)
        if(const QStringList given = values.all(param.name); !given.isEmpty() && param.set)
            param.set(given);
        else if(param.reset)
            param.reset();
    for(const auto& [name, text]: values.items) {
        if(!name.startsWith(u"hook-")) continue;
        const auto& options = hookOptions->options();
        const auto option = r::find(options, name.sliced(5), [](const Option& option) { return kebab(option.name); });
        if(hookShown_.isEmpty() || option == options.end())
            throw Cli::UsageError{u"the hook script %1 has no option %2"_s.arg(hookFile(), name.sliced(5))};
        hookOptions->setValue(option->name, optionValue(*option, name, text));
    }
    applyParams(values);
    // Ещё раз: таблицы отверстий и форма меняют имя вслед за своими полями.
    if(values.has(u"name"_s)) leName->setText(values.value(u"name"_s));
    Cli::check();
    for(const FormParam& param: params)
        if(param.widget && values.has(param.name) && !(param.widget->isEnabledTo(this) && param.widget->isVisibleTo(this)))
            throw Cli::UsageError{u"%1 has no effect with these settings"_s.arg(param.name)};
    if(!pbCreate->isEnabled()) throw Cli::Error{u"nothing to process"_s};

    emptyRun_.clear();
    std::set<int32_t> before;
    for(const auto* file: App::project().files<File>()) before.insert(file->id());

    create();
    Cli::wait([this] { return !busy(); });
    Cli::check();

    int created{};
    for(const auto* file: App::project().files<File>()) {
        if(before.contains(file->id())) continue;
        ++created;
        if(const QString error = file->generationError(); !error.isEmpty())
            throw Cli::Error{file->shortName() + u": "_s + error};
        Cli::print(u"created: "_s + file->shortName());
    }
    if(!created) throw Cli::Error{emptyRun_.isEmpty() ? emptyMessage() : emptyRun_};
    if(!emptyRun_.isEmpty()) Cli::print(u"note: one of the tools had nothing left to do"_s);
}

void Form::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    // Окно программы развернули из панели задач -- форма никуда не девалась.
    if(event->spontaneous()) return;
    // Прогон ещё идёт и помнит, какие УП ему заменить.
    if(computing_) return;
    refreshHook();
    connect(App::grView().scene(), &QGraphicsScene::selectionChanged, &depthTimer_, qOverload<>(&QTimer::start), Qt::UniqueConnection);
    updateAutoDepth();
    // Форма -- поле плагина и переживает закрытие дока вместе со всем своим
    // состоянием. Открытая с панели, она должна создавать новую УП, а не молча
    // переписывать ту, что правили в прошлый раз: режим правки включает только
    // editFile(), а он зовётся уже ПОСЛЕ показа формы в доке.
    setEditMode(false);
    fileId = -1;
    replacedIds_.clear();
    // Новая УП -- и имя по умолчанию, а не то, под которым правили прошлую.
    if(defaultName_.isEmpty())
        updateName();
    else
        leName->setText(defaultName_);
}

void Form::setEditMode(bool on) {
    editMode_ = on;
    // Пока считаем, на кнопке «Cancel»: надпись вернёт setComputing.
    if(!computing_) pbCreate->setText(on ? tr("Update") : tr("Create"));
}

void Form::restoreContext(File* file) {
    // Видимость -- по снимку. Файлы, которых на момент расчёта не было (включая
    // саму эту УП), в снимке отсутствуют и не трогаются.
    for(auto&& [id, visible]: file->visibility())
        if(auto* f = App::project().file(id); f && f->isVisible() != visible) {
            f->setVisible(visible);
            App::fileModel().updateNode(f->node()); // галочка в дереве
        }

    App::grView().scene()->clearSelection();

    auto it = gcp.params.find(Params::GrItems);
    if(it == gcp.params.end()) return;
    for(auto&& [key, ids]: it->second.value<UsedItems>()) {
        if(key.size() < 2) continue; // ключ -- пара {id файла, тип элементов}
        if(auto* f = App::project().file(key[0]); f)
            f->itemGroup(key[1])->setSelected(ids);
    }
}

void Form::timerEvent(QTimerEvent* event) {
    if(event->timerId() == progressTimerId && creator_) {
        const auto [max, val] = creator_->getProgress();
        // Нулевой максимум для QProgressBar -- «шагов не знаю»: полоса бежит
        // сама. Врать долей выполненного там, где её никто не считал, хуже.
        progressBar->setMaximum(max);
        progressBar->setValue(val);
        progressBar->setFormat(max ? creator_->message() + u" %p%"_s : creator_->message());
    }
}

const Params& Form::getNewGcpWithGi() {
    usedItems_.clear();
    gcp = {}; // NOTE clear

    /*
    auto testFile = [&file, &skip, this](Gi::Item* gi) -> bool {
        if (!file) {
            file = gi->file();
            boardSide = gi->file()->side();
        }
        if (file != gi->file()) {
            if (skip) {
                if ((skip = (QMessageBox::question(this, tr("Warning"), tr("Work items from different files!\nWould you like to continue?"), QMessageBox::Yes, QMessageBox::No) == QMessageBox::No)))
                    return true;
            }
        }
        return {};
    };

    for (auto* item : App::grView().selectedItems()) {
        auto gi = dynamic_cast<Gi::Item*>(item);
        switch (item->type()) {
        case Gi::Type::DataSolid:wPaths.append(static_cast<Gi::Item*>(item)->paths());break;
        case Gi::Type::DataPath:
            if (testFile(gi))
                return;
            wRawPaths.append(static_cast<Gi::Item*>(item)->paths());
            break;
        case Gi::Type::Drill:
            if (testFile(gi))
                return;
            wPaths.append(static_cast<Gi::Item*>(item)->paths(1));
        default: break;
        }
        addUsedGi(gi);
    }
    */

    // AbstractFile const* file = nullptr;
    // bool skip{true};

    int side{};
    // Выделенное делится по тому, ОТКУДА известна вложенность:
    //
    //   * у заливки (DataSolid) регион точный -- дырки каждого полигона
    //     известны, и такие куски объединяются готовыми полигонами. Плоский
    //     список контуров здесь терял тело, лежащее внутри чужой дырки: на
    //     реальной плате это срезало 52 тела до 8 и раздувало площадь на 18%;
    //
    //   * у остальных есть только контуры, и вложенность МЕЖДУ элементами
    //     разбирается even-odd по их взаимному расположению -- всем выделением
    //     разом. Пообъектно (каждый контур своим телом, потом union) рамка
    //     проглатывала выделенные вместе с ней отверстия внутри неё.
    std::vector<Geo::Polygon> closedParts;
    Geo::Polylines closedContours;
    for(auto* gi: selectedItems()) {
        addUsedGi(gi);
        if(onlyDepth_ && depthOf(gi) != onlyDepth_) continue;
        qDebug() << gi << gi->file();
        // switch(gi->type()) {
        // case Gi::Type::DataSolid:
        // gcp.closedPaths.append(gi->curves());
        // break;
        // case Gi::Type::DataPath: {
        // dbgPaths(gi->curves(), __FUNCTION__);
        const bool exact = gi->type() == Gi::Type::DataSolid;
        // Разомкнутое -- отдельно: площади у линии нет, в регион ей не попасть.
        for(auto&& curve: gi->curves())
            if(!curve.isClosed())
                gcp.openCurves.emplace_back(std::move(curve));
            else if(!exact)
                closedContours.emplace_back(std::move(curve));
        // «Авто»: отверстие в площадке обходят, только если в нём торчит материал.
        // Над ямой фреза идёт насквозь -- ниже там всё равно пусто.
        if(exact) closedParts.append_range((onlyDepth_ ? static_cast<Gi::DataFill*>(gi)->regionOverPits() : gi->region()).all());
        gi->side() == Side::Bottom ? --side : ++side;

        // } break;
        // // if (!file) {
        // // file = gi->file();
        // // boardSide = file->side();        // // } else if (file != gi->file()) {
        // // if (skip) {
        // // if ((skip = (QMessageBox::question(this, tr("Warning"), tr("Work items from different files!\nWould you like to continue?"), QMessageBox::Yes, QMessageBox::No) == QMessageBox::No)))
        // // return;
        // // }
        // // }
        // // if (gi->type() == Gi::Type::DataSolid)
        // // gcp.closedPaths.append(gi->curves());
        // // else
        // // gcp.openPaths.append(gi->curves());
        // // break;
        // case Gi::Type::ShCircle:
        // case Gi::Type::ShRectangle:
        // case Gi::Type::ShText:
        // case Gi::Type::Drill:
        // gcp.closedPaths.append(gi->curves());
        // break;
        // case Gi::Type::ShPolyLine:
        // case Gi::Type::ShCirArc:
        // gcp.openPaths.append(gi->curves());
        // break;
        // default:  break;
        // }
    }
    gcp.closedCurves = Geo::evenOdd(closedContours);
    if(!closedParts.empty())
        gcp.closedCurves |= Geo::Polygons{std::span<const Geo::Polygon>{closedParts}};

    qCritical() << "side" << side;
    gcp.params[Params::FileSide].setValue(side < 0 ? Side::Bottom : Side::Top);
    gcp.params[Params::GrItems].setValue(usedItems_);

    if(!gcp) {
        QMessageBox::warning(this, tr("Warning"), tr("No data for working..."));
        return gcp;
    }

    // Одно имя и одна картина на все глубины «Авто»: спросили при первой.
    if(!jobs_.empty()) return gcp;

    // Видимость снимается со ВСЕГО проекта, а не только с использованных файлов:
    // вернуть надо ту картину, что была перед нажатием Create, вместе с тем, что
    // пользователь намеренно погасил.
    visibility_.clear();
    for(auto* file: App::project().files())
        visibility_.emplace(file->id(), file->isVisible());

    // Отказ выражается пустыми параметрами: все плагины уже проверяют результат
    // getNewGcpWithGi() на ложность первой же строкой computePaths().
    if(!resolveFileName()) gcp = {};

    return gcp;
}

File* Form::findProgram(const QString& programName, int32_t exceptId) const {
    for(auto* file: App::project().files<File>())
        if(file->id() != exceptId && file->programName() == programName)
            return file;
    return nullptr;
}

std::vector<int32_t> Form::programIds(const QString& programName) const {
    std::vector<int32_t> ids;
    for(auto* file: App::project().files<File>())
        if(file->programName() == programName)
            ids.push_back(file->id());
    return ids;
}

QString Form::uniqueProgramName(QString name) const {
    static const QRegularExpression tail{uR"(\s*\((\d+)\)$)"_s};
    int number = 2;
    // Хвостовой номер наращивается, а не вкладывается: из "Profile (2)" выходит
    // "Profile (3)", а не "Profile (2) (2)".
    if(auto match = tail.match(name); match.hasMatch()) {
        number = match.captured(1).toInt() + 1;
        name.truncate(match.capturedStart());
    }
    QString candidate;
    do candidate = u"%1 (%2)"_s.arg(name).arg(number++);
    while(findProgram(candidate, fileId));
    return candidate;
}

void Form::setDefaultName(const QString& name) {
    const QString previous = std::exchange(defaultName_, name);
    if(!editMode_) return leName->setText(name);
    if(previous.isEmpty() || !fileName_.startsWith(previous)) return;
    autoName_ = name + fileName_.sliced(previous.size()); // хвост -- номер «(2)»
    leName->setText(autoName_);
}

int32_t Form::placeFile(File* gcode, NameVars vars, int32_t reuseId, bool editTaken) {
    QString name = fileNameFormat_;
    name.replace(u"{name}"_s, fileName_ + gcode->params().depthTag());
    for(const auto& [key, value]: vars)
        name.replace(u'{' + key + u'}', value);
    // Пустое поле «Имя» не должно оставлять висящих разделителей.
    while(name.startsWith(u'_')) name.removeFirst();
    gcode->setProgramName(fileName_);
    gcode->setFileName(name);
    int32_t target = -1;
    if(reuseId > -1 && App::project().file(reuseId))
        target = reuseId;
    else if(editMode_ && !editTaken && dynamic_cast<File*>(App::project().file(fileId)))
        target = fileId;
    // Правленную руками не отдали -- новая ложится рядом.
    if(target > -1 && dropEdits({target}))
        App::project().replaceFile(target, gcode);
    else
        target = App::project().addFile(gcode);
    return target;
}

bool Form::dropEdits(const std::vector<int32_t>& ids) {
    QStringList names;
    for(int32_t id: ids)
        if(auto* file = dynamic_cast<File*>(App::project().file(id)); file && file->isTextEdited()) names << file->shortName();
    if(names.empty()) return true;
    if(Cli::active()) return false;
    QMessageBox box{QMessageBox::Warning, tr("Warning"),
        tr("The text of the program was edited by hand:\n%1\n\nThe new calculation will replace it, and the edit will be lost.").arg(names.join(u'\n')),
        QMessageBox::Cancel, this};
    auto* replace = box.addButton(tr("Replace"), QMessageBox::AcceptRole);
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    return box.clickedButton() == replace;
}

bool Form::resolveFileName() {
    // Три кнопки по образцу MainWindow::maybeSave(): две осмысленных и отмена.
    auto ask = [this](const QString& text, const QString& first, const QString& second) {
        QMessageBox box{QMessageBox::Question, tr("Toolpath name"), text, QMessageBox::Cancel, this};
        auto* firstButton = box.addButton(first, QMessageBox::AcceptRole);
        auto* secondButton = box.addButton(second, QMessageBox::ActionRole);
        box.setDefaultButton(firstButton);
        box.exec();
        if(box.clickedButton() == firstButton) return 0;
        if(box.clickedButton() == secondButton) return 1;
        return -1;
    };

    QString target = fileName_;
    replacedIds_.clear();

    if(editMode_ && fileId > -1) {
        auto* orig = dynamic_cast<File*>(App::project().file(fileId));
        const QString origName = orig ? orig->programName() : QString{};
        // Правка под тем же именем перезаписывает файл молча -- это и есть
        // обычный повторный расчёт уже существующей УП.
        if(orig && origName == target) {
            replacedIds_ = programIds(origName);
            return dropEdits(replacedIds_);
        }
        // Имя сменилось само, вслед за стороной: спрашивать не о чем.
        if(orig && target == autoName_)
            replacedIds_ = programIds(origName);
        else switch(ask(tr("Toolpath \"%1\" is open for editing, but the name has been changed to \"%2\".")
                       .arg(origName, target),
            tr("Rename"), tr("Save as New"))) {
        case 0: // переименовать: заменяем те же файлы, но под новым именем
            replacedIds_ = programIds(origName);
            break;
        case 1: // сохранить как новую: дальше пойдём общим путём создания
            setEditMode(false);
            fileId = -1;
            break;
        default: return false;
        }
    }

    // exceptId исключает саму правящуюся УП: её собственное имя коллизией не
    // считается -- на этой ветке оно как раз меняется на target.
    while(auto* dup = findProgram(target, fileId)) {
        switch(ask(tr("Toolpath \"%1\" already exists in the project.").arg(target),
            tr("Replace"), tr("Add Number"))) {
        case 0: // заменить: под этим именем может лежать не один файл
            replacedIds_ = programIds(target);
            fileId = dup->id();
            setEditMode(true);
            break;
        case 1: // uniqueProgramName сам крутится до свободного имени
            target = uniqueProgramName(target);
            continue;
        default: return false;
        }
        break;
    }

    fileName_ = target;
    if(leName->text() != target) leName->setText(target);
    return dropEdits(replacedIds_);
}

std::vector<Gi::Item*> Form::selectedItems() {
    auto items = App::grView().selectedItems<Gi::Item>();
    r::stable_sort(items, {}, [](const Gi::Item* gi) { return std::pair{gi->file() ? gi->file()->id() : -1, gi->id()}; });
    return items;
}

void Form::addUsedGi(Gi::Item* gi) {
    auto* file = gi->file();
    if(!file) return;
    // Номера элементов у каждой группы свои, а у DXF групп по две на слой:
    // общий на файл itemsType() возвращал при правке чужие элементы.
    const auto& groups = file->itemGroups();
    const auto group = r::find(groups, gi->group());
    const int type = group == groups.end() ? file->itemsType() : static_cast<int>(group - groups.begin());
    usedItems_[{file->id(), type}].push_back(gi->id());
}

// Отмена: кнопка «Cancel» на месте «Create» либо «Break» в таблице ошибок.
// Ждать здесь поток нельзя -- отменяют как раз затем, чтобы окно ожило, а
// расчёт свернётся сам, упёршись в ближайшую единицу работы Geo. Прежде тут
// стоял terminate() -- убийство потока посреди CGAL, то есть повреждённая
// куча и утечки.
void Form::cancel() {
    if(creator_ == nullptr) return;

    ++runId_; // всё, что пришлёт этот прогон, уже не наше
    // Счёт этого прогона больше никого не интересует, и файлов от него не
    // ждут: следующий запуск назначит своё число сам.
    fileCount = 0;
    jobs_.clear();
    notes_.clear();
    worker.request_stop(); // Geo свернёт счёт; ожидание ответа по ошибкам проснётся само
    // Флаг проверки держит прогресс от закрытия, пока идёт checkMilling. Для
    // отмены он не преграда: иначе кнопка так и осталась бы «Cancel».
    creator_->checkMillingFl = false;
    stopProgress();
}

void Form::errorHandler(int) {
    if(creator_ == nullptr)
        return;

    auto errors = creator_->takeErrors();
    if(errors.empty())
        return;

    if(Cli::active()) {
        const QPointF first = errors.front()->boundingRect().center();
        const QString text = u"the tool does not fit in %1 place(s), the first one is at X%2 Y%3"_s
                                 .arg(errors.size())
                                 .arg(Cli::number(std::round(first.x() * 1000) / 1000), Cli::number(std::round(first.y() * 1000) / 1000));
        qDeleteAll(errors);
        if(allowErrors_) {
            Cli::print(u"note: "_s + text);
            return creator_->continueCalc();
        }
        Cli::fail(text + u"; allow-errors=yes skips them"_s);
        return cancel();
    }

    creator_->checkMillingFl = false;
    stopProgress();

    ctrWidget->setVisible(false);
    errWidget->setVisible(true);

    r::for_each(errors, [](auto i) { App::grView().addItem(i); });

    errTable->setModel(new ErrorModel{std::move(errors), errTable});
    errTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    errTable->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);

    // Таймер анимации больше не общий: Gi::Error регистрируется в реестре вида
    // сам, когда его выделяют. Прежние startUpdateTimer/stopUpdateTimer здесь
    // ещё и убивали таймер, заведённый конструктором вида, -- насовсем.
}

void Form::errContinue() {
    if(creator_ == nullptr)
        return;
    qDebug(__FUNCTION__);

    delete errTable->model();

    ctrWidget->setVisible(true);
    errWidget->setVisible({});

    startProgress();
    creator_->continueCalc();
}

void Form::errBreak() {
    if(creator_ == nullptr)
        return;
    qDebug(__FUNCTION__);

    delete errTable->model();

    ctrWidget->setVisible(true);
    errWidget->setVisible({});

    // «Break» -- та же отмена: расчётный поток ждёт ответа, и ответ ему
    // «дальше не считаем».
    cancel();
}

void Form::startProgress() {
    if(creator_ == nullptr)
        return;
    qDebug(__FUNCTION__);
    if(!fileCount)
        fileCount = 1;
    creator_->setMsg(fileName_);
    if(progressTimerId) killTimer(progressTimerId); // перезапуск поверх прошлого
    progressBar->setFormat(fileName_);
    progressBar->setMaximum(0);
    progressBar->setValue(0);
    setComputing(true);
    progressTimerId = startTimer(100);
}

void Form::stopProgress() {
    if(creator_ == nullptr)
        return;
    qDebug() << __FUNCTION__ << creator_->checkMillingFl;
    if(creator_->checkMillingFl)
        return;
    if(progressTimerId) killTimer(progressTimerId);
    progressTimerId = 0;
    setComputing(false);
}

// Форма на время счёта: кнопка запуска становится отменой, а прогресс занимает
// место «Close». Закрывать форму, пока считает её же Creator, нельзя -- на
// выходе ~Form дождётся потока, а до тех пор окно всё равно стоит.
void Form::setComputing(bool on) {
    if(computing_ == on) return;
    computing_ = on;

    if(on) {
        createEnabled_ = pbCreate->isEnabled();
        // Плагины гасят кнопку по своим условиям (drill, thread): отменять
        // счёт это мешать не должно.
        pbCreate->setEnabled(true);
    } else
        pbCreate->setEnabled(createEnabled_);

    if(on)
        pbCreate->setText(tr("Cancel"));
    else
        pbCreate->setText(editMode_ ? tr("Update") : tr("Create"));
    pbCreate->setIcon(QIcon::fromTheme(on ? u"process-stop"_s : u"document-export"_s));

    progressBar->setVisible(on);
}

} // namespace GCode

// #include "moc_gc_baseform.cpp"
