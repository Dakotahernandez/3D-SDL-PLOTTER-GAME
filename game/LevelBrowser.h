#ifndef GAME_LEVEL_BROWSER_H
#define GAME_LEVEL_BROWSER_H

// ---------------------------------------------------------------------------
// LevelBrowser: discover the .map files under a directory for the menu, and
// work out where the menu puts them (SDL-free).
// ---------------------------------------------------------------------------

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

struct LevelEntry {
    std::string name;   // display name (file stem)
    std::string path;   // full path to the .map file
};

inline std::vector<LevelEntry> scanLevels(const std::string& dir) {
    namespace fs = std::filesystem;
    std::vector<LevelEntry> out;
    std::error_code ec;
    if (fs::exists(dir, ec) && fs::is_directory(dir, ec)) {
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (!entry.is_regular_file()) continue;
            if (entry.path().extension() == ".map") {
                out.push_back({entry.path().stem().string(),
                               entry.path().string()});
            }
        }
    }
    std::sort(out.begin(), out.end(),
              [](const LevelEntry& a, const LevelEntry& b) {
                  return a.name < b.name;
              });
    return out;
}

// Where the rows of the level list go in the window. One row is selected at a
// time, by the arrow keys or by moving the mouse onto it.
struct MenuLayout {
    int count;      // number of levels
    int selected;   // highlighted row
    int winW, winH;

    static constexpr int kTop = 160, kRowW = 440, kRowH = 40, kGap = 10;

    int left() const { return winW / 2 - kRowW / 2; }
    // More levels than fit: scroll so the selected one stays visible.
    int fits()  const { return std::max(1, (winH - 50 - kTop) / (kRowH + kGap)); }
    int first() const { return std::max(0, selected - fits() + 1); }
    int last()  const { return std::min(count, first() + fits()); }   // one past
    int rowY(int i) const { return kTop + (i - first()) * (kRowH + kGap); }

    // The level under a point in the window, or -1.
    int rowAt(int x, int y) const {
        if (x < left() || x >= left() + kRowW) return -1;
        for (int i = first(); i < last(); ++i)
            if (y >= rowY(i) && y < rowY(i) + kRowH) return i;
        return -1;
    }
};

#endif // GAME_LEVEL_BROWSER_H
