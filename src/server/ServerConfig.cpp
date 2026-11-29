#include "ServerConfig.hpp"
#ifndef OTONO_CONFIG_READ_ONLY
#include "SaveGame.hpp"
#endif

#include <cmath>
#include <fstream>
#include <iterator>
#include <limits>
#include <lua.hpp>

namespace archive {
namespace {

struct CloseLua {
    void operator()(lua_State* state) const { lua_close(state); }
};

void limit(lua_State* state, lua_Debug*) {
    luaL_error(state, "Server config exceeded its instruction limit");
}

double checked(std::string_view key, double value, double minimum, double maximum, bool integer) {
    if (!std::isfinite(value) || value < minimum || value > maximum ||
        (integer && std::trunc(value) != value))
        throw std::runtime_error("Invalid server setting: " + std::string(key));
    return value;
}

}

std::string ServerConfig::startingImage() const {
    auto digits = std::to_string(startMap);
    digits.insert(0, 9 - digits.size(), '0');
    return "Map/Map" + digits.substr(0, 1) + "/" + digits + ".img";
}

namespace {

ServerConfig loadConfig(const std::filesystem::path& file, const SaveGame* save) {
#ifdef OTONO_CONFIG_READ_ONLY
    (void)save;
#endif
    std::unique_ptr<lua_State, CloseLua> state;
    if (std::filesystem::exists(file)) {
        if (std::filesystem::file_size(file) > 64 * 1024)
            throw std::runtime_error("Server config exceeds 64 KiB");
        std::ifstream stream(file, std::ios::binary);
        if (!stream) throw std::runtime_error("Could not open server config");
        const std::string code(std::istreambuf_iterator<char>{stream}, {});
        state.reset(luaL_newstate());
        if (!state) throw std::runtime_error("Could not create Lua config state");
        // Configuration uses the Lua language without OS, I/O or package libraries.
        lua_sethook(state.get(), limit, LUA_MASKCOUNT, 10000);
        if (luaL_loadbufferx(state.get(), code.data(), code.size(), "config.lua", "t") != LUA_OK ||
            lua_pcall(state.get(), 0, 1, 0) != LUA_OK)
            throw std::runtime_error(std::string("Server config: ") + lua_tostring(state.get(), -1));
        if (!lua_istable(state.get(), -1)) throw std::runtime_error("Server config must return a table");
    }
    const auto setting = [&](const char* key, double fallback, double minimum, double maximum, bool integer = false) {
        if (state) {
            lua_pushstring(state.get(), key);
            lua_rawget(state.get(), -2);
            if (!lua_isnil(state.get(), -1)) {
                if (lua_type(state.get(), -1) != LUA_TNUMBER)
                    throw std::runtime_error("Server setting must be numeric: " + std::string(key));
                fallback = checked(key, lua_tonumber(state.get(), -1), minimum, maximum, integer);
            }
            lua_pop(state.get(), 1);
        }
#ifdef OTONO_CONFIG_READ_ONLY
        return checked(key, fallback, minimum, maximum, integer);
#else
        return checked(key, save ? save->serverSetting(key).value_or(fallback) : fallback,
                       minimum, maximum, integer);
#endif
    };
    const auto textSetting = [&](const char* key) {
        std::string value;
        if (state) {
            lua_pushstring(state.get(), key); lua_rawget(state.get(), -2);
            if (!lua_isnil(state.get(), -1)) {
                if (lua_type(state.get(), -1) != LUA_TSTRING) throw std::runtime_error("Server setting must be text: " + std::string(key));
                value = lua_tostring(state.get(), -1);
            }
            lua_pop(state.get(), 1);
        }
        return value;
    };
    ServerConfig config;
    config.expRate = setting("exp_rate", 1, 0, 100000);
    config.mesoRate = setting("meso_rate", 1, 0, 100000);
    config.dropRate = setting("drop_rate", 1, 0, 100000);
    config.startMap = static_cast<std::uint32_t>(setting("start_map", config.startMap, 0, 999999998, true));
    config.v95Host = textSetting("v95_host");
    config.v95Port = static_cast<std::uint16_t>(setting("v95_port", config.v95Port, 1, 65535, true));
    auto& vitals = config.startingVitals;
    constexpr auto cap = std::numeric_limits<int>::max();
    vitals.hp = vitals.maxHp = static_cast<int>(setting("start_hp", vitals.maxHp, 1, cap, true));
    vitals.mp = vitals.maxMp = static_cast<int>(setting("start_mp", vitals.maxMp, 0, cap, true));
    vitals.level = static_cast<int>(setting("start_level", vitals.level, 1, cap, true));
    vitals.nextLevel = static_cast<int>(setting("start_next_exp", vitals.nextLevel, 1, cap, true));
    return config;
}

}

ServerConfig ServerConfig::load(const std::filesystem::path& file) {
    return loadConfig(file, nullptr);
}

#ifndef OTONO_CONFIG_READ_ONLY
ServerConfig ServerConfig::load(const std::filesystem::path& file, const SaveGame& save) {
    return loadConfig(file, &save);
}
#endif

}
