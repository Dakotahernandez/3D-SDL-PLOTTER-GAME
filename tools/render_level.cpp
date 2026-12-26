// ---------------------------------------------------------------------------
// render_level: render a .map to an image file without SDL or a window
// ---------------------------------------------------------------------------
// Uses the same AssetLibrary / Map / World code as the game, so what it draws
// is what the game draws (minus the HUD). See usage() for the options.
// ---------------------------------------------------------------------------

#include <raytracer/Camera.h>
#include <raytracer/ImageWriter.h>
#include <raytracer/RayTracer.h>
#include <raytracer/Shader.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "Assets.h"
#include "Map.h"
#include "Player.h"
#include "World.h"

#ifndef PROJECT_ROOT
#define PROJECT_ROOT "."
#endif

namespace {

constexpr double kDeg = 3.14159265358979323846 / 180.0;

struct Pose { double x, y, z, yaw, pitch; };   // yaw / pitch in degrees

void usage() {
    std::cerr <<
        "usage: render_level <level.map> <out.png|out.ppm> [options]\n"
        "  --size W H              image size (default 512 288, as in the game)\n"
        "  --samples N             anti-aliasing samples per axis (default 1)\n"
        "  --depth N               reflection depth (default 3, as in the game)\n"
        "  --pose X Y Z YAW PITCH  camera pose, degrees (default: player spawn)\n"
        "  --path FILE             camera path, one 'X Y Z YAW PITCH' per line;\n"
        "                          writes out_0000.png, out_0001.png, ...\n"
        "  --frames N              frames to spread over the path (default 24)\n"
        "  --bench N               render N times and print the time per frame\n"
        "  --assets DIR            assets folder (default: the repo's assets/)\n";
}

bool loadPath(const std::string& file, std::vector<Pose>& out) {
    std::ifstream in(file);
    if (!in) return false;
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ss(line.substr(0, line.find('#')));
        Pose p;
        if (ss >> p.x >> p.y >> p.z >> p.yaw >> p.pitch) out.push_back(p);
    }
    return !out.empty();
}

// Linear interpolation along the key poses, u in [0, 1].
Pose along(const std::vector<Pose>& keys, double u) {
    if (keys.size() == 1) return keys[0];
    const double f = u * double(keys.size() - 1);
    const size_t i = std::min(size_t(f), keys.size() - 2);
    const double t = f - double(i);
    auto mix = [t](double a, double b) { return a + (b - a) * t; };
    const Pose& a = keys[i];
    const Pose& b = keys[i + 1];
    return {mix(a.x, b.x), mix(a.y, b.y), mix(a.z, b.z),
            mix(a.yaw, b.yaw), mix(a.pitch, b.pitch)};
}

std::string numbered(const std::string& path, int n) {
    char tag[16];
    std::snprintf(tag, sizeof(tag), "_%04d", n);
    const size_t dot = path.find_last_of('.');
    const size_t slash = path.find_last_of('/');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash))
        return path + tag;
    return path.substr(0, dot) + tag + path.substr(dot);
}

} // namespace

int main(int argc, char* argv[]) {
    std::vector<std::string> files;
    std::string assetsDir = std::string(PROJECT_ROOT) + "/assets";
    std::vector<Pose> keys;
    int width = 512, height = 288, samples = 1, depth = 3;
    int frames = 1, bench = 0;
    bool havePath = false, haveFrames = false;

    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        // Options take a fixed number of values; `need` guards a short line.
        auto need = [&](int n) {
            if (i + n < argc) return true;
            std::cerr << "render_level: " << a << " needs " << n << " value(s)\n";
            return false;
        };
        if (a == "--help" || a == "-h") { usage(); return 0; }
        else if (a == "--size")    { if (!need(2)) return 2; width = std::atoi(argv[i + 1]); height = std::atoi(argv[i + 2]); i += 2; }
        else if (a == "--samples") { if (!need(1)) return 2; samples = std::atoi(argv[++i]); }
        else if (a == "--depth")   { if (!need(1)) return 2; depth = std::atoi(argv[++i]); }
        else if (a == "--bench")   { if (!need(1)) return 2; bench = std::atoi(argv[++i]); }
        else if (a == "--frames")  { if (!need(1)) return 2; frames = std::atoi(argv[++i]); haveFrames = true; }
        else if (a == "--assets")  { if (!need(1)) return 2; assetsDir = argv[++i]; }
        else if (a == "--pose") {
            if (!need(5)) return 2;
            keys = {{std::atof(argv[i + 1]), std::atof(argv[i + 2]),
                     std::atof(argv[i + 3]), std::atof(argv[i + 4]),
                     std::atof(argv[i + 5])}};
            i += 5;
        } else if (a == "--path") {
            if (!need(1)) return 2;
            keys.clear();
            if (!loadPath(argv[++i], keys)) {
                std::cerr << "render_level: no camera poses in " << argv[i] << "\n";
                return 1;
            }
            havePath = true;
        } else if (a.rfind("--", 0) == 0) {
            std::cerr << "render_level: unknown option " << a << "\n";
            usage();
            return 2;
        } else files.push_back(a);
    }
    if (files.size() != 2) { usage(); return 2; }
    if (havePath && !haveFrames) frames = 24;
    if (!havePath) frames = 1;
    if (width < 2 || height < 2 || width > 16384 || height > 16384 ||
        samples < 1 || depth < 1 || frames < 1) {
        std::cerr << "render_level: bad size, samples, depth or frames\n";
        return 2;
    }

    AssetLibrary assets;
    assets.baseDir = assetsDir;
    if (!assets.loadMaterials(assetsDir + "/materials.def") ||
        !assets.loadPrefabs(assetsDir + "/prefabs.def")) return 1;

    Map map;
    if (!map.load(files[0])) return 1;

    Renderer tracer(width, height);
    tracer.shader   = std::make_shared<PhongShader>();
    tracer.maxDepth = depth;
    tracer.samples  = samples;
    instantiate(map, assets, tracer);

    if (keys.empty())
        keys.push_back({map.spawn.x, map.spawn.y, map.spawn.z,
                        map.spawnYaw / kDeg, 0.0});

    auto cam = std::make_shared<PerspectiveCamera>(
        Vec3(0, 1.2, 0), Vec3(0, 1.2, -1), Vec3(0, 1, 0), 75.0);
    tracer.camera = cam;

    std::vector<uint32_t> pixels(size_t(width) * size_t(height));
    for (int f = 0; f < frames; ++f) {
        const Pose p = along(keys, frames > 1 ? double(f) / (frames - 1) : 0.0);
        Player(Vec3(p.x, p.y, p.z), p.yaw * kDeg, p.pitch * kDeg).applyToCamera(*cam);

        if (bench > 0 && f == 0) {
            std::vector<double> ms;
            for (int n = 0; n < bench; ++n) {
                const auto t0 = std::chrono::steady_clock::now();
                tracer.render(pixels.data());
                const auto t1 = std::chrono::steady_clock::now();
                ms.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
            }
            std::sort(ms.begin(), ms.end());
            std::printf("%s %dx%d: median %.2f ms, best %.2f ms over %d frames\n",
                        files[0].c_str(), width, height, ms[ms.size() / 2], ms[0], bench);
        }

        tracer.render(pixels.data());
        const std::string out = havePath ? numbered(files[1], f) : files[1];
        if (!rt_imageio::writeImage(out, pixels.data(), width, height)) {
            std::cerr << "render_level: cannot write " << out << "\n";
            return 1;
        }
    }
    return 0;
}
