// The renderer must draw exactly the image the original, simple renderer drew.
//
// `reference` below is that original algorithm: one thread, every object asked
// for a full HitRecord, in order. Any speed-up in Scene or RayTracer has to
// produce the same pixels, for every map, from several viewpoints.

#include <raytracer/Camera.h>
#include <raytracer/RayTracer.h>
#include <raytracer/Shader.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

#include "Assets.h"
#include "LevelBrowser.h"
#include "Map.h"
#include "Player.h"
#include "World.h"
#include "check.h"

namespace reference {

const double kInf = std::numeric_limits<double>::infinity();

bool hit(const Scene& sc, const Ray& r, double t_min, double t_max, HitRecord& rec) {
    HitRecord temp;
    bool any = false;
    double closest = t_max;
    for (const auto& obj : sc.objects) {
        if (obj->hit(r, t_min, closest, temp)) {
            any = true;
            closest = temp.t;
            rec = temp;
        }
    }
    return any;
}

bool occluded(const Scene& sc, const Ray& r, double t_min, double t_max) {
    HitRecord temp;
    for (const auto& obj : sc.objects)
        if (obj->hit(r, t_min, t_max, temp)) return true;
    return false;
}

Color trace(const Scene& sc, const Ray& r, int depth) {
    if (depth <= 0) return Color(0, 0, 0);
    HitRecord rec;
    if (!hit(sc, r, 0.001, kInf, rec)) {
        const double t = 0.5 * (unit_vector(r.dir).y + 1.0);
        return (1.0 - t) * Color(1.0, 1.0, 1.0) + t * Color(0.5, 0.7, 1.0);
    }
    const Material& m = *rec.material;
    Color base = m.baseColor(rec.u, rec.v, rec.point);
    Color result = sc.ambient * base;
    Vec3 viewDir = unit_vector(-r.dir);
    for (const auto& light : sc.lights) {
        LightSample ls = light->sample(rec.point);
        Ray shadowRay(rec.point + rec.normal * 1e-4, ls.direction);
        double maxT = std::isinf(ls.distance) ? kInf : ls.distance - 1e-3;
        if (occluded(sc, shadowRay, 0.001, maxT)) continue;
        double diff = std::max(0.0, dot(rec.normal, ls.direction));
        Color diffuse = m.diffuse * diff * (base * ls.radiance);
        Vec3 half = unit_vector(ls.direction + viewDir);
        double spec = std::pow(std::max(0.0, dot(rec.normal, half)), m.shininess);
        Color specular = m.specular * spec * ls.radiance;
        result = result + diffuse + specular;
    }
    if (m.reflectivity > 0.0 && depth > 1) {
        Vec3 reflDir = reflect(unit_vector(r.dir), rec.normal);
        Ray reflRay(rec.point + rec.normal * 1e-4, reflDir);
        Color reflected = trace(sc, reflRay, depth - 1);
        result = (1.0 - m.reflectivity) * result + m.reflectivity * reflected;
    }
    return result;
}

uint32_t toARGB(const Color& c) {
    auto channel = [](double x) -> int {
        x = std::sqrt(std::max(0.0, std::min(1.0, x)));
        return static_cast<int>(std::min(255.0, x * 255.0 + 0.5));
    };
    return (255u << 24) | (uint32_t(channel(c.x)) << 16) |
           (uint32_t(channel(c.y)) << 8) | uint32_t(channel(c.z));
}

std::vector<uint32_t> render(const Scene& sc, const Camera& cam, int w, int h,
                             int depth, int s) {
    std::vector<uint32_t> out(size_t(w) * size_t(h));
    const double invS = 1.0 / double(s);
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            Color color(0, 0, 0);
            for (int sy = 0; sy < s; ++sy)
                for (int sx = 0; sx < s; ++sx) {
                    double offX = (s > 1) ? (sx + 0.5) * invS : 0.5;
                    double offY = (s > 1) ? (sy + 0.5) * invS : 0.5;
                    Ray r = cam.generateRay((i + offX) / double(w - 1),
                                            (j + offY) / double(h - 1));
                    color = color + trace(sc, r, depth);
                }
            out[size_t(h - 1 - j) * size_t(w) + size_t(i)] = toARGB(color * (invS * invS));
        }
    return out;
}

} // namespace reference

int main() {
    const std::string root = PROJECT_ROOT;
    AssetLibrary assets;
    assets.baseDir = root + "/assets";
    CHECK(assets.loadMaterials(assets.baseDir + "/materials.def"));
    CHECK(assets.loadPrefabs(assets.baseDir + "/prefabs.def"));

    const int w = 128, h = 72;
    int frames = 0;
    for (const auto& level : scanLevels(root + "/maps")) {
        Map map;
        CHECK(map.load(level.path));
        Renderer tracer(w, h);
        tracer.maxDepth = 3;
        instantiate(map, assets, tracer);
        auto cam = std::make_shared<PerspectiveCamera>(
            Vec3(0, 1.2, 0), Vec3(0, 1.2, -1), Vec3(0, 1, 0), 75.0);
        tracer.camera = cam;

        // The spawn, plus four odd corners of the room looking around.
        const Player views[] = {
            Player(map.spawn, map.spawnYaw, 0.0),
            Player(Vec3(4.1, 1.7, 4.3), -0.8, -0.3), Player(Vec3(-4.6, 0.4, -4.9), 2.3, 0.2),
            Player(Vec3(-3.3, 2.6, 5.2), 0.6, -0.9), Player(Vec3(1.1, 1.2, -4.4), 3.0, 0.05)};
        for (const Player& v : views) {
            v.applyToCamera(*cam);
            tracer.samples = frames % 4 == 3 ? 2 : 1;
            std::vector<uint32_t> px(size_t(w) * size_t(h));
            tracer.render(px.data());
            const auto want = reference::render(tracer.scene, *cam, w, h,
                                                tracer.maxDepth, tracer.samples);
            size_t different = 0;
            for (size_t i = 0; i < px.size(); ++i) different += px[i] != want[i];
            if (different)
                std::cerr << level.name << ": " << different << " pixels differ\n";
            CHECK(different == 0);
            ++frames;
        }
    }
    CHECK(frames >= 20);

    // An image shorter than one job of rows, and a renderer with nothing in it.
    Renderer tiny(5, 2);
    std::vector<uint32_t> px(10, 0);
    tiny.render(px.data());
    for (uint32_t p : px) CHECK((p >> 24) == 255u);

    std::cout << frames << " frames compared\n";
    return report("renderer");
}
