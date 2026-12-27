GGEasy для macOS 15 и новее, Mac с процессором Apple (M1 и новее)

Установка: перетащите GGEasy в папку Applications («Программы»).

Первый запуск. Программа не заверена в Apple, поэтому macOS её остановит.
Откройте «Системные настройки» -> «Конфиденциальность и безопасность» и внизу
страницы нажмите «Все равно открыть». Делать это нужно один раз.
То же самое одной командой в «Терминале»:

    xattr -dr com.apple.quarantine /Applications/GGEasy.app

Скрипты и постпроцессоры лежат в папке
~/Library/Application Support/XrSoft/GGEasy/scripts


GGEasy for macOS 15 or newer, Macs with Apple silicon (M1 and later)

To install, drag GGEasy to the Applications folder.

First launch. The app is not notarized by Apple, so macOS will stop it. Open
System Settings -> Privacy & Security, scroll down and click "Open Anyway".
You only need to do this once. The same with one Terminal command:

    xattr -dr com.apple.quarantine /Applications/GGEasy.app

Scripts and postprocessors are in
~/Library/Application Support/XrSoft/GGEasy/scripts
