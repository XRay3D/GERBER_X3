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
#include "gc_post.h"
#include "gc_types.h"
#include "paths.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QSettings>

namespace GCode {

namespace {

// Одноразовая загрузка файла поста в движок: глобальный объект `post`.
// error -- причина неудачи, с именем файла и строкой.
QJSValue evalPost(QJSEngine& engine, const QString& path, QString& error) {
    const QString fileName = QFileInfo{path}.fileName();
    QFile f{path};
    if(!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        error = fileName + u": "_s + f.errorString();
        qWarning() << "GCode post: cannot open" << path;
        return {};
    }
    auto result = engine.evaluate(QString::fromUtf8(f.readAll()), path);
    if(result.isError()) {
        error = fileName + u':' + QString::number(result.property(u"lineNumber"_s).toInt()) + u": "_s + result.toString();
        qWarning() << "GCode post error in" << path
                   << "line" << result.property(u"lineNumber"_s).toInt()
                   << ":" << result.toString();
        return {};
    }
    auto post = engine.globalObject().property(u"post"_s);
    if(!post.isObject()) {
        error = fileName + u": does not define object `post`"_s;
        qWarning() << "GCode post:" << path << "does not define object `post`";
        return {};
    }
    return post;
}

QString strOr(const QJSValue& obj, const QString& key, const QString& def) {
    auto v = obj.property(key);
    return v.isString() ? v.toString() : def;
}

QString optionsKey(const QString& id) { return u"GCode/PostOptions/"_s + id + u'/'; }

// Подпись -- строка либо по языкам: {en: "...", ru: "..."}. Первой идёт на
// языке программы, второй английская.
std::pair<QString, QString> localized(const QJSValue& text, const QString& language, const QString& fallback) {
    if(text.isString()) return {text.toString(), text.toString()};
    const QString english = strOr(text, u"en"_s, fallback);
    return {strOr(text, language, english), english};
}

// Список параметров поста. Элемент с `group` и своим `options` -- группа, и так
// на любую глубину; наружу параметры идут одним списком в порядке объявления,
// а группы остаются у каждого в path.
void readOptions(const QJSValue& list, const QString& id, const QString& language,
    const QStringList& path, const QStringList& pathEnglish, std::vector<Post::Option>& options) {
    const int count = list.isArray() ? list.property(u"length"_s).toInt() : 0;
    for(int i{}; i < count; ++i) {
        const QJSValue obj = list.property(i);
        if(obj.hasProperty(u"group"_s)) {
            const auto [title, english] = localized(obj.property(u"group"_s), language, {});
            if(title.isEmpty())
                qWarning() << "GCode post" << id << "a group without a title, its options are shown outside";
            readOptions(obj.property(u"options"_s), id, language,
                title.isEmpty() ? path : path + QStringList{title},
                title.isEmpty() ? pathEnglish : pathEnglish + QStringList{english}, options);
            continue;
        }
        Post::Option option;
        option.name = strOr(obj, u"name"_s, {});
        option.path = path;
        option.pathEnglish = pathEnglish;
        const QString type = strOr(obj, u"type"_s, u"bool"_s);
        const QJSValue values = obj.property(u"values"_s);
        for(int k{}, n = values.isArray() ? values.property(u"length"_s).toInt() : 0; k < n; ++k)
            option.values << values.property(k).toString();

        std::tie(option.label, option.english) = localized(obj.property(u"label"_s), language, option.name);
        option.tip = localized(obj.property(u"tip"_s), language, {}).first;

        auto number = [&obj](const QString& name, double byDefault) {
            const auto v = obj.property(name);
            return v.isNumber() ? v.toNumber() : byDefault;
        };
        option.min = number(u"min"_s, 0.0);
        option.max = number(u"max"_s, 1000000.0);
        option.step = number(u"step"_s, 1.0);
        option.decimals = std::clamp(int(number(u"decimals"_s, 3.0)), 0, 9);

        static constexpr std::array names{u"bool"_sv, u"number"_sv, u"choice"_sv, u"text"_sv};
        const auto at = r::find(names, QStringView{type});
        option.type = Post::Option::Type(at - names.begin());
        if(option.name.isEmpty() || at == names.end() || (option.type == Post::Option::Choice && option.values.isEmpty())) {
            qWarning() << "GCode post" << id << "option" << (option.name.isEmpty() ? QString::number(i) : option.name)
                       << "is described incorrectly and is skipped";
            continue;
        }
        // Значение у параметра одно, в какой бы группе он ни лежал.
        if(r::contains(options, option.name, &Post::Option::name)) {
            qWarning() << "GCode post" << id << "option" << option.name << "is declared twice, the second one is skipped";
            continue;
        }
        const QJSValue initial = obj.property(u"default"_s);
        const QVariant fallback[]{false, option.min, option.values.value(0), QString{}};
        option.byDefault = option.accept(initial.toVariant()).value_or(fallback[option.type]);
        options.push_back(std::move(option));
    }
}

std::vector<Post::Option> readOptions(const QJSValue& post, const QString& id) {
    std::vector<Post::Option> options;
    const QString language = QSettings{}.value(u"MainWindow/locale"_s, QLocale{}.name()).toString().left(2);
    readOptions(post.property(u"options"_s), id, language, {}, {}, options);
    return options;
}

} // namespace

std::optional<QVariant> Post::Option::accept(const QVariant& value) const {
    if(!value.isValid()) return {};
    switch(type) {
    case Bool:
        return value.toBool();
    case Number: {
        bool ok{};
        const double number = value.toDouble(&ok);
        if(!ok || !(number >= min && number <= max)) return {};
        return number;
    }
    case Choice:
        if(!values.contains(value.toString())) return {};
        return value.toString();
    case Text:
        return value.toString();
    }
    return {};
}

Post::Post()
    : engine_{std::make_unique<QJSEngine>()} {
    engine_->installExtensions(QJSEngine::ConsoleExtension);
    resetDefaults();
}

Post::~Post() = default;

QString Post::postsDir() {
    return Paths::scripts() + u"/posts"_s;
}

std::vector<Post::Info> Post::available() {
    std::vector<Info> list;
    QDir dir{postsDir()};
    for(const QString& fileName: dir.entryList({u"*.js"_s}, QDir::Files, QDir::Name)) {
        Info info{QFileInfo{fileName}.completeBaseName(), {}, {}};
        QJSEngine engine;
        QString error; // неисправный пост в списке остаётся -- под своим id
        auto post = evalPost(engine, dir.filePath(fileName), error);
        info.name = strOr(post, u"name"_s, info.id);
        info.options = readOptions(post, info.id);
        list.push_back(std::move(info));
    }
    // generic -- первым: он же дефолт.
    if(auto it = std::ranges::find(list, u"generic"_s, &Info::id); it != list.end())
        std::rotate(list.begin(), it, it + 1);
    return list;
}

void Post::resetDefaults() {
    // Ровно то, что было в полях настроек до появления постов.
    name_ = u"Generic ISO"_s;
    description_.clear();
    extension_ = u"tap"_s;
    parenComments_ = false;
    arcs_ = Arcs::IJ;
    arcTolerance_ = 0.01;
    millingLinear_ = u"G?X?Y?Z?F?S?"_s;
    millingArc_ = u"G?X?Y?I+J+Z?F?S?"_s;
    laserLinear_ = millingLinear_;
    laserArc_ = millingArc_;
    lineNumbers_ = {};
    helix_ = Helix::Half;
    options_.clear();
    optionValues_.clear();
    post_ = QJSValue{};
}

bool Post::load(const QString& id) {
    id_ = id;
    path_ = postsDir() + u'/' + id + u".js"_s;
    resetDefaults();
    mtime_ = QFileInfo{path_}.lastModified();

    // Свежий движок: старые глобалы предыдущего поста не должны просачиваться.
    engine_ = std::make_unique<QJSEngine>();
    engine_->installExtensions(QJSEngine::ConsoleExtension);
    loadError_.clear();
    callError_.clear();
    post_ = evalPost(*engine_, path_, loadError_);
    if(!post_.isObject()) {
        qWarning() << "GCode post: falling back to built-in generic defaults";
        return false;
    }
    readFields();
    return true;
}

void Post::reloadIfChanged() {
    if(path_.isEmpty()) return;
    if(statTimer_.isValid() && statTimer_.elapsed() < 1000) return;
    statTimer_.start();
    if(QFileInfo{path_}.lastModified() != mtime_)
        load(id_);
}

void Post::readFields() {
    name_ = strOr(post_, u"name"_s, id_);
    description_ = strOr(post_, u"description"_s, {});
    extension_ = strOr(post_, u"extension"_s, extension_);
    parenComments_ = strOr(post_, u"comment"_s, u";"_s).startsWith(u'(');

    const QString arcs = strOr(post_, u"arcs"_s, u"ij"_s).toLower();
    arcs_ = arcs == u"r"_s ? Arcs::R : arcs == u"linear"_s ? Arcs::Linear
                                                           : Arcs::IJ;
    if(auto v = post_.property(u"arcTolerance"_s); v.isNumber() && v.toNumber() > 0.0)
        arcTolerance_ = v.toNumber();

    auto format = post_.property(u"format"_s);
    auto readPair = [&format](const QString& key, QString& linear, QString& arc) {
        auto obj = format.property(key);
        if(obj.isString()) { // одна строка на всё -- как в старых настройках
            linear = arc = obj.toString();
            return;
        }
        if(!obj.isObject()) return;
        linear = strOr(obj, u"linear"_s, linear);
        arc = strOr(obj, u"arc"_s, arc);
    };
    if(format.isObject()) {
        readPair(u"milling"_s, millingLinear_, millingArc_);
        laserLinear_ = millingLinear_, laserArc_ = millingArc_; // лазер наследует фрезу
        readPair(u"laser"_s, laserLinear_, laserArc_);
    }

    auto ln = post_.property(u"lineNumbers"_s);
    if(ln.isObject()) {
        lineNumbers_.enabled = true;
        if(auto v = ln.property(u"start"_s); v.isNumber()) lineNumbers_.start = v.toInt();
        if(auto v = ln.property(u"step"_s); v.isNumber()) lineNumbers_.step = std::max(1, v.toInt());
    } else
        lineNumbers_.enabled = ln.toBool();

    options_ = readOptions(post_, id_);
    readOptionValues();
    readHelix(); // и без параметров
}

bool Post::readOptionValues() {
    const QSettings settings;
    QVariantMap values;
    for(const Option& option: options_)
        values[option.name] = option.accept(settings.value(optionsKey(id_) + option.name)).value_or(option.byDefault);
    if(values == optionValues_) return false;
    optionValues_ = std::move(values);
    readHelix();
    return true;
}

void Post::saveOptions(const QString& id, const std::vector<Option>& options, const QVariantMap& values) {
    QSettings settings;
    for(const Option& option: options) {
        if(!values.contains(option.name)) continue;
        const auto value = option.accept(values[option.name]);
        if(!value || *value == option.byDefault)
            settings.remove(optionsKey(id) + option.name);
        else
            settings.setValue(optionsKey(id) + option.name, *value);
    }
}

void Post::readHelix() {
    QJSValue value = post_.property(u"helix"_s);
    if(value.isCallable()) {
        QJSValue ctx = engine_->newObject();
        ctx.setProperty(u"options"_s, engine_->toScriptValue(optionValues_));
        value = value.call({ctx});
        if(value.isError()) qWarning() << "GCode post" << id_ << "helix():" << value.toString();
    }
    const QString text = value.isString() ? value.toString() : QString{};
    helix_ = text == u"turns" ? Helix::Turns : text == u"turn" ? Helix::Turn
                                                               : Helix::Half;
}

QString Post::comment(const QString& text) const {
    if(parenComments_) {
        QString safe = text;
        safe.replace(u'(', u'[').replace(u')', u']');
        return u'(' + safe + u')';
    }
    return u';' + text;
}

bool Post::isComment(const QString& line) const {
    return line.startsWith(parenComments_ ? u'(' : u';');
}

QJSValue Post::makeCtx(const Context& ctx) {
    QJSValue obj = engine_->newObject();
    obj.setProperty(u"laser"_s, ctx.laser);
    obj.setProperty(u"name"_s, ctx.name);
    obj.setProperty(u"programName"_s, ctx.programName);
    obj.setProperty(u"spindleSpeed"_s, ctx.spindleSpeed);
    obj.setProperty(u"feedRate"_s, ctx.feedRate);
    obj.setProperty(u"plungeRate"_s, ctx.plungeRate);
    obj.setProperty(u"tool"_s, ctx.tool);
    obj.setProperty(u"properties"_s, ctx.properties);
    obj.setProperty(u"options"_s, engine_->toScriptValue(optionValues_));
    return obj;
}

// Поле поста может быть строкой, массивом строк или функцией(ctx, extra),
// возвращающей строку либо массив строк. Пустое поле -- пусто.
QStringList Post::callLines(const QString& field, const QJSValue& ctx, const QJSValue& extra) {
    if(!post_.isObject()) return {};
    QJSValue value = post_.property(field);
    if(value.isCallable()) {
        QJSValueList args{ctx};
        if(!extra.isUndefined()) args.push_back(extra);
        value = value.call(args);
        if(value.isError()) {
            if(callError_.isEmpty()) // первая и есть причина
                callError_ = id_ + u".js:"_s + QString::number(value.property(u"lineNumber"_s).toInt())
                    + u": "_s + field + u"(): "_s + value.toString();
            qWarning() << "GCode post" << id_ << field << "error line"
                       << value.property(u"lineNumber"_s).toInt() << ":" << value.toString();
            return {};
        }
    }
    QStringList lines;
    if(value.isArray()) {
        const int len = value.property(u"length"_s).toInt();
        for(int i{}; i < len; ++i)
            lines << value.property(i).toString();
    } else if(value.isString())
        lines << value.toString().split(u'\n');
    return lines;
}

QStringList Post::header(const Context& ctx) {
    if(!post_.isObject()) // дефолт generic
        return ctx.laser ? QStringList{u"G21 G17 G90"_s}
                         : QStringList{u"G21 G17 G90"_s, u"M3 S"_s + QString::number(ctx.spindleSpeed)};
    return callLines(u"header"_s, makeCtx(ctx));
}

QStringList Post::footer(const Context& ctx) {
    if(!post_.isObject())
        return ctx.laser ? QStringList{u"M30"_s} : QStringList{u"M5"_s, u"M30"_s};
    return callLines(u"footer"_s, makeCtx(ctx));
}

QString Post::spindleOn(const Context& ctx) {
    if(!post_.isObject()) return u"M3 S"_s + QString::number(ctx.spindleSpeed);
    return callLines(u"spindleOn"_s, makeCtx(ctx)).join(u'\n');
}

QString Post::spindleOff(const Context& ctx) {
    if(!post_.isObject()) return u"M5"_s;
    return callLines(u"spindleOff"_s, makeCtx(ctx)).join(u'\n');
}

QString Post::laserOn(const Context& ctx, bool dynamic) {
    if(!post_.isObject()) return dynamic ? u"M4"_s : u"M3"_s;
    return callLines(u"laserOn"_s, makeCtx(ctx), QJSValue{dynamic}).join(u'\n');
}

QString Post::laserOff(const Context& ctx) {
    if(!post_.isObject()) return u"M5"_s;
    return callLines(u"laserOff"_s, makeCtx(ctx)).join(u'\n');
}

QStringList Post::drill(const Context& ctx, const Holes& holes) {
    if(!post_.isObject() || !post_.property(u"drill"_s).isCallable()) return {};
    auto array = [this](const auto& items, auto value) {
        QJSValue list = engine_->newArray(uint(items.size()));
        for(uint i{}; const auto& item: items) list.setProperty(i++, value(item));
        return list;
    };
    QJSValue obj = engine_->newObject();
    obj.setProperty(u"points"_s, array(holes.points, [this](const auto& point) {
        QJSValue p = engine_->newObject();
        p.setProperty(u"x"_s, point.first);
        p.setProperty(u"y"_s, point.second);
        return p;
    }));
    obj.setProperty(u"depths"_s, array(holes.depths, [](const QString& depth) { return QJSValue{depth}; }));
    obj.setProperty(u"retract"_s, holes.retract);
    obj.setProperty(u"peck"_s, holes.peck);
    obj.setProperty(u"feed"_s, holes.feed);
    obj.setProperty(u"fullRetract"_s, holes.fullRetract);
    return callLines(u"drill"_s, makeCtx(ctx), obj);
}

QString Post::renderText(const std::vector<QString>& lines) const {
    QString str;
    int n = lineNumbers_.start;
    for(const QString& line: lines) {
        if(line.isEmpty()) continue;
        // Строки, которые нумеровать нельзя: '%', комментарии, уже
        // пронумерованные постом (N99999 у Heidenhain) и номер программы:
        // стойка ищет O0001 в начале строки (Fanuc, Haas).
        auto isWord = [&line](QChar letter) { return line.size() > 1 && line[0].toUpper() == letter && line[1].isDigit(); };
        if(lineNumbers_.enabled && !line.startsWith(u'%') && !isWord(u'N') && !isWord(u'O') && !isComment(line)) {
            str += u'N' + QString::number(n) + u' ';
            n += lineNumbers_.step;
        }
        str += line;
        if(!str.endsWith(u'\n')) str += u'\n';
    }
    return str;
}

Post& Settings::post() {
    if(!post_) {
        post_ = std::make_unique<Post>();
        post_->load(postId_);
    } else if(post_->id() != postId_)
        post_->load(postId_);
    else
        post_->reloadIfChanged();
    return *post_;
}

} // namespace GCode
