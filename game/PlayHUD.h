#ifndef GAME_PLAY_HUD_H
#define GAME_PLAY_HUD_H

// ---------------------------------------------------------------------------
// PlayHUD: draws the state of a Game on top of the ray-traced frame. Shared by
// fps_game and the level editor's play mode.
// ---------------------------------------------------------------------------

#include <SDL2/SDL.h>

#include <algorithm>
#include <string>

#include "BestTimes.h"   // formatTime
#include "Game.h"
#include "Overlay.h"

namespace hud {

inline void centered(SDL_Renderer* r, int cx, int y, const std::string& s,
                     ui::Color c, int scale) {
    ui::text(r, cx - ui::textWidth(s, scale) / 2, y, s, c, scale);
}

// A short message in the middle of the view. It sits on its own dark panel,
// because bare text disappears against bricks and floor tiles.
inline void message(SDL_Renderer* r, int cx, int y, const std::string& s, ui::Color c) {
    const int w = ui::textWidth(s, 2) + 20;
    ui::panel(r, cx - w / 2, y - 7, w, ui::lineHeight(2) + 12, ui::theme::panelDark());
    centered(r, cx, y, s, c, 2);
}

// Translucent fill over the whole window (the other helpers draw opaque).
inline void tint(SDL_Renderer* r, int winW, int winH, ui::Color c) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    ui::fillRect(r, 0, 0, winW, winH, c);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
}

inline void crosshair(SDL_Renderer* r, int winW, int winH, const Game& g) {
    const int cx = winW / 2, cy = winH / 2, a = 10, b = 4;
    // A dark edge first, so the cross also shows on white tiles.
    const ui::Color edge = ui::rgb(0, 0, 0);
    ui::fillRect(r, cx - a - 1, cy - 1, a - b + 3, 3, edge);
    ui::fillRect(r, cx + b - 1, cy - 1, a - b + 3, 3, edge);
    ui::fillRect(r, cx - 1, cy - a - 1, 3, a - b + 3, edge);
    ui::fillRect(r, cx - 1, cy + b - 1, 3, a - b + 3, edge);
    ui::setColor(r, ui::rgb(255, 255, 255, 220));
    SDL_RenderDrawLine(r, cx - a, cy, cx - b, cy);
    SDL_RenderDrawLine(r, cx + b, cy, cx + a, cy);
    SDL_RenderDrawLine(r, cx, cy - a, cx, cy - b);
    SDL_RenderDrawLine(r, cx, cy + b, cx, cy + a);
    if (g.hitMarker > 0.0) {   // small X when a shot landed
        ui::setColor(r, ui::theme::warn());
        SDL_RenderDrawLine(r, cx - 14, cy - 14, cx - 7, cy - 7);
        SDL_RenderDrawLine(r, cx + 14, cy - 14, cx + 7, cy - 7);
        SDL_RenderDrawLine(r, cx - 14, cy + 14, cx - 7, cy + 7);
        SDL_RenderDrawLine(r, cx + 14, cy + 14, cx + 7, cy + 7);
    }
}

// `hint` is the line of key help under the score.
inline void drawPlay(SDL_Renderer* r, int winW, int winH, const Game& g,
                     const std::string& hint) {
    const ui::Color bad = ui::rgb(235, 80, 70);
    if (g.hurtFlash > 0.0)
        tint(r, winW, winH, ui::rgb(200, 20, 20, Uint8(255 * std::min(0.35, g.hurtFlash))));

    // Top left: score, enemies, time.
    ui::panel(r, 12, 12, 270, 76, ui::theme::panelDark());
    ui::text(r, 22, 20, "SCORE " + std::to_string(g.killPoints), ui::theme::text(), 2);
    ui::text(r, 22, 38, "ENEMIES " + std::to_string(g.remaining), ui::theme::text(), 2);
    ui::text(r, 22, 56, "TIME " + formatTime(g.time), ui::theme::text(), 2);
    ui::text(r, 22, 75, hint, ui::theme::textDim(), 1);

    // Bottom left: health.
    const int by = winH - 52;
    ui::panel(r, 12, by, 240, 40, ui::theme::panelDark());
    const double hp = std::max(0.0, g.health / Game::kMaxHealth);
    const ui::Color hc = hp > 0.6 ? ui::theme::good() : (hp > 0.3 ? ui::theme::warn() : bad);
    ui::text(r, 22, by + 7, "HEALTH " + std::to_string(int(std::ceil(g.health))),
             ui::theme::text(), 2);
    ui::fillRect(r, 22, by + 26, 220, 8, ui::theme::bar());
    ui::fillRect(r, 22, by + 26, int(220 * hp), 8, hc);

    // Bottom right: weapon, ammo and the list of slots.
    const CarriedWeapon& w = g.current();
    const int bx = winW - 252;
    ui::panel(r, bx, by, 240, 40, ui::theme::panelDark());
    const std::string ammo = w.unlimited() ? "--" : std::to_string(w.ammo);
    ui::text(r, bx + 10, by + 7, w.def.label, ui::theme::text(), 2);
    ui::text(r, winW - 22 - ui::textWidth(ammo, 2), by + 7, ammo,
             w.canFire() ? ui::theme::text() : bad, 2);
    int x = bx + 10;
    for (size_t i = 0; i < g.weapons.size() && x < winW - 40; ++i) {
        const std::string s = std::to_string(i + 1) + " " + g.weapons[i].def.label;
        ui::text(r, x, by + 28, s, int(i) == g.weapon ? ui::theme::accentHot()
                                                      : ui::theme::textDim(), 1);
        x += ui::textWidth(s, 1) + 8;
    }

    // Warnings and messages.
    const double aim = g.incomingShot();
    if (aim > 0.35)
        message(r, winW / 2, winH / 2 - 60, "SNIPER AIMING - TAKE COVER",
                aim > 0.7 ? bad : ui::theme::warn());
    if (g.noticeTime > 0.0)
        message(r, winW / 2, winH / 2 + 60, g.notice, ui::theme::good());

    crosshair(r, winW, winH, g);
}

// The screen after a level is won or lost. `best` is an extra line about the
// record (may be empty) and `keys` tells the player what to press.
inline void drawResult(SDL_Renderer* r, int winW, int winH, const Game& g,
                       const std::string& best, bool newBest,
                       const std::string& keys) {
    const bool won = g.phase == Game::Phase::Won;
    tint(r, winW, winH, won ? ui::rgb(10, 14, 20, 150) : ui::rgb(70, 5, 5, 150));

    const int w = 460, h = 268;
    const int x = (winW - w) / 2, y = (winH - h) / 2, cx = winW / 2;
    ui::panel(r, x, y, w, h, ui::theme::panelDark());
    centered(r, cx, y + 18, won ? "LEVEL CLEARED" : "YOU DIED",
             won ? ui::theme::good() : ui::rgb(235, 80, 70), 4);

    const LevelResult res = g.result();
    int ty = y + 66;
    auto row = [&](const std::string& name, const std::string& value, ui::Color c) {
        ui::text(r, x + 40, ty, name, ui::theme::textDim(), 2);
        ui::text(r, x + w - 40 - ui::textWidth(value, 2), ty, value, c, 2);
        ty += 20;
    };
    row("TIME", formatTime(res.time), ui::theme::text());
    row("ENEMIES", std::to_string(res.kills) + "/" + std::to_string(g.world.enemyCount) +
                   "  +" + std::to_string(res.killPoints), ui::theme::text());
    row("ACCURACY", std::to_string(res.accuracy) + "%", ui::theme::text());
    row("TIME BONUS", "+" + std::to_string(res.timeBonus), ui::theme::text());
    row("HEALTH BONUS", "+" + std::to_string(res.healthBonus), ui::theme::text());
    row("SCORE", std::to_string(res.score), ui::theme::accentHot());

    if (!best.empty())
        centered(r, cx, y + h - 66, best, newBest ? ui::theme::good() : ui::theme::textDim(), 2);
    centered(r, cx, y + h - 30, keys, ui::theme::textDim(), 1);
}

} // namespace hud

#endif // GAME_PLAY_HUD_H
