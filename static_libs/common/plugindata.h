#include "ggcore_export.h"

#include "app.h"
#include <QJsonObject>

#pragma once

class GGCORE_EXPORT PluginData {

public:
    PluginData() = default;
    const QJsonObject& info() const { return info_; }
    void setInfo(const QJsonObject& info) { info_ = info; }

    // Имя и описание из метаданных, переведённые (строки -- в plugindata.cpp).
    QString name() const;
    QString description() const;
    // Тема справки плагина: модуль справки назван как его CMake-проект
    // (description.json, "Help"), пусто -- у плагина справки нет.
    QString helpTopic() const {
        const QString id = info_[u"Help"_s].toString();
        return id.isEmpty() ? QString{} : u"help:"_s + id + u"/index.md"_s;
    }

protected:
    QJsonObject info_;
};
