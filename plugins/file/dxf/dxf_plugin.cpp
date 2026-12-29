/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License:                                                                     *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "dxf_plugin.h"
#include "dxf_file.h"
#include "dxf_node.h"
#include "dxf_settingstab.h"

#include "geo/cancel.h"

#include "entities/dxf_circle.h"
#include "section/dxf_blocks.h"
#include "section/dxf_entities.h"
#include "section/dxf_headerparser.h"
#include "section/dxf_tables.h"

#include "tables/dxf_layer.h"

#include "drill/drill_form.h"

#include <QtWidgets>

namespace Dxf {

Plugin::Plugin(QObject* parent)
    : AbstractFilePlugin{parent} {
}

AbstractFile* Plugin::parseFile(const QString& fileName, uint32_t type_) {
    if(type_ != type()) return nullptr;
    QFile file{fileName};
    if(!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        emit fileError(fileName, file.errorString());
        return nullptr;
    }

    file_ = new File;
    file_->setFileName(fileName);

    int line = 1;

    Codes codes;
    codes.reserve(10000);

    QByteArray data = file.readAll();
    file.close();

    detectEncoding(data);
    if(!isValidUtf8(data))
        data = toQString(data).toUtf8();

    QTextStream in{data /*&file*/};

    in.setAutoDetectUnicode(true); // BOM  ???

    // Ключ прогресса -- ПОЛНЫЙ путь: по нему окно находит свою строку, а
    // короткое имя не уникально (два detail.dxf из разных папок делили бы одну).
    emit fileProgress(fileName, int(data.count('\n')) + 1, 0);

    QString ahead; // прочитанная наперёд строка кода
    bool hasAhead{};
    auto getCode = [&, this] {
        // Code
        QString strCode(std::exchange(hasAhead, false) ? std::move(ahead) : in.readLine());
        // Пустой хвост: файл кончился без EOF, ставим его сами.
        if(in.atEnd() && strCode.trimmed().isEmpty()) {
            codes.emplace_back(0, u"EOF"_s, line);
            return codes.back();
        }
        file_->lines().push_back(strCode);
        bool ok;
        auto code(strCode.toInt(&ok));
        if(!ok)
            throw u"Unknown code: raw str %1, line %2!"_s.arg(strCode).arg(line);
        // Value
        QString strValue(in.readLine());
        file_->lines().push_back(strValue);
        int multi{};
        // Значение -- одна строка. Но встречаются файлы, где MTEXT после \P
        // перенесён на следующую; её выдаёт то, что это не групповой код.
        while(strValue.endsWith(u"\\P"_s) && !in.atEnd()) {
            ahead = in.readLine();
            bool isCode;
            ahead.toInt(&isCode);
            if(hasAhead = isCode; hasAhead) break;
            file_->lines().push_back(ahead);
            strValue.append(u'\n' + ahead);
            ++multi;
        }
        codes.emplace_back(code, strValue, line);
        line += 2 + multi;
        return codes.back();
    };

    try {
        int ctr{};
        do {
            getCode();
            // Считаем ПАРЫ (код + значение), а меряем строками: line растёт на
            // 2 и больше за пару, так что делить на порог надо счётчик пар.
            if(!(++ctr % 500)) {
                emit fileProgress(fileName, 0, line);
                // Отклик на кнопку отмены -- та же порция, что и у прогресса:
                // чаще незачем, а проверка не бесплатна.
                Geo::checkCancelled();
            }
            // После EOF читать нечего, даже если в файле остались пустые строки.
        } while(!codes.back().isMark(u"EOF"));
        codes.shrink_to_fit();

        Timer t{"Section Parser"};

        for(auto it = codes.begin(), from = codes.begin(), to = codes.begin(); it != codes.end(); ++it) {
            if(it->isMark(u"SECTION")) from = it;
            if(auto it_ = it + 1; it->isMark(u"ENDSEC") && (it_->isMark(u"SECTION") || it_->isMark(u"EOF"))) {
                // emit fileProgress(file_->shortName(), 0, progressCtr++);
                to = it;
                // const auto type = SectionParser::toType(*(from + 1)); // FIXME
                auto code = (from + 1)->string();
                const auto type = SectionParser::toType(code);
                switch(type) {
                case SectionParser::HEADER:
                    file_->sections_[type] = new SectionHEADER{file_, from, to};
                    continue;
                case SectionParser::CLASSES:
                    // dxfFile()->sections_[type] = new SectionCLASSES{dxfFile(), from, to};
                    continue;
                case SectionParser::TABLES:
                    file_->sections_[type] = new SectionTABLES{file_, from, to};
                    continue;
                case SectionParser::BLOCKS:
                    file_->sections_[type] = new SectionBLOCKS{file_, from, to};
                    continue;
                case SectionParser::ENTITIES:
                    file_->sections_[type] = new SectionENTITIES{file_, from, to};
                    continue;
                case SectionParser::OBJECTS:
                    // dxfFile()->sections_[type] = new SectionOBJECTS{dxfFile(), from, to};
                    continue;
                case SectionParser::THUMBNAILIMAGE:
                    // dxfFile()->sections_[type] = new SectionTHUMBNAILIMAGE{dxfFile(), from, to};
                    continue;
                default:
                    // Новые версии добавляют свои секции (ACDSDATA) -- чертежу
                    // они не нужны.
                    qWarning().noquote() << file_->shortName() << u"-- section skipped:"_s << code;
                    continue;
                }
            }
        }
        if(file_->sections_.size() == 0) {
            delete file_;
            file_ = nullptr;
            emit fileError(QFileInfo(fileName).fileName(), tr("No sections found!"));
        } else {
            // Проекционные слои строятся точной геометрией и на крупной сети
            // считаются долго -- отмена внутрь них уходит сама, областью
            // Geo::CancelScope, заведённой в AbstractFilePlugin::parseFileTask.
            file_->applyUnits();
            file_->assignDepths();
            file_->createProjectionLayers();
            emit fileReady(file_);
        }
    } catch(const Geo::Cancelled&) {
        // Отмена пользователем -- не ошибка: ни в лог, ни в диалог ошибок.
        // Сигналы шлёт AbstractFilePlugin::parseFileTask, туда и пробрасываем.
        // Ловим ДО std::exception: Cancelled от него наследуется и иначе уехал
        // бы в общий обработчик ошибок.
        delete file_;
        file_ = nullptr;
        throw;
    } catch(const QString& wath) {
        qWarning() << u"exeption QString:"_s << wath;
        emit fileError(QFileInfo(fileName).fileName(), wath);
        delete file_;
        file_ = nullptr;
        return nullptr;
    } catch(const std::exception& e) {
        qWarning() << u"exeption:"_s << e.what();
        emit fileError(QFileInfo(fileName).fileName(), u"Unknown Error! "_s + QString::fromUtf8(e.what()));
        delete file_;
        file_ = nullptr;
        return nullptr;
    } catch(...) {
        qWarning() << u"exeption:"_s << errno;
        emit fileError(QFileInfo(fileName).fileName(), u"Unknown Error! "_s + QString::number(errno));
        delete file_;
        file_ = nullptr;
        return nullptr;
    }
    return file_;
}

bool Plugin::thisIsIt(const QString& fileName) {

    if(fileName.endsWith(u".dxf"_s, Qt::CaseInsensitive))
        return true;

    QFile file{fileName};
    if(!file.open(QFile::ReadOnly | QFile::Text))
        return false;

    QTextStream in{&file};
    do {
        QString line(in.readLine());
        if(line.toInt() == 999) {
            line = in.readLine();
            line = in.readLine();
        }
        if(line.toInt() != 0)
            break;
        if(line = in.readLine(); line != u"SECTION"_s)
            break;
        if(line = in.readLine(); line.toInt() != 2)
            break;
        if(line = in.readLine(); line != u"HEADER"_s)
            break;
        return true;
    } while(false);
    return false;
}

uint32_t Plugin::type() const { return DXF; }

AbstractFile* Plugin::loadFile(std::string_view json) const { return Serial::load<File>(json); }

// Имя типа — из аннотации на классе File: один источник истины.
std::string_view Plugin::typeName() const { return Serial::typeNameOf<File>(); }

QIcon Plugin::icon() const { return decoration(Qt::lightGray, u'D'); }

AbstractFileSettings* Plugin::createSettingsTab(QWidget* parent) {
    auto settingsTab = new SettingsTab{parent};
    settingsTab->setWindowTitle(u"DXF"_s);
    return settingsTab;
}

void Plugin::updateFileModel(AbstractFile* file) {
    const auto fm = App::fileModelPtr();
    // Индекс САМОГО узла файла, а не собранный вручную. Прежде здесь стояло
    // fm->createIndex(0, 0, fileIndex.internalId()): указатель настоящий, а
    // строка всегда 0. У первого файла это совпадало со строкой узла, у второго
    // и дальше -- нет, и begin/endInsertRows получали родителя, чья строка
    // врёт. По этому индексу модель правит постоянные индексы и уведомляет вид,
    // так что дерево оставалось с испорченным соответствием строк и узлов.
    const QModelIndex fileIndex = file->node()->index();
    auto* item = fm->getItem(fileIndex);
    // clean before insert new layers
    if(int count = item->childCount(); count) {
        fm->beginRemoveRows(fileIndex, 0, count - 1);
        do {
            item->remove(--count);
        } while(count);
        fm->endRemoveRows();
    }
    Dxf::Layers layers;
    std::map<QString, std::vector<std::pair<QString, Layer*>>> floors; // вид -> его площадки

    for(auto& [name, layer]: static_cast<File*>(file)->layers())
        if(layer->isEmpty()) continue;
        else if(layer->parentName().isEmpty()) layers[name] = layer;
        else floors[layer->parentName()].emplace_back(name, layer);
    // Пустой файл (секции есть, рисовать нечего) даёт size() - 1 == -1, и
    // beginInsertRows на таком диапазоне -- обращение к модели с мусором.
    if(layers.empty()) return;
    fm->beginInsertRows(fileIndex, 0, int(layers.size()) - 1);

    for(auto& [name, layer]: layers) {
        auto* node = new Dxf::NodeLayer{name, layer};
        // Сверху вниз, а не по имени: «10.000» по алфавиту раньше «2.000».
        auto& children = floors[name];
        r::stable_sort(children, {}, [](const auto& floor) { return floor.second->depth(); });
        for(auto& [name, layer]: children) node->addChild(new Dxf::NodeLayer{name, layer});
        item->addChild(node);
    }
    fm->endInsertRows();
}

std::vector<Cli::Command> Plugin::commands() {
    const QString layer = u"<layer>"_s;
    Cli::Command layers{
        u"dxf-layers"_s, u"Show and hide the layers of a DXF file; hidden ones are not selected. Without parameters prints them"_s,
        {
            {.name = u"file"_s, .value = u"<name>"_s, .help = u"DXF file"_s, .byDefault = u"the only one"_s},
            {.name = u"only"_s, .value = layer, .help = u"show these layers and hide the others, * and ? are allowed"_s, .many = true},
            {.name = u"show"_s, .value = layer, .help = u"show these layers"_s, .many = true},
            {.name = u"hide"_s, .value = layer, .help = u"hide these layers"_s, .many = true},
            {.name = u"areas"_s, .value = layer, .help = u"take closed contours of these layers as areas"_s, .many = true},
            {.name = u"lines"_s, .value = layer, .help = u"take the bare lines of these layers"_s, .many = true},
        },
        [this](const Cli::Values& values) {
            auto* file = static_cast<File*>(findFile(values.value(u"file"_s)));
            QStringList names;
            for(const auto& [name, layer]: file->layers())
                if(!layer->isEmpty()) names << name;
            auto matching = [&](const QString& param) {
                QStringList found;
                for(const QString& mask: values.all(param)) {
                    const auto size = found.size();
                    for(const QString& name: names)
                        if(Cli::fits(mask, name)) found << name;
                    if(size == found.size())
                        throw Cli::UsageError{u"%1: there is no layer \"%2\"; there are: %3"_s.arg(param, mask, names.join(u", "_s))};
                }
                return found;
            };
            const QStringList only = matching(u"only"_s), show = matching(u"show"_s), hide = matching(u"hide"_s);
            const QStringList areas = matching(u"areas"_s), lines = matching(u"lines"_s);
            const bool print = values.items.empty() || (values.items.size() == 1 && values.has(u"file"_s));
            for(const QString& name: names) {
                if(print) {
                    static constexpr QStringView views[]{u"areas", u"lines", u"both"};
                    const auto* layer = file->layers().at(name);
                    const auto view = std::clamp(int(layer->itemsType()), 0, 2);
                    Cli::print(u"%1\t%2\t%3"_s.arg(layer->isVisible() ? u"shown"_s : u"hidden"_s, views[view], name));
                    continue;
                }
                if(!only.isEmpty()) file->setLayerVisible(name, only.contains(name));
                if(show.contains(name)) file->setLayerVisible(name, true);
                if(hide.contains(name)) file->setLayerVisible(name, false);
                if(areas.contains(name)) file->setLayerItemsType(name, ItemsType::Normal);
                if(lines.contains(name)) file->setLayerItemsType(name, ItemsType::Paths);
            }
        }
    };
    return {std::move(layers)};
}

} // namespace Dxf

#include "moc_dxf_plugin.cpp"
