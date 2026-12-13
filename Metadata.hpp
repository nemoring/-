#pragma once
// Pure C++: matches saved names to triggers after the level is reopened.
#include "ObjectString.hpp"
#include <cmath>

namespace bs {
struct Record { int id; float x, y; std::string print, name; };

// Everything except position (keys 2 and 3): survives moving the trigger.
inline std::string fingerprint(ObjectString const& o) {
    std::string r;
    for (auto& [k, v] : o.props())
        if (k != "2" && k != "3") r += k + ',' + v + ',';
    return r;
}

// result[i] = index of the live object for saved[i], or -1. Never guesses between twins.
inline std::vector<int> match(std::vector<Record> const& saved, std::vector<Record> const& live) {
    std::vector<int> out(saved.size(), -1);
    std::vector<bool> used(live.size(), false);
    for (int pass = 0; pass < 3; ++pass)
        for (size_t i = 0; i < saved.size(); ++i) {
            if (out[i] >= 0) continue;
            auto& s = saved[i];
            int found = -1, count = 0;
            for (size_t j = 0; j < live.size(); ++j) {
                auto& l = live[j];
                if (used[j] || l.id != s.id) continue;
                bool near = std::abs(l.x - s.x) < 1.f && std::abs(l.y - s.y) < 1.f;
                bool same = l.print == s.print;
                if (pass == 0 ? (same && near) : pass == 1 ? same : near) { found = (int)j; ++count; }
            }
            if (count == 1 || (pass == 0 && count > 1)) { out[i] = found; used[found] = true; }
        }
    return out;
}
}
