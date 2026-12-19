#include "config/config.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <map>
#include <sstream>

namespace {

std::string Trim(std::string s) {
    auto notSpace = [](unsigned char c) { return !std::isspace(c); };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
    s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
    return s;
}

std::string Lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool ParseU64(const std::string& text, uint64_t& out) {
    std::string t = Trim(text);
    if (t.empty())
        return false;
    int base = 10;
    if (t.size() > 2 && t[0] == '0' && (t[1] == 'x' || t[1] == 'X')) {
        t = t.substr(2);
        base = 16;
    }
    try {
        size_t used = 0;
        unsigned long long value = std::stoull(t, &used, base);
        if (used != t.size())
            return false;
        out = value;
        return true;
    } catch (...) {
        return false;
    }
}

bool ParseBool(const std::string& text, bool fallback) {
    std::string t = Lower(Trim(text));
    if (t == "1" || t == "true" || t == "yes" || t == "on")
        return true;
    if (t == "0" || t == "false" || t == "no" || t == "off")
        return false;
    return fallback;
}

float ParseFloat(const std::string& text, float fallback) {
    try {
        return std::stof(Trim(text));
    } catch (...) {
        return fallback;
    }
}

int ParseInt(const std::string& text, int fallback) {
    try {
        return std::stoi(Trim(text), nullptr, 0);
    } catch (...) {
        return fallback;
    }
}

using Section = std::map<std::string, std::string>;
using Ini = std::map<std::string, Section>;

Ini ParseIni(const std::string& path) {
    Ini ini;
    std::ifstream file(path);
    if (!file)
        return ini;

    std::string section = "global";
    std::string line;
    while (std::getline(file, line)) {
        line = Trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#')
            continue;
        if (line.front() == '[' && line.back() == ']') {
            section = Lower(Trim(line.substr(1, line.size() - 2)));
            continue;
        }
        auto eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        std::string key = Lower(Trim(line.substr(0, eq)));
        std::string value = Trim(line.substr(eq + 1));
        ini[section][key] = value;
    }
    return ini;
}

const std::string* Find(const Ini& ini, const char* section, const char* key) {
    auto s = ini.find(section);
    if (s == ini.end())
        return nullptr;
    auto k = s->second.find(key);
    if (k == s->second.end())
        return nullptr;
    return &k->second;
}

uint64_t ReadOffset(const Ini& ini, const char* key, uint64_t fallback = 0) {
    if (auto value = Find(ini, "offsets", key)) {
        uint64_t parsed = 0;
        if (ParseU64(*value, parsed))
            return parsed;
    }
    return fallback;
}

} // namespace

bool LoadOffsets(const std::string& path, OffsetConfig& out, std::string& error) {
    Ini ini = ParseIni(path);
    if (ini.find("offsets") == ini.end()) {
        error = "missing [offsets] section in " + path;
        return false;
    }

    auto read = [&](const char* key, std::string& target) {
        if (auto value = Find(ini, "offsets", key))
            target = *value;
    };

    read("local_player", out.localPlayer);
    read("entity_list", out.entityList);
    read("entity_count", out.entityCount);
    read("view_matrix", out.viewMatrix);

    out.entPos         = ReadOffset(ini, "ent_pos");
    out.entVelocity    = ReadOffset(ini, "ent_velocity");
    out.entTeam        = ReadOffset(ini, "ent_team");
    out.entHealth      = ReadOffset(ini, "ent_health");
    out.entMaxHealth   = ReadOffset(ini, "ent_max_health");
    out.entName        = ReadOffset(ini, "ent_name");
    out.entNamePtr     = ReadOffset(ini, "ent_name_ptr");
    out.entBboxMin     = ReadOffset(ini, "ent_bbox_min");
    out.entBboxMax     = ReadOffset(ini, "ent_bbox_max");
    out.entDead        = ReadOffset(ini, "ent_dead");
    out.entityStride   = ReadOffset(ini, "entity_stride");
    out.entityReadSize = ReadOffset(ini, "entity_read_size", 0x4000);

    if (out.entityReadSize < 0x100)
        out.entityReadSize = 0x4000;
    if (out.entityReadSize > 0x100000)
        out.entityReadSize = 0x100000;

    if (!out.IsUsable()) {
        error = "offsets.ini is incomplete (local_player, entity_list, "
                "entity_count, view_matrix, entity_stride, ent_pos, ent_team)";
        return false;
    }
    return true;
}

bool LoadSettings(const std::string& path, Settings& out) {
    Ini ini = ParseIni(path);
    if (ini.find("settings") == ini.end())
        return false;

    auto get = [&](const char* key) { return Find(ini, "settings", key); };

    if (auto v = get("esp_enabled"))     out.espEnabled     = ParseBool(*v, out.espEnabled);
    if (auto v = get("esp_boxes"))       out.espBoxes       = ParseBool(*v, out.espBoxes);
    if (auto v = get("esp_names"))       out.espNames       = ParseBool(*v, out.espNames);
    if (auto v = get("esp_distance"))    out.espDistance    = ParseBool(*v, out.espDistance);
    if (auto v = get("esp_health"))      out.espHealth      = ParseBool(*v, out.espHealth);
    if (auto v = get("esp_snaplines"))   out.espSnaplines   = ParseBool(*v, out.espSnaplines);
    if (auto v = get("esp_team_check"))  out.espTeamCheck   = ParseBool(*v, out.espTeamCheck);
    if (auto v = get("esp_max_distance"))out.espMaxDistance = ParseFloat(*v, out.espMaxDistance);

    if (auto v = get("aim_enabled"))     out.aimEnabled     = ParseBool(*v, out.aimEnabled);
    if (auto v = get("aim_team_check"))  out.aimTeamCheck   = ParseBool(*v, out.aimTeamCheck);
    if (auto v = get("aim_prediction"))  out.aimPrediction  = ParseBool(*v, out.aimPrediction);
    if (auto v = get("aim_draw_fov"))    out.aimDrawFov     = ParseBool(*v, out.aimDrawFov);
    if (auto v = get("aim_key"))         out.aimKey         = ParseInt(*v, out.aimKey);
    if (auto v = get("aim_fov"))         out.aimFov         = ParseFloat(*v, out.aimFov);
    if (auto v = get("aim_smooth"))      out.aimSmooth      = ParseFloat(*v, out.aimSmooth);
    if (auto v = get("aim_sensitivity")) out.aimSensitivity = ParseFloat(*v, out.aimSensitivity);
    if (auto v = get("aim_pred_scale"))  out.aimPredScale   = ParseFloat(*v, out.aimPredScale);
    if (auto v = get("aim_max_distance"))out.aimMaxDistance = ParseFloat(*v, out.aimMaxDistance);
    if (auto v = get("aim_head_offset")) out.aimHeadOffset  = ParseFloat(*v, out.aimHeadOffset);

    if (auto v = get("menu_key"))        out.menuKey        = ParseInt(*v, out.menuKey);
    if (auto v = get("panic_key"))       out.panicKey       = ParseInt(*v, out.panicKey);
    if (auto v = get("show_debug"))      out.showDebug      = ParseBool(*v, out.showDebug);
    return true;
}

bool SaveSettings(const std::string& path, const Settings& s) {
    std::ofstream file(path, std::ios::trunc);
    if (!file)
        return false;

    auto b = [](bool v) { return v ? "1" : "0"; };

    file << "; generated by wt_cheat\n[settings]\n";
    file << "esp_enabled="      << b(s.espEnabled)      << "\n";
    file << "esp_boxes="        << b(s.espBoxes)        << "\n";
    file << "esp_names="        << b(s.espNames)        << "\n";
    file << "esp_distance="     << b(s.espDistance)     << "\n";
    file << "esp_health="       << b(s.espHealth)       << "\n";
    file << "esp_snaplines="    << b(s.espSnaplines)    << "\n";
    file << "esp_team_check="   << b(s.espTeamCheck)    << "\n";
    file << "esp_max_distance=" << s.espMaxDistance     << "\n";
    file << "aim_enabled="      << b(s.aimEnabled)      << "\n";
    file << "aim_team_check="   << b(s.aimTeamCheck)    << "\n";
    file << "aim_prediction="   << b(s.aimPrediction)   << "\n";
    file << "aim_draw_fov="     << b(s.aimDrawFov)      << "\n";
    file << "aim_key="          << s.aimKey             << "\n";
    file << "aim_fov="          << s.aimFov             << "\n";
    file << "aim_smooth="       << s.aimSmooth          << "\n";
    file << "aim_sensitivity="  << s.aimSensitivity     << "\n";
    file << "aim_pred_scale="   << s.aimPredScale       << "\n";
    file << "aim_max_distance=" << s.aimMaxDistance     << "\n";
    file << "aim_head_offset="  << s.aimHeadOffset      << "\n";
    file << "menu_key="         << s.menuKey            << "\n";
    file << "panic_key="        << s.panicKey           << "\n";
    file << "show_debug="       << b(s.showDebug)       << "\n";
    return true;
}
