/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 30, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "step_plugin.h"

#include "step_file.h"
#include "step_node.h"
#include "step_reader.h"
#include "step_settingstab.h"
#include "step_sources.h"
#include "step_threads.h"

#include "geo/cancel.h"

#include <QtWidgets>

namespace Step {

// Описание модуля приходит из его метаданных (PLUG_INFO в CMakeLists.txt), и
// lupdate его не видит. Перевод -- здесь, а не со всеми в common/plugindata.cpp:
// модуль ставится и отдельно, в уже выпущенную программу.
[[maybe_unused]] static constexpr const char* pluginStrings[]{
    QT_TRANSLATE_NOOP("PluginData", "Opening STEP Files"),
};

Plugin::Plugin(QObject* parent)
    : AbstractFilePlugin{parent} {
    // Виды по новой отметке тел не посчитались -- вернуть прежнюю. Объект qApp:
    // сам плагин живёт в потоке разбора, а дерево -- в главном.
    auto revert = [](const QString& fileName) {
        if(!Sources::busy(fileName)) return;
        Sources::revert(fileName);
        for(AbstractFile* file: App::project().files(STEP))
            if(file->name() == fileName) static_cast<File*>(file)->rowsChanged();
    };
    connect(this, &AbstractFilePlugin::fileError, qApp, revert);
    connect(this, &AbstractFilePlugin::fileCanceled, qApp, revert);
}

bool Plugin::thisIsIt(const QString& fileName) {
    if(fileName.endsWith(u".step"_s, Qt::CaseInsensitive) || fileName.endsWith(u".stp"_s, Qt::CaseInsensitive)) return true;
    QFile file{fileName};
    return file.open(QFile::ReadOnly) && file.read(256).trimmed().startsWith("ISO-10303-21");
}

std::shared_ptr<const Model> Plugin::readModel(const QString& fileName) {
    const QDateTime modified = QFileInfo{fileName}.lastModified();
    if(auto model = Sources::model(fileName, modified)) return model;
    QFile file{fileName};
    if(!file.open(QFile::ReadOnly)) {
        emit fileError(fileName, file.errorString());
        return {};
    }
    if(!file.read(256).contains("ISO-10303-21")) {
        emit fileError(fileName, StepObj::tr("This is not a STEP file."));
        return {};
    }
    file.close();
    try {
        // Первая половина хода -- чтение, вторая -- виды.
        Model shapes = read(fileName.toStdString(), Geo::cancelToken(),
            [&](int percent) { emit fileProgress(fileName, 0, std::max(percent / 2, 1)); });
        Geo::checkCancelled(); // прерванное чтение отдаёт пустую модель
        findThreads(shapes);
        auto model = std::make_shared<const Model>(std::move(shapes));
        Sources::keep(fileName, model, modified);
        return model;
    } catch(const ReadError& e) {
        switch(e.kind) {
        case ReadError::CannotRead: emit fileError(fileName, StepObj::tr("The STEP file cannot be read, it may be damaged.")); break;
        case ReadError::NoShapes  : emit fileError(fileName, StepObj::tr("There are no bodies or surfaces in the file.")); break;
        case ReadError::Failure   : emit fileError(fileName, StepObj::tr("The STEP file cannot be read: %1").arg(QString::fromStdString(e.what()))); break;
        }
        return {};
    }
}

AbstractFile* Plugin::parseFile(const QString& fileName, uint32_t type_) {
    if(type_ != type()) return nullptr;
    emit fileProgress(fileName, 100, 0);
    const auto model = readModel(fileName);
    if(!model) return nullptr;

    // Имена в файле бывают и в местной кодировке.
    Bodies bodies = model->solids
        | v::transform([](const Solid& solid) { return Body{isValidUtf8(solid.name) ? QString::fromStdString(solid.name) : toQString(solid.name)}; })
        | r::to<Bodies>();
    // Файл изменился, и тела в нём другие -- прежняя отметка не про них.
    if(Bodies wanted = Sources::wanted(fileName); r::equal(wanted, bodies, {}, &Body::name, &Body::name)) bodies = std::move(wanted);

    auto file = std::make_unique<File>();
    file->setFileName(fileName);
    file->build(*model, std::move(bodies), [&](double share) { emit fileProgress(fileName, 0, 50 + int(share * 49)); });
    emit fileReady(file.get());
    return file.release();
}

AbstractFile* Plugin::loadFile(std::string_view json) const { return Serial::load<File>(json); }

// Имя типа -- из аннотации на классе File: один источник истины.
std::string_view Plugin::typeName() const { return Serial::typeNameOf<File>(); }

QIcon Plugin::icon() const { return decoration(Qt::lightGray, u'S'); }

AbstractFileSettings* Plugin::createSettingsTab(QWidget* parent) {
    auto* tab = new SettingsTab{parent};
    tab->setWindowTitle(u"STEP"_s);
    return tab;
}

void Plugin::updateFileModel(AbstractFile* file) { static_cast<Node*>(file->node())->rebuildRows(); }

std::vector<Cli::Command> Plugin::commands() {
    // Имена из names, подходящие под образцы параметра param.
    auto matching = [](const Cli::Values& values, const QString& param, const QStringList& names, const QString& what) {
        std::set<int> found;
        for(const QString& mask: values.all(param)) {
            const auto size = found.size();
            for(int i{}; const QString& name: names) {
                if(Cli::fits(mask, name)) found.insert(i);
                ++i;
            }
            if(size == found.size() && r::none_of(names, [&](const QString& name) { return Cli::fits(mask, name); }))
                throw Cli::UsageError{u"%1: there is no %2 \"%3\"; there are: %4"_s.arg(param, what, mask, names.join(u", "_s))};
        }
        return found;
    };
    auto printOnly = [](const Cli::Values& values) { return values.items.empty() || (values.items.size() == 1 && values.has(u"file"_s)); };
    const Cli::Param file{.name = u"file"_s, .value = u"<name>"_s, .help = u"STEP file"_s, .byDefault = u"the only one"_s};

    const QString layer = u"<layer>"_s;
    Cli::Command layers{
        u"step-layers"_s, u"Show and hide the views of a STEP model; hidden ones are not selected and not drilled. Without parameters prints them"_s,
        {
            file,
            {.name = u"only"_s, .value = layer, .help = u"show these layers and hide the others, * and ? are allowed"_s, .many = true},
            {.name = u"show"_s, .value = layer, .help = u"show these layers"_s, .many = true},
            {.name = u"hide"_s, .value = layer, .help = u"hide these layers"_s, .many = true},
            {.name = u"areas"_s, .value = layer, .help = u"take these layers as areas"_s, .many = true},
            {.name = u"lines"_s, .value = layer, .help = u"take the bare edges of these layers"_s, .many = true},
            {.name = u"top"_s, .value = layer, .help = u"machine these views from the top side"_s, .many = true},
            {.name = u"bottom"_s, .value = layer, .help = u"machine these views from the bottom side: they are laid mirrored, as seen through the part"_s, .many = true},
        },
        [this, matching, printOnly](const Cli::Values& values) {
            auto* file = static_cast<File*>(findFile(values.value(u"file"_s)));
            const auto names = file->layers() | v::keys | r::to<QStringList>();
            if(printOnly(values)) {
                static constexpr QStringView views[]{u"areas", u"lines", u"both"};
                for(const auto& [name, layer]: file->layers())
                    Cli::print(u"%1\t%2\t%3\t%4"_s.arg(file->isVisible() && layer.visible ? u"shown"_s : u"hidden"_s, views[int(layer.itemsType)], layer.side == Bottom ? u"bottom"_s : u"top"_s, name));
                return;
            }
            auto of = [&](const QString& param) { return matching(values, param, names, u"layer"_s); };
            const auto only = of(u"only"_s), show = of(u"show"_s), hide = of(u"hide"_s), areas = of(u"areas"_s), lines = of(u"lines"_s),
                       top = of(u"top"_s), bottom = of(u"bottom"_s);
            for(int i{}; const QString& name: names) {
                if(!only.empty()) file->setLayerVisible(name, only.contains(i));
                if(show.contains(i)) file->setLayerVisible(name, true);
                if(hide.contains(i)) file->setLayerVisible(name, false);
                if(areas.contains(i)) file->setLayerItemsType(name, ItemsType::Normal);
                if(lines.contains(i)) file->setLayerItemsType(name, ItemsType::Paths);
                if(top.contains(i)) file->setLayerSide(name, Top);
                if(bottom.contains(i)) file->setLayerSide(name, Bottom);
                ++i;
            }
        }
    };

    const QString body = u"<body>"_s;
    Cli::Command bodies{
        u"step-bodies"_s, u"Choose the bodies of a STEP assembly from which the views are built. Without parameters prints them"_s,
        {
            file,
            {.name = u"only"_s, .value = body, .help = u"take these bodies and drop the others, * and ? are allowed"_s, .many = true},
            {.name = u"show"_s, .value = body, .help = u"add these bodies"_s, .many = true},
            {.name = u"hide"_s, .value = body, .help = u"drop these bodies"_s, .many = true},
        },
        [this, matching, printOnly](const Cli::Values& values) {
            auto* file = static_cast<File*>(findFile(values.value(u"file"_s)));
            const QStringList names = displayNames(file->bodies());
            if(printOnly(values)) {
                for(auto&& [name, body]: v::zip(names, file->bodies())) Cli::print(u"%1\t%2"_s.arg(body.on ? u"shown"_s : u"hidden"_s, name));
                return;
            }
            auto of = [&](const QString& param) { return matching(values, param, names, u"body"_s); };
            const auto only = of(u"only"_s), show = of(u"show"_s), hide = of(u"hide"_s);
            const QString path = file->name();
            for(int i{}; i < names.size(); ++i) {
                if(!only.empty()) Sources::want(path, size_t(i), only.contains(i));
                if(show.contains(i)) Sources::want(path, size_t(i), true);
                if(hide.contains(i)) Sources::want(path, size_t(i), false);
            }
            static_cast<Node*>(file->node())->rebuildNow();
            Cli::wait([&path] { return !Sources::busy(path); });
        }
    };
    return {std::move(layers), std::move(bodies)};
}

} // namespace Step

#include "moc_step_plugin.cpp"
