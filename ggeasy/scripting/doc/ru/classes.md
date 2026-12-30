# Все классы

По алфавиту. Готовые функции скриптов генерации — отдельно, в [common_gcode.js](common.md).

| Класс | Что это | Где доступен |
|---|---|---|
| [Body](region.md#body) | Тело из `region.toArray()`. | [генерация УП](generate.md), [вставки](hooks.md), [сценарии](toolpaths.md), [фигуры](shapes.md) |
| [Bounds](path.md#bounds) | Габарит пути, линий или области, мм. | [генерация УП](generate.md), [вставки](hooks.md), [сценарии](toolpaths.md), [фигуры](shapes.md) |
| [Bridges](bridges.md) | Мостики профиля. | [генерация УП](generate.md) |
| [Builder](builder.md) | Построитель контура фигуры: ведёт линию от точки к точке. | [фигуры](shapes.md) |
| [Ctx](ctx.md) | То, что видит постпроцессор: сведения об УП. | [постпроцессоры](postprocessor.md) |
| [File](file.md) | Объект скрипта генерации: траектории, глубины, вывод строк G-кода и всё об этой УП. | [генерация УП](generate.md) |
| [Geo](geo.md) | Объект `geo` строит области, линии и пути и выполняет над ними булевы операции. | [генерация УП](generate.md), [вставки](hooks.md), [сценарии](toolpaths.md), [фигуры](shapes.md) |
| [Holes](ctx.md#holes) | Отверстия для [`post.drill(ctx, holes)`](post.md#drillctx-holes). | [постпроцессоры](postprocessor.md) |
| [Hump](bridges.md#hump) | Путь над мостиком из трёх кусков, который отдаёт `ext.split()`. | [генерация УП](generate.md) |
| [Lines](lines.md) | Набор путей: замкнутые контуры и открытые линии, по порядку. | [генерация УП](generate.md), [вставки](hooks.md), [сценарии](toolpaths.md), [фигуры](shapes.md) |
| [Option](option.md) | Параметр скрипта. | [генерация УП](generate.md), [постпроцессоры](postprocessor.md), [вставки](hooks.md), [сценарии](toolpaths.md), [фигуры](shapes.md) |
| [Outline](region.md#outline) | То, что возвращает `region.outline()`. | [вставки](hooks.md), [сценарии](toolpaths.md) |
| [Path](path.md) | Один путь: замкнутый контур или открытая линия. | [генерация УП](generate.md), [вставки](hooks.md), [сценарии](toolpaths.md), [фигуры](shapes.md) |
| [Piece](bridges.md#piece) | Кусок пути между краями мостиков или на самом мостике: элемент массива, который отдаёт `ext.chain()`. | [генерация УП](generate.md) |
| [Point](path.md#point) | Вершина пути. | [генерация УП](generate.md), [вставки](hooks.md), [сценарии](toolpaths.md), [фигуры](shapes.md) |
| [Post](post.md) | Описание диалекта G-кода: слова кадра, запись дуг, шапка, концовка и коды шпинделя. | [постпроцессоры](postprocessor.md) |
| [Properties](properties.md) | Свойства проекта — то, что задано на панели [«Свойства G-кода»](help:gcode/properties.md). | [генерация УП](generate.md), [постпроцессоры](postprocessor.md) |
| [Region](region.md) | Область: одно или несколько тел с отверстиями и островами. | [генерация УП](generate.md), [вставки](hooks.md), [сценарии](toolpaths.md), [фигуры](shapes.md) |
| [Shape](shape.md) | Построение фигуры: каждый вызов добавляет контур. | [фигуры](shapes.md) |
| [Tool](tool.md) | Инструмент из [базы инструментов](help:tooldatabase/index.md). | [генерация УП](generate.md), [постпроцессоры](postprocessor.md), [вставки](hooks.md), [сценарии](toolpaths.md) |
| [Tp](tp.md) | Расчёт обработки: что выделено, чем и как глубоко режем, и куда отдать результат. | [вставки](hooks.md), [сценарии](toolpaths.md) |
