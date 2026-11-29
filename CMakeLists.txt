cmake_minimum_required(VERSION 3.20)
project(MapleArchive LANGUAGES C CXX)

include(CTest)
include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
find_package(ZLIB REQUIRED)

FetchContent_Declare(asio
    GIT_REPOSITORY https://github.com/chriskohlhoff/asio.git
    GIT_TAG asio-1-30-2
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(asio)
add_library(asio_headers INTERFACE)
target_include_directories(asio_headers INTERFACE "${asio_SOURCE_DIR}/asio/include")
target_compile_definitions(asio_headers INTERFACE ASIO_STANDALONE)
if(WIN32)
    target_compile_definitions(asio_headers INTERFACE _WIN32_WINNT=0x0A00)
    target_link_libraries(asio_headers INTERFACE ws2_32 mswsock)
endif()

add_library(wz src/shared/wz/WzReader.cpp src/shared/wz/WzArchive.cpp)
target_compile_features(wz PUBLIC cxx_std_20)
target_include_directories(wz PUBLIC src/shared)
target_link_libraries(wz PRIVATE ZLIB::ZLIB)

function(enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endif()
endfunction()
enable_warnings(wz)

add_library(field_simulation src/shared/physics/Field.cpp src/shared/physics/ServerMovement.cpp)
target_link_libraries(field_simulation PUBLIC wz)
enable_warnings(field_simulation)

add_library(socket_transport src/shared/net/SocketTransport.cpp)
target_link_libraries(socket_transport PUBLIC field_simulation asio_headers)
enable_warnings(socket_transport)

add_library(v95_codec src/shared/net/V95Codec.cpp)
target_include_directories(v95_codec PUBLIC src/shared)
target_compile_features(v95_codec PUBLIC cxx_std_20)
enable_warnings(v95_codec)
add_library(v95_session src/shared/net/V95Session.cpp)
target_include_directories(v95_session PUBLIC src/shared)
target_link_libraries(v95_session PUBLIC v95_codec asio_headers)
target_compile_features(v95_session PUBLIC cxx_std_20)
enable_warnings(v95_session)
add_library(v95_field_decode src/shared/net/V95FieldDecode.cpp)
target_include_directories(v95_field_decode PUBLIC src/shared)
target_compile_features(v95_field_decode PUBLIC cxx_std_20)
enable_warnings(v95_field_decode)
add_library(v95_gateway src/shared/net/V95Gateway.cpp)
target_include_directories(v95_gateway PUBLIC src/shared)
target_link_libraries(v95_gateway PUBLIC v95_session v95_field_decode)
target_compile_features(v95_gateway PUBLIC cxx_std_20)
enable_warnings(v95_gateway)
add_executable(v95_login_probe tools/v95_login_probe.cpp)
target_link_libraries(v95_login_probe PRIVATE v95_gateway quest_catalog field_simulation)
enable_warnings(v95_login_probe)

add_library(world_camera src/client/WorldCamera.cpp)
target_include_directories(world_camera PUBLIC src/client)
target_link_libraries(world_camera PUBLIC field_simulation)
enable_warnings(world_camera)

add_library(mob_catalog src/server/MobCatalog.cpp)
target_include_directories(mob_catalog PUBLIC src/server)
target_link_libraries(mob_catalog PUBLIC field_simulation)
enable_warnings(mob_catalog)

add_library(mob_simulation src/server/MobLoop.cpp src/server/SkillCatalog.cpp)
target_include_directories(mob_simulation PUBLIC src/server)
target_link_libraries(mob_simulation PUBLIC mob_catalog field_simulation)
enable_warnings(mob_simulation)

option(MAPLE_BUILD_RUNTIME_SUPPORT "Build Raylib textures and SQLite persistence dependencies" OFF)
if(MAPLE_BUILD_RUNTIME_SUPPORT)
    find_package(raylib CONFIG QUIET)
    if(NOT TARGET raylib)
        set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(raylib URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz
            URL_HASH SHA256=aea98ecf5bc5c5e0b789a76de0083a21a70457050ea4cc2aec7566935f5e258e)
        FetchContent_MakeAvailable(raylib)
    endif()

    set(MAPLE_SQLITE_SOURCE_DIR "" CACHE PATH "Directory containing sqlite3.c and sqlite3.h")
    if(NOT MAPLE_SQLITE_SOURCE_DIR)
        FetchContent_Declare(sqlite_amalgamation URL https://www.sqlite.org/2025/sqlite-amalgamation-3500400.zip
            URL_HASH SHA256=1d3049dd0f830a025a53105fc79fd2ab9431aea99e137809d064d8ee8356b032)
        FetchContent_MakeAvailable(sqlite_amalgamation)
        set(MAPLE_SQLITE_SOURCE_DIR "${sqlite_amalgamation_SOURCE_DIR}")
    endif()
    find_package(Threads REQUIRED)
    add_library(maple_sqlite STATIC "${MAPLE_SQLITE_SOURCE_DIR}/sqlite3.c")
    target_include_directories(maple_sqlite PUBLIC "${MAPLE_SQLITE_SOURCE_DIR}")
    target_link_libraries(maple_sqlite PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
    if(UNIX)
        target_link_libraries(maple_sqlite PRIVATE m)
    endif()

    FetchContent_Declare(lua54 URL https://www.lua.org/ftp/lua-5.4.8.tar.gz
        URL_HASH SHA256=4f18ddae154e793e46eeab727c59ef1c0c0c2b744e7b94219710d76f530629ae)
    FetchContent_MakeAvailable(lua54)
    file(GLOB lua_sources CONFIGURE_DEPENDS "${lua54_SOURCE_DIR}/src/*.c")
    list(FILTER lua_sources EXCLUDE REGEX "/(lua|luac|onelua)\\.c$")
    add_library(lua54 STATIC ${lua_sources})
    target_include_directories(lua54 PUBLIC "${lua54_SOURCE_DIR}/src")
    if(UNIX)
        target_link_libraries(lua54 PRIVATE m ${CMAKE_DL_LIBS})
    endif()

    FetchContent_Declare(sol2
        GIT_REPOSITORY https://github.com/ThePhD/sol2.git
        GIT_TAG v3.3.1
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(sol2)

    add_library(starter_catalog src/server/StarterCatalog.cpp)
    target_include_directories(starter_catalog PUBLIC src/server)
    target_link_libraries(starter_catalog PUBLIC wz)
    enable_warnings(starter_catalog)

    add_library(client_config src/server/ServerConfig.cpp)
    target_include_directories(client_config PUBLIC src/server)
    target_compile_definitions(client_config PRIVATE OTONO_CONFIG_READ_ONLY=1)
    target_link_libraries(client_config PUBLIC field_simulation PRIVATE lua54)
    enable_warnings(client_config)

    add_library(save_game src/server/SaveGame.cpp src/server/ServerConfig.cpp)
    target_include_directories(save_game PUBLIC src/server)
    target_link_libraries(save_game PUBLIC field_simulation starter_catalog PRIVATE maple_sqlite lua54)
    if(WIN32)
        target_link_libraries(save_game PRIVATE bcrypt)
    else()
        find_package(OpenSSL REQUIRED COMPONENTS Crypto)
        target_link_libraries(save_game PRIVATE OpenSSL::Crypto)
    endif()
    enable_warnings(save_game)

    add_library(quest_catalog src/shared/quest/QuestCatalog.cpp)
    target_include_directories(quest_catalog PUBLIC src/shared)
    target_link_libraries(quest_catalog PUBLIC wz)
    enable_warnings(quest_catalog)

    add_library(quest_engine src/server/quest/QuestEngine.cpp)
    target_include_directories(quest_engine PUBLIC src/server src/shared)
    target_link_libraries(quest_engine PUBLIC quest_catalog save_game)
    enable_warnings(quest_engine)

    add_library(gameplay_scripting src/server/scripting/GameplayScript.cpp)
    target_include_directories(gameplay_scripting PUBLIC src/server src/shared)
    target_link_libraries(gameplay_scripting PUBLIC field_simulation PRIVATE lua54 sol2::sol2)
    enable_warnings(gameplay_scripting)

    set(otono_client_sources
        src/client/main.cpp src/client/ServerFieldLoop.cpp src/client/MapRenderer.cpp
        src/client/CharacterRenderer.cpp src/client/MobRenderer.cpp src/client/NpcRenderer.cpp
        src/client/DropRenderer.cpp src/client/StatusHud.cpp src/client/EntryFlow.cpp
        src/client/TitleScreen.cpp src/client/WorldSelect.cpp
        src/client/FieldAudio.cpp src/client/FieldCursor.cpp src/client/KeyConfig.cpp
        src/client/FieldOverlays.cpp src/client/PopupWindows.cpp src/client/DialogueWindow.cpp
        src/client/ItemCatalog.cpp src/client/PortalRenderer.cpp src/client/QuestMarkerRenderer.cpp
        src/server/FieldGuide.cpp)
    add_executable(foothold_explorer ${otono_client_sources})
    set_target_properties(foothold_explorer PROPERTIES OUTPUT_NAME Otono)
    target_compile_definitions(foothold_explorer PRIVATE OTONO_PRODUCTION_CLIENT=1)
    target_link_libraries(foothold_explorer PRIVATE starter_catalog client_config mob_catalog world_camera quest_catalog v95_gateway raylib)
    enable_warnings(foothold_explorer)

    if(BUILD_TESTING)
        add_executable(otono_test_harness ${otono_client_sources} src/client/UiHarness.cpp)
        set_target_properties(otono_test_harness PROPERTIES OUTPUT_NAME OtonoTestHarness)
        target_link_libraries(otono_test_harness PRIVATE save_game mob_catalog mob_simulation world_camera gameplay_scripting quest_engine quest_catalog v95_gateway raylib)
        enable_warnings(otono_test_harness)
    endif()
endif()

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
