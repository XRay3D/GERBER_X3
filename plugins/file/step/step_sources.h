/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 30, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "step_reader.h"
#include "step_types.h"

#include <QDateTime>

#include <memory>
#include <optional>

namespace Step {

// Открытые файлы STEP: какие тела у каждого отмечены и сами тела, чтобы смена
// отметки не читала файл заново. Флажки правит дерево, а виды по ним считает
// разбор в своём потоке -- встречаются они здесь. Ключ -- полный путь.
class Sources {
public:
    // Для разбора: тела, если они ещё в памяти и файл с тех пор не менялся.
    static std::shared_ptr<const Model> model(const QString& path, const QDateTime& modified);
    static void keep(const QString& path, std::shared_ptr<const Model> model, const QDateTime& modified);
    // Какие тела нужны; пусто -- файл открывают впервые.
    static Bodies wanted(const QString& path);

    // Файл встал в проект с такими телами.
    static void shown(const QString& path, const Bodies& bodies);
    // Отметить тело; виды от этого ещё не меняются.
    static void want(const QString& path, size_t body, bool on);
    // Можно ли пересчитать виды: есть тела в памяти или сам файл.
    static bool available(const QString& path);
    // Пересчёт начат; кончается он в shown() или revert().
    static void begin(const QString& path);
    static bool busy(const QString& path);
    // Пересчёт не вышел: отмечены опять те тела, что показаны.
    static void revert(const QString& path);
    static void forget(const QString& path);

private:
    struct Source {
        std::shared_ptr<const Model> model;
        QDateTime modified;
        std::optional<Bodies> shown; // нет -- файл ещё не в проекте
        Bodies wanted;
        bool busy{};
    };
    struct Registry {
        std::mutex mutex;
        std::map<QString, Source> sources;
    };
    static Registry& registry();
};

} // namespace Step
