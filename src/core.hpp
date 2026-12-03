#pragma once
#include <string>
#include <vector>
#include <nlohmann/json.hpp>
namespace nuf {
struct Config {
    int width=1280, height=720, fps=0;
    float aspect=0, fov=0, uiScale=1;
    bool uiAuto=false, forcePerspective=false;
    bool screenLock=true;
    std::string player;
    std::vector<std::string> dlls;
};
// Throws on malformed recognized arguments; unknown game arguments are ignored.
Config parseArgs(const std::vector<std::string>& args);
bool validPlayer(const std::string& value);
struct PrefsData {
    nlohmann::json ints=nlohmann::json::object();
    nlohmann::json floats=nlohmann::json::object();
    nlohmann::json strings=nlohmann::json::object();
    static PrefsData parse(const std::string& bytes);
    std::string serialize() const;
    void erase(const std::string& key);
    bool has(const std::string& key) const;
    void set(const std::string& key, int value);
    void set(const std::string& key, float value);
    void set(const std::string& key, const std::string& value);
    int get(const std::string& key, int fallback) const;
    float get(const std::string& key, float fallback) const;
    std::string get(const std::string& key, const std::string& fallback) const;
};
}
