#ifndef SCENE_H
#define SCENE_H

#include "Hittable.h"
#include "Light.h"
#include <memory>
#include <vector>
#include <limits>

// Holds all scene geometry plus a collection of (polymorphic) lights.
// Everything is stored by shared_ptr so geometry and lights can be added,
// removed, or swapped at runtime.
class Scene {
public:
    std::vector<std::shared_ptr<Hittable>> objects;
    std::vector<std::shared_ptr<Light>>    lights;

    double ambient = 0.12;   // global ambient term

    void add(const std::shared_ptr<Hittable>& obj) { objects.push_back(obj); }
    void addLight(const std::shared_ptr<Light>& l) { lights.push_back(l); }
    void clear() { objects.clear(); }
    void clearLights() { lights.clear(); }

    // Closest-hit query across every object in the scene. Candidates are
    // compared by distance only; the winner then fills the full record.
    bool hit(const Ray& r, double t_min, double t_max, HitRecord& rec) const {
        const Hittable* nearest = nullptr;
        double closest = t_max;
        double limit = t_max;   // the t_max the winner was accepted with
        for (const auto& obj : objects) {
            double t;
            if (obj->intersect(r, t_min, closest, t)) {
                nearest = obj.get();
                limit = closest;
                closest = t;
            }
        }
        return nearest && nearest->hit(r, t_min, limit, rec);
    }

    // Cheap occlusion test for shadow rays (stops at the first blocker).
    bool occluded(const Ray& r, double t_min, double t_max) const {
        double t;
        for (const auto& obj : objects) {
            if (obj->intersect(r, t_min, t_max, t)) return true;
        }
        return false;
    }
};

#endif // SCENE_H
