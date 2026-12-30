# Region

Область: одно или несколько тел с отверстиями и островами. Хранится точно, дуги остаются дугами.

**Где доступен:** [генерация УП](generate.md), [сценарии](toolpaths.md), [вставки](hooks.md), [фигуры](shapes.md).

**Как получить:** `tp.source()`, [`geo.region(…)`](geo.md#построение), любая булева операция, `offset()`. Во вставке — значение точек `source` и `area`.

Каждый вызов возвращает новую область и не трогает исходную, поэтому вызовы пишутся цепочкой:

```js
var paths = tp.source().offset(tp.tool.diameter).contours().order();
//          Region      → Region                → Lines     → Lines
```

## Булевы операции

<!-- script-api: Region -->
| Функция | Что делает | Возвращает |
|---|---|---|
| `region.unite(other, …)` | Объединение с другими областями | Region |
| `region.subtract(other, …)` | Разность: без других областей | Region |
| `region.intersect(other, …)` | Пересечение с другими областями | Region |
| `region.exclude(other, …)` | Исключение: что есть только в одной из двух | Region |

Операнд — область, замкнутый путь, линии или массив из них, см. [Geo](geo.md#unitea-b).

## Форма

<!-- script-api: Region -->
| Функция | Что делает | Возвращает |
|---|---|---|
| `region.offset(delta)` | Область, раздутая (`delta > 0`) или сжатая (`delta < 0`). `delta` — **полная ширина**: граница сдвигается на её половину | Region |
| `region.solid()` | Силуэт: те же тела без отверстий | Region |
| `region.removeSmall(size)` | Без мелочи: кусков меньше круга радиусом `size` | Region |
| `region.bodies()` | Тела по одному | массив Region |
| `region.contours()` | Граница: внешние контуры и отверстия | [Lines](lines.md) |
| `region.contains(x, y)` | Точка внутри области. Можно передать и точку: `contains({ x, y })` | `true` или `false` |

## Свойства и данные

<!-- script-api: Region -->
| | Что это | Тип |
|---|---|---|
| `region.count` | Число тел | число |
| `region.empty` | Область пуста | `true` или `false` |
| `region.area` | Площадь, мм² | число |
| `region.bounds` | Габарит | [Bounds](path.md#bounds) |
| `region.toArray()` | Тела обычными объектами JavaScript | массив [Body](#body) |

## Шаги обработки

Эти шаги знают инструмент и задание, поэтому есть только в [сценариях](toolpaths.md) и [вставках](hooks.md).

<!-- script-api: Region -->
| Функция | Что делает | Возвращает |
|---|---|---|
| `region.loops(step, limit, base)` | Концентрические петли с шагом `step` между ними: `step < 0` — внутрь, пока есть место, `step > 0` — наружу, `limit` штук. `base` — офсет первой петли (полная ширина) | [Lines](lines.md) |
| `region.innerLoops(limit)` | Витки внутрь от стенки, первый — на радиус фрезы от неё, шаг — из инструмента. `limit` — не больше стольких, 0 — до конца | [Lines](lines.md) |
| `region.zigzag(step, angle)` | Змейка: строки с шагом `step` под углом `angle` (градусы, по часовой), соединённые вдоль стенок | [Lines](lines.md) |
| `region.fillArea(forbidden, minFeature)` | Область для середины фрезы: тела, сжатые на радиус, без области `forbidden` и кусков мельче `minFeature` | Region |
| `region.outline()` | Обход детали снаружи на радиус от силуэта | [Outline](#outline) |
| `region.cutouts(margin, frame)` | Вырезы: что осталось от габаритной рамки с полем `margin` после вычитания области. Поле между рамкой и деталью вырезом не считается; `frame = true` — оставить и его | массив Region |
| `region.pocketBodies(side)` | Что выбирает карман со стороны `side`: изнутри — сами тела, снаружи — всё, что ими не занято | массив Region |

Массиву областей `fillArea` нужна свободной функцией: `tp.fillArea(bodies, forbidden, minFeature)`.

## Подробнее

### offset(delta)

Середина фрезы, которая касается края области снаружи, идёт по `region.offset(d).contours()`, где `d` — диаметр фрезы, изнутри — по `region.offset(-d).contours()`. Углы наружу скругляются дугами.

Слишком сильное сжатие даёт пустую область. Проверяйте `empty`, если это важно.

### Body

Тело из `region.toArray()`. Массив таких тел [`geo.region()`](geo.md#regiondata) собирает обратно в область.

<!-- script-api: Body -->
| | Что это | Тип |
|---|---|---|
| `body.outer` | Внешний контур | [Path](path.md) |
| `body.holes` | Отверстия | массив [Path](path.md) |

### Outline

То, что возвращает `region.outline()`.

<!-- script-api: Outline -->
| | Что это | Тип |
|---|---|---|
| `outline.loops` | Петли обхода | [Lines](lines.md) |
| `outline.swept` | Полоса, которую эти петли снимают | Region |
| `outline.keepOut` | Куда дальше заходить нельзя | Region |

## См. также

- [Geo](geo.md): построить область
- [Lines](lines.md): что дальше делать с контурами
- [Tp](tp.md): отдать результат обработке
