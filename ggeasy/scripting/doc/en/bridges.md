# Bridges

The bridges of a profile. The program cuts a path into pieces at the circles of the bridges, and the script decides how to pass them.

**Available in:** [G-code generation](generate.md), only for a profile (`profile.js`).

**How to get it:** `file.ext`. For other operations `file.ext` is `undefined`.

```js
var ext = file.ext;
if (ext && ext.hasBridges)
    ext.chain(path).forEach(function (piece) {
        appendLines(file, file.pathLines(piece.path));     // piece.bridge: a piece on a bridge
    });
```

## Properties

<!-- script-api: Bridges -->
| | What it is | Type |
|---|---|---|
| `ext.hasBridges` | This program has bridges | `true` or `false` |
| `ext.tabTop` | Z of the top of a bridge; 0 means a bridge of the full depth of cut | number |

## Functions

<!-- script-api: Bridges -->
| Function | What it does | Returns |
|---|---|---|
| `ext.chain(path)` | The pieces of a path in the order of travel. The start of a closed path may move: the travel begins at the start of the first piece | array of [Piece](#piece) |
| `ext.split(path)` | The hump over a bridge: the rise, the flat and the descent | [Hump](#hump) |

## Details

### Piece

A piece of a path between the edges of bridges or on a bridge itself: an element of the array that `ext.chain()` returns.

<!-- script-api: Piece -->
| | What it is | Type |
|---|---|---|
| `piece.path` | The piece of the path | [Path](path.md) |
| `piece.bridge` | The piece lies on a bridge | `true` or `false` |

### Hump

The path over a bridge in three pieces, returned by `ext.split()`.

<!-- script-api: Hump -->
| | What it is | Type |
|---|---|---|
| `hump.up` | The rise | [Path](path.md) |
| `hump.flat` | The flat; `null` means there is none | [Path](path.md) |
| `hump.down` | The descent | [Path](path.md) |

## See also

- [Bridges](help:gcprofile/bridges.md) in the help of the profile
- [File](file.md#pathlinespath-depth)
