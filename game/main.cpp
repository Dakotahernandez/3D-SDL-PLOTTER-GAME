// ---------------------------------------------------------------------------
// 3D-SDL-PLOTTER-GAME  ::  fps_game  (the main app)
// ---------------------------------------------------------------------------
// Boots into a level-select MENU that lists every maps/*.map, then PLAYS the
// chosen level. Levels are built in the separate `level_editor` dev view and
// saved as .map files; this app loads and plays them. Everything is rendered
// with the SDL-free ray tracer.
//
//   States:
//     MENU  - pick a level (mouse or up/down + Enter), Esc quits
//     PLAY  - WASD move, mouse look, LMB shoot, 1-9 / wheel switch weapon;
//             clear every enemy to win, R restarts, M / Esc returns to the menu
//
// The rules of a level live in Game.h (no SDL); this file is the window, the
// input and the menu around them.
//
//   fps_game [path/to/level.map]      # skip the menu and play one level
//     --demo        let the computer player play
//     --smoke N     run N frames at a fixed time step, then quit (used by CI)
//     --shot FILE   with --smoke: save the last frame as a BMP
// ---------------------------------------------------------------------------

#include <SDL2/SDL.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include <raytracer/RayTracer.h>
#include <raytracer/SDLViewport.h>
#include <raytracer/Camera.h>
#include <raytracer/Shader.h>

#include "Assets.h"
#include "BestTimes.h"
#include "Bot.h"
#include "Game.h"
#include "LevelBrowser.h"
#include "Map.h"
#include "Overlay.h"
#include "PlayHUD.h"

#ifndef PROJECT_ROOT
#define PROJECT_ROOT "."
#endif

namespace {

constexpr int kWindowW = 1024;
constexpr int kWindowH = 576;
constexpr int kRenderW = 512;
constexpr int kRenderH = 288;

enum class State { Menu, Play };

// Draws the menu and returns the hovered/clicked level index under the cursor,
// or -1. `keyboardIndex` is highlighted too (for up/down navigation).
int drawMenu(SDL_Renderer* r, const std::vector<LevelEntry>& levels,
             const BestTimes& best, int keyboardIndex, int mx, int my) {
    ui::fillRect(r, 0, 0, kWindowW, kWindowH, ui::theme::panelDark());

    // Title.
    ui::text(r, kWindowW / 2 - ui::textWidth("RAY-TRACED FPS", 4) / 2, 60,
             "RAY-TRACED FPS", ui::theme::accent(), 4);
    ui::text(r, kWindowW / 2 - ui::textWidth("SELECT A LEVEL", 2) / 2, 110,
             "SELECT A LEVEL", ui::theme::textDim(), 2);

    int clicked = -1;
    int listX = kWindowW / 2 - 220;
    int listY = 160;
    int rowW = 440, rowH = 40, gap = 10;

    if (levels.empty()) {
        ui::text(r, kWindowW / 2 - ui::textWidth("NO MAPS FOUND", 2) / 2, 240,
                 "NO MAPS FOUND", ui::theme::warn(), 2);
        ui::text(r, kWindowW / 2 - ui::textWidth("BUILD ONE IN LEVEL_EDITOR", 1) / 2, 270,
                 "BUILD ONE IN LEVEL_EDITOR", ui::theme::textDim(), 1);
    }

    // More levels than fit: scroll so the highlighted one stays visible.
    const int fits = (kWindowH - 50 - listY) / (rowH + gap);
    const int first = std::max(0, keyboardIndex - fits + 1);
    for (size_t i = size_t(first); i < levels.size() && int(i) < first + fits; ++i) {
        int y = listY + (int(i) - first) * (rowH + gap);
        ui::Rect b{listX, y, rowW, rowH};
        bool hover = b.contains(mx, my);
        bool active = (int(i) == keyboardIndex) || hover;
        ui::panel(r, b.x, b.y, b.w, b.h, active ? ui::theme::accent() : ui::theme::panel());
        ui::Color tc = active ? ui::rgb(15, 18, 24) : ui::theme::text();
        ui::text(r, b.x + 16, b.y + (rowH - ui::lineHeight(2)) / 2 + 1,
                 levels[i].name, tc, 2);
        const BestTimes::Entry* e = best.find(levels[i].name);
        std::string play = e ? "BEST " + formatTime(e->time) : "PLAY >";
        ui::text(r, b.x + rowW - ui::textWidth(play, 2) - 14,
                 b.y + (rowH - ui::lineHeight(2)) / 2 + 1, play,
                 active ? ui::rgb(15,18,24) : ui::theme::textDim(), 2);
        if (hover) clicked = int(i);
    }

    ui::text(r, kWindowW / 2 - ui::textWidth("UP/DOWN + ENTER   OR CLICK   -   ESC QUITS", 1) / 2,
             kWindowH - 36, "UP/DOWN + ENTER   OR CLICK   -   ESC QUITS",
             ui::theme::textDim(), 1);
    return clicked;
}

struct Options {
    std::string level;       // empty = open the menu
    bool        demo  = false;
    int         smoke = 0;   // frames to run, 0 = until the player quits
    std::string shot;
};

bool parseOptions(int argc, char* argv[], Options& o) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--demo") o.demo = true;
        else if (a == "--smoke" && i + 1 < argc) o.smoke = std::atoi(argv[++i]);
        else if (a == "--shot" && i + 1 < argc) o.shot = argv[++i];
        else if (a.rfind("--", 0) != 0) o.level = a;
        else {
            std::cerr << "usage: fps_game [level.map] [--demo] [--smoke FRAMES]"
                         " [--shot FILE.bmp]\n";
            return false;
        }
    }
    return true;
}

bool saveShot(SDL_Renderer* r, const std::string& path) {
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, kWindowW, kWindowH, 32,
                                                    SDL_PIXELFORMAT_ARGB8888);
    if (!s) return false;
    const bool ok = SDL_RenderReadPixels(r, nullptr, SDL_PIXELFORMAT_ARGB8888,
                                         s->pixels, s->pitch) == 0 &&
                    SDL_SaveBMP(s, path.c_str()) == 0;
    SDL_FreeSurface(s);
    if (!ok) std::cerr << "[game] cannot save " << path << ": " << SDL_GetError() << "\n";
    return ok;
}

} // namespace

int main(int argc, char* argv[]) {
    Options opt;
    if (!parseOptions(argc, argv, opt)) return 2;

    const std::string root = PROJECT_ROOT;
    const std::string assetsDir = root + "/assets";
    const std::string mapsDir   = root + "/maps";
    const std::string bestPath  = root + "/saves/best_times.txt";

    AssetLibrary assets;
    assets.baseDir = assetsDir;
    assets.loadMaterials(assetsDir + "/materials.def");
    assets.loadPrefabs(assetsDir + "/prefabs.def");

    SDLViewport viewport("Ray-Traced FPS", kWindowW, kWindowH, kRenderW, kRenderH);
    if (!viewport.valid()) {
        std::cerr << "Failed to create SDL viewport: " << SDL_GetError() << "\n";
        return 1;
    }
    std::vector<uint32_t> pixels(size_t(kRenderW) * kRenderH);
    SDL_Renderer* gpu = viewport.renderer();

    Renderer tracer(kRenderW, kRenderH);
    auto fpsCam = std::make_shared<PerspectiveCamera>(
        Vec3(0, Game::kEyeHeight, 0), Vec3(0, Game::kEyeHeight, -1), Vec3(0, 1, 0), 75.0);
    tracer.camera = fpsCam;
    tracer.shader = std::make_shared<PhongShader>();
    tracer.maxDepth = 3;
    tracer.samples  = 1;

    std::vector<LevelEntry> levels = scanLevels(mapsDir);
    BestTimes bestTimes;
    bestTimes.load(bestPath);

    Map  map;
    Game game(assets, tracer);
    std::unique_ptr<Bot> bot;
    std::string levelName;    // key for the best times (the file name)
    bool finished = false;    // the end of this run has been handled
    bool newBest = false;
    std::string bestLine;

    auto restart = [&]() {
        game.start(map);
        if (opt.demo) bot = std::make_unique<Bot>(game);
        finished = newBest = false;
        bestLine.clear();
    };
    auto loadAndStart = [&](const std::string& path) {
        if (!map.load(path)) return false;
        levelName = std::filesystem::path(path).stem().string();
        restart();
        return true;
    };

    // Start in the menu, unless a level was passed on the command line.
    State state = State::Menu;
    int   hoverIndex = 0;
    if (!opt.level.empty()) {
        if (!loadAndStart(opt.level)) return 1;
        state = State::Play;
        SDL_SetRelativeMouseMode(SDL_TRUE);
    }

    int  mouseX = kWindowW / 2, mouseY = kWindowH / 2;
    bool menuClick = false;
    Uint64 prev = SDL_GetPerformanceCounter();
    const double freq = double(SDL_GetPerformanceFrequency());

    auto gotoMenu = [&]() {
        state = State::Menu;
        SDL_SetRelativeMouseMode(SDL_FALSE);
        levels = scanLevels(mapsDir);   // pick up anything saved in the editor
        for (size_t i = 0; i < levels.size(); ++i)
            if (levels[i].name == levelName) hoverIndex = int(i);
        hoverIndex = std::min(hoverIndex, std::max(0, int(levels.size()) - 1));
    };
    auto startLevel = [&](int idx) {
        if (idx < 0 || idx >= int(levels.size())) return;
        if (!loadAndStart(levels[idx].path)) return;   // stay in the menu
        hoverIndex = idx;
        state = State::Play;
        SDL_SetRelativeMouseMode(SDL_TRUE);
    };
    // Enter after a win goes to the next level, or to the menu after the last.
    auto nextLevel = [&]() {
        for (size_t i = 0; i + 1 < levels.size(); ++i)
            if (levels[i].name == levelName) { startLevel(int(i) + 1); return; }
        gotoMenu();
    };
    // Runs once when a level is won: update and save the best times.
    auto recordWin = [&]() {
        const LevelResult res = game.result();
        const BestTimes::Entry* old = bestTimes.find(levelName);
        const std::string before = old ? "BEST " + formatTime(old->time) : "";
        if (opt.demo || opt.smoke > 0) { bestLine = before; return; }
        newBest = bestTimes.submit(levelName, res.time, res.score);
        bestTimes.save(bestPath);
        bestLine = newBest ? "NEW BEST TIME" : before;
    };

    bool quit = false;
    for (int frame = 1; !quit; ++frame) {
        Uint64 now = SDL_GetPerformanceCounter();
        double dt = double(now - prev) / freq;
        prev = now;
        const double fps = dt > 0 ? 1.0 / dt : 0.0;
        if (dt > 0.1) dt = 0.1;
        if (opt.smoke > 0) dt = 1.0 / 30.0;   // same run on every machine

        GameInput input;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) { quit = true; break; }

            if (state == State::Menu) {
                switch (e.type) {
                    case SDL_MOUSEMOTION:
                        mouseX = e.motion.x; mouseY = e.motion.y; break;
                    case SDL_MOUSEBUTTONDOWN:
                        if (e.button.button == SDL_BUTTON_LEFT) {
                            // The clicked index is computed during draw; store
                            // the click and let the draw pass resolve it.
                            menuClick = true;
                        }
                        break;
                    case SDL_KEYDOWN:
                        switch (e.key.keysym.sym) {
                            case SDLK_ESCAPE: quit = true; break;
                            case SDLK_UP:
                                if (!levels.empty())
                                    hoverIndex = (hoverIndex - 1 + int(levels.size())) % int(levels.size());
                                break;
                            case SDLK_DOWN:
                                if (!levels.empty())
                                    hoverIndex = (hoverIndex + 1) % int(levels.size());
                                break;
                            case SDLK_RETURN: case SDLK_KP_ENTER:
                                startLevel(hoverIndex); break;
                            case SDLK_r:
                                levels = scanLevels(mapsDir);
                                hoverIndex = std::min(hoverIndex, std::max(0, int(levels.size()) - 1));
                                break;
                            default: break;
                        }
                        break;
                    default: break;
                }
            } else { // Play
                const bool playing = game.phase == Game::Phase::Playing;
                switch (e.type) {
                    case SDL_MOUSEMOTION:
                        if (playing && !opt.demo)
                            game.player.addLook(e.motion.xrel, e.motion.yrel);
                        break;
                    case SDL_MOUSEBUTTONDOWN:
                        if (e.button.button == SDL_BUTTON_LEFT) input.firePressed = true;
                        break;
                    case SDL_MOUSEWHEEL:
                        if (e.wheel.y != 0) input.cycle = e.wheel.y > 0 ? 1 : -1;
                        break;
                    case SDL_KEYDOWN: {
                        if (e.key.repeat) break;
                        const SDL_Keycode k = e.key.keysym.sym;
                        if (k == SDLK_ESCAPE || k == SDLK_m) gotoMenu();
                        else if (k == SDLK_r) restart();
                        else if (k >= SDLK_1 && k <= SDLK_9) input.slot = int(k - SDLK_1);
                        else if ((k == SDLK_RETURN || k == SDLK_KP_ENTER) && !playing) {
                            if (game.phase == Game::Phase::Won) nextLevel();
                            else restart();
                        }
                        break;
                    }
                    default: break;
                }
            }
        }

        // ----- update + render --------------------------------------------
        if (state == State::Menu) {
            // Render a dim ray-traced backdrop if a level is loaded; else flat.
            ui::fillRect(gpu, 0, 0, kWindowW, kWindowH, ui::theme::panelDark());
            // (We draw the menu directly with the GPU renderer; no 3D needed.)
            SDL_RenderClear(gpu);
            int clicked = drawMenu(gpu, levels, bestTimes, hoverIndex, mouseX, mouseY);
            if (menuClick) { if (clicked >= 0) startLevel(clicked); menuClick = false; }
        } else {
            const Uint8* keys = SDL_GetKeyboardState(nullptr);
            input.forward = double(keys[SDL_SCANCODE_W]) - double(keys[SDL_SCANCODE_S]);
            input.strafe  = double(keys[SDL_SCANCODE_D]) - double(keys[SDL_SCANCODE_A]);
            input.fireHeld = (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK) != 0;
            if (bot && game.phase == Game::Phase::Playing) input = bot->drive(game, dt);

            game.update(dt, input);
            if (game.phase == Game::Phase::Won && !finished) recordWin();
            finished = game.phase != Game::Phase::Playing;

            game.player.applyToCamera(*fpsCam);
            tracer.render(pixels.data());
            viewport.beginFrame(pixels.data());
            hud::drawPlay(gpu, kWindowW, kWindowH, game, "WASD MOVE  LMB SHOOT  R RESTART  M MENU");
            const std::string f = std::to_string(int(fps + 0.5)) + " FPS";
            ui::text(gpu, kWindowW - ui::textWidth(f, 2) - 16, 18, f, ui::theme::textDim(), 2);
            if (finished)
                hud::drawResult(gpu, kWindowW, kWindowH, game, bestLine, newBest,
                                game.phase == Game::Phase::Won
                                    ? "ENTER NEXT LEVEL   R PLAY AGAIN   M MENU"
                                    : "ENTER OR R TRY AGAIN   M MENU");
        }

        if (opt.smoke > 0 && frame >= opt.smoke) {
            if (!opt.shot.empty() && !saveShot(gpu, opt.shot)) return 1;
            quit = true;
        }
        viewport.endFrame();
    }

    SDL_SetRelativeMouseMode(SDL_FALSE);
    if (opt.smoke > 0 && state == State::Play) {
        const char* phase = game.phase == Game::Phase::Won  ? "won"
                          : game.phase == Game::Phase::Dead ? "dead" : "playing";
        std::cout << "[smoke] " << opt.smoke << " frames, " << phase << ", "
                  << game.kills << " kills, health " << int(game.health) << "\n";
    }
    return 0;
}
