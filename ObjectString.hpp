#pragma once
// Pure C++: GD object string "key,value,key,value". Unknown keys and order are preserved.
#include <string>
#include <vector>
#include <utility>
#include <optional>
#include <algorithm>

namespace bs {
class ObjectString {
    std::vector<std::pair<std::string, std::string>> m_props;
public:
    static std::optional<ObjectString> parse(std::string s) {
        if (!s.empty() && s.back() == ';') s.pop_back();
        std::vector<std::string> t;
        size_t a = 0;
        for (size_t b; (b = s.find(',', a)) != std::string::npos; a = b + 1) t.push_back(s.substr(a, b - a));
        t.push_back(s.substr(a));
        if (s.empty() || t.size() % 2) return std::nullopt; // refuse to edit damaged data
        ObjectString o;
        for (size_t i = 0; i < t.size(); i += 2) o.m_props.emplace_back(t[i], t[i + 1]);
        return o;
    }
    std::string get(std::string const& k) const {
        for (auto& p : m_props) if (p.first == k) return p.second;
        return "";
    }
    bool set(std::string const& k, std::string const& v) {
        if (k.empty() || k.find_first_of(",;") != std::string::npos
            || v.find_first_of(",;") != std::string::npos) return false;
        for (auto& p : m_props) if (p.first == k) { p.second = v; return true; }
        m_props.emplace_back(k, v);
        return true;
    }
    auto const& props() const { return m_props; }
    std::string str() const {
        std::string r;
        for (auto& p : m_props) { if (!r.empty()) r += ','; r += p.first + ',' + p.second; }
        return r;
    }
};
}
