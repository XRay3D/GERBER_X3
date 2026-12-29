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
#pragma once

#include "gc_form.h"
#include "gc_plugin.h"
#include "profile.h"
#include <QGraphicsObject>
#include <QPointer>
#include <QTimer>
#include <QToolBar>
#include <array>

namespace Ui {
class ProfileForm;
}

namespace Gi {
class Bridge;
}

namespace Profile {

class Form : public GCode::Form {
    Q_OBJECT

public:
    explicit Form(GCode::Plugin* plugin);
    ~Form() override;

private slots:
    void onAddBridgeClicked();

private:
    void updateBridges();
    void updatePixmap();
    void rb_clicked();
    // Ход открытых линий и сторона, с которой пойдёт фреза: стрелки на сцене у
    // выделенного, пока панель открыта.
    void updateSideMarks();
    QPointer<QGraphicsObject> sideMarks_; // сцену чистят и без нас
    QTimer marksTimer_;

    Ui::ProfileForm* ui;
    // Gi::Bridge* brItem = nullptr;

    const QStringList names{tr("Profile On"), tr("Profile Outside"), tr("Profile Inside")};
    static inline const std::array pixmaps{
        u"prof_on_climb"_s,
        u"prof_out_climb"_s,
        u"prof_in_climb"_s,
        u"prof_on_conv"_s,
        u"prof_out_conv"_s,
        u"prof_in_conv"_s,
    };

    enum Trimming {
        Line = 1,
        Corner = 2,
    };

    enum BridgeAlign {
        Manually,
        Horizontally,
        Vertically,
        HorizontallyVertically,
        ThroughTheDistance,
        EvenlyDround,
        Split,
    };

    void updateBridgePos(QPointF pos);

    int trimming_{};

protected:
    // QWidget interface
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    // FormsUtil interface
    void computePaths() override;
    void updateName() override;
    GCode::FormParams ownParams() override;
    void applyParams(const Cli::Values& values) override;
    double finishDiameter() const override;

public:
    void editFile(GCode::File* file) override;
};

class GCPluginImpl final : public GCode::Plugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID GCodeInterface_iid FILE "description.json")
    Q_INTERFACES(GCode::Plugin)
    Form form{this};

public:
    // GCode::Plugin interface
    QIcon icon() const override { return QIcon::fromTheme(u"profile-path"_s); }
    QKeySequence keySequence() const override { return {u"Ctrl+Shift+F"_s}; }
    QWidget* createForm() override { return &form; }
    QString gcName() const override { return u"Profile"_s; }
    uint32_t type() const override { return "Profile"_hash32; }
    AbstractFile* loadFile(std::string_view json) const override { return Serial::load<File>(json); }
    std::string_view typeName() const override { return Serial::typeNameOf<File>(); }

    // AbstractFilePlugin interface
    AbstractFileSettings* createSettingsTab(QWidget* parent) override {
        class Tab : public AbstractFileSettings {
            QComboBox* cbxProfileSort;

        public:
            Tab(QWidget* parent)
                : AbstractFileSettings{parent} {
                setWindowTitle(tr("Profile"));
                auto lbl = new QLabel{QApplication::translate("Profile", "Milling sequence:", nullptr), this};

                cbxProfileSort = new QComboBox{this};
                cbxProfileSort->setObjectName(u"cbxProfileSort"_s);
                cbxProfileSort->addItem(QApplication::translate("Profile", "Grouping by nesting"));
                cbxProfileSort->addItem(QApplication::translate("Profile", "Grouping by nesting depth"));

                auto layout = new QVBoxLayout{this};
                layout->setContentsMargins(6, 6, 6, 6);
                layout->addWidget(lbl);
                layout->addWidget(cbxProfileSort);
                layout->addStretch();
            }
            ~Tab() override = default;
            void readSettings(MySettings& settings) override {
                Profile::settings.sort = settings.getValue(cbxProfileSort, Profile::settings.sort);
            }
            void writeSettings(MySettings& settings) override {
                Profile::settings.sort = settings.setValue(cbxProfileSort);
            }
        };
        return new Tab{parent};
    }
};

} // namespace Profile
