/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.1.0                                                           *
 * Date      :  December 30, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include <QString>
#include <vector>

// Лексемы JavaScript: на них держатся подсказки (ScriptApi::Script) и
// форматирование. Текст может быть недописан.
namespace ScriptApi {

struct Token {
    enum Type {
        Name,
        Number,
        String, // и шаблонная `…` целиком, со всем, что в ${…}
        Regexp,
        Comment,
        Mark, // знаки: по одному, кроме составных: => ... && ++ += === ?. и других
    };
    Type type;
    int begin, end;
    int pair{-1};   // у скобок -- номер парной; нет её -- число лексем
    bool newLine{}; // первая в своей строке
};

std::vector<Token> tokenize(const QString& text);
// Парные скобки: номера -- в этом списке, поэтому после любого отбора заново.
void pairBrackets(std::vector<Token>& tokens, const QString& text);

// Слово языка, а не имя.
bool isKeyword(QStringView word);

} // namespace ScriptApi
