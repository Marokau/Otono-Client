#include "GameplayScript.hpp"

extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

#include <sol/sol.hpp>

#include <algorithm>
#include <atomic>
#include <limits>

namespace archive {
namespace {
std::atomic<std::uint64_t> nextSession{1};
constexpr char ownerKey[] = "otono.gameplay.owner";

std::int32_t integer(lua_State* state, int index, const char* label) {
    const auto value = luaL_checkinteger(state, index);
    if (value < std::numeric_limits<std::int32_t>::min() || value > std::numeric_limits<std::int32_t>::max())
        luaL_error(state, "%s is outside int32 range", label);
    return static_cast<std::int32_t>(value);
}
}

void GameplayScript::Close::operator()(lua_State* state) const { if (state) lua_close(state); }

GameplayScript::GameplayScript(ITransport& transport, ScriptCharacter& character)
    : transport_(transport), character_(character), session_(nextSession++) {}
GameplayScript::~GameplayScript() = default;

GameplayScript& GameplayScript::self(lua_State* state) {
    lua_getfield(state, LUA_REGISTRYINDEX, ownerKey);
    auto* owner = static_cast<GameplayScript*>(lua_touserdata(state, -1));
    lua_pop(state, 1);
    if (!owner) luaL_error(state, "missing gameplay session");
    return *owner;
}

void GameplayScript::bind(const char* name, int (*function)(lua_State*)) {
    sol::state_view view(state_.get());
    view.set_function(name, function);
}

bool GameplayScript::start(const std::filesystem::path& file) {
    if (active_) return false;
    state_.reset(luaL_newstate());
    if (!state_) { failed_ = true; error_ = "could not allocate Lua state"; return false; }
    luaL_openlibs(state_.get());
    lua_pushlightuserdata(state_.get(), this);
    lua_setfield(state_.get(), LUA_REGISTRYINDEX, ownerKey);
    bind("say", say); bind("askYesNo", askYesNo); bind("askMenu", askMenu);
    bind("giveItem", giveItem); bind("hasItem", hasItem); bind("gainExp", gainExp);
    bind("gainMeso", gainMeso); bind("warp", warp); bind("spawnMob", spawnMob);
    bind("getQuestState", getQuestState); bind("setQuestState", setQuestState);
    thread_ = lua_newthread(state_.get());
    threadReference_ = luaL_ref(state_.get(), LUA_REGISTRYINDEX);
    const auto path = file.string();
    if (luaL_loadfilex(thread_, path.c_str(), "t") != LUA_OK) {
        failed_ = true; error_ = lua_tostring(thread_, -1); return false;
    }
    active_ = true;
    return resume();
}

void GameplayScript::limit(lua_State* state, void*) { luaL_error(state, "gameplay script instruction limit exceeded"); }

bool GameplayScript::resume(int arguments) {
    lua_sethook(thread_, reinterpret_cast<lua_Hook>(limit), LUA_MASKCOUNT, 100000);
    int results = 0;
    const auto status = lua_resume(thread_, nullptr, arguments, &results);
    lua_sethook(thread_, nullptr, 0, 0);
    if (status == LUA_YIELD) return true;
    active_ = false;
    if (status != LUA_OK) {
        failed_ = true;
        error_ = lua_tostring(thread_, -1) ? lua_tostring(thread_, -1) : "unknown script error";
        waiting_.reset();
        return false;
    }
    waiting_.reset();
    return true;
}

bool GameplayScript::update() {
    if (!active_ || !waiting_) return false;
    auto incoming = transport_.receiveDialogueReply();
    if (!incoming) return false;
    if (incoming->session != session_ || incoming->sequence != waiting_->sequence) return false;
    if (incoming->cancelled) { cancel(); return true; }
    reply_ = *incoming;
    waiting_.reset();
    return resume();
}

void GameplayScript::cancel() {
    active_ = false;
    waiting_.reset();
    reply_.reset();
}

int GameplayScript::prompt(lua_State* state, DialogueKind kind, std::string text,
                           std::vector<std::string> options,
                           int (*continuation)(lua_State*, int, std::intptr_t)) {
    if (waiting_) return luaL_error(state, "dialogue prompt already pending");
    waiting_ = DialoguePrompt{session_, ++sequence_, kind, std::move(text), std::move(options)};
    transport_.publishDialogue(*waiting_);
    return lua_yieldk(state, 0, 0, reinterpret_cast<lua_KFunction>(continuation));
}

int GameplayScript::say(lua_State* state) {
    auto& owner = self(state);
    return owner.prompt(state, DialogueKind::say, luaL_checkstring(state, 1), {}, continueSay);
}
int GameplayScript::askYesNo(lua_State* state) {
    auto& owner = self(state);
    return owner.prompt(state, DialogueKind::yesNo, luaL_checkstring(state, 1), {"Yes", "No"}, continueYesNo);
}
int GameplayScript::askMenu(lua_State* state) {
    auto& owner = self(state);
    std::vector<std::string> options;
    luaL_checktype(state, 2, LUA_TTABLE);
    const auto count = lua_rawlen(state, 2);
    for (std::size_t i = 1; i <= count; ++i) {
        lua_rawgeti(state, 2, static_cast<lua_Integer>(i));
        options.emplace_back(luaL_checkstring(state, -1));
        lua_pop(state, 1);
    }
    if (options.empty()) return luaL_error(state, "askMenu requires at least one option");
    return owner.prompt(state, DialogueKind::menu, luaL_checkstring(state, 1), std::move(options), continueMenu);
}
int GameplayScript::continueSay(lua_State* state, int, std::intptr_t) {
    auto& owner = self(state); owner.reply_.reset(); return 0;
}
int GameplayScript::continueYesNo(lua_State* state, int, std::intptr_t) {
    auto& owner = self(state);
    const bool accepted = owner.reply_ && !owner.reply_->cancelled && owner.reply_->selection == 1;
    owner.reply_.reset(); lua_pushboolean(state, accepted); return 1;
}
int GameplayScript::continueMenu(lua_State* state, int, std::intptr_t) {
    auto& owner = self(state);
    const auto selection = owner.reply_ && !owner.reply_->cancelled ? owner.reply_->selection : 0;
    owner.reply_.reset(); lua_pushinteger(state, selection); return 1;
}

int GameplayScript::giveItem(lua_State* state) {
    auto& character = self(state).character_;
    const auto id = integer(state, 1, "item id"), amount = integer(state, 2, "quantity");
    if (id <= 0 || amount == 0) return luaL_error(state, "invalid item mutation");
    const auto current = character.inventory[id];
    const auto result = static_cast<std::int64_t>(current) + amount;
    if (result < 0 || result > std::numeric_limits<std::int32_t>::max()) { lua_pushboolean(state, false); return 1; }
    if (result == 0) character.inventory.erase(id); else character.inventory[id] = static_cast<std::int32_t>(result);
    lua_pushboolean(state, true); return 1;
}
int GameplayScript::hasItem(lua_State* state) {
    const auto& inventory = self(state).character_.inventory;
    const auto id = integer(state, 1, "item id");
    const auto needed = lua_gettop(state) >= 2 ? integer(state, 2, "quantity") : 1;
    const auto found = inventory.find(id);
    lua_pushboolean(state, needed > 0 && found != inventory.end() && found->second >= needed); return 1;
}
int GameplayScript::gainExp(lua_State* state) {
    auto& value = self(state).character_.experience;
    const auto amount = luaL_checkinteger(state, 1);
    if (amount < 0 || value > std::numeric_limits<std::int64_t>::max() - amount) return luaL_error(state, "invalid EXP gain");
    value += amount; return 0;
}
int GameplayScript::gainMeso(lua_State* state) {
    auto& value = self(state).character_.mesos;
    const auto amount = luaL_checkinteger(state, 1);
    if ((amount > 0 && value > std::numeric_limits<std::int64_t>::max() - amount) || value + amount < 0)
        return luaL_error(state, "invalid meso change");
    value += amount; return 0;
}
int GameplayScript::warp(lua_State* state) { self(state).character_.map = luaL_checkstring(state, 1); return 0; }
int GameplayScript::spawnMob(lua_State* state) {
    const auto id = integer(state, 1, "mob id"); if (id <= 0) return luaL_error(state, "invalid mob id");
    self(state).character_.spawnedMobs.push_back(id); return 0;
}
int GameplayScript::getQuestState(lua_State* state) {
    const auto& quests = self(state).character_.quests; const auto id = integer(state, 1, "quest id");
    const auto found = quests.find(id); lua_pushinteger(state, found == quests.end() ? 0 : found->second); return 1;
}
int GameplayScript::setQuestState(lua_State* state) {
    auto& quests = self(state).character_.quests; const auto id = integer(state, 1, "quest id");
    const auto value = integer(state, 2, "quest state"); if (id <= 0 || value < 0) return luaL_error(state, "invalid quest state");
    quests[id] = value; return 0;
}

}
