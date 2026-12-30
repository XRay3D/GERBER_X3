# Bridges

Мостики профиля. Программа режет путь на куски по кругам мостиков, а скрипт решает, как их проходить.

**Где доступен:** [генерация УП](generate.md), только у профиля (`profile.js`).

**Как получить:** `file.ext`. У других обработок `file.ext` — `undefined`.

```js
var ext = file.ext;
if (ext && ext.hasBridges)
    ext.chain(path).forEach(function (piece) {
        appendLines(file, file.pathLines(piece.path));     // piece.bridge — кусок на мостике
    });
```

## Свойства

<!-- script-api: Bridges -->
| | Что это | Тип |
|---|---|---|
| `ext.hasBridges` | У этой УП есть мостики | `true` или `false` |
| `ext.tabTop` | Z верха мостика; 0 — мостик на всю глубину реза | число |

## Функции

<!-- script-api: Bridges -->
| Функция | Что делает | Возвращает |
|---|---|---|
| `ext.chain(path)` | Куски пути по порядку обхода. Начало замкнутого пути может переехать: обход идёт с начала первого куска | массив [Piece](#piece) |
| `ext.split(path)` | Горб над мостиком: подъём, полка и спуск | [Hump](#hump) |

## Подробнее

### Piece

Кусок пути между краями мостиков или на самом мостике: элемент массива, который отдаёт `ext.chain()`.

<!-- script-api: Piece -->
| | Что это | Тип |
|---|---|---|
| `piece.path` | Кусок пути | [Path](path.md) |
| `piece.bridge` | Кусок лежит на мостике | `true` или `false` |

### Hump

Путь над мостиком из трёх кусков, который отдаёт `ext.split()`.

<!-- script-api: Hump -->
| | Что это | Тип |
|---|---|---|
| `hump.up` | Кусок подъёма | [Path](path.md) |
| `hump.flat` | Кусок полки; `null` — полки нет | [Path](path.md) |
| `hump.down` | Кусок спуска | [Path](path.md) |

## См. также

- [Мостики](help:gcprofile/bridges.md) в справке профиля
- [File](file.md#pathlinespath-depth)
