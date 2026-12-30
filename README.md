# GGEasy
V1.1.0

📖 **[Справка на русском](https://xray3d.github.io/GERBER_X3/)** · **[Help in English](https://xray3d.github.io/GERBER_X3/en/)**

Программа для подготовки Г-кода из файлов Gerber (RS-274X Revision 2020.09) для фрезеровки плат на ЧПУ.
Частичная поддержка файлов DXF, 3D-модели STEP.

Форумы по программе:
* [cnc-club.ru](https://www.cnc-club.ru/forum/viewtopic.php?f=155&t=22277)
* [cnc3018.ru](https://cnc3018.ru/threads/ggeasy-grber2gcode-frezerovka-pechatnyx-plat-na-chpu-zasvetka-lazerom-izuchaem-delimsja-opytom-i-dostizhenijami.2231/)

Program for preparing G-code from Gerber (RS-274X Revision 2020.09) files for CNC milling.
Partial support for DXF files, STEP 3D models.

![Window](Window.PNG)

Просмотр управляющей программы: текст G-кода и траектория в 3D.

3D preview of the toolpath alongside the G-code text.

![3D](3D.png)

Предпросмотр обработки: что останется от заготовки после всех управляющих программ, с проигрыванием по времени.

Machining preview: what is left of the stock after all the programs, with playback over time.

![Machining preview](Machining.png)

Раскладка компонентов из файла Gerber X3 (атрибуты компонентов).

Component placement from a Gerber X3 file (component attributes).

![Components](Components.PNG)

Скачать сборки — на вкладке [Releases](https://github.com/XRay3D/GERBER_X3/releases).

Архив для Linux (x86-64) распаковать в любую папку и запустить `GGEasy`; ярлык в меню ставит `install-desktop.sh`. Подходят Ubuntu 22.04, Debian 12 и более свежие системы.

Образ для macOS (`.dmg`) — для Mac с процессором Apple (M1 и новее) и macOS 15 или новее. Перетащите GGEasy в «Программы». При первом запуске macOS остановит программу, потому что она не заверена в Apple: разрешите запуск в «Системных настройках» → «Конфиденциальность и безопасность» → «Все равно открыть».

Downloads are on the [Releases](https://github.com/XRay3D/GERBER_X3/releases) tab.

Unpack the Linux (x86-64) archive anywhere and run `GGEasy`; `install-desktop.sh` adds a menu entry. It runs on Ubuntu 22.04, Debian 12 and anything newer.

The macOS image (`.dmg`) is for Macs with Apple silicon (M1 and later) running macOS 15 or newer. Drag GGEasy to Applications. The app is not notarized by Apple, so macOS blocks the first launch: allow it in System Settings → Privacy & Security → Open Anyway.

## Лицензия / License

GGEasy — свободная программа под [GNU GPL версии 3 или новее](LICENSE). Пользоваться ею можно в любых целях, в том числе в работе и коммерчески; полученный G-код принадлежит вам. Собственные исходные файлы проекта можно использовать и отдельно, под [Boost Software License 1.0](LICENSES/BSL-1.0.txt). Подробности и лицензии библиотек — в [THIRD-PARTY.md](THIRD-PARTY.md).

GGEasy is free software under the [GNU GPL version 3 or later](LICENSE). You may use it for any purpose, including commercial work; the G-code you make with it is yours. The project's own source files may also be reused separately under the [Boost Software License 1.0](LICENSES/BSL-1.0.txt). Details and library licenses are in [THIRD-PARTY.md](THIRD-PARTY.md).

Поддержать автора https://boosty.to/x-ray_3d
