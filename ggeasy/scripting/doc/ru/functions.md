# Все функции и свойства

По алфавиту. Имя ведёт к описанию, класс — на его страницу.

## A

| Имя | Класс | Что это |
|---|---|---|
| [`add(other)`](lines.md#перебор) | [Lines](lines.md) | Дописать линии в конец — на месте |
| [`add(what)`](shape.md#addwhat) | [Shape](shape.md) | Готовое из geo: область (границы тел и отверстий), линии, путь или массив из них |
| [`addLine(line)`](file.md#addlineline) | [File](file.md) | Дописать строку в УП как есть |
| [`allowance`](tp.md#исходное-и-задание) | [Tp](tp.md) | Припуск чистового прохода из формы, мм; 0 — чистового нет |
| [`angle`](tool.md#свойства) | [Tool](tool.md) | Угол конуса гравёра или кончика сверла, градусы; у резьбофрезы — диаметр под резьбу, мм |
| [`appendLines(file, lines)`](common.md) | [common_gcode.js](common.md) | Дописать в УП массив строк |
| [`arc(cx, cy, radius, start, sweep)`](geo.md#построение) | [Geo](geo.md) | Дуга, открытый путь. |
| [`arc(cx, cy, radius, startDeg, sweepDeg)`](shape.md#функции) | [Shape](shape.md) | Дуга, открытый контур. |
| [`arcBulge(x1, y1, x2, y2, bulge)`](shape.md#функции) | [Shape](shape.md) | Дуга из первой точки во вторую через прогиб |
| [`arcC(x1, y1, x2, y2, cx, cy, ccw = true)`](shape.md#функции) | [Shape](shape.md) | Дуга из первой точки во вторую по центру и направлению. |
| [`arcCenter(a, b)`](geo.md#дуги-и-углы) | [Geo](geo.md) | Центр дуги, которая идёт из точки a пути в следующую точку b |
| [`arcs`](post.md#поля) | [Post](post.md) | Дуги: "ij" — G2/G3 X Y I J, I и J от начала дуги, полная окружность одним кадром; "r" — G2/G3 X Y R, дуги от 180° делятся надвое; "linear" — каждая дуга заменяется хордами G1 |
| [`arcTo(x, y, bulge)`](builder.md#функции) | [Builder](builder.md) | Дуга к точке через прогиб |
| [`arcToC(x, y, cx, cy, ccw = true)`](builder.md#функции) | [Builder](builder.md) | Дуга к точке по центру и направлению |
| [`arcTolerance`](post.md#поля) | [Post](post.md) | Наибольшее отклонение хорды от дуги для "linear", мм |
| [`arcToR(x, y, r, large = false)`](builder.md#arctorx-y-r-large) | [Builder](builder.md) | Дуга к точке по радиусу. |
| [`arcTurns`](file.md#вывод) | [File](file.md) | Пост принимает несколько витков спирали одной строкой, со словом P |
| [`area`](path.md#свойства) | [Path](path.md) | Площадь внутри замкнутого пути, мм²; больше нуля — обход против часовой. |
| [`area`](region.md#свойства-и-данные) | [Region](region.md) | Площадь, мм² |
| [`area(region)`](tp.md#результат) | [Tp](tp.md) | Что снято: область закрашивается на сцене, а способ вывода «карман» связывает витки на глубине только внутри неё |

## B

| Имя | Класс | Что это |
|---|---|---|
| [`begin(x, y)`](shape.md#функции) | [Shape](shape.md) | Начинает контур в точке и возвращает его построитель |
| [`boardThickness`](properties.md#свойства) | [Properties](properties.md) | Толщина платы, мм |
| [`bodies()`](region.md#форма) | [Region](region.md) | Тела по одному |
| [`bottom`](path.md#bounds) | [Bounds](path.md#bounds) | Наименьшая и наибольшая Y: ось Y направлена вверх, но top меньше bottom |
| [`bounds`](lines.md#свойства-и-данные) | [Lines](lines.md) | Габарит всех путей |
| [`bounds`](path.md#свойства) | [Path](path.md) | Габарит |
| [`bounds`](region.md#свойства-и-данные) | [Region](region.md) | Габарит |
| [`bridge`](bridges.md#piece) | [Piece](bridges.md#piece) | Кусок лежит на мостике |
| [`bulge(x1, y1, x2, y2, cx, cy, ccw = true)`](geo.md#дуги-и-углы) | [Geo](geo.md) | Прогиб дуги из первой точки во вторую вокруг центра; ccw — против часовой |
| [`bulge`](path.md#point) | [Point](path.md#point) | Прогиб сегмента, который начинается в этой вершине: 0 — отрезок, иначе дуга |

## C

| Имя | Класс | Что это |
|---|---|---|
| [`chain(path)`](bridges.md#функции) | [Bridges](bridges.md) | Куски пути по порядку обхода. |
| [`chamfer`](file.md#сверловка-и-резьба) | [File](file.md) | Резьба: снять фаску резьбофрезой |
| [`circle`](file.md#сверловка-и-резьба) | [File](file.md) | Резьба: полный круг на дне |
| [`circle(cx, cy, diameter)`](geo.md#построение) | [Geo](geo.md) | Окружность по центру и диаметру |
| [`circle(cx, cy, diameter)`](shape.md#функции) | [Shape](shape.md) | Окружность по центру и диаметру, обход против часовой. |
| [`clearance`](properties.md#свойства) | [Properties](properties.md) | Безопасная высота Z: переезды между траекториями |
| [`climb`](file.md#сверловка-и-резьба) | [File](file.md) | Резьба: фрезерование попутное |
| [`close()`](builder.md#close) | [Builder](builder.md) | Замыкает контур |
| [`closed`](path.md#свойства) | [Path](path.md) | Путь замкнут: из последней вершины идёт сегмент в первую |
| [`comment(text)`](file.md#вывод) | [File](file.md) | Комментарий в виде, который задаёт пост |
| [`comment`](post.md#поля) | [Post](post.md) | Вид комментариев: ; или () |
| [`contains(x, y)`](region.md#форма) | [Region](region.md) | Точка внутри области. |
| [`contours()`](region.md#форма) | [Region](region.md) | Граница: внешние контуры и отверстия |
| [`copperThickness`](properties.md#свойства) | [Properties](properties.md) | Толщина меди, мм |
| [`count`](lines.md#свойства-и-данные) | [Lines](lines.md) | Число путей |
| [`count`](region.md#свойства-и-данные) | [Region](region.md) | Число тел |
| [`cut(lines, depth)`](tp.md#результат) | [Tp](tp.md) | Одна врезка: инструмент опускается один раз и проходит все эти линии |
| [`cutEach(lines, depth)`](tp.md#результат) | [Tp](tp.md) | Каждая линия — своя врезка |
| [`cutouts(margin, frame)`](region.md#шаги-обработки) | [Region](region.md) | Вырезы: что осталось от габаритной рамки с полем margin после вычитания области. |
| [`cuttingSpeed`](tool.md#свойства) | [Tool](tool.md) | Скорость резания, м/мин; 0 — обороты заданы вручную |

## D

| Имя | Класс | Что это |
|---|---|---|
| [`decimals`](option.md#поля) | [Option](option.md) | Число знаков после запятой для "number". |
| [`default`](option.md#поля) | [Option](option.md) | Значение по умолчанию. |
| [`deg2rad(deg)`](geo.md#дуги-и-углы) | [Geo](geo.md) | Градусы в радианы |
| [`depth`](tp.md#исходное-и-задание) | [Tp](tp.md) | Глубина из формы, мм |
| [`depths`](ctx.md#holes) | [Holes](ctx.md#holes) | Z проходов, последний — дно |
| [`depthsOf(depths, i)`](common.md) | [common_gcode.js](common.md) | Глубины группы i: depths — один список на все группы или функция от номера |
| [`description`](post.md#поля) | [Post](post.md) | Описание под списком |
| [`diameter`](tool.md#свойства) | [Tool](tool.md) | Диаметр на глубине реза, мм. |
| [`diameterAt(height)`](tool.md#функции) | [Tool](tool.md) | Диаметр на высоте height от кончика, мм |
| [`direction()`](lines.md#шаги-обработки) | [Lines](lines.md) | Разворот по направлению из формы: встречное — развернуть |
| [`direction`](tp.md#исходное-и-задание) | [Tp](tp.md) | Направление из формы: "climb" — попутное, "conventional" — встречное |
| [`dogBones(convent)`](lines.md#шаги-обработки) | [Lines](lines.md) | Нырки по биссектрисе во внутренних прямых углах — встроенная «подрезка углов» профиля. |
| [`down`](bridges.md#hump) | [Hump](bridges.md#hump) | Кусок спуска |
| [`drill()`](post.md#drillctx-holes) | [Post](post.md) | Циклы сверления: функция возвращает строки цикла. |
| [`drillCycle(points, depths, fullRetract)`](file.md#вывод) | [File](file.md) | Записать отверстия циклом поста. |

## E

| Имя | Класс | Что это |
|---|---|---|
| [`each()`](lines.md#шаги-обработки) | [Lines](lines.md) | Каждая линия отдельно |
| [`empty`](lines.md#свойства-и-данные) | [Lines](lines.md) | Путей нет |
| [`empty`](region.md#свойства-и-данные) | [Region](region.md) | Область пуста |
| [`end()`](builder.md#функции) | [Builder](builder.md) | Оставляет контур открытым. |
| [`endPath()`](file.md#вывод) | [File](file.md) | Отход с подъёмом на безопасную высоту |
| [`error(text)`](tp.md#ход-и-ошибки) | [Tp](tp.md) | Остановить расчёт с этим сообщением |
| [`exclude(a, b, …)`](geo.md#булевы-операции) | [Geo](geo.md) | Исключение: что есть только в одном из двух |
| [`exclude(other, …)`](region.md#булевы-операции) | [Region](region.md) | Исключение: что есть только в одной из двух |
| [`ext`](file.md#траектории-и-глубины) | [File](file.md) | Дополнительный объект обработки; у профиля — мостики, у остальных его нет |
| [`extension`](post.md#поля) | [Post](post.md) | Расширение файла УП |

## F

| Имя | Класс | Что это |
|---|---|---|
| [`feed`](ctx.md#holes) | [Holes](ctx.md#holes) | Подача |
| [`feedPerTurn`](tool.md#свойства) | [Tool](tool.md) | Подача на оборот, мм |
| [`feedRate`](ctx.md#свойства) | [Ctx](ctx.md) | Подача, мм/мин |
| [`feedRate`](file.md#инструмент-и-уп) | [File](file.md) | Рабочая подача, мм/мин |
| [`feedRate`](tool.md#свойства) | [Tool](tool.md) | Рабочая подача, мм/мин |
| [`fillArea(forbidden, minFeature)`](region.md#шаги-обработки) | [Region](region.md) | Область для середины фрезы: тела, сжатые на радиус, без области forbidden и кусков мельче minFeature |
| [`filter(fn)`](lines.md#перебор) | [Lines](lines.md) | Только пути, для которых функция вернула true |
| [`finish(lines)`](tp.md#результат) | [Tp](tp.md) | Чистовой проход по этим линиям |
| [`finishFrom`](file.md#траектории-и-глубины) | [File](file.md) | Номер первой чистовой группы; чистового нет — число всех групп |
| [`finishingTile(file, pathss, from)`](common.md) | [common_gcode.js](common.md) | Чистовой проход: группы, начиная с from |
| [`flat`](bridges.md#hump) | [Hump](bridges.md#hump) | Кусок полки; null — полки нет |
| [`flatten(tolerance = 0.005)`](lines.md#форма) | [Lines](lines.md) | Дуги хордами со стрелой не больше tolerance |
| [`flutes`](tool.md#свойства) | [Tool](tool.md) | Число зубьев |
| [`fmtF(feed)`](file.md#слова-кадра) | [File](file.md) | Слово F с числом: подача |
| [`fmtI(i)`](file.md#слова-кадра) | [File](file.md) | Слово I с числом: центр дуги по X от её начала |
| [`fmtJ(j)`](file.md#слова-кадра) | [File](file.md) | Слово J с числом: центр дуги по Y от её начала |
| [`fmtS(speed)`](file.md#слова-кадра) | [File](file.md) | Слово S с числом: обороты или мощность |
| [`fmtX(x)`](file.md#слова-кадра) | [File](file.md) | Слово X с числом |
| [`fmtY(y)`](file.md#слова-кадра) | [File](file.md) | Слово Y с числом |
| [`fmtZ(z)`](file.md#слова-кадра) | [File](file.md) | Слово Z с числом |
| [`footer()`](post.md#поля) | [Post](post.md) | Концовка программы |
| [`forEach(fn)`](lines.md#перебор) | [Lines](lines.md) | Вызвать функцию для каждого пути; линии не меняются |
| [`forEachTile(file, callback, finishCallback)`](common.md) | [common_gcode.js](common.md) | Обойти копии раскладки: callback(file, pathss) зовётся для каждой, pathss — её черновые группы. |
| [`format`](post.md#поля) | [Post](post.md) | Формат кадра. |
| [`formatted(words)`](file.md#formattedwords) | [File](file.md) | Кадр из массива слов: убирает повторы, пишет дуги по посту, учитывает перекос осей |
| [`fullRetract`](ctx.md#holes) | [Holes](ctx.md#holes) | Между проходами сверло должно выйти из отверстия полностью |

## G

| Имя | Класс | Что это |
|---|---|---|
| [`g0()`](file.md#слова-кадра) | [File](file.md) | Слово G0: быстрое перемещение |
| [`g1()`](file.md#слова-кадра) | [File](file.md) | Слово G1: прямая на рабочей подаче |
| [`g2()`](file.md#слова-кадра) | [File](file.md) | Слово G2: дуга по часовой |
| [`g3()`](file.md#слова-кадра) | [File](file.md) | Слово G3: дуга против часовой |
| [`getDepths()`](file.md#траектории-и-глубины) | [File](file.md) | Z проходов по глубине, от верхнего к дну: числа меньше нуля |
| [`getDepthsTo(depth)`](file.md#траектории-и-глубины) | [File](file.md) | То же до своей глубины — положительной, от поверхности |
| [`getFinishDepths()`](file.md#траектории-и-глубины) | [File](file.md) | Z чистового прохода |
| [`getToolPaths(ox, oy)`](file.md#траектории-и-глубины) | [File](file.md) | Траектории, сдвинутые на ox, oy — копию раскладки: массив групп, в группе — пути. |
| [`glue`](properties.md#свойства) | [Properties](properties.md) | Клей, мм: на таком расстоянии сшиваются концы линий |
| [`glue`](tp.md#исходное-и-задание) | [Tp](tp.md) | Клей проекта, мм: на таком расстоянии сшиваются концы линий |
| [`group`](option.md#поля) | [Option](option.md) | Это не параметр, а группа: здесь её заголовок, строка или подписи по языкам |

## H

| Имя | Класс | Что это |
|---|---|---|
| [`hasBridges`](bridges.md#свойства) | [Bridges](bridges.md) | У этой УП есть мостики |
| [`header()`](post.md#поля) | [Post](post.md) | Шапка программы |
| [`height`](path.md#bounds) | [Bounds](path.md#bounds) | Ширина и высота |
| [`helix`](post.md#поля) | [Post](post.md) | Сколько спирали контроллер берёт одной командой: "half", "turn", "turns". |
| [`holes`](region.md#body) | [Body](region.md#body) | Отверстия |
| [`home`](properties.md#свойства) | [Properties](properties.md) | Маркер «Дом» |

## I

| Имя | Класс | Что это |
|---|---|---|
| [`id`](tool.md#свойства) | [Tool](tool.md) | Номер в базе инструментов |
| [`idle`](path.md#свойства) | [Path](path.md) | Холостой ход: разгон быстрого растра у лазера, пишется с S0. |
| [`index`](tool.md#свойства) | [Tool](tool.md) | Который из выбранных инструментов, с нуля. |
| [`innerLoops(limit)`](region.md#шаги-обработки) | [Region](region.md) | Витки внутрь от стенки, первый — на радиус фрезы от неё, шаг — из инструмента. |
| [`inside`](file.md#сверловка-и-резьба) | [File](file.md) | Резьба внутренняя, в отверстии; иначе наружная |
| [`intersect(a, b, …)`](geo.md#булевы-операции) | [Geo](geo.md) | Пересечение: что есть и в первом, и в остальных |
| [`intersect(region, …)`](lines.md#форма) | [Lines](lines.md) | Обрезать: то, что внутри области |
| [`intersect(other, …)`](region.md#булевы-операции) | [Region](region.md) | Пересечение с другими областями |

## K

| Имя | Класс | Что это |
|---|---|---|
| [`keepOut`](region.md#outline) | [Outline](region.md#outline) | Куда дальше заходить нельзя |

## L

| Имя | Класс | Что это |
|---|---|---|
| [`label`](option.md#поля) | [Option](option.md) | Подпись: строка или подписи по языкам { en: "…", ru: "…" }. |
| [`laser`](ctx.md#свойства) | [Ctx](ctx.md) | УП для лазера |
| [`laser`](file.md#инструмент-и-уп) | [File](file.md) | Инструмент — лазер |
| [`laser`](tp.md#исходное-и-задание) | [Tp](tp.md) | Инструмент — лазер |
| [`laserOff()`](file.md#вывод) | [File](file.md) | Строки поста: выключить лазер |
| [`laserOff()`](post.md#поля) | [Post](post.md) | Выключение лазера |
| [`laserOn(dynamic)`](file.md#вывод) | [File](file.md) | Строки поста: включить лазер; dynamic — динамическая мощность |
| [`laserOn()`](post.md#поля) | [Post](post.md) | Включение лазера; второй параметр функции, dynamic, — динамическая мощность |
| [`laserTile(file, pathss)`](common.md) | [common_gcode.js](common.md) | Лазер: каждая кривая — один проход |
| [`left`](path.md#bounds) | [Bounds](path.md#bounds) | Наименьшая и наибольшая X |
| [`leftHand`](file.md#сверловка-и-резьба) | [File](file.md) | Резьба левая |
| [`length`](lines.md#свойства-и-данные) | [Lines](lines.md) | Общая длина, мм |
| [`length`](path.md#свойства) | [Path](path.md) | Длина, мм |
| [`length`](tool.md#свойства) | [Tool](tool.md) | Длина режущей кромки, мм |
| [`line(x1, y1, x2, y2)`](shape.md#функции) | [Shape](shape.md) | Отрезок, открытый контур из двух точек |
| [`lineNumbers`](post.md#поля) | [Post](post.md) | Нумерация кадров: false или { start: 10, step: 10 } |
| [`lines(data)`](geo.md#построение) | [Geo](geo.md) | Линии из пути, области или массива путей. |
| [`lineTo(x, y)`](builder.md#функции) | [Builder](builder.md) | Отрезок к точке |
| [`linkIsFree(i, x1, y1, x2, y2)`](file.md#траектории-и-глубины) | [File](file.md) | Можно ли пройти от точки к точке на глубине, не срезав лишнего: полоса фрезы целиком лежит в том, что выбирают траектории группы i. |
| [`loops`](region.md#outline) | [Outline](region.md#outline) | Петли обхода |
| [`loops(step, limit, base)`](region.md#шаги-обработки) | [Region](region.md) | Концентрические петли с шагом step между ними: step < 0 — внутрь, пока есть место, step > 0 — наружу, limit штук. |

## M

| Имя | Класс | Что это |
|---|---|---|
| [`map(fn)`](lines.md#mapfn) | [Lines](lines.md) | Каждый путь — через свою функцию: путь → путь, массив путей или null (выбросить) |
| [`materialLeft`](tp.md#исходное-и-задание) | [Tp](tp.md) | У контуров после order(): деталь слева по ходу |
| [`max`](option.md#поля) | [Option](option.md) | Верхний предел для "number". |
| [`merge(glue, loops)`](lines.md#шаги-обработки) | [Lines](lines.md) | Склейка линий, концы которых не дальше glue; loops = true — замыкать сошедшиеся |
| [`message(text)`](tp.md#ход-и-ошибки) | [Tp](tp.md) | Подпись хода расчёта |
| [`millingPocketTile(file, pathss, levels)`](common.md) | [common_gcode.js](common.md) | Карман: витки одной группы связываются на глубине там, где переезд не срезает лишнего |
| [`millingProfileTile(file, pathss, levels)`](common.md) | [common_gcode.js](common.md) | Профиль: замкнутый контур — по спирали или с врезанием на каждом проходе, открытый — туда и обратно |
| [`millingRasterTile(file, pathss, levels)`](common.md) | [common_gcode.js](common.md) | Растр: каждая строка — отдельный проход на каждой глубине |
| [`min`](option.md#поля) | [Option](option.md) | Нижний предел для "number". |

## N

| Имя | Класс | Что это |
|---|---|---|
| [`name`](ctx.md#свойства) | [Ctx](ctx.md) | Имя файла УП |
| [`name`](file.md#инструмент-и-уп) | [File](file.md) | Имя файла УП |
| [`name`](option.md#поля) | [Option](option.md) | Имя: под ним значение приходит в скрипт и хранится |
| [`name`](post.md#поля) | [Post](post.md) | Название в списке. |
| [`name`](tool.md#свойства) | [Tool](tool.md) | Имя |
| [`nearest(point)`](lines.md#шаги-обработки) | [Lines](lines.md) | От ближайшей к ближайшей, начиная от точки point — обычно tp.start |
| [`note`](tool.md#свойства) | [Tool](tool.md) | Примечание |
| [`notTile`](file.md#траектории-и-глубины) | [File](file.md) | Не раскладывать копии, даже если раскладка включена |

## O

| Имя | Класс | Что это |
|---|---|---|
| [`offset(delta)`](lines.md#offsetdelta) | [Lines](lines.md) | Полоса шириной delta вокруг линий |
| [`offset(delta)`](region.md#offsetdelta) | [Region](region.md) | Область, раздутая (delta > 0) или сжатая (delta < 0). |
| [`open()`](tp.md#исходное-и-задание) | [Tp](tp.md) | Выделенные открытые линии |
| [`options`](ctx.md#свойства) | [Ctx](ctx.md) | Значения параметров поста по именам |
| [`options`](file.md#траектории-и-глубины) | [File](file.md) | Значения параметров, которые скрипт объявил в options: file.options.retract |
| [`options`](option.md#поля) | [Option](option.md) | Параметры и вложенные группы этой группы |
| [`options`](post.md#поля) | [Post](post.md) | Параметры поста. |
| [`order(mode)`](lines.md#шаги-обработки) | [Lines](lines.md) | Контуры профиля в порядке обхода (изнутри наружу), развёрнутые по стороне и направлению из формы. |
| [`outer`](region.md#body) | [Body](region.md#body) | Внешний контур |
| [`outline()`](region.md#шаги-обработки) | [Region](region.md) | Обход детали снаружи на радиус от силуэта |

## P

| Имя | Класс | Что это |
|---|---|---|
| [`param(name)`](file.md#траектории-и-глубины) | [File](file.md) | Параметр УП по имени; нет такого — undefined |
| [`passDepth`](tool.md#свойства) | [Tool](tool.md) | Проход по глубине, мм; у резьбофрезы — шаг резьбы |
| [`passes()`](tp.md#результат) | [Tp](tp.md) | Уже отданные врезки |
| [`path(points, closed = true)`](geo.md#pathpoints-closed) | [Geo](geo.md) | Путь из списка точек |
| [`path`](bridges.md#piece) | [Piece](bridges.md#piece) | Кусок пути |
| [`pathLines(path, depth)`](file.md#pathlinespath-depth) | [File](file.md) | Строки G-кода пути. |
| [`peck`](ctx.md#holes) | [Holes](ctx.md#holes) | Шаг прохода (слово Q) |
| [`pins`](properties.md#свойства) | [Properties](properties.md) | Четыре штифта |
| [`pinsPlaced`](properties.md#свойства) | [Properties](properties.md) | Штифты расставлены |
| [`pinsUsed`](properties.md#свойства) | [Properties](properties.md) | Какие из штифтов включены |
| [`plunge`](properties.md#свойства) | [Properties](properties.md) | Высота погружения Z: до неё инструмент опускается быстро |
| [`plungeRate`](ctx.md#свойства) | [Ctx](ctx.md) | Скорость врезания, мм/мин |
| [`plungeRate`](file.md#инструмент-и-уп) | [File](file.md) | Скорость врезания, мм/мин |
| [`plungeRate`](tool.md#свойства) | [Tool](tool.md) | Скорость врезания, мм/мин |
| [`plungeTo(file, depth)`](common.md) | [common_gcode.js](common.md) | Врезание на месте до Z depth |
| [`pocketBodies(side)`](region.md#шаги-обработки) | [Region](region.md) | Что выбирает карман со стороны side: изнутри — сами тела, снаружи — всё, что ими не занято |
| [`points`](ctx.md#holes) | [Holes](ctx.md#holes) | Отверстия по порядку: { x, y } |
| [`points`](path.md#свойства) | [Path](path.md) | Вершины по порядку |
| [`polar(radius, deg)`](geo.md#дуги-и-углы) | [Geo](geo.md) | Точка на окружности вокруг (0, 0) |
| [`polyline(points, closed = false)`](shape.md#polylinepoints-closed) | [Shape](shape.md) | Контур из массива точек [x, y], [x, y, bulge] или { x, y, bulge } |
| [`profileGenerate(file)`](common.md) | [common_gcode.js](common.md) | Вся обработка вида «профиль»: лазер или фреза |
| [`programName`](ctx.md#свойства) | [Ctx](ctx.md) | Имя программы |
| [`programName`](file.md#инструмент-и-уп) | [File](file.md) | Имя программы |
| [`progress(value, max)`](tp.md#ход-и-ошибки) | [Tp](tp.md) | Полоса хода расчёта: сделано value из max |
| [`properties`](ctx.md#свойства) | [Ctx](ctx.md) | Свойства проекта: высоты, раскладка, маркеры |
| [`properties`](file.md#инструмент-и-уп) | [File](file.md) | Свойства проекта |

## R

| Имя | Класс | Что это |
|---|---|---|
| [`rad2deg(rad)`](geo.md#дуги-и-углы) | [Geo](geo.md) | Радианы в градусы |
| [`rectangle(cx, cy, width, height, angle = 0)`](geo.md#построение) | [Geo](geo.md) | Прямоугольник по центру и размерам, повёрнутый вокруг центра |
| [`rectangle(cx, cy, width, height, angleDeg = 0)`](shape.md#функции) | [Shape](shape.md) | Прямоугольник по центру и размерам, повёрнутый на angleDeg вокруг центра. |
| [`region(data)`](geo.md#regiondata) | [Geo](geo.md) | Область из путей, линий или массива { outer, holes }. |
| [`removeSmall(size)`](region.md#форма) | [Region](region.md) | Без мелочи: кусков меньше круга радиусом size |
| [`retract`](ctx.md#holes) | [Holes](ctx.md#holes) | Высота погружения Z — до неё сверло идёт быстро (слово R) |
| [`reversed(on = true)`](lines.md#форма) | [Lines](lines.md) | Каждая линия в обратную сторону; on = false — как есть |
| [`reversed()`](path.md#функции) | [Path](path.md) | Тот же путь в обратную сторону |
| [`right`](path.md#bounds) | [Bounds](path.md#bounds) | Наименьшая и наибольшая X |

## S

| Имя | Класс | Что это |
|---|---|---|
| [`safeZ`](properties.md#свойства) | [Properties](properties.md) | Безопасная Z: подъём в начале и в конце программы |
| [`setPasses(groups, depths)`](tp.md#результат) | [Tp](tp.md) | Заменить врезки: groups — массив линий, например из lines.stack() |
| [`side`](tp.md#исходное-и-задание) | [Tp](tp.md) | Сторона из формы: "outer", "inner", "on" |
| [`slotMilling`](file.md#сверловка-и-резьба) | [File](file.md) | Сверловка: траектории — пазы под фрезу, а не центры отверстий |
| [`solid()`](region.md#форма) | [Region](region.md) | Силуэт: те же тела без отверстий |
| [`solidLines()`](lines.md#шаги-обработки) | [Lines](lines.md) | Без линий короче двух вершин |
| [`sortBy(fn)`](lines.md#перебор) | [Lines](lines.md) | По возрастанию числа, которое функция вернула для пути |
| [`source()`](tp.md#исходное-и-задание) | [Tp](tp.md) | Выделенные замкнутые контуры |
| [`spacingX`](properties.md#свойства) | [Properties](properties.md) | Промежуток между копиями по X, мм |
| [`spacingY`](properties.md#свойства) | [Properties](properties.md) | Промежуток между копиями по Y, мм |
| [`spindleOff()`](file.md#вывод) | [File](file.md) | Строки поста: выключить шпиндель |
| [`spindleOff()`](post.md#поля) | [Post](post.md) | Выключение шпинделя |
| [`spindleOn()`](file.md#вывод) | [File](file.md) | Строки поста: включить шпиндель |
| [`spindleOn()`](post.md#поля) | [Post](post.md) | Включение шпинделя |
| [`spindleSpeed`](ctx.md#свойства) | [Ctx](ctx.md) | Обороты шпинделя; у лазера — мощность |
| [`spindleSpeed`](file.md#инструмент-и-уп) | [File](file.md) | Обороты шпинделя, об/мин |
| [`spindleSpeed`](tool.md#свойства) | [Tool](tool.md) | Обороты шпинделя, об/мин; у лазера — мощность |
| [`spiralRamp`](file.md#траектории-и-глубины) | [File](file.md) | Врезание по спирали вдоль контура, а не вертикально |
| [`split(path)`](bridges.md#функции) | [Bridges](bridges.md) | Горб над мостиком: подъём, полка и спуск |
| [`stack()`](lines.md#шаги-обработки) | [Lines](lines.md) | Петли по врезкам: вложенные, отстоящие не дальше диаметра, идут одной цепочкой изнутри наружу |
| [`start`](tp.md#исходное-и-задание) | [Tp](tp.md) | Точка, от которой считать «ближайшее»: туда инструмент приходит перед программой |
| [`startPath(x, y)`](file.md#вывод) | [File](file.md) | Подвод к началу траектории: переезд и спуск до поверхности |
| [`starts`](file.md#сверловка-и-резьба) | [File](file.md) | Число заходов резьбы |
| [`step`](option.md#поля) | [Option](option.md) | Шаг поля для "number". |
| [`stepOver`](tool.md#свойства) | [Tool](tool.md) | Шаг между проходами, мм |
| [`stepsX`](properties.md#свойства) | [Properties](properties.md) | Копий по X |
| [`stepsY`](properties.md#свойства) | [Properties](properties.md) | Копий по Y |
| [`strategy`](tp.md#результат) | [Tp](tp.md) | Способ вывода: "profile", "pocket", "raster" |
| [`strFeed`](file.md#слова-кадра) | [File](file.md) | Готовое слово F с рабочей подачей |
| [`strPlungeFeed`](file.md#слова-кадра) | [File](file.md) | Готовое слово F со скоростью врезания |
| [`strSpindle`](file.md#слова-кадра) | [File](file.md) | Готовое слово S с оборотами шпинделя |
| [`subtract(a, b, …)`](geo.md#булевы-операции) | [Geo](geo.md) | Разность: первое без всех остальных |
| [`subtract(region, …)`](lines.md#subtractregion) | [Lines](lines.md) | Обрезать: то, что вне области |
| [`subtract(other, …)`](region.md#булевы-операции) | [Region](region.md) | Разность: без других областей |
| [`swept()`](lines.md#шаги-обработки) | [Lines](lines.md) | Полоса, которую снимает инструмент, идя по линиям |
| [`swept`](region.md#outline) | [Outline](region.md#outline) | Полоса, которую эти петли снимают |

## T

| Имя | Класс | Что это |
|---|---|---|
| [`tabTop`](bridges.md#свойства) | [Bridges](bridges.md) | Z верха мостика; 0 — мостик на всю глубину реза |
| [`threadHoleDiam`](file.md#сверловка-и-резьба) | [File](file.md) | Диаметр отверстия или стержня под резьбу, мм |
| [`threadPitch`](file.md#сверловка-и-резьба) | [File](file.md) | Шаг резьбы, мм |
| [`tiling`](properties.md#свойства) | [Properties](properties.md) | Раскладка копий |
| [`tip`](option.md#поля) | [Option](option.md) | Пояснение во всплывающей подсказке: строка или { en: "…", ru: "…" } |
| [`toArray()`](lines.md#свойства-и-данные) | [Lines](lines.md) | Пути обычным массивом |
| [`toArray()`](region.md#свойства-и-данные) | [Region](region.md) | Тела обычными объектами JavaScript |
| [`tool`](ctx.md#свойства) | [Ctx](ctx.md) | Инструмент |
| [`tool`](file.md#инструмент-и-уп) | [File](file.md) | Инструмент; diameter — на глубине реза |
| [`tool`](tp.md#исходное-и-задание) | [Tp](tp.md) | Инструмент, которым считают |
| [`toolCount`](tp.md#исходное-и-задание) | [Tp](tp.md) | Сколько инструментов выбрано |
| [`top`](path.md#bounds) | [Bounds](path.md#bounds) | Наименьшая и наибольшая Y: ось Y направлена вверх, но top меньше bottom |
| [`trimEnds()`](lines.md#шаги-обработки) | [Lines](lines.md) | Открытые линии короче на радиус с каждого конца; что короче диаметра — убирается |
| [`type`](option.md#поля) | [Option](option.md) | "bool" — флажок, "number" — число, "choice" — список, "text" — несколько строк текста. |
| [`type`](tool.md#свойства) | [Tool](tool.md) | Вид: "drill" — сверло, "endMill" — концевая фреза, "engraver" — гравёр, "laser" — лазер, "threadMill" — резьбофреза |

## U

| Имя | Класс | Что это |
|---|---|---|
| [`unite(a, b, …)`](geo.md#unitea-b) | [Geo](geo.md) | Объединение |
| [`unite(other, …)`](region.md#булевы-операции) | [Region](region.md) | Объединение с другими областями |
| [`up`](bridges.md#hump) | [Hump](bridges.md#hump) | Кусок подъёма |

## V

| Имя | Класс | Что это |
|---|---|---|
| [`values`](option.md#поля) | [Option](option.md) | Варианты для "choice": строки или { value, label }, см. |
| [`view`](tp.md#результат) | [Tp](tp.md) | Вид на сцене |
| [`viewRect`](properties.md#свойства) | [Properties](properties.md) | Видимая часть сцены |

## W

| Имя | Класс | Что это |
|---|---|---|
| [`weld`](tp.md#исходное-и-задание) | [Tp](tp.md) | Допуск склейки концов строк, мм: ближе этого концы считаются одной точкой |
| [`width`](path.md#bounds) | [Bounds](path.md#bounds) | Ширина и высота |
| [`workRect`](properties.md#свойства) | [Properties](properties.md) | Рабочая область |

## X

| Имя | Класс | Что это |
|---|---|---|
| [`x`](path.md#point) | [Point](path.md#point) | Координаты, мм |

## Y

| Имя | Класс | Что это |
|---|---|---|
| [`y`](path.md#point) | [Point](path.md#point) | Координаты, мм |

## Z

| Имя | Класс | Что это |
|---|---|---|
| [`z`](file.md#вывод) | [File](file.md) | Текущая глубина. |
| [`zero`](properties.md#свойства) | [Properties](properties.md) | Маркер «Ноль» |
| [`zigzag(step, angle)`](region.md#шаги-обработки) | [Region](region.md) | Змейка: строки с шагом step под углом angle (градусы, по часовой), соединённые вдоль стенок |
