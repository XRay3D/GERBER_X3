/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  11 November 2021                                                *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2023                                          *
 * License:                                                                     * * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include <QColor>
#include <QVariant>

#include <map>
#include <vector>

#include "plugintypes.h"

namespace Hpgl {

class DxfObj : public QObject {
    Q_OBJECT
public:
    DxfObj() {}
    virtual ~DxfObj() {}
};

enum class ItemsType {
    Null = -1,
    Normal,
    Curves,
};

class Color : public QColor {
public:
    Color(double r, double g, double b)
        : QColor(r * 255, g * 255, b * 255) {
    }
};

extern const Color dxfColors[];

class Layer;
struct AbstractTable;
struct Block;
struct SectionParser;
struct Style;

class GraphicObject final : public GraphicObject {
    Curve m_path;
    Curves m_paths;
    // GraphicObject interface
public:
    Curve line() const override {
        return {};
    }
    Curve lineW() const override {
        return {};
    }
    Curve polyLine() const override {
        return {};
    }
    Curves polyLineW() const override {
        return {};
    }
    Curve elipse() const override {
        return {};
    }
    Curves elipseW() const override {
        return {};
    }
    Curve arc() const override {
        return {};
    }
    Curve arcW() const override {
        return {};
    }
    Curve polygon() const override {
        return {};
    }
    Curves polygonWholes() const override {
        return {};
    }
    Curve hole() const override {
        return {};
    }
    Curves holes() const override {
        return {};
    }
    bool positive() const override {
        return {};
    }
    bool closed() const override {
        return {};
    }
    const Curve& path() const override {
        return m_path;
    }
    const Curves& curves() const override {
        return m_paths;
    }
    Curve& rCurve() override {
        return m_path;
    }
    Curves& rCurves() override {
        return m_paths;
    }
};

using GraphicObjects = std::vector<GraphicObject>;

#if __cplusplus > 201703L
using Blocks = std::map<QString, Block*>;
using HeaderData = std::map<QString, std::map<int, QVariant>>;
using Layers = std::map<QString, Layer*>;
using Sections = std::map<int, SectionParser*>;
using Styles = std::map<QString, Style*>;
using Tables = std::map<int, QVector<AbstractTable*>>;
#else
struct Blocks : std::map<QString, Block*> {
    bool contains(const QString& key) const { return find(key) != end(); }
};
struct HeaderData : std::map<QString, std::map<int, QVariant>> {
    bool contains(const QString& key) const { return find(key) != end(); }
};
struct Layers : std::map<QString, Layer*> {
    bool contains(const QString& key) const { return find(key) != end(); }
};
struct Sections : std::map<int, SectionParser*> {
    bool contains(int key) const { return find(key) != end(); }
};
struct Styles : std::map<QString, Style*> {
    bool contains(const QString& key) const { return find(key) != end(); }
};
struct Tables : std::map<int, QVector<AbstractTable*>> {
    bool contains(int key) const { return find(key) != end(); }
};
#endif

class Settings {
protected:
    static inline QString m_defaultFont{"Arial"};
    static inline bool m_boldFont{false};
    static inline bool m_italicFont{false};
    static inline bool m_overrideFonts{false};

public:
    static QString defaultFont() { return m_defaultFont; }
    static bool boldFont() { return m_boldFont; }
    static bool italicFont() { return m_italicFont; }
    static bool overrideFonts() { return m_overrideFonts; }
};

} // namespace Hpgl
