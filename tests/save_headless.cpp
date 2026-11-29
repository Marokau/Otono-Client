#include "ServerConfig.hpp"
#include "SaveGame.hpp"

#include <chrono>
#include <fstream>
#include <iostream>
#include <limits>
#include <sqlite3.h>

namespace {

void check(bool condition, const char* failure) {
    if (!condition) throw std::runtime_error(failure);
}

class TemporarySave {
public:
    TemporarySave() {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        directory = std::filesystem::temp_directory_path() / ("foothold-save-" + std::to_string(stamp));
        if (!std::filesystem::create_directory(directory)) throw std::runtime_error("Temporary save path already exists");
        database = directory / "savegame.db";
    }
    ~TemporarySave() {
        std::error_code ignored;
        std::filesystem::remove(database, ignored);
        std::filesystem::remove(directory, ignored);
    }
    std::filesystem::path directory;
    std::filesystem::path database;
};

}

int main(int argc, char** argv) try {
    check(argc == 2, "Expected config.lua path");
    const TemporarySave temporary;
    {
        archive::SaveGame save(temporary.database);
        const auto settings = archive::ServerConfig::load(argv[1], save);
        check(settings.startingImage() == "Map/Map0/000010000.img" && settings.expRate == 1,
            "Unexpected Lua starting map or rates");
        const auto alternateConfig = temporary.directory / "alternate-config.lua";
        {
            std::ofstream output(alternateConfig);
            output << "return { exp_rate=3.5, meso_rate=4.5, drop_rate=5.5, start_map=20000, "
                "start_hp=71, start_mp=33, start_level=6, start_next_exp=88 }\n";
        }
        const auto alternate = archive::ServerConfig::load(alternateConfig, save);
        check(alternate.expRate == 3.5 && alternate.mesoRate == 4.5 && alternate.dropRate == 5.5 &&
            alternate.startingImage() == "Map/Map0/000020000.img" &&
            alternate.startingVitals.level == 6 && alternate.startingVitals.maxHp == 71 &&
            alternate.startingVitals.maxMp == 33 && alternate.startingVitals.nextLevel == 88,
            "Alternate Lua configuration did not apply without a rebuild");
        save.storeServerSetting("exp_rate", 2.5);
        save.storeServerSetting("meso_rate", 7.5);
        save.storeServerSetting("drop_rate", 8.5);
        save.storeServerSetting("start_map", 10000);
        save.storeServerSetting("start_hp", 72);
        const auto overridden = archive::ServerConfig::load(alternateConfig, save);
        check(overridden.expRate == 2.5 && overridden.mesoRate == 7.5 && overridden.dropRate == 8.5 &&
            overridden.startingImage() == "Map/Map0/000010000.img" && overridden.startingVitals.maxHp == 72 &&
            overridden.startingVitals.maxMp == 33 && overridden.startingVitals.level == 6,
            "SQLite server settings did not override Lua selectively");
        const auto profile = save.localProfile();
        check(!save.registerAccount("reader", "tiny"), "Accepted a short password");
        check(save.registerAccount("reader", "Example passphrase"), "Could not register local account");
        check(!save.registerAccount("READER", "different password"), "Accepted duplicate login ID");
        check(!save.authenticate("reader", "wrong password"), "Accepted invalid credentials");
        const auto accountProfile = save.authenticate("reader", "Example passphrase");
        check(accountProfile.has_value(), "Could not authenticate deletion fixture account");
        const archive::StarterLook accountLook{8, 7, 6, 5, 4, 3, 2, 1};
        check(save.createCharacter(*accountProfile, "Keep Me", accountLook), "Could not create retained account character");
        check(save.createCharacter(*accountProfile, "Delete Me", accountLook), "Could not create deletion fixture");
        const auto deletionFixture = save.characters(*accountProfile).back().id;
        save.storeLocation(deletionFixture, "Map/Map0/000020000.img", {1, 2});
        save.storeKeyBindings(deletionFixture, {{74, 0, 5}});
        check(!save.verifyPic(*accountProfile, "00000"), "Accepted a short PIC");
        check(!save.deleteCharacter(*accountProfile, deletionFixture, "111111"), "Accepted an incorrect PIC");
        check(save.characters(*accountProfile).size() == 2, "Incorrect PIC changed the roster");
        check(save.deleteCharacter(*accountProfile, deletionFixture, "000000"), "Correct PIC did not delete character");
        check(save.characters(*accountProfile).size() == 1 &&
            save.characters(*accountProfile).front().name == "Keep Me", "Deletion removed the wrong character");
        check(!save.location(deletionFixture) && save.keyBindings(deletionFixture).empty(),
            "Deletion left character-owned records behind");
        save.saveLogin("reader");
        const archive::StarterLook selection{1, 2, 3, 4, 5, 6, 7, 8};
        check(save.createCharacter(profile, "Explorer One", selection), "Could not save a character");
        check(!save.createCharacter(profile, "explorer one", selection), "Accepted duplicate character name");
        const auto starting = archive::ServerConfig::load(alternateConfig, save).startingVitals;
        check(save.createCharacter(profile, "Scout Two", selection, 0, 2, starting), "Could not save family and stats");
        check(!save.createCharacter(profile, "Scout Two", selection, 0, 3), "Accepted duplicate character in another family");
        save.storeLocation(save.characters(profile).front().id, "Map/Map0/000020000.img", {76, -10});
        const auto createdCharacters = save.characters(profile);
        const std::vector<archive::KeyBinding> firstBindings{{74, 0, 5}, {75, 1, 1000}, {76, 2, 2000}};
        const std::vector<archive::KeyBinding> secondBindings{{65, 0, 5}, {66, 1, 2001}};
        save.storeKeyBindings(createdCharacters.front().id, firstBindings);
        save.storeKeyBindings(createdCharacters[1].id, secondBindings);
        bool rejectedDuplicateKey = false;
        try {
            save.storeKeyBindings(createdCharacters.front().id, {{74, 0, 5}, {74, 0, 6}});
        } catch (const std::runtime_error&) {
            rejectedDuplicateKey = true;
        }
        check(rejectedDuplicateKey, "Accepted two bindings for the same key");
        check(save.keyBindings(createdCharacters.front().id) == firstBindings,
            "Failed keybinding transaction erased the previous mapping");
        save.storeClientKeyBindings("v95/127.0.0.1:8484", secondBindings);
        check(save.clientKeyBindings("v95/127.0.0.1:8484") == secondBindings,
            "Client-only server key bindings did not round-trip");
        check(save.clientKeyBindings("v95/other") .empty(),
            "Client-only key bindings leaked between server scopes");
        const auto inventoryOwner = createdCharacters.front().id;
        const auto otherOwner = createdCharacters[1].id;
        check(save.inventory(inventoryOwner).empty(), "New inventory is not empty");
        save.store("starting-field", {-72.25, 11.5});
        check(save.addItems(inventoryOwner, 20, 4), "Could not insert a stack");
        check(save.addItems(inventoryOwner, 20, 3), "Could not increment a stack");
        check(save.addItems(otherOwner, 20, 2), "Could not add an isolated second-character stack");
        check(!save.removeItems(inventoryOwner, 20, 8), "Removed more than the stack contained");
        check(save.removeItems(inventoryOwner, 20, 2), "Could not remove part of the stack");
        check(save.addItems(inventoryOwner, 10, 1) && save.removeItems(inventoryOwner, 10, 1), "Could not exhaust a stack");
        check(!save.removeItems(inventoryOwner, 10, 1), "Removed from an empty stack");
        check(!save.removeItems(inventoryOwner, 99, 1), "Removed a missing stack");
        check(save.addItems(inventoryOwner, 30, std::numeric_limits<std::int32_t>::max()), "Could not insert a full stack");
        check(!save.addItems(inventoryOwner, 30, 1), "Stack quantity overflowed");
        check(!save.completeQuest(inventoryOwner, 7000, 40, 3), "Completed a quest before it was started");
        save.setQuestState(inventoryOwner, 7000, 1);
        check(save.questState(inventoryOwner, 7000) == 1, "Quest did not enter the started state");
        check(save.completeQuest(inventoryOwner, 7000, 40, 3), "Could not atomically complete quest and reward");
        check(save.questState(inventoryOwner, 7000) == 2, "Completed quest state was not stored");
        check(!save.completeQuest(inventoryOwner, 7000, 40, 3), "Repeated quest turn-in granted another reward");
        check(save.questState(otherOwner, 7000) == 0, "Quest state leaked between characters");
        archive::CharacterProgress progress{{31,50,11,25,7,40,3},2,3};
        save.storeProgress(inventoryOwner, progress);
        check(save.progress(inventoryOwner) == progress && !save.progress(otherOwner), "Progress was not character-owned");
        save.storeMobDrop("100100", 2000000, 250000);
        check(save.mobDrop("100100", 0) == 2000000 && !save.mobDrop("100100", 999999), "SQLite drop table roll failed");
        check(save.addItems(inventoryOwner, 50, std::numeric_limits<std::int32_t>::max()), "Could not stage rejected reward");
        save.setQuestState(inventoryOwner, 7001, 1);
        check(!save.completeQuest(inventoryOwner, 7001, 50, 1) && save.questState(inventoryOwner, 7001) == 1,
            "Rejected reward did not preserve retryable quest state");
        std::filesystem::remove(alternateConfig);
        try {
            save.addItems(inventoryOwner, 20, -1);
            throw std::runtime_error("Accepted a negative addition");
        } catch (const std::invalid_argument&) {
        }
    }
    {
        archive::SaveGame reopened(temporary.database);
        const auto settings = archive::ServerConfig::load(argv[1], reopened);
        check(settings.expRate == 2.5 && settings.mesoRate == 7.5 && settings.dropRate == 8.5 &&
            settings.startingVitals.hp == 72 && settings.startingImage() == "Map/Map0/000010000.img",
            "SQLite settings did not override the equivalent Lua values");
        const auto account = reopened.authenticate("READER", "Example passphrase");
        check(account && *account != reopened.localProfile() && reopened.characters(*account).size() == 1 &&
            reopened.characters(*account).front().name == "Keep Me",
            "Account credentials or profile separation did not survive reopening");
        check(reopened.savedLogin() == "reader", "Remembered login ID did not survive reopening");
        reopened.saveLogin("");
        check(reopened.savedLogin().empty(), "Could not clear remembered login ID");
        const auto characters = reopened.characters(reopened.localProfile(), 0);
        check(reopened.characters(reopened.localProfile(), 1).empty(), "World 0 character leaked into world 1");
        check(characters.size() == 2 && characters.front().name == "Explorer One" &&
            characters.front().look == archive::StarterLook{1, 2, 3, 4, 5, 6, 7, 8},
            "Character selection did not survive reopening");
        check(characters.front().family == 0 && !characters.front().startingVitals,
            "Legacy character did not retain the starting-config fallback");
        check(characters[1].family == 2 && characters[1].startingVitals &&
            characters[1].startingVitals->level == 6 && characters[1].startingVitals->maxHp == 72 &&
            characters[1].startingVitals->maxMp == 33 && characters[1].startingVitals->nextLevel == 88,
            "Family or starting stats did not survive reopening");
        check(reopened.keyBindings(characters.front().id) ==
            std::vector<archive::KeyBinding>{{74, 0, 5}, {75, 1, 1000}, {76, 2, 2000}},
            "Character key bindings did not survive reopening");
        check(reopened.keyBindings(characters[1].id) ==
            std::vector<archive::KeyBinding>{{65, 0, 5}, {66, 1, 2001}},
            "Character key bindings leaked between characters or did not survive reopening");
        const auto location = reopened.location(characters.front().id);
        check(location && location->image == "Map/Map0/000020000.img" &&
            location->position.x == 76 && location->position.y == -10,
            "Character map and coordinates did not survive reopening");
        const auto position = reopened.load("starting-field");
        check(position && position->x == -72.25 && position->y == 11.5, "Position did not survive reopening");
        const auto stacks = reopened.inventory(characters.front().id);
        check(stacks.size() == 4 && stacks[0].itemId == 20 && stacks[0].quantity == 5 &&
            stacks[1].itemId == 30 && stacks[1].quantity == std::numeric_limits<std::int32_t>::max() &&
            stacks[2].itemId == 40 && stacks[2].quantity == 3 && stacks[3].itemId == 50,
            "Unexpected inventory after reopening");
        const auto otherStacks = reopened.inventory(characters[1].id);
        check(otherStacks.size() == 1 && otherStacks[0].itemId == 20 && otherStacks[0].quantity == 2,
            "Inventory leaked between characters");
        check(reopened.questState(characters.front().id, 7000) == 2 &&
            reopened.questState(characters.front().id, 7001) == 1,
            "Quest states did not survive reopening");
        check(reopened.progress(characters.front().id) == archive::CharacterProgress{{31,50,11,25,7,40,3},2,3},
            "Combat progress did not survive reopening");
        const auto reward = std::ranges::find_if(stacks, [](const auto& stack) { return stack.itemId == 40; });
        check(reward != stacks.end() && reward->quantity == 3, "Durable quest reward did not survive reopening");
    }
    {
        const TemporarySave legacy;
        sqlite3* database = nullptr;
        check(sqlite3_open(legacy.database.string().c_str(), &database) == SQLITE_OK, "Could not create legacy fixture");
        const char* schema =
            "CREATE TABLE profile(id INTEGER PRIMARY KEY,name TEXT NOT NULL UNIQUE) STRICT;"
            "INSERT INTO profile VALUES(1,'Legacy');"
            "CREATE TABLE local_character(id INTEGER PRIMARY KEY,profile_id INTEGER NOT NULL REFERENCES profile(id),"
            "name TEXT NOT NULL COLLATE NOCASE CHECK(length(name) BETWEEN 1 AND 20),face INTEGER NOT NULL,hair INTEGER NOT NULL,"
            "color INTEGER NOT NULL,skin INTEGER NOT NULL,coat INTEGER NOT NULL,pants INTEGER NOT NULL,shoes INTEGER NOT NULL,"
            "weapon INTEGER NOT NULL,world_id INTEGER NOT NULL DEFAULT 0 CHECK(world_id=0),UNIQUE(profile_id,name)) STRICT;"
            "INSERT INTO local_character VALUES(11,1,'Oldest',1,1,1,1,1,1,1,1,0);"
            "INSERT INTO local_character VALUES(12,1,'Newer',1,1,1,1,1,1,1,1,0);"
            "CREATE TABLE inventory(item_id INTEGER PRIMARY KEY,quantity INTEGER NOT NULL) STRICT;"
            "INSERT INTO inventory VALUES(77,9);";
        check(sqlite3_exec(database, schema, nullptr, nullptr, nullptr) == SQLITE_OK, "Could not stage legacy schema");
        sqlite3_close(database);
        archive::SaveGame migrated(legacy.database);
        const auto attributed = migrated.inventory(11);
        check(attributed == std::vector<archive::InventoryStack>{{77, 9}},
            "Legacy shared inventory was not attributed to the oldest character");
        check(migrated.inventory(12).empty(), "Legacy inventory was duplicated during migration");
        archive::SaveGame reopened(legacy.database);
        check(reopened.inventory(11) == attributed, "Migrated inventory did not survive reopening");
    }
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
