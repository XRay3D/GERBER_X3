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
#include "gc_file.h"
#include "jsdebugger.h"

#include <meta>
#include "gc_steps_js.h"
#include "gc_jsproxy.h"
#include "gc_node.h"
#include "gc_plugin.h"
#include "gc_programdialog.h"
#include "gc_simdialog.h"

#include "app.h"
#include "gi.h"
#include "gi_datasolid.h"
#include "gi_dbg.h"
#include "gi_drill.h"
#include "gi_gcpath.h"
#include "gi_point.h"
#include "math.h"
#include "paths.h"
#include "plugintypes.h"
#include "project.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QThread>
#include <algorithm>
#include <array>

#undef emit
#include <execution>
#define emit

namespace GCode {

void regenerateGCodeFiles() {
    // r::for_each(App::project().files<File>(), &File::regenerate);
    auto files = App::project().files<File>();
    std::for_each( // std::execution::par_unseq,
        files.begin(), files.end(),
        [](File* f) { f->regenerate(); });
}

// Каталог сохранения УП. Не inline static в классе: заголовок подключают
// программа и плагины, и каждый модуль заводил бы свою копию -- на Windows
// отдельную. Пользуется ими только этот файл.
namespace {
QString lastDir;
bool redirected{};
} // namespace

QString File::getLastDir() {
    if(App::gcSettings().sameFolder() && !redirected)
        lastDir = QFileInfo(App::project().name()).absolutePath();
    else if(lastDir.isEmpty()) {
        QSettings settings;
        lastDir = settings.value(u"LastGCodeDir"_s).toString();
        if(lastDir.isEmpty())
            lastDir = QFileInfo(App::project().name()).absolutePath();
        settings.setValue(u"LastGCodeDir"_s, lastDir);
    }
    // Копия со слешем: lastDir хранится без него, иначе слеши копились бы с
    // каждым вызовом, а сравнение в setLastDir всегда давало бы «изменилось».
    return lastDir + u'/';
}

// Текст ошибки: и в журнал, и в саму УП (regenerate пишет его комментарием).
static QString jsErrorText(const QJSValue& err, const QString& path) {
    return QFileInfo{path}.fileName() + u':' + QString::number(err.property(u"lineNumber"_s).toInt())
        + u": "_s + err.toString();
}

static bool jsEvalFile(QJSEngine& engine, const QString& path, QString& error) {
    QFile f{path};
    if(!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        error = u"cannot open "_s + path;
        qWarning() << "GCode JS:" << error;
        return false;
    }
    auto result = engine.evaluate(QString::fromUtf8(f.readAll()), path);
    if(result.isError()) {
        error = jsErrorText(result, path);
        qWarning() << "GCode JS error:" << error;
        return false;
    }
    return true;
}

bool File::runJsScript(const QString& scriptPath) {
    QJSEngine engine;
    engine.installExtensions(QJSEngine::ConsoleExtension);
    JsDebugger::attach(engine);
    GcFileProxy proxy{this, &engine};
    // Объекты живут на стеке C++: сборщику движка их не отдавать.
    QJSEngine::setObjectOwnership(&proxy, QJSEngine::CppOwnership);
    auto proxyVal = engine.newQObject(&proxy);

    // Load common_gcode.js from the same directory before the plugin script
    const QString commonPath = QFileInfo{scriptPath}.dir().filePath(u"common_gcode.js"_s);
    if(QFile::exists(commonPath) && !jsEvalFile(engine, commonPath, jsError_))
        return false;

    if(!jsEvalFile(engine, scriptPath, jsError_))
        return false;

    auto generateFn = engine.globalObject().property(u"generate"_s);
    if(!generateFn.isCallable()) {
        jsError_ = QFileInfo{scriptPath}.fileName() + u": has no generate() function"_s;
        qWarning() << "GCode JS:" << jsError_;
        return false;
    }

    std::unique_ptr<QObject> ext{createJsExtension(proxy, engine)};
    if(ext) {
        QJSEngine::setObjectOwnership(ext.get(), QJSEngine::CppOwnership);
        proxyVal.setProperty(u"ext"_s, engine.newQObject(ext.get()));
    }

    auto callResult = generateFn.call({proxyVal});
    if(callResult.isError()) {
        jsError_ = jsErrorText(callResult, scriptPath);
        qWarning() << "GCode JS generate() error:" << jsError_;
        return false;
    }

    jsError_.clear();
    return true;
}

void File::ensureDefaultScripts() {
    static bool done = false;
    if(done) return;
    done = true;

    // Скрипты плагинов -- в scripts/, посты -- в scripts/posts/.
    const QString scriptsDirPath = Paths::scripts();
    Paths::extractScripts(u":/gcode/scripts"_s, scriptsDirPath);
    Paths::extractScripts(u":/gcode/scripts/posts"_s, Post::postsDir());
    // Вставки в расчёт путей: описание и примеры. Сами вставки кладёт пользователь.
    Paths::extractScripts(u":/gcode/scripts/hooks"_s, hooksDir());
    Paths::extractScripts(u":/gcode/scripts/hooks/examples"_s, hooksDir() + u"/examples"_s);
    // Сценарии программной обработки: описание и примеры.
    Paths::extractScripts(u":/gcode/scripts/toolpaths"_s, toolpathsDir());

    // Set default script path for plugins that have no configured script
    for(auto& [type, ptr]: App::gCodePlugins()) {
        const QString gcName = ptr->gcName();
        if(gcName.isEmpty()) continue;
        if(App::gcSettings().scriptPaths_.value(gcName).isEmpty()) {
            const QString defaultPath = scriptsDirPath + u'/' + gcName.toLower() + u".js"_s;
            if(QFile::exists(defaultPath))
                App::gcSettings().scriptPaths_[gcName] = defaultPath;
        }
    }
}

void File::setLastDir(QString dirPath) {
    dirPath = QFileInfo(dirPath).absolutePath();
    if(App::gcSettings().sameFolder() && !redirected) {
        redirected = QFileInfo(App::project().name()).absolutePath() != dirPath;
        if(!redirected)
            return;
    }
    if(lastDir != dirPath) {
        lastDir = dirPath;
        QSettings settings;
        settings.setValue(u"LastGCodeDir"_s, lastDir);
    }
}

void File::setSide(Side side) {
    AbstractFile::setSide(side);
    gcp.params[Params::FileSide].setValue(side);
}

void File::build(unsigned sections) {
    App::gcSettings().post().clearCallError();
    jsError_.clear();
    initSave();
    if(sections & Header) writeHeader();
    addInfo();

    if(sections & Body) {
        auto* plugin = App::gCodePlugin(type());
        const QString scriptPath = plugin ? App::gcSettings().scriptPath(plugin->gcName()) : QString{};
        // Генерация -- только скриптом. Фолбэка нет: ошибка видна в самой УП
        // и в журнале, а не маскируется другим генератором.
        if(!plugin) {
            // файл без плагина (отладочный) -- текста не имеет
        } else if(scriptPath.isEmpty() || !QFile::exists(scriptPath)) {
            qCritical() << "GCode: no script for" << plugin->gcName() << scriptPath;
            jsError_ = u"no G-code script for "_s + plugin->gcName();
        } else if(!runJsScript(scriptPath)) {
            qCritical() << "GCode: script failed" << scriptPath << jsError_;
        }
    }

    // Оборванную на полпути траекторию не показываем и не отдаём в буфер
    // обмена: вместо всей УП -- одна строка с причиной.
    if(!jsError_.isEmpty())
        lines_ = {comment(u"ERROR: "_s + jsError_)};
    else if(sections & Footer)
        writeFooter();

    if(const QString error = App::gcSettings().post().error(); !error.isEmpty())
        lines_.emplace(lines_.begin(), comment(u"ERROR: post-processor "_s + error));

    std::erase_if(lines_, std::bind(&QString::isEmpty, _1)); // remove epty lines
}

namespace {

// Сумма того, что исполнит станок: без комментариев.
QString textSum(const std::vector<QString>& lines, const Post& post) {
    QCryptographicHash hash{QCryptographicHash::Md5};
    for(const QString& line: lines) {
        if(post.isComment(line)) continue;
        hash.addData(line.toUtf8());
        hash.addData("\n");
    }
    return QString::fromLatin1(hash.result().toHex());
}

} // namespace

QString File::calculatedSum() {
    auto lines = std::exchange(lines_, {});
    nameless_ = true;
    build(All);
    nameless_ = false;
    const QString sum = generationError().isEmpty() ? textSum(lines_, App::gcSettings().post()) : QString{};
    lines_ = std::move(lines);
    return sum;
}

void File::updateEditMark() {
    if(node_ && QThread::isMainThread()) App::fileModel().updateNode(node_);
}

void File::setEditedText(const QString& text) {
    const bool first = !textEdited_;
    if(first) {
        // Открытый проект держит текст, собранный при прежних настройках: сверяем
        // его с нынешним, иначе устаревшая правка сошла бы за свежую.
        const auto shown = std::exchange(lines_, {});
        build(All);
        const Post& post = App::gcSettings().post();
        const bool fresh = textSum(shown, post) == textSum(lines_, post);
        textSum_ = fresh ? calculatedSum() : QString{};
        textEdited_ = true;
        textStale_ = textSum_.isEmpty();
    }
    lines_ = text.split(u'\n') | r::to<std::vector>();
    while(!lines_.empty() && lines_.back().isEmpty()) lines_.pop_back();
    if(first) updateEditMark();
    App::project().setChanged();
    SimDialog::projectChanged();
}

void File::acceptEditedText() {
    if(!textEdited_) return;
    textSum_ = calculatedSum();
    textStale_ = textSum_.isEmpty();
    updateEditMark();
    App::project().setChanged();
}

void File::revertEditedText() {
    if(!textEdited_) return;
    textEdited_ = textStale_ = false;
    textSum_.clear();
    regenerate();
    updateEditMark();
    App::project().setChanged();
}

void File::regenerate(unsigned sections) {
    if(textEdited_) {
        const QString sum = calculatedSum();
        if(const bool stale = textSum_.isEmpty() || sum != textSum_; std::exchange(textStale_, stale) != stale) updateEditMark();
    } else {
        build(sections);
    }

    // QClipboard -- объект GUI-потока.
    if(sections == All && QThread::isMainThread())
        qApp->clipboard()->setText(lines_
            | v::filter([post = &App::gcSettings().post()](QString& str) { return !post->isComment(str); })
            | v::join_with(u'\n')
            | r::to<QString>());

    // Открытые окна просмотра -- отсюда: раньше текста ещё нет.
    if(sections == All && QThread::isMainThread()) {
        Dialog::programChanged(*this);
        SimDialog::projectChanged();
    }
}

QString File::generationError() const {
    if(!jsError_.isEmpty())
        return QObject::tr("Error in the G-code script:") + u'\n' + jsError_;
    if(const QString error = App::gcSettings().post().error(); !error.isEmpty())
        return QObject::tr("Error in the post-processor script:") + u'\n' + error;
    return {};
}

bool File::save(const QString& name, bool anyway) {
    saveError_.clear();
    if(name.isEmpty()) return false;

    regenerate();
    if(isTextStale()) { // расчётный текст здесь ни при чём, и ошибки его скриптов -- тоже
        if(!anyway) saveError_ = QObject::tr("The program was edited by hand, and the calculated text has changed since then: the edit is outdated");
    } else {
        saveError_ = generationError();
    }
    if(!saveError_.isEmpty()) {
        qWarning() << "GCode save refused:" << saveError_;
        return false;
    }

    // QSaveFile: при сбое записи прежний файл на диске цел, а имя и каталог
    // в проекте меняются только после успешной записи.
    QSaveFile file{name};
    if(!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        saveError_ = file.errorString();
        return false;
    }
    {
        QTextStream out{&file};
        out.setEncoding(QStringConverter::Utf8);
        out << renderText(lines_);
        out.flush();
        if(out.status() != QTextStream::Ok) {
            saveError_ = file.errorString();
            file.cancelWriting();
            return false;
        }
    }
    if(!file.commit()) {
        saveError_ = file.errorString();
        return false;
    }
    setLastDir(name);
    name_ = name;
    return true;
}

QString File::comment(const QString& text) { return App::gcSettings().post().comment(text); }

QString File::renderText(const std::vector<QString>& lines) { return App::gcSettings().post().renderText(lines); }

Post::Context File::postContext() {
    Post& post = App::gcSettings().post();
    Post::Context ctx;
    ctx.laser = toolType() == Tool::Laser;
    ctx.name = nameless_ ? u"program"_s : shortName();
    ctx.programName = nameless_ ? QString{} : programName_;
    ctx.spindleSpeed = spindleSpeed();
    ctx.feedRate = feedRate();
    ctx.plungeRate = plungeRate();
    QJsonObject json;
    gcp.tool().write(json);
    ctx.tool = post.engine().toScriptValue(json.toVariantMap());
    ctx.properties = GcFileProxy::propertiesValue(post.engine());
    return ctx;
}

void File::parseFormat(const QString& format, bool (&flags)[Size]) {
    for(size_t i{}; i < CMD_LIST.size(); ++i) {
        const int index = format.indexOf(CMD_LIST[i], 0, Qt::CaseInsensitive);
        if(index != -1) {
            if(index + 1 < format.size())
                flags[i + AlwaysG] = format[index + 1] == u'+';
            if(index + 2 < format.size())
                flags[i + SpaceG] = format[index + 2] == u' ';
        }
    }
}

void File::initSave() {
    lines_.clear();

    for(auto& kind: formatFlags)
        for(bool& fl: kind)
            fl = false;

    Post& post = App::gcSettings().post();
    const bool laser = gcp.tool().type() == Tool::Laser;
    parseFormat(post.formatLinear(laser), formatFlags[Linear]);
    parseFormat(post.formatArc(laser), formatFlags[Arc]);

    forgetWritten();
    gCode_ = GNull;

    skew_ = App::gcSettings().skew(laser).toMachine();
    logical_ = {};
}

void File::forgetWritten() {
    for(QString& str: lastValues)
        str.clear();
    for(bool& written: lastWritten)
        written = false;
}

void File::writeHeader() {
    Post& post = App::gcSettings().post();
    lines_.append_range(post.header(postContext()));
    if(toolType() == Tool::Laser)
        lines_.emplace_back(formated({g0(), z(0)})); // Z0 for visible in Candle
    else
        lines_.emplace_back(formated({g0(), z(App::project().safeZ())})); // HomeZ
}

// Из чего посчитана программа: по строке на исходный файл с числом взятых из
// него элементов. Ключ UsedItems -- пара {id файла, тип элементов}, поэтому один
// и тот же файл может дать несколько строк, если брали из разных его слоёв.
void File::addSourceInfo() {
    auto it = gcp.params.find(Params::GrItems);
    if(it == gcp.params.end()) return;

    for(auto&& [key, ids]: it->second.value<UsedItems>()) {
        if(key.empty()) continue;
        // Файл мог быть удалён уже после расчёта: addInfo() зовётся при каждом
        // regenerate(), в том числе после перезагрузки проекта.
        auto* source = App::project().file(key.front());
        lines_.emplace_back(comment(QObject::tr("\t         Source: %1 [%2]")
                .arg(source ? source->shortName() : QObject::tr("#%1 (deleted)").arg(key.front()))
                .arg(ids.size())));
    }
}

void File::addInfo() {
    const static auto side_{QObject::tr("Top|Bottom").split(u'|')};
    if(App::gcSettings().info()) {
        lines_.emplace_back(comment(QObject::tr("\t           Name: %1").arg(shortName())));
        if(!programName_.isEmpty())
            lines_.emplace_back(comment(QObject::tr("\t        Program: %1").arg(programName_)));
        addSourceInfo();
        lines_.emplace_back(comment(QObject::tr("\t           Tool: %1").arg(gcp.tool().name())));
        lines_.emplace_back(comment(QObject::tr("\t  Tool Stepover: %1").arg(gcp.tool().stepover())));
        lines_.emplace_back(comment(QObject::tr("\t Feed Rate mm/s: %1").arg(gcp.tool().feedRate_mmPerSec())));
        lines_.emplace_back(comment(QObject::tr("\tTool Pass Depth: %1").arg(gcp.tool().passDepth())));
        lines_.emplace_back(comment(QObject::tr("\t          Depth: %1").arg(gcp.getDepth())));
        lines_.emplace_back(comment(QObject::tr("\t           Side: %1").arg(side_[side()])));
        if(!skew_.isIdentity())
            lines_.emplace_back(comment(QObject::tr("\t      Axes angle: %1° (compensated)")
                    .arg(90.0 - App::gcSettings().skew(toolType() == Tool::Laser).angle(), 0, 'f', 3)));
    }
}

void File::writeFooter() {
    Post& post = App::gcSettings().post();
    const Post::Context ctx = postContext();
    if(toolType() == Tool::Laser) {
        lines_.emplace_back(post.laserOff(ctx));
        QPointF home(App::home().pos() - App::zero().pos());
        lines_.emplace_back(boardLine({g0(), x(home.x()), y(home.y())})); // HomeXY
    } else {
        lines_.emplace_back(formated({g0(), z(App::project().safeZ())})); // HomeZ
        // QPointF home(App::home().pos() - App::zero().pos()); // FIXME
        // lines_.emplace_back(formated({g0(), x(home.x()), y(home.y())})); // HomeXY
    }
    lines_.append_range(post.footer(ctx));
}

FileTree::Node* File::node() { return node_ ? node_ : node_ = new Node{this}; }

void File::startPath(const QPointF& point) {
    if(toolType() == Tool::Laser) {
        lines_.emplace_back(boardLine({g0(), x(point.x()), y(point.y()), speed(0)})); // start xy
        // gCodeText_.push_back(formated({ g1(), strSpindle() }));
    } else {
        lines_.emplace_back(boardLine({g0(), x(point.x()), y(point.y()), strSpindle()})); // start xy
        lines_.emplace_back(formated({g0(), z(App::project().plunge())}));             // start plunge
        lines_.emplace_back(formated({g1(), z(z_ = 0), strPlungeFeed()}));               // start z0 surface
        // lastValues[AlwaysF].clear();
    }
}

void File::endPath() {
    if(toolType() == Tool::Laser) {
        //
    } else {
        lines_.emplace_back(formated({g0(), z(App::project().clearence())}));
    }
}

bool File::drillCycle(const std::vector<QPointF>& points, const std::vector<double>& depths, bool fullRetract) {
    if(points.empty() || depths.empty()) return false;
    Post::Holes holes;
    holes.points.reserve(points.size());
    for(const QPointF& point: points) {
        const QPointF at = skew_.map(point);
        holes.points.emplace_back(format(at.x()), format(at.y()));
    }
    for(const double depth: depths) holes.depths << format(depth);
    holes.retract = format(App::project().plunge());
    holes.peck = format(std::abs(depths.front()));
    holes.feed = formatValue(plungeRate());
    holes.fullRetract = fullRetract;
    const QStringList lines = App::gcSettings().post().drill(postContext(), holes);
    if(lines.isEmpty()) return false;

    // Высота, с которой начат цикл, -- та, на которой станок ходит между
    // отверстиями: быстро к первому на безопасной и вниз до зазора.
    lines_.emplace_back(boardLine({g0(), x(points.front().x()), y(points.front().y()), strSpindle()}));
    lines_.emplace_back(formated({g0(), z(App::project().clearence())}));
    lines_.append_range(lines);
    logical_ = points.back();
    forgetWritten();
    return true;
}

bool File::arcTurns() const {
    const Post& post = App::gcSettings().post();
    return post.helix() == Post::Helix::Turns && post.arcs() == Post::Arcs::IJ && skew_.isIdentity();
}

std::vector<Geo::Polylines> File::mirrorAndOffsetCurves(const QPointF& offset) {
    std::vector<Geo::Polylines> curvess;
    curvess.reserve(gcp.toolPathss.size());
    for(const Geo::Polylines& curves: gcp.toolPathss)
        curvess.emplace_back(mirrorAndOffsetCurves(offset, curves));
    return curvess;
}

Geo::Polylines File::mirrorAndOffsetCurves(const QPointF& offset, Geo::Polylines curves) {
    if(curves.empty()) curves = gcp.toolPathss.front(); // FIXME wtf

    Geo::translate(curves, offset /*- App::zero().pos()*/);

    if(side_ == Bottom) {
        const double k = Gi::Pin::minX() + Gi::Pin::maxX();
        if(reverseOnMirror()) r::for_each(curves, &Geo::Polyline::reverse);
        for(Geo::Vertex& v: v::join(curves)) {
            v.rx() = -v.x() + k;
            v.bulge = -v.bulge; // зеркало разворачивает обход дуги
        }
    }

    Geo::translate(curves, -App::zero().pos());

    return curves;
}

QTransform File::boardFromMachine() const {
    const bool laser = !gcp.tools.empty() && gcp.tool().type() == Tool::Laser;
    const QPointF zero = App::zero().pos();
    QTransform board = App::gcSettings().skew(laser).toMachine().inverted() * QTransform::fromTranslate(zero.x(), zero.y());
    if(side_ == Bottom) board *= QTransform{-1.0, 0.0, 0.0, 1.0, Gi::Pin::minX() + Gi::Pin::maxX(), 0.0};
    return board;
}

std::vector<double> File::getDepths() { return depthsBy(gcp.tool().passDepth()); }

std::vector<double> File::getFinishDepths() {
    return gcp.finishPass() == Params::FullFlute ? depthsBy(gcp.tool().lenght()) : getDepths();
}

std::vector<double> File::depthsBy(double pass) const { return depthsBy(pass, gcp.getDepth()); }

std::vector<double> File::depthsTo(double depth) const { return depthsBy(gcp.tool().passDepth(), depth); }

std::vector<double> File::depthsBy(double pass, double to) const {
    // Заточка сверла входит в глубину ДО деления на проходы: иначе последний
    // проход выходил бы глубже шага на её длину.
    const auto gDepth{to + gcp.tool().getDepth()};
    // pass <= 0 -- проход один (иначе ceil(gDepth / 0) -> int(inf), UB).
    if(pass <= 0.0 || gDepth < pass || qFuzzyCompare(gDepth, pass))
        return {-gDepth};

    const int count = static_cast<int>(ceil(gDepth / pass));
    const double depth = gDepth / count;
    std::vector<double> depths(count);
    for(int i{}; i < count; ++i)
        depths[i] = (i + 1) * -depth;
    depths.back() = -gDepth;
    return depths;
}

std::vector<QString> File::savePath(const Geo::Polyline& srcCurve, double perimeter, double depth, bool idle) {
    std::vector<QString> lines;
    lines.reserve(srcCurve.size());
    const Word power = idle ? speed(0) : Word{strSpindle()};

    // Дуга, разрезанная на куски, -- по-прежнему одна дуга, и станку она
    // говорится одной строкой. Geo лечит контуры у себя (Geo::heal в
    // toPolyline), но путь до вывода идёт не только оттуда: его перебирают и
    // складывают плагины, зеркалят по стороне платы, сдвигают по тайлам. Здесь
    // последняя точка перед станком -- тут и проверяем. Ход туда и обратно
    // остаётся: в пути фрезы он может быть задуман.
    Geo::Polyline curve = srcCurve;
    Geo::heal(curve, {.spikes = false});
    // На сетке вывода, как и точки скриптов: иначе дуга «в ту же точку» после
    // этого пути оказалась бы не полным кругом, а обрывком.
    const QPointF finish = curve.closed ? curve.front() : curve.back();
    logical_ = {fromUnits(toUnits(finish.x())), fromUnits(toUnits(finish.y()))};
    // Дальше -- координаты станка. Поправка дугу дугой не оставляет: овал
    // собирается из нескольких (Geo::mapped), и пишутся они так же, как любые.
    Geo::transform(curve, skew_);

    // Дуга -- свойство пары вершин: центр (а с ним I/J и выбор G2/G3) считается
    // по прогибу НАЧАЛЬНОЙ вершины сегмента, отдельно взятая вершина о дуге
    // ничего не знает.
    double zLast = z_; // Z последней написанной точки, в паре к last
    auto emitSegment = [this, &lines, &zLast, &power](const Geo::Vertex& fr, const Geo::Vertex& to) {
        if(auto arc = Geo::arcOf(fr, to, fr.bulge))
            arcLines(lines, fr, to, *arc, zLast, z_, {strFeed(), power});
        else
            lines.emplace_back(formated({g1(), x(to.x()), y(to.y()), z(z_), strFeed(), power}));
    };
    // Ход, не выражающийся в выводе, ПРОПУСКАЕТСЯ, а не пишется как есть.
    // Сегмент короче единицы вывода (точный домен, переведённый в прогибы,
    // оставляет обрывки в десятки нанометров) даёт те же X и Y, formated
    // подавляет их как неизменившиеся -- и от дуги остаются одни I/J. Строка
    // `G2 I.. J..` без координат означает для станка ПОЛНЫЙ КРУГ: это и есть
    // завитки на стыках.
    //
    // Сравнение идёт с последней НАПИСАННОЙ точкой, а не с началом сегмента:
    // подряд идущие обрывки иначе накопились бы в заметный сдвиг.
    QPointF last = curve.front();
    auto representable = [&last](const Geo::Vertex& to) {
        return toUnits(to.x()) != toUnits(last.x()) || toUnits(to.y()) != toUnits(last.y());
    };

    // Z по спирали набирается на ВСЕХ сегментах, включая пропущенные, иначе
    // проход не дойдёт до нужной глубины.
    const double zk = depth && perimeter ? depth - z_ : 0.0;
    const double len = zk ? curve.perimeter() : 0.0;

    // ОКРУЖНОСТЬ -- одной командой. Прогибом полный оборот не выражается, и в
    // геометрии она живёт двумя половинами (две вершины с прогибом +-1);
    // станку же её говорят одной строкой «G2/G3 X.. Y.. I.. J..», где конец --
    // это начало. X и Y здесь не изменились, но formated их не подавляет: без
    // осей в кадре дугу не принимает GRBL.
    //
    // На спуске по спирали (zk) круг остаётся двумя половинами, если только
    // пост не скажет, что его станок берёт виток целиком (Post::helix).
    //
    // Одной командой окружность выражается только словами I/J: у R полный
    // оборот неоднозначен, а хордами он и так идёт по точкам, -- в этих
    // диалектах она остаётся двумя половинами.
    const bool wholeTurn = !zk || App::gcSettings().post().helix() != Post::Helix::Half;
    if(wholeTurn && curve.closed && curve.size() == 2
        && App::gcSettings().post().arcs() == Post::Arcs::IJ
        && curve.front().bulge == curve.back().bulge
        && std::abs(std::abs(curve.front().bulge) - 1.0) < 1e-9) {
        const Geo::Vertex& start = curve.front();
        if(auto arc = Geo::arcOf(start, curve.back(), start.bulge)) {
            auto [I, J] = arc->center - static_cast<const QPointF&>(start);
            if(zk) z_ = depth;
            lines.emplace_back(formated({g(start), x(start.x()), y(start.y()), z(z_), i(I), j(J), strFeed(), power}));
            return lines;
        }
    }

    for(auto&& [fr, to]: Geo::segments(curve)) {
        if(zk) z_ += Geo::segmentLength(fr, to) / len * zk;
        if(!representable(to)) continue;
        emitSegment(fr, to);
        last = to;
        zLast = z_;
    }
    return lines;
}

// Дуга fr -> to в диалекте поста; zFrom -> zTo -- спуск по ней (спираль). Где
// дуга уходит станку не одной командой, Z делится по кускам: отданный весь
// первой хорде, он стал бы почти отвесным врезанием на рабочей подаче.
void File::arcLines(std::vector<QString>& lines, const Geo::Vertex& fr, const Geo::Vertex& to, const Geo::Arc& arc, double zFrom, double zTo, const std::vector<Word>& tail) {
    auto line = [&](std::vector<Word> words) {
        words.append_range(tail);
        lines.emplace_back(formated(words));
    };
    switch(App::gcSettings().post().arcs()) {
    case Post::Arcs::IJ: {
        auto [I, J] = arc.center - static_cast<const QPointF&>(fr);
        line({g(fr), x(to.x()), y(to.y()), z(zTo), i(I), j(J)});
        break;
    }
    case Post::Arcs::R: {
        // Знак R: отрицательный -- дуга больше полуоборота. Ровно полуоборот
        // и больше -- пополам: у станков R на 180° неустойчив по стороне.
        const double sweep = std::abs(arc.theta);
        if(sweep >= std::numbers::pi - 1e-9) {
            const Geo::Vertex mid{arc.pointAt(0.5), Geo::bulgeOf(arc.theta * 0.5)};
            Geo::Vertex head{fr};
            head.bulge = mid.bulge;
            const double zMid = std::midpoint(zFrom, zTo);
            if(auto a = Geo::arcOf(head, mid, head.bulge)) arcLines(lines, head, mid, *a, zFrom, zMid, tail);
            if(auto a = Geo::arcOf(mid, to, mid.bulge)) arcLines(lines, mid, to, *a, zMid, zTo, tail);
            break;
        }
        line({g(fr), x(to.x()), y(to.y()), z(zTo), rad(arc.radius)});
        break;
    }
    case Post::Arcs::Linear: {
        // Шаг по стрелке прогиба: хорда с отклонением от дуги не больше допуска.
        const double tol = std::min(App::gcSettings().post().arcTolerance(), arc.radius);
        const double step = 2.0 * std::acos(std::max(0.0, 1.0 - tol / arc.radius));
        const int n = std::max(1, static_cast<int>(std::ceil(std::abs(arc.theta) / std::max(step, 1e-6))));
        for(int k = 1; k <= n; ++k) {
            const QPointF pt = k == n ? static_cast<const QPointF&>(to) : arc.pointAt(double(k) / n);
            line({g1(), x(pt.x()), y(pt.y()), z(std::lerp(zFrom, zTo, double(k) / n))});
        }
        break;
    }
    }
}

QString File::formatedText(const std::vector<QString>& data) {
    std::vector<Word> words;
    words.reserve(data.size());
    for(const QString& text: data) {
        if(text.isEmpty()) continue;
        const QChar letter = text.front();
        bool isNumber{};
        const double value = QStringView{text}.sliced(1).toDouble(&isNumber);
        // Координата от скрипта -- такое же число на сетке вывода, как и своя:
        // и сравнивается по нему, и печатается из него. Прочие слова (G, F, S,
        // да и всё, что скрипт придумает сам) идут как написаны.
        if(isNumber && COORD_LIST.contains(letter.toUpper()))
            words.emplace_back(letter, toUnits(value));
        else
            words.emplace_back(text);
    }
    return boardLine(std::move(words));
}

QString File::boardLine(std::vector<Word> data) {
    auto find = [&data](QChar letter) {
        return r::find_if(data, [letter](const Word& word) { return !word.text.isEmpty() && word.text.front().toUpper() == letter; });
    };
    auto value = [&](QChar letter) -> std::optional<double> {
        const auto it = find(letter);
        return it != data.end() && it->numeric ? std::optional{fromUnits(it->units)} : std::nullopt;
    };

    const auto toX = value(u'X'), toY = value(u'Y'), toI = value(u'I'), toJ = value(u'J'), toR = value(u'R');
    Code code = gCode_;
    if(const auto it = find(u'G'); it != data.end())
        if(const int num = QStringView{it->text}.sliced(1).toInt(); num >= 0 && num <= 3)
            code = std::array{G00, G01, G02, G03}[num];
    const bool isArc = (code == G02 || code == G03) && (toI || toJ || toR);
    if(!toX && !toY && !isArc) return formated(data); // XY на месте

    const QPointF from = logical_, to{toX.value_or(from.x()), toY.value_or(from.y())};
    logical_ = to;

    // Без поправки прямая идёт как написана, а дуга -- если написана словами
    // поста. Диалекта скрипт не знает: у резьбы I/J всегда, а пост может
    // просить R или хорды, и тогда дуга пересобирается, как и под поправкой.
    const auto arcs = App::gcSettings().post().arcs();
    const bool native = (arcs == Post::Arcs::IJ && (toI || toJ)) || (arcs == Post::Arcs::R && toR);
    if(skew_.isIdentity() && (!isArc || native)) return formated(data);

    if(!isArc) {
        const QPointF point = skew_.map(to);
        // Ось, которой в строке не было, дописывается рядом с заданной: не
        // изменилась -- formated() её и не напишет.
        if(!toX) data.insert(find(u'Y'), x(point.x()));
        if(!toY) data.insert(std::next(find(u'X')), y(point.y()));
        *find(u'X') = x(point.x());
        *find(u'Y') = y(point.y());
        return formated(data);
    }

    // Дуга, которую скрипт написал сам. Центр -- по I/J либо по R: там он на
    // перпендикуляре к хорде, со стороны, заданной направлением и знаком R.
    const auto dir = code == G03 ? Geo::Vertex::Ccw : Geo::Vertex::Cw;
    QPointF center = from + QPointF{toI.value_or(0.0), toJ.value_or(0.0)};
    if(!toI && !toJ) {
        const QPointF chord = to - from;
        const double len = std::hypot(chord.x(), chord.y());
        if(len > 0.0) {
            const double h = std::sqrt(std::max(0.0, *toR * *toR - len * len / 4.0)) * (*toR < 0.0 ? -1.0 : 1.0) * (dir == Geo::Vertex::Ccw ? 1.0 : -1.0);
            center = (from + to) / 2.0 + QPointF{-chord.y(), chord.x()} * (h / len);
        }
    }

    // Точки пришли с сетки вывода, и на концах радиусы расходятся на её шаг:
    // промежуточные вершины берутся по дуге от начала, конец -- как написан.
    const QPointF arm = from - center;
    const double sweep = Geo::arcSweep(from, to, center, dir);
    const int parts = std::max(1, static_cast<int>(std::ceil(std::abs(sweep) / std::numbers::pi - 1e-6)));
    Geo::Polyline curve;
    for(int k{}; k < parts; ++k) {
        const double angle = sweep * k / parts, cos = std::cos(angle), sin = std::sin(angle);
        curve.emplace_back(center + QPointF{arm.x() * cos - arm.y() * sin, arm.x() * sin + arm.y() * cos}, Geo::bulgeOf(sweep / parts));
    }
    curve.emplace_back(to);
    Geo::transform(curve, skew_);

    // Прочие слова строки (подача, обороты) едут с каждым куском: повторы
    // подавит formated().
    std::vector<Word> tail;
    r::copy_if(data, std::back_inserter(tail), [](const Word& word) {
        return !word.text.isEmpty() && !u"GXYZIJR"_sv.contains(word.text.front().toUpper());
    });

    const ssize_t zIndex = CMD_LIST.indexOf(u'Z');
    const double zFrom = lastWritten[zIndex] ? fromUnits(lastUnits[zIndex]) : z_;
    const double zTo = value(u'Z').value_or(zFrom);
    const double length = curve.perimeter();

    std::vector<QString> lines;
    double passed{}, zLast = zFrom;
    QPointF last = curve.front();
    for(auto&& [fr, end]: Geo::segments(curve)) {
        passed += Geo::segmentLength(fr, end);
        const double zNext = length > 0.0 ? std::lerp(zFrom, zTo, passed / length) : zTo;
        // Обрывок короче единицы вывода остался бы одними I/J, а это полный круг.
        if(toUnits(end.x()) == toUnits(last.x()) && toUnits(end.y()) == toUnits(last.y())) continue;
        if(auto arc = Geo::arcOf(fr, end, fr.bulge)) {
            arcLines(lines, fr, end, *arc, zLast, zNext, tail);
        } else {
            std::vector<Word> words{g1(), x(end.x()), y(end.y()), z(zNext)};
            words.append_range(tail);
            lines.emplace_back(formated(words));
        }
        last = end;
        zLast = zNext;
    }
    // Последний обрывок пропущен -- его доля Z остаётся.
    if(toUnits(zLast) != toUnits(zTo)) {
        std::vector<Word> words{g1(), z(zTo)};
        words.append_range(tail);
        lines.emplace_back(formated(words));
    }
    return QStringList{lines.begin(), lines.end()}.join(u'\n');
}

QString File::formated(const std::vector<Word>& data) {
    // Диалект строки -- по её слову G: дуги пишутся своим набором флагов.
    // Строка без G наследует последний записанный код.
    FormatKind kind = (gCode_ == G02 || gCode_ == G03) ? Arc : Linear;
    for(const Word& word: data)
        if(!word.text.isEmpty() && (word.text.front() == u'G' || word.text.front() == u'g')) {
            const QStringView num = QStringView{word.text}.sliced(1);
            kind = (num == u"2" || num == u"02" || num == u"3" || num == u"03") ? Arc : Linear;
            break;
        }
    const bool (&flags)[Size] = formatFlags[kind];

    // Слово пишется, если формат требует его всегда либо если оно
    // ИЗМЕНИЛОСЬ. У координатных изменение -- это другое ЧИСЛО: сравнивать
    // их записи значило бы сравнивать округления, а на сетке вывода число
    // и есть окончательное значение.
    auto same = [this](const Word& word, ssize_t index) {
        return word.numeric
            ? lastWritten[index] && lastUnits[index] == word.units
            : lastValues[index] == word.text;
    };
    auto isXY = [](const Word& word) {
        return !word.text.isEmpty() && u"XY"_sv.contains(word.text.front().toUpper());
    };
    // Дуга, которая кончается там же, где началась, -- полный оборот: X и Y не
    // изменились, но хотя бы одна из осей в кадре обязана быть. GRBL без них
    // останавливается с ошибкой 26, поэтому конец дуги пишется целиком.
    const bool fullTurn = kind == Arc
        && r::none_of(data, [&](const Word& word) {
               return isXY(word) && !same(word, CMD_LIST.indexOf(word.text.front(), 0, Qt::CaseInsensitive));
           });

    QString ret;
    for(const Word& word: data) {
        if(word.text.isEmpty()) continue;
        const ssize_t index = CMD_LIST.indexOf(word.text.front(), 0, Qt::CaseInsensitive);
        if(index == -1) continue;
        if(flags[AlwaysG + index] || !same(word, index) || (fullTurn && isXY(word))) {
            lastUnits[index] = word.units;
            lastWritten[index] = true;
            lastValues[index] = word.text;
            ret += word.text + (flags[SpaceG + index] ? u" " : u"");
        }
    }
    return ret.trimmed();
}

QString File::g0() { return gCode_ = G00, u"G0"_s; }

QString File::g1() { return gCode_ = G01, u"G1"_s; }

QString File::g2() { return gCode_ = G02, u"G2"_s; }

QString File::g3() { return gCode_ = G03, u"G3"_s; }

// Направление обхода задаёт знак прогиба сегмента, начинающегося в вершине.
QString File::g(const Geo::Vertex& v) {
    switch(v.dir()) {
    case Geo::Vertex::Line: return g1();
    case Geo::Vertex::Ccw : return g3();
    case Geo::Vertex::Cw  : return g2();
    }
    return {};
}

QString File::format(Units units) {
    const bool negative = units < 0;
    const Units magnitude = negative ? -units : units;

    QString str = QString::number(magnitude / unitsPerMm);
    if(const Units fraction = magnitude % unitsPerMm) {
        QString digits = QString::number(fraction).rightJustified(unitDecimals, u'0');
        while(digits.endsWith(u'0')) digits.chop(1);
        str += u'.' + digits;
    }
    return negative ? u'-' + str : str;
}

QString File::formatValue(double val) {
    QString str = QString::number(val, 'f', 3);
    if(str.contains(u'.')) {
        while(str.endsWith(u'0')) str.chop(1);
        if(str.endsWith(u'.')) str.chop(1);
    }
    return str;
}

namespace {

// Переезд -- отрезок между двумя точками, и только. Вершины путей берутся БЕЗ
// прогиба: у конца прохода он описывает дугу САМОГО прохода (Geo::Vertex::bulge
// -- кривизна сегмента, начинающегося в вершине), и, скопированный в переезд,
// рисует холостой ход дугой. Отсюда QPointF: до полилинии он доезжает уже
// голой точкой.
Geo::Polyline travel(QPointF from, QPointF to) { return Geo::Polyline{
    QPolygonF{from, to}
 }; }

} // namespace

void File::createGiDrill() {
    if(!gcp.toolPathss.size()) return;
    Gi::Item* item;
    for(QPointF point: gcp.toolPathss.front().front()) {
        item = new Gi::Drill{{point}, gcp.tool().diameter(), this, gcp.tool().id()};
        item->setPenColorPtr(&App::settings().guiColor(GuiColors::ToolPath));
        item->setColorPtr(&App::settings().guiColor(GuiColors::CutArea));
        itemGroup()->push_back(item);
    }
    item = new Gi::GcPath{{gcp.toolPathss.front().front()}};
    item->setPenColorPtr(&App::settings().guiColor(GuiColors::G0));
    itemGroup()->push_back(item);
}

Geo::Polylines File::cutTrace(const Geo::Polylines& paths) const {
    const QPointF shift = gcp.tool().spotShift(gcp.mirrored());
    if(shift.isNull()) return paths;
    // Перо круглое, а пятно вытянуто: след -- те же пути, сдвинутые вдоль
    // пятна от конца до конца так часто, чтобы края слились.
    const double length = 2.0 * std::hypot(shift.x(), shift.y());
    const int steps = std::max(1, static_cast<int>(std::ceil(length / (gcp.getToolDiameter() * 0.5))));
    Geo::Polylines trace;
    trace.reserve(paths.size() * (steps + 1));
    for(int i{}; i <= steps; ++i) {
        Geo::Polylines copy{paths};
        Geo::translate(copy, shift * (2.0 * i / steps - 1.0));
        trace.append_range(copy | v::as_rvalue);
    }
    return trace;
}

void File::createGiLaser() {
    Geo::Polylines paths;

    paths.reserve(gcp.toolPathss.front().size() / 2 + 1);
    g0path_.reserve(paths.size());
    for(size_t i{}; i < gcp.toolPathss.front().size(); ++i)
        if(i % 2)
            paths.push_back(gcp.toolPathss.front()[i]);
        else
            g0path_.push_back(gcp.toolPathss.front()[i]);
    if(gcp.toolPathss.size() > 1) {
        paths.insert(paths.end(), gcp.toolPathss[1].begin(), gcp.toolPathss[1].end());
        g0path_.push_back(travel(gcp.toolPathss[0].back().back(), gcp.toolPathss[1].front().front()));
        for(size_t i{}; i < gcp.toolPathss[1].size() - 1; ++i)
            g0path_.push_back(travel(gcp.toolPathss[1][i].back(), gcp.toolPathss[1][i + 1].front()));
    }

    auto item = new Gi::GcPath{cutTrace(paths), this};
    item->setPen(QPen(Qt::black, gcp.getToolDiameter(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    item->setPenColorPtr(&App::settings().guiColor(GuiColors::CutArea));
    itemGroup()->push_back(item);

    // if (App::gcSettings().simplifyHldi()) {
    // auto item = new Gi::GcPath{g0path_, this};
    // item->setPen(QPen(Qt::black, gcp.getToolDiameter(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    // auto color = new QColor{App::settings().guiColor{GuiColors::G0});
    // color->setAlpha(127);
    // item->setPenColorPtr(color);
    // itemGroup()->push_back(item);
    // // ClipperOffset offset;
    // // offset.AddPaths(g0path_, cl::JoinType::Round, cl::EndType::Round);
    // // offset.Execute(g0path_,uScale*gcp.getToolDiameter());
    // // item = new GcPathItem{g0path_, this};
    // // item->setPenColorPtr(&App::settings().guiColor(GuiColors::G0));
    // itemGroup()->push_back(item);
    // } else {
    item = new Gi::GcPath{paths, this};
    item->setPenColorPtr(&App::settings().guiColor(GuiColors::ToolPath));
    itemGroup()->push_back(item);

    item = new Gi::GcPath{g0path_, this};
    item->setPenColorPtr(&App::settings().guiColor(GuiColors::G0));
    itemGroup()->push_back(item);
    // }
}

// Вид УП на сцене собирается из кирпичей. Встроенные виды -- те же кирпичи в
// своём наборе, так что сценарий программной обработки складывает картинку из
// того же, из чего сложены карман, профиль и растр.

namespace {

QString brickName(File::Brick brick) {
    template for(constexpr auto e: std::define_static_array(std::meta::enumerators_of(^^File::Brick)))
        if(brick == [:e:]) {
            const QLatin1StringView name{std::meta::identifier_of(e)};
            return QString{name}.replace(0, 1, QChar{name[0]}.toLower());
        }
    return {};
}

} // namespace

QStringList File::brickNames() {
    QStringList names;
    template for(constexpr auto e: std::define_static_array(std::meta::enumerators_of(^^Brick)))
        names << brickName([:e:]);
    return names;
}

std::optional<std::vector<File::Brick>> File::bricks(QStringView view) {
    std::vector<Brick> out;
    for(const QStringView word: view.split(u' ', Qt::SkipEmptyParts)) {
        bool known{};
        template for(constexpr auto e: std::define_static_array(std::meta::enumerators_of(^^Brick)))
            if(!known && !word.compare(brickName([:e:]), Qt::CaseInsensitive)) {
                out.push_back([:e:]);
                known = true;
            }
        if(!known) return {};
    }
    return out;
}

void File::createGiFrom(std::span<const Brick> view) {
    auto has = [view](Brick brick) { return r::contains(view, brick); };
    auto trace = [this](const Geo::Polylines& paths) {
        auto item = new Gi::GcPath{cutTrace(paths), this};
        item->setPen(QPen(Qt::black, gcp.getToolDiameter(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        item->setPenColorPtr(&App::settings().guiColor(GuiColors::CutArea));
        itemGroup()->push_back(item);
    };
    auto rapids = [this] {
        auto item = new Gi::GcPath{g0path_};
        item->setPenColorPtr(&App::settings().guiColor(GuiColors::G0));
        itemGroup()->push_back(item);
    };
    const Geo::Polygons& area = gcp.pocketAreaCurves();

    // Подложка: что снято.
    for(const Brick brick: view) switch(brick) {
        case Brick::Area:
        case Brick::AreaTrace: {
            if(area.empty()) {
                // Области нет -- вместо неё след самих путей.
                if(brick == Brick::AreaTrace && !has(Brick::Trace)) r::for_each(gcp.toolPathss, trace);
                break;
            }
            Gi::Item* item = new Gi::DataFill{area, nullptr};
            if(brick == Brick::Area) {
                item->setPen(Qt::NoPen);
            } else { // кромка области -- середина фрезы: обводка в её диаметр
                item->setPen(QPen(Qt::black, gcp.getToolDiameter(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                item->setPenColorPtr(&App::settings().guiColor(GuiColors::CutArea));
            }
            item->setColorPtr(&App::settings().guiColor(GuiColors::CutArea));
            item->setAcceptHoverEvents(false);
            item->setFlag(QGraphicsItem::ItemIsSelectable, false);
            itemGroup()->push_back(item);
        } break;
        case Brick::Trace:
            r::for_each(gcp.toolPathss, trace);
            break;
        default: break;
        }

    // Сами пути, врезка за врезкой.
    for(const Geo::Polylines& paths: gcp.toolPathss)
        for(const Brick brick: view) switch(brick) {
            case Brick::Paths: {
                auto item = new Gi::GcPath{paths, this};
                item->setPenColorPtr(&App::settings().guiColor(GuiColors::ToolPath));
                itemGroup()->push_back(item);
            } break;
            case Brick::PathsEach:
                for(const Geo::Polyline& path: paths) {
                    auto item = new Gi::GcPath{{path}, this};
                    item->setPenColorPtr(&App::settings().guiColor(GuiColors::ToolPath));
                    itemGroup()->push_back(item);
                }
                break;
            case Brick::Links: { // перебежки между соседними путями -- каждая отдельным отрезком
                Geo::Polylines g1path;
                g1path.reserve(paths.size());
                for(auto&& [fr, to]: v::pairwise(paths))
                    g1path.push_back(travel(fr.back(), to.front()));
                auto item = new Gi::GcPath{g1path};
                item->setPen({Qt::magenta, 0.0});
                itemGroup()->push_back(item);
            } break;
            default: break;
            }

    // Холостые ходы -- поверх всего.
    for(const Brick brick: view) switch(brick) {
        case Brick::Rapids:
            g0path_.clear();
            g0path_.reserve(gcp.toolPathss.size());
            for(auto&& [fr, to]: v::pairwise(gcp.toolPathss | v::filter([](const Geo::Polylines& paths) { return !paths.empty(); })))
                g0path_.push_back(travel(fr.back().back(), to.front().front()));
            rapids();
            break;
        case Brick::RapidsAll: {
            // Между путями одного набора и от конца набора к началу следующего.
            // Пустые наборы и пути пропускаются -- им нечего соединять.
            g0path_.clear();
            const Geo::Polyline* prevPath{};
            for(const Geo::Polyline& path: gcp.toolPathss | v::join) {
                if(path.empty()) continue;
                if(prevPath) g0path_.push_back(travel(prevPath->back(), path.front()));
                prevPath = &path;
            }
            rapids();
        } break;
        default: break;
        }
}

void File::createGiPocket() { createGiFrom({Brick::Area, Brick::PathsEach, Brick::Links, Brick::Rapids}); }

void File::createGiProfile() { createGiFrom({Brick::Trace, Brick::Paths}); }

void File::createGiRaster() { createGiFrom({Brick::AreaTrace, Brick::Paths, Brick::RapidsAll}); }

} // namespace GCode
