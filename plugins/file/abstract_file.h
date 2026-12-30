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
#pragma once

#include "app.h"
#include "ft_node.h"
#include "gi_group.h"
#include "plugintypes.h"
#include "serial.h"

#include "doublespinbox.h"

#include <QDateTime>
#include <QPainter>
#include <QSplashScreen>
#include <QtWidgets>
// #include <QApplication>
#include <QFileInfo>
// #include <QModelIndex>

inline QPixmap decoration(QColor color, QChar chr = {}) {

    QPixmap pixmap(22, 22);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    color.setAlpha(255);
    p.setBrush(color);
    p.drawRect(2, 2, 18, 18);
    if(!chr.isNull()) {
        QFont f;
        f.setBold(true);
        f.setPixelSize(18);
        p.setFont(f);
        // p.setPen(Qt::white);
        p.drawText(QRect(2, 2, 18, 18), Qt::AlignCenter, {chr});
    }
    return pixmap;
}

using LayerTypes = std::vector<LayerType>;

namespace FileTree {
class Node;
}

class AbstractFile {

public:
    // Поля конкретного класса (свои + унаследованные, flatten) в открытый
    // элемент "files" — после "type", который пишет Project::save.
    // Реализация в конкретном классе — однострочник:
    //     void serialize(Serial::Writer& sb) const override { Serial::writeInto(sb, *this); }
    virtual void serialize(Serial::Writer& sb) const = 0;

    // Актуализировать кэш-поля перед записью (зовёт движок Serial).
    void preSave() const { isVisible(); } // обновляет visible_ из itemGroup

    // Восстановление после чтения (зовёт движок Serial): хвост прежнего
    // operator>> — splash, createGi, transform, видимость.
    void postLoad() {
        if(deferGraphics()) return void(graphicsPending_ = true);
        finishLoad();
    }
    // Графическая половина postLoad. Проект читает файлы в рабочем потоке
    // (Project::open), а графику и заставку можно трогать только из потока
    // GUI: при deferGraphics() postLoad её пропускает, и Project зовёт
    // finishLoad() сам, уже из своего потока.
    void finishLoad() {
        graphicsPending_ = false;
        if(App::splashScreenPtr())
            App::splashScreen().showMessage(QObject::tr("Preparing: ") + shortName() + u"\n\n\n"_s, Qt::AlignBottom | Qt::AlignHCenter, Qt::white);
        createGi();
        applyItemEdits();
        setTransform(transform_);
        setVisible(visible_);
    }
    bool graphicsPending() const { return graphicsPending_; }
    // Флаг своего потока. Функцией из ядра, а не inline-переменной: postLoad
    // встраивается в каждый плагин, и переменная у каждого была бы своя.
    static bool& deferGraphics();

    AbstractFile() = default;
    // Файл владеет группами графики (itemGroups_) по сырым указателям:
    // копия удалила бы их дважды.
    AbstractFile(const AbstractFile&) = delete;
    AbstractFile& operator=(const AbstractFile&) = delete;

    virtual ~AbstractFile();

    // Данные закрытого файла можно разрушать в рабочем потоке: у большой платы
    // это секунды, и окно на них замирало бы. Project::deleteFile у такого
    // файла сначала убирает графику (dropGraphics, поток GUI), остальное отдаёт
    // потоку. Включать только типам, у которых кроме графики к потоку GUI
    // ничего не привязано.
    virtual bool backgroundDisposal() const { return false; }
    // Убрать со сцены и разрушить графику, не дожидаясь деструктора.
    void dropGraphics();

    QString shortName() const;
    QString name() const;
    void setFileName(const QString& fileName);

    void addToScene() const;

    Gi::Group* itemGroup(int type = -1) const;

    const std::vector<Gi::Group*>& itemGroups() const;

    // Слитая геометрия файла; считается при первом обращении и живёт, пока жив
    // файл. Ссылкой: копия точного слоя большой платы -- секунды и гигабайты.
    const Geo::Polygons& mergedCurves() const;

    std::vector<QString>& lines();
    const std::vector<QString>& lines() const;
    QString lines2() const;
    virtual std::vector<const GraphicObject*> graphicObjects() const;
    // Медь, которую нельзя задеть, обрабатывая соседний пад, -- в координатах
    // файла. ignoreCopper -- одноимённая настройка термобарьеров. Отдаётся
    // копиями и без слияния: забирают её в GUI-потоке, а сливают в рабочем.
    virtual std::vector<Geo::Polygon> keepOut(bool ignoreCopper) const;

    // Толщина заготовки, как её называет сам файл; 0 -- не называет. Это только
    // подсказка: на столе может лежать другая, и в проект она сама не идёт.
    struct Stock {
        double board{}, copper{}; // мм
        QString source;           // имя файла, откуда взята
    };
    virtual Stock stock() const { return {}; }

    // Правка операциями: регион заливки или линии контура group/index (в его
    // координатах) вместо того, что строит createGi(). Опустевший элемент не
    // удаляется: по номерам в группе на элементы ссылаются УП.
    struct ItemEdit {
        int group{}, index{};
        Geo::Polygons region;
        Geo::Polylines lines;
    };
    // Правка элемента, если она есть.
    const ItemEdit* itemEdit(int group, int index) const;
    // Поставить правку; edited == false -- это исходный вид элемента, правку забыть.
    void setItemEdit(const ItemEdit& edit, bool edited = true);
    // Элементы построены заново (файл правят в редакторе): прежним правкам
    // меди и их шагам отмены применяться не к чему.
    void forgetItemEdits() { itemEdits_.clear(), ++itemsVersion_; }
    int itemsVersion() const { return itemsVersion_; }

    enum Group {
        CopperGroup,
        CutoffGroup,
    };

    const LayerTypes& displayedTypes() const;
    Side side() const;
    // Виртуальный: у УП сторона живёт не только здесь, и смена её значит
    // больше, чем поле (см. GCode::File::setSide).
    virtual void setSide(Side side);
    // Сторона элемента: у модели, разложенной на виды, она у каждого вида своя.
    virtual Side sideOf(const Gi::Item& /*item*/) const { return side_; }

    virtual std::vector<GraphicObject> getDataForGC(
        std::span<Criteria> /*criterias*/,
        GCType /*gcType*/,
        bool /*test*/ = {}) const { return {}; };
    virtual void initFrom(AbstractFile* file);
    virtual uint32_t type() const = 0;
    virtual void createGi() = 0;
    virtual void setItemType(int /*type*/);
    virtual int itemsType() const;

    virtual bool isVisible() const;
    virtual void setVisible(bool visible);
    const QColor& color() const;
    virtual void setColor(const QColor& color);

    virtual FileTree::Node* node() = 0;
    virtual QIcon icon() const = 0;

    void setTransform(const Transform& /*transform*/);
    const Transform& transform() const;

    int32_t id() const;
    void setId(int32_t id);

    bool userColor() const;
    void setUserColor(bool userColor);

protected:
    // Только считает и отдаёт; хранит результат mergedCurves().
    virtual Geo::Polygons merge() const { return {}; };

    [[= Serial::skip]] LayerTypes layerTypes_;
    [[= Serial::skip]] FileTree::Node* node_ = nullptr;
    Geo::Polygons groupedCurves_;
    QColor color_;
    bool colorFlag_{};
    QDateTime date_;
    QString name_;
    Side side_ = Top;
    int32_t id_ = -1;
    int itemsType_ = -1;
    mutable Geo::Polygons mergedCurves_;
    mutable bool visible_{}; // preSave актуализирует, postLoad применяет
    bool graphicsPending_{}; // postLoad отложил графику до finishLoad()
    [[= Serial::skip]] std::vector<Gi::Group*> itemGroups_{new Gi::Group};
    std::vector<QString> lines_;
    std::vector<ItemEdit> itemEdits_; // перечитанный с диска файл начинает без них
    [[= Serial::skip]] int itemsVersion_{};
    void applyItemEdits();
    // Как группа лежит на поле: преобразование файла, а у своей для каждого вида
    // стороны -- ещё и зеркало.
    virtual QTransform groupTransform(size_t /*group*/) const { return transform_; }
    // QTransform transform_;
    Transform transform_;
};

inline AbstractFile::~AbstractFile() { qDeleteAll(itemGroups_); }

inline void AbstractFile::dropGraphics() {
    qDeleteAll(itemGroups_);
    itemGroups_.clear();
}

inline QString AbstractFile::shortName() const { return QFileInfo(name_).fileName(); }

inline QString AbstractFile::name() const { return name_; }

inline void AbstractFile::setFileName(const QString& fileName) { name_ = fileName; }

inline void AbstractFile::addToScene() const {
    for(const auto var: itemGroups_) {
        if(var && var->size()) {
            var->addToScene();
            var->setZValue(-id_);
        }
    }
}

inline Gi::Group* AbstractFile::itemGroup(int type) const {
    const int size(static_cast<int>(itemGroups_.size()));
    if(type == -1 && 0 <= itemsType_ && itemsType_ < size)
        return itemGroups_[itemsType_];
    else if(0 <= type && type < size)
        return itemGroups_[type];
    return itemGroups_.front();
}

inline const std::vector<Gi::Group*>& AbstractFile::itemGroups() const { return itemGroups_; }

inline const Geo::Polygons& AbstractFile::mergedCurves() const {
    if(mergedCurves_.empty()) mergedCurves_ = merge();
    return mergedCurves_;
}

inline std::vector<QString>& AbstractFile::lines() { return lines_; }

inline const std::vector<QString>& AbstractFile::lines() const { return lines_; }

inline QString AbstractFile::lines2() const {
    QString rstr;
    for(auto&& str: lines_) rstr.append(str).append(u'\n');
    return rstr;
}

inline std::vector<const GraphicObject*> AbstractFile::graphicObjects() const { return {}; }

// Медь, которой не должна касаться обработка (Thermal). ignoreCopper убирает
// из неё заливки -- полигоны (регионы), а дорожки и площадки остаются.
inline std::vector<Geo::Polygon> AbstractFile::keepOut(bool ignoreCopper) const {
    std::vector<Geo::Polygon> copper;
    for(const GraphicObject* go: graphicObjects())
        if(!ignoreCopper || !go->isType(GraphicObject::Polygon)) copper.append_range(go->fill.all());
    return copper;
}

inline void AbstractFile::initFrom(AbstractFile* file) {
    id_ = file->id_;
    node_ = file->node_;
    side_ = file->side_;
    colorFlag_ = file->colorFlag_;
    setColor(file->color_);
    setItemType(file->itemsType_);
    setTransform(file->transform_);
    for(auto&& ig: itemGroups_)
        for(auto&& gi: *ig)
            gi->setZValue(-id_);
}

inline const LayerTypes& AbstractFile::displayedTypes() const { return layerTypes_; }

inline void AbstractFile::setItemType(int /*type*/) { }

inline int AbstractFile::itemsType() const { return itemsType_; }

inline Side AbstractFile::side() const { return side_; }

inline void AbstractFile::setSide(Side side) { side_ = side; }

inline bool AbstractFile::isVisible() const { return (visible_ = itemGroup()->isVisible()); }

inline void AbstractFile::setVisible(bool visible) { itemGroup()->setVisible(visible_ = visible); }

inline const QColor& AbstractFile::color() const { return color_; }

inline void AbstractFile::setColor(const QColor& color) { color_ = color; }

inline const Transform& AbstractFile::transform() const { return transform_; }

inline int AbstractFile::id() const { return id_; }

inline void AbstractFile::setId(int32_t id) { id_ = id; }

inline bool AbstractFile::userColor() const { return colorFlag_; }

inline void AbstractFile::setUserColor(bool userColor) { colorFlag_ = userColor; }

class TransformDialog : public QDialog {
    Q_OBJECT
    enum {
        Ang,
        TrX,
        TrY,
        ScX,
        ScY
    };
    DoubleSpinBox* dsbx[5];
    // id, а не указатели: файл, изменившийся на диске, перечитывается и при
    // открытом окне -- под тем же id встаёт другой объект.
    std::map<int32_t, Transform> backup;
    QPushButton* okButton{};

    void apply(int32_t id, const Transform& transform);

public:
    TransformDialog(const std::vector<AbstractFile*>& files, QWidget* parent = nullptr)
        : QDialog{parent} {

        setMaximumSize(0, 0);
        setWindowTitle(tr("Affine Transform"));

        for(auto& dsbx: dsbx)
            dsbx = new DoubleSpinBox{this};

        dsbx[Ang]->setRange(-360, +360);
        dsbx[Ang]->setSuffix(tr(" °"));
        // Масштаб -- в том числе перевод единиц (дюймы 25.4, мил 0.0254):
        // нужны и большие множители, и мелкие доли.
        for(auto* sc: {dsbx[ScX], dsbx[ScY]}) {
            sc->setRange(-1000, +1000);
            sc->setDecimals(5);
        }
        dsbx[TrX]->setRange(-1000, +1000);
        dsbx[TrX]->setSuffix(tr(" mm"));
        dsbx[TrY]->setRange(-1000, +1000);
        dsbx[TrY]->setSuffix(tr(" mm"));

        // QPushButton button(tr("Apply"), &d);
        // layout.addRow(new QWidget{&d), &button};
        resize({0, 0});

        auto transform = files.front()->transform();

        dsbx[Ang]->setValue(transform.angle);
        dsbx[TrX]->setValue(transform.translate.x());
        dsbx[TrY]->setValue(transform.translate.y());
        dsbx[ScX]->setValue(transform.scale.x());
        dsbx[ScY]->setValue(transform.scale.y());

        for(auto* file: files)
            backup.try_emplace(file->id(), file->transform());

        for(auto& dsbx: dsbx)
            connect(dsbx, &QDoubleSpinBox::valueChanged, this, &TransformDialog::setTransform);

        auto buttonBox = new QDialogButtonBox{this};
        buttonBox->setObjectName(u"buttonBox"_s);
        buttonBox->setOrientation(Qt::Horizontal);
        buttonBox->setStandardButtons(QDialogButtonBox::Cancel | QDialogButtonBox::Ok);

        okButton = buttonBox->button(QDialogButtonBox::Ok);

        connect(buttonBox, &QDialogButtonBox::accepted, this, &TransformDialog::accept);
        connect(buttonBox, &QDialogButtonBox::rejected, this, &TransformDialog::reject);

        auto layout = new QFormLayout{this};
        layout->addRow(new QLabel{tr("Angle:"), this}, dsbx[Ang]);
        layout->addRow(new QLabel{tr("Translate X:"), this}, dsbx[TrX]);
        layout->addRow(new QLabel{tr("Translate Y:"), this}, dsbx[TrY]);
        layout->addRow(new QLabel{tr("Scale X:"), this}, dsbx[ScX]);
        layout->addRow(new QLabel{tr("Scale Y:"), this}, dsbx[ScY]);
        layout->setLabelAlignment(Qt::AlignRight);
        layout->addRow(buttonBox);
    }

    ~TransformDialog() override = default;

    void setTransform() {
        Transform transform{
            .angle = dsbx[Ang]->value(),
            .translate{dsbx[TrX]->value(), dsbx[TrY]->value()},
            .scale{dsbx[ScX]->value(), dsbx[ScY]->value()},
        };
        // Нулевой масштаб схлопывает файл в точку. Набирая "0.5", через ноль
        // проходят, поэтому он не исправляется, а просто не применяется.
        const bool valid = !qFuzzyIsNull(transform.scale.x()) && !qFuzzyIsNull(transform.scale.y());
        okButton->setEnabled(valid);
        if(!valid) return;
        for(int32_t id: backup | std::views::keys)
            apply(id, transform);
    };

    void reject() override {
        for(auto&& [id, transform]: backup)
            apply(id, transform);
        QDialog::reject();
    }
};

Q_DECLARE_METATYPE(AbstractFile*)
// Q_DECLARE_METATYPE(std::vector<const GraphicObject*>)
