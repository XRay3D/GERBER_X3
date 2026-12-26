/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "gc_programdialog.h"
#include "gc_file.h"
#include "gc_viewer3d.h"

#include "app.h"
#include "openglcheck.h"

#include <QBoxLayout>
#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QScrollBar>
#include <QSplitter>
#include <QTextBrowser>
#include <ctre.hpp>

using namespace Qt::Literals;

using namespace std::placeholders;

namespace r = std ::ranges;
namespace v = std ::views;

namespace GCode {

Highlighter::Highlighter(QTextDocument* parent)
    : QSyntaxHighlighter{parent} {
    // txtChF.setFontWeight(QFont::Bold);
}

void Highlighter::highlightBlock(const QString& text) {
    static constexpr ctll::fixed_string pattern{R"(([FGIJMSXYZ])([\+\-]?\d+\.?\d*))"};
    std::u16string_view data{text};
    for(auto [whole, code, number]: ctre::search_all<pattern>(data)) {
        { // code
            QTextCharFormat txtChF;
            txtChF.setFontWeight(QFont::Normal);
            switch(*code.data()) {
            case 'F': txtChF.setForeground(QColor{0xFF, 0xFF, 0xFF}); break;
            case 'G': txtChF.setForeground(QColor{0xFF, 0xFF, 0x3F}); break;
            case 'I': txtChF.setForeground(QColor{0xFF, 0x3F, 0xFF}); break;
            case 'J': txtChF.setForeground(QColor{0x3F, 0x3F, 0xFF}); break;
            case 'M': txtChF.setForeground(QColor{0x7F, 0x7F, 0x7F}); break;
            case 'S': txtChF.setForeground(QColor{0xFF, 0x3F, 0xFF}); break;
            case 'X': txtChF.setForeground(axisColor[0]); break;
            case 'Y': txtChF.setForeground(axisColor[1]); break;
            case 'Z': txtChF.setForeground(axisColor[2]); break;
            default : txtChF.setForeground(QColor{0x7F, 0x7F, 0x7F}); break;
            }
            // txtChF.setForeground(color[key.indexOf(*m.data())]);
            int start = std::distance(data.data(), code.data());
            setFormat(start, /*count*/ code.size(), txtChF);
        }
        { // number
            QTextCharFormat txtChF;
            txtChF.setFontWeight(QFont::Light);
            txtChF.setForeground(QColor{0x7F, 0x7F, 0x7F});
            // txtChF.setForeground(color[key.indexOf(*m.data())]);
            int start = std::distance(data.data(), number.data());
            setFormat(start, /*count*/ number.size(), txtChF);
        }
    }
}

namespace {
// Открытые окна просмотра, по одному на файл.
std::map<int32_t, Dialog*>& openDialogs() {
    static std::map<int32_t, Dialog*> dialogs;
    return dialogs;
}

// Геометрия окна общая для всех файлов: окно на файл своё, но подгонять размер
// каждому отдельно бессмысленно -- человек настраивает его один раз под экран.
const QString gchSettingsGroup = u"GCodeViewerDialog"_s;
const QString gchGeometryKey = u"geometry"_s;
} // namespace

Dialog* Dialog::showFor(int32_t fileId, const QString& text, const QString& windowTitle, QWidget* parent) {
    auto& dialogs = openDialogs();
    if(auto it = dialogs.find(fileId); it != dialogs.end()) {
        it->second->setProgram(text, windowTitle);
        it->second->raise();
        it->second->activateWindow();
        return it->second;
    }
    auto* dialog = new Dialog{text, windowTitle, parent};
    dialog->fileId_ = fileId;
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialogs.emplace(fileId, dialog);
    dialog->show();
    return dialog;
}

void Dialog::programChanged(const File& file) {
    auto& dialogs = openDialogs();
    if(auto it = dialogs.find(file.id()); it != dialogs.end())
        it->second->setProgram(file.lines2(), file.name());
}

void Dialog::programClosed(int32_t fileId) {
    auto& dialogs = openDialogs();
    if(auto it = dialogs.find(fileId); it != dialogs.end()) {
        Dialog* dialog = it->second;
        // Из реестра убираем СРАЗУ: close() при WA_DeleteOnClose удаляет окно
        // отложенно, и до этого момента id успел бы достаться новому файлу --
        // тот получил бы уже закрывающееся окно.
        dialogs.erase(it);
        dialog->fileId_ = -1; // деструктору искать больше нечего
        dialog->close();
    }
}

Dialog::~Dialog() {
    MySettings settings;
    settings.beginGroup(gchSettingsGroup);
    settings.setValue(gchGeometryKey, saveGeometry());
    settings.endGroup();

    if(fileId_ > -1) openDialogs().erase(fileId_);
}

void Dialog::setProgram(const QString& text, const QString& windowTitle) {
    setWindowTitle(windowTitle);

    if(text == text_) return; // сохранение тоже пересобирает текст
    text_ = text;

    // Место в тексте сохраняется строкой: при перегенерации текст обычно тот же
    // по смыслу, и терять то, на что человек смотрел, незачем.
    const int cursorLine = tbCode->textCursor().blockNumber();
    const int cursorColumn = tbCode->textCursor().positionInBlock();
    const int scroll = tbCode->verticalScrollBar()->value();

    // Уводить камеру на строку с курсором незачем: слежение включаем только
    // после первой синхронизации. Снять его надо до замены текста -- та сама
    // двигает курсор.
    centeringArmed_ = false;
    tbCode->setPlainText(text);

    const int lineCount = text.count(u'\n') + 3;
    tbLine->setPlainText(v::iota(1, lineCount)
        | v::transform(std::bind(qOverload<int, int>(QString::number), _1, 10))
        | v::join_with(u'\n')
        | r::to<QString>());
    tbLine->setFixedWidth(QFontMetrics{tbLine->font()}.boundingRect(QString::number(lineCount * 10)).width());

    const QTextDocument* doc = tbCode->document();
    const QTextBlock block = doc->findBlockByNumber(std::min(cursorLine, doc->blockCount() - 1));
    QTextCursor cursor{block};
    cursor.setPosition(block.position() + std::min(cursorColumn, block.length() - 1));
    tbCode->setTextCursor(cursor);

    // Раскладка текста ленивая: пока конец не разложен, полоса прокрутки короче.
    for(QTextEdit* edit: {tbLine, static_cast<QTextEdit*>(tbCode)}) {
        QTextCursor end{edit->document()};
        end.movePosition(QTextCursor::End);
        edit->cursorRect(end);
        edit->verticalScrollBar()->setValue(scroll);
    }

    if(viewer) viewer->setProgramText(text);
    syncViewerFromText();
    centeringArmed_ = true;
}

Dialog::Dialog(const QString& text, const QString& windowTitle, QWidget* parent)
    : QDialog{parent} {
    { // размер и положение с прошлого раза; restoreGeometry сам отсечёт
      // геометрию с экрана, которого больше нет
        MySettings settings;
        settings.beginGroup(gchSettingsGroup);
        if(!restoreGeometry(settings.value(gchGeometryKey).toByteArray()))
            resize(1200, 700);
        settings.endGroup();
    }
    setWindowTitle(windowTitle);

    QFont font{
        {u"JetBrains Mono"_s, u"Iosevka Extended"_s, u"Monospace"_s}
    };
    font.setPointSize(16);

    auto textPane = new QWidget{this};
    tbCode = new QTextBrowser{textPane};
    tbCode->setFont(font);
    tbCode->setWordWrapMode({});
    // Курсор должен ходить и с клавиатуры — иначе не отследить текущую строку.
    tbCode->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    new Highlighter{tbCode->document()};

    tbLine = new QTextEdit{textPane};
    tbLine->setFont(font);
    tbLine->setReadOnly(true);
    tbLine->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    connect(
        tbCode->verticalScrollBar(), &QScrollBar::valueChanged,
        tbLine->verticalScrollBar(), &QScrollBar::setValue);

    {
        auto textLayout = new QHBoxLayout{textPane};
        textLayout->setContentsMargins(0, 0, 0, 0);
        textLayout->setSpacing(0);
        textLayout->addWidget(tbLine);
        textLayout->addWidget(tbCode);
    }

    auto viewPane = new QWidget{this};
    // Без рабочего OpenGL 3D-панель не создаём вовсе: QOpenGLWidget на битом
    // драйвере утащил бы за собой всё приложение. Текстовая часть диалога
    // остаётся полностью рабочей.
    if(!OpenGlCheck::available()) {
        auto viewLayout = new QVBoxLayout{viewPane};
        auto label = new QLabel{tr("3D preview is unavailable.\n\n%1").arg(OpenGlCheck::howToEnable()), viewPane};
        label->setAlignment(Qt::AlignCenter);
        label->setWordWrap(true);
        viewLayout->addWidget(label);
    } else {
        viewer = new Viewer3d{viewPane};
        auto viewLayout = new QVBoxLayout{viewPane};
        viewLayout->setContentsMargins(0, 0, 0, 0);
        viewLayout->setSpacing(4);

        auto toolLayout = new QHBoxLayout;
        toolLayout->setContentsMargins(0, 0, 0, 0);
        auto addButton = [&](const QString& title, Viewer3d::ViewPreset preset) {
            auto btn = new QPushButton{title, viewPane};
            btn->setFocusPolicy(Qt::NoFocus);
            connect(btn, &QPushButton::clicked, viewer, [this, preset] { viewer->setViewPreset(preset); });
            toolLayout->addWidget(btn);
        };
        auto btnFit = new QPushButton{tr("Fit"), viewPane};
        btnFit->setFocusPolicy(Qt::NoFocus);
        connect(btnFit, &QPushButton::clicked, viewer, [this] { viewer->fitToView(); });
        toolLayout->addWidget(btnFit);
        addButton(tr("Iso"), Viewer3d::Isometric);
        addButton(tr("Top"), Viewer3d::Top);
        addButton(tr("Front"), Viewer3d::Front);
        addButton(tr("Left"), Viewer3d::Left);

        auto chbxRapids = new QCheckBox{tr("Rapids"), viewPane};
        chbxRapids->setChecked(viewer->rapidsVisible());
        chbxRapids->setFocusPolicy(Qt::NoFocus);
        connect(chbxRapids, &QCheckBox::toggled, viewer, [this](bool checked) { viewer->setRapidsVisible(checked); });
        toolLayout->addWidget(chbxRapids);

        auto chbxPerspective = new QCheckBox{tr("Perspective"), viewPane};
        chbxPerspective->setChecked(viewer->perspective()); // состояние из настроек
        chbxPerspective->setFocusPolicy(Qt::NoFocus);
        connect(chbxPerspective, &QCheckBox::toggled, viewer, [this](bool checked) { viewer->setPerspective(checked); });
        toolLayout->addWidget(chbxPerspective);
        toolLayout->addStretch();

        viewLayout->addLayout(toolLayout);
        viewLayout->addWidget(viewer);
    }

    setProgram(text, windowTitle);

    // Текст -> 3D и 3D -> текст.
    connect(tbCode, &QTextEdit::cursorPositionChanged, this, &Dialog::syncViewerFromText);
    connect(tbCode, &QTextEdit::selectionChanged, this, &Dialog::syncViewerFromText);
    if(viewer) connect(viewer, &Viewer3d::lineSelected, this, &Dialog::syncTextFromViewer);

    auto splitter = new QSplitter{Qt::Horizontal, this};
    splitter->addWidget(textPane);
    splitter->addWidget(viewPane);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 2);

    auto layout = new QHBoxLayout{this};
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(0);
    layout->addWidget(splitter);

    syncViewerFromText();
}

void Dialog::syncViewerFromText() {
    const QTextCursor cursor = tbCode->textCursor();
    const auto* doc = tbCode->document();
    if(viewer) {
        const int first = doc->findBlock(cursor.selectionStart()).blockNumber();
        viewer->setHighlightedLines(first, doc->findBlock(cursor.selectionEnd()).blockNumber());
        // Камера идёт за курсором, но только когда тот сменил строку: внутри
        // одной строки точка та же, и дёргать анимацию на каждый символ незачем.
        if(centeringArmed_ && first != centeredLine_) viewer->centerOnHighlight();
        centeredLine_ = first;
    }
    updateExtraSelections();
}

void Dialog::syncTextFromViewer(int lineNo) {
    const QTextBlock block = tbCode->document()->findBlockByNumber(lineNo);
    if(!block.isValid()) return;
    QTextCursor cursor{block};
    cursor.select(QTextCursor::LineUnderCursor);
    // Обратная синхронизация 3D -> текст замыкается на cursorPositionChanged,
    // который вернёт подсветку в 3D уже для этой строки.
    tbCode->setTextCursor(cursor);
    tbCode->ensureCursorVisible();
}

void Dialog::updateExtraSelections() {
    // Подсветка выбранных строк тем же цветом, что и отрезки в 3D.
    QColor color = App::settings().guiColor(GuiColors::Pin);
    color.setAlpha(std::min(color.alpha(), 96));

    QTextEdit::ExtraSelection selection;
    selection.format.setBackground(color);
    selection.format.setProperty(QTextFormat::FullWidthSelection, true);
    selection.cursor = tbCode->textCursor();
    selection.cursor.clearSelection();
    tbCode->setExtraSelections({selection});
}

} // namespace GCode

#include "moc_gc_programdialog.cpp"
