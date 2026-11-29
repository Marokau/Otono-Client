#include "SaveGame.hpp"

#include <array>
#include <cmath>
#include <cstring>
#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#else
#include <openssl/evp.h>
#include <openssl/rand.h>
#endif
#include <sqlite3.h>

namespace archive {
namespace {

using Salt = std::array<unsigned char, 16>;
using PasswordHash = std::array<unsigned char, 32>;

Salt newSalt() {
    Salt salt{};
#ifdef _WIN32
    const bool ok = BCryptGenRandom(nullptr, salt.data(), static_cast<ULONG>(salt.size()),
        BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
#else
    const bool ok = RAND_bytes(salt.data(), static_cast<int>(salt.size())) == 1;
#endif
    if (!ok) throw std::runtime_error("Could not generate account salt");
    return salt;
}

PasswordHash passwordHash(std::string_view password, Salt salt) {
    constexpr int rounds = 600000;
    PasswordHash hash{};
#ifdef _WIN32
    BCRYPT_ALG_HANDLE algorithm{};
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr,
        BCRYPT_ALG_HANDLE_HMAC_FLAG) != 0) throw std::runtime_error("Could not initialize account hashing");
    const auto status = BCryptDeriveKeyPBKDF2(algorithm,
        reinterpret_cast<PUCHAR>(const_cast<char*>(password.data())), static_cast<ULONG>(password.size()),
        salt.data(), static_cast<ULONG>(salt.size()), rounds, hash.data(), static_cast<ULONG>(hash.size()), 0);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    const bool ok = status == 0;
#else
    const bool ok = PKCS5_PBKDF2_HMAC(password.data(), static_cast<int>(password.size()), salt.data(),
        static_cast<int>(salt.size()), rounds, EVP_sha256(), static_cast<int>(hash.size()), hash.data()) == 1;
#endif
    if (!ok) throw std::runtime_error("Could not derive account hash");
    return hash;
}

struct Finalize {
    void operator()(sqlite3_stmt* statement) const { sqlite3_finalize(statement); }
};
using Statement = std::unique_ptr<sqlite3_stmt, Finalize>;

void require(sqlite3* db, int status, int expected = SQLITE_OK) {
    if (status != expected) throw std::runtime_error("SQLite save: " + std::string(sqlite3_errmsg(db)));
}

Statement prepare(sqlite3* db, const char* sql) {
    sqlite3_stmt* raw = nullptr;
    require(db, sqlite3_prepare_v2(db, sql, -1, &raw, nullptr));
    return Statement(raw);
}

Statement prepareField(sqlite3* db, const char* sql, std::string_view field) {
    auto statement = prepare(db, sql);
    require(db, sqlite3_bind_text64(statement.get(), 1, field.data(), field.size(), SQLITE_TRANSIENT, SQLITE_UTF8));
    return statement;
}

bool changeItems(sqlite3* db, const char* sql, std::int64_t character, std::int32_t itemId, std::int32_t quantity) {
    if (itemId <= 0 || quantity <= 0) throw std::invalid_argument("Item ID and quantity must be positive");
    auto statement = prepare(db, sql);
    require(db, sqlite3_bind_int64(statement.get(), 1, character));
    require(db, sqlite3_bind_int(statement.get(), 2, itemId));
    require(db, sqlite3_bind_int(statement.get(), 3, quantity));
    require(db, sqlite3_step(statement.get()), SQLITE_DONE);
    return sqlite3_changes(db) == 1;
}

}

void SaveGame::Close::operator()(sqlite3* connection) const {
    sqlite3_close(connection);
}

SaveGame::SaveGame(const std::filesystem::path& database) {
    sqlite3* raw = nullptr;
    const auto utf8 = database.u8string();
    const auto result = sqlite3_open_v2(reinterpret_cast<const char*>(utf8.c_str()), &raw,
        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
    connection_.reset(raw);
    if (!raw) throw std::runtime_error("Could not allocate the SQLite save connection");
    require(raw, result);
    require(raw, sqlite3_busy_timeout(raw, 2500));
    require(raw, sqlite3_exec(raw, "PRAGMA foreign_keys=ON", nullptr, nullptr, nullptr));
    require(raw, sqlite3_exec(raw,
        "CREATE TABLE IF NOT EXISTS server_config (name TEXT PRIMARY KEY NOT NULL, value REAL NOT NULL) STRICT;"
        "CREATE TABLE IF NOT EXISTS profile (id INTEGER PRIMARY KEY, name TEXT NOT NULL UNIQUE) STRICT;"
        "CREATE TABLE IF NOT EXISTS login_account ("
        "name TEXT PRIMARY KEY NOT NULL COLLATE NOCASE, profile_id INTEGER NOT NULL UNIQUE REFERENCES profile(id), "
        "salt BLOB NOT NULL CHECK(length(salt)=16), hash BLOB NOT NULL CHECK(length(hash)=32), "
        "pic_salt BLOB CHECK(pic_salt IS NULL OR length(pic_salt)=16), "
        "pic_hash BLOB CHECK(pic_hash IS NULL OR length(pic_hash)=32)) STRICT;"
        "CREATE TABLE IF NOT EXISTS login_preference (id INTEGER PRIMARY KEY CHECK(id=1), name TEXT NOT NULL) STRICT;"
        "CREATE TABLE IF NOT EXISTS local_character ("
        "id INTEGER PRIMARY KEY, profile_id INTEGER NOT NULL REFERENCES profile(id), "
        "name TEXT NOT NULL COLLATE NOCASE CHECK (length(name) BETWEEN 1 AND 20), "
        "face INTEGER NOT NULL, hair INTEGER NOT NULL, color INTEGER NOT NULL, skin INTEGER NOT NULL, "
        "coat INTEGER NOT NULL, pants INTEGER NOT NULL, shoes INTEGER NOT NULL, weapon INTEGER NOT NULL, "
        "world_id INTEGER NOT NULL DEFAULT 0 CHECK(world_id=0), "
        "UNIQUE(profile_id, name)) STRICT;"
        "CREATE TABLE IF NOT EXISTS character_origin ("
        "character_id INTEGER PRIMARY KEY REFERENCES local_character(id) ON DELETE CASCADE, "
        "family INTEGER NOT NULL CHECK(family BETWEEN 0 AND 5), "
        "level INTEGER, hp INTEGER, mp INTEGER, next_exp INTEGER, "
        "CHECK((level IS NULL AND hp IS NULL AND mp IS NULL AND next_exp IS NULL) OR "
        "(level >= 1 AND hp >= 1 AND mp >= 0 AND next_exp >= 1 AND "
        "level IS NOT NULL AND hp IS NOT NULL AND mp IS NOT NULL AND next_exp IS NOT NULL))) STRICT;"
        "CREATE TABLE IF NOT EXISTS key_binding ("
        "character_id INTEGER NOT NULL REFERENCES local_character(id), "
        "key INTEGER NOT NULL CHECK(key BETWEEN 1 AND 1024), "
        "kind INTEGER NOT NULL CHECK(kind BETWEEN 0 AND 2), "
        "value INTEGER NOT NULL CHECK(value > 0), "
        "PRIMARY KEY(character_id,key)) STRICT;"
        "CREATE TABLE IF NOT EXISTS client_key_binding ("
        "scope TEXT NOT NULL, key INTEGER NOT NULL CHECK(key BETWEEN 1 AND 1024), "
        "kind INTEGER NOT NULL CHECK(kind BETWEEN 0 AND 2), value INTEGER NOT NULL CHECK(value > 0), "
        "PRIMARY KEY(scope,key)) STRICT;"
        "CREATE TABLE IF NOT EXISTS character_location ("
        "character_id INTEGER PRIMARY KEY REFERENCES local_character(id), "
        "image TEXT NOT NULL, x REAL NOT NULL, y REAL NOT NULL) STRICT;"
        "CREATE TABLE IF NOT EXISTS player_position ("
        "field TEXT PRIMARY KEY NOT NULL, x REAL NOT NULL, y REAL NOT NULL);"
        "CREATE TABLE IF NOT EXISTS inventory ("
        "character_id INTEGER NOT NULL REFERENCES local_character(id) ON DELETE CASCADE, "
        "item_id INTEGER NOT NULL CHECK (item_id BETWEEN 1 AND 2147483647), "
        "quantity INTEGER NOT NULL CHECK (quantity BETWEEN 0 AND 2147483647), "
        "PRIMARY KEY(character_id,item_id)) STRICT;"
        "CREATE TABLE IF NOT EXISTS character_quest ("
        "character_id INTEGER NOT NULL REFERENCES local_character(id) ON DELETE CASCADE, "
        "quest_id INTEGER NOT NULL CHECK(quest_id > 0), state INTEGER NOT NULL CHECK(state BETWEEN 0 AND 2), "
        "PRIMARY KEY(character_id,quest_id)) STRICT;"
        "CREATE TABLE IF NOT EXISTS mob_drops (species TEXT NOT NULL,item_id INTEGER NOT NULL CHECK(item_id>0),"
        "chance_ppm INTEGER NOT NULL CHECK(chance_ppm BETWEEN 1 AND 1000000),PRIMARY KEY(species,item_id)) STRICT;"
        "CREATE TABLE IF NOT EXISTS character_progress (character_id INTEGER PRIMARY KEY REFERENCES local_character(id) ON DELETE CASCADE,"
        "level INTEGER NOT NULL CHECK(level>0),hp INTEGER NOT NULL CHECK(hp>=0),max_hp INTEGER NOT NULL CHECK(max_hp>0),"
        "mp INTEGER NOT NULL CHECK(mp>=0),max_mp INTEGER NOT NULL CHECK(max_mp>=0),experience INTEGER NOT NULL CHECK(experience>=0),"
        "next_exp INTEGER NOT NULL CHECK(next_exp>0),weapon_upgrade INTEGER NOT NULL CHECK(weapon_upgrade>=0),"
        "skill_level INTEGER NOT NULL CHECK(skill_level>0)) STRICT",
        nullptr, nullptr, nullptr));

    // Older saves only had one implicit world. Preserve primary keys and dependent rows.
    require(raw, sqlite3_exec(raw, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr));
    try {
        bool hasWorld = false;
        {
            const auto column = prepare(raw, "SELECT 1 FROM pragma_table_info('local_character') WHERE name='world_id'");
            const auto status = sqlite3_step(column.get());
            if (status != SQLITE_DONE) require(raw, status, SQLITE_ROW);
            hasWorld = status == SQLITE_ROW;
        }
        if (!hasWorld) require(raw, sqlite3_exec(raw,
            "ALTER TABLE local_character ADD COLUMN world_id INTEGER NOT NULL DEFAULT 0 CHECK(world_id=0)",
            nullptr, nullptr, nullptr));
        bool hasPic = false;
        {
            const auto picColumn = prepare(raw, "SELECT 1 FROM pragma_table_info('login_account') WHERE name='pic_salt'");
            hasPic = sqlite3_step(picColumn.get()) == SQLITE_ROW;
        }
        if (!hasPic) {
            require(raw, sqlite3_exec(raw, "ALTER TABLE login_account ADD COLUMN pic_salt BLOB", nullptr, nullptr, nullptr));
            require(raw, sqlite3_exec(raw, "ALTER TABLE login_account ADD COLUMN pic_hash BLOB", nullptr, nullptr, nullptr));
        }
        const auto picSalt = newSalt();
        const auto picHash = passwordHash("000000", picSalt);
        {
            auto seedPic = prepare(raw, "UPDATE login_account SET pic_salt=?1,pic_hash=?2 WHERE pic_salt IS NULL OR pic_hash IS NULL");
            require(raw, sqlite3_bind_blob(seedPic.get(), 1, picSalt.data(), static_cast<int>(picSalt.size()), SQLITE_TRANSIENT));
            require(raw, sqlite3_bind_blob(seedPic.get(), 2, picHash.data(), static_cast<int>(picHash.size()), SQLITE_TRANSIENT));
            require(raw, sqlite3_step(seedPic.get()), SQLITE_DONE);
        }
        bool characterOwnedInventory = false;
        {
            const auto inventoryOwner = prepare(raw,
                "SELECT 1 FROM pragma_table_info('inventory') WHERE name='character_id'");
            characterOwnedInventory = sqlite3_step(inventoryOwner.get()) == SQLITE_ROW;
        }
        if (!characterOwnedInventory) {
            require(raw, sqlite3_exec(raw,
                "ALTER TABLE inventory RENAME TO legacy_inventory;"
                "CREATE TABLE inventory (character_id INTEGER NOT NULL REFERENCES local_character(id) ON DELETE CASCADE, "
                "item_id INTEGER NOT NULL CHECK(item_id BETWEEN 1 AND 2147483647), "
                "quantity INTEGER NOT NULL CHECK(quantity BETWEEN 0 AND 2147483647), "
                "PRIMARY KEY(character_id,item_id)) STRICT;"
                "INSERT INTO inventory(character_id,item_id,quantity) "
                "SELECT (SELECT MIN(id) FROM local_character),item_id,quantity FROM legacy_inventory "
                "WHERE EXISTS(SELECT 1 FROM local_character);"
                "DROP TABLE legacy_inventory", nullptr, nullptr, nullptr));
        }
        require(raw, sqlite3_exec(raw, "COMMIT", nullptr, nullptr, nullptr));
    } catch (...) {
        sqlite3_exec(raw, "ROLLBACK", nullptr, nullptr, nullptr);
        throw;
    }
}

std::optional<double> SaveGame::serverSetting(std::string_view name) const {
    auto* db = connection_.get();
    auto statement = prepareField(db, "SELECT value FROM server_config WHERE name=?1", name);
    const auto result = sqlite3_step(statement.get());
    if (result == SQLITE_DONE) return std::nullopt;
    require(db, result, SQLITE_ROW);
    return sqlite3_column_double(statement.get(), 0);
}

void SaveGame::storeServerSetting(std::string_view name, double value) {
    if (name.empty() || !std::isfinite(value)) throw std::invalid_argument("Invalid server setting");
    auto* db = connection_.get();
    auto statement = prepareField(db, "INSERT INTO server_config(name,value) VALUES(?1,?2) "
        "ON CONFLICT(name) DO UPDATE SET value=excluded.value", name);
    require(db, sqlite3_bind_double(statement.get(), 2, value));
    require(db, sqlite3_step(statement.get()), SQLITE_DONE);
}

std::int64_t SaveGame::localProfile() {
    auto* db = connection_.get();
    require(db, sqlite3_exec(db, "INSERT OR IGNORE INTO profile(id, name) VALUES(1, 'Local Explorer')",
        nullptr, nullptr, nullptr));
    return 1;
}

bool SaveGame::accountExists(std::string_view name) const {
    if (name.empty()) return false;
    auto* db = connection_.get();
    const auto account = prepareField(db, "SELECT 1 FROM login_account WHERE name=?1", name);
    const auto status = sqlite3_step(account.get());
    if (status == SQLITE_DONE) return false;
    require(db, status, SQLITE_ROW);
    return true;
}

bool SaveGame::registerAccount(std::string_view name, std::string_view password) {
    if (name.empty() || name.size() > 24 ||
        name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != name.npos ||
        password.size() < 5 || password.size() > 64) return false;
    localProfile(); // Reserve the existing offline profile ID.
    const auto salt = newSalt();
    const auto hash = passwordHash(password, salt);
    const auto picSalt = newSalt();
    const auto picHash = passwordHash("000000", picSalt);
    auto* db = connection_.get();
    require(db, sqlite3_exec(db, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr));
    try {
        const auto profile = prepareField(db, "INSERT OR IGNORE INTO profile(name) VALUES(?1)", "Account/" + std::string(name));
        require(db, sqlite3_step(profile.get()), SQLITE_DONE);
        bool created = false;
        if (sqlite3_changes(db) == 1) {
            const auto account = prepareField(db, "INSERT OR IGNORE INTO login_account"
                "(name,profile_id,salt,hash,pic_salt,pic_hash) VALUES(?1,?2,?3,?4,?5,?6)", name);
            require(db, sqlite3_bind_int64(account.get(), 2, sqlite3_last_insert_rowid(db)));
            require(db, sqlite3_bind_blob(account.get(), 3, salt.data(), static_cast<int>(salt.size()), SQLITE_TRANSIENT));
            require(db, sqlite3_bind_blob(account.get(), 4, hash.data(), static_cast<int>(hash.size()), SQLITE_TRANSIENT));
            require(db, sqlite3_bind_blob(account.get(), 5, picSalt.data(), static_cast<int>(picSalt.size()), SQLITE_TRANSIENT));
            require(db, sqlite3_bind_blob(account.get(), 6, picHash.data(), static_cast<int>(picHash.size()), SQLITE_TRANSIENT));
            require(db, sqlite3_step(account.get()), SQLITE_DONE);
            created = sqlite3_changes(db) == 1;
        }
        require(db, sqlite3_exec(db, created ? "COMMIT" : "ROLLBACK", nullptr, nullptr, nullptr));
        return created;
    } catch (...) {
        sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
        throw;
    }
}

std::optional<std::int64_t> SaveGame::authenticate(std::string_view name, std::string_view password) const {
    if (name.empty() || password.empty() || password.size() > 64) return {};
    auto* db = connection_.get();
    const auto account = prepareField(db, "SELECT profile_id,salt,hash FROM login_account WHERE name=?1", name);
    const auto status = sqlite3_step(account.get());
    if (status == SQLITE_DONE) return {};
    require(db, status, SQLITE_ROW);
    Salt salt{};
    std::memcpy(salt.data(), sqlite3_column_blob(account.get(), 1), salt.size());
    const auto hash = passwordHash(password, salt);
    const auto* stored = static_cast<const unsigned char*>(sqlite3_column_blob(account.get(), 2));
    unsigned int difference = 0;
    for (std::size_t i = 0; i < hash.size(); ++i) difference |= hash[i] ^ stored[i];
    if (difference) return {};
    return sqlite3_column_int64(account.get(), 0);
}

std::string SaveGame::savedLogin() const {
    auto* db = connection_.get();
    const auto statement = prepare(db, "SELECT name FROM login_preference WHERE id=1");
    const auto result = sqlite3_step(statement.get());
    if (result == SQLITE_DONE) return {};
    require(db, result, SQLITE_ROW);
    return reinterpret_cast<const char*>(sqlite3_column_text(statement.get(), 0));
}

void SaveGame::saveLogin(std::string_view name) {
    auto* db = connection_.get();
    const auto statement = prepareField(db, "INSERT INTO login_preference VALUES(1,?1) "
        "ON CONFLICT(id) DO UPDATE SET name=excluded.name", name.empty() ? std::string_view("") : name);
    require(db, sqlite3_step(statement.get()), SQLITE_DONE);
}

std::vector<SavedCharacter> SaveGame::characters(std::int64_t profile, std::int32_t worldId) const {
    auto* db = connection_.get();
    auto statement = prepare(db, "SELECT c.id,name,face,hair,color,skin,coat,pants,shoes,weapon,COALESCE(o.family,0),o.level,o.hp,o.mp,o.next_exp "
        "FROM local_character c LEFT JOIN character_origin o ON o.character_id=c.id "
        "WHERE profile_id=?1 AND world_id=?2 ORDER BY c.id");
    require(db, sqlite3_bind_int64(statement.get(), 1, profile));
    require(db, sqlite3_bind_int(statement.get(), 2, worldId));
    std::vector<SavedCharacter> result;
    for (;;) {
        const auto status = sqlite3_step(statement.get());
        if (status == SQLITE_DONE) return result;
        require(db, status, SQLITE_ROW);
        SavedCharacter character{sqlite3_column_int64(statement.get(), 0),
            reinterpret_cast<const char*>(sqlite3_column_text(statement.get(), 1)), {}};
        for (std::size_t i = 0; i < character.look.size(); ++i)
            character.look[i] = sqlite3_column_int64(statement.get(), static_cast<int>(i + 2));
        character.family = static_cast<std::size_t>(sqlite3_column_int(statement.get(), 10));
        if (sqlite3_column_type(statement.get(), 11) != SQLITE_NULL) {
            PlayerVitals vitals;
            vitals.level = sqlite3_column_int(statement.get(), 11);
            vitals.hp = vitals.maxHp = sqlite3_column_int(statement.get(), 12);
            vitals.mp = vitals.maxMp = sqlite3_column_int(statement.get(), 13);
            vitals.nextLevel = sqlite3_column_int(statement.get(), 14);
            character.startingVitals = vitals;
        }
        result.push_back(std::move(character));
    }
}

bool SaveGame::createCharacter(std::int64_t profile, std::string_view name, const StarterLook& look, std::int32_t worldId,
                               std::size_t family, std::optional<PlayerVitals> startingVitals) {
    if (family >= characterFamilies.size() || worldId != 0 || name.empty() || name.size() > 20 || name.find_first_not_of(' ') == name.npos ||
        name.find_first_not_of(" ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") != name.npos)
        return false;
    auto* db = connection_.get();
    require(db, sqlite3_exec(db, "SAVEPOINT create_character", nullptr, nullptr, nullptr));
    try {
        auto statement = prepare(db, "INSERT INTO local_character(profile_id,name,face,hair,color,skin,coat,pants,shoes,weapon,world_id) "
            "VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11) ON CONFLICT(profile_id,name) DO NOTHING");
        require(db, sqlite3_bind_int64(statement.get(), 1, profile));
        require(db, sqlite3_bind_text64(statement.get(), 2, name.data(), name.size(), SQLITE_TRANSIENT, SQLITE_UTF8));
        for (std::size_t i = 0; i < look.size(); ++i)
            require(db, sqlite3_bind_int64(statement.get(), static_cast<int>(i + 3), look[i]));
        require(db, sqlite3_bind_int(statement.get(), 11, worldId));
        require(db, sqlite3_step(statement.get()), SQLITE_DONE);
        const bool created = sqlite3_changes(db) == 1;
        if (created && (startingVitals || family != 0)) {
            auto origin = prepare(db, "INSERT INTO character_origin VALUES(?1,?2,?3,?4,?5,?6)");
            require(db, sqlite3_bind_int64(origin.get(), 1, sqlite3_last_insert_rowid(db)));
            require(db, sqlite3_bind_int(origin.get(), 2, static_cast<int>(family)));
            if (startingVitals) {
                require(db, sqlite3_bind_int(origin.get(), 3, startingVitals->level));
                require(db, sqlite3_bind_int(origin.get(), 4, startingVitals->maxHp));
                require(db, sqlite3_bind_int(origin.get(), 5, startingVitals->maxMp));
                require(db, sqlite3_bind_int(origin.get(), 6, startingVitals->nextLevel));
            }
            require(db, sqlite3_step(origin.get()), SQLITE_DONE);
        }
        require(db, sqlite3_exec(db, "RELEASE create_character", nullptr, nullptr, nullptr));
        return created;
    } catch (...) {
        sqlite3_exec(db, "ROLLBACK TO create_character", nullptr, nullptr, nullptr);
        sqlite3_exec(db, "RELEASE create_character", nullptr, nullptr, nullptr);
        throw;
    }
}

bool SaveGame::verifyPic(std::int64_t profile, std::string_view pic) const {
    if (pic.size() < 6 || pic.size() > 16) return false;
    auto* db = connection_.get();
    auto statement = prepare(db, "SELECT pic_salt,pic_hash FROM login_account WHERE profile_id=?1");
    require(db, sqlite3_bind_int64(statement.get(), 1, profile));
    if (sqlite3_step(statement.get()) != SQLITE_ROW || sqlite3_column_bytes(statement.get(), 0) != 16 ||
        sqlite3_column_bytes(statement.get(), 1) != 32) return false;
    Salt salt{};
    std::memcpy(salt.data(), sqlite3_column_blob(statement.get(), 0), salt.size());
    const auto candidate = passwordHash(pic, salt);
    const auto* stored = static_cast<const unsigned char*>(sqlite3_column_blob(statement.get(), 1));
    unsigned int difference = 0;
    for (std::size_t i = 0; i < candidate.size(); ++i) difference |= candidate[i] ^ stored[i];
    return difference == 0;
}

bool SaveGame::deleteCharacter(std::int64_t profile, std::int64_t character, std::string_view pic) {
    if (!verifyPic(profile, pic)) return false;
    auto* db = connection_.get();
    require(db, sqlite3_exec(db, "SAVEPOINT delete_character", nullptr, nullptr, nullptr));
    try {
        constexpr std::array dependentTables{"key_binding", "character_location"};
        for (const auto* table : dependentTables) {
            const auto sql = std::string("DELETE FROM ") + table + " WHERE character_id=?1";
            auto remove = prepare(db, sql.c_str());
            require(db, sqlite3_bind_int64(remove.get(), 1, character));
            require(db, sqlite3_step(remove.get()), SQLITE_DONE);
        }
        auto remove = prepare(db, "DELETE FROM local_character WHERE id=?1 AND profile_id=?2");
        require(db, sqlite3_bind_int64(remove.get(), 1, character));
        require(db, sqlite3_bind_int64(remove.get(), 2, profile));
        require(db, sqlite3_step(remove.get()), SQLITE_DONE);
        const bool deleted = sqlite3_changes(db) == 1;
        require(db, sqlite3_exec(db, deleted ? "RELEASE delete_character" :
            "ROLLBACK TO delete_character", nullptr, nullptr, nullptr));
        if (!deleted) require(db, sqlite3_exec(db, "RELEASE delete_character", nullptr, nullptr, nullptr));
        return deleted;
    } catch (...) {
        sqlite3_exec(db, "ROLLBACK TO delete_character", nullptr, nullptr, nullptr);
        sqlite3_exec(db, "RELEASE delete_character", nullptr, nullptr, nullptr);
        throw;
    }
}

std::optional<SavedLocation> SaveGame::location(std::int64_t character) const {
    auto* db = connection_.get();
    auto statement = prepare(db, "SELECT image,x,y FROM character_location WHERE character_id=?1");
    require(db, sqlite3_bind_int64(statement.get(), 1, character));
    const auto result = sqlite3_step(statement.get());
    if (result == SQLITE_DONE) return std::nullopt;
    require(db, result, SQLITE_ROW);
    return SavedLocation{reinterpret_cast<const char*>(sqlite3_column_text(statement.get(), 0)),
        {sqlite3_column_double(statement.get(), 1), sqlite3_column_double(statement.get(), 2)}};
}

void SaveGame::storeLocation(std::int64_t character, std::string_view image, Point position) {
    if (image.empty() || !std::isfinite(position.x) || !std::isfinite(position.y))
        throw std::invalid_argument("Invalid saved character location");
    auto* db = connection_.get();
    auto statement = prepare(db, "INSERT INTO character_location(character_id,image,x,y) VALUES(?1,?2,?3,?4) "
        "ON CONFLICT(character_id) DO UPDATE SET image=excluded.image,x=excluded.x,y=excluded.y");
    require(db, sqlite3_bind_int64(statement.get(), 1, character));
    require(db, sqlite3_bind_text64(statement.get(), 2, image.data(), image.size(), SQLITE_TRANSIENT, SQLITE_UTF8));
    require(db, sqlite3_bind_double(statement.get(), 3, position.x));
    require(db, sqlite3_bind_double(statement.get(), 4, position.y));
    require(db, sqlite3_step(statement.get()), SQLITE_DONE);
}

std::optional<Point> SaveGame::load(std::string_view field) const {
    auto* db = connection_.get();
    auto statement = prepareField(db, "SELECT x,y FROM player_position WHERE field=?1", field);
    const auto result = sqlite3_step(statement.get());
    if (result == SQLITE_DONE) return std::nullopt;
    require(db, result, SQLITE_ROW);
    return Point{sqlite3_column_double(statement.get(), 0), sqlite3_column_double(statement.get(), 1)};
}

void SaveGame::store(std::string_view field, Point position) {
    if (!std::isfinite(position.x) || !std::isfinite(position.y))
        throw std::invalid_argument("Cannot save a non-finite position");
    auto* db = connection_.get();
    auto statement = prepareField(db, "INSERT INTO player_position(field,x,y) VALUES(?1,?2,?3) "
        "ON CONFLICT(field) DO UPDATE SET x=excluded.x,y=excluded.y", field);
    require(db, sqlite3_bind_double(statement.get(), 2, position.x));
    require(db, sqlite3_bind_double(statement.get(), 3, position.y));
    require(db, sqlite3_step(statement.get()), SQLITE_DONE);
}

std::vector<KeyBinding> SaveGame::keyBindings(std::int64_t character) const {
    auto* db = connection_.get();
    auto statement = prepare(db, "SELECT key,kind,value FROM key_binding WHERE character_id=?1 ORDER BY key");
    require(db, sqlite3_bind_int64(statement.get(), 1, character));
    std::vector<KeyBinding> result;
    for (;;) {
        const auto status = sqlite3_step(statement.get());
        if (status == SQLITE_DONE) return result;
        require(db, status, SQLITE_ROW);
        result.push_back({sqlite3_column_int(statement.get(), 0),
            sqlite3_column_int(statement.get(), 1), sqlite3_column_int(statement.get(), 2)});
    }
}

void SaveGame::storeKeyBindings(std::int64_t character, const std::vector<KeyBinding>& bindings) {
    auto* db = connection_.get();
    require(db, sqlite3_exec(db, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr));
    try {
        auto remove = prepare(db, "DELETE FROM key_binding WHERE character_id=?1");
        require(db, sqlite3_bind_int64(remove.get(), 1, character));
        require(db, sqlite3_step(remove.get()), SQLITE_DONE);
        auto insert = prepare(db, "INSERT INTO key_binding(character_id,key,kind,value) VALUES(?1,?2,?3,?4)");
        for (const auto& binding : bindings) {
            require(db, sqlite3_bind_int64(insert.get(), 1, character));
            require(db, sqlite3_bind_int(insert.get(), 2, binding.key));
            require(db, sqlite3_bind_int(insert.get(), 3, binding.kind));
            require(db, sqlite3_bind_int(insert.get(), 4, binding.value));
            require(db, sqlite3_step(insert.get()), SQLITE_DONE);
            require(db, sqlite3_reset(insert.get()));
        }
        require(db, sqlite3_exec(db, "COMMIT", nullptr, nullptr, nullptr));
    } catch (...) {
        sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
        throw;
    }
}

std::vector<KeyBinding> SaveGame::clientKeyBindings(std::string_view scope) const {
    auto* db = connection_.get();
    auto statement = prepareField(db,
        "SELECT key,kind,value FROM client_key_binding WHERE scope=?1 ORDER BY key", scope);
    std::vector<KeyBinding> result;
    for (;;) {
        const auto status = sqlite3_step(statement.get());
        if (status == SQLITE_DONE) return result;
        require(db, status, SQLITE_ROW);
        result.push_back({sqlite3_column_int(statement.get(), 0), sqlite3_column_int(statement.get(), 1),
            sqlite3_column_int(statement.get(), 2)});
    }
}

void SaveGame::storeClientKeyBindings(std::string_view scope, const std::vector<KeyBinding>& bindings) {
    auto* db = connection_.get();
    require(db, sqlite3_exec(db, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr));
    try {
        auto remove = prepareField(db, "DELETE FROM client_key_binding WHERE scope=?1", scope);
        require(db, sqlite3_step(remove.get()), SQLITE_DONE);
        auto insert = prepare(db,
            "INSERT INTO client_key_binding(scope,key,kind,value) VALUES(?1,?2,?3,?4)");
        for (const auto& binding : bindings) {
            require(db, sqlite3_bind_text(insert.get(), 1, scope.data(), static_cast<int>(scope.size()), SQLITE_TRANSIENT));
            require(db, sqlite3_bind_int(insert.get(), 2, binding.key));
            require(db, sqlite3_bind_int(insert.get(), 3, binding.kind));
            require(db, sqlite3_bind_int(insert.get(), 4, binding.value));
            require(db, sqlite3_step(insert.get()), SQLITE_DONE);
            require(db, sqlite3_reset(insert.get()));
        }
        require(db, sqlite3_exec(db, "COMMIT", nullptr, nullptr, nullptr));
    } catch (...) {
        sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
        throw;
    }
}

std::vector<InventoryStack> SaveGame::inventory(std::int64_t character) const {
    auto* db = connection_.get();
    auto statement = prepare(db, "SELECT item_id, quantity FROM inventory WHERE character_id=?1 AND quantity > 0 ORDER BY item_id");
    require(db, sqlite3_bind_int64(statement.get(), 1, character));
    std::vector<InventoryStack> result;
    for (;;) {
        const auto status = sqlite3_step(statement.get());
        if (status == SQLITE_DONE) return result;
        require(db, status, SQLITE_ROW);
        result.push_back({sqlite3_column_int(statement.get(), 0), sqlite3_column_int(statement.get(), 1)});
    }
}

bool SaveGame::addItems(std::int64_t character, std::int32_t itemId, std::int32_t quantity) {
    return changeItems(connection_.get(),
        "INSERT INTO inventory(character_id,item_id,quantity) VALUES(?1,?2,?3) "
        "ON CONFLICT(character_id,item_id) DO UPDATE SET quantity=inventory.quantity+excluded.quantity "
        "WHERE inventory.quantity+excluded.quantity<=2147483647", character, itemId, quantity);
}

bool SaveGame::removeItems(std::int64_t character, std::int32_t itemId, std::int32_t quantity) {
    return changeItems(connection_.get(),
        "UPDATE inventory SET quantity=quantity-?3 WHERE character_id=?1 AND item_id=?2 AND quantity>=?3",
        character, itemId, quantity);
}

std::int32_t SaveGame::questState(std::int64_t character, std::int32_t quest) const {
    auto statement = prepare(connection_.get(), "SELECT state FROM character_quest WHERE character_id=?1 AND quest_id=?2");
    require(connection_.get(), sqlite3_bind_int64(statement.get(), 1, character));
    require(connection_.get(), sqlite3_bind_int(statement.get(), 2, quest));
    const auto status = sqlite3_step(statement.get());
    if (status == SQLITE_DONE) return 0;
    require(connection_.get(), status, SQLITE_ROW);
    return sqlite3_column_int(statement.get(), 0);
}

void SaveGame::setQuestState(std::int64_t character, std::int32_t quest, std::int32_t state) {
    if (quest <= 0 || state < 0 || state > 2) throw std::invalid_argument("Invalid quest state");
    auto statement = prepare(connection_.get(), "INSERT INTO character_quest(character_id,quest_id,state) VALUES(?1,?2,?3) "
        "ON CONFLICT(character_id,quest_id) DO UPDATE SET state=excluded.state");
    require(connection_.get(), sqlite3_bind_int64(statement.get(), 1, character));
    require(connection_.get(), sqlite3_bind_int(statement.get(), 2, quest));
    require(connection_.get(), sqlite3_bind_int(statement.get(), 3, state));
    require(connection_.get(), sqlite3_step(statement.get()), SQLITE_DONE);
}

bool SaveGame::completeQuest(std::int64_t character, std::int32_t quest, std::int32_t item, std::int32_t quantity) {
    if (quest <= 0 || item <= 0 || quantity <= 0) throw std::invalid_argument("Invalid quest reward");
    auto* db = connection_.get();
    require(db, sqlite3_exec(db, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr));
    try {
        if (questState(character, quest) != 1 || !addItems(character, item, quantity)) {
            require(db, sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr));
            return false;
        }
        auto update = prepare(db, "UPDATE character_quest SET state=2 WHERE character_id=?1 AND quest_id=?2 AND state=1");
        require(db, sqlite3_bind_int64(update.get(), 1, character));
        require(db, sqlite3_bind_int(update.get(), 2, quest));
        require(db, sqlite3_step(update.get()), SQLITE_DONE);
        if (sqlite3_changes(db) != 1) throw std::runtime_error("Quest state changed during completion");
        require(db, sqlite3_exec(db, "COMMIT", nullptr, nullptr, nullptr));
        return true;
    } catch (...) {
        sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
        throw;
    }
}

void SaveGame::storeMobDrop(std::string_view species, std::int32_t item, std::int32_t chance) {
    if (species.empty() || item <= 0 || chance <= 0 || chance > 1'000'000) throw std::invalid_argument("Invalid mob drop");
    auto statement = prepare(connection_.get(), "INSERT INTO mob_drops(species,item_id,chance_ppm) VALUES(?1,?2,?3) "
        "ON CONFLICT(species,item_id) DO UPDATE SET chance_ppm=excluded.chance_ppm");
    require(connection_.get(), sqlite3_bind_text(statement.get(), 1, species.data(), static_cast<int>(species.size()), SQLITE_TRANSIENT));
    require(connection_.get(), sqlite3_bind_int(statement.get(), 2, item));
    require(connection_.get(), sqlite3_bind_int(statement.get(), 3, chance));
    require(connection_.get(), sqlite3_step(statement.get()), SQLITE_DONE);
}

std::optional<std::int32_t> SaveGame::mobDrop(std::string_view species, std::uint32_t roll) const {
    auto statement = prepare(connection_.get(), "SELECT item_id,chance_ppm FROM mob_drops WHERE species=?1 ORDER BY item_id");
    require(connection_.get(), sqlite3_bind_text(statement.get(), 1, species.data(), static_cast<int>(species.size()), SQLITE_TRANSIENT));
    std::uint64_t threshold = 0;
    for (;;) {
        const auto status = sqlite3_step(statement.get());
        if (status == SQLITE_DONE) return std::nullopt;
        require(connection_.get(), status, SQLITE_ROW);
        threshold += static_cast<std::uint32_t>(sqlite3_column_int(statement.get(), 1));
        if (roll % 1'000'000 < std::min<std::uint64_t>(threshold, 1'000'000)) return sqlite3_column_int(statement.get(), 0);
    }
}

std::optional<CharacterProgress> SaveGame::progress(std::int64_t character) const {
    auto statement = prepare(connection_.get(), "SELECT hp,max_hp,mp,max_mp,experience,next_exp,level,weapon_upgrade,skill_level "
        "FROM character_progress WHERE character_id=?1");
    require(connection_.get(), sqlite3_bind_int64(statement.get(), 1, character));
    const auto status = sqlite3_step(statement.get()); if (status == SQLITE_DONE) return std::nullopt;
    require(connection_.get(), status, SQLITE_ROW);
    return CharacterProgress{{sqlite3_column_int(statement.get(),0),sqlite3_column_int(statement.get(),1),
        sqlite3_column_int(statement.get(),2),sqlite3_column_int(statement.get(),3),sqlite3_column_int(statement.get(),4),
        sqlite3_column_int(statement.get(),5),sqlite3_column_int(statement.get(),6)},sqlite3_column_int(statement.get(),7),
        sqlite3_column_int(statement.get(),8)};
}

void SaveGame::storeProgress(std::int64_t character, const CharacterProgress& value) {
    const auto& v=value.vitals;
    if(v.level<=0||v.hp<0||v.maxHp<=0||v.hp>v.maxHp||v.mp<0||v.maxMp<0||v.mp>v.maxMp||v.experience<0||
       v.nextLevel<=0||value.weaponUpgrade<0||value.skillLevel<=0)throw std::invalid_argument("Invalid character progress");
    auto statement=prepare(connection_.get(),"INSERT INTO character_progress VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10) "
        "ON CONFLICT(character_id) DO UPDATE SET level=excluded.level,hp=excluded.hp,max_hp=excluded.max_hp,mp=excluded.mp,"
        "max_mp=excluded.max_mp,experience=excluded.experience,next_exp=excluded.next_exp,weapon_upgrade=excluded.weapon_upgrade,skill_level=excluded.skill_level");
    require(connection_.get(),sqlite3_bind_int64(statement.get(),1,character));
    const std::array values{v.level,v.hp,v.maxHp,v.mp,v.maxMp,v.experience,v.nextLevel,value.weaponUpgrade,value.skillLevel};
    for(std::size_t i=0;i<values.size();++i)require(connection_.get(),sqlite3_bind_int(statement.get(),static_cast<int>(i+2),values[i]));
    require(connection_.get(),sqlite3_step(statement.get()),SQLITE_DONE);
}

}
