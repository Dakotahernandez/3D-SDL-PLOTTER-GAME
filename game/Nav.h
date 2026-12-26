#ifndef GAME_NAV_H
#define GAME_NAV_H

// ---------------------------------------------------------------------------
// Nav: how an enemy finds its way around walls (SDL-free)
// ---------------------------------------------------------------------------
// The level is cut into square cells. A cell is open if a circle of the
// mover's radius fits at its center. setGoal() floods outward from the player
// and stores every cell's walking distance, so any number of enemies of the
// same size can share one grid and just walk downhill.
// ---------------------------------------------------------------------------

#include <raytracer/Vec3.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "Player.h"   // WallAABB, circleHitsWalls

// Can a circle slide straight from a to b without touching a wall?
inline bool pathClear(const Vec3& a, const Vec3& b, double radius,
                      const std::vector<WallAABB>& walls) {
    const double dx = b.x - a.x, dz = b.z - a.z;
    const double len = std::sqrt(dx * dx + dz * dz);
    const int steps = std::max(1, int(std::ceil(len / 0.1)));
    for (int i = 0; i <= steps; ++i) {
        const double t = double(i) / steps;
        if (circleHitsWalls(a.x + dx * t, a.z + dz * t, radius, walls)) return false;
    }
    return true;
}

class NavGrid {
public:
    NavGrid(const std::vector<WallAABB>& walls, double radius)
        : walls_(walls), radius_(radius) {
        if (walls_.empty()) return;   // nothing to walk around
        double maxX = walls_[0].maxX, maxZ = walls_[0].maxZ;
        minX_ = walls_[0].minX;
        minZ_ = walls_[0].minZ;
        for (const auto& w : walls_) {
            minX_ = std::fmin(minX_, w.minX);  maxX = std::fmax(maxX, w.maxX);
            minZ_ = std::fmin(minZ_, w.minZ);  maxZ = std::fmax(maxZ, w.maxZ);
        }
        // One mover's width of room around the outside of the walls.
        minX_ -= 2.0 * radius + 1.0;  maxX += 2.0 * radius + 1.0;
        minZ_ -= 2.0 * radius + 1.0;  maxZ += 2.0 * radius + 1.0;

        const double longest = std::fmax(maxX - minX_, maxZ - minZ_);
        cell_ = std::fmax(0.4, longest / 256.0);   // keep huge maps affordable
        nx_ = int(std::ceil((maxX - minX_) / cell_));
        nz_ = int(std::ceil((maxZ - minZ_) / cell_));
        // Ask for slightly more than the radius, so that walking between two
        // neighboring open cells can never clip a corner halfway.
        const double half = cell_ * 0.5;
        const double fit = std::sqrt(radius * radius + half * half) + 1e-6;
        open_.resize(size_t(nx_) * size_t(nz_));
        for (int iz = 0; iz < nz_; ++iz)
            for (int ix = 0; ix < nx_; ++ix) {
                const Vec3 c = center(ix, iz);
                open_[index(ix, iz)] = !circleHitsWalls(c.x, c.z, fit, walls_);
            }
        dist_.assign(open_.size(), kUnreached);
    }

    double radius() const { return radius_; }

    // Flood the grid from `goal`. Cheap to call every frame: it only does work
    // when the goal has moved to another cell.
    void setGoal(const Vec3& goal) {
        if (open_.empty()) return;
        int gx = 0, gz = 0;
        if (!nearestCell(goal, gx, gz, false)) { goalCell_ = -1; clear(); return; }
        const int g = int(index(gx, gz));
        if (g == goalCell_) return;
        goalCell_ = g;
        clear();
        queue_.clear();
        queue_.push_back(g);
        dist_[size_t(g)] = 0;
        static const int kStep[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (size_t head = 0; head < queue_.size(); ++head) {
            const int c = queue_[head];
            const int cx = c % nx_, cz = c / nx_;
            for (const auto& s : kStep) {
                const int x = cx + s[0], z = cz + s[1];
                if (x < 0 || z < 0 || x >= nx_ || z >= nz_) continue;
                const size_t n = index(x, z);
                if (!open_[n] || dist_[n] != kUnreached) continue;
                dist_[n] = dist_[size_t(c)] + 1;
                queue_.push_back(int(n));
            }
        }
    }

    // Is there a walkable route from `from` to the current goal?
    bool reachable(const Vec3& from) const {
        int x = 0, z = 0;
        return !open_.empty() && nearestCell(from, x, z, true);
    }

    // The next point to walk to from `from`: the farthest cell along the route
    // that can be reached in a straight line. Returns false with no route.
    bool nextPoint(const Vec3& from, Vec3& out) const {
        int x = 0, z = 0;
        if (open_.empty() || !nearestCell(from, x, z, true)) return false;
        out = center(x, z);
        for (int hop = 0; hop < 12 && dist_[index(x, z)] > 0; ++hop) {
            const int here = dist_[index(x, z)];
            if (x + 1 < nx_ && dist_[index(x + 1, z)] == here - 1) ++x;
            else if (x > 0 && dist_[index(x - 1, z)] == here - 1) --x;
            else if (z + 1 < nz_ && dist_[index(x, z + 1)] == here - 1) ++z;
            else if (z > 0) --z;
            const Vec3 c = center(x, z);
            if (!pathClear(from, c, radius_, walls_)) break;
            out = c;
        }
        out.y = from.y;
        return true;
    }

private:
    static constexpr int kUnreached = 1 << 30;

    size_t index(int x, int z) const { return size_t(z) * size_t(nx_) + size_t(x); }
    Vec3 center(int x, int z) const {
        return Vec3(minX_ + (x + 0.5) * cell_, 0.0, minZ_ + (z + 0.5) * cell_);
    }
    void clear() { std::fill(dist_.begin(), dist_.end(), kUnreached); }

    // Closest open cell to p within a few cells. With `routed` the cell must
    // also be connected to the goal.
    bool nearestCell(const Vec3& p, int& outX, int& outZ, bool routed) const {
        const int px = int(std::floor((p.x - minX_) / cell_));
        const int pz = int(std::floor((p.z - minZ_) / cell_));
        const int reach = 2 + int(std::ceil(radius_ / cell_));
        double best = 1e30;
        for (int z = std::max(0, pz - reach); z <= std::min(nz_ - 1, pz + reach); ++z)
            for (int x = std::max(0, px - reach); x <= std::min(nx_ - 1, px + reach); ++x) {
                if (!open_[index(x, z)]) continue;
                if (routed && dist_[index(x, z)] == kUnreached) continue;
                const Vec3 c = center(x, z);
                const double d = (c.x - p.x) * (c.x - p.x) + (c.z - p.z) * (c.z - p.z);
                // Compare last: the straight-line test is the slow part.
                if (d < best && pathClear(p, c, 0.05, walls_)) {
                    best = d; outX = x; outZ = z;
                }
            }
        return best < 1e30;
    }

    std::vector<WallAABB> walls_;
    double radius_;
    double minX_ = 0.0, minZ_ = 0.0, cell_ = 0.4;
    int nx_ = 0, nz_ = 0;
    int goalCell_ = -1;
    std::vector<char> open_;
    std::vector<int>  dist_;
    std::vector<int>  queue_;
};

#endif // GAME_NAV_H
