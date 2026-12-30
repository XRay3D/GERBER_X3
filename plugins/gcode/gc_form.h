/********************************************************************************4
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

#include "ggcore_export.h"

#include "depthform.h"
#include "gc_formparams.h"
#include "gcode.h"

#include <QButtonGroup>
#include <QtWidgets>
#include <thread>

class MySettings;

namespace GCode {

class File;
class OptionsView;

class GGCORE_EXPORT Form : public QWidget {
    Q_OBJECT

public:
    explicit Form(Plugin* plugin, Creator* tpc);
    ~Form() override;

    // Заполнить форму параметрами уже созданной УП и вернуть сцену в то
    // состояние, из которого её считали. Базовая реализация делает всё, что
    // живёт в самой базе: имя, глубину, сторону, выделение и видимость.
    // Плагину остаётся восстановить только свои виджеты -- инструмент,
    // переключатели, галочки, -- вызвав сначала эту.
    virtual void editFile(File* file);

    Creator* creator() const { return creator_; }

    void setCreator(Creator* newCreator);

    // Команда сценария этой обработки (Cli::Command): параметры и запуск.
    // Форма при этом стоит в доке, как у человека: параметры ложатся в её поля,
    // а незаданные -- в стандартные значения, что бы ни считали перед этим.
    const FormParams& commandParams();
    void runCommand(const Cli::Values& values);
    // Кнопка «Create»: при глубине «Авто» -- по прогону на каждую глубину
    // выделенного, иначе один.
    void create();
    bool isBusy() const { return busy(); }

signals:
    void createToolpath(Params* gcp);

protected:
    virtual void fileHandler(File* file);
    void updateButtonIconSize() {
        for(auto* button: findChildren<QPushButton*>())
            button->setIconSize({16, 16});
    }
    void addUsedGi(class ::Gi::Item* gi);
    // Глубина элемента, мкм: столько знаков и у поля. Ноль -- глубины нет.
    static int64_t depthOf(const class ::Gi::Item* gi);
    // Глубина выделенного -- в поле «Глубина», пока выбрано «Авто».
    virtual void updateAutoDepth();
    // Глубины «Авто» форма раздаёт сама, строкам своей таблицы, а не выделенному.
    virtual bool ownDepths() const { return false; }
    // Сказать пользователю после расчёта, а из сценария -- в вывод.
    void warn(const QStringList& notes);
    // Выделенное на сцене в порядке файлов и элементов. Сцена отдаёт его как
    // придётся, а ход линии, сшитой из кусков, зависит от того, кто первый.
    static std::vector<class ::Gi::Item*> selectedItems();

    // Чистовой проход -- группа с галкой под полями обработки. Плагин, у
    // которого есть стенки, показывает её в конструкторе и рядом со своими
    // настройками читает и пишет её.
    void showFinishing(bool on) { grbxFinish->setVisible(on); }
    void readFinishing(MySettings& settings);
    void writeFinishing(MySettings& settings) const;
    // Диаметр фрезы чистового на нынешней глубине; ноль -- чистового быть не
    // может (лазер, обход «Поверху»). После смены того, от чего он зависит,
    // плагин зовёт updateFinishing.
    virtual double finishDiameter() const { return 0.0; }
    void updateFinishing();
    bool finishing() const;
    void setFinishing(Params& params) const;
    QWidget* widget() const { return ctrWidget; }

    // Вставки сценария в цепочку этой обработки: scripts/hooks/<обработка>.js
    // (см. gc_steps_js.h). Плагину делать ничего не надо: база показывает строку
    // с именем файла и дерево объявленных им параметров, помнит их значения и
    // кладёт в параметры УП. Нет файла -- нет и строки.
    QString hookFile() const;
    void refreshHook();

    // Уже существующая в проекте УП с таким именем программы, кроме exceptId.
    File* findProgram(const QString& programName, int32_t exceptId = -1) const;
    // Все УП с таким именем программы. Их может быть несколько: многоинструментные
    // плагины (PocketOffset) делают из одного запуска по файлу на инструмент.
    std::vector<int32_t> programIds(const QString& programName) const;
    // "Profile" -> "Profile (2)"; хвостовой номер наращивается, а не вкладывается.
    QString uniqueProgramName(QString name) const;
    // Спрашивает пользователя про коллизию имени и переименование при правке.
    // Возвращает false, если тот отказался считать вовсе.
    bool resolveFileName();
    // УП с этими id правлены руками, и правка пропадёт: спросить. false -- отказ.
    bool dropEdits(const std::vector<int32_t>& ids);
    // Имя по умолчанию для выбранных настроек. У правящейся УП заменяет только
    // прежнее имя по умолчанию: данное пользователем остаётся.
    void setDefaultName(const QString& name);
    // Подстановки в шаблон имени файла fileNameFormat_, кроме {name}.
    using NameVars = std::initializer_list<std::pair<QStringView, QString>>;
    // Положить в проект УП, которую плагин собрал сам, без Creator (Drill,
    // Thread). Имя программы -- из поля «Имя», имя файла -- по шаблону
    // fileNameFormat_. reuseId -- файл, созданный этим же показом формы под
    // тот же ключ: повторный Create заменяет его. Иначе при правке файл
    // встаёт на место правящейся УП, если прогон его ещё не занял (editTaken).
    // Возвращает id файла в проекте.
    int32_t placeFile(File* gcode, NameVars vars, int32_t reuseId, bool editTaken);
    // Вернуть сцену в состояние, из которого УП считали: видимость файлов по
    // снимку и выделение исходных элементов по Params::GrItems.
    void restoreContext(File* file);
    // Режим правки существующей УП. Меняет заодно надпись на кнопке -- иначе
    // «Create» врёт: файл будет перезаписан, а не создан.
    void setEditMode(bool on);
    // Конец прогона: убрать прежние УП, на место которых новых не пришло, и
    // собрать многофайловую программу в подпапку.
    void finishRun();

    // QObject interface
    void timerEvent(QTimerEvent* event) override;
    // QWidget interface
    void showEvent(QShowEvent* event) override;
    // Form interface
    virtual void computePaths() = 0;
    // Имя новой УП по текущим настройкам формы: обязано звать setDefaultName().
    // Плагин зовёт его сам на каждую смену настроек, от которых зависит имя;
    // база -- при показе формы, если имени по умолчанию ещё нет.
    virtual void updateName() = 0;

    // Поля обработки для сценария, в порядке, в котором их надо заполнять:
    // инструмент раньше полей, чьи пределы от него зависят. Глубину и имя
    // добавляет база.
    virtual FormParams ownParams() = 0;
    // Наименьшая глубина в команде. Ноль -- там, где глубина не рез, а уровень:
    // сценарий сам решает, как её понимать (фаска на кромке у поверхности платы).
    virtual double minDepth() const { return 0.001; }
    FormParams finishParams(); // чистовой проход: finish, allowance, finish-mode
    // Поля заполнены: довести форму до состояния, в котором жмут «Create».
    virtual void applyParams(const Cli::Values& /*values*/) { }
    // Идёт расчёт или за ним стоят ещё (очередь инструментов сверловки).
    virtual bool busy() const { return computing_ || !jobs_.empty(); }
    // Что сказать, если обрабатывать оказалось нечего.
    virtual QString emptyMessage() const;

    const Params& getNewGcpWithGi();

    Direction direction = Climb;
    SideOfMilling side = Outer;
    UsedItems usedItems_;
    Side boardSide = Top;

    // Снимок видимости файлов проекта на момент нажатия Create. Уезжает в
    // созданную УП, чтобы её открытие на правку вернуло ту же картину.
    std::map<int32_t, bool> visibility_;

    // УП, которые текущий прогон должен заменить собой. Список, а не один id:
    // один запуск может дать несколько файлов, и прежних могло быть другое
    // число. Лишние удаляются в конце прогона, недостающие просто добавляются.
    std::vector<int32_t> replacedIds_;

    QString fileName_;
    // Шаблон имени файла для placeFile: программа одна, а файлов в ней по
    // одному на инструмент. {name} -- имя программы, прочее даёт плагин.
    QString fileNameFormat_{u"{name}_{tool}"_s};
    QString defaultName_; // последнее из setDefaultName
    QString autoName_;    // в которое правящаяся УП переименовалась сама

    QString trOutside{tr("Outside")};
    QString trDepth{tr("Depth:")};
    QString trTool{tr("Tool:")};

    bool editMode_{};
    int fileId{-1};

    int fileCount{1};
    bool fileMade_{}; // текущий прогон уже дал хотя бы один файл
    Plugin* const plugin;

    DepthForm* dsbxDepth;
    // QLabel* label;
    QLineEdit* leName;
    QPushButton* pbClose;
    QPushButton* pbCreate;
    QWidget* content;
    QGroupBox* grbxFinish;
    QGridLayout* grid;
    Params gcp;

private:
    Creator* creator_{nullptr};

    class DoubleSpinBox* dsbxAllowance;
    QComboBox* cbxFinishMode;
    double finishDiameter_{};  // для которого поле припуска уже подобрано
    bool finishStale_{true};   // инструмент меняли при «Авто» без глубины
    void onDepthChanged();

    void createFinishing();

    QWidget* hookBox;
    QLabel* lblHook;
    OptionsView* hookOptions;
    QFileSystemWatcher* hookWatcher_{}; // до aboutToQuit: форма переживает программу
    QString hookShown_; // файл, чьи параметры сейчас в дереве
    bool hooksOff_{};   // команда сценария просила считать без вставок
    void createHook();
    void saveHookValues() const;
    void applyHook(Params& params);

    // Очередь прогонов «Авто». Параметры всех глубин собраны сразу, в момент
    // нажатия: выделение и поля формы за время счёта могут поменяться.
    struct Job {
        Params params;
        int files;     // сколько файлов ждать (fileCount)
        QString depth; // глубина текстом, если их несколько
    };
    std::vector<Job> jobs_;
    bool collecting_{};   // computePaths зовут только за параметрами
    int64_t onlyDepth_{}; // брать элементы этой глубины; ноль -- все
    QString runDepth_;    // Job::depth текущего прогона
    QStringList notes_;   // что сказать, когда очередь кончится
    QTimer depthTimer_;

    void nextJob();
    void launch(Params&& params);
    void showNotes();

    FormParams commandParams_;
    bool allowErrors_{};    // считать и там, куда инструмент не вошёл
    QString emptyRun_;      // прогону нечего было обрабатывать

    QDialogButtonBox* errBtnBox;
    class TableView* errTable;

    QWidget* ctrWidget;
    QWidget* errWidget;

    void errContinue();
    void errBreak();

    void cancel();
    void errorHandler(int = 0);

    void startProgress();
    void stopProgress();
    // Форма на время счёта и обратно.
    void setComputing(bool on);

    // Номер текущего прогона. Расчёт узнаёт об отмене не мгновенно, и всё, что
    // он успеет прислать следом, приходит очередью уже после -- возможно, когда
    // запущен следующий прогон. Файлы с чужим номером форма выбрасывает;
    // отмена просто сдвигает номер.
    quint64 runId_{};
    bool computing_{};
    // Кнопку запуска плагины гасят по своим условиям -- на время счёта она
    // нужна включённой (это «Cancel»), потом состояние возвращается.
    bool createEnabled_{true};

    // Расчёт идёт ОТДЕЛЬНЫМ потоком, и иначе нельзя: считает он секунды и
    // минуты, а прогрессбар с отменой -- обычные виджеты, и живут они ровно
    // тем, что GUI-поток свободен. Прямой вызов (он тут и был) не только
    // морозил окно на всё время счёта, но и намертво вешал программу на
    // найденных ошибках: Creator::isContinueCalc ждёт ответа «Continue/Break»
    // на условной переменной, а нажать было некому.
    //
    // jthread выбран за то, ради чего он и сделан: у него есть стоп-токен --
    // тот самый, которым отменяются вычисления Geo, -- а деструктор сам
    // просит остановиться и дожидается. Отдельный QThread ради этого не
    // нужен: Creator ничьих сигналов не ПРИНИМАЕТ, а его собственные Qt
    // доставит в GUI-поток очередью, откуда бы их ни послали.
    //
    // Сцены и дерева проекта расчёт не касается вовсе -- готовый File уезжает
    // в GUI-поток сигналом fileReady, и уже там ему строят Gi и добавляют в
    // проект.
    std::jthread worker;

    // Запустить расчёт (слот сигнала createToolpath) и дождаться его конца.
    void startCompute(Params* gcp);
    void stopWorker();

    class QProgressBar* progressBar;
    int progressTimerId{};
};

} // namespace GCode
