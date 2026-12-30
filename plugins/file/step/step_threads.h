/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 30, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "step_reader.h"

namespace Step {

// Дописывает отверстиям модели резьбу. Самой резьбы в STEP обычно нет: САПР
// выгружает её условное изображение -- винтовую линию и окружности вокруг
// отверстия по концам нарезки. Они лежат среди эскизов.
void findThreads(Model& model);

} // namespace Step
