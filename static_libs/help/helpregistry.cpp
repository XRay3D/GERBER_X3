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
#include "helpregistry.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <ranges>

using namespace Qt::Literals;
namespace r = std::ranges;

namespace Help {

namespace {

constexpr auto ResourceRoot = ":/help"_L1;
constexpr auto Scheme = "help"_L1;

// "title": "Профиль" или {"ru": "Профиль", "en": "Profile"}.
QString localized(const QJsonValue& value, const QString& language) {
    if(!value.isObject()) return value.toString();
    const QJsonObject obj = value.toObject();
    for(const QString& key: {language, QString::fromLatin1(Registry::FallbackLanguage)})
        if(obj.contains(key)) return obj.value(key).toString();
    return obj.isEmpty() ? QString{} : obj.begin()->toString();
}

QString readText(const QString& file) {
    QFile f{file};
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString{};
}

} // namespace

QString localPath(const QUrl& url) {
    if(url.scheme() == "qrc"_L1) return u':' + url.path();
    return url.isLocalFile() ? url.toLocalFile() : QString{};
}

Registry& Registry::instance() {
    static Registry registry;
    return registry;
}

Registry::Registry() {
    for(const QString& path: qEnvironmentVariable("HELP_DIR").split(QDir::listSeparator(), Qt::SkipEmptyParts))
        searchPaths_ += path;
}

void Registry::setLanguage(const QString& language) {
    const QString lang = language.isEmpty() ? QString::fromLatin1(FallbackLanguage) : language.left(2).toLower();
    if(lang == language_) return;
    language_ = lang;
    reload(); // заголовки модулей и страницы -- на другом языке
}

void Registry::addSearchPath(const QString& path) {
    if(searchPaths_.contains(path)) return;
    searchPaths_ += path;
    reload();
}

void Registry::reload() {
    scanned_ = parsed_ = false;
    modules_.clear();
    pages_.clear();
    bindings_.clear();
    problems_.clear();
}

void Registry::scan() {
    if(scanned_) return;
    scanned_ = true;
    scanDir(ResourceRoot, false);
    for(const QString& searchPath: searchPaths_) {
        // Абсолютный: по нему потом узнаётся страница открытого адреса (pageAt).
        const QString path = QFileInfo{searchPath}.absoluteFilePath();
        if(QFileInfo::exists(path + "/help.json"_L1)) {
            addModule(QDir::cleanPath(path), true);
            continue;
        }
        // Дерево исходников: */doc/help.json, мимо сборок и сторонних библиотек.
        QDirIterator it{path, {u"help.json"_s}, QDir::Files, QDirIterator::Subdirectories};
        while(it.hasNext()) {
            const QFileInfo info{it.next()};
            const QString dir = info.absolutePath();
            if(QFileInfo{dir}.fileName() != "doc"_L1) continue;
            if(dir.contains("/third_party/"_L1) || dir.contains("/.git/"_L1) || dir.contains("/bin/"_L1)) continue;
            addModule(dir, true);
        }
    }
    // Порядок содержания: группа -- по первому своему модулю, внутри -- order.
    r::stable_sort(modules_, [](auto& a, auto& b) { return std::tie(a->order, a->title) < std::tie(b->order, b->title); });
    QStringList groups;
    for(auto& m: modules_)
        if(!groups.contains(m->group)) groups += m->group;
    r::stable_sort(modules_, {}, [&groups](auto& m) { return groups.indexOf(m->group); });
}

void Registry::scanDir(const QString& dir, bool onDisk) {
    for(const QString& id: QDir{dir}.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        if(QFileInfo::exists(dir + u'/' + id + "/help.json"_L1)) addModule(dir + u'/' + id, onDisk);
}

void Registry::addModule(const QString& root, bool onDisk) {
    QJsonParseError error;
    const auto json = QJsonDocument::fromJson(readText(root + "/help.json"_L1).toUtf8(), &error);
    if(!json.isObject()) {
        problems_ += u"%1/help.json: %2"_s.arg(root, error.errorString());
        return;
    }
    const QJsonObject obj = json.object();
    auto m = std::make_unique<Module>();
    m->id = obj.value("id"_L1).toString();
    m->title = localized(obj.value("title"_L1), language_);
    m->group = localized(obj.value("group"_L1), language_);
    m->order = obj.value("order"_L1).toInt();
    m->root = root;
    m->onDisk = onDisk;
    for(const auto& page: obj.value("pages"_L1).toArray()) m->pages += page.toString();
    if(m->id.isEmpty()) {
        problems_ += u"%1/help.json: no \"id\""_s.arg(root);
        return;
    }
    if(m->title.isEmpty()) m->title = m->id;
    // Страницы, которых нет в списке, -- после перечисленных, по алфавиту.
    for(const QString& lang: {language_, QString::fromLatin1(FallbackLanguage)})
        for(const QString& file: QDir{root + u'/' + lang}.entryList({u"*.md"_s}, QDir::Files, QDir::Name))
            if(!m->pages.contains(file)) m->pages += file;
    if(m->pages.removeAll(u"index.md"_s)) m->pages.prepend(u"index.md"_s);
    // Модуль с диска перекрывает тот же из ресурсов.
    if(auto it = r::find(modules_, m->id, [](auto& x) { return x->id; }); it != modules_.end()) {
        if((*it)->onDisk && !onDisk) return;
        *it = std::move(m);
        return;
    }
    modules_.push_back(std::move(m));
}

const std::vector<std::unique_ptr<Module>>& Registry::modules() {
    scan();
    return modules_;
}

const Module* Registry::module(const QString& id) {
    scan();
    auto it = r::find(modules_, id, [](auto& m) { return m->id; });
    return it == modules_.end() ? nullptr : it->get();
}

QString Registry::pageFile(const Module& module, const QString& name) const {
    for(const QString& lang: {language_, QString::fromLatin1(FallbackLanguage)})
        if(const QString file = module.root + u'/' + lang + u'/' + name; QFileInfo::exists(file)) return file;
    return {};
}

void Registry::parsePages() {
    if(parsed_) return;
    scan();
    parsed_ = true;
    for(auto& m: modules_)
        for(const QString& name: m->pages) {
            Page page;
            page.module = m.get();
            page.name = name;
            page.file = pageFile(*m, name);
            if(page.file.isEmpty()) {
                problems_ += u"%1: page %2 not found"_s.arg(m->id, name);
                continue;
            }
            page.sections = parsePage(readText(page.file));
            auto h1 = r::find(page.sections, 1, &Section::level);
            page.title = h1 != page.sections.end() ? h1->title : QFileInfo{name}.completeBaseName();
            pages_.push_back(std::move(page));
        }
    for(const Page& page: pages_)
        for(const Section& s: page.sections)
            for(const QString& key: s.keys) {
                const QString topic = u"%1:%2/%3"_s.arg(Scheme, page.module->id, page.name)
                    + (s.anchor.isEmpty() ? QString{} : u'#' + s.anchor);
                if(bindings_.contains(key) && bindings_[key] != topic)
                    problems_ += u"%1: %2 is bound twice (%3)"_s.arg(topic, key, bindings_[key]);
                else bindings_.insert(key, topic);
            }
}

const std::vector<Page>& Registry::pages() {
    parsePages();
    return pages_;
}

const Page* Registry::page(const QString& moduleId, const QString& name) {
    parsePages();
    auto it = r::find_if(pages_, [&](const Page& p) { return p.module->id == moduleId && p.name == name; });
    return it == pages_.end() ? nullptr : &*it;
}

const QHash<QString, QString>& Registry::bindings() {
    parsePages();
    return bindings_;
}

QUrl Registry::url(const QString& topic) {
    QString path = topic;
    if(path.startsWith(Scheme + u':')) path.remove(0, Scheme.size() + 1);
    while(path.startsWith(u'/')) path.remove(0, 1);
    QString fragment;
    if(const auto hash = path.indexOf(u'#'); hash >= 0) {
        fragment = path.mid(hash + 1);
        path.truncate(hash);
    }
    const auto slash = path.indexOf(u'/');
    const QString id = slash < 0 ? path : path.left(slash);
    QString name = slash < 0 ? QString{} : path.mid(slash + 1);
    if(name.isEmpty()) name = u"index.md"_s;
    const Module* m = module(id);
    if(!m) return {};
    const QString file = pageFile(*m, name);
    if(file.isEmpty()) return {};
    QUrl url = file.startsWith(u':') ? QUrl{u"qrc"_s + file} : QUrl::fromLocalFile(file);
    if(!fragment.isEmpty()) url.setFragment(fragment);
    return url;
}

const Page* Registry::pageAt(const QUrl& url) {
    const QString file = localPath(url);
    if(file.isEmpty()) return nullptr;
    parsePages();
    auto it = r::find(pages_, QDir::cleanPath(file), [](const Page& p) { return QDir::cleanPath(p.file); });
    return it == pages_.end() ? nullptr : &*it;
}

QString Registry::topic(const QUrl& url) {
    const Page* p = pageAt(url);
    if(!p) return {};
    QString topic = u"%1:%2/%3"_s.arg(Scheme, p->module->id, p->name);
    if(url.hasFragment()) topic += u'#' + url.fragment(QUrl::FullyDecoded);
    return topic;
}

} // namespace Help
