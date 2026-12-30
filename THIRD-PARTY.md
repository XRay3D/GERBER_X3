# Licensing of GGEasy

## In short

- **GGEasy as a whole**, including every binary release, is free software under the
  **GNU General Public License, version 3 or (at your option) any later version**
  (`GPL-3.0-or-later`, see [LICENSE](LICENSE)). You may use it for any purpose,
  including commercial work. If you pass the program on, modified or not, you must do
  so under the same license and offer the source code. The G-code and other files
  you produce with GGEasy are yours, the license does not cover them.
- **The project's own source files** carry the **Boost Software License 1.0** notice
  (`BSL-1.0`, see [LICENSES/BSL-1.0.txt](LICENSES/BSL-1.0.txt)). You may reuse those files
  on their own under that license, in closed programs too, as long as the result does not
  include the GPL parts listed below. Contributions are accepted under the same terms.

The program itself has to be GPL because its geometry core uses the
Boolean set operations of CGAL, which are available under GPL-3.0-or-later or a commercial
license from GeometryFactory. All other components are compatible with GPL version 3
(Apache-2.0 is not compatible with version 2, so "version 3 or later" it is).

## Components built into the program

| Component | Used for | License |
|---|---|---|
| [CGAL](https://www.cgal.org/license.html) (2D Regularized Boolean Set-Operations and what it depends on) | exact geometry, `static_libs/geo` | GPL-3.0-or-later; some of its packages LGPL-3.0-or-later |
| [Boost](https://www.boost.org/) | geometry, Voronoi diagrams, stack traces | BSL-1.0 |
| [simdjson](https://github.com/simdjson/simdjson) | reading projects | MIT or Apache-2.0, used under [MIT](LICENSES/MIT-simdjson.txt) |
| [CTRE](https://github.com/hanickadot/compile-time-regular-expressions) | parsing files | [Apache-2.0 with LLVM exceptions](LICENSES/Apache-2.0-with-LLVM-exception.txt) |
| [constexpr-md5-cpp](https://github.com/Wodann/constexpr-md5-cpp), `static_libs/common/md5.h` | type identifiers | [MIT](LICENSES/MIT-constexpr-md5.txt) |
| [Open CASCADE Technology](https://dev.opencascade.org/), © OPEN CASCADE SAS; only in the STEP plugin | reading STEP files, `plugins/file/step` | [LGPL-2.1-only](LICENSES/LGPL-2.1.txt) with the [Open CASCADE exception](LICENSES/OCCT-LGPL-exception.txt) |
| [Breeze icons](https://invent.kde.org/frameworks/breeze-icons), © 2014 Uri Herrera and others; part of `ggeasy/res/icons`, some modified | icons | [LGPL-3.0-or-later](LICENSES/LGPL-3.0.txt) |

## Libraries shipped next to the program

| Library | License |
|---|---|
| [Qt 6](https://doc.qt.io/qt-6/licensing.html) | LGPL-3.0-only or GPL; third-party parts under their own terms |
| [GMP](https://gmplib.org/), [MPFR](https://www.mpfr.org/) | LGPL-3.0-or-later |
| [ICU](https://github.com/unicode-org/icu) | Unicode-3.0 |
| [oneTBB](https://github.com/uxlfoundation/oneTBB) (Linux) | Apache-2.0 |
| [Mesa](https://www.mesa3d.org/) and [LLVM](https://llvm.org/) (Windows, software OpenGL) | MIT; Apache-2.0 with LLVM exceptions |
| GCC runtime (libstdc++, libgcc) | GPL-3.0-or-later with the GCC Runtime Library Exception |

The remaining shared libraries are unmodified packages of
[MSYS2](https://packages.msys2.org/) (Windows), [conda-forge](https://conda-forge.org/packages/)
(Linux) and [Homebrew](https://formulae.brew.sh/) (macOS), pulled in by the ones above. Their
licenses and sources are available there. Qt for macOS is built from the official sources by
`packaging/macos/make-qt.sh`.

## In the repository, but not part of the program

These files are neither compiled nor shipped, and the licenses above do not extend to them:

- `gte_win/gerberthumbnailprovider.h`: © Microsoft Corporation, Microsoft Public License.
  It is **not compatible with the GPL** and must not be linked into GGEasy;
- `gte_win/clipper`: Clipper, © Angus Johnson, BSL-1.0;
- `plugins/file/TopoR/qserializer.h`: © Agadzhanov Vladimir, Jerry Jacobs, MIT;
- `plugins/gcode/voroni/jc_voronoi.h`: © Mathias Westerdahl, MIT;
- `static_libs/syntax_highlighters/qsyntaxhighlighter-chaiscript`: © Klemens Morgenstern, MIT (X11);
- saved web pages and documents in `plugins/gcode/__thread` and the Gerber grammar in `doc`:
  reference material that belongs to its authors.
