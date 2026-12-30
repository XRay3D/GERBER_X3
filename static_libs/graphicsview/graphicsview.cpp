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
#include "graphicsview.h"
#include "gi.h"
#include "gi_datasolid.h"
#include "gi_drill.h"
#include "gi_point.h"
#include "gridtick.h"

#include "openglcheck.h"
#include "project.h"
#include "ruler.h"
#include "snaptargets.h"
#include "utils.h"

#include <QDrag>
#include <QDragEnterEvent>
#include <QGraphicsSceneMouseEvent>
#include <QGridLayout>
#include <QGuiApplication>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QOpenGLWidget>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QScreen>
#include <QScrollBar>
#include <QUndoCommand>

#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>

constexpr double zoomFactor = 1.5;
constexpr double zoomFactorAnim = 1.7;

void setCursor(QWidget* w) {
    enum {
        Size = 21,
        Mid = 10
    };
    QPixmap cursor{Size, Size};
    cursor.fill(Qt::transparent);
    QPainter p{&cursor};
    p.setPen({QColor(App::settings().guiColor(GuiColors::Background).rgb() ^ 0xFFFFFF), 1.0});
    p.drawLine(0, Mid, Size, Mid);
    p.drawLine(Mid, 0, Mid, Size);
    w->setCursor(QCursor{cursor, Mid, Mid});
}

GraphicsView::GraphicsView(QWidget* parent)
    : QGraphicsView{
          parent
}
    , hRuler{new Ruler{Qt::Horizontal, this}},
    vRuler{new Ruler{Qt::Vertical, this}},
    gridLayout{new QGridLayout{this}},
    snap_{std::make_unique<SnapTargets>()} {

    // Режим обновления и кэш ставятся в setOpenGL(): setViewport() сбрасывает
    // атрибуты вьюпорта, поэтому задавать их до него бессмысленно.
    setOptimizationFlag(DontSavePainterState);
    setDragMode(RubberBandDrag);

    // setContextMenuPolicy(Qt::DefaultContextMenu);

    setAcceptDrops(true);

    ////////////////////////////////////
    struct Scene final : public QGraphicsScene {
        QPointF last;
        using QGraphicsScene::QGraphicsScene;
        QPointF mappedPos() { return qobject_cast<GraphicsView*>(parent())->scenePos; }
        void mousePressEvent(QGraphicsSceneMouseEvent* event) override {
            event->setScenePos(last = mappedPos());
            QGraphicsScene::mousePressEvent(event);
        }
        void mouseMoveEvent(QGraphicsSceneMouseEvent* event) override {
            if(last == mappedPos()) return;
            event->setScenePos(last = mappedPos());
            QGraphicsScene::mouseMoveEvent(event);
        }
        void mouseReleaseEvent(QGraphicsSceneMouseEvent* event) override {
            event->setScenePos(last = mappedPos());
            QGraphicsScene::mouseReleaseEvent(event);
        }
        void mouseDoubleClickEvent(QGraphicsSceneMouseEvent* event) override {
            event->setScenePos(last = mappedPos());
            QGraphicsScene::mouseDoubleClickEvent(event);
        }
    };
    setScene(new Scene{this});
    App::setGraphicsView(this);

    updateSceneRectToContents(); // пустой проект -- запасной прямоугольник

    // add two rulers on top and left.
    setViewportMargins(Ruler::Breadth, 0, 0, Ruler::Breadth);

    // create rulers

    hRuler->setMouseTrack(true);
    vRuler->setMouseTrack(true);
    ::setCursor(hRuler);
    ::setCursor(vRuler);

    // add items to grid layout
    QPushButton* corner = new QPushButton{this};
    auto showUnit = [corner](bool fl) {
        corner->setText(fl ? u"I"_s : u"M"_s);
        corner->setToolTip(fl ? u"Banana"_s : u"Metric"_s);
    };
    connect(corner, &QPushButton::clicked, this, [showUnit, this](bool fl) {
        showUnit(fl);
        App::settings().setBanana(fl);
        viewport()->update(); // сменился шаг сетки -- она в drawForeground
        hRuler->update();
        vRuler->update();
    });
    corner->setCheckable(true);
    // App::settings() ещё не прочитаны (их читает SettingsDialog уже после
    // создания окна) -- берём сохранённое напрямую, как и OpenGL ниже.
    const bool inch = QSettings{}.value(u"inch"_s).toBool();
    corner->setChecked(inch);
    showUnit(inch);
    corner->setFixedSize(Ruler::Breadth, Ruler::Breadth);

    // add grid layout
    gridLayout->setSpacing({});
    gridLayout->setContentsMargins({});
    gridLayout->addWidget(corner, 1, 0);
    gridLayout->addWidget(hRuler, 1, 1);
    gridLayout->addWidget(vRuler, 0, 0);
    gridLayout->addWidget(viewport(), 0, 1);
    gridLayout->addWidget(horizontalScrollBar(), 2, 1);
    gridLayout->addWidget(verticalScrollBar(), 0, 2);

    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOn);

    connect(horizontalScrollBar(), &QScrollBar::valueChanged,
        this, &GraphicsView::updateRuler);
    connect(verticalScrollBar(), &QScrollBar::valueChanged,
        this, &GraphicsView::updateRuler);
    for(auto* bar: {horizontalScrollBar(), verticalScrollBar()}) // только рукой, не из программы
        connect(bar, &QScrollBar::actionTriggered, this, [this] { fitted_ = false; });

    {
        QSettings settings;
        settings.beginGroup(u"Viewer"_s);
        setOpenGL(settings.value(u"chbxOpenGl"_s).toBool());
        const bool aa = settings.value(u"chbxAntialiasing"_s, false).toBool();
        setRenderHint(QPainter::Antialiasing, aa);
        // Флаг убирает запас в 2 device-px, который Qt добавляет к области
        // обновления каждого item'а под сглаживание. При включённом AA это
        // оставляет следы на диагональных трассах, при выключенном -- бесплатно
        // и корректно.
        setOptimizationFlag(DontAdjustForAntialiasing, !aa);
        viewport()->setObjectName(u"viewport"_s);
        settings.endGroup();
    }

    // Фон -- штатной кистью, а не таблицей стилей: drawBackground заливал
    // жёсткий Qt::black, из-за чего настройка GuiColors::Background до сцены
    // не доходила, а QStyleSheetStyle рисовал лишний примитив на каждый paint.
    applyColors();

    scale(1.0, -1.0); // flip vertical
}

GraphicsView::~GraphicsView() { App::setGraphicsView(nullptr); }

void GraphicsView::applyColors() {
    setBackgroundBrush(App::settings().guiColor(GuiColors::Background));
    // Перекрестье курсора -- инверсия фона.
    for(QWidget* widget: {viewport(), static_cast<QWidget*>(hRuler), static_cast<QWidget*>(vRuler)}) {
        ::setCursor(widget);
        widget->update();
    }
}

namespace {

bool isGuide(const QGraphicsItem* item) { return item->type() == Gi::Type::Guide; }

} // namespace

void GraphicsView::zoom100() {
    fitted_ = false;
    double x = 1.0, y = 1.0;

    const double m11 = QGraphicsView::transform().m11(), m22 = QGraphicsView::transform().m22();
    // Миллиметры и пиксели -- одного и того же экрана, того, где стоит окно:
    // раньше пиксели брались с основного, а ширина делилась на высоту.
    const QScreen* scr = screen();
    const QSizeF size = scr->physicalSize(); // мм
    const QRect geometry = scr->geometry();  // логические пиксели
    if(size.isEmpty() || geometry.isEmpty()) return;
    x = std::abs(1.0 / m11 / (size.width() / geometry.width()));
    y = std::abs(1.0 / m22 / (size.height() / geometry.height()));
    scale(x, y);
}

void GraphicsView::zoomFit() {
    auto rect{App::layoutFrames().boundingRect()};
    auto size{rect.size() * 0.1};
    rect += QMarginsF(size.width(), size.height(), size.width(), size.height());
    fitInView(rect /*scene()->itemsBoundingRect()*/, false);
}

void GraphicsView::zoomToSelected() {
    QRectF rect;
    for(const QGraphicsItem* item: scene()->selectedItems()) {
        if(isGuide(item)) continue;
        auto* gi = dynamic_cast<const Gi::Item*>(item);
        rect |= gi ? gi->contentRect() : item->sceneBoundingRect();
    }
    if(rect.isEmpty()) return;
    fitInView(rect);
}

void GraphicsView::zoomIn() {
    fitted_ = false;
    if(getScale() > 100000.0) return;
    App::settings().guiSmoothScSh()
        ? animate(this, "scale"_ba, getScale(), getScale() * zoomFactorAnim)
        : scale(zoomFactor, zoomFactor);
}

void GraphicsView::zoomOut() {
    fitted_ = false;
    if(getScale() < 1.0) return;
    App::settings().guiSmoothScSh()
        ? animate(this, "scale"_ba, getScale(), getScale() * (1.0 / zoomFactorAnim))
        : scale(1.0 / zoomFactor, 1.0 / zoomFactor);
}

void GraphicsView::fitInView(QRectF dstRect, bool withBorders) {
    if(dstRect.isNull()) return;
    fitted_ = false;
    if(withBorders) {
        const auto padding = dstRect.size() / 5; // 5 mm
        dstRect += QMarginsF{
            padding.width(),
            padding.height(),
            padding.width(),
            padding.height(),
        };
    }
    // const auto r1(getViewRect().toRect());
    // const auto r2(dstRect.toRect());
    // if (r1 == r2)
    // return;
    if(App::settings().guiSmoothScSh()) {
        animate(this, "viewRect", getViewRect(), dstRect);
    } else {
        setViewRect(dstRect);
        onTransformChanged();
    }
}

void GraphicsView::setRuler(bool ruller) {
    rulerCtr = 0;
    ruler_ = ruller;
    viewport()->update(); // мерная линейка -- оверлей вьюпорта, не слой сцены
}

QPointF GraphicsView::toScenePos(QMouseEvent* event) {
    return scenePos = snapped(event->position(), event->modifiers());
}

QPointF GraphicsView::snapped(QPointF viewPos, Qt::KeyboardModifiers modifiers) {
    constexpr double reach = 10.0; // пикселей
    const QPointF pos = mapToScene(viewPos);
    snapMark_ = SnapMark::None;
    if(snapping_)
        if(const auto hit = snap_->find(pos, reach * scaleFactor())) {
            // У контура Alt только отпускает точку, сетку не переключает.
            if(modifiers & Qt::AltModifier) return App::settings().getSnappedPos(pos, modifiers & ~Qt::AltModifier);
            snapMark_ = hit->vertex ? SnapMark::Vertex : SnapMark::Border;
            return hit->point;
        }
    return App::settings().getSnappedPos(pos, modifiers);
}

void GraphicsView::snapTo(const std::vector<Gi::Item*>& items, bool untilRelease) {
    snapUntilRelease_ = untilRelease;
    snap_->clear();
    snap_->add(items);
    snapping_ = true;
}

void GraphicsView::addSnap(const std::vector<Gi::Item*>& items) { snap_->add(items); }

void GraphicsView::refreshSnap() { snap_->refresh(); }

void GraphicsView::forgetSnap(const Gi::Item* item) { snap_->forget(item); }

void GraphicsView::stopSnap() {
    snap_->clear();
    snapping_ = false;
    snapMark_ = SnapMark::None;
    updateOverlay();
}

// Дробные координаты: штатные перегрузки для QPointF округляют до QPoint.
// Через матрицу, а не статический QPainterPath -- тот был общим на все вызовы.
QPointF GraphicsView::mapFromScene(const QPointF& point) const {
    return viewportTransform().map(point);
}

QPointF GraphicsView::mapToScene(const QPointF& point) const {
    return viewportTransform().inverted().map(point);
}

void GraphicsView::setScale(double s) noexcept {
    const auto trf(transform());
    setTransform({+s /*11*/, trf.m12(), trf.m13(),
        /*      */ trf.m21(), -s /*22*/, trf.m23(),
        /*      */ trf.m31(), trf.m32(), trf.m33()});
    App::viewScaleFactor() = 1.0 / std::abs(s);
}

void GraphicsView::scale(double sx, double sy) {
    QGraphicsView::scale(sx, sy);
    onTransformChanged();
}

void GraphicsView::setOpenGL(bool useOpenGL) {
    // Настройка могла остаться включённой с машины, где GL работал, поэтому
    // последнее слово за проверкой драйвера: без неё QOpenGLWidget уронил бы
    // приложение прямо здесь, ещё до появления окна.
    if(useOpenGL && !OpenGlCheck::available()) {
        qWarning().noquote() << "GraphicsView: OpenGL is off --" << OpenGlCheck::report();
        useOpenGL = false;
    }
    // do {
    if(useOpenGL) {
        // if(dynamic_cast<QOpenGLWidget*>(viewport())) break;
        auto oglWidget = new QOpenGLWidget{this};
        QSurfaceFormat format;
        // 4x, а не 8x: MSAA умножает память FBO и полосу resolve'а на число
        // сэмплов при полном разрешении вьюпорта, а на тонких линиях разница
        // между 4x и 8x почти незаметна -- пути Qt сглаживает своим движком.
        format.setSamples(4);
        oglWidget->setFormat(format);
        setViewport(oglWidget);
        // QOpenGLWidget всё равно перерисовывает весь FBO; при частичных
        // обновлениях в невосстановленных областях остаётся мусор.
        setViewportUpdateMode(FullViewportUpdate);
        qInfo() << "GL: сэмплов запрошено" << format.samples()
                << "выдано" << oglWidget->format().samples();
    } else {
        // if(dynamic_cast<QWidget*>(viewport())) break;
        setViewport(new QWidget{this});
        // Минимальный режим верен именно для платы: элементы разбросаны, и
        // BoundingRectViewportUpdate склеил бы два выделенных проводника в
        // противоположных углах в весь вьюпорт. От вырождения Qt страхуется
        // сам -- после порога по числу прямоугольников переходит на полное
        // обновление.
        setViewportUpdateMode(MinimalViewportUpdate);
    }
    // } while(false);
    // Сетка остаётся в drawForeground, кэшировать нечего.
    setCacheMode(CacheNone);
    ::setCursor(viewport());
    gridLayout->addWidget(viewport(), 0, 1);
}

void GraphicsView::updateSceneRectToContents() {
    // Было -1000..+1000 мм -- 4 м² корня дерева BSP под плату в 80 см².
    // Глубину дерева Qt берёт от числа item'ов, но корневой прямоугольник --
    // именно sceneRect, и при таком перекосе почти все элементы падают в одну
    // горсть листьев: поиск вырождается в линейный перебор.
    // Направляющие не в счёт: они сами тянутся на весь sceneRect, и с каждым
    // пересчётом он рос бы вдвое.
    QRectF r;
    for(const QGraphicsItem* item: scene()->items())
        if(!isGuide(item)) r |= item->sceneBoundingRect();
    if(r.isEmpty()) r = {-100, -100, 200, 200};             // пустой проект, мм
    const auto pad = std::max(r.width(), r.height()) * 0.5; // запас на панорамирование
    scene()->setSceneRect(r.adjusted(-pad, -pad, pad, pad));
}

void GraphicsView::scheduleSceneRectUpdate() {
    if(std::exchange(sceneRectUpdatePending_, true)) return;
    QTimer::singleShot(0, this, [this] {
        sceneRectUpdatePending_ = false;
        updateSceneRectToContents();
    });
}

void GraphicsView::addAnimated(QGraphicsItem* item) {
    if(!r::contains(animated_, item)) animated_.push_back(item);
    updateAnimationTimer();
}

void GraphicsView::removeAnimated(QGraphicsItem* item) {
    if(std::erase(animated_, item)) updateAnimationTimer();
}

void GraphicsView::updateAnimationTimer() {
    const bool need = !animated_.empty() && App::settings().animSelection();
    if(need && !animTimerId_)
        animTimerId_ = startTimer(40, Qt::CoarseTimer); // 25 Гц
    else if(!need && animTimerId_)
        killTimer(std::exchange(animTimerId_, 0));
}

void GraphicsView::setViewRect(const QRectF& r) {
    // Не QGraphicsView::fitInView: тот оставляет вокруг поля, и вид, снятый
    // getViewRect и поставленный обратно, с каждым разом мельчал бы.
    const QRectF port = viewport()->rect();
    if(r.isEmpty() || port.isEmpty()) return;
    const double scale = std::min(port.width() / r.width(), port.height() / r.height());
    setTransform(QTransform::fromScale(scale, -scale)); // Y -- вверх
    centerOn(r.center());
    // centerOn отбрасывает доли пикселя в сторону нуля -- добираем до ближайшего.
    const QPointF miss = mapFromScene(r.center()) - port.center();
    horizontalScrollBar()->setValue(horizontalScrollBar()->value() + qRound(miss.x()));
    verticalScrollBar()->setValue(verticalScrollBar()->value() + qRound(miss.y()));
    App::viewScaleFactor() = 1.0 / scale;
}

QRectF GraphicsView::getViewRect() const {
    // Видимая часть сцены -- по вьюпорту: rect() самого вида больше на линейки
    // и полосы прокрутки.
    return mapToScene(viewport()->rect()).boundingRect();
    // QPointF topLeft(horizontalScrollBar()->value(), verticalScrollBar()->value());
    // QPointF bottomRight(topLeft + viewport()->rect().bottomRight());
    // QRectF visible_scene_rect(transform().inverted().mapRect({topLeft, bottomRight}));
    // return visible_scene_rect;
}

QRectF GraphicsView::getSelectedBoundingRect() const {
    auto selectedItems{scene()->selectedItems()};
    selectedItems.removeIf(isGuide);
    if(selectedItems.isEmpty()) return {};
    // Точный габарит по залитому контуру нужен только здесь. Раньше он
    // включался флагом прямо в Item::boundingRect() -- самой горячей
    // виртуальной функции сцены; теперь это отдельный метод.
    auto rectOf = [](QGraphicsItem* gi) {
        auto* item = dynamic_cast<Gi::Item*>(gi);
        return item ? item->fillBoundingRect() : gi->sceneBoundingRect();
    };
    QRectF rect = rectOf(selectedItems.front());
    for(auto* gi: selectedItems) rect = rect.united(rectOf(gi));
    return rect;
}

void GraphicsView::onTransformChanged() {
    App::viewScaleFactor() = 1.0 / std::abs(transform().m11());
    emit scaleChanged();
    // Экранное положение перекрестья задано точкой СЦЕНЫ -- после смены
    // трансформации его надо пересчитать, иначе крест останется на старом
    // месте вьюпорта.
    cursorViewPos_ = QGraphicsView::mapFromScene(scenePos);
    updateRuler();
}

void GraphicsView::updateRuler() {
    // layout()->setContentsMargins(0, 0, 0, horizontalScrollBar()->isVisible() ? horizontalScrollBar()->height() : 0);
    updateSceneRect(QRectF{}); // actualize mapFromScene
    QPoint p = QGraphicsView::mapFromScene(QPointF{});
    vRuler->setOrigin(p.y());
    hRuler->setOrigin(p.x());
    vRuler->setRulerZoom(std::abs(transform().m22() * 0.1));
    hRuler->setRulerZoom(std::abs(transform().m11() * 0.1));
}

template <class T>
void GraphicsView::animate(QObject* target, const QByteArray& propertyName, T begin, T end) {
    auto* animation = new QPropertyAnimation{target, propertyName};
    connect(animation, &QPropertyAnimation::finished, [propertyName, end, this] {
        setProperty(propertyName.data(), end);
        onTransformChanged();
        // Финальный setProperty уже сменил трансформацию -- сцена
        // инвалидирована, звать scene()->update() поверх незачем.
        scenePos = mapToScene(viewport()->mapFromGlobal(QCursor::pos()));
    });
    if constexpr(std::is_same_v<T, QRectF>) {
        animation->setEasingCurve(QEasingCurve(QEasingCurve::InOutSine));
        animation->setDuration(200);
    } else if(qobject_cast<QScrollBar*>(target)) { // тип известен только в рантайме
        animation->setEasingCurve(QEasingCurve(QEasingCurve::Linear));
        animation->setDuration(50);
    } else {
        animation->setEasingCurve(QEasingCurve(QEasingCurve::InOutSine));
        animation->setDuration(100);
    }
    animation->setStartValue(begin);
    animation->setEndValue(end);
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}

void GraphicsView::drawRuller(QPainter* painter) const {
    if(rulPt2 == rulPt1) return;

    // Геометрия и подписи считаются по координатам СЦЕНЫ (миллиметры), а
    // рисуется всё в координатах вьюпорта -- поэтому длины перьев, крестов и
    // текста больше не надо делить на масштаб.
    QLineF line{rulPt2, rulPt1};

    const QRectF rect{rulPt1, rulPt2};
    const double angle = line.angle();
    const auto sz = QPointF{rect.width(), rect.height()} /= App::settings().lenUnit();
    QString text = QString::fromStdString(
        std::format(
            " ∆X: {0:.3f} {5}\n"
            " ∆Y: {1:.3f} {5}\n"
            " ∆/: {2:.3f} {5}\n"
            " Area: {3:.3f} {5}²\n"
            " Angle: {4:.3f}°",
            sz.x(),                                  // 0
            sz.y(),                                  // 1
            line.length() / App::settings().lenUnit(), // 2
            std::abs(sz.x() * sz.y()),               // 3
            normalizeAngleDegrees(angle),            // 4
            App::settings().isBanana() ? "in" : "mm" // 5
            ));

    // Дальше -- только пиксели вьюпорта.
    const QPointF vp1 = QGraphicsView::mapFromScene(rulPt1);
    const QPointF vp2 = QGraphicsView::mapFromScene(rulPt2);
    QLineF vpLine{vp2, vp1};
    const double vpAngle = vpLine.angle();

    constexpr double crossLength = 20.0; // px
    painter->setPen({Qt::green, 1.0});
    auto drawCross = [painter](QPointF pt) {
        painter->drawLine(QLineF{
            {pt.x(), pt.y() - crossLength},
            {pt.x(), pt.y() + crossLength}
        });
        painter->drawLine(QLineF{
            {pt.x() - crossLength, pt.y()},
            {pt.x() + crossLength, pt.y()}
        });
    };
    drawCross(vp1);
    drawCross(vp2);

    // draw arrow
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen({Qt::white, 1.0});
    painter->drawLine(vpLine);
    vpLine.setLength(crossLength);
    vpLine.setAngle(vpAngle + 10);
    painter->drawLine(vpLine);
    vpLine.setAngle(vpAngle - 10);
    painter->drawLine(vpLine);

    // draw text
    const auto size{QFontMetrics{font()}.size(Qt::AlignLeft | Qt::AlignJustify | Qt::TextDontClip, text)};
    const QRect vpRect = viewport()->rect();
    QPoint pt = QRectF{vp1, vp2}.center().toPoint();
    // Не std::clamp: в окне уже подписи правая граница оказалась бы левее левой.
    pt.rx() = std::max(std::min(pt.x() - size.width() / 2, vpRect.right() - size.width()), vpRect.left());
    pt.ry() = std::max(std::min(pt.y() - size.height() / 2, vpRect.bottom() - size.height()), vpRect.top());
    painter->setFont(font());

    painter->setRenderHint(QPainter::TextAntialiasing);
    const QRect textRect{pt, size};
    painter->fillRect(textRect, QColor{0, 0, 0, 127});
    painter->setPen(Qt::white);
    painter->drawText(textRect, Qt::AlignLeft, text);
}

namespace Gi {

class Guide : public QGraphicsItem {

    Qt::Orientation orientation;
    double scaleFactor() const {
        if(scene() && scene()->views().size())
            return 1.0 / scene()->views().first()->transform().m11();
        return 1.0;
    };

public:
    Guide(QPointF pos, Qt::Orientation orientation)
        : orientation{orientation} {
        setFlags(ItemIsSelectable | ItemIsMovable);
        orientation == Qt::Horizontal ? setPos(0, pos.y()) : setPos(pos.x(), 0);
    }
    ~Guide() override = default;

public:
    // QGraphicsItem interface
    int type() const override { return Type::Guide; }
    QRectF boundingRect() const override {
        auto sceneRect{scene()->sceneRect()};
        auto k = 2 * scaleFactor();
        if(orientation == Qt::Horizontal)
            return {sceneRect.left(), -k, sceneRect.width(), k * 2};
        else
            return {-k, sceneRect.top(), k * 2, sceneRect.height()};
    }
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* /*option*/, QWidget* widget) override {
        if(!widget) return; // печать и PDF: рисуется сцена, а не вид
        painter->fillRect(boundingRect(), Qt::magenta);
    }

protected:
    void mouseReleaseEvent(QGraphicsSceneMouseEvent* event) override {
        QGraphicsItem::mouseReleaseEvent(event);
        orientation == Qt::Horizontal ? setPos(0, y()) : setPos(x(), 0);
    }
};

} // namespace Gi

void GraphicsView::dragEnterEvent(QDragEnterEvent* event) {
    auto mimeData{event->mimeData()};

    if(mimeData->hasFormat(Ruler::MimeType))
        event->acceptProposedAction();
    else if(mimeData->hasUrls())
        event->acceptProposedAction();
    else
        event->ignore();
}

void GraphicsView::dragMoveEvent(QDragMoveEvent* event) {
    event->acceptProposedAction();
}

void GraphicsView::dropEvent(QDropEvent* event) {
    auto mimeData{event->mimeData()};
    // toLocalFile, а не path(): тот не раскодирует %-последовательности и
    // оставляет «/C:/...» на Windows; не-файловые ссылки пропускаем.
    QStringList files;
    for(const QUrl& url: mimeData->urls())
        if(url.isLocalFile()) files += url.toLocalFile();
    // Не из самого обработчика, а следующим тактом цикла событий: загрузка
    // может задать вопрос («закрыть проект?», «перечитать файл?»), а модальное
    // окно внутри dropEvent не даёт перетаскиванию завершиться. Под Wayland
    // до его завершения окно не получает мышь -- вопрос висит без ответа, и
    // программа вместе с ним; под X11 всё это время стоит источник.
    if(!files.isEmpty())
        QMetaObject::invokeMethod(this, [this, files] {
            for(const QString& file: files) emit fileDroped(file); }, Qt::QueuedConnection);

    if(mimeData->hasFormat(Ruler::MimeType) && event->source() != this)
        scene()->addItem(new Gi::Guide{
            mapToScene(event->position().toPoint()),
            Qt::Orientation(*mimeData->data(Ruler::MimeType).data()),
        });

    event->accept();
}

void GraphicsView::keepFitted() {
    fitted_ = true;
    QTimer::singleShot(0, this, &GraphicsView::fitContents);
}

void GraphicsView::fitContents() {
    if(!fitted_) return;
    QRectF rect = App::layoutFrames().boundingRect();
    for(const QGraphicsItem* item: scene()->items())
        if(auto* gi = dynamic_cast<const Gi::Item*>(item); gi && gi->isVisible() && !isGuide(item)) rect |= gi->contentRect();
    if(rect.isEmpty()) return;
    const double gap = std::max(rect.width(), rect.height()) * 0.05;
    setViewRect(rect.adjusted(-gap, -gap, +gap, +gap)); // без анимации: это не переход из прежнего вида
    onTransformChanged();
}

void GraphicsView::resizeEvent(QResizeEvent* event) {
    QGraphicsView::resizeEvent(event);
    onTransformChanged();
    if(fitted_) keepFitted();
}

void GraphicsView::wheelEvent(QWheelEvent* event) {
    fitted_ = false;
    const auto delta = event->angleDelta();
    // Зум по щелчкам колеса. Высокоточные колёса и тачпады шлют доли щелчка:
    // раньше учитывался только ровно 120, и они не зумили вовсе.
    auto zoomSteps = [this, &delta] {
        wheelAccum_ += delta.y();
        for(; wheelAccum_ >= QWheelEvent::DefaultDeltasPerStep; wheelAccum_ -= QWheelEvent::DefaultDeltasPerStep) zoomIn();
        for(; wheelAccum_ <= -QWheelEvent::DefaultDeltasPerStep; wheelAccum_ += QWheelEvent::DefaultDeltasPerStep) zoomOut();
    };
    if(event->buttons() & Qt::RightButton) {
        zoomSteps();
    } else {
        auto sbUpdate = [&delta, this, scale = 3](QScrollBar* sb) {
            auto value = sb->value();
            App::settings().guiSmoothScSh()
                ? animate(sb, "value", value, value - sb->pageStep() / (delta.y() > 0 ? +scale : -scale))
                : sb->setValue(value - delta.y());
        };
        switch(event->modifiers()) {
        case Qt::ControlModifier:
            zoomSteps();
            break;
        case Qt::ShiftModifier:
            if(!delta.x()) sbUpdate(horizontalScrollBar());
            break;
        case Qt::NoModifier:
            if(!delta.x()) sbUpdate(verticalScrollBar());
            break;
        default: // QGraphicsView::wheelEvent(event);
            return;
        }
    }
    // После зума и прокрутки под курсором ДРУГАЯ точка сцены, поэтому scenePos
    // надо пересчитать -- как это делает mouseMoveEvent. Раньше здесь только
    // испускался сигнал, а scenePos оставался прежним, и вторая точка мерной
    // линейки при зуме стояла на месте вместо того, чтобы ехать за курсором.
    scenePos = snapped(event->position(), event->modifiers());
    if(ruler_ && rulerCtr & 0x1) rulPt2 = scenePos;
    emit mouseMove(scenePos);

    event->accept();
    // Без update(): при зуме смена трансформации инвалидирует вид сама, а при
    // прокрутке принудительная перерисовка глушила блиттинг Qt. Перекрестье
    // обновляется через оверлей.
    updateOverlay();
}

void GraphicsView::scrollContentsBy(int dx, int dy) {
    QGraphicsView::scrollContentsBy(dx, dy);
    // Оверлей рисуется в ЭКРАННЫХ координатах, но внутри прохода сцены,
    // поэтому при прокрутке уезжает вместе с блиттингом содержимого: на старом
    // месте оставался след перекрестья. Стираем и то место, куда его сдвинуло,
    // и то, где оно должно быть.
    const QRegion region = overlayRegion();
    viewport()->update(region | region.translated(dx, dy));
}

void GraphicsView::mousePressEvent(QMouseEvent* event) {
    const QScopedValueRollback guard{inMouseEvent_, true};
    pressViewPos = event->position();
    toScenePos(event);
    if(event->buttons() & Qt::MiddleButton) {
        fitted_ = false;
        event->accept();
        setDragMode(ScrollHandDrag);
        setInteractive(false);
        QMouseEvent fakeEvent{event->type(),
            event->position(), event->scenePosition(), event->globalPosition(),
            Qt::LeftButton, event->buttons() | Qt::LeftButton, event->modifiers()};
        QGraphicsView::mousePressEvent(&fakeEvent);
    } else if(event->button() == Qt::RightButton) {
        // { // удаление мостика
        // QGraphicsItem* item = scene()->itemAt(mapToScene(event->position().toPoint()), transform());
        // if (item && item->type() == Gi::Type::Bridge && !static_cast<BridgeItem*>(item)->ok())
        // delete item;
        // }

        // setDragMode(NoDrag);
        // setInteractive(true);
        // QGraphicsView::mousePressEvent(event);

        // это что бы при вызове контекстного меню ничего постороннего не было
        emit mouseClickR(scenePos);
    } else {
        QGraphicsView::mousePressEvent(event);
        // setDragMode(RubberBandDrag);
        // это для выделения рамкой  - работа по-умолчанию левой кнопки мыши
        if(ruler_ && !(rulerCtr++ & 0x1)) rulPt1 = scenePos;

    }
}

void GraphicsView::mouseReleaseEvent(QMouseEvent* event) {
    const QScopedValueRollback guard{inMouseEvent_, true};
    if(event->button() == Qt::MiddleButton) {
        event->accept();
        // отпускаем левую кнопку мыши которую виртуально зажали в mousePressEvent
        QMouseEvent fakeEvent{event->type(),
            event->position(), event->scenePosition(), event->globalPosition(),
            Qt::LeftButton, event->buttons() & ~Qt::LeftButton, event->modifiers()};
        QGraphicsView::mouseReleaseEvent(&fakeEvent);
        setDragMode(RubberBandDrag);
        setInteractive(true);
    } else if(event->button() == Qt::RightButton) {
        // это что бы при вызове контекстного меню ничего постороннего не было
        // QGraphicsView::mousePressEvent(event);
        setDragMode(RubberBandDrag);
        // setDragMode(RubberBandDrag);
        // setInteractive(true);
        // emit mouseClickR(toScenePos(event));
    } else {
        toScenePos(event);
        QGraphicsView::mouseReleaseEvent(event);
        emit mouseClickL(toScenePos(event));
        // Не фигура, которую тянули: её могли удалить, не дождавшись отпускания.
        if(std::exchange(snapUntilRelease_, false)) stopSnap();
    }
}

void GraphicsView::mouseMoveEvent(QMouseEvent* event) {
    const QScopedValueRollback guard{inMouseEvent_, true};
    // До базового обработчика: сцена берёт место из scenePos (он привязан к
    // сетке), и со старым фигура отставала бы от курсора на одно движение.
    toScenePos(event);

    // Как в САПР: рамка справа налево выделяет всё, чего касается, слева
    // направо -- только целиком попавшее. Направление -- по экрану, а не по
    // сцене: у сцены ось Y перевёрнута, и вертикаль тут ни при чём.
    setRubberBandSelectionMode(event->position().x() < pressViewPos.x()
            ? Qt::IntersectsItemShape
            : Qt::ContainsItemShape);

    QGraphicsView::mouseMoveEvent(event);

    QPoint pt = event->position().toPoint();
    vRuler->setCursorPos(pt);
    hRuler->setCursorPos(pt);

    emit mouseMove(toScenePos(event));

    if(ruler_ && rulerCtr & 0x1) rulPt2 = scenePos;

    updateOverlay();
}

void GraphicsView::mouseDoubleClickEvent(QMouseEvent* event) {
    QGraphicsView::mouseDoubleClickEvent(event);
}

void GraphicsView::drawForeground(QPainter* painter, const QRectF& rect) {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->setRenderHints(QPainter::TextAntialiasing); // | QPainter::HighQualityAntialiasing);

    // Single pass over the finest grid: every 5th tick also belongs to the
    // medium grid, every 10th also to the coarse grid, so classifying by
    // index replaces the old float-hashed dedup set entirely.
    std::vector<QLineF> lines[3]; // 0 = Grid01, 1 = Grid05, 2 = Grid10
    const auto gridStep = App::settings().gridStep(getScale());

    const auto tickCountX = static_cast<size_t>(std::floor((rect.right() - rect.left()) / gridStep)) + 2;
    const auto tickCountY = static_cast<size_t>(std::floor((rect.bottom() - rect.top()) / gridStep)) + 2;
    for(auto& l: lines) l.reserve(tickCountX + tickCountY);

    forEachGridTick(0.0, rect.left(), rect.right(), gridStep, [&](int64_t index, double x) {
        lines[gridTickLevel(index)].emplace_back(x, rect.top(), x, rect.bottom());
    });
    forEachGridTick(0.0, rect.top(), rect.bottom(), gridStep, [&](int64_t index, double y) {
        lines[gridTickLevel(index)].emplace_back(rect.left(), y, rect.right(), y);
    });

    const QColor color[3]{
        App::settings().guiColor(GuiColors::Grid01),
        App::settings().guiColor(GuiColors::Grid05),
        App::settings().guiColor(GuiColors::Grid10),
    };
    const double penWidth = 1.0 / getScale();
    // draw grid, coarsest on top
    for(int i{}; i < 3; ++i) {
        painter->setPen({color[i], penWidth});
        painter->drawLines(lines[i].data(), lines[i].size());
    }

    // draw the origin
    // if(rect.contains(QPointF{}))
    {
        auto color = App::settings().guiColor(GuiColors::Grid10);
        color.setRed(255);
        painter->setPen({color, penWidth});
        QLineF lines[2]{
            {0,           rect.top(), 0,            rect.bottom()},
            {rect.left(), 0,          rect.right(), 0            }
        };
        painter->drawLines(lines, 2);
    }

    // Перекрестье и мерная линейка -- в ЭКРАННЫХ координатах: плечи у них
    // заданы в пикселях, и делить их на масштаб больше не надо.
    //
    // Рисуются здесь же, а не отдельным QPainter поверх вьюпорта в paintEvent:
    // при включённом OpenGL вьюпорт -- это QOpenGLWidget, второй QPainter по
    // нему обнуляет кадр (сцены и сетки не видно вовсе). Выигрыш всё равно
    // остаётся: инвалидируются только полосы перекрестья (updateOverlay), а не
    // весь вид.
    painter->resetTransform();
    drawOverlay(painter);

    painter->restore();
}

// Экранные украшения поверх вьюпорта, в его собственных координатах.
constexpr int kCrossArmPx = 100;
constexpr int kSnapMarkPx = 5; // половина знака прилипания

QRegion GraphicsView::overlayRegion() const {
    const auto& p = cursorViewPos_;
    // QRect{x, y, w, h} покрывает [x, x+w-1], а плечо креста рисуется
    // ВКЛЮЧИТЕЛЬНО до p+kCrossArmPx. Без +1 крайний пиксель нижнего и правого
    // плеча не попадал в область стирания и оставался на экране при движении
    // вверх и вправо. Ещё +1 с каждой стороны -- запас на округление.
    constexpr int arm = kCrossArmPx + 1;
    QRegion region{
        QRect{p.x() - arm, p.y() - 1, arm * 2 + 1, 3}
    };
    region += QRect{p.x() - 1, p.y() - arm, 3, arm * 2 + 1};
    if(snapping_) region += QRect{p.x() - kSnapMarkPx - 1, p.y() - kSnapMarkPx - 1, kSnapMarkPx * 2 + 3, kSnapMarkPx * 2 + 3};
    // В режиме измерения оверлей -- это ещё стрелка и подпись, размер которой
    // зависит от шрифта и текста, а положение вдобавок прижимается к краям
    // вида. Предсказывать её прямоугольник здесь значило бы дублировать всю
    // раскладку из drawRuller и снова разъезжаться с ней; режим кратковременный
    // и интерактивный, поэтому проще обновить вьюпорт целиком.
    if(ruler_) region += viewport()->rect();
    return region;
}

void GraphicsView::updateOverlay() {
    const QRegion old = overlayRegion();
    // Перекрестье стоит в СНАПНУТОЙ точке, а не под сырым курсором: scenePos
    // прогнан через getSnappedPos, и при включённом прилипании крест должен
    // держаться сетки. (Раньше он рисовался прямо по позиции курсора.)
    cursorViewPos_ = QGraphicsView::mapFromScene(scenePos);
    viewport()->update(old | overlayRegion());
}

void GraphicsView::drawOverlay(QPainter* painter) {
    if(viewport()->underMouse()) { // перекрестье под курсором
        const auto& p = cursorViewPos_;
        painter->setPen({Qt::red, 1.0});
        QLine lines[2]{
            {p.x() - kCrossArmPx, p.y(),               p.x() + kCrossArmPx, p.y()              },
            {p.x(),               p.y() - kCrossArmPx, p.x(),               p.y() + kCrossArmPx}
        };
        painter->drawLines(lines, 2);
        // Прилип: квадрат -- вершина, ромб -- граница.
        painter->setBrush(Qt::NoBrush);
        constexpr int s = kSnapMarkPx;
        if(snapMark_ == SnapMark::Vertex) painter->drawRect(p.x() - s, p.y() - s, 2 * s, 2 * s);
        else if(snapMark_ == SnapMark::Border) painter->drawPolygon(QPolygon{{p.x() - s, p.y()}, {p.x(), p.y() - s}, {p.x() + s, p.y()}, {p.x(), p.y() + s}});
    }
    if(ruler_) drawRuller(painter);
}

void GraphicsView::timerEvent(QTimerEvent* event) {
    if(event->timerId() != animTimerId_) return QGraphicsView::timerEvent(event);
    // Период узора -- 4pi-1. Держим смещение внутри периода: прежний счётчик
    // int за долгую сессию уходил в переполнение.
    App::dashOffset() = std::fmod(App::dashOffset() + 1.0, 4 * std::numbers::pi - 1);
    if(animated_.size() > 256) { // много выделено -- один регион дешевле
        QRectF r;
        for(auto* i: animated_) r |= i->sceneBoundingRect();
        scene()->invalidate(r, QGraphicsScene::ItemLayer);
    } else
        r::for_each(animated_, [](QGraphicsItem* i) { i->update(); });
}

#include "moc_graphicsview.cpp"
