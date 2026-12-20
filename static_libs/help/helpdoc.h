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
#pragma once
// Разбор страницы справки (markdown) без GUI: якоря заголовков, разделы с
// текстом для поиска, привязки виджетов. Им пользуются окно, поиск, контекстная
// справка и проверка ссылок -- поэтому якорь, найденный любым из них, один и
// тот же.
#include <QString>
#include <QStringList>
#include <vector>

class QTextDocument;

namespace Help {

// Якорь заголовка как на GitHub: «Вкладка «Измерения»» -> «вкладка-измерения».
QString headingAnchor(const QString& title);

// Markdown перед QTextDocument::setMarkdown:
// - <img … src alt> внутри текста -> ![alt](src): markdown-импорт Qt такие теги
//   не переносит, а после первой ячейки таблицы с ним теряет весь остаток;
// - служебные комментарии <!-- help-widget: … --> вырезаются, а с markers
//   заменяются абзацем-меткой, по которому sections() находит привязку.
QString preprocess(QString markdown, bool markers = false);

struct Section {
    int level{};      // 1…6; 0 -- текст до первого заголовка
    QString title;    // текст заголовка
    QString anchor;   // якорь (у раздела до первого заголовка пустой)
    int position{};   // начало блока заголовка в документе
    int end{};        // начало следующего раздела (или конец документа)
    QString text;     // простой текст раздела без заголовка
    QStringList keys; // привязки виджетов из <!-- help-widget: … -->
};

// Разделы документа по заголовкам с якорями (повторы -- «-1», «-2»…).
// Абзацы-метки привязок (preprocess(…, true)) уходят в keys и из текста
// раздела выпадают; из документа их убирает removeMarkers().
std::vector<Section> sections(const QTextDocument& doc);
void removeMarkers(QTextDocument& doc);

// Одна страница целиком: markdown -> разделы (для поиска, привязок, проверки).
std::vector<Section> parsePage(const QString& markdown);

// Ссылки страницы ([текст](адрес) и ![alt](адрес)), как они записаны.
struct Link {
    QString target;
    bool image{};
    int line{}; // 1…
};
std::vector<Link> links(const QString& markdown);

// Для поиска: нижний регистр, ё -> е, неразрывный пробел -> пробел. Длина
// строки не меняется: позиции совпадений совпадают с исходным текстом.
QString normalized(const QString& text);

} // namespace Help
