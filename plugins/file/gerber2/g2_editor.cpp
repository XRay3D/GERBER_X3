/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  August 08, 2026                                                 *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "g2_editor.h"
#include "g2_file.h"
#include "syntaxhighlighter.h"

#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFontDatabase>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace Gerber2 {

Editor::Editor(File* file, QWidget* parent)
    : QDialog{parent}
    , file_{file} {
    setWindowTitle(tr("Gerber source — %1").arg(file->shortName()));
    resize(900, 700);

    edit_ = new QPlainTextEdit{this};
    edit_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    edit_->setLineWrapMode(QPlainTextEdit::NoWrap);
    edit_->setPlainText(file->source());
    new SyntaxHighlighter{edit_->document(), SyntaxHighlighter::Gerber};

    status_ = new QLabel{this};
    status_->setWordWrap(true);

    auto* buttons = new QDialogButtonBox{this};
    auto* applyBtn = buttons->addButton(tr("&Apply"), QDialogButtonBox::ApplyRole);
    auto* saveBtn = buttons->addButton(tr("&Save"), QDialogButtonBox::ActionRole);
    auto* saveAsBtn = buttons->addButton(tr("Save &As…"), QDialogButtonBox::ActionRole);
    buttons->addButton(QDialogButtonBox::Close);

    connect(applyBtn, &QPushButton::clicked, this, &Editor::apply);
    connect(saveBtn, &QPushButton::clicked, this, &Editor::save);
    connect(saveAsBtn, &QPushButton::clicked, this, &Editor::saveAs);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* layout = new QVBoxLayout{this};
    layout->addWidget(edit_);
    layout->addWidget(status_);
    layout->addWidget(buttons);

    if(const auto& warnings = file->parsed().warnings; !warnings.isEmpty())
        setStatus(warnings.join(u"; "_s), false);
}

void Editor::setStatus(const QString& text, bool error) {
    status_->setText(text);
    status_->setStyleSheet(error ? u"color: red"_s : u"color: gray"_s);
}

void Editor::apply() {
    QString error;
    if(!file_->setSource(edit_->toPlainText(), &error))
        return setStatus(tr("Parse error: %1").arg(error), true);
    const auto& warnings = file_->parsed().warnings;
    setStatus(warnings.isEmpty() ? tr("Applied.") : warnings.join(u"; "_s), false);
}

void Editor::save() {
    apply();
    QString error;
    if(!file_->saveAs(file_->name(), &error))
        return setStatus(tr("Save error: %1").arg(error), true);
    setStatus(tr("Saved to %1").arg(file_->name()), false);
}

void Editor::saveAs() {
    QString name = QFileDialog::getSaveFileName(this, tr("Save Gerber File"),
        file_->name(), tr("Gerber (*.gbr *.GBR)"));
    if(name.isEmpty()) return;
    apply();
    QString error;
    if(!file_->saveAs(name, &error))
        return setStatus(tr("Save error: %1").arg(error), true);
    setStatus(tr("Saved to %1").arg(name), false);
}

} // namespace Gerber2

#include "moc_g2_editor.cpp"
