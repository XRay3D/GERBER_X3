/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2026                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "helpdoc.h"

#include <QHash>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

using namespace Qt::Literals;

namespace Help {

namespace {
// Метка привязки в тексте: символы, которых в справке не бывает.
constexpr QChar MarkerBegin{0x2063}; // INVISIBLE SEPARATOR
constexpr auto MarkerTag = "help-widget:"_L1;
} // namespace

QString headingAnchor(const QString& title) {
    QString anchor;
    for(const QChar c: title.toLower())
        if(c.isLetterOrNumber() || c == u'-' || c == u'_') anchor += c;
        else if(c == u' ') anchor += u'-';
    return anchor;
}

QString preprocess(QString markdown, bool markers) {
    static const QRegularExpression img{uR"re(<img\b[^>]*?\bsrc="([^"]+)"[^>]*>)re"_s};
    static const QRegularExpression alt{uR"re(\balt="([^"]*)")re"_s};
    for(qsizetype from{};;) {
        const auto m = img.match(markdown, from);
        if(!m.hasMatch()) break;
        const QString image = u"![%1](%2)"_s.arg(alt.match(m.captured()).captured(1), m.captured(1));
        markdown.replace(m.capturedStart(), m.capturedLength(), image);
        from = m.capturedStart() + image.size();
    }
    // Отдельной строкой: внутри абзаца комментарий -- часть его текста.
    static const QRegularExpression binding{uR"re(^[ \t]*<!--\s*help-widget:([^>]*?)-->[ \t]*$)re"_s,
        QRegularExpression::MultilineOption};
    markdown.replace(binding, markers ? u"\n"_s + MarkerBegin + MarkerTag + u"\\1\n"_s : QString{});
    // Прочие комментарии (заметки авторов) -- не текст страницы.
    static const QRegularExpression comment{uR"re(<!--.*?-->)re"_s, QRegularExpression::DotMatchesEverythingOption};
    markdown.replace(comment, QString{});
    return markdown;
}

std::vector<Section> sections(const QTextDocument& doc) {
    std::vector<Section> out{Section{}};
    QHash<QString, int> used;
    for(auto block = doc.begin(); block.isValid(); block = block.next()) {
        const QString text = block.text();
        if(text.startsWith(MarkerBegin)) {
            const auto keys = text.mid(1 + MarkerTag.size()).simplified();
            out.back().keys += keys.split(u' ', Qt::SkipEmptyParts);
            continue;
        }
        if(const int level = block.blockFormat().headingLevel(); level > 0) {
            out.back().end = block.position();
            Section s;
            s.level = level;
            s.title = text.trimmed();
            s.anchor = headingAnchor(s.title);
            s.position = block.position();
            if(const int n = used[s.anchor]++) s.anchor += u'-' + QString::number(n);
            out.push_back(std::move(s));
            continue;
        }
        auto& section = out.back();
        if(!section.text.isEmpty()) section.text += u'\n';
        section.text += text;
    }
    out.back().end = doc.characterCount();
    // Пустое вступление (страница начинается с заголовка) не раздел.
    if(out.size() > 1 && out.front().text.trimmed().isEmpty() && out.front().keys.empty())
        out.erase(out.begin());
    return out;
}

void removeMarkers(QTextDocument& doc) {
    QTextCursor cursor{&doc};
    cursor.beginEditBlock();
    for(auto block = doc.begin(); block.isValid();) {
        const auto next = block.next();
        if(block.text().startsWith(MarkerBegin)) {
            cursor.setPosition(block.position());
            if(next.isValid()) cursor.setPosition(next.position(), QTextCursor::KeepAnchor);
            else {
                // последний блок: забираем и перевод строки перед ним
                cursor.setPosition(std::max(0, block.position() - 1));
                cursor.setPosition(block.position() + block.length() - 1, QTextCursor::KeepAnchor);
            }
            cursor.removeSelectedText();
        }
        block = next;
    }
    cursor.endEditBlock();
}

std::vector<Section> parsePage(const QString& markdown) {
    QTextDocument doc;
    doc.setMarkdown(preprocess(markdown, true));
    return sections(doc);
}

std::vector<Link> links(const QString& markdown) {
    // Ссылки в блоках кода -- примеры, не ссылки.
    static const QRegularExpression link{uR"re((!?)\[(?:[^\]\\]|\\.)*\]\(\s*<?([^)\s>]+)>?(?:\s+"[^"]*")?\s*\))re"_s};
    static const QRegularExpression html{uR"re(<img\b[^>]*?\bsrc="([^"]+)")re"_s};
    static const QRegularExpression inlineCode{u"`[^`]*`"_s};
    std::vector<Link> out;
    bool fence{};
    int number{};
    for(QString line: markdown.split(u'\n')) {
        ++number;
        if(line.trimmed().startsWith(u"```"_s)) {
            fence = !fence;
            continue;
        }
        if(fence) continue;
        line.replace(inlineCode, u""_s);
        for(auto it = link.globalMatch(line); it.hasNext();) {
            const auto m = it.next();
            out.push_back({m.captured(2), !m.captured(1).isEmpty(), number});
        }
        for(auto it = html.globalMatch(line); it.hasNext();)
            out.push_back({it.next().captured(1), true, number});
    }
    return out;
}

QString normalized(const QString& text) {
    QString out = text;
    for(QChar& c: out) {
        if(c == u'ё' || c == u'Ё') c = u'е';
        else if(c == QChar::Nbsp || c == u'\u202F') c = u' ';
        else c = c.toLower();
    }
    return out;
}

} // namespace Help
