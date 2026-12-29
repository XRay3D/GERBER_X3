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
#include "pocketraster.h"
#include <QToolBar>

namespace Ui {
class PocketRasterForm;
}

namespace PocketRaster {

class Form : public GCode::Form {
    Q_OBJECT

public:
    explicit Form(GCode::Plugin* plugin);
    ~Form();

private slots:

private:
    Ui::PocketRasterForm* ui;

    int direction{};
    void updatePixmap();
    void rb_clicked();
    // Поля для вытянутого пятна лазера; offer -- предложить быструю засветку,
    // если она ещё не включена.
    void updateSpotScan();
    void offerSpotScan();
    QSizeF offeredSpot_; // пятно, про которое уже спрашивали
    bool editing_{};     // инструмент ставит editFile, а не пользователь
    const QStringList names;
    static inline const QString pixmaps[]{
        u"pock_rast_climb"_s,
        u"pock_rast_conv"_s,
    };
    // QWidget interface
protected:
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;

    // FormsUtil interface
protected:
    void computePaths() override;
    void updateName() override;
    GCode::FormParams ownParams() override;
    double finishDiameter() const override;

public:
    void editFile(GCode::File* file) override;
};

class GCPluginImpl final : public GCode::Plugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID GCodeInterface_iid FILE "description.json")
    Q_INTERFACES(GCode::Plugin)
    Form form{this};
    // GCode::Plugin interface
public:
    QIcon icon() const override { return QIcon::fromTheme(u"raster-path"_s); }
    QKeySequence keySequence() const override { return {u"Ctrl+Shift+R"_s}; }
    QWidget* createForm() override { return &form; }
    QString gcName() const override { return u"PocketRaster"_s; };
    uint32_t type() const override { return POCKET_RASTER; }
    AbstractFile* loadFile(std::string_view json) const override { return Serial::load<File>(json); }
    std::string_view typeName() const override { return Serial::typeNameOf<File>(); }
};

} // namespace PocketRaster
