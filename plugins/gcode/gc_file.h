/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.0.1                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include "abstract_file.h"
#include "gc_post.h"
#include "gc_types.h"
#include "geo/util.h"

#include <QList>
#include <QString>
#include <optional>
#include <span>

class Project;

namespace GCode {

class GcFileProxy;

// Пересобрать lines_ у всех G-code файлов проекта. Вызывать сразу же, как только
// меняется параметр, влияющий на генерацию текста G-кода (сторона платы, safeZ/
// clearence/plunge, положение Home/Zero/Pin и т.п.) — иначе lines_ останется
// устаревшим до следующего явного "Save Toolpath".
void regenerateGCodeFiles();

class File : public AbstractFile {
    // friend class ::Project;
    friend class GcFileProxy;

protected:
    Params gcp; ////

    // Разворачивать ли обход при зеркалировании нижней стороны, чтобы попутное
    // фрезерование осталось попутным. Лазеру всё равно, а там, где точки -- не
    // путь, а метки (резьба), порядок менять нельзя.
    virtual bool reverseOnMirror() const { return toolType() != Tool::Laser; }

    // Режимы резания читаются из инструмента, сохранённого вместе с gcp. Копий
    // в полях быть не должно: они не сериализуются, и у загруженной из проекта
    // УП regenerate() писал бы нулевые подачи и S0.
    double feedRate() const { return gcp.feedRate(); }
    double plungeRate() const { return gcp.plungeRate(); }
    int spindleSpeed() const { return gcp.spindleSpeed(); }
    int toolType() const { return gcp.toolType(); }
    QString strFeed() const { return u'F' + formatValue(feedRate()); }
    QString strPlungeFeed() const { return u'F' + formatValue(plungeRate()); }
    QString strSpindle() const { return u'S' + formatValue(spindleSpeed()); }

    // Холостой ли ход -- кривая [i][j] из gcp.toolPathss. Такую станок проходит
    // на рабочей подаче, но с выключенным лучом (разгон, перелёт через дырку,
    // переход между строками).
    virtual bool isIdle(size_t /*i*/, size_t /*j*/) const { return false; }

    // Имя, которое дал программе пользователь (текст поля Name в форме), без
    // суффикса инструмента. Отдельно от name_, потому что тот работает на две
    // ставки: до сохранения это метка в дереве, после save() -- путь на диске.
    // Опираться на name_ при поиске коллизий и при восстановлении формы нельзя.
    QString programName_;

    // Видимость файлов проекта на момент расчёта: id файла -> был ли видим.
    // Снимок, а не список использованных: восстановить надо ровно ту картину,
    // которая была перед нажатием Create, включая погашенные файлы.
    std::map<int32_t, bool> visibility_;

    // Текст правлен руками: lines_ главнее расчётного.
    bool textEdited_{};
    // От какого расчётного текста правили -- сумма без комментариев и имени. Пусто --
    // правили уже устаревший: такой не сойдётся ни с чем.
    QString textSum_;
    // Расчётный с тех пор другой: сменились сторона, ноль, пост, настройки.
    bool textStale_{};

public:
    File(Params&& newGcp)
        : gcp{std::move(newGcp)} {
        setSide(gcp.params[Params::FileSide]);
    }

    File() = default;
    ~File() override = default;

    std::vector<QString> gCodeText() const { return lines_; }
    const Tool& tool() const { return gcp.tool(); }
    const Params& params() const { return gcp; }
    // Есть из чего строить текст УП (инструмент с ненулевым диаметром).
    bool canGenerate() const { return !gcp.tools.empty() && gcp.tools.front().diameter() > 0.0; }

    const QString& programName() const { return programName_; }
    void setProgramName(const QString& name) { programName_ = name; }

    const std::map<int32_t, bool>& visibility() const { return visibility_; }
    void setVisibility(std::map<int32_t, bool> visibility) { visibility_ = std::move(visibility); }

    static QString getLastDir();
    static void setLastDir(QString dirPath);

    // Причина неудачи -- в saveError(). С неисправным постом УП не пишется вовсе:
    // в ней не было бы ни единиц, ни включения шпинделя. С ошибкой скрипта --
    // тоже: траектория оборвалась бы на полпути.
    // Устаревшую правку не пишет, пока не сказано anyway.
    bool save(const QString& name, bool anyway = false);
    const QString& saveError() const { return saveError_; }

    // Пересобрать lines_ (текст G-кода) из текущих параметров: стороны платы,
    // безопасной высоты, зазора, глубины подвода и т.п. Нужно вызывать сразу же,
    // как только один из этих параметров меняется у уже созданного файла —
    // иначе lines_ останется устаревшим до следующего явного "Save Toolpath".
    // Части текста: «сохранить всё в один файл» пишет шапку только у первого
    // файла, а концовку -- только у последнего.
    enum Section : unsigned {
        Header = 1,
        Body = 2,
        Footer = 4,
        All = Header | Body | Footer,
    };
    //
    // Правленный руками текст не трогает, а только сверяет: устарел ли.
    void regenerate(unsigned sections = All);

    // Правка текста руками, из окна просмотра. Хранится в проекте.
    bool isTextEdited() const { return textEdited_; }
    bool isTextStale() const { return textEdited_ && textStale_; }
    void setEditedText(const QString& text);
    void acceptEditedText(); // оставить правку при нынешних настройках
    void revertEditedText(); // вернуть расчётный
    // Почему последний regenerate() не дал годной УП; пусто -- всё в порядке.
    QString generationError() const;

    static void ensureDefaultScripts();

    // Из координат УП (того, что получит станок) в координаты платы на сцене:
    // обратное к цепочке вывода «зеркало нижней стороны, ноль, поправка
    // перекоса». Считается по нынешним настройкам -- текст УП пересобирается
    // при любой их смене, так что они те же, с какими он написан.
    QTransform boardFromMachine() const;

    // Расширение прокси для скрипта: объект, доступный как file.ext. Плагин
    // отдаёт сюда то, чего в общем прокси нет (Profile -- геометрию мостов).
    virtual QObject* createJsExtension(GcFileProxy& /*proxy*/, QJSEngine& /*engine*/) { return nullptr; }

    // Комментарий в диалекте текущего поста.
    static QString comment(const QString& text);
    // Итоговый текст файла (склейка строк, нумерация N по посту).
    static QString renderText(const std::vector<QString>& lines);

    FileTree::Node* node() override;

    // Сторона хранится ДВАЖДЫ: полем файла и параметром УП. Поле читают все, а
    // параметр переживает сохранение проекта -- из него сторону берёт
    // конструктор при загрузке. Разъехаться им нельзя: выбор в дереве иначе не
    // дожил бы до следующего открытия.
    void setSide(Side side) override;

protected:
    void startPath(const QPointF& point);
    void endPath();
    // Отверстия циклами станка; false -- пост их не пишет (Post::drill).
    bool drillCycle(const std::vector<QPointF>& points, const std::vector<double>& depths, bool fullRetract);
    bool arcTurns() const;

    std::vector<Geo::Polylines> mirrorAndOffsetCurves(const QPointF& offset);
    Geo::Polylines mirrorAndOffsetCurves(const QPointF& offset, Geo::Polylines paths_);


    enum {
        AlwaysG,
        AlwaysX,
        AlwaysY,
        AlwaysZ,
        AlwaysI,
        AlwaysJ,
        AlwaysR,
        AlwaysS,
        AlwaysF,

        SpaceG,
        SpaceX,
        SpaceY,
        SpaceZ,
        SpaceI,
        SpaceJ,
        SpaceR,
        SpaceS,
        SpaceF,

        Size
    };

    // У линейных строк (G0/G1) и у дуг (G2/G3) свой диалект: пост задаёт два
    // формата слов, formated() выбирает набор по слову G строки.
    enum FormatKind {
        Linear,
        Arc,
        KindCount
    };

    // Рабочее состояние генератора текста УП: пересобирается regenerate(),
    // в проект не пишется.
    [[= Serial::skip]] Geo::Polylines g0path_;
    [[= Serial::skip]] double z_{};

    static inline constexpr auto CMD_LIST = u"GXYZIJRSF"_sv;
    // Из них координатные -- те, что живут на сетке вывода (GCode::Units).
    static inline constexpr auto COORD_LIST = u"XYZIJR"_sv;

    std::vector<double> getDepths();
    // То же для чистового: на всю кромку шаг -- её длина (Tool::lenght),
    // шагами -- те же глубины, что у чернового.
    std::vector<double> getFinishDepths();
    std::vector<double> depthsBy(double pass) const; // поровну, шагом не больше pass
    std::vector<double> depthsTo(double depth) const; // то же до своей глубины, шагом фрезы
    std::vector<double> depthsBy(double pass, double to) const;

    [[= Serial::skip]] bool formatFlags[KindCount][Size]{};
    [[= Serial::skip]] Code gCode_ = GNull;
    [[= Serial::skip]] QString saveError_;
    [[= Serial::skip]] QString jsError_; // ошибка скрипта последнего regenerate()
    static void parseFormat(const QString& format, bool (&flags)[Size]);

    // Слово УП: буква и то, что за ней. Координатные несут с собой своё ЧИСЛО
    // в единицах вывода -- повтор подавляется по нему, а не по тексту: текст
    // это лишь запись числа, и решать по записи значит решать по округлению.
    struct Word {
        QString text;
        Units units{};
        bool numeric{};
        Word(QString text)
            : text{std::move(text)} { }
        Word(QChar letter, Units units)
            : text{letter + format(units)}
            , units{units}
            , numeric{true} { }
        operator const QString&() const { return text; }
    };

    // Последнее НАПИСАННОЕ значение каждого слова: у координатных числом, у
    // прочих (G, S, F -- там значение и есть текст) текстом.
    [[= Serial::skip]] Units lastUnits[SpaceG]{};
    [[= Serial::skip]] bool lastWritten[SpaceG]{};
    [[= Serial::skip]] QString lastValues[SpaceG];

    // idle -- холостой ход: те же строки, но с нулевой мощностью.
    std::vector<QString> savePath(const Geo::Polyline& srcCurve, double perimeter = {}, double depth = {}, bool idle = {});

    QString formated(const std::vector<Word>& data);
    // Что написано раньше, станок после чужих строк (циклов) помнит не так, как
    // мы: следующая строка пишется целиком.
    void forgetWritten();
    // Готовые слова из JS-скрипта. Координатные разбираются обратно в число
    // и печатаются заново -- чтобы вывод скрипта шёл по той же сетке и с тем
    // же подавлением повторов, что и вывод C++.
    QString formatedText(const std::vector<QString>& data);

    // Поправка перекоса осей станка (Skew::toMachine) на время regenerate() и
    // последняя точка ДО неё. Точка нужна потому, что поправка связывает X с Y:
    // строка, где задана одна ось, может сдвинуть обе.
    //
    // formated() и arcLines() пишут уже готовые, поправленные координаты.
    // Всё, что считано в координатах платы, идёт через boardLine(), а
    // траектории -- через savePath().
    [[= Serial::skip]] QTransform skew_;
    [[= Serial::skip]] QPointF logical_;
    // Строка УП по словам в координатах платы. Дуга, которую скрипт написал не
    // в диалекте поста или которая под поправкой дугой не остаётся, выходит
    // несколькими строками -- через перевод строки.
    QString boardLine(std::vector<Word> data);

    struct Coord {
        QChar c;
        Word operator()(double mm) const { return {c, toUnits(mm)}; }
        operator Word() const { return {c, Units{}}; }
    } static constexpr i{u'I'}, j{u'J'}, rad{u'R'}, x{u'X'}, y{u'Y'}, z{u'Z'};

    // Обороты шпинделя длиной не являются -- своя запись, не по сетке вывода.
    struct {
        QChar c;
        Word operator()(double val) const { return {c + formatValue(val)}; }
    } static constexpr speed{u'S'};

    QString g0();
    QString g1();
    QString g2();
    QString g3();
    void extracted(const Geo::Vertex& v);
    QString g(const Geo::Vertex& v);

    // QString i(double val) { return u'I' + format(val); }
    // QString j(double val) { return u'J' + format(val); }
    // QString x(double val) { return u'X' + format(val); }
    // QString y(double val) { return u'Y' + format(val); }
    // QString z(double val) { return u'Z' + format(val); }
    // QString speed(int val) { return u'S' + QString::number(val); }

    // Текст координаты -- ровно запись её числа: цифры до точки, значащие
    // после и ни одного хвостового нуля.
    static QString format(Units units);
    static QString format(double mm) { return format(toUnits(mm)); }

    // Число, длиной НЕ являющееся: подача (мм/мин), обороты. Сетка вывода
    // задана допуском геометрии, и к минутам с оборотами он отношения не
    // имеет -- у них своя запись, до трёх знаков без хвостовых нулей.
    static QString formatValue(double val);

    void updateEditMark(); // пометка в дереве
    // Собрать расчётный текст в lines_.
    void build(unsigned sections);
    // Сумма расчётного текста; lines_ остаётся как был.
    QString calculatedSum();
    // Идёт сборка для суммы: имя программы в шапке ни на что не влияет, а после
    // сохранения оно другое.
    [[= Serial::skip]] bool nameless_{};

    void initSave();
    void writeHeader();
    void addSourceInfo();
    void addInfo();
    void writeFooter();
    bool runJsScript(const QString& scriptPath);
    // Контекст для функций поста.
    Post::Context postContext();
    // Одна дуга в текущем диалекте (I/J, R или хордами). tail -- слова после
    // координат: подача, мощность.
    void arcLines(std::vector<QString>& lines, const Geo::Vertex& fr, const Geo::Vertex& to, const Geo::Arc& arc, double zFrom, double zTo, const std::vector<Word>& tail);

    // AbstractFile interfaces
    // initFrom не переопределяется: базовая реализация переносит ровно то, что
    // нужно при замене УП на месте (id, узел дерева, сторону, цвет, тип, трансформ),
    // а programName_ и visibility_ переносить как раз НЕЛЬЗЯ -- у нового файла они
    // уже свои, выставленные формой до замены.
    // FileTree::Node* node() override;

    /////////////////////////////////////////////////////////////

    void createGiDrill();
    void createGiLaser();
    // След инструмента для показа круглым пером: у вытянутого пятна лазера --
    // пути, размноженные вдоль него.
    Geo::Polylines cutTrace(const Geo::Polylines& paths) const;
    void createGiPocket();
    void createGiProfile();
    void createGiRaster();

public:
    // Кирпичи вида УП на сцене. Слои идут в порядке перечисления: сначала
    // подложка, потом пути врезка за врезкой, поверх -- холостые ходы.
    enum class Brick {
        Area,      // заливка выбранной области
        AreaTrace, // она же с обводкой в диаметр фрезы; области нет -- след путей
        Trace,     // след реза: пути пером в диаметр инструмента (пятно лазера)
        Paths,     // линии пути, врезка -- одним элементом
        PathsEach, // то же, но каждый путь выделяется сам
        Links,     // переходы на глубине между путями одной врезки
        Rapids,    // холостые ходы между врезками
        RapidsAll, // холостые ходы между всеми путями подряд
    };
    static QStringList brickNames();
    // Имена кирпичей через пробел; незнакомое имя -- nullopt.
    static std::optional<std::vector<Brick>> bricks(QStringView view);

protected:
    void createGiFrom(std::span<const Brick> view);
    void createGiFrom(std::initializer_list<Brick> view) { createGiFrom(std::span{view.begin(), view.size()}); }
};

} // namespace GCode
