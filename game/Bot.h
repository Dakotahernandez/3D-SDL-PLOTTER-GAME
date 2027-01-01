#ifndef GAME_BOT_H
#define GAME_BOT_H

// ---------------------------------------------------------------------------
// Bot: a simple computer player (SDL-free)
// ---------------------------------------------------------------------------
// Plays a level through the same GameInput a person uses: collects weapons,
// walks to the enemies and shoots what it can see. The tests use it to prove
// that every level can be finished, and `fps_game --demo` lets you watch it.
// ---------------------------------------------------------------------------

#include <algorithm>
#include <cmath>

#include "Game.h"
#include "Nav.h"

class Bot {
public:
    explicit Bot(const Game& game) : grid_(game.world.walls, game.player.radius) {}

    GameInput drive(Game& game, double dt) {
        GameInput in;
        Player& me = game.player;

        // The closest enemy it can see, and the closest one overall.
        const LiveEnemy* seen = nullptr;
        const LiveEnemy* any = nullptr;
        double seenD = 1e30, anyD = 1e30;
        for (const auto& e : game.world.enemies) {
            if (!e.alive) continue;
            const double d = flat(e.sphere->center - me.position).length();
            if (d < anyD) { anyD = d; any = &e; }
            if (d < seenD && game.lineOfSight(me.position, e.sphere->center)) {
                seenD = d;
                seen = &e;
            }
        }

        Vec3 want(0, 0, 0);   // walking direction in the world
        if (seen) {
            const Vec3 to = seen->sphere->center - me.position;
            const double off = turnTo(me, to, dt);
            const double wide = std::atan(seen->sphere->radius / std::max(0.1, to.length()));
            if (off < wide * 0.8) {
                in.fireHeld = true;
                in.firePressed = !pulled_;   // click again and again
            }
            pulled_ = in.firePressed;
            if (seenD < 3.5) want = unit_vector(flat(-to)) + 0.7 * me.right();
            else if (seenD > 9.0) want = flat(to);
        } else {
            pulled_ = false;
            // Nothing to shoot: fetch the nearest weapon, else go hunting.
            Vec3 goal = any ? any->sphere->center : me.position;
            double best = 1e30;
            for (const auto& p : game.world.pickups) {
                if (p.taken) continue;
                const double d = flat(p.pos - me.position).length();
                if (d >= best) continue;
                grid_.setGoal(p.pos);
                if (grid_.reachable(me.position)) { best = d; goal = p.pos; }
            }
            grid_.setGoal(goal);
            Vec3 next;
            if (flat(goal - me.position).length() < 1.0) next = goal;
            else if (!grid_.nextPoint(me.position, next)) next = goal;
            want = flat(next - me.position);
            if (want.length() > 1e-6) turnTo(me, want, dt);
        }

        const double len = want.length();
        if (len > 1e-6) {
            in.forward = dot(want, me.forwardFlat()) / len;
            in.strafe  = dot(want, me.right()) / len;
        }
        return in;
    }

private:
    static Vec3 flat(const Vec3& v) { return Vec3(v.x, 0.0, v.z); }

    // Turn toward a direction at a limited speed; returns the angle left over.
    static double turnTo(Player& me, const Vec3& dir, double dt) {
        const double pi = 3.14159265358979323846;
        const double yaw = std::atan2(dir.x, -dir.z);
        const double pitch = std::atan2(dir.y, std::hypot(dir.x, dir.z));
        double dy = std::remainder(yaw - me.yaw, 2.0 * pi);
        double dp = pitch - me.pitch;
        const double most = 4.0 * dt;   // radians
        me.yaw   += std::max(-most, std::min(most, dy));
        me.pitch += std::max(-most, std::min(most, dp));
        dy = std::remainder(yaw - me.yaw, 2.0 * pi);
        dp = pitch - me.pitch;
        return std::hypot(dy, dp);
    }

    NavGrid grid_;
    bool    pulled_ = false;
};

#endif // GAME_BOT_H
