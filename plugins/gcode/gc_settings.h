/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 13, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include "abstract_fileplugin.h"

#include "gc_post.h"
#include "gc_skew.h"

#include <QMap>
#include <array>
#include <vector>

class QComboBox;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QScrollArea;

namespace GCode {

class Plugin;
class OptionsBox;

// Вкладка одного gcode-плагина: его скрипт генерации (по умолчанию
// scripts/<gcname>.js в папке данных программы) и, ниже, параметры, которые этот
// скрипт о себе объявил. Других настроек у обработок нет: новая -- строка в
// options скрипта.
class PluginTab final : public AbstractFileSettings {
    QString gcName_;
    QLineEdit* leScript_;
    QLabel* lblError_;
    OptionsBox* options_;
    QScrollArea* scroll_;

    QString script() const;
    void showOptions();

protected:
    // Скрипт читается, когда вкладку открыли, а не при каждом запуске программы.
    void showEvent(QShowEvent* event) override;

public:
    PluginTab(Plugin* plugin, QWidget* parent);
    static QString defaultScriptPath(const QString& gcName);
    void readSettings(MySettings& settings) override;
    void writeSettings(MySettings& settings) override { save(settings); }
    // true -- УП этой обработки станут другими.
    bool save(MySettings& settings);
};

class Tab : public AbstractFileSettings {
    QCheckBox* chbxInfo;
    QCheckBox* chbxSameGFolder;
    QComboBox* cbxPost;
    QComboBox* cbxOffsetMethod;
    QLabel* lblOffsetWarning;
    QLabel* lblPostDescription;
    QTabWidget* tabWidget;
    QScrollArea* scrollCommon;
    std::vector<PluginTab*> pluginTabs_;

    // Перекос осей станка: строка на фрезу и строка на лазер.
    struct SkewRow {
        QDoubleSpinBox *width, *height, *diagonal1, *diagonal2;
        QLabel* result;
        Skew skew() const;
        void showResult() const;
        void read(const MySettings& settings, const Skew& defaults) const;
        void write(MySettings& settings) const;
    };
    enum { MillRow, LaserRow };
    std::array<SkewRow, 2> skewRows_;
    QGroupBox* createSkewGroup(QWidget* parent);

    void fillPosts();
    void showPostDescription();

    OptionsBox* postOptions_; // параметры выбранного поста (Post::options)

public:
    Tab(QWidget* parent);
    ~Tab() override;
    void readSettings(MySettings& settings) override;
    void writeSettings(MySettings& settings) override;
};

} // namespace GCode
