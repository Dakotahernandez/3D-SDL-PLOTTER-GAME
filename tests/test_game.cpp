// The rules in Game.h: movement, enemies, weapons, winning and dying.

#include <string>
#include <vector>

#include "Assets.h"
#include "Bot.h"
#include "Game.h"
#include "LevelBrowser.h"
#include "Map.h"
#include "check.h"

static const double kDt = 1.0 / 60.0;

static AssetLibrary gAssets;

// A 12 x 12 room, player in the south looking north (-Z).
static Map room() {
    Map m;
    m.spawn = Vec3(0, 1.2, 4);
    m.walls.push_back({Vec3(-6.4, 0, -6.4), Vec3(-6.0, 3, 6.4), "wall"});
    m.walls.push_back({Vec3(6.0, 0, -6.4), Vec3(6.4, 3, 6.4), "wall"});
    m.walls.push_back({Vec3(-6.4, 0, -6.4), Vec3(6.4, 3, -6.0), "wall"});
    m.walls.push_back({Vec3(-6.4, 0, 6.0), Vec3(6.4, 3, 6.4), "wall"});
    return m;
}

struct Fixture {
    Renderer tracer{8, 8};
    Game     game{gAssets, tracer};
    explicit Fixture(const Map& m) { game.start(m); }
    void run(double seconds, const GameInput& in = GameInput()) {
        for (int i = 0; i < int(seconds / kDt + 0.5); ++i) game.update(kDt, in);
    }
    void click() { GameInput in; in.firePressed = true; game.update(kDt, in); }
    // Aim at a point and pull the trigger once.
    void shootAt(const Vec3& p) {
        const Vec3 d = p - game.player.position;
        game.player.yaw = std::atan2(d.x, -d.z);
        game.player.pitch = std::atan2(d.y, std::hypot(d.x, d.z));
        click();
    }
};

static bool enemyInWall(const Game& g) {
    for (const auto& e : g.world.enemies)
        if (e.alive && circleHitsWalls(e.sphere->center.x, e.sphere->center.z,
                                       e.sphere->radius, g.world.walls)) return true;
    return false;
}

static void playerMovement() {
    Fixture f(room());
    GameInput in;
    in.forward = 1;
    f.run(1.0, in);
    CHECK_NEAR(f.game.player.position.z, 4 - 4.5, 1e-6);
    in.strafe = 1;   // diagonal: same speed, not 1.4 times faster
    const Vec3 a = f.game.player.position;
    f.run(0.5, in);
    CHECK_NEAR((f.game.player.position - a).length(), 2.25, 1e-6);
    f.run(10.0, in);   // into the corner
    CHECK(f.game.player.position.x <= 5.7 + 1e-9);
    CHECK(f.game.player.position.z >= -5.7 - 1e-9);
    CHECK(f.game.player.position.x > 5.5 && f.game.player.position.z < -5.5);

    // One huge step must not jump through a wall.
    Vec3 p(0, 1, 0);
    moveCircle(p, 0.3, Vec3(100, 0, 0), f.game.world.walls);
    CHECK(p.x <= 5.7 + 1e-9);
}

// A spawn point closer to a wall than the player's radius used to leave the
// player unable to move at all (01_level_one and tower).
static void spawnInWall() {
    Map m = room();
    m.spawn = Vec3(0, 1.2, 6.0);
    Fixture f(m);
    CHECK(!circleHitsWalls(f.game.player.position.x, f.game.player.position.z,
                           f.game.player.radius, f.game.world.walls));
    CHECK_NEAR(f.game.player.position.x, 0.0, 0.15);
    CHECK((f.game.player.position - m.spawn).length() < 0.6);
    GameInput in;
    in.forward = 1;
    f.run(1.0, in);
    CHECK(f.game.player.position.z < 2.0);
}

static void contactEnemy() {
    Map m = room();
    m.enemies.push_back({"grunt", Vec3(0, 1, -4)});
    Fixture f(m);
    const double before = 8.0;
    f.run(1.0);
    LiveEnemy& e = f.game.world.enemies[0];
    CHECK(e.awake);
    CHECK_NEAR((f.game.player.position - e.sphere->center).length_squared(),
               std::pow(before - e.def.speed, 2) + 0.04, 0.2);
    CHECK_NEAR(f.game.health, 100, 1e-9);
    f.run(5.0);
    CHECK(f.game.health < 100);   // it arrived and attacked
    // It attacks once per cooldown, not once per frame.
    const double h = f.game.health;
    f.run(e.def.cooldown);
    CHECK_NEAR(h - f.game.health, e.def.damage, 1e-9);
    f.run(30.0);
    CHECK(f.game.phase == Game::Phase::Dead);
    CHECK_NEAR(f.game.health, 0, 1e-9);
    const double t = f.game.time;
    f.run(1.0);
    CHECK(f.game.time == t);   // the clock stops
    CHECK(f.game.result().timeBonus == 0);
}

// The straight line is blocked by a U-shaped wall that opens away from the
// player. Walking straight at the player would trap the enemy inside it.
static void enemyFindsWayAround() {
    Map m = room();
    m.walls.push_back({Vec3(-3, 0, 0), Vec3(3, 3, 0.4), "wall"});
    m.walls.push_back({Vec3(-3, 0, -3), Vec3(-2.6, 3, 0.4), "wall"});
    m.walls.push_back({Vec3(2.6, 0, -3), Vec3(3, 3, 0.4), "wall"});
    for (const char* type : {"grunt", "brute", "runner"}) {
        m.enemies = {{type, Vec3(0, 1, -1.2)}};
        Fixture f(m);
        LiveEnemy& e = f.game.world.enemies[0];
        CHECK(!f.game.lineOfSight(e.sphere->center, f.game.player.position));
        f.run(1.0);
        CHECK(!e.awake);   // cannot see the player yet
        e.awake = true;
        bool inWall = false;
        for (int i = 0; i < 60 * 40 && f.game.health >= 100; ++i) {
            f.game.update(kDt, GameInput());
            inWall = inWall || enemyInWall(f.game);
        }
        CHECK(!inWall);
        CHECK(f.game.health < 100);   // it got there
    }
}

// A wall thinner than an enemy's reach: standing right behind it is not an
// attack, and the enemy still has to come around.
static void thinWall() {
    Map m = room();
    m.spawn = Vec3(0, 1.2, 0.35);
    m.walls.push_back({Vec3(-3, 0, 0), Vec3(3, 3, 0.05), "wall"});
    m.enemies.push_back({"grunt", Vec3(0, 1, -0.46)});
    Fixture f(m);
    f.run(3.0);
    CHECK_NEAR(f.game.health, 100, 1e-9);
    f.game.world.enemies[0].awake = true;
    f.run(20.0);
    CHECK(f.game.health < 100);
}

static void patrolling() {
    Map m = room();
    m.walls.push_back({Vec3(-6, 0, 0), Vec3(6, 3, 0.4), "wall"});   // out of sight
    EntityEntry e{"grunt", Vec3(-4, 1, -3)};
    e.hasPatrol = true;
    e.patrol = Vec3(4, 1, -3);
    m.enemies.push_back(e);
    Fixture f(m);
    double lo = 9, hi = -9;
    for (int i = 0; i < 60 * 40; ++i) {
        f.game.update(kDt, GameInput());
        const double x = f.game.world.enemies[0].sphere->center.x;
        lo = std::min(lo, x);
        hi = std::max(hi, x);
    }
    CHECK(!f.game.world.enemies[0].awake);
    CHECK_NEAR(lo, -4, 0.15);
    CHECK_NEAR(hi, 4, 0.15);
    CHECK_NEAR(f.game.health, 100, 1e-9);
}

static void sniper() {
    Map m = room();
    m.enemies.push_back({"sniper", Vec3(0, 1, -4)});
    Fixture f(m);
    const EnemyDef def = f.game.world.enemies[0].def;
    f.run(def.cooldown * 0.8);
    CHECK_NEAR(f.game.health, 100, 1e-9);
    CHECK(f.game.incomingShot() > 0.7);
    f.run(def.cooldown * 0.3);
    CHECK_NEAR(f.game.health, 100 - def.damage, 1e-9);

    // Behind a wall it never gets the shot.
    m.walls.push_back({Vec3(-2, 0, 0), Vec3(2, 3, 0.4), "wall"});
    Fixture g(m);
    g.run(20.0);
    CHECK_NEAR(g.game.health, 100, 1e-9);
    CHECK_NEAR(g.game.incomingShot(), 0, 1e-9);
}

static void regeneration() {
    Fixture f(room());
    f.game.damagePlayer(50);
    f.run(Game::kRegenDelay - 0.1);
    CHECK_NEAR(f.game.health, 50, 1e-9);
    f.run(1.1);
    CHECK_NEAR(f.game.health, 50 + Game::kRegenRate, 0.3);
    f.run(20.0);
    CHECK_NEAR(f.game.health, 100, 1e-9);
}

static void shootingAndWinning() {
    Map m = room();
    m.enemies.push_back({"sniper", Vec3(0, 1, -4)});    // 1 hp
    m.enemies.push_back({"brute", Vec3(-4, 1, -4)});    // 3 hp
    Fixture f(m);
    const size_t objects = f.tracer.scene.objects.size();
    CHECK(f.game.current().type == "sidearm");

    f.shootAt(Vec3(3, 1.2, -4));   // at the wall
    CHECK(f.game.shotsFired == 1 && f.game.shotsHit == 0);
    f.shootAt(Vec3(0, 1, -4));     // too soon after the last shot
    CHECK(f.game.shotsFired == 1 && f.game.remaining == 2);
    f.run(0.5);
    f.shootAt(Vec3(0, 1, -4));
    CHECK(f.game.shotsHit == 1 && f.game.remaining == 1);
    CHECK(f.tracer.scene.objects.size() == objects - 1);
    CHECK(f.game.phase == Game::Phase::Playing);
    for (int i = 0; i < 3; ++i) {
        CHECK(f.game.phase == Game::Phase::Playing);
        f.run(0.5);
        f.shootAt(f.game.world.enemies[1].sphere->center);
    }
    CHECK(f.game.phase == Game::Phase::Won);
    const LevelResult r = f.game.result();
    CHECK(r.kills == 2);
    CHECK(r.killPoints == 150 + 250);
    CHECK(r.accuracy == 80);
    CHECK(r.score == r.killPoints + r.timeBonus + r.healthBonus);

    f.game.start(m);   // restart gives a fresh level
    CHECK(f.game.phase == Game::Phase::Playing);
    CHECK(f.game.remaining == 2 && f.game.time == 0.0 && f.game.kills == 0);
    CHECK(f.tracer.scene.objects.size() == objects);

    Fixture empty(room());   // no enemies: a sandbox, not an instant win
    empty.run(1.0);
    CHECK(empty.game.phase == Game::Phase::Playing);
}

static void wallsStopBullets() {
    Map m = room();
    m.walls.push_back({Vec3(-2, 0, 0), Vec3(2, 3, 0.4), "wall"});
    m.enemies.push_back({"sniper", Vec3(0, 1, -4)});
    Fixture f(m);
    f.shootAt(Vec3(0, 1, -4));
    CHECK(f.game.shotsFired == 1 && f.game.shotsHit == 0 && f.game.remaining == 1);
}

static void weaponsAndAmmo() {
    Map m = room();
    m.weapons.push_back({"shotgun", Vec3(0, 0.6, 2)});
    m.weapons.push_back({"shotgun", Vec3(0, 0.6, -2)});
    m.weapons.push_back({"rifle", Vec3(4, 0.6, -2)});
    Fixture f(m);
    const size_t objects = f.tracer.scene.objects.size();
    GameInput walk;
    walk.forward = 1;
    f.run(0.5, walk);
    CHECK(f.game.weapons.size() == 2);
    CHECK(f.game.current().type == "shotgun");   // new weapon goes in hand
    CHECK(f.tracer.scene.objects.size() == objects - 1);
    const int full = f.game.current().def.ammo;
    CHECK(f.game.current().ammo == full);
    f.run(1.0, walk);
    CHECK(f.game.weapons.size() == 2);           // the second one is ammo
    CHECK(f.game.current().ammo == 2 * full);

    // Holding the trigger does nothing for a weapon that is not automatic.
    GameInput hold;
    hold.fireHeld = true;
    f.run(1.0, hold);
    CHECK(f.game.shotsFired == 0);

    // Empty it: rate of fire is respected, then the sidearm comes back.
    const double rate = f.game.current().def.rate;
    const double start = f.game.time;
    while (f.game.current().type == "shotgun" && f.game.time < start + 100) f.click();
    CHECK(f.game.current().type == "sidearm");
    CHECK(f.game.shotsFired >= 2 * full);
    CHECK_NEAR(f.game.time - start, (2 * full - 1) / rate, 2 * full * kDt + 0.1);

    GameInput pick;
    pick.slot = 1;
    f.game.update(kDt, pick);
    CHECK(f.game.current().type == "sidearm");   // an empty gun is skipped
    pick.slot = 7;
    f.game.update(kDt, pick);                    // no such slot
    CHECK(f.game.current().type == "sidearm");

    f.game.give("rifle", gAssets.weapons["rifle"]);
    f.run(1.0);                                  // let the last shot cool down
    const int fired = f.game.shotsFired;
    f.run(3.0, hold);
    CHECK(f.game.current().type == "rifle");
    CHECK_NEAR(f.game.shotsFired - fired, 3.0 * f.game.current().def.rate, 1);
    pick.slot = -1;
    pick.cycle = 1;
    f.game.update(kDt, pick);                    // wraps around to slot 1
    CHECK(f.game.current().type == "sidearm");
}

// A prefabs.def from before `start` existed still arms the player.
static void oldPrefabs() {
    AssetLibrary old;
    Renderer tracer(8, 8);
    Game g(old, tracer);
    g.start(room());
    CHECK(g.weapons.size() == 1);
    CHECK(g.current().canFire() && g.current().unlimited());
    CHECK(g.current().def.damage == 1);
}

// Every shipped level: a player who does nothing loses, a player who plays
// wins, and no enemy ever ends up inside a wall on the way.
static void everyLevel() {
    for (const auto& level : scanLevels(std::string(PROJECT_ROOT) + "/maps")) {
        Map m;
        CHECK(m.load(level.path));
        for (const bool plays : {true, false}) {
            Fixture f(m);
            Bot bot(f.game);
            bool inWall = enemyInWall(f.game);
            for (int i = 0; i < 60 * 300 && f.game.phase == Game::Phase::Playing; ++i) {
                f.game.update(kDt, plays ? bot.drive(f.game, kDt) : GameInput());
                inWall = inWall || enemyInWall(f.game);
            }
            CHECK(!inWall);
            CHECK(f.game.phase == (plays ? Game::Phase::Won : Game::Phase::Dead));
            std::cout << level.name << (plays ? ": bot, " : ": idle, ")
                      << f.game.time << " s, health " << int(f.game.health)
                      << ", kills " << f.game.kills << "\n";
        }
    }
}

int main() {
    gAssets.baseDir = std::string(PROJECT_ROOT) + "/assets";
    CHECK(gAssets.loadMaterials(gAssets.baseDir + "/materials.def"));
    CHECK(gAssets.loadPrefabs(gAssets.baseDir + "/prefabs.def"));
    playerMovement();
    spawnInWall();
    contactEnemy();
    enemyFindsWayAround();
    thinWall();
    patrolling();
    sniper();
    regeneration();
    shootingAndWinning();
    wallsStopBullets();
    weaponsAndAmmo();
    oldPrefabs();
    everyLevel();
    return report("game");
}
