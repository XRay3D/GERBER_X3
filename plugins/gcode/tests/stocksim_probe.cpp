// Проба снятия материала: простые ходы режутся в карту глубин, глубины
// читаются обратно и сверяются с формулой.
//
//   gcode_stocksim_probe [--tess] [--es [--try-tess]] [--image файл.png]
//
// --tess  -- контекст OpenGL 4.0 core: показ тесселяцией (рез тот же);
// --es    -- контекст OpenGL ES 3.2: глубины оттуда не читаются, только снимок;
//            с --try-tess -- тесселяцией;
// --image -- снимок заготовки, чтобы посмотреть глазами.

#include "gc_stocksim.h"

#include <QGuiApplication>
#include <QImage>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>

#include <cmath>
#include <cstdio>
#include <numbers>

using GCode::StockSim;
using namespace Qt::Literals;

namespace {

constexpr double pi = std::numbers::pi;
int failures{};

StockSim::Cutter flat(float radius) { return {radius, {0.f, 0.f}}; }

StockSim::Cutter cone(float tip, float angle, float major) {
    StockSim::Cutter cutter{major, {}};
    const double slope = std::tan(angle * 0.5 * pi / 180.0);
    for(int i{}; i < 256; ++i)
        cutter.profile.push_back(float(std::max(0.0, major * i / 255.0 - tip) / slope));
    return cutter;
}

StockSim::Cutter drill(float radius, float angle) {
    StockSim::Cutter cutter{radius, {}};
    const double rise = std::tan((180.0 - angle) * 0.5 * pi / 180.0);
    for(int i{}; i < 256; ++i) cutter.profile.push_back(float(radius * i / 255.0 * rise));
    return cutter;
}

StockSim::Cutter ball(float radius) {
    StockSim::Cutter cutter{radius, {}};
    for(int i{}; i < 256; ++i) {
        const double r = radius * i / 255.0;
        cutter.profile.push_back(float(radius - std::sqrt(std::max(0.0, double(radius) * radius - r * r))));
    }
    return cutter;
}

struct Reader {
    std::vector<float> depth;
    QSize size;
    QRectF rect;
    double texel;
    double at(double x, double y) const {
        const int i = std::clamp(int((x - rect.x()) / texel), 0, size.width() - 1);
        const int j = std::clamp(int((y - rect.y()) / texel), 0, size.height() - 1);
        return depth[size_t(j) * size.width() + i];
    }
    void expect(const char* what, double x, double y, double want, double tolerance) const {
        const double got = at(x, y);
        const bool ok = std::abs(got - want) <= tolerance;
        if(!ok) ++failures;
        std::printf("%-44s (%6.2f, %5.2f)  ждём %.4f  есть %.4f  %s\n", what, x, y, want, got, ok ? "ok" : "ОШИБКА");
    }
};

} // namespace

int main(int argc, char** argv) {
    QGuiApplication app{argc, argv};
    const QStringList args = app.arguments();
    const bool tess = args.contains(u"--tess"_s);
    const QString image = args.contains(u"--image"_s) ? args.value(args.indexOf(u"--image"_s) + 1) : QString{};

    QSurfaceFormat format;
    format.setDepthBufferSize(24);
    if(tess) {
        format.setVersion(4, 0);
        format.setProfile(QSurfaceFormat::CoreProfile);
    }
    if(args.contains(u"--es"_s)) { // как в сессии Wayland
        format.setRenderableType(QSurfaceFormat::OpenGLES);
        format.setVersion(3, 2);
    }
    QOpenGLContext context;
    context.setFormat(format);
    QOffscreenSurface surface;
    surface.setFormat(format);
    surface.create();
    if(!context.create() || !context.makeCurrent(&surface)) {
        std::printf("нет контекста OpenGL\n");
        return 2;
    }
    std::printf("контекст: %s %d.%d\n", context.isOpenGLES() ? "OpenGL ES" : "OpenGL",
        context.format().majorVersion(), context.format().minorVersion());

    StockSim sim;
    const StockSim::Level level = sim.init(tess || args.contains(u"--try-tess"_s));
    std::printf("уровень: %s\n", level == StockSim::Tessellation ? "тесселяция" : level == StockSim::Grid ? "сетка"
                                                                                                           : "нет");
    if(level == StockSim::None) return 2;

    const StockSim::Stock stock{.rect{0.0, 0.0, 20.0, 12.0}, .thickness = 1.5, .copper = 0.035};
    sim.setStock(stock, 2000);
    enum { Mill, Vbit, Drill, Ball };
    const float major = float(0.05 + 2.0 * std::tan(30.0 * pi / 180.0)); // гравёр: кромка 2 мм
    sim.setTools({flat(0.5f), cone(0.05f, 60.f, major), drill(0.5f, 118.f), ball(0.5f)});

    auto sweep = [](QVector3D from, QVector3D to, int cutter, int side = StockSim::Top, int flags = 0) {
        return StockSim::Sweep{.from = from, .to = to, .color = qRgb(40, 90, 200), .cutter = quint16(cutter), .side = quint8(side), .flags = quint8(flags)};
    };
    const std::vector<StockSim::Sweep> sweeps{
        sweep({5, 2, 0.4f}, {15, 2, 0.4f}, Mill),                    // паз фрезой
        sweep({5, 4, 0.3f}, {15, 4, 0.3f}, Vbit),                    // канавка гравёром
        sweep({3, 8, 0.0f}, {3, 8, 1.0f}, Drill),                    // сверло на месте
        sweep({5, 6, 0.0f}, {15, 6, 1.0f}, Mill),                    // наклонный ход
        sweep({5, 8, 0.5f}, {15, 8, 0.5f}, Ball),                    // шар
        sweep({5, 10, 0.4f}, {15, 10, 0.4f}, Mill, StockSim::Top, StockSim::Rapid), // врезание холостым
        sweep({18, 10, 2.0f}, {18, 10, 2.0f}, Mill),                 // насквозь
        sweep({17, 4, 0.6f}, {17, 6, 0.6f}, Mill, StockSim::Bottom), // с нижней стороны
        sweep({10, 11, -1.f}, {12, 11, -1.f}, Mill),                 // над заготовкой
        sweep({1, 1, 0.3f}, {1, 3, 0.9f}, Vbit),                     // наклонный ход конусом
    };
    sim.cut(sweeps);

    Reader top{sim.readDepth(StockSim::Top), sim.mapSize(), stock.rect, sim.texel()};
    Reader bottom{sim.readDepth(StockSim::Bottom), sim.mapSize(), stock.rect, sim.texel()};
    const bool readable = !top.depth.empty();
    if(!readable) std::printf("глубины не читаются (OpenGL ES): только снимок\n");
    if(readable) {
        std::printf("карта %dx%d, тексель %.4f мм\n", top.size.width(), top.size.height(), top.texel);
        const double eps = 1e-4, texel = sim.texel();

        top.expect("паз: середина", 10, 2, 0.4, eps);
        top.expect("паз: у стенки внутри", 10, 2.48, 0.4, eps);
        top.expect("паз: за стенкой", 10, 2.52, 0.0, eps);
        top.expect("паз: скругление конца внутри", 15.48, 2, 0.4, eps);
        top.expect("паз: за концом", 15.52, 2, 0.0, eps);
        top.expect("паз: до начала", 4.48, 2, 0.0, eps);

        const double slope = std::tan(30.0 * pi / 180.0);
        top.expect("гравёр: ось", 10, 4, 0.3, eps + texel / slope);
        top.expect("гравёр: бок", 10, 4.1, 0.3 - (0.1 - 0.05) / slope, 1.5 * texel / slope);
        top.expect("гравёр: за кромкой у поверхности", 10, 4 + 0.05 + 0.3 * slope + 0.02, 0.0, eps);

        const double rise = std::tan(31.0 * pi / 180.0);
        top.expect("сверло: вершина", 3, 8, 1.0, 1.5 * texel * rise);
        top.expect("сверло: на радиусе 0.4", 3.4, 8, 1.0 - 0.4 * rise, 1.5 * texel * rise);
        top.expect("сверло: за краем", 3.52, 8, 0.0, eps);

        // Наклонный ход: над точкой глубже всего фреза в конце участка, с которого достаёт.
        top.expect("наклон: ось", 10, 6, 0.55, 1.5 * texel * 0.1 + 1e-3);
        top.expect("наклон: сбоку 0.3", 10, 6.3, 0.54, 1.5 * texel * 0.2 + 1e-3);
        top.expect("наклон: начало хода выше поверхности", 4.8, 6, 0.03, 1.5 * texel * 0.1 + 1e-3);

        top.expect("шар: ось", 10, 8, 0.5, 1e-3);
        top.expect("шар: сбоку 0.3", 10, 8.3, 0.4, 2.0 * texel * 0.75 + 1e-3);
        top.expect("шар: за краем", 10, 8.52, 0.0, eps);

        top.expect("холостой сквозь материал", 10, 10, 0.398, eps);
        top.expect("насквозь: не глубже толщины", 18, 10, 1.5, eps);
        top.expect("над заготовкой: не режет", 11, 11, 0.0, eps);
        top.expect("нижняя сторона: сверху пусто", 17, 5, 0.0, eps);
        bottom.expect("нижняя сторона: своя карта", 17, 5, 0.6, eps);
        bottom.expect("верхние ходы: снизу пусто", 10, 2, 0.0, eps);

        // Конус с наклоном: над осью хода -- глубина кончика, прошедшего дальше, минус бок.
        {
            double best{};
            for(int i{}; i <= 2000; ++i) {
                const double t = i / 2000.0, y = 1 + 2 * t, d = 0.3 + 0.6 * t;
                best = std::max(best, d - std::max(0.0, std::abs(2.0 - y) - 0.05) / slope);
            }
            top.expect("конус с наклоном: ось", 1, 2, best, 2.0 * texel / slope + 1e-3);
        }
    }

    // Обрезанные шапки на стыках: карта та же, что с полными. Дуга хордами с
    // наклоном (винт), острый и тупой углы -- фрезой, гравёром и шаром.
    if(readable) {
        std::vector<StockSim::Sweep> path;
        auto add = [&](QVector3D from, QVector3D to, int cutter) { path.push_back(sweep(from, to, cutter)); };
        for(const int cutter: {Mill, Vbit, Ball}) {
            const float y = cutter == Mill ? 1.5f : cutter == Vbit ? 5.f : 8.5f;
            QVector3D prev{4.f, y, 0.3f};
            for(int i{1}; i <= 24; ++i) { // дуга радиуса 1.5 с подъёмом
                const double a = pi * i / 24;
                const QVector3D next{float(5.5 - 1.5 * std::cos(a)), float(y + 1.5 * std::sin(a)), 0.3f + 0.4f * float(i) / 24};
                add(prev, next, cutter);
                prev = next;
            }
            for(int i{1}; i <= 12; ++i) { // и без подъёма
                const double a = pi * i / 12;
                const QVector3D next{float(8.0 + std::cos(a)), float(y - std::sin(a) * 0.8), 0.7f};
                add(prev, next, cutter);
                prev = next;
            }
            add(prev, {10.f, y + 1.f, 0.7f}, cutter);        // тупой угол
            add({10.f, y + 1.f, 0.7f}, {12.f, y, 0.5f}, cutter);
            add({12.f, y, 0.5f}, {12.5f, y + 2.f, 0.5f}, cutter); // острый
            add({12.5f, y + 2.f, 0.5f}, {15.f, y + 2.2f, 0.2f}, cutter);
        }
        sim.clear();
        sim.cut(path);
        const std::vector<float> whole = sim.readDepth(StockSim::Top);
        float least{1.f};
        for(size_t i{1}; i < path.size(); ++i) {
            if(path[i - 1].to != path[i].from) continue;
            StockSim::Sweep &a = path[i - 1], &b = path[i];
            const float cap = StockSim::jointCap(QVector2D{a.to - a.from}, QVector2D{b.to - b.from});
            if(a.to.z() >= a.from.z()) a.capTo = cap;
            if(b.from.z() >= b.to.z()) b.capFrom = cap;
            least = std::min(least, cap);
        }
        sim.clear();
        sim.cut(path);
        const std::vector<float> trimmed = sim.readDepth(StockSim::Top);
        double worst{};
        size_t cutTexels{};
        size_t worstAt{};
        for(size_t i{}; i < whole.size(); ++i) {
            if(const double diff = std::abs(whole[i] - trimmed[i]); diff > worst) worst = diff, worstAt = i;
            cutTexels += whole[i] > 0.f;
        }
        if(worst > 1e-5) {
            const int w = sim.mapSize().width();
            std::printf("     в точке %.3f, %.3f: с полными шапками %.5f, с обрезанными %.5f\n",
                (worstAt % w + 0.5) * sim.texel(), (worstAt / w + 0.5) * sim.texel(), whole[worstAt], trimmed[worstAt]);
        }
        const bool ok = worst <= 2e-5 && cutTexels > 1000 && least < 0.2f;
        std::printf("%s шапки на стыках: наибольшее расхождение %.2e мм на %zu текселях, наименьшая шапка %.3f\n", ok ? "ok  " : "FAIL", worst, cutTexels, least);
        if(!ok) ++failures;
        sim.clear();
        sim.cut(sweeps);
    }

    // Периметр по самому краю заготовки снимает насквозь крайние тексели карты.
    // Издали, когда они мельче пикселя, стенка должна остаться сплошной.
    {
        sim.setStock(stock, 8192);
        const float y = -0.5f + 2.f * float(sim.texel()); // кромка фрезы -- за краем на пару текселей
        sim.cut(std::vector{sweep({-1, y, 0.8f}, {21, y, 0.8f}, Mill), sweep({-1, y, 0.8f}, {21, y, 0.8f}, Mill, StockSim::Bottom)});
        const QSize size{440, 60};
        QOpenGLFramebufferObjectFormat format;
        format.setAttachment(QOpenGLFramebufferObject::Depth);
        QOpenGLFramebufferObject fbo{size, format};
        QMatrix4x4 projection, view;
        projection.ortho(-11.f, 11.f, -1.5f, 1.5f, 1.f, 100.f); // 20 пикселей на мм
        const QVector3D side{0.f, -1.f, 0.f}, middle{10.f, 6.f, -0.75f};
        view.lookAt(middle + side * 30.f, middle, {0.f, 0.f, 1.f});
        sim.readDepth(StockSim::Top); // дорезать всё
        fbo.bind();
        QOpenGLFunctions* gl = context.functions();
        gl->glClearColor(0.f, 0.f, 0.f, 0.f);
        gl->glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        sim.render(projection * view, {side, 0.f}, size, fbo.handle(), {});
        // Дальняя стенка стоит точно за ближней: пропавшую выдаёт не дыра, а
        // глубина -- её и читаем.
        std::vector<float> depth(size_t(size.width()) * size.height());
        fbo.bind();
        if(!context.isOpenGLES()) gl->glReadPixels(0, 0, size.width(), size.height(), GL_DEPTH_COMPONENT, GL_FLOAT, depth.data());
        fbo.release();
        int near{}, total{};
        for(int row{17}; row < 43; ++row) // стенка -- 30 пикселей посередине
            for(int column{25}; column < 415; ++column) {
                ++total;
                // Камера в 24 мм от ближней стенки и в 36 от дальней.
                near += 1.0 + depth[size_t(row) * size.width() + column] * 99.0 < 25.0;
            }
        const bool ok = context.isOpenGLES() || near > total * 0.98;
        std::printf("%s стенка у края, срезанного по кромке: видно %d из %d пикселей\n", ok ? "ok  " : "FAIL", near, total);
        if(!ok) ++failures;
        sim.setStock(stock, 2000);
        sim.cut(sweeps);
    }

    if(!image.isEmpty()) {
        const QSize size{1400, 900};
        QOpenGLFramebufferObjectFormat fboFormat;
        fboFormat.setAttachment(QOpenGLFramebufferObject::Depth);
        QOpenGLFramebufferObject fbo{size, fboFormat};
        fbo.bind();
        QOpenGLFunctions* gl = context.functions();
        gl->glViewport(0, 0, size.width(), size.height());
        gl->glClearColor(0.12f, 0.12f, 0.14f, 1.f);
        gl->glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        // --at x,y,z и --from dx,dy,dz -- точка интереса и смещение камеры от неё.
        auto vec = [&args](const QString& key, QVector3D fallback) {
            const int at = args.indexOf(key);
            const QStringList parts = at < 0 ? QStringList{} : args.value(at + 1).split(u',');
            return parts.size() == 3 ? QVector3D{parts[0].toFloat(), parts[1].toFloat(), parts[2].toFloat()} : fallback;
        };
        const QVector3D center = vec(u"--at"_s, {10.f, 6.f, -0.5f});
        const bool below = args.contains(u"--below"_s);
        const QVector3D eye = center + vec(u"--from"_s, {-9.f, -14.f, below ? -11.f : 11.f});
        QMatrix4x4 projection, view;
        projection.perspective(45.f, float(size.width()) / size.height(), 0.1f, 200.f);
        view.lookAt(eye, center, {0.f, 0.f, 1.f});
        StockSim::Look look;
        look.byProgram = args.contains(u"--by-program"_s);
        sim.render(projection * view, QVector4D{eye, 1.f}, size, fbo.handle(), look);
        fbo.toImage().save(image);
        std::printf("снимок: %s\n", qPrintable(image));
    }

    sim.destroy();
    std::printf(failures ? "ОШИБОК: %d\n" : "всё сошлось\n", failures);
    return failures ? 1 : 0;
}
