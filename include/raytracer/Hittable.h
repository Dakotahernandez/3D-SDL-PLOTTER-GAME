#ifndef HITTABLE_H
#define HITTABLE_H

#include "Vec3.h"
#include "Ray.h"
#include "Material.h"

// Records everything the shader needs about a ray/surface intersection.
struct HitRecord {
    Vec3     point;     // world-space hit position
    Vec3     normal;    // unit surface normal at the hit (faces the ray)
    double   t = 0.0;   // ray parameter at the hit
    double   u = 0.0;   // surface texture coordinate
    double   v = 0.0;   // surface texture coordinate
    // Surface material at the hit point. It points into the object that was hit,
    // so it is valid while that object is in the scene. Not a copy on purpose:
    // copying a Material bumps the atomic reference count of its texture, and
    // every render thread doing that to the same texture is slow.
    const Material* material = nullptr;
};

// Abstract base class for anything a ray can intersect.
class Hittable {
public:
    virtual ~Hittable() {}

    // Returns true and fills `rec` if the ray hits within (t_min, t_max).
    virtual bool hit(const Ray& r, double t_min, double t_max,
                     HitRecord& rec) const = 0;

    // Distance-only query: same answer as hit(), but fills just `t`. The scene
    // uses it to find the closest object and to test shadow rays, so a full
    // HitRecord (normal, texture coordinates) is built once per ray instead of
    // once per candidate. Overriding it is
    // optional; an override must accept exactly the rays hit() accepts.
    virtual bool intersect(const Ray& r, double t_min, double t_max,
                           double& t) const {
        HitRecord rec;
        if (!hit(r, t_min, t_max, rec)) return false;
        t = rec.t;
        return true;
    }
};

#endif // HITTABLE_H
