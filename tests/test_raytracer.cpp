// Intersections of the basic shapes, the scene query, and the image writer.

#include <raytracer/Box.h>
#include <raytracer/ImageWriter.h>
#include <raytracer/Plane.h>
#include <raytracer/Scene.h>
#include <raytracer/Sphere.h>
#include <raytracer/Texture.h>

#include <cstdio>
#include <memory>
#include <vector>

#include "check.h"

static const Material kMat = Materials::matte(Color(1, 1, 1));

static void sphere() {
    const Sphere s(Vec3(0, 0, -5), 1.0, kMat);
    HitRecord rec;
    CHECK(s.hit(Ray(Vec3(0, 0, 0), Vec3(0, 0, -1)), 0.001, 100, rec));
    CHECK_NEAR(rec.t, 4.0, 1e-12);
    CHECK_NEAR(rec.normal.z, 1.0, 1e-12);
    CHECK(rec.material == &s.material);

    // From inside: the far wall, with the normal turned to face the ray.
    CHECK(s.hit(Ray(Vec3(0, 0, -5), Vec3(0, 0, -1)), 0.001, 100, rec));
    CHECK_NEAR(rec.t, 1.0, 1e-12);
    CHECK_NEAR(rec.normal.z, 1.0, 1e-12);

    CHECK(!s.hit(Ray(Vec3(0, 2, 0), Vec3(0, 0, -1)), 0.001, 100, rec));   // misses
    CHECK(!s.hit(Ray(Vec3(0, 0, 0), Vec3(0, 0, 1)), 0.001, 100, rec));    // behind
    CHECK(!s.hit(Ray(Vec3(0, 0, 0), Vec3(0, 0, -1)), 0.001, 3.9, rec));   // too far
}

static void box() {
    const Box b(Vec3(1, 1, -4), Vec3(-1, -1, -6), kMat);   // corners in any order
    HitRecord rec;
    CHECK(b.hit(Ray(Vec3(0, 0, 0), Vec3(0, 0, -1)), 0.001, 100, rec));
    CHECK_NEAR(rec.t, 4.0, 1e-12);
    CHECK_NEAR(rec.normal.z, 1.0, 1e-12);
    CHECK(b.hit(Ray(Vec3(-5, 0, -5), Vec3(1, 0, 0)), 0.001, 100, rec));
    CHECK_NEAR(rec.t, 4.0, 1e-12);
    CHECK_NEAR(rec.normal.x, -1.0, 1e-12);
    CHECK(!b.hit(Ray(Vec3(0, 3, 0), Vec3(0, 0, -1)), 0.001, 100, rec));
    CHECK(!b.hit(Ray(Vec3(0, 0, 0), Vec3(0, 0, 1)), 0.001, 100, rec));
    CHECK(!b.hit(Ray(Vec3(0, 0, 0), Vec3(0, 0, -1)), 0.001, 3.9, rec));
}

static void plane() {
    const Material dark = Materials::matte(Color(0, 0, 0));
    const Plane p(Vec3(0, 0, 0), Vec3(0, 2, 0), kMat, dark, 1.0);
    HitRecord rec;
    CHECK(p.hit(Ray(Vec3(0.5, 3, 0.5), Vec3(0, -1, 0)), 0.001, 100, rec));
    CHECK_NEAR(rec.t, 3.0, 1e-12);
    CHECK_NEAR(rec.normal.y, 1.0, 1e-12);
    CHECK(rec.material == &p.material2);
    CHECK(p.hit(Ray(Vec3(1.5, -3, 0.5), Vec3(0, 1, 0)), 0.001, 100, rec));
    CHECK_NEAR(rec.normal.y, -1.0, 1e-12);
    CHECK(rec.material == &p.material);
    CHECK(!p.hit(Ray(Vec3(0, 3, 0), Vec3(1, 0, 0)), 0.001, 100, rec));   // parallel
}

// intersect() has to agree with hit() for every shape and any ray.
static void intersectAgreesWithHit() {
    std::vector<std::shared_ptr<Hittable>> shapes = {
        std::make_shared<Sphere>(Vec3(0.2, -0.1, -3), 1.3, kMat),
        std::make_shared<Box>(Vec3(-1, -1, -4), Vec3(1.5, 0.5, -2), kMat),
        std::make_shared<Plane>(Vec3(0, -1, 0), Vec3(0, 1, 0), kMat)};
    unsigned seed = 7;
    auto rnd = [&seed]() {
        seed = seed * 1103515245u + 12345u;
        return double((seed >> 8) & 0xFFFF) / 65535.0 * 2.0 - 1.0;
    };
    int hits = 0;
    for (int i = 0; i < 20000; ++i) {
        const Ray r(Vec3(rnd() * 5, rnd() * 5, rnd() * 5), Vec3(rnd(), rnd(), rnd()));
        const double tMax = 1.0 + 6.0 * (rnd() + 1.0);
        for (const auto& s : shapes) {
            HitRecord rec;
            double t = -1.0;
            const bool a = s->hit(r, 0.001, tMax, rec);
            const bool b = s->intersect(r, 0.001, tMax, t);
            CHECK(a == b);
            if (a && b) { CHECK(rec.t == t); ++hits; }
        }
    }
    CHECK(hits > 1000);
}

static void scene() {
    Scene sc;
    auto nearer = std::make_shared<Sphere>(Vec3(0, 0, -5), 1.0, kMat);
    sc.add(std::make_shared<Sphere>(Vec3(0, 0, -10), 1.0, kMat));
    sc.add(nearer);
    sc.add(std::make_shared<Box>(Vec3(-1, -1, -21), Vec3(1, 1, -20), kMat));
    HitRecord rec;
    const Ray r(Vec3(0, 0, 0), Vec3(0, 0, -1));
    CHECK(sc.hit(r, 0.001, 100, rec));
    CHECK_NEAR(rec.t, 4.0, 1e-12);
    CHECK(rec.material == &nearer->material);
    CHECK(!sc.hit(Ray(Vec3(0, 9, 0), Vec3(0, 0, -1)), 0.001, 100, rec));
    CHECK(sc.occluded(r, 0.001, 100));
    CHECK(!sc.occluded(r, 0.001, 3.0));
}

// Write a small image and read it back with the library's own decoders.
static void images() {
    const int w = 300, h = 90;   // more than one 64 KB deflate block
    std::vector<uint32_t> px;
    for (int i = 0; i < w * h; ++i)
        px.push_back(0xFF000000u | (uint32_t(i * 2654435761u) >> 8));
    for (const std::string& file : {std::string("test_out.png"), std::string("test_out.ppm")}) {
        CHECK(rt_imageio::writeImage(file, px.data(), w, h));
        int rw = 0, rh = 0;
        std::vector<uint8_t> rgb;
        CHECK(rt_imageio::loadImageRGB(file, rw, rh, rgb));
        CHECK(rw == w && rh == h);
        bool same = rgb.size() == px.size() * 3;
        for (size_t i = 0; same && i < px.size(); ++i)
            same = rgb[i * 3] == uint8_t(px[i] >> 16) &&
                   rgb[i * 3 + 1] == uint8_t(px[i] >> 8) &&
                   rgb[i * 3 + 2] == uint8_t(px[i]);
        CHECK(same);
        std::remove(file.c_str());
    }
    CHECK(!rt_imageio::writeImage("no/such/folder/x.png", px.data(), w, h));
}

int main() {
    sphere();
    box();
    plane();
    intersectAgreesWithHit();
    scene();
    images();
    return report("raytracer");
}
