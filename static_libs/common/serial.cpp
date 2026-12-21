/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "serial.h"

#include <QDebug>
#include <vector>

namespace Serial {

namespace {

struct Step {
    std::string_view key; // у элемента массива -- пусто
    size_t index{};
};

// Место чтения своё у каждого потока. Объявлено здесь, а не в заголовке: там
// каждый плагин завёл бы собственную копию.
thread_local std::vector<Step> path;
thread_local IssueScope* scope{};

QString pathString() {
    QString str;
    for(const auto& [key, index]: path) {
        if(key.empty()) {
            str += u'[' + QString::number(index) + u']';
        } else {
            if(!str.isEmpty()) str += u'.';
            str += QString::fromUtf8(key.data(), qsizetype(key.size()));
        }
    }
    return str;
}

} // namespace

PathStep::PathStep(std::string_view key) { path.emplace_back(key, 0); }
PathStep::PathStep(size_t index) { path.emplace_back(std::string_view{}, index); }
PathStep::~PathStep() { path.pop_back(); }

IssueScope::IssueScope()
    : previous_{std::exchange(scope, this)} { }

IssueScope::~IssueScope() { scope = previous_; }

void reportIssue(const QString& reason) {
    const QString issue = pathString() + u": " + reason;
    qWarning().noquote() << "Serial: not read:" << issue;
    if(scope) scope->issues_ << issue;
}

void reportIssue(simdjson::error_code error) {
    reportIssue(QString::fromUtf8(simdjson::error_message(error)));
}

} // namespace Serial
