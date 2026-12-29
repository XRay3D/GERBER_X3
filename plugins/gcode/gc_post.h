/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include <QDateTime>
#include <QElapsedTimer>
#include <QJSEngine>
#include <QJSValue>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <memory>
#include <optional>
#include <vector>

namespace GCode {

// Постпроцессор -- диалект станка, описанный JS-файлом scripts/posts/<id>.js.
// Файл объявляет глобальный объект `post` (см. scripts/posts/README.md):
// имя, расширение, стиль комментариев, способ записи дуг, формат слов для
// линейных строк и для дуг, шапка/концовка, коды шпинделя/лазера.
//
// Диалект -- это ТОЛЬКО текст. Что и когда писать (G0 на безопасную высоту,
// врезание, переезд домой) решает C++/скрипт плагина; пост лишь говорит,
// какими словами.
class Post {
public:
    enum class Arcs {
        IJ,     // G2/G3 X Y I J
        R,      // G2/G3 X Y R
        Linear, // хордами, G1
    };

    // Параметр, объявленный самим постом (post.options): что у этого станка
    // бывает включено или нет. Поля на вкладке настроек и параметры команды
    // post строятся по этому описанию, значения приходят в функции поста как
    // ctx.options.
    struct Option {
        enum Type {
            Bool,
            Number,
            Choice,
            Text,
        };
        QString name;  // coolant, drillCycles
        QString label; // на языке программы
        QString english;
        QString tip; // подсказка, если пост её дал
        // Группы, в которые пост положил параметр, от внешней к внутренней.
        // Это только раскладка в окне: имя и значение от группы не зависят.
        QStringList path;
        QStringList pathEnglish;
        Type type{};
        QVariant byDefault;
        QStringList values; // Choice
        double min{}, max{}; // Number
        double step{1.0};
        int decimals{3};

        // Значение из настроек либо из командной строки; негодное -- nullopt.
        std::optional<QVariant> accept(const QVariant& value) const;
    };

    struct Info {
        QString id;   // имя файла без .js
        QString name; // post.name
        std::vector<Option> options;
    };

    // Сколько спирали пост берёт одной командой G2/G3 (post.helix).
    enum class Helix {
        Half,  // пол-оборота: по кускам, как сама геометрия
        Turn,  // виток
        Turns, // сколько угодно витков, их число -- словом P
    };

    struct LineNumbers {
        bool enabled{};
        int start{10};
        int step{10};
    };

    // Контекст для функций поста: что известно о программе на момент вызова.
    struct Context {
        bool laser{};
        QString name;
        QString programName;
        int spindleSpeed{};
        double feedRate{};
        double plungeRate{};
        QJSValue tool;       // снимок инструмента (как file.tool в скрипте)
        QJSValue properties; // свойства проекта (как file.properties)
    };

    Post();
    ~Post();

    static QString postsDir();
    static std::vector<Info> available();

    // Загрузить пост по id. При ошибке -- предупреждение и дефолты generic.
    bool load(const QString& id);
    // Перечитать, если файл на диске изменился.
    void reloadIfChanged();

    const QString& id() const { return id_; }
    const QString& name() const { return name_; }
    const QString& description() const { return description_; }
    const QString& extension() const { return extension_; }
    bool parenComments() const { return parenComments_; }
    Arcs arcs() const { return arcs_; }
    double arcTolerance() const { return arcTolerance_; }
    const QString& formatLinear(bool laser) const { return laser ? laserLinear_ : millingLinear_; }
    const QString& formatArc(bool laser) const { return laser ? laserArc_ : millingArc_; }
    const LineNumbers& lineNumbers() const { return lineNumbers_; }
    Helix helix() const { return helix_; }

    const std::vector<Option>& options() const { return options_; }
    const QVariantMap& optionValues() const { return optionValues_; }
    // Записать в настройки значения параметров поста id. Совпавшее с умолчанием
    // не пишется: сменит его пост -- сменится и у того, кто не выбирал своё.
    static void saveOptions(const QString& id, const std::vector<Option>& options, const QVariantMap& values);
    // Перечитать значения из настроек. true -- хоть одно стало другим.
    bool readOptionValues();

    QString comment(const QString& text) const;
    // Является ли строка комментарием в этом диалекте.
    bool isComment(const QString& line) const;

    // Свои движки у Post и у скрипта плагина, поэтому контекст собирается
    // на движке поста: ctx-объекты из чужого движка сюда не переносятся.
    QJSEngine& engine() { return *engine_; }

    QStringList header(const Context& ctx);
    QStringList footer(const Context& ctx);
    QString spindleOn(const Context& ctx);
    QString spindleOff(const Context& ctx);
    QString laserOn(const Context& ctx, bool dynamic);
    QString laserOff(const Context& ctx);

    // Отверстия одного прохода по плате -- числами, готовыми к записи.
    struct Holes {
        std::vector<std::pair<QString, QString>> points; // X, Y
        QStringList depths;                              // Z проходов, последний -- дно
        QString retract;                                 // R: до этой высоты -- быстро
        QString peck;                                    // Q: шаг прохода
        QString feed;
        bool fullRetract{}; // между проходами сверло выходит из отверстия
    };
    // Они же циклами станка (post.drill). Пусто -- циклов у поста нет или этот
    // случай они не берут: тогда сверловка пишется обычными G0 и G1.
    QStringList drill(const Context& ctx, const Holes& holes);

    // Чем пост неисправен: не загрузился (работает встроенный generic) или его
    // функция упала и её строк в УП нет. Пусто -- всё в порядке. Ошибки функций
    // копятся с последнего clearCallError(), его зовёт начало каждой генерации.
    QString error() const { return loadError_.isEmpty() ? callError_ : loadError_; }
    void clearCallError() { callError_.clear(); }

    // Итоговый текст файла: строки + нумерация N по посту.
    QString renderText(const std::vector<QString>& lines) const;

private:
    void resetDefaults();
    void readFields();
    void readHelix();
    QJSValue makeCtx(const Context& ctx);
    QStringList callLines(const QString& field, const QJSValue& ctx, const QJSValue& extra = {});

    std::unique_ptr<QJSEngine> engine_;
    QJSValue post_;
    QString id_, path_;
    QString loadError_, callError_;
    QDateTime mtime_;
    QElapsedTimer statTimer_; // post() зовут на каждую строку УП: stat() файла не чаще раза в секунду

    QString name_, description_, extension_;
    bool parenComments_{};
    Arcs arcs_{Arcs::IJ};
    double arcTolerance_{0.01};
    QString millingLinear_, millingArc_, laserLinear_, laserArc_;
    LineNumbers lineNumbers_;
    Helix helix_{Helix::Half};
    std::vector<Option> options_;
    QVariantMap optionValues_;
};

} // namespace GCode
