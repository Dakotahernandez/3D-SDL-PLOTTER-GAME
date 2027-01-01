#ifndef GAME_BEST_TIMES_H
#define GAME_BEST_TIMES_H

// ---------------------------------------------------------------------------
// BestTimes: fastest clear and best score per level, in a small text file
// ---------------------------------------------------------------------------
// One level per line: <seconds> <score> <level name>. The name comes last so
// it may contain spaces. The game keeps this in saves/ (ignored by git).
// ---------------------------------------------------------------------------

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <system_error>

class BestTimes {
public:
    struct Entry { double time = 0.0; int score = 0; };

    // A missing file just means nothing has been cleared yet.
    void load(const std::string& path) {
        entries_.clear();
        std::ifstream in(path);
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            std::istringstream ss(line);
            Entry e;
            std::string name;
            if (!(ss >> e.time >> e.score) || !(e.time > 0.0)) continue;
            std::getline(ss >> std::ws, name);
            if (!name.empty()) entries_[name] = e;
        }
    }

    // Writes a temporary file first, so a crash cannot leave half a file.
    bool save(const std::string& path) const {
        namespace fs = std::filesystem;
        std::error_code ec;
        const fs::path target(path);
        if (target.has_parent_path()) fs::create_directories(target.parent_path(), ec);
        const std::string temp = path + ".tmp";
        {
            std::ofstream out(temp);
            out << std::fixed << std::setprecision(2);
            for (const auto& kv : entries_)
                out << kv.second.time << " " << kv.second.score << " " << kv.first << "\n";
            out.flush();
            if (!out) {
                std::cerr << "[best] cannot write " << path << "\n";
                return false;
            }
        }
        fs::rename(temp, target, ec);
        if (ec) std::cerr << "[best] cannot write " << path << "\n";
        return !ec;
    }

    const Entry* find(const std::string& level) const {
        auto it = entries_.find(level);
        return it == entries_.end() ? nullptr : &it->second;
    }

    // Record a clear. Returns true if it is the fastest so far. The best score
    // is kept separately: it may come from a slower run.
    bool submit(const std::string& level, double time, int score) {
        if (level.empty() || !(time > 0.0)) return false;
        auto it = entries_.find(level);
        if (it == entries_.end()) {
            entries_[level] = {time, score};
            return true;
        }
        if (score > it->second.score) it->second.score = score;
        if (time >= it->second.time) return false;
        it->second.time = time;
        return true;
    }

private:
    std::map<std::string, Entry> entries_;
};

// 83.456 -> "1:23.46"
inline std::string formatTime(double seconds) {
    const long cs = std::lround(seconds * 100.0);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%ld:%02ld.%02ld",
                  cs / 6000, (cs / 100) % 60, cs % 100);
    return buf;
}

#endif // GAME_BEST_TIMES_H
