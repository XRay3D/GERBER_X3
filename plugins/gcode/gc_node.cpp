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
#include "gc_node.h"
#include "abstract_file.h"
#include "gc_file.h"
#include "gc_programdialog.h"
#include "gc_simdialog.h"

#include "app.h"
#include "ft_model.h"
#include "project.h"

#include <QFileInfo>
#include <QIcon>
#include <QMenu>
#include <QMessageBox>
#include <QTimer>

#include "ft_view.h"

namespace GCode {

Node::Node(AbstractFile* file)
    : FileTree::Node(FileTree::File)
    , file(file) {
}

Node::~Node() {
    // Файла больше нет -- смотреть в окне просмотра нечего.
    Dialog::programClosed(file->id());
    App::project().deleteFile(file->id());
    SimDialog::projectChanged(); // пересчёт отложенный: файла к нему уже нет
}

bool Node::setData(const QModelIndex& index, const QVariant& value, int role) {

    switch(index.column()) {
    case FileTree::Column::NameColorVisible:
        switch(role) {
        case Qt::CheckStateRole:
            file->itemGroup()->setVisible(value.value<Qt::CheckState>() == Qt::Checked);
            return true;
        case Qt::EditRole: {
            // Переименование по F2 меняет имя ПРОГРАММЫ, а отображаемое имя
            // пересобирается из него так же, как это делает Form::fileHandler.
            // Иначе programName_ разъехался бы с меткой в дереве, и поиск
            // коллизий начал бы срабатывать не на то.
            auto* gcFile = static_cast<File*>(file);
            if(value == data(index, Qt::EditRole)) return false; // ничего не меняли
            gcFile->setProgramName(value.toString());
            // Params::tool() индексирует tools без проверки: у УП без инструмента
            // (отладочные файлы) суффикса просто не будет.
            const auto& params = gcFile->params();
            gcFile->setFileName(params.tools.empty()
                    ? gcFile->programName()
                    : gcFile->programName() + params.depthTag() + u'_' + params.tool().nameEnc());
            return true;
        }
        default:;
        }
        [[fallthrough]]; // роль FileTree::Select обрабатывается ниже, в default
    case FileTree::Column::Side:
        switch(role) {
        case Qt::EditRole: {
            const auto newSide = static_cast<Side>(value.toBool());
            if(newSide == file->side()) return true; // холостой выбор той же стороны

            auto* gcFile = static_cast<File*>(file);
            gcFile->setSide(newSide);
            // Текст УП стороной и задан: снизу он зеркальный (см.
            // File::mirrorAndOffsetCurves), сверху идёт как есть. Пересобрать
            // его надо ЗДЕСЬ -- иначе до следующего «Save Toolpath» файл
            // остался бы с чужой стороной, а окно просмотра показывало бы её
            // же. Сама геометрия на сцене не меняется: зеркалит вывод, а не
            // чертёж.
            gcFile->regenerate();
            // Подпись в дереве несёт сторону суффиксом (_TS/_BS), и её строка
            // тоже устарела.
            App::fileModel().updateNode(this);
            // Наклонное пятно лазера вместе с программой не зеркалится: отступы
            // посчитаны под прежнюю сторону. Окно -- вне setData модели.
            if(const auto& params = gcFile->params(); !params.tools.empty())
                if(const QPointF shift = params.tool().spotShift(); shift.x() * shift.y() != 0.0)
                    QTimer::singleShot(0, qApp, [angle = params.tool().angle()] {
                        QMessageBox::warning(qApp->activeWindow(), QObject::tr("Warning"),
                            QObject::tr("The laser spot is rotated by %1°, and the toolpath is calculated for the board side selected when it was created. After changing the side, create the toolpath again.").arg(angle));
                    });
            return true;
        }
        default:;
        }
        [[fallthrough]];
    default:
        if(role == FileTree::Select) {
            file->itemGroup()->setZValue((value.toBool() ? +(file->id() + 1) : -(file->id() + 1)) * 1000);
            return true;
        }
        return false;
    }
}

QString Node::editMark() const {
    const auto* gcFile = static_cast<const File*>(file);
    if(gcFile->isTextStale()) return u" ["_s + QObject::tr("outdated edit") + u']';
    if(gcFile->isTextEdited()) return u" ["_s + QObject::tr("edited") + u']';
    return {};
}

QVariant Node::data(const QModelIndex& index, int role) const {
    switch(index.column()) {
    case FileTree::Column::NameColorVisible:
        switch(role) {
        case Qt::DisplayRole:
            // if (file->shortName().endsWith(App::gcSettings().fileExtension()))
            // return file->shortName();
            // else
            return {
                file->shortName() + QStringList{u"_TS"_s, u"_BS"_s}
                  [file->side()]
                + editMark()
            };
        case Qt::EditRole: {
            // Правится имя программы; суффикс инструмента к нему допишет setData.
            const QString& name = static_cast<File*>(file)->programName();
            return name.isEmpty() ? file->shortName() : name;
        }
        case Qt::ToolTipRole: {
            QString tip = file->shortName() + u'\n' + file->name();
            const auto* gcFile = static_cast<const File*>(file);
            if(gcFile->isTextStale()) tip += u'\n' + QObject::tr("The text was edited by hand and is outdated: the settings, the side or the zero point have changed since then");
            else if(gcFile->isTextEdited()) tip += u'\n' + QObject::tr("The text was edited by hand");
            return tip;
        }
        case Qt::CheckStateRole: return file->itemGroup()->isVisible() ? Qt::Checked : Qt::Unchecked;
        case Qt::DecorationRole: return file->icon();
        case FileTree::Id      : return id();
        default                : return {};
        }
    case FileTree::Column::Side:
        switch(role) {
        case Qt::DisplayRole:
        case Qt::ToolTipRole: return sideStr(file->side());
        case Qt::EditRole   : return static_cast<bool>(file->side());
        default             : return {};
        }
    default: return {};
    }
}

Qt::ItemFlags Node::flags(const QModelIndex& index) const {
    Qt::ItemFlags itemFlag = Qt::ItemIsEnabled | Qt::ItemNeverHasChildren | Qt::ItemIsSelectable /*| Qt::ItemIsDragEnabled*/;
    switch(index.column()) {
    case FileTree::Column::NameColorVisible:
        // if (file->shortName().endsWith(App::gcSettings().fileExtension()))
        // return itemFlag | Qt::ItemIsUserCheckable;
        return itemFlag | Qt::ItemIsUserCheckable | Qt::ItemIsEditable;
    case FileTree::Column::Side: {
        // if (file->shortName().endsWith(App::gcSettings().fileExtension()))
        // return itemFlag;
        return itemFlag | Qt::ItemIsEditable;
    }
    default: return itemFlag;
    }
}

void Node::menu(QMenu& menu, FileTree::View* tv) {
    menu.addAction(QIcon::fromTheme(u"document-save"_s), QObject::tr("&Save Toolpath"), [tv, this] {
        emit tv->saveGCodeFile(id());
    });
    menu.addSeparator();
    menu.addAction(QIcon::fromTheme(u"hint"_s), QObject::tr("&Hide other"),
        tv, &FileTree::View::hideOther);
    // Реестр окон держит сам Dialog: одно окно на файл, оно же обновляется при
    // перегенерации и закрывается при удалении.
    menu.addAction(QIcon(), QObject::tr("&Show source"), [tv, this] {
        Dialog::showFor(id(), file->lines2(), file->name(), tv);
    });
    menu.addSeparator();
    menu.addAction(QIcon::fromTheme(u"edit-delete"_s), QObject::tr("&Delete Toolpath"), tv, &FileTree::View::closeFile);
}

bool Node::doubleClicked(FileTree::View* tv) {
    emit tv->editGCodeFile(id());
    return true;
}

int Node::id() const { return file->id(); }

} // namespace GCode
