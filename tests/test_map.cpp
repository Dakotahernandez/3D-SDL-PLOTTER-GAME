// Level and prefab files: nothing may be lost when a map is loaded, edited and
// saved, and files written before the newer keys existed must still load.

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "Assets.h"
#include "BestTimes.h"
#include "Editor.h"
#include "LevelBrowser.h"
#include "Map.h"
#include "check.h"

static const std::string kRoot = PROJECT_ROOT;

static std::string slurp(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

static void spit(const std::string& path, const std::string& text) {
    std::ofstream(path, std::ios::binary) << text;
}

static void near3(const Vec3& a, const Vec3& b) {
    CHECK_NEAR(a.x, b.x, 6e-4);   // save() keeps three decimals
    CHECK_NEAR(a.y, b.y, 6e-4);
    CHECK_NEAR(a.z, b.z, 6e-4);
}

static void sameEntities(const std::vector<EntityEntry>& a, const std::vector<EntityEntry>& b) {
    CHECK(a.size() == b.size());
    for (size_t i = 0; i < a.size() && i < b.size(); ++i) {
        CHECK(a[i].type == b[i].type);
        near3(a[i].pos, b[i].pos);
        CHECK(a[i].hasPatrol == b[i].hasPatrol);
        near3(a[i].patrol, b[i].patrol);
    }
}

static void sameMap(const Map& a, const Map& b) {
    near3(a.spawn, b.spawn);
    CHECK_NEAR(a.spawnYaw, b.spawnYaw, 1e-4);
    CHECK_NEAR(a.ambient, b.ambient, 6e-4);
    CHECK(a.floorEnabled == b.floorEnabled);
    CHECK(a.floorMaterial == b.floorMaterial);
    CHECK(a.ceilingEnabled == b.ceilingEnabled);
    CHECK_NEAR(a.ceilingHeight, b.ceilingHeight, 6e-4);
    CHECK(a.ceilingMaterial == b.ceilingMaterial);

    CHECK(a.walls.size() == b.walls.size());
    for (size_t i = 0; i < a.walls.size() && i < b.walls.size(); ++i) {
        near3(a.walls[i].min, b.walls[i].min);
        near3(a.walls[i].max, b.walls[i].max);
        CHECK(a.walls[i].material == b.walls[i].material);
    }
    CHECK(a.boxes.size() == b.boxes.size());
    for (size_t i = 0; i < a.boxes.size() && i < b.boxes.size(); ++i) {
        near3(a.boxes[i].center, b.boxes[i].center);
        CHECK_NEAR(a.boxes[i].size, b.boxes[i].size, 6e-4);
        CHECK(a.boxes[i].material == b.boxes[i].material);
    }
    CHECK(a.spheres.size() == b.spheres.size());
    for (size_t i = 0; i < a.spheres.size() && i < b.spheres.size(); ++i) {
        near3(a.spheres[i].center, b.spheres[i].center);
        CHECK_NEAR(a.spheres[i].radius, b.spheres[i].radius, 6e-4);
        CHECK(a.spheres[i].material == b.spheres[i].material);
    }
    sameEntities(a.enemies, b.enemies);
    sameEntities(a.weapons, b.weapons);
    sameEntities(a.props, b.props);
    CHECK(a.pointLights.size() == b.pointLights.size());
    for (size_t i = 0; i < a.pointLights.size() && i < b.pointLights.size(); ++i) {
        near3(a.pointLights[i].pos, b.pointLights[i].pos);
        near3(a.pointLights[i].color, b.pointLights[i].color);
        CHECK_NEAR(a.pointLights[i].intensity, b.pointLights[i].intensity, 6e-4);
        CHECK_NEAR(a.pointLights[i].atten, b.pointLights[i].atten, 6e-4);
    }
    CHECK(a.dirLights.size() == b.dirLights.size());
    for (size_t i = 0; i < a.dirLights.size() && i < b.dirLights.size(); ++i) {
        near3(a.dirLights[i].dir, b.dirLights[i].dir);
        near3(a.dirLights[i].color, b.dirLights[i].color);
        CHECK_NEAR(a.dirLights[i].intensity, b.dirLights[i].intensity, 6e-4);
    }
}

// load -> save -> load gives the same level, and saving again the same bytes.
static void roundTrip(const std::string& path) {
    Map first, second;
    CHECK(first.load(path));
    CHECK(first.save("roundtrip1.map"));
    CHECK(second.load("roundtrip1.map"));
    sameMap(first, second);
    CHECK(second.save("roundtrip2.map"));
    CHECK(slurp("roundtrip1.map") == slurp("roundtrip2.map"));
    std::remove("roundtrip1.map");
    std::remove("roundtrip2.map");
}

// Every name a map uses has to exist, or the level loads with magenta blocks.
static void namesExist(const LevelEntry& level, const AssetLibrary& a) {
    Map m;
    m.load(level.path);
    CHECK(!m.enemies.empty());   // otherwise the level cannot be won
    if (m.floorEnabled) CHECK(a.hasMaterial(m.floorMaterial));
    if (m.ceilingEnabled) CHECK(a.hasMaterial(m.ceilingMaterial));
    for (const auto& e : m.walls) CHECK(a.hasMaterial(e.material));
    for (const auto& e : m.boxes) CHECK(a.hasMaterial(e.material));
    for (const auto& e : m.spheres) CHECK(a.hasMaterial(e.material));
    for (const auto& e : m.enemies) CHECK(a.enemies.count(e.type));
    for (const auto& e : m.weapons) CHECK(a.weapons.count(e.type));
    for (const auto& e : m.props) CHECK(a.props.count(e.type));
}

static void prefabs(const AssetLibrary& a) {
    for (const auto& kv : a.enemies) CHECK(a.hasMaterial(kv.second.material));
    for (const auto& kv : a.weapons) CHECK(a.hasMaterial(kv.second.material));
    for (const auto& kv : a.props) CHECK(a.hasMaterial(kv.second.material));

    // Lines in the original grammar: old keys are read, new ones default.
    spit("old.def", "enemy  brute  material enemy2 radius 0.70 speed 0.8 hp 3\n"
                    "weapon shotgun material weapon size 0.45 damage 3 label Shotgun\n");
    AssetLibrary old;
    CHECK(old.loadPrefabs("old.def"));
    std::remove("old.def");
    CHECK(old.enemies["brute"].hp == 3);
    CHECK_NEAR(old.enemies["brute"].radius, 0.7, 1e-12);
    CHECK(old.enemies["brute"].damage == EnemyDef().damage);
    CHECK(old.weapons["shotgun"].damage == 3);
    CHECK(old.weapons["shotgun"].label == "Shotgun");
    CHECK(old.weapons["shotgun"].pellets == 1);
    CHECK(old.weapons["shotgun"].ammo == 0);
}

static void patrolGrammar() {
    spit("patrol.map", "enemy grunt 1 2 3\nenemy grunt 1 2 3 -4 5.5   # walks\n");
    Map m;
    CHECK(m.load("patrol.map"));
    std::remove("patrol.map");
    CHECK(m.enemies.size() == 2);
    CHECK(!m.enemies[0].hasPatrol);
    CHECK(m.enemies[1].hasPatrol);
    near3(m.enemies[1].patrol, Vec3(-4, 2, 5.5));
}

// The editor's own operations on a patrolling enemy.
static void editing(const AssetLibrary& a) {
    Map m;
    EntityEntry e{"grunt", Vec3(1, 1, 1)};
    e.hasPatrol = true;
    e.patrol = Vec3(5, 1, 1);
    m.enemies.push_back(e);
    Editor ed(a);
    ed.select(sel::Enemy, 0);
    CHECK(ed.dirty);   // the highlight needs a rebuild
    ed.moveSelected(Vec3(0, 0, 2), m);
    near3(m.enemies[0].pos, Vec3(1, 1, 3));
    near3(m.enemies[0].patrol, Vec3(5, 1, 3));
    ed.duplicateSelected(m);
    CHECK(m.enemies.size() == 2 && m.enemies[1].hasPatrol);
    near3(m.enemies[1].patrol, Vec3(6, 1, 4));

    // Place one of everything, then save and load the result.
    for (int c = 0; c < int(Editor::Category::Count); ++c) {
        ed.category = Editor::Category(c);
        ed.itemIndex = 0;
        ed.place(Ray(Vec3(c, 5, 2), Vec3(0, -1, 0)), m);
    }
    CHECK(m.walls.size() == 1 && m.weapons.size() == 1 && m.pointLights.size() == 1);
    CHECK(m.save("edited.map"));
    Map back;
    CHECK(back.load("edited.map"));
    sameMap(m, back);
    std::remove("edited.map");
}

static void bestTimes() {
    BestTimes b;
    CHECK(b.find("arena") == nullptr);
    CHECK(b.submit("arena", 30.5, 900));
    CHECK(!b.submit("arena", 40.0, 1200));   // slower, but a better score
    CHECK(b.submit("arena", 20.25, 100));
    CHECK(b.submit("my level 2", 61.0, 5));
    CHECK(!b.submit("arena", 0.0, 5));
    CHECK(b.save("best_dir/best.txt"));
    BestTimes c;
    c.load("best_dir/best.txt");
    CHECK(c.find("arena") && c.find("my level 2"));
    if (c.find("arena")) {
        CHECK_NEAR(c.find("arena")->time, 20.25, 1e-9);
        CHECK(c.find("arena")->score == 1200);
    }
    // Damaged lines are skipped, the rest still loads.
    spit("best_dir/best.txt", "garbage\n-3 5 bad\n12.5 7 tower\n\n9 9\n");
    c.load("best_dir/best.txt");
    CHECK(c.find("tower") && !c.find("arena") && !c.find("bad"));
    std::filesystem::remove_all("best_dir");
    CHECK(formatTime(83.456) == "1:23.46");
    CHECK(formatTime(59.999) == "1:00.00");
}

// One highlighted row, and the mouse finds exactly the rows that are drawn.
static void menu() {
    const MenuLayout m{4, 0, 1024, 576};
    CHECK(m.rowAt(512, m.rowY(0)) == 0);
    CHECK(m.rowAt(512, m.rowY(2) + MenuLayout::kRowH - 1) == 2);
    CHECK(m.rowAt(512, m.rowY(0) + MenuLayout::kRowH) == -1);   // the gap
    CHECK(m.rowAt(512, m.rowY(3) + 60) == -1);                  // below the list
    CHECK(m.rowAt(m.left() - 1, m.rowY(0)) == -1);
    CHECK(m.rowAt(m.left() + MenuLayout::kRowW, m.rowY(0)) == -1);
    // A long list scrolls, and moving onto a visible row never goes out of range.
    for (int sel = 0; sel < 30; ++sel) {
        const MenuLayout l{30, sel, 1024, 576};
        CHECK(l.first() <= sel && sel < l.last());
        CHECK(l.rowAt(512, l.rowY(sel)) == sel);
        CHECK(l.rowY(l.last() - 1) + MenuLayout::kRowH <= 576 - 36);
    }
    const MenuLayout none{0, 0, 1024, 576};
    CHECK(none.rowAt(512, 180) == -1);
}

// Enemies must not look like scenery: nobody can tell what to shoot otherwise.
static void enemiesStandOut(const AssetLibrary& assets) {
    for (const auto& e : assets.enemies)
        for (const auto& p : assets.props)
            CHECK(e.second.material != p.second.material);
}

int main() {
    AssetLibrary assets;
    assets.baseDir = kRoot + "/assets";
    CHECK(assets.loadMaterials(assets.baseDir + "/materials.def"));
    CHECK(assets.loadPrefabs(assets.baseDir + "/prefabs.def"));

    const auto levels = scanLevels(kRoot + "/maps");
    CHECK(levels.size() >= 4);
    for (const auto& level : levels) {
        roundTrip(level.path);
        namesExist(level, assets);
    }
    prefabs(assets);
    menu();
    enemiesStandOut(assets);
    patrolGrammar();
    editing(assets);
    bestTimes();
    Map missing;
    CHECK(!missing.load("no_such.map"));
    return report("map");
}
