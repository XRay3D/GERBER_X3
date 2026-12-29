/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "tool_selectorform.h"
#include "commandline.h"
#include "settings.h"
#include "tool_database.h"
#include "tool_editdialog.h"
#include <QDebug>
#include <QFile>
#include <QSaveFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtWidgets>
#include <app.h>

ToolSelectorForm::ToolSelectorForm(QWidget* parent)
    : QWidget{parent}
    , counter{static_cast<int>(parent->findChildren<ToolSelectorForm*>().count())}
    , toolFileName_{App::settingsPath() + u'/' + parent->objectName() + QString::number(counter) + u".json"_s} {
    setupUi(this);
    // Сценарий инструмент называет сам: последний выбранный человеком ему не
    // нужен, а своим он бы его затёр.
    if(!Cli::active()) readTool();
}

ToolSelectorForm::~ToolSelectorForm() {
    if(!Cli::active()) writeTool();
}

void ToolSelectorForm::setTool(const Tool& tool) {
    tool_ = tool;
    updateForm();
}

const Tool& ToolSelectorForm::tool() const { return tool_; }

void ToolSelectorForm::on_pbSelect_clicked() {
    ToolDatabase tdb{
        this,
        std::array{Tool::EndMill, Tool::Engraver, Tool::Laser},
    };
    if(tdb.exec()) setTool(tdb.tool());
}

void ToolSelectorForm::on_pbEdit_clicked() {
    ToolEditDialog d;
    d.setTool(tool_);
    if(d.exec())
        setTool(d.tool());
}

void ToolSelectorForm::updateForm() {
    lblPixmap->setPixmap(tool_.icon().pixmap({22, 22}));
    lblName->setText(tool_.name());
    setToolTip(tool_.note());
    // Красная подпись -- инструмента нет в базе: его удалили из базы или ни
    // разу не выбирали. Считать им можно, форма держит свою копию.
    const bool known = App::toolHolder().find(tool_.id());
    label_->setStyleSheet(known ? QString{} : u"QLabel { color: red }"_s);
    label_->setToolTip(known ? QString{} : tr("The tool is not in the tool database: it was deleted from it or never selected."));
    emit updateName();
}

void ToolSelectorForm::readTool() {
    QFile file{toolFileName_};
    if(file.open(QIODevice::ReadOnly)) {
        QJsonParseError error;
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &error);
        if(doc.isObject())
            tool_.read(doc.object());
        else
            qWarning().noquote() << tr("Damaged tool file %1: %2").arg(toolFileName_, error.errorString());
    } else if(file.exists()) {
        qWarning().noquote() << tr("Cannot read tool file %1: %2").arg(toolFileName_, file.errorString());
    }
    updateForm();
}

void ToolSelectorForm::writeTool() const {
    QJsonObject json;
    tool_.write(json);
    QSaveFile file{toolFileName_};
    if(!file.open(QIODevice::WriteOnly)
        || file.write(QJsonDocument{json}.toJson()) < 0
        || !file.commit())
        qWarning().noquote() << tr("Cannot save tool file %1: %2").arg(toolFileName_, file.errorString());
}

QLabel* ToolSelectorForm::label() const {
    return label_;
}

void ToolSelectorForm::setupUi(QWidget* ToolSelectorForm) {
    if(ToolSelectorForm->objectName().isEmpty())
        ToolSelectorForm->setObjectName(u"ToolSelectorForm"_s);
    ToolSelectorForm->resize(236, 180);

    auto gridLayout = new QGridLayout{ToolSelectorForm};
    gridLayout->setObjectName(u"gridLayout"_s);
    gridLayout->setContentsMargins(0, 0, 0, 0);

    {
        label_ = new QLabel{ToolSelectorForm};
        label_->setObjectName(u"label_"_s);

        {
            QSizePolicy sizePolicy{QSizePolicy::Fixed, QSizePolicy::Preferred};
            sizePolicy.setHorizontalStretch(0);
            sizePolicy.setVerticalStretch(0);
            sizePolicy.setHeightForWidth(label_->sizePolicy().hasHeightForWidth());
            label_->setSizePolicy(sizePolicy);
        }

        QFontMetrics fm(font());
        label_->setMinimumWidth(std::max(
            fm.horizontalAdvance(QCoreApplication::translate("ToolSelectorForm", "Tool:", nullptr)),
            fm.horizontalAdvance(QCoreApplication::translate("DepthForm", "Depth:", nullptr))));
        label_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        gridLayout->addWidget(label_, 0, 0, 1, 1);
    }

    {
        auto horizontalLayout = new QHBoxLayout();
        horizontalLayout->setObjectName(u"horizontalLayout"_s);

        lblPixmap = new QLabel{ToolSelectorForm};
        lblPixmap->setObjectName(u"lblPixmap"_s);
        horizontalLayout->addWidget(lblPixmap);

        lblName = new QLabel{ToolSelectorForm};
        lblName->setObjectName(u"lblName"_s);
        horizontalLayout->addWidget(lblName);

        horizontalLayout->setStretch(1, 1);
        gridLayout->addLayout(horizontalLayout, 0, 1, 1, 2);
    }
    {
        pbSelect = new QPushButton{ToolSelectorForm};
        pbSelect->setObjectName(u"pbSelect"_s);
        pbSelect->setIcon(QIcon::fromTheme(u"view-form"_s));
        gridLayout->addWidget(pbSelect, 1, 1, 1, 1);
    }

    {
        pbEdit = new QPushButton{ToolSelectorForm};
        pbEdit->setObjectName(u"pbEdit"_s);
        pbEdit->setIcon(QIcon::fromTheme(u"document-edit"_s));
        gridLayout->addWidget(pbEdit, 1, 2, 1, 1);
    }

    retranslateUi(ToolSelectorForm);

    QMetaObject::connectSlotsByName(ToolSelectorForm);
}

void ToolSelectorForm::retranslateUi(QWidget* ToolSelectorForm) {
    ToolSelectorForm->setWindowTitle(QCoreApplication::translate("ToolSelectorForm", "Form", nullptr));
    if(counter > 1)
        label_->setText(QCoreApplication::translate("ToolSelectorForm", "Tool %1:", nullptr).arg(counter));
    else
        label_->setText(QCoreApplication::translate("ToolSelectorForm", "Tool:", nullptr));
    pbEdit->setText(QCoreApplication::translate("ToolSelectorForm", "Edit", nullptr));
    pbSelect->setText(QCoreApplication::translate("ToolSelectorForm", "Select", nullptr));
}

#include "moc_tool_selectorform.cpp"
