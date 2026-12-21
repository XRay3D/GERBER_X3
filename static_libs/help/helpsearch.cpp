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
#include "helpsearch.h"
#include "helpregistry.h"

#include <QRegularExpression>
#include <algorithm>
#include <ranges>

using namespace Qt::Literals;
namespace r = std::ranges;

namespace Help {

Query parseQuery(const QString& text) {
    Query query;
    static const QRegularExpression token{uR"re("([^"]+)"?|(\S+))re"_s};
    for(auto it = token.globalMatch(normalized(text)); it.hasNext();) {
        const auto m = it.next();
        const QString term = (m.hasCaptured(1) ? m.captured(1) : m.captured(2)).simplified();
        if(term.size() >= 2 && !query.terms.contains(term)) query.terms += term;
    }
    return query;
}

QList<std::pair<int, int>> matches(const QString& text, const Query& query) {
    QList<std::pair<int, int>> out;
    const QString norm = normalized(text);
    for(const QString& term: query.terms)
        for(qsizetype from{}; (from = norm.indexOf(term, from)) >= 0; from += term.size())
            out.emplace_back(int(from), int(from + term.size()));
    r::sort(out);
    return out;
}

std::vector<Hit> search(const std::vector<Page>& pages, const Query& query) {
    std::vector<Hit> hits;
    if(query.empty()) return hits;
    for(const Page& page: pages)
        for(const Section& section: page.sections) {
            const QString title = normalized(section.title);
            const QString text = normalized(section.text);
            bool all = true, inTitle = true;
            int count{};
            for(const QString& term: query.terms) {
                const int n = int(text.count(term)) + int(title.count(term));
                if(!n) {
                    all = false;
                    break;
                }
                inTitle = inTitle && title.contains(term);
                count += n;
            }
            if(!all) continue;
            Hit hit{&page, &section, count, inTitle, {}};
            // Фрагмент: строка с первым вхождением в тексте, обрезанная вокруг него.
            const auto found = matches(section.text, query);
            if(!found.empty()) {
                const int at = found.front().first;
                const int lineStart = int(section.text.lastIndexOf(u'\n', at)) + 1;
                int lineEnd = int(section.text.indexOf(u'\n', at));
                if(lineEnd < 0) lineEnd = int(section.text.size());
                const int from = std::max(lineStart, at - 60);
                const int to = std::min(lineEnd, found.front().second + 80);
                hit.snippet = (from > lineStart ? u"…"_s : QString{}) + section.text.mid(from, to - from).simplified()
                    + (to < lineEnd ? u"…"_s : QString{});
            }
            hits.push_back(std::move(hit));
        }
    r::stable_sort(hits, [](const Hit& a, const Hit& b) { return std::tie(b.inTitle, b.count) < std::tie(a.inTitle, a.count); });
    return hits;
}

} // namespace Help
