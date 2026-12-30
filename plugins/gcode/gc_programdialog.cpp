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
#include "gc_simdialog.h"
#include "gc_viewer3d.h"
#include "gc_viewerpane.h"

#include "app.h"
#include "codeeditor.h"
#include "project.h"
#include "syntaxhighlighter.h"

#include <QBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSplitter>
#include <QTextBlock>
#include <QTimer>
#include <QToolButton>

using namespace Qt::Literals;

namespace GCode {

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
    dialog->updateState();
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialogs.emplace(fileId, dialog);
    dialog->show();
    return dialog;
}

void Dialog::programChanged(const File& file) {
    auto& dialogs = openDialogs();
    if(auto it = dialogs.find(file.id()); it != dialogs.end()) {
        // Набранное, но ещё не отданное: у правленой УП оно и есть текст, а у
        // пересчитанной заново -- уже ни к чему.
        if(it->second->editTimer->isActive()) {
            if(file.isTextEdited()) it->second->commitEdit();
            else it->second->editTimer->stop();
        }
        it->second->setProgram(file.lines2(), file.name());
    }
}

void Dialog::programClosed(int32_t fileId) {
    auto& dialogs = openDialogs();
    if(auto it = dialogs.find(fileId); it != dialogs.end()) {
        Dialog* dialog = it->second;
        // Из реестра убираем СРАЗУ: close() при WA_DeleteOnClose удаляет окно
        // отложенно, и до этого момента id успел бы достаться новому файлу --
        // тот получил бы уже закрывающееся окно.
        dialogs.erase(it);
        dialog->editTimer->stop();
        dialog->fileId_ = -1; // деструктору искать больше нечего
        dialog->close();
    }
}

Dialog::~Dialog() {
    MySettings settings;
    settings.beginGroup(gchSettingsGroup);
    settings.setValue(gchGeometryKey, saveGeometry());
    settings.endGroup();

    if(fileId_ > -1) {
        if(editTimer->isActive()) commitEdit();
        openDialogs().erase(fileId_);
    }
}

bool Dialog::resolveStale(File& file, QWidget* parent) {
    file.regenerate(); // сверить с нынешними настройками
    if(!file.isTextStale()) return true;
    QMessageBox box{QMessageBox::Warning, tr("Outdated edit"),
        tr("The text of \"%1\" was edited by hand, and the calculated text has changed since then: the settings, the board side or the zero point are different now.")
            .arg(file.shortName()),
        QMessageBox::Cancel, parent};
    auto* asIs = box.addButton(tr("Save as Is"), QMessageBox::AcceptRole);
    auto* revert = box.addButton(tr("Take the Calculated"), QMessageBox::DestructiveRole);
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    if(box.clickedButton() == revert) file.revertEditedText();
    return box.clickedButton() == revert || box.clickedButton() == asIs;
}

void Dialog::setProgram(const QString& text, const QString& windowTitle) {
    setWindowTitle(windowTitle);
    updateState();

    if(text == text_) return; // сохранение тоже пересобирает текст
    text_ = text;

    // Уводить камеру на строку с курсором незачем: слежение включаем только
    // после первой синхронизации. Снять его надо до замены текста -- та сама
    // двигает курсор.
    centeringArmed_ = false;
    loading_ = true;
    tbCode->replaceText(text);
    loading_ = false;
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

    auto textPane = new QWidget{this};
    tbCode = new CodeEditor{textPane};
    // Курсор должен ходить и с клавиатуры — иначе не отследить текущую строку.
    tbCode->setReadOnly(true);
    tbCode->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    // Скобочный комментарий концом строки не закрывается: его не ставим.
    if(File::comment(u"x"_s).startsWith(u';')) tbCode->setLineComment(u";"_s);
    // Подсветка выбранных строк тем же цветом, что и отрезки в 3D.
    QColor color = App::settings().guiColor(GuiColors::Pin);
    color.setAlpha(std::min(color.alpha(), 96));
    tbCode->setCurrentLineColor(color);
    new SyntaxHighlighter{tbCode->document(), SyntaxHighlighter::GCode};

    auto button = [this, textPane](const QString& icon, const QString& text, const QString& tip) {
        auto* tool = new QToolButton{textPane};
        tool->setIcon(QIcon::fromTheme(icon));
        tool->setText(text);
        tool->setToolTip(tip);
        tool->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        tool->setFocusPolicy(Qt::NoFocus);
        return tool;
    };
    btnEdit = button(u"document-edit"_s, tr("Edit"), tr("Edit the text by hand. The edited text is stored in the project and is written to the file instead of the calculated one"));
    btnEdit->setCheckable(true);
    btnRevert = button(u"edit-undo"_s, tr("Calculated"), tr("Drop the edit and return the calculated text"));
    btnKeep = button(u"dialog-ok-apply"_s, tr("Keep"), tr("The edit is right for the current settings: do not consider it outdated"));
    lblState = new QLabel{textPane};
    lblState->setTextFormat(Qt::PlainText);

    editTimer = new QTimer{this};
    editTimer->setSingleShot(true);
    editTimer->setInterval(400);
    connect(editTimer, &QTimer::timeout, this, &Dialog::commitEdit);
    connect(tbCode, &QPlainTextEdit::textChanged, this, &Dialog::textEdited);
    connect(btnEdit, &QToolButton::toggled, this, [this](bool on) {
        if(editTimer->isActive()) commitEdit();
        tbCode->setReadOnly(!on);
        if(!on) tbCode->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
        tbCode->setFocus();
    });
    connect(btnRevert, &QToolButton::clicked, this, [this] {
        auto* program = file();
        if(!program || QMessageBox::question(this, tr("Calculated"), tr("Drop the edit and return the calculated text?")) != QMessageBox::Yes) return;
        editTimer->stop();
        btnEdit->setChecked(false);
        program->revertEditedText(); // новый текст придёт через programChanged
        updateState();
    });
    connect(btnKeep, &QToolButton::clicked, this, [this] {
        if(auto* program = file()) program->acceptEditedText();
        updateState();
    });

    {
        auto tools = new QHBoxLayout;
        tools->addWidget(btnEdit);
        tools->addWidget(btnRevert);
        tools->addWidget(btnKeep);
        tools->addWidget(lblState, 1);
        auto textLayout = new QVBoxLayout{textPane};
        textLayout->setContentsMargins(0, 0, 0, 0);
        textLayout->setSpacing(4);
        textLayout->addLayout(tools);
        textLayout->addWidget(tbCode, 1);
    }

    auto viewPane = new ViewerPane{false, this};
    viewer = viewPane->viewer();
    {
        auto btnSim = new QPushButton{tr("Machining"), viewPane};
        btnSim->setToolTip(tr("Machining preview: what this program leaves of the stock"));
        btnSim->setFocusPolicy(Qt::NoFocus);
        connect(btnSim, &QPushButton::clicked, this, [this] { SimDialog::showFor(parentWidget(), fileId_); });
        viewPane->addToolWidget(btnSim);
    }

    setProgram(text, windowTitle);

    // Текст -> 3D и 3D -> текст.
    connect(tbCode, &QPlainTextEdit::cursorPositionChanged, this, &Dialog::syncViewerFromText);
    connect(tbCode, &QPlainTextEdit::selectionChanged, this, &Dialog::syncViewerFromText);
    if(viewer) connect(viewer, &Viewer3d::lineSelected, this, &Dialog::syncTextFromViewer);

    auto splitter = new QSplitter{Qt::Horizontal, this};
    splitter->addWidget(textPane);
    splitter->addWidget(viewPane);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 2);
    splitter->setSizes({450, 750});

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

File* Dialog::file() const {
    return fileId_ < 0 ? nullptr : dynamic_cast<File*>(App::project().file(fileId_));
}

void Dialog::textEdited() {
    if(loading_) return;
    auto* program = file();
    if(!program) return;
    // Первая правка отдаётся сразу: пока файл не знает, что правлен, любая смена
    // настроек пересобрала бы его текст поверх набранного.
    if(!program->isTextEdited()) {
        calculated_ = text_;
        commitEdit();
    } else {
        editTimer->start();
    }
}

void Dialog::commitEdit() {
    editTimer->stop();
    auto* program = file();
    if(!program) return;
    text_ = tbCode->toPlainText();
    // Всё отменили -- правки нет.
    if(!calculated_.isEmpty() && text_ == calculated_ && !program->isTextStale()) program->revertEditedText();
    else program->setEditedText(text_);
    // Траектория перерисовывается на месте: камеру правка не двигает.
    if(viewer) viewer->setProgramText(text_);
    const bool armed = std::exchange(centeringArmed_, false);
    syncViewerFromText();
    centeringArmed_ = armed;
    updateState();
}

void Dialog::updateState() {
    const auto* program = file();
    const bool edited = program && program->isTextEdited(), stale = program && program->isTextStale();
    btnEdit->setEnabled(program);
    btnRevert->setVisible(edited);
    btnKeep->setVisible(stale);
    lblState->setText(stale ? tr("The edit is outdated") : edited ? tr("Edited by hand")
                                                                  : QString{});
    lblState->setToolTip(stale ? tr("The settings, the board side or the zero point have changed since the text was edited. The calculated text is different now") : QString{});
    lblState->setStyleSheet(stale ? u"QLabel {color: #d03030; font-weight: bold}"_s : QString{});
}

bool Dialog::event(QEvent* event) {
    // Уходят в другое окно -- оттуда проект могут сохранить.
    if(event->type() == QEvent::WindowDeactivate && editTimer->isActive()) commitEdit();
    return QDialog::event(event);
}

} // namespace GCode

#include "moc_gc_programdialog.cpp"
