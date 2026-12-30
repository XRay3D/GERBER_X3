# Properties

Свойства проекта — то, что задано на панели [«Свойства G-кода»](help:gcode/properties.md). Только для чтения.

**Где доступен:** [генерация УП](generate.md), [постпроцессоры](postprocessor.md).

**Как получить:** `file.properties`, `ctx.properties`.

## Свойства

<!-- script-api: Properties, properties.tiling: Properties.tiling -->
| | Что это | Тип |
|---|---|---|
| `properties.safeZ` | **Безопасная Z**: подъём в начале и в конце программы | число |
| `properties.clearance` | **Безопасная высота Z**: переезды между траекториями | число |
| `properties.plunge` | **Высота погружения Z**: до неё инструмент опускается быстро | число |
| `properties.boardThickness` | Толщина платы, мм | число |
| `properties.copperThickness` | Толщина меди, мм | число |
| `properties.glue` | Клей, мм: на таком расстоянии сшиваются концы линий | число |
| `properties.home` | Маркер «Дом» | `{ x, y }` |
| `properties.zero` | Маркер «Ноль» | `{ x, y }` |
| `properties.pins` | Четыре штифта | массив `{ x, y }` |
| `properties.pinsUsed` | Какие из штифтов включены | массив |
| `properties.pinsPlaced` | Штифты расставлены | `true` или `false` |
| `properties.workRect` | Рабочая область | `{ x, y, width, height }` |
| `properties.viewRect` | Видимая часть сцены | `{ x, y, width, height }` |
| `properties.tiling` | Раскладка копий | объект |
| `properties.tiling.stepsX` | Копий по X | число |
| `properties.tiling.stepsY` | Копий по Y | число |
| `properties.tiling.spacingX` | Промежуток между копиями по X, мм | число |
| `properties.tiling.spacingY` | Промежуток между копиями по Y, мм | число |

## См. также

- [File](file.md), [Ctx](ctx.md)
