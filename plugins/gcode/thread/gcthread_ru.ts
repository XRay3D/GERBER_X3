<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="ru_RU" sourcelanguage="en_US">
<context>
    <name>ThreadForm</name>
    <message>
        <location filename="thrform.ui" line="14"/>
        <source>Form</source>
        <translation>Форма</translation>
    </message>
    <message>
        <location filename="thrform.ui" line="38"/>
        <source>File:</source>
        <translation>Файл:</translation>
    </message>
    <message>
        <location filename="thrform.ui" line="55"/>
        <source>Zoom To Selected</source>
        <translation>Увеличить до выбранных</translation>
    </message>
    <message>
        <location filename="thrform.ui" line="74"/>
        <source>Type</source>
        <translation>Тип</translation>
    </message>
    <message>
        <location filename="thrform.ui" line="92"/>
        <source>Right</source>
        <translation>Правая</translation>
    </message>
    <message>
        <location filename="thrform.ui" line="99"/>
        <source>Left</source>
        <translation>Левая</translation>
    </message>
    <message>
        <location filename="thrform.ui" line="109"/>
        <source>Start from</source>
        <translation>Начать</translation>
    </message>
    <message>
        <location filename="thrform.ui" line="127"/>
        <source>Top</source>
        <translation>Сверху</translation>
    </message>
    <message>
        <location filename="thrform.ui" line="137"/>
        <source>Bottom</source>
        <translation>Снизу</translation>
    </message>
    <message>
        <location filename="thrform.ui" line="147"/>
        <source>Aligin</source>
        <translation>Сторона</translation>
    </message>
    <message>
        <location filename="thrform.ui" line="165"/>
        <source>Outside</source>
        <translation>Снаружи</translation>
    </message>
    <message>
        <location filename="thrform.ui" line="175"/>
        <source>Inside</source>
        <translation>Внутри</translation>
    </message>
    <message>
        <location filename="thrform.ui" line="187"/>
        <source>Options</source>
        <translation>Параметры</translation>
    </message>
    <message>
        <location filename="thrform.ui" line="205"/>
        <source>Add a full circle pass at thread bottom before helixing</source>
        <translation>Перед винтовым проходом пройти полную окружность на дне резьбы</translation>
    </message>
    <message>
        <location filename="thrform.ui" line="208"/>
        <source>Circle at bottom</source>
        <translation>Окружность на дне</translation>
    </message>
    <message>
        <location filename="thrform.ui" line="215"/>
        <source>Cut a chamfer with the thread mill after threading</source>
        <translation>После резьбы снять фаску резьбовой фрезой</translation>
    </message>
    <message>
        <location filename="thrform.ui" line="218"/>
        <source>Chamfer</source>
        <translation>Фаска</translation>
    </message>
    <message>
        <location filename="thrform.ui" line="227"/>
        <source>Starts (N):</source>
        <translation>Заходов (N):</translation>
    </message>
    <message>
        <location filename="thrform.ui" line="252"/>
        <source>Pick Up Tools</source>
        <translation>Подобрать инструменты</translation>
    </message>
</context>
<context>
    <name>Threading::Form</name>
    <message>
        <location filename="thr_form.cpp" line="88"/>
        <source>Thread</source>
        <translation>Резьба</translation>
    </message>
    <message>
        <location filename="thr_form.cpp" line="367"/>
        <source>&amp;Select Tool</source>
        <translation>&amp;Выбрать инструмент</translation>
    </message>
    <message>
        <location filename="thr_form.cpp" line="370"/>
        <source>&amp;Remove Tool</source>
        <translation>&amp;Убрать инструмент</translation>
    </message>
    <message>
        <location filename="thr_form.cpp" line="381"/>
        <source>&amp;Choose a Tool for everyone</source>
        <translation>&amp;Выбрать инструмент для всех</translation>
    </message>
    <message>
        <location filename="thr_form.cpp" line="385"/>
        <source>&amp;Remove Tool for everyone</source>
        <translation>&amp;Удалить инструмент для всех</translation>
    </message>
    <message>
        <location filename="thr_form.cpp" line="471"/>
        <source>Threading: %1 slot(s) skipped in row &quot;%2&quot;</source>
        <translation>Резьба: пропущено пазов: %1 в строке «%2»</translation>
    </message>
    <message>
        <location filename="thr_form.cpp" line="509"/>
        <source>Internal Thread</source>
        <translation>Внутренняя резьба</translation>
    </message>
    <message>
        <location filename="thr_form.cpp" line="509"/>
        <source>External Thread</source>
        <translation>Наружная резьба</translation>
    </message>
    <message>
        <source>%1 mm deep</source>
        <translation>глубина %1 мм</translation>
    </message>
    <message>
        <source>no depth</source>
        <translation>без глубины</translation>
    </message>
    <message>
        <source>Each thread goes down to its own end in the model; if the file has none, to the bottom of the hole or of the board.
Depths of the threads, mm: %1.</source>
        <translation>Каждая резьба идёт до своего конца в модели, а если в файле её нет — до дна отверстия или на толщину платы.
Глубины резьб, мм: %1.</translation>
    </message>
    <message>
        <source>%1: the thread is %2 mm long, but the mill &quot;%3&quot; reaches only %4 mm.</source>
        <translation>%1: резьба длиной %2 мм, а фреза «%3» достаёт только на %4 мм.</translation>
    </message>
    <message>
        <source>Milling: climb</source>
        <translation>Фрезерование: попутное</translation>
    </message>
    <message>
        <source>Milling: conventional</source>
        <translation>Фрезерование: встречное</translation>
    </message>
    <message>
        <source>Follows from the type, the start and the side of the thread. Climb milling leaves a cleaner surface.</source>
        <translation>Получается из типа резьбы, начала и стороны. Попутное оставляет поверхность чище.</translation>
    </message>
</context>
<context>
    <name>Threading::Model</name>
    <message>
        <location filename="thr_model.cpp" line="104"/>
        <source>Diameter correction, mm (+ oversize, - undersize)</source>
        <translation>Поправка диаметра, мм (+ больше, − меньше)</translation>
    </message>
    <message>
        <location filename="thr_model.cpp" line="113"/>
        <source>Pre-drilled hole diameter, mm (auto-filled on tool pick, editable)</source>
        <translation>Диаметр предварительного отверстия, мм (заполняется при подборе инструмента, можно править)</translation>
    </message>
    <message>
        <source>Diameter the rod is cut down to, mm (auto-filled on tool pick, editable)</source>
        <translation>Диаметр, до которого прорезается стержень, мм (заполняется при выборе инструмента, можно изменить)</translation>
    </message>
    <message>
        <location filename="thr_model.cpp" line="120"/>
        <source>Select Tool</source>
        <translation>Выбрать инструмент</translation>
    </message>
    <message>
        <source>Hole</source>
        <translation>Отверстие</translation>
    </message>
    <message>
        <location filename="thr_model.cpp" line="152"/>
        <location filename="thr_model.cpp" line="154"/>
        <source>Tool</source>
        <translation>Инструмент</translation>
    </message>
    <message>
        <location filename="thr_model.cpp" line="156"/>
        <source>Correction</source>
        <translation>Поправка</translation>
    </message>
    <message>
        <location filename="thr_model.cpp" line="158"/>
        <source>Ø hole</source>
        <translation>Ø отверстия</translation>
    </message>
    <message>
        <source>Ø root</source>
        <translation>Ø впадин</translation>
    </message>
    <message>
        <source>%1
The pitch of the thread mill is %2 mm, of the thread %3 mm.</source>
        <translation>%1
Шаг фрезы %2 мм, а у резьбы %3 мм.</translation>
    </message>
</context>
</TS>
