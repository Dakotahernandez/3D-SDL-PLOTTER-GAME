#ifndef GAME_GAME_H
#define GAME_GAME_H

// ---------------------------------------------------------------------------
// Game: the rules of one level, from spawn to win or death (SDL-free)
// ---------------------------------------------------------------------------
// Owns the player's health and weapons, the enemies' behavior, shooting,
// pickups, scoring, and the win / lose conditions. The host (fps_game, the
// editor's play mode, or a test) feeds it a GameInput per frame, renders the
// scene it keeps up to date, and draws a HUD from its public state.
//
// Nothing here reads a clock or a global random number, so the same inputs
// always play out the same way. That is what makes it testable.
// ---------------------------------------------------------------------------

#include <raytracer/RayTracer.h>
#include <raytracer/Sphere.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "Assets.h"
#include "Map.h"
#include "Nav.h"
#include "Player.h"
#include "World.h"

// What the player is asking for this frame. Looking around is applied straight
// to Game::player by the host.
struct GameInput {
    double forward     = 0.0;    // -1 .. 1
    double strafe      = 0.0;    // -1 .. 1, positive is right
    bool   firePressed = false;  // the trigger went down since the last update
    bool   fireHeld    = false;  // the trigger is down right now
    int    slot        = -1;     // switch to this weapon slot
    int    cycle       = 0;      // step through the weapon slots
};

struct CarriedWeapon {
    std::string type;
    WeaponDef   def;
    int         ammo = 0;        // ignored when def.ammo is 0 (unlimited)

    bool unlimited() const { return def.ammo <= 0; }
    bool canFire()   const { return unlimited() || ammo > 0; }
};

struct LevelResult {
    double time        = 0.0;    // seconds
    int    kills       = 0;
    int    killPoints  = 0;
    int    timeBonus   = 0;
    int    healthBonus = 0;
    int    score       = 0;      // sum of the three above
    int    accuracy    = 0;      // percent of shots that hit an enemy
};

class Game {
public:
    enum class Phase { Playing, Won, Dead };

    static constexpr double kEyeHeight  = 1.2;
    static constexpr double kMaxHealth  = 100.0;
    static constexpr double kRegenDelay = 5.0;   // seconds without damage
    static constexpr double kRegenRate  = 8.0;   // health per second after that
    static constexpr double kReach      = 0.25;  // gap a contact attack covers

    Game(const AssetLibrary& assets, Renderer& tracer)
        : assets_(&assets), tracer_(&tracer) {}

    // ----- State the host may read (and, for `player`, aim) -----------------
    Player player;
    World  world;
    Phase  phase     = Phase::Playing;
    double health    = kMaxHealth;
    double time      = 0.0;
    int    remaining = 0;
    int    kills     = 0;
    int    killPoints = 0;
    int    shotsFired = 0;
    int    shotsHit   = 0;

    std::vector<CarriedWeapon> weapons;
    int weapon = 0;

    double hurtFlash = 0.0;      // seconds left to show "you were hit"
    double hitMarker = 0.0;      // seconds left to show "your shot landed"
    double noticeTime = 0.0;     // seconds left to show `notice`
    std::string notice;

    // ----- Level flow --------------------------------------------------------

    void start(const Map& map) {
        world  = instantiate(map, *assets_, *tracer_);
        phase  = Phase::Playing;
        health = kMaxHealth;
        time   = 0.0;
        remaining = world.enemyCount;
        kills = killPoints = shotsFired = shotsHit = 0;
        hurtFlash = hitMarker = noticeTime = 0.0;
        notice.clear();
        sinceHurt_ = kRegenDelay;
        fireWait_ = triggerMemory_ = 0.0;
        rng_ = 0x9E3779B9u;

        player = Player(map.spawn, map.spawnYaw, 0.0);
        player.position.y = kEyeHeight;
        player.position = nearestFreeSpot(player.position, player.radius, world.walls);

        // One navigation grid per enemy size.
        grids_.clear();
        for (auto& e : world.enemies) {
            Vec3& c = e.sphere->center;
            c = nearestFreeSpot(c, e.sphere->radius, world.walls);
            e.patrol[0] = c;
            if (e.def.speed > 0.0 && !gridFor(e.sphere->radius))
                grids_.push_back(NavGrid(world.walls, e.sphere->radius));
        }

        // Starting weapons. An older prefabs.def without a `start 1` weapon
        // still gets a basic gun, so every level stays playable.
        weapons.clear();
        weapon = 0;
        for (const auto& kv : assets_->weapons)
            if (kv.second.start) give(kv.first, kv.second);
        if (weapons.empty()) {
            WeaponDef basic;
            basic.label = "Sidearm";
            give("sidearm", basic);
        }
        weapon = 0;
    }

    // Advance the level by dt seconds. Does nothing once it is won or lost.
    void update(double dt, const GameInput& in) {
        if (phase != Phase::Playing || dt <= 0.0) return;
        time += dt;
        hurtFlash  = std::max(0.0, hurtFlash - dt);
        hitMarker  = std::max(0.0, hitMarker - dt);
        noticeTime = std::max(0.0, noticeTime - dt);

        movePlayer(dt, in);
        collectPickups();
        updateWeapon(dt, in);
        updateEnemies(dt);

        sinceHurt_ += dt;
        if (phase == Phase::Playing && sinceHurt_ > kRegenDelay)
            health = std::min(kMaxHealth, health + kRegenRate * dt);

        // A level without enemies is a sandbox and never ends.
        if (phase == Phase::Playing && world.enemyCount > 0 && remaining == 0)
            phase = Phase::Won;
    }

    LevelResult result() const {
        LevelResult r;
        r.time = time;
        r.kills = kills;
        r.killPoints = killPoints;
        if (phase == Phase::Won) {
            r.timeBonus   = std::max(0, 1000 - int(time * 10.0));
            r.healthBonus = int(health) * 5;
        }
        r.score = r.killPoints + r.timeBonus + r.healthBonus;
        r.accuracy = shotsFired > 0 ? int(100.0 * shotsHit / shotsFired + 0.5) : 0;
        return r;
    }

    // ----- Queries -----------------------------------------------------------

    const CarriedWeapon& current() const { return weapons[size_t(weapon)]; }

    // True if nothing solid is between two points.
    bool lineOfSight(const Vec3& from, const Vec3& to) const {
        const Ray ray(from, to - from);   // t = 1 is exactly `to`
        double t;
        for (const auto& s : world.solids)
            if (s->intersect(ray, 1e-4, 1.0 - 1e-4, t)) return false;
        return true;
    }

    // The enemy a ray from the player's eye would hit first, or null if a wall
    // is in the way.
    LiveEnemy* enemyUnder(const Ray& ray) {
        double nearest = std::numeric_limits<double>::infinity();
        double t;
        for (const auto& s : world.solids)
            if (s->intersect(ray, 0.001, nearest, t)) nearest = t;
        LiveEnemy* best = nullptr;
        for (auto& e : world.enemies)
            if (e.alive && e.sphere->intersect(ray, 0.001, nearest, t)) {
                nearest = t;
                best = &e;
            }
        return best;
    }

    // 0 .. 1: how close the nearest-to-firing ranged enemy is to shooting.
    double incomingShot() const {
        double most = 0.0;
        for (const auto& e : world.enemies)
            if (e.alive && e.def.range > 0.0)
                most = std::max(most, e.attack / std::max(0.05, e.def.cooldown));
        return std::min(1.0, most);
    }

    // ----- Rules other code (and tests) can trigger --------------------------

    void damagePlayer(double amount) {
        if (phase != Phase::Playing || amount <= 0.0) return;
        health = std::max(0.0, health - amount);
        hurtFlash = 0.35;
        sinceHurt_ = 0.0;
        if (health <= 0.0) phase = Phase::Dead;
    }

    void damageEnemy(LiveEnemy& e, int amount) {
        if (!e.alive || amount <= 0) return;
        e.awake = true;
        e.flash = 0.12;
        e.hp -= amount;
        if (e.hp > 0) return;
        e.alive = false;
        removeFromScene(e.sphere);
        ++kills;
        --remaining;
        killPoints += e.def.score;
    }

    // Hand the player a weapon, or its ammo if they already carry one.
    // Returns false if it would change nothing.
    bool give(const std::string& type, const WeaponDef& def) {
        for (size_t i = 0; i < weapons.size(); ++i) {
            CarriedWeapon& w = weapons[i];
            if (w.type != type) continue;
            if (w.unlimited()) return false;
            w.ammo += def.ammo;
            return true;
        }
        CarriedWeapon w;
        w.type = type;
        w.def = def;
        w.ammo = std::max(0, def.ammo);
        weapons.push_back(w);
        weapon = int(weapons.size()) - 1;
        return true;
    }

private:
    // ----- Player ------------------------------------------------------------

    void movePlayer(double dt, const GameInput& in) {
        Vec3 move = player.forwardFlat() * in.forward + player.right() * in.strafe;
        const double len = move.length();
        if (len > 1e-9) {
            if (len > 1.0) move = move / len;   // diagonals are not faster
            moveWithCollision(player, move * (player.moveSpeed * dt), world.walls);
        }
        player.position.y = kEyeHeight;
    }

    void collectPickups() {
        for (auto& p : world.pickups) {
            if (p.taken) continue;
            const double dx = p.pos.x - player.position.x;
            const double dz = p.pos.z - player.position.z;
            if (dx * dx + dz * dz > 0.8 * 0.8) continue;
            WeaponDef def;
            auto it = assets_->weapons.find(p.type);
            if (it != assets_->weapons.end()) def = it->second;
            if (!give(p.type, def)) continue;   // leave it, nothing to gain
            p.taken = true;
            removeFromScene(p.box);
            notice = "PICKED UP " + def.label;
            noticeTime = 2.0;
        }
    }

    void updateWeapon(double dt, const GameInput& in) {
        const int n = int(weapons.size());
        if (in.slot >= 0 && in.slot < n) weapon = in.slot;
        if (in.cycle != 0) weapon = ((weapon + in.cycle) % n + n) % n;

        // May dip below zero by up to one frame. fire() adds the next wait on
        // top, so the rate of fire does not depend on the frame rate.
        fireWait_ = std::max(-dt, fireWait_ - dt);
        // Remember a click for a moment, so one made just before the weapon is
        // ready again still counts.
        triggerMemory_ = in.firePressed ? 0.15 : std::max(0.0, triggerMemory_ - dt);

        // Out of ammo: fall back to the last weapon that still works.
        if (!current().canFire())
            for (int i = n - 1; i >= 0; --i)
                if (weapons[size_t(i)].canFire()) { weapon = i; break; }

        const bool wants = triggerMemory_ > 0.0 ||
                           (in.fireHeld && current().def.automatic);
        if (wants && fireWait_ <= 0.0 && current().canFire()) {
            triggerMemory_ = 0.0;
            fire();
        }
    }

    void fire() {
        CarriedWeapon& w = weapons[size_t(weapon)];
        fireWait_ += 1.0 / std::max(0.1, w.def.rate);
        if (!w.unlimited()) --w.ammo;
        ++shotsFired;

        const Vec3 fwd = player.forward();
        const Vec3 right = player.right();
        const Vec3 up = cross(right, fwd);
        const double maxOff = std::tan(w.def.spread * 3.14159265358979323846 / 180.0);
        bool landed = false;
        for (int i = 0; i < std::max(1, w.def.pellets); ++i) {
            // The first pellet always goes where the crosshair points.
            const double r = i == 0 && w.def.pellets > 1 ? 0.0
                                                         : maxOff * std::sqrt(random01());
            const double a = 2.0 * 3.14159265358979323846 * random01();
            const Vec3 dir = fwd + right * (r * std::cos(a)) + up * (r * std::sin(a));
            if (LiveEnemy* e = enemyUnder(Ray(player.position, unit_vector(dir)))) {
                damageEnemy(*e, w.def.damage);
                landed = true;
            }
        }
        if (landed) { ++shotsHit; hitMarker = 0.15; }
    }

    // ----- Enemies -----------------------------------------------------------

    void updateEnemies(double dt) {
        for (auto& g : grids_) g.setGoal(player.position);
        for (auto& e : world.enemies) {
            if (!e.alive) continue;
            const Vec3 toPlayer = player.position - e.sphere->center;
            const double flat = std::sqrt(toPlayer.x * toPlayer.x + toPlayer.z * toPlayer.z);
            const bool sees = flat <= e.def.sight &&
                              lineOfSight(e.sphere->center, player.position);
            if (sees) e.awake = true;

            if (!e.awake) patrol(e, dt);
            else if (e.def.range > 0.0) rangedTurn(e, flat, sees, dt);
            else contactTurn(e, flat, sees, dt);

            e.flash = std::max(0.0, e.flash - dt);
            paint(e);
        }
        separateEnemies();
    }

    void contactTurn(LiveEnemy& e, double flat, bool sees, double dt) {
        const double reach = e.sphere->radius + player.radius + kReach;
        // Close but behind a wall does not count: keep walking around it.
        if (flat > reach || !sees) chase(e, sees ? reach * 0.9 : 0.0, dt);
        e.attack = std::max(0.0, e.attack - dt);
        if (flat > reach || !sees) {
            // A short wind-up, so running past an enemy is not an instant hit.
            e.attack = std::max(e.attack, std::min(0.25, e.def.cooldown));
        } else if (e.attack <= 0.0) {
            damagePlayer(e.def.damage);
            e.attack = std::max(0.05, e.def.cooldown);
        }
    }

    void rangedTurn(LiveEnemy& e, double flat, bool sees, double dt) {
        if (sees && flat <= e.def.range) {
            e.attack += dt;
            if (e.attack >= std::max(0.05, e.def.cooldown)) {
                damagePlayer(e.def.damage);
                e.attack = 0.0;
            }
        } else {
            e.attack = std::max(0.0, e.attack - 2.0 * dt);   // loses its aim
            chase(e, sees ? e.def.range * 0.6 : 0.0, dt);
        }
    }

    // Walk toward the player: straight if the way is clear, else by the grid.
    void chase(LiveEnemy& e, double stopAt, double dt) {
        if (e.def.speed <= 0.0) return;
        const Vec3 from = e.sphere->center;
        Vec3 to = player.position - from;
        to.y = 0.0;
        const double d = to.length();
        if (d <= stopAt) return;

        Vec3 target = from + to * ((d - stopAt) / d);
        if (!pathClear(from, target, e.sphere->radius, world.walls)) {
            const NavGrid* g = gridFor(e.sphere->radius);
            if (!g || !g->nextPoint(from, target)) target = player.position;
        }
        walk(e, target, dt);
    }

    void patrol(LiveEnemy& e, double dt) {
        if (!e.hasPatrol || e.def.speed <= 0.0) return;
        const Vec3 before = e.sphere->center;
        const Vec3 goal = e.patrol[e.patrolTo];
        const double step = e.def.speed * 0.6 * dt;
        walk(e, goal, dt * 0.6);
        const Vec3& now = e.sphere->center;
        const double left = std::hypot(goal.x - now.x, goal.z - now.z);
        const double moved = std::hypot(now.x - before.x, now.z - before.z);
        if (left < 0.1 || moved < step * 0.25) e.patrolTo = 1 - e.patrolTo;
    }

    void walk(LiveEnemy& e, const Vec3& target, double dt) {
        Vec3 to = target - e.sphere->center;
        to.y = 0.0;
        const double d = to.length();
        if (d < 1e-6) return;
        moveCircle(e.sphere->center, e.sphere->radius,
                   to * (std::min(d, e.def.speed * dt) / d), world.walls);
    }

    // Push overlapping enemies apart so a group does not merge into one ball.
    void separateEnemies() {
        auto& es = world.enemies;
        for (size_t i = 0; i < es.size(); ++i)
            for (size_t j = i + 1; j < es.size(); ++j) {
                LiveEnemy& a = es[i];
                LiveEnemy& b = es[j];
                if (!a.alive || !b.alive) continue;
                Vec3 d = b.sphere->center - a.sphere->center;
                d.y = 0.0;
                const double want = a.sphere->radius + b.sphere->radius;
                double dist = d.length();
                if (dist >= want) continue;
                if (dist < 1e-6) { d = Vec3(1, 0, 0); dist = 1.0; }
                const Vec3 push = d * ((want - std::min(dist, want)) * 0.5 / dist);
                // Enemies that never move (speed 0) hold their ground.
                if (a.def.speed > 0.0) moveCircle(a.sphere->center, a.sphere->radius, -push, world.walls);
                if (b.def.speed > 0.0) moveCircle(b.sphere->center, b.sphere->radius, push, world.walls);
            }
    }

    // White flash when hit; a ranged enemy glows red as it takes aim.
    void paint(LiveEnemy& e) {
        Material m = e.look;
        if (e.flash > 0.0) {
            m = Materials::matte(Color(1.0, 1.0, 1.0));
        } else if (e.def.range > 0.0 && e.attack > 0.0) {
            const double u = std::min(1.0, e.attack / std::max(0.05, e.def.cooldown));
            m.albedo = (1.0 - u) * m.albedo + u * Color(1.0, 0.05, 0.05);
            m.reflectivity *= 1.0 - u;
            m.diffuse = std::max(m.diffuse, 0.9 * u);
        }
        e.sphere->material = m;
    }

    // ----- Helpers -----------------------------------------------------------

    NavGrid* gridFor(double radius) {
        for (auto& g : grids_)
            if (std::fabs(g.radius() - radius) < 1e-9) return &g;
        return nullptr;
    }

    void removeFromScene(const std::shared_ptr<Hittable>& h) {
        auto& o = tracer_->scene.objects;
        o.erase(std::remove(o.begin(), o.end(), h), o.end());
    }

    // xorshift32. Small, and the same on every platform.
    double random01() {
        rng_ ^= rng_ << 13;
        rng_ ^= rng_ >> 17;
        rng_ ^= rng_ << 5;
        return double(rng_) / 4294967296.0;
    }

    const AssetLibrary* assets_;
    Renderer*           tracer_;
    std::vector<NavGrid> grids_;
    double   sinceHurt_ = 0.0;
    double   fireWait_ = 0.0;
    double   triggerMemory_ = 0.0;
    uint32_t rng_ = 1;
};

#endif // GAME_GAME_H
