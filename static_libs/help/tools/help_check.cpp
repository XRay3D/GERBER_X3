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
// Проверка справки модулей на всех её языках: каждая ссылка ведёт на существующую страницу и
// раздел, каждая картинка на месте, каждая привязка help-widget называет
// существующие класс и objectName. У перевода страницы те же, что у русской, и
// привязки на них те же.
//
//   help_check [--sources <корень исходников>] <каталог doc/ или дерево>...
//
// Код возврата -- число найденных ошибок (0 -- всё в порядке).
#include "helpdoc.h"
#include "helpregistry.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QSet>
#include <cstdio>

using namespace Qt::Literals;

namespace {

QString read(const QString& file) {
    QFile f{file};
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString{};
}

// Имена объектов и классов из исходников: objectName в .ui и setObjectName(...),
// классы -- "class X".
struct Names {
    QSet<QString> objects;
    QSet<QString> classes;
};

Names collect(const QString& root) {
    Names names;
    static const QRegularExpression uiName{uR"re(<(?:widget|action|layout)\b[^>]*\bname="([^"]+)")re"_s};
    static const QRegularExpression setName{uR"re(setObjectName\(\s*(?:u|QStringLiteral\(|QString\(|QLatin1String\()?"([^"]+)")re"_s};
    static const QRegularExpression cls{uR"re(\b(?:class|struct)\s+(?:\w+_EXPORT\s+)?(\w+)\b[^;]*?[:{])re"_s};
    QDirIterator it{root, {u"*.ui"_s, u"*.h"_s, u"*.cpp"_s}, QDir::Files, QDirIterator::Subdirectories};
    while(it.hasNext()) {
        const QString file = it.next();
        if(file.contains("/third_party/"_L1) || file.contains("/bin/"_L1) || file.contains("/.git/"_L1)) continue;
        const QString text = read(file);
        if(file.endsWith(".ui"_L1)) {
            for(auto m = uiName.globalMatch(text); m.hasNext();) names.objects += m.next().captured(1);
            continue;
        }
        for(auto m = setName.globalMatch(text); m.hasNext();) names.objects += m.next().captured(1);
        for(auto m = cls.globalMatch(text); m.hasNext();) names.classes += m.next().captured(1);
    }
    return names;
}

} // namespace

int main(int argc, char* argv[]) {
    // QTextDocument (разбор markdown) хочет QGuiApplication; экрана не нужно.
    if(qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app{argc, argv};
    QStringList args = app.arguments().mid(1);
    QString sources;
    if(const auto i = args.indexOf(u"--sources"_s); i >= 0 && i + 1 < args.size()) {
        sources = args[i + 1];
        args.remove(i, 2);
    }
    if(args.isEmpty()) {
        std::fprintf(stderr, "usage: help_check [--sources <root>] <doc dir or tree>...\n");
        return 255;
    }

    auto& reg = Help::Registry::instance();
    for(const QString& path: args) reg.addSearchPath(path);
    QStringList errors = reg.problems();

    // Языки -- каталоги рядом с русским; модуль переводится целиком.
    const QString russian = QString::fromLatin1(Help::Registry::FallbackLanguage);
    QStringList languages{russian};
    for(const auto& module: reg.modules())
        for(const QString& lang: QDir{module->root}.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
            if(lang.size() == 2 && !languages.contains(lang)) languages += lang;
    QStringList russianBindings;

    auto anchorExists = [&](const Help::Page* page, const QString& anchor) {
        return anchor.isEmpty() || std::ranges::any_of(page->sections, [&](auto& s) { return s.anchor == anchor; });
    };

    qsizetype count{};
    const Names names = sources.isEmpty() ? Names{} : collect(sources);
    for(const QString& language: std::as_const(languages)) {
        reg.setLanguage(language);
        const auto& pages = reg.pages();
        count += pages.size();
        errors += reg.problems(); // страницы из help.json, которых нет
        for(const auto& module: reg.modules())
            if(!std::ranges::any_of(pages, [&](auto& p) { return p.module == module.get() && p.name == "index.md"_L1; }))
                errors += u"%1: no index.md"_s.arg(module->id);
        // Перевод: страница за страницей, с теми же привязками.
        if(language != russian)
            for(const Help::Page& page: pages) {
                const QString& root = page.module->root;
                if(!QFileInfo::exists(root + u'/' + language)) continue;
                for(const QString& lang: {language, russian})
                    if(!QFileInfo::exists(root + u'/' + lang + u'/' + page.name))
                        errors += u"%1/%2: no page in \"%3\""_s.arg(page.module->id, page.name, lang);
            }
        QStringList keys = reg.bindings().keys();
        keys.sort();
        if(language == russian) russianBindings = keys;
        else if(keys != russianBindings) {
            for(const QString& key: russianBindings)
                if(!keys.contains(key)) errors += u"%1: %2 is not bound"_s.arg(language, key);
            for(const QString& key: keys)
                if(!russianBindings.contains(key)) errors += u"%1: %2 is bound only here"_s.arg(language, key);
        }

        for(const Help::Page& page: pages) {
            // Страница без перевода -- русская, она уже проверена.
            if(language != russian && !page.file.startsWith(page.module->root + u'/' + language + u'/')) continue;
            const QString where = u"%1/%2/%3"_s.arg(page.module->id, language, page.name);
            for(const Help::Link& link: Help::links(read(page.file))) {
                const QString at = u"%1:%2: "_s.arg(where).arg(link.line);
                const QUrl url{link.target};
                if(url.scheme() == "http"_L1 || url.scheme() == "https"_L1 || url.scheme() == "mailto"_L1) continue;
                if(url.scheme() == "help"_L1) {
                    const QUrl target = reg.url(link.target);
                    const Help::Page* to = target.isValid() ? reg.pageAt(target) : nullptr;
                    if(!to) errors += at + u"no page "_s + link.target;
                    else if(!anchorExists(to, target.fragment(QUrl::FullyDecoded))) errors += at + u"no section "_s + link.target;
                    continue;
                }
                if(!url.isRelative() || url.path().startsWith(u'/')) {
                    errors += at + u"absolute link "_s + link.target + u" (help:<module>/<page> for other modules)"_s;
                    continue;
                }
                const QString file = url.path().isEmpty() ? page.file : QFileInfo{page.file}.dir().filePath(url.path());
                if(!QFileInfo::exists(file)) {
                    errors += at + u"no file "_s + link.target;
                    continue;
                }
                if(link.image) continue;
                if(!file.endsWith(".md"_L1)) continue;
                const Help::Page* to = reg.pageAt(QUrl::fromLocalFile(QFileInfo{file}.absoluteFilePath()));
                if(!to) errors += at + u"page is not in the module "_s + link.target;
                else if(!anchorExists(to, url.fragment(QUrl::FullyDecoded))) errors += at + u"no section "_s + link.target;
            }
        }

        if(!sources.isEmpty()) {
            for(const auto& [key, topic]: reg.bindings().asKeyValueRange()) {
                const QString cls = key.section(u'/', 0, 0).section(u"::"_s, -1);
                const QString object = key.section(u'/', 1);
                if(!names.classes.contains(cls) && !cls.startsWith(u'Q')) errors += u"%1: no class %2 in the sources"_s.arg(topic, key);
                if(!object.isEmpty() && !names.objects.contains(object)) errors += u"%1: no object %2 in the sources"_s.arg(topic, key);
            }
        }
    }

    errors.removeDuplicates();
    for(const QString& e: errors) std::fprintf(stderr, "%s\n", qUtf8Printable(e));
    std::fprintf(stderr, "help_check: %lld modules, languages: %s, %lld pages, %lld bindings, %lld problems\n",
        qlonglong(reg.modules().size()), qUtf8Printable(languages.join(u' ')), qlonglong(count),
        qlonglong(russianBindings.size()), qlonglong(errors.size()));
    return int(std::min<qsizetype>(errors.size(), 250));
}
