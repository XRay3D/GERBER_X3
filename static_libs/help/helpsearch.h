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
// Поиск по всей справке: раздел подходит, если в нём (с заголовком) есть все
// слова запроса; фраза в кавычках ищется целиком. Регистр, ё/е и неразрывные
// пробелы не различаются.
#include <QList>
#include <QString>
#include <QStringList>
#include <utility>
#include <vector>

namespace Help {

struct Page;
struct Section;

struct Query {
    QStringList terms; // нормализованные слова и фразы
    bool empty() const { return terms.empty(); }
};
// Слова короче двух букв не ищутся (их слишком много).
Query parseQuery(const QString& text);

// Все вхождения слов запроса в текст: [начало, конец), по возрастанию.
QList<std::pair<int, int>> matches(const QString& text, const Query& query);

struct Hit {
    const Page* page{};
    const Section* section{};
    int count{};     // вхождений в разделе
    bool inTitle{};  // все слова -- в заголовке
    QString snippet; // текст вокруг первого вхождения
};
// Подходящие разделы: сначала те, где запрос в заголовке, потом по числу
// вхождений; при равенстве -- в порядке содержания.
std::vector<Hit> search(const std::vector<Page>& pages, const Query& query);

} // namespace Help
