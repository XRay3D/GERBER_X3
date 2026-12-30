# Постпроцессор

Постпроцессор (пост) описывает диалект G-кода: как записываются слова и дуги, что стоит в шапке и концовке, какими командами включается шпиндель или лазер. Что резать и в каком порядке, решает не он, а [скрипт генерации](generate.md). Выбор готового поста и его параметров — на странице [Постпроцессоры](help:gcode/posts.md).

## Устройство поста

Проще всего скопировать похожий пост под новым именем и поправить его: это делает [редактор скриптов](editor.md). Файл объявляет глобальный объект [`post`](post.md):

```js
var post = {
    name: "grbl 1.1",                  // название в списке
    description: "…",                  // описание под списком
    extension: "nc",                   // расширение файла, без точки
    comment: ";",                      // ";" или "()"
    arcs: "ij",                        // "ij" | "r" | "linear"
    arcTolerance: 0.01,                // отклонение хорды для "linear", мм

    format: {
        milling: { linear: "G?X?Y?Z?F?S?", arc: "G?X?Y?I+J+Z?F?S?" },
        laser:   { linear: "G?X?Y?F?S?",   arc: "G?X?Y?I+J+F?S?" },
    },

    lineNumbers: false,                // или { start: 10, step: 10 } -> "N10 …"

    header:     function(ctx) { return ["G21 G17 G90", "M3 S" + ctx.spindleSpeed]; },
    footer:     ["M5", "M30"],
    spindleOn:  function(ctx) { return "M3 S" + ctx.spindleSpeed; },
    spindleOff: "M5",
    laserOn:    function(ctx, dynamic) { return dynamic ? "M4" : "M3"; },
    laserOff:   "M5",

    options:    [ … ],                 // параметры поста, см. ниже
    helix:      "half",                // "half" | "turn" | "turns"
    drill:      function(ctx, holes) { … },   // циклы сверления
};
```

Пост видит только [`ctx`](ctx.md) — сведения об УП и инструменте. Перемещений он не видит: программа пишет их сама по полям `format` и `arcs`. Исключение — функция [`drill(ctx, holes)`](post.md#drillctx-holes): она получает отверстия и возвращает строки цикла. Объекта `geo` в посте нет.

## Параметры поста

Поле `options` — список параметров, которые пост показывает в настройках. Поля и группы описаны на странице [Option](option.md). Значения приходят функциям в `ctx.options`:

```js
options: [
    { name: "coolant", type: "choice", values: ["off", "M7", "M8"], default: "off",
      label: { en: "Coolant", ru: "Охлаждение" } },
    { group: { en: "Spindle", ru: "Шпиндель" }, options: [
        { name: "spindlePause", type: "number", min: 0, max: 60, step: 0.5, decimals: 1, default: 0,
          label: { en: "Pause for the start, s", ru: "Пауза на разгон, с" },
          tip: { en: "G4 after the spindle is turned on", ru: "G4 после включения шпинделя" } },
    ] },
],

header: function(ctx) {
    var lines = ["G21 G17 G90", "M3 S" + ctx.spindleSpeed];
    if (ctx.options.spindlePause > 0) lines.push("G4 P" + ctx.options.spindlePause);
    if (ctx.options.coolant !== "off") lines.push(ctx.options.coolant);
    return lines;
},
```

В настройках запоминаются только значения, отличные от умолчаний: если новая версия поста сменит умолчание, оно сменится и у тех, кто своего не выбирал.

## Где лежат

Файлы `posts/<имя>.js` в [папке скриптов](index.md#где-лежат-скрипты). Чтобы добавить пост, достаточно положить туда файл: список строится заново при каждом открытии окна настроек. Имя файла запоминается в настройках, а в списке показывается `post.name`.

Изменённый файл перечитывается сам при следующей сборке текста УП.

## Ошибки в посте

Если пост не загрузился (синтаксическая ошибка, нет объекта `post`), программа работает со встроенными умолчаниями Generic ISO. Если упала одна из функций поста, её строк в УП не будет.

В обоих случаях первой строкой УП идёт комментарий `ERROR: post-processor …` с именем файла и номером строки, а сохранить такую УП в файл нельзя: появится сообщение «Ошибка в скрипте постпроцессора:». Исправьте пост — он перечитается сам.

## См. также

- [Post](post.md), [Ctx](ctx.md), [Option](option.md)
- [Пример: свой пост](examples.md#свой-пост)
