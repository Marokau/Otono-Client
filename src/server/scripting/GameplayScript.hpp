#pragma once

#include "net/InMemoryTransport.hpp"

#include <filesystem>
#include <map>
#include <memory>
#include <unordered_map>

struct lua_State;

namespace archive {

struct ScriptCharacter {
    std::int64_t id{};
    std::int64_t experience{};
    std::int64_t mesos{};
    std::string map;
    std::map<std::int32_t, std::int32_t> inventory;
    std::map<std::int32_t, std::int32_t> quests;
    std::vector<std::int32_t> spawnedMobs;
};

class GameplayScript {
public:
    GameplayScript(ITransport& transport, ScriptCharacter& character);
    ~GameplayScript();
    GameplayScript(const GameplayScript&) = delete;
    GameplayScript& operator=(const GameplayScript&) = delete;

    bool start(const std::filesystem::path& file);
    bool update();
    void cancel();
    bool active() const { return active_; }
    bool failed() const { return failed_; }
    const std::string& error() const { return error_; }
    std::uint64_t session() const { return session_; }

private:
    struct Close { void operator()(lua_State*) const; };
    static GameplayScript& self(lua_State* state);
    static int say(lua_State* state);
    static int askYesNo(lua_State* state);
    static int askMenu(lua_State* state);
    static int giveItem(lua_State* state);
    static int hasItem(lua_State* state);
    static int gainExp(lua_State* state);
    static int gainMeso(lua_State* state);
    static int warp(lua_State* state);
    static int spawnMob(lua_State* state);
    static int getQuestState(lua_State* state);
    static int setQuestState(lua_State* state);
    static int continueSay(lua_State*, int, std::intptr_t);
    static int continueYesNo(lua_State*, int, std::intptr_t);
    static int continueMenu(lua_State*, int, std::intptr_t);
    static void limit(lua_State*, void*);
    int prompt(lua_State*, DialogueKind kind, std::string text, std::vector<std::string> options,
               int (*continuation)(lua_State*, int, std::intptr_t));
    bool resume(int arguments = 0);
    void bind(const char* name, int (*function)(lua_State*));

    ITransport& transport_;
    ScriptCharacter& character_;
    std::unique_ptr<lua_State, Close> state_;
    lua_State* thread_{};
    int threadReference_{};
    std::optional<DialoguePrompt> waiting_;
    std::optional<DialogueReply> reply_;
    std::uint64_t session_{};
    std::uint64_t sequence_{};
    bool active_{};
    bool failed_{};
    std::string error_;
};

}
