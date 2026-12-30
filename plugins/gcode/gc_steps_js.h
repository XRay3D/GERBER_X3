/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.0.1                                                           *
 * Date      :  December 29, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

// Шаги расчёта путей (gc_steps.h) в сценариях JS.
//
// Привязка одна на два случая:
//   - программная обработка: сценарий scripts/toolpaths/<имя>.js целиком строит
//     пути функцией build(p, tp);
//   - вставки: scripts/hooks/<обработка>.js правит значения в именованных
//     точках встроенных цепочек (Steps::tap).
// В обоих сценарий получает объект tp и значения-обёртки: регион и линии с теми
// же шагами методами -- region.offset(d).contours().order(). Сами типы и всё, что
// инструмента не требует, -- общие у всех скриптов (ScriptGeo).
//
// Шаги привязаны рефлексией по объявлениям Steps::Fn: новый шаг в gc_steps.h
// становится методом в JS сам, вместе с умолчаниями и именами перечислений.
// Инструмент (Cutter) и задание (Job) в сценарии не пишутся -- их подставляет
// привязка: region.offset(d) это Fn::offset(region, cutter, d).
//
// Движок на прогон свой и живёт в РАСЧЁТНОМ потоке; «Отмена» прерывает и шаги
// Geo, и сам сценарий.

#include "ggcore_export.h"

#include "gc_job.h"
#include "gc_options.h"
#include "scriptapi.h"
#include "scriptgeo.h"

#include <QVariantMap>

#include <memory>

namespace GCode {

// Что сценарий о себе объявил. Читается в GUI-потоке и ничего не считает.
struct GGCORE_EXPORT ScriptInfo {
    QString error;               // пусто -- файл годен
    std::vector<Option> options; // var options = [...]
    QStringList functions;       // функции верхнего уровня: build, точки вставок
    QStringList uses;            // var uses = ["side", "direction", "finish"]: какие общие поля формы нужны

    bool ok() const { return error.isEmpty(); }
    // common -- файл, который выполняется перед сценарием (common_gcode.js).
    static ScriptInfo read(const QString& path, const QString& common = {});
};

// Выполнить файл сценария, а перед ним общий, если он есть. Параметры, которые
// объявили оба, складываются в один список options: сначала общие.
GGCORE_EXPORT bool evaluateScript(QJSEngine& engine, const QString& path, const QString& common, QString& error);

// Что сценарий советует под инструмент: значения параметров, которые вернула
// его adjust(p, tool) -- только объявленные и только годные. Форма зовёт её,
// когда выбран другой инструмент. Нет функции -- пусто; ошибка -- в error.
GGCORE_EXPORT QVariantMap adjustOptions(const QString& path, const std::vector<Option>& options,
    const QVariantMap& values, const Tool& tool, QString& error);

// Значения и шаги сценариев -- для подсказок редактора: типы Region, Lines, Tp...
GGCORE_EXPORT void describeSteps(ScriptApi::Kind& kind);

// Инструмент для скрипта -- один и тот же объект в генерации, постах, сценариях и
// вставках: поля Tool рефлексией (length, stepOver, type строкой) и функция
// diameterAt(depth). diameter -- на глубине обработки, где она известна.
GGCORE_EXPORT QJSValue toolValue(QJSEngine& engine, const Tool& tool, double diameter);
GGCORE_EXPORT void describeTool(ScriptApi::Kind& kind);

// Папки сценариев -- в Paths::scripts().
GGCORE_EXPORT QString toolpathsDir(); // scripts/toolpaths
GGCORE_EXPORT QString hooksDir();     // scripts/hooks

// Значения параметров сценария среди параметров УП: ключи «<prefix>.<имя>».
// Так их помнит УП, и правка возвращает их в форму.
GGCORE_EXPORT void storeOptions(Params& params, const QString& prefix, const QVariantMap& values);
GGCORE_EXPORT QVariantMap loadOptions(const Params& params, const QString& prefix);

// Результат build(): пути, выбранная стратегия вывода и вид на сцене.
struct Built {
    Cut cut;
    QString strategy; // profile | pocket | raster
    QString view;     // кирпичи вида через пробел; пусто -- по стратегии
    // Глубина каждой врезки, если сценарий задавал свои (tp.cut(линии, глубина)):
    // по числу cut.passes. Пусто -- у всех глубина из формы.
    std::vector<double> depths;
};

// Сценарий программной обработки. Ошибка сценария -- исключением с её текстом.
GGCORE_EXPORT Built runBuild(Job& job, const Tool& tool, const QString& path, const QVariantMap& values);

// Вставки сценария в точках цепочки. Движок создаётся при первой точке.
class GGCORE_EXPORT ScriptTaps final : public Taps {
public:
    // Имя сценария вставок среди параметров УП; его значения -- под тем же именем
    // (storeOptions). Нет ключа -- вставок нет.
    static inline const QString Key = u"Hook"_s;
    // Вставки задания, если форма их назначила.
    static std::unique_ptr<ScriptTaps> create(Job& job);

    ScriptTaps(Job& job, QString path, QVariantMap values);
    ~ScriptTaps() override;

    void tap(std::string_view point, Region& value) override;
    void tap(std::string_view point, Lines& value) override;
    void tap(std::string_view point, Passes& value) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace GCode
