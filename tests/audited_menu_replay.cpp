#include "EntryFlow.hpp"
#include "FieldAudio.hpp"
#include "FieldCursor.hpp"

#include <algorithm>
#include <cstring>
#include <exception>
#include <functional>
#include <iostream>
#include <string_view>
#include <vector>

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) throw wz::Error(message);
}

struct Frame {
    Vector2 pointer;
    bool down{};
    int key{};
    std::string_view text{};
    double seconds{0.05};
    std::function<void(const Image&)> inspect{};
};

std::vector<Frame> script;
std::size_t nextFrame{}, nextChar{};
double clockSeconds{};
RenderTexture2D surface{};
std::exception_ptr frameError;
const Frame& current() { return script.at(nextFrame - 1); }

void click(Vector2 point) {
    script.push_back({point, true});
    script.push_back({point});
}

// Compare opaque archive pixels at the audited screen position. Translucent
// edges can legitimately vary with the animated map behind a widget.
void expectSprite(const Image& frame, const wz::WzImage& image, const std::string& path,
                  Vector2 anchor, int maxWidth = 800, int maxHeight = 600, int minX = 0) {
    const auto* node = image.find(path);
    require(node && node->child("origin"), "Missing archived sprite " + path);
    const auto& canvas = std::get<wz::Canvas>(node->value);
    const auto origin = std::get<wz::Vector2D>(node->child("origin")->value);
    const int left = static_cast<int>(anchor.x) - origin.x, top = static_cast<int>(anchor.y) - origin.y;
    const auto pixels = canvas.rgba();
    int compared = 0;
    for (int y = 0; y < std::min(canvas.height, maxHeight); ++y) {
        for (int x = minX; x < std::min(canvas.width, maxWidth); ++x) {
            const auto* expected = pixels.data() + (y * canvas.width + x) * 4;
            if (expected[3] != 255 || left + x < 0 || left + x >= frame.width ||
                top + y < 0 || top + y >= frame.height) continue;
            const auto actual = GetImageColor(frame, left + x, top + y);
            if (std::memcmp(&actual, expected, 3) != 0) throw wz::Error("Unexpected pixels for " + path);
            ++compared;
        }
    }
    require(compared > 0, "Empty comparison for " + path);
}

void expectAtTopLeft(const Image& frame, const wz::WzImage& image, const char* path, int x, int y, int maxWidth = 800) {
    const auto* origin = image.find(std::string(path) + "/origin");
    require(origin != nullptr, path);
    const auto point = std::get<wz::Vector2D>(origin->value);
    expectSprite(frame, image, path, {static_cast<float>(x + point.x), static_cast<float>(y + point.y)}, maxWidth);
}

std::vector<int> region(const Image& frame, int left, int top, int width, int height) {
    std::vector<int> pixels;
    for (int y = top; y < top + height; ++y)
        for (int x = left; x < left + width; ++x)
            pixels.push_back(ColorToInt(GetImageColor(frame, x, y)));
    return pixels;
}

void replay(const std::filesystem::path& assets, bool useMove) {
    const wz::WzArchive maps(assets / "Map.wz", 95), ui(assets / "UI.wz", 95);
    const auto basic = ui.loadImage("Basic.img"), login = ui.loadImage("Login.img");
    archive::SaveGame save(":memory:");
    require(save.registerAccount("Reader", "fives"), "Could not seed the replay account");
    const auto profile = save.authenticate("Reader", "fives").value();
    const auto look = archive::StarterCatalog(assets / "Etc.wz").defaults();
    require(save.createCharacter(profile, "WorldZero", look, 0), "Could not seed world zero");
    archive::EntryFlow entry(save, assets, maps, {}, 8484, true);
    const archive::FieldCursor cursor(assets / "UI.wz");
    archive::FieldAudio audio(assets / "Sound.wz", false);

    constexpr Vector2 away{735, 470}, loginButton{480, 300}, password{308, 319};
    constexpr std::array<Vector2, 7> loginControls{{
        loginButton, {315, 340}, {395, 340}, {467, 340}, {325, 365}, {396, 365}, {467, 365}
    }};
    script.push_back({away});
    script.back().inspect = [=](const Image&) {
        std::array<bool, loginControls.size()> found{};
        for (const auto control : loginControls) {
            const auto target = archive::TitleScreen::hoverTarget(control, {});
            require(target && *target < found.size() && !found[*target],
                "Login controls must have distinct hover targets");
            found[*target] = true;
        }
        require(!archive::TitleScreen::hoverTarget(away, {}) &&
                !archive::TitleScreen::hoverTarget(password, {}), "Non-button areas reacted to hover");
    };

    constexpr Vector2 world{160, 56}, channel{346, 291}, move{511, 244};
    const auto expectCursor = [&](const char* path) {
        script.back().inspect = [&, path](const Image& frame) {
            expectSprite(frame, basic, path, current().pointer);
        };
    };
    script.push_back({away});
    script.back().inspect = [&](const Image& frame) {
        require(GetScreenWidth() == 800 && GetScreenHeight() == 600 && !IsWindowState(FLAG_WINDOW_RESIZABLE),
            "Login did not lock the live client at 800x600");
        expectAtTopLeft(frame, login, "Title/PW", 291, 306);
        expectAtTopLeft(frame, login, "Title/BtLogin/normal/0", 458, 280);
    };
    click(password);
    script.back().inspect = [&](const Image& frame) { expectAtTopLeft(frame, login, "Title/ID", 291, 280); };
    script.push_back({loginButton});
    expectCursor("Cursor/1/0");
    script.push_back({.pointer = loginButton, .seconds = 0.55});
    expectCursor("Cursor/1/1");
    // An inert Website press stays on login and uses the push pose until release.
    script.push_back({{396, 365}, true});
    expectCursor("Cursor/12/0");
    script.push_back({{396, 365}});
    expectCursor("Cursor/1/0");
    click({305, 292});
    script.back().text = "Reader";
    click(password);
    expectCursor("Cursor/0/0");
    script.back().text = "fives";
    click({315, 340}); // Save loginID
    if (useMove) click(loginButton);
    else script.push_back({away, false, KEY_ENTER});

    script.push_back({away});
    script.back().inspect = [&](const Image& frame) {
        require(GetScreenWidth() == 800 && GetScreenHeight() == 600 && !IsWindowState(FLAG_WINDOW_RESIZABLE),
            "World selection lost the fixed viewport");
        require(save.savedLogin() == "Reader", "Login did not remember the ID");
        for (int id = 0; id < 16; ++id) {
            const Vector2 anchor{123.0f + 96 * (id % 6), 45.0f + 26 * (id / 6)};
            expectSprite(frame, login, "WorldSelect/BtWorld/" + std::to_string(id) + "/normal/0", anchor);
        }
    };
    for (int id = 1; id < 16; ++id) {
        const Vector2 anchor{123.0f + 96 * (id % 6), 45.0f + 26 * (id / 6)};
        const Vector2 tile{anchor.x + 66, anchor.y + 12};
        click(tile);
        click(tile);
        script.back().inspect = [&, id, anchor](const Image& frame) {
            expectSprite(frame, login, "WorldSelect/BtWorld/" + std::to_string(id) + "/mouseOver/0", anchor, 55);
            expectSprite(frame, basic, "Cursor/0/0", current().pointer);
            // Opening any channel panel would also start the world-zero logo pulse.
            expectSprite(frame, login, "WorldSelect/BtWorld/0/normal/0", {123, 45});
        };
    }
    click(world);
    expectCursor("Cursor/0/0");
    script.push_back({world, true});
    expectCursor("Cursor/12/0");
    script.push_back({world});
    expectCursor("Cursor/1/0");
    click(move); // Disabled before a channel has been selected.

    std::vector<int> logo, hover, selected;
    const auto logoPixels = [](const Image& im) { return region(im, 126, 47, 19, 19); };
    const auto markerPixels = [](const Image& im) { return region(im, 305, 278, 66, 27); };
    script.push_back({channel});
    script.back().inspect = [&](const Image& frame) {
        require(GetScreenWidth() == 800 && GetScreenHeight() == 600 && !IsWindowState(FLAG_WINDOW_RESIZABLE),
            "Channels lost the fixed viewport");
        expectSprite(frame, basic, "Cursor/0/0", channel);
        logo = logoPixels(frame);
        hover = markerPixels(frame);
    };
    script.push_back({.pointer = channel, .seconds = 0.35});
    script.back().inspect = [&](const Image& frame) {
        require(logo != logoPixels(frame), "The opened world logo did not pulse");
        require(hover == markerPixels(frame), "An unselected channel animated on hover");
    };
    script.push_back({channel, true});
    expectCursor("Cursor/12/0");
    script.push_back({channel});
    script.back().inspect = [&](const Image& frame) {
        expectSprite(frame, basic, "Cursor/0/0", channel);
        selected = markerPixels(frame);
        require(selected != hover, "A single click did not select the channel");
    };
    script.push_back({.pointer = channel, .seconds = 0.21});
    script.back().inspect = [&](const Image& frame) {
        expectSprite(frame, login, "WorldSelect/channel/1/normal", {308, 281}, 30);
        require(selected != markerPixels(frame), "The selected channel marker did not animate");
    };
    click(useMove ? move : channel); // The second channel release is within the double-click interval.
    script.push_back({away});
    script.back().inspect = [&](const Image&) {
        require(entry.selected().name == "WorldZero" && GetScreenWidth() == 800 &&
            GetScreenHeight() == 600 && !IsWindowState(FLAG_WINDOW_RESIZABLE),
            "Channel confirmation did not open character selection for world zero");
    };
    script.push_back({away, false, KEY_TAB});
    script.back().inspect = [&](const Image& frame) {
        expectSprite(frame, login, "CharSelect/BtSelect/keyFocused/0", {632, 149});
    };
    script.push_back({away, false, KEY_DOWN});
    script.back().inspect = [&](const Image& frame) {
        expectSprite(frame, login, "CharSelect/BtNew/keyFocused/0", {632, 191});
    };
    script.push_back({away, false, KEY_DOWN});
    script.back().inspect = [&](const Image& frame) {
        expectSprite(frame, login, "CharSelect/BtDelete/keyFocused/0", {632, 232});
    };
    script.push_back({away, false, KEY_ENTER});
    script.back().inspect = [&](const Image& frame) {
        expectSprite(frame, login, "Common/SoftKey/BtCancel/normal/0", {401, 420});
        require(save.characters(profile).size() == 1, "Opening PIC verification modified the save");
    };
    script.push_back({away, false, KEY_ESCAPE}); // PIC Cancel returns to the unchanged roster.
    script.push_back({away, false, KEY_UP});
    script.push_back({{770, 545}, false, KEY_ENTER});
    script.back().inspect = [&](const Image& frame) {
        expectSprite(frame, login, "RaceSelect/BtResistance/normal/0", {45, 44}, 800, 224);
        expectAtTopLeft(frame, login, "Common/step/3", 42, -4);
        expectSprite(frame, login, "RaceSelect/BtDual/normal/0", {405, 44});
        expectSprite(frame, login, "RaceSelect/BtNormal/keyFocused/0", {580, 44});
        expectSprite(frame, login, "RaceSelect/BtKnight/normal/0", {45, 296}, 800, 600, 50);
        expectSprite(frame, login, "RaceSelect/BtAran/normal/0", {284, 296});
        expectSprite(frame, login, "RaceSelect/BtEvan/normal/0", {524, 296});
    };
    constexpr Vector2 resistanceEdge{386, 250};
    script.push_back({resistanceEdge});
    script.back().inspect = [&](const Image& frame) {
        expectSprite(frame, login, "RaceSelect/BtResistance/mouseOver/0", {45, 44}, 250, 224);
    };
    click(resistanceEdge);
    script[script.size() - 2].inspect = [&](const Image& frame) {
        expectSprite(frame, login, "RaceSelect/BtResistance/pressed/0", {45, 44}, 250, 224);
    };
    script.back().inspect = [&](const Image& frame) {
        expectAtTopLeft(frame, login, "RaceSelect/confirm/BtOK/normal/0", 345, 281);
    };
    click({443, 292}); // Cancel stays on the picker.
    click(resistanceEdge);
    click({370, 292}); // Confirm opens the creation screen.
    script.back().inspect = [&](const Image& frame) {
        expectAtTopLeft(frame, login, "NewCharResistance/charName", 470, 92, 8);
    };
    script.push_back({.pointer = away, .text = "Bad!"});
    script.push_back({away, false, KEY_ENTER});
    script.back().inspect = [&](const Image& frame) {
        expectAtTopLeft(frame, login, "NewCharResistance/charSet", 470, 92, 8);
    };
    script.push_back({away, false, KEY_ENTER});
    script.back().inspect = [&](const Image&) {
        require(save.characters(profile).size() == 1, "Invalid character name was saved");
    };
    script.push_back({away, false, KEY_ESCAPE}); // Appearance Cancel returns to the preserved name.
    for (int i = 0; i < 4; ++i) script.push_back({away, false, KEY_BACKSPACE});
    script.push_back({.pointer = away, .text = "AuditFemale"});
    script.push_back({away, false, KEY_ENTER});
    script.push_back({away, false, KEY_UP}); // Wrap from Face to Gender.
    script.push_back({away, false, KEY_RIGHT});
    script.push_back({away, false, KEY_ENTER});
    script.back().inspect = [&](const Image& frame) {
        const auto characters = save.characters(profile);
        require(characters.size() == 2 && characters.back().name == "AuditFemale",
            "Valid female character was not added to the roster");
        require(characters.back().look != look, "Gender selection did not change the saved appearance");
        expectAtTopLeft(frame, login, "Common/step/2", 42, -4);
    };
    click({254, 340});
    script.back().inspect = [&](const Image&) {
        require(entry.selected().name == "WorldZero", "Could not switch to the first saved character");
    };
    click({382, 340});
    script.back().inspect = [&](const Image&) {
        require(entry.selected().name == "AuditFemale", "Could not switch back to the created character");
    };
    click({42, 281}); // Roster View All Characters stays inert.
    script.back().inspect = [&](const Image& frame) {
        expectAtTopLeft(frame, login, "Common/step/2", 42, -4);
    };
    click({42, 555}); // Roster Back returns to channels.
    script.back().inspect = [&](const Image& frame) {
        expectSprite(frame, login, "WorldSelect/channel/1/normal", {308, 281}, 30);
    };
    click({42, 281}); // View All Characters
    click({42, 555}); // Back
    click({395, 340}); // Find loginID
    click({467, 340}); // Find P/W
    script.push_back({loginButton});
    expectCursor("Cursor/1/0");
    script.push_back({{467, 365}, true}); // Exit closes before another draw.
    script.back().inspect = [](const Image&) { throw wz::Error("Exit left the login screen running"); };
    const bool enteredGame = entry.run(audio, cursor);
    if (frameError) std::rethrow_exception(frameError);
    require(!enteredGame && nextFrame == script.size(), "Entry loop left the replay early");
}

} // namespace

// Only the test target substitutes these Raylib calls. The real entry loop,
// hit tests, SQLite operations, WZ textures and rendering all run normally.
extern "C" {
bool ReplayWindowShouldClose() {
    if (frameError || nextFrame == script.size()) return true;
    ++nextFrame;
    nextChar = 0;
    clockSeconds += current().seconds;
    return false;
}
double ReplayGetTime() { return clockSeconds; }
Vector2 ReplayGetMousePosition() { return current().pointer; }
bool ReplayIsCursorOnScreen() { return true; }
bool ReplayIsMouseButtonDown(int button) { return button == MOUSE_BUTTON_LEFT && current().down; }
bool ReplayIsMouseButtonPressed(int button) {
    return ReplayIsMouseButtonDown(button) && (nextFrame == 1 || !script[nextFrame - 2].down);
}
bool ReplayIsMouseButtonReleased(int button) {
    return button == MOUSE_BUTTON_LEFT && !current().down && nextFrame > 1 && script[nextFrame - 2].down;
}
bool ReplayIsKeyPressed(int key) { return key != KEY_NULL && key == current().key; }
int ReplayGetCharPressed() {
    return nextChar < current().text.size() ? current().text[nextChar++] : 0;
}
void ReplayBeginDrawing() {
    BeginDrawing();
    BeginTextureMode(surface);
}
void ReplayEndDrawing() {
    EndTextureMode();
    EndDrawing();
    if (!current().inspect) return;
    auto image = LoadImageFromTexture(surface.texture);
    try {
        require(image.data != nullptr, "Failed to read the rendered menu");
        ImageFlipVertical(&image);
        current().inspect(image);
    } catch (...) {
        frameError = std::current_exception();
    }
    UnloadImage(image);
}
}

int main(int argc, char** argv) {
    if (argc != 3) return 1;
    SetConfigFlags(FLAG_WINDOW_HIDDEN | FLAG_WINDOW_RESIZABLE);
    InitWindow(960, 720, "Audited menu replay");
    surface = LoadRenderTexture(800, 600);
    int result = 0;
    try {
        require(surface.id != 0, "Could not create test render target");
        replay(argv[1], std::string_view(argv[2]) == "move_button");
    } catch (const std::exception& error) {
        std::cerr << "Menu replay frame " << nextFrame << ": " << error.what() << '\n';
        result = 1;
    }
    UnloadRenderTexture(surface);
    CloseWindow();
    return result;
}
