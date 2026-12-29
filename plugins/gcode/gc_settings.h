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
#include <map>
#include <vector>

class QComboBox;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QScrollArea;

namespace GCode {

class Plugin;
class PostOptionsView;

// Вкладка одного gcode-плагина: его скрипт генерации (по умолчанию
// scripts/<gcname>.js рядом с приложением) и, ниже, собственные настройки
// плагина, если он их даёт (Plugin::createSettingsTab).
class PluginTab final : public AbstractFileSettings {
    QString gcName_;
    QLineEdit* leScript_;
    AbstractFileSettings* inner_{};

public:
    PluginTab(Plugin* plugin, QWidget* parent);
    static QString defaultScriptPath(const QString& gcName);
    void readSettings(MySettings& settings) override;
    void writeSettings(MySettings& settings) override;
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

    // Параметры выбранного поста (Post::options): дерево строится по его описанию.
    // Набранное для других постов держится до «ОК» -- выбор в списке туда и
    // обратно его не стирает.
    QGroupBox* grbxPostOptions;
    PostOptionsView* postOptions_;
    QString shownPost_;
    std::map<QString, std::pair<std::vector<Post::Option>, QVariantMap>> editedOptions_;
    void showPostOptions(const Post& post);
    void collectPostOptions();

public:
    Tab(QWidget* parent);
    ~Tab() override;
    void readSettings(MySettings& settings) override;
    void writeSettings(MySettings& settings) override;
};

} // namespace GCode
