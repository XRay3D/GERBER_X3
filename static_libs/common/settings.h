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
#include "utils.h"
#include <QColor>
#include <QDebug>
#include <QFont>
#include <QPointF>
#include <QSettings>
#include <stdexcept>
#include <type_traits>

class DoubleSpinBox;
class QAbstractButton;
class QComboBox;
class QDoubleSpinBox;
class QFontComboBox;
class QLineEdit;
class QPlainTextEdit;
class QRadioButton;
class QSpinBox;
class QTabWidget;

#define varName(val) #val, val

template <typename W> concept IsWidget = std::is_base_of_v<QWidget, W>;
template <typename T> concept IsArithmetic = std::is_arithmetic_v<T>;

class MySettings : public QSettings {
public:
#if 1
    template <IsWidget W>
    auto setValue(W* widget) {
        const QString name{widget->objectName()};
        assert(!name.isEmpty());
        if constexpr(std::is_base_of_v<QAbstractButton, W>)
            return QSettings::setValue(name, widget->isChecked()),
                   widget->isChecked();
        else if constexpr(std::is_base_of_v<QDoubleSpinBox, W>)
            return QSettings::setValue(name, widget->value()),
                   widget->value();
        else if constexpr(std::is_base_of_v<QSpinBox, W>)
            return QSettings::setValue(name, widget->value()),
                   widget->value();
        else if constexpr(std::is_base_of_v<QFontComboBox, W>) //
            return QSettings::setValue(name, widget->currentFont().family()),
                   widget->currentFont().family();
        else if constexpr(std::is_base_of_v<QComboBox, W>)
            return QSettings::setValue(name, widget->currentIndex()),
                   widget->currentIndex();
        else if constexpr(std::is_base_of_v<QLineEdit, W>)
            return QSettings::setValue(name, widget->text()),
                   widget->text();
        else if constexpr(std::is_base_of_v<QPlainTextEdit, W>)
            return QSettings::setValue(name, widget->toPlainText()),
                   widget->toPlainText();
        else if constexpr(std::is_base_of_v<QTabWidget, W>)
            return QSettings::setValue(name, widget->currentIndex()),
                   widget->currentIndex();
        else
            static_assert(false, "MySettings: виджет этого типа не поддерживается");
    }

    template <IsWidget W>
    auto getValue(W* widget, const QVariant& defaultValue = {}) const {
        const QString name{widget->objectName()};
        assert(!name.isEmpty());
        if constexpr(std::is_base_of_v<QAbstractButton, W>)
            return widget->setChecked(Cast{QSettings::value(name, defaultValue)}),
                   widget->isChecked();
        else if constexpr(std::is_base_of_v<QDoubleSpinBox, W>)
            return widget->setValue(Cast{QSettings::value(name, defaultValue)}),
                   widget->value();
        else if constexpr(std::is_base_of_v<QSpinBox, W>)
            return widget->setValue(Cast{QSettings::value(name, defaultValue)}),
                   widget->value();
        else if constexpr(std::is_base_of_v<QFontComboBox, W>) //
            return widget->setCurrentFont(QFont{QSettings::value(name, defaultValue).toString()}),
                   widget->currentFont().family();
        else if constexpr(std::is_base_of_v<QComboBox, W>)
            return widget->setCurrentIndex(Cast{QSettings::value(name, defaultValue)}),
                   widget->currentIndex();
        else if constexpr(std::is_base_of_v<QLineEdit, W>)
            return widget->setText(Cast{QSettings::value(name, defaultValue)}),
                   widget->text();
        else if constexpr(std::is_base_of_v<QPlainTextEdit, W>)
            return widget->setPlainText(Cast{QSettings::value(name, defaultValue)}),
                   widget->toPlainText();
        else if constexpr(std::is_base_of_v<QTabWidget, W>)
            return widget->setCurrentIndex(Cast{QSettings::value(name, defaultValue)}),
                   widget->currentIndex();
        else
            static_assert(false, "MySettings: виджет этого типа не поддерживается");
    }
#else
    void setValue(QWidget* w);

    void getValue(QWidget* w, const QVariant& defaultValue = {});
#endif

    template <IsArithmetic V>
    auto getValue(QAnyStringView name, V& val, V def = {}) const {
        return val = Cast{QSettings::value(name, def)};
    }

    template <IsArithmetic V>
    auto setValue(QAnyStringView name, V val) {
        return QSettings::setValue(name, val), val;
    }

    template <typename T>
        requires(!IsArithmetic<T>)
    auto setValue(const QString& key, const T& value) {
        return QSettings::setValue(key, value), value;
    }

    template <typename T>
        requires(!IsArithmetic<T>)
    auto getValue(const QString& key, T& value, const QVariant& defaultValue = {}) const {
        return value = Cast{QSettings::value(key, defaultValue)};
    }
};

struct GuiColors {
    enum Name : int {
        Background,
        Pin,
        CutArea,
        Grid01,
        Grid05,
        Grid10,
        Hole,
        Home,
        ToolPath,
        Zero,
        G0,
        // Подсветка текста УП, сверловки, Gerber и скриптов (SyntaxHighlighter)
        SyntaxG,
        SyntaxM,
        SyntaxTool,
        SyntaxX,
        SyntaxY,
        SyntaxZ,
        SyntaxArc,
        SyntaxParam,
        SyntaxNumber,
        SyntaxExtended,
        SyntaxComment,
        SyntaxKeyword,
        SyntaxString,
        SyntaxApi,
        SyntaxFunction,
        SyntaxField,
        Count
    };
    Q_GADGET
    Q_ENUM(Name)
};

// Порядок -- как в списке настроек и как видит пользователь (визуальный верх).
// Сцена смотрит Y вверх: визуальный верх у QRectF -- это bottom(), см. Marker::resetPos.
enum HomePosition : int {
    TopLeft,
    TopRight,
    BottomLeft,
    BottomRight,
    Center,
    AlwaysZero
};

enum Theme : int {
    System,
    LightTheme,
    DarkTheme,
};

class SettingsDialog;

class AppSettings {
    friend class SettingsDialog;

public:
    explicit AppSettings() = default;

    // AppSettings(const AppSettings&) = delete;
    // AppSettings(AppSettings&&) = delete;
    // AppSettings& operator=(AppSettings&& a) = delete;
    // AppSettings& operator=(const AppSettings& app) = delete;

    // void set(AppSettings* appSettings);
    // AppSettings* ptr();

    /*GUI*/
    QColor& guiColor(int32_t id);
    bool animSelection() const;
    bool newShapesEditable() const;
    bool guiSmoothScSh() const;
    bool scaleHZMarkers() const;
    bool scalePinMarkers() const;
    int theme() const;
    QColor accentColor() const;

    /*Markers*/
    QPointF mkrPinOffset() const;
    QPointF mkrHomeOffset() const;
    uint mkrHomePos() const;
    QPointF mkrZeroOffset() const;
    uint mkrZeroPos() const;

    /*Other*/
    double gridStep(double scale) const;
    bool isBanana() const;
    double lenUnit() const;
    void setBanana(bool val);
    QPointF getSnappedPos(QPointF pt, Qt::KeyboardModifiers mod = {});
    void setSnap(bool val);
    bool snap() const;

private:
    // inline static AppSettings* settings_ = nullptr;

    /*GUI*/
    enum {
        gridColor = 100
    };
    QColor guiColor_[GuiColors::Count]{
        QColor(Qt::black),                            // Background
        QColor(255, 255, 0, 120),                     // Pin
        QColor(Qt::gray),                             // CutArea
        QColor(gridColor, gridColor, gridColor, 50),  // Grid1
        QColor(gridColor, gridColor, gridColor, 100), // Grid5
        QColor(gridColor, gridColor, gridColor, 200), // Grid10
        QColor(),                                     // Hole
        QColor(0, 255, 0, 120),                       // Home
        QColor(Qt::white),                            // ToolPath
        QColor(255, 0, 0, 120),                       // Zero
        QColor(Qt::red),                              // G0
        // Подсветка синтаксиса: читается и на светлом, и на тёмном фоне.
        QColor(0xA0, 0x78, 0x00),                     // SyntaxG
        QColor(0xA0, 0x5F, 0xD0),                     // SyntaxM
        QColor(0x10, 0x88, 0x94),                     // SyntaxTool
        QColor(0xE0, 0x40, 0x40),                     // SyntaxX
        QColor(0x22, 0x8B, 0x22),                     // SyntaxY
        QColor(0x4A, 0x78, 0xF0),                     // SyntaxZ
        QColor(0xC8, 0x50, 0xA8),                     // SyntaxArc
        QColor(0xC0, 0x60, 0x18),                     // SyntaxParam
        QColor(0x7A, 0x7A, 0x7A),                     // SyntaxNumber
        QColor(0x7F, 0x7F, 0x10),                     // SyntaxExtended
        QColor(0x5A, 0x8A, 0x5A),                     // SyntaxComment
        QColor(0xA0, 0x5F, 0xD0),                     // SyntaxKeyword
        QColor(0xC0, 0x60, 0x18),                     // SyntaxString
        QColor(0x2F, 0x80, 0xC8),                     // SyntaxApi
        QColor(0xA0, 0x78, 0x00),                     // SyntaxFunction
        QColor(0x10, 0x88, 0x94),                     // SyntaxField
    };
    bool animSelection_ = true;
    bool newShapesEditable_ = true; // ручки у только что нарисованной фигуры
    bool guiSmoothScSh_{};
    bool scaleHZMarkers_{};
    bool scalePinMarkers_{};
    int theme_{};
    QColor accentColor_{61, 174, 233};

    /*Markers*/
    QPointF mrkHomeOffset_;
    QPointF mrkPinOffset_;
    QPointF mrkZeroOffset_;
    uint mrkHomePos_{HomePosition::BottomLeft};
    uint mrkZeroPos_{HomePosition::BottomLeft};

    /*Other*/
    bool banana_{};
    bool snap_{};
};
