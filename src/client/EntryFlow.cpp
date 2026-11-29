#include "EntryFlow.hpp"
#include "EntryViewport.hpp"
#include "ServerConfig.hpp"
#include "FieldAudio.hpp"
#include "FieldCursor.hpp"

#include <algorithm>
#include <iterator>

namespace archive {
namespace {

constexpr Color background{16, 25, 36, 255};
constexpr Rectangle entryButton{625, 143, 115, 42};
constexpr Rectangle createButton{625, 187, 115, 42};
constexpr Rectangle deleteButton{625, 232, 115, 43};
constexpr Vector2 softKeyAt{332, 187};
constexpr Rectangle softKeyOk{344, 420, 57, 33};
constexpr Rectangle softKeyCancel{401, 420, 57, 33};
constexpr Rectangle deleteNoticeOk{346, 342, 50, 23};
constexpr Rectangle deleteNoticeCancel{405, 342, 50, 23};
constexpr std::array rosterActions{entryButton, createButton, deleteButton};
constexpr double rosterRevealSeconds = 0.28;
constexpr float rosterFeet = 369;
// Keep persisted family indices stable. The default family uses the general starter card.
constexpr std::array<const char*, characterFamilies.size()> familyCardPaths{
    "BtNormal", "BtResistance", "BtDual", "BtKnight", "BtAran", "BtEvan"
};
// Native 800x600 reference anchors, indexed by the saved family ID.
constexpr std::array<Vector2, characterFamilies.size()> familyCardAnchors{{
    {580, 44}, {45, 44}, {405, 44}, {45, 296}, {284, 296}, {524, 296}
}};
constexpr std::array<const char*, characterFamilies.size()> familyStandPaths{
    "adventure", "resistance", nullptr, "knight", "aran", "evan"
};
constexpr Rectangle confirmFamily{345, 281, 50, 23};
constexpr Rectangle cancelFamily{418, 281, 50, 23};
constexpr Rectangle rosterBack{0, 546, 88, 35};
constexpr Rectangle rosterViewAll{0, 272, 88, 35};
constexpr Rectangle previewArtwork{0, 0, 800, 600};
struct CreationLayout {
    const char* artwork;
    const char* maleCatalog;
    const char* femaleCatalog;
    float cameraY;
    Vector2 panel, row, arrows, nameText, accept, cancel, nameAccept, nameCancel;
    bool outfit{};
};
constexpr CreationLayout explorer{
    "NewChar", "Info/CharMale", "Info/CharFemale", -3008, {481, 95}, {492, 197}, {549, 680}, {516, 204},
    {516, 424}, {592, 425}, {508, 273}, {582, 273}
};
constexpr std::array<CreationLayout, characterFamilies.size()> creationLayouts{{
    explorer,
    {"NewCharResistance", "ResistanceCharMale", "ResistanceCharFemale", -4808, {470, 92}, {484, 193}, {542, 675}, {516, 204},
        {523, 417}, {599, 417}, {517, 270}, {592, 270}, true},
    explorer,
    {"NewCharKnight", "PremiumCharMale", "PremiumCharFemale", -2408, {481, 95}, {493, 205}, {552, 683}, {516, 204},
        {526, 425}, {598, 425}, {512, 276}, {585, 276}},
    {"NewCharAran", "OrientCharMale", "OrientCharFemale", -4208, {481, 95}, {510, 178}, {569, 708}, {516, 195},
        {540, 360}, {615, 360}, {515, 232}, {589, 232}},
    {"NewCharEvan", "EvanCharMale", "EvanCharFemale", -3608, {481, 95}, {492, 197}, {549, 680}, {516, 204},
        {516, 424}, {592, 425}, {508, 273}, {582, 273}}
}};
constexpr std::size_t creationGender = starterLabels.size();
constexpr std::size_t creationControlCount = starterLabels.size() + 1;

std::size_t creationRowIndex(const CreationLayout& form, std::size_t group) {
    return form.outfit && group > 5 ? group - 1 : group;
}

float creationRowY(const CreationLayout& form, std::size_t group) {
    return form.row.y + static_cast<float>(creationRowIndex(form, group)) * 18;
}

Rectangle creationArrow(const CreationLayout& form, std::size_t group, bool right) {
    return {right ? form.arrows.y : form.arrows.x, creationRowY(form, group), 15, 16};
}

constexpr std::size_t visibleSlots = 3;

constexpr std::array<std::uint32_t, characterFamilies.size()> serverRaces{1, 0, 1, 2, 3, 4};
constexpr std::array<std::uint16_t, characterFamilies.size()> serverSubJobs{0, 0, 1, 0, 0, 0};

std::size_t serverFamily(const v95::Avatar& avatar) {
    if (avatar.job == 3000) return 1;
    if (avatar.subJob == 1) return 2;
    if (avatar.job == 1000) return 3;
    if (avatar.job == 2000) return 4;
    if (avatar.job == 2001) return 5;
    return 0;
}

Rectangle selectSlot(std::size_t slot) {
    return {192 + static_cast<float>(slot) * 128, 295, 124, 93};
}

Rectangle nativeButton(Vector2 at, Texture2D texture) {
    return {at.x, at.y, static_cast<float>(texture.width), static_cast<float>(texture.height)};
}


}

EntryFlow::EntryFlow(const std::filesystem::path& assets, const wz::WzArchive& maps,
                     std::string v95Host, std::uint16_t v95Port)
    : assets_(assets), catalog_(assets / "Etc.wz"), v95Host_(std::move(v95Host)),
      v95Port_(v95Port), title_(assets, maps), worlds_(assets, maps) {
    const auto stringsFile = assets / "String.wz";
    if (std::filesystem::exists(stringsFile)) {
        const wz::WzArchive strings(stringsFile, 95);
        if (strings.root().image("Eqp.img"))
            equipmentStrings_ = strings.loadImage("Eqp.img");
    }

    const auto file = assets / "UI.wz";
    const wz::WzArchive archive(file, 95);
    const auto login = archive.loadImage("Login.img");
    const auto load = [&](const std::string& path) {
        const auto* node = login.find(path);
        const auto* canvas = node ? std::get_if<wz::Canvas>(&node->value) : nullptr;
        if (!canvas) throw wz::Error("Missing entry artwork: " + path);
        ButtonFrame frame{cache_.load(path, *canvas)};
        if (const auto* origin = node->child("origin"))
            if (const auto* point = std::get_if<wz::Vector2D>(&origin->value))
                frame.origin = {static_cast<float>(point->x), static_cast<float>(point->y)};
        return frame;
    };
    const auto loadButton = [&](const std::string& root, Button& target) {
        constexpr std::array<const char*, 4> states{"normal", "mouseOver", "pressed", "disabled"};
        for (std::size_t i = 0; i < states.size(); ++i) {
            const auto path = root + "/" + states[i] + "/0";
            target[i] = load(path);
        }
    };
    for (std::size_t family = 0; family < creationArt_.size(); ++family) {
        auto& art = creationArt_[family];
        const std::string root = creationLayouts[family].artwork;
        art.settings = load(root + "/charSet");
        art.name = load(root + "/charName");
        for (std::size_t i = 0; i < art.rows.size(); ++i)
            art.rows[i] = load(root + "/avatarSel/" + std::to_string(i) + "/normal");
        if (creationLayouts[family].outfit) art.outfit = load(root + "/avatarSel/9/normal");
        loadButton(root + "/BtLeft", art.left);
        loadButton(root + "/BtRight", art.right);
        loadButton(root + "/BtYes", art.accept);
        loadButton(root + "/BtNo", art.cancel);
    }
    familyBackground_ = load("RaceSelect/backgrnd");
    familyStep_ = load("Common/step/3");
    familyPromptBackground_ = load("RaceSelect/confirm/backgrnd");
    loadButton("RaceSelect/confirm/BtOK", familyConfirm_);
    loadButton("RaceSelect/confirm/BtCancel", familyCancel_);
    constexpr std::array labelIds{0, 5, 4, 1, 2, 3};
    for (std::size_t i = 0; i < labelIds.size(); ++i)
        familyPromptLabels_[i] = load("RaceSelect/confirm/race/" + std::to_string(labelIds[i]));
    for (std::size_t i = 0; i < familyCards_.size(); ++i) {
        const auto path = std::string("RaceSelect/") + familyCardPaths[i];
        loadButton(path, familyCards_[i]);
        familyFocus_[i] = load(path + "/keyFocused/0");
        if (familyStandPaths[i])
            familyStands_[i] = load(std::string("CharSelect/") + familyStandPaths[i] + "/0");
    }
    constexpr std::string_view lightPath = "CharSelect/effect/1";
    const auto* light = login.find(lightPath);
    if (!light || light->children.empty()) throw wz::Error("Missing roster spotlight frames");
    double lightEnd = 0;
    for (std::size_t i = 0; i < light->children.size(); ++i) {
        const auto path = std::string(lightPath) + "/" + std::to_string(i);
        const auto* delay = login.find(path + "/delay");
        const auto* milliseconds = delay ? std::get_if<std::int64_t>(&delay->value) : nullptr;
        if (!milliseconds || *milliseconds <= 0) throw wz::Error("Missing roster spotlight delay: " + path);
        lightEnd += *milliseconds / 1000.0;
        rosterSpotlight_.push_back({load(path), lightEnd});
    }
    double scrollEnd = 0;
    for (std::size_t i = 0; i < rosterScroll_.size(); ++i) {
        const auto path = "CharSelect/scroll/0/" + std::to_string(i);
        rosterScroll_[i] = load(path);
        if (i == rosterScrollEnds_.size()) continue;
        const auto* delay = login.find(path + "/delay");
        const auto* milliseconds = delay ? std::get_if<std::int64_t>(&delay->value) : nullptr;
        if (!milliseconds || *milliseconds <= 0) throw wz::Error("Missing roster scroll delay: " + path);
        scrollEnd += *milliseconds / 1000.0;
        rosterScrollEnds_[i] = scrollEnd;
    }
    rosterStep_ = load("Common/step/2");
    rosterLocation_ = load("Common/selectWorld");
    rosterWorld_ = load("WorldSelect/BtWorld/" + std::to_string(WorldSelect::localWorldId) + "/normal/0");
    loadButton("Common/BtStart", rosterBack_);
    loadButton("ViewAllChar/BtVAC", rosterViewAll_);
    loadButton("CharSelect/BtSelect", startButton_);
    loadButton("CharSelect/BtNew", newButton_);
    loadButton("CharSelect/BtDelete", deleteButton_);
    softKeyBackground_ = load("Common/SoftKey/backgrnd");
    for (std::size_t digit = 0; digit < softKeyDigits_.size(); ++digit)
        loadButton("Common/SoftKey/BtNum/" + std::to_string(digit), softKeyDigits_[digit]);
    loadButton("Common/SoftKey/BtDel", softKeyDelete_);
    loadButton("Common/SoftKey/BtNext", softKeyNext_);
    loadButton("Common/SoftKey/BtOK", softKeyOk_);
    loadButton("Common/SoftKey/BtCancel", softKeyCancel_);
    deleteNotice_ = load("Notice/backgrnd/0");
    emptySlot_ = load("CharSelect/character/1/0");
    constexpr std::array actionNames{"BtSelect", "BtNew", "BtDelete"};
    for (std::size_t i = 0; i < actionNames.size(); ++i)
        actionLeaves_[i] = load(std::string("CharSelect/") + actionNames[i] + "/keyFocused/0");
}

#ifndef OTONO_PRODUCTION_CLIENT
EntryFlow::EntryFlow(SaveGame& save, const std::filesystem::path& assets, const wz::WzArchive& maps,
                     std::string v95Host, std::uint16_t v95Port, bool harnessMode)
    : EntryFlow(assets, maps, std::move(v95Host), v95Port) {
    harnessSave_ = &save;
    harnessMode_ = harnessMode;
    login_.id = save.savedLogin();
    login_.remember = !login_.id.empty();
}
#endif

std::string EntryFlow::optionName(std::size_t group) const {
    if (group == creationGender) return female_ ? "Female" : "Male";
    constexpr std::array<std::string_view, starterLabels.size()> categories{
        "Face", "Hair", "Hair", "Skin", "Coat", "Pants", "Shoes", "Weapon"
    };
    const auto& choices = creationCatalog().options(group);
    const auto ordinal = static_cast<std::size_t>(
        std::distance(choices.begin(), std::ranges::find(choices, draft_[group])));
    if (group == 2) {
        constexpr std::array names{"Black", "Brown", "Blond", "Orange"};
        if (ordinal < names.size()) return names[ordinal];
    }
    if (group == 3) {
        constexpr std::array names{"Dark", "Pale", "Light", "Tanned"};
        if (ordinal < names.size()) return names[ordinal];
    }
    // The hair color choice is the offset used by the preview's hair asset ID.
    const auto id = group == 1 || group == 2 ? draft_[1] + draft_[2] : draft_[group];
    if (equipmentStrings_) {
        const auto category = group == 4 && id / 10000 == 105 ? std::string_view("Longcoat") : categories[group];
        const auto path = "Eqp/" + std::string(category) + "/" + std::to_string(id) + "/name";
        const auto* node = equipmentStrings_->find(path);
        const auto* name = node ? std::get_if<std::string>(&node->value) : nullptr;
        if (name && !name->empty()) {
            if (group != 1) return *name;
            std::string style = *name;
            constexpr std::array<std::string_view, 5> colors{"Black ", "Brown ", "Blond ", "Blonde ", "Orange "};
            const auto prefix = std::ranges::find_if(colors, [&](std::string_view color) { return style.starts_with(color); });
            if (prefix != colors.end()) style.erase(0, prefix->size());
            if (!style.ends_with("Hair")) style += " Hair";
            return style;
        }
    }

    return "Option " + std::to_string(ordinal + 1);
}

const StarterCatalog& EntryFlow::creationCatalog() const {
    if (female_) return femaleCatalog_.value();
    return familyCatalog_ ? *familyCatalog_ : catalog_;
}

void EntryFlow::beginCreate() {
    state_ = AppState::characterCreate;
    const auto& layout = creationLayouts[family_];
    const auto root = std::string_view(layout.maleCatalog);
    familyCatalog_.reset();
    femaleCatalog_.reset();
    female_ = false;
    if (root != "Info/CharMale") familyCatalog_.emplace(assets_ / "Etc.wz", root);
    femaleCatalog_.emplace(assets_ / "Etc.wz", layout.femaleCatalog);
    draft_ = creationCatalog().defaults();
    enteringName_ = true;
    name_.clear();
    error_.clear();
    group_ = 0;
}

void EntryFlow::chooseFamily() {
    family_ = 0;
    familyPrompt_ = false;
    rosterAction_.reset();
    state_ = AppState::familySelect;
}

void EntryFlow::changeChoice(int direction) {
    if (group_ == creationGender) {
        female_ = !female_;
        draft_ = creationCatalog().defaults();
        return;
    }
    const auto& choices = creationCatalog().options(group_);
    if (choices.empty()) return;
    const auto found = std::find(choices.begin(), choices.end(), draft_[group_]);
    const auto index = static_cast<std::size_t>(found - choices.begin());
    const auto step = direction > 0 ? 1u : choices.size() - 1;
    draft_[group_] = choices[(index + step) % choices.size()];
}

void EntryFlow::enter() {
    switch (state_) {
    case AppState::titleLogin:
        if (!profile_) return;
        characters_.clear();
        selection_ = 0;
        worlds_.reset();
        state_ = AppState::worldSelect;
        break;
    case AppState::worldSelect:
        if (worlds_.advance()) {
            if (gateway_) {
                try {
                    characters_.clear();
                    for (const auto& avatar : gateway_->characters(WorldSelect::localWorldId, static_cast<std::uint8_t>(worlds_.channel().value_or(0)))) {
                        PlayerVitals vitals; vitals.level = avatar.level; vitals.hp = static_cast<int>(avatar.hp); vitals.maxHp = static_cast<int>(avatar.maxHp); vitals.mp = static_cast<int>(avatar.mp); vitals.maxMp = static_cast<int>(avatar.maxMp);
                        characters_.push_back({static_cast<std::int64_t>(avatar.id), avatar.name, avatar.look,
                            serverFamily(avatar), vitals});
                    }
                } catch (const std::exception& exception) {
                    login_.feedback = exception.what(); gateway_.reset(); profile_ = 0; state_ = AppState::titleLogin; break;
                }
#ifdef OTONO_PRODUCTION_CLIENT
            }
#else
            } else if (harnessMode_) characters_ = harnessSave_->characters(profile_, WorldSelect::localWorldId);
#endif
            else throw std::logic_error("Character roster requires a v95 server connection");
            rosterOpenedAt_ = GetTime();
            rosterPagePending_ = !characters_.empty();
            rosterAction_.reset();
            state_ = AppState::characterSelect;
        }
        break;
    case AppState::characterSelect:
        if (characters_.empty()) { if (!gateway_ && harnessMode_) chooseFamily(); }
        else if (gateway_) { entryPic_ = true; deleteStage_ = DeleteStage::pic; deletePic_.clear(); error_.clear(); }
        else if (harnessMode_) state_ = AppState::inGame;
        break;
    case AppState::familySelect:
        familyPrompt_ = false;
        beginCreate();
        break;
    case AppState::characterCreate:
        if (enteringName_) {
            if (!name_.empty()) {
                error_.clear();
                enteringName_ = false;
            }
        } else if (!creationCatalog().valid(draft_)) {
            error_ = "Starter choices are unavailable";
        } else if (gateway_) {
            try {
                const auto result = gateway_->createCharacter(name_, serverRaces.at(family_),
                    serverSubJobs.at(family_), draft_, female_ ? 1 : 0);
                if (result != 0) {
                    error_ = result == 30 ? "Choose an unused name with 4 to 13 letters or numbers" :
                        "The server could not create this character";
                    break;
                }
                const auto& avatar = gateway_->roster().back();
                PlayerVitals vitals; vitals.level = avatar.level; vitals.hp = static_cast<int>(avatar.hp);
                vitals.maxHp = static_cast<int>(avatar.maxHp); vitals.mp = static_cast<int>(avatar.mp);
                vitals.maxMp = static_cast<int>(avatar.maxMp);
                characters_.push_back({static_cast<std::int64_t>(avatar.id), avatar.name, avatar.look,
                    serverFamily(avatar), vitals});
                selection_ = characters_.size() - 1;
                rosterOpenedAt_ = GetTime(); rosterPagePending_ = true;
                state_ = AppState::characterSelect;
            } catch (const std::exception& exception) {
                error_ = exception.what();
            }
#ifdef OTONO_PRODUCTION_CLIENT
        }
#else
        } else if (harnessMode_ && !harnessSave_->createCharacter(profile_, name_, draft_, WorldSelect::localWorldId,
                                          family_, ServerConfig::load("config.lua", *harnessSave_).startingVitals)) {
            error_ = "Choose an unused name with up to 20 letters or numbers";
        } else if (harnessMode_) {
            characters_ = harnessSave_->characters(profile_, WorldSelect::localWorldId);
            selection_ = characters_.size() - 1;
            rosterOpenedAt_ = GetTime();
            rosterPagePending_ = true;
            state_ = AppState::characterSelect;
        }
#endif
        break;
    case AppState::inGame:
        break;
    }
}

Rectangle EntryFlow::buttonBounds(const Button& button, Rectangle area, std::size_t state) const {
    const auto& reference = button[0];
    const auto& frame = button[state];
    if (!frame.texture || !reference.texture) return {};
    const Vector2 center{area.x + area.width / 2, area.y + area.height / 2};
    const Vector2 nativeCenter{reference.texture->width / 2.0f - reference.origin.x,
        reference.texture->height / 2.0f - reference.origin.y};
    return EntryViewport::current().asset({-frame.origin.x, -frame.origin.y,
        static_cast<float>(frame.texture->width), static_cast<float>(frame.texture->height)}, center, nativeCenter);
}

void EntryFlow::drawButton(const Button& button, Rectangle area, bool enabled) const {
    const auto hit = buttonBounds(button, area);
    const auto hover = CheckCollisionPointRec(GetMousePosition(), hit);
    const auto down = hover && CheckCollisionPointRec(selectionPressed_, hit) && IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    const std::size_t state = !enabled ? 3 : down ? 2 : hover ? 1 : 0;
    if (const auto& texture = button[state].texture)
        EntryViewport::current().drawAsset(*texture, buttonBounds(button, area, state));
}

Rectangle EntryFlow::familyOption(std::size_t index, const ButtonFrame& frame) const {
    const auto anchor = familyCardAnchors[index];
    return {anchor.x - frame.origin.x, anchor.y - frame.origin.y,
        static_cast<float>(frame.texture->width), static_cast<float>(frame.texture->height)};
}

void EntryFlow::drawPreview(const StarterLook& look, const std::string& name, std::size_t slot,
                            bool selected, std::size_t family, std::optional<double> previewTime) const {
    auto& cachedLook = previewLooks_.at(slot);
    auto& renderer = previews_.at(slot);
    if (!cachedLook || *cachedLook != look) {
        renderer = std::make_unique<CharacterRenderer>(assets_, look);
        cachedLook = look;
    }
    if (renderer->partCount() == 0) return;
    const auto layout = EntryViewport::current();
    const auto box = selectSlot(slot);
    const Vector2 feet{box.x + box.width / 2, rosterFeet};
    auto anchor = layout.point(feet);
    if (state_ == AppState::characterCreate) {
        const auto area = layout.screen(previewArtwork);
        anchor = {area.x + area.width / 2, area.y + 340 * layout.scale};
    }
    const auto& stand = familyStands_.at(family);
    if (state_ == AppState::characterSelect && stand.texture) {
        layout.drawAsset(*stand.texture, layout.asset({-stand.origin.x, -stand.origin.y,
            static_cast<float>(stand.texture->width), static_cast<float>(stand.texture->height)}, feet));
    }
    const Camera2D camera{anchor, {}, 0, layout.scale};
    BeginMode2D(camera);
    Player model{};
    model.ground = 1;
    const bool roster = state_ == AppState::characterSelect;
    model.vx = roster && selected ? 1 : 0;
    const auto now = previewTime.value_or(GetTime());
    if (!renderer->draw(model, now, roster) && model.vx != 0) {
        model.vx = 0;
        renderer->draw(model, now, roster);
    }
    EndMode2D();
    if (!name.empty() && state_ != AppState::characterCreate) {
        const auto size = std::max(1, static_cast<int>(13 * layout.scale));
        const int x = static_cast<int>(anchor.x) - MeasureText(name.c_str(), size) / 2;
        const int y = static_cast<int>(anchor.y + 4 * layout.scale);
        DrawText(name.c_str(), x + 1, y + 1, size, BLACK);
        DrawText(name.c_str(), x, y, size, selected ? YELLOW : WHITE);
    }
}

std::optional<std::size_t> EntryFlow::familyHover(Vector2 pointer) const {
    const auto over = [&](const Button& button, Rectangle at) {
        return CheckCollisionPointRec(pointer, buttonBounds(button, at));
    };
    const auto count = familyCards_.size();
    if (familyPrompt_) {
        if (over(familyConfirm_, confirmFamily)) return count + 1;
        if (over(familyCancel_, cancelFamily)) return count + 2;
        return std::nullopt;
    }
    if (over(rosterBack_, rosterBack)) return count;
    const auto logical = EntryViewport::current().logical(pointer);
    for (std::size_t i = 0; i < count; ++i)
        if (CheckCollisionPointRec(logical, familyOption(i, familyCards_[i][0]))) return i;
    return std::nullopt;
}

bool EntryFlow::cursorHover(Vector2 pointer) const {
    if (state_ == AppState::titleLogin) return TitleScreen::cursorHover(pointer, login_);
    if (state_ == AppState::worldSelect) return worlds_.cursorHover(pointer);
    const auto over = [&](const Button& button, Rectangle area) {
        return CheckCollisionPointRec(pointer, buttonBounds(button, area));
    };
    if (state_ == AppState::familySelect) return familyHover(pointer).has_value();
    if (state_ == AppState::characterCreate) {
        const auto& form = creationLayouts[family_];
        const auto& art = creationArt_[family_];
        const auto accept = nativeButton(enteringName_ ? form.nameAccept : form.accept, *art.accept[0].texture);
        const auto cancel = nativeButton(enteringName_ ? form.nameCancel : form.cancel, *art.cancel[0].texture);
        if (over(rosterBack_, rosterBack) || over(art.cancel, cancel) || (!name_.empty() && over(art.accept, accept))) return true;
        if (!enteringName_) {
            for (std::size_t i = 0; i < creationControlCount; ++i) {
                if (form.outfit && i == 5) continue;
                if (over(art.left, creationArrow(form, i, false)) || over(art.right, creationArrow(form, i, true))) return true;
            }
        }
    } else if (state_ == AppState::characterSelect) {
        if (over(rosterBack_, rosterBack) || over(rosterViewAll_, rosterViewAll)) return true;
        if (over(newButton_, createButton) || (!characters_.empty() && over(startButton_, entryButton))) return true;
        const auto first = selection_ / visibleSlots * visibleSlots;
        const auto logical = EntryViewport::current().logical(pointer);
        for (std::size_t i = first; i < characters_.size() && i - first < visibleSlots; ++i)
            if (CheckCollisionPointRec(logical, selectSlot(i - first))) return true;
    }
    return false;
}

void EntryFlow::draw(const FieldCursor* cursor) const {
    BeginDrawing();
    drawContent();
    if (cursor) cursor->drawPointer(cursorHover(GetMousePosition()));
    EndDrawing();
}

void EntryFlow::drawContent(float transitionOpacity, std::optional<double> rosterTime) const {
    const auto entering = state_ == AppState::inGame;
    if (state_ == AppState::titleLogin) {
        title_.draw(GetTime());
        title_.drawForm(login_);
        return;
    }
    if (state_ == AppState::worldSelect) {
        worlds_.draw(GetMousePosition(), IsMouseButtonDown(MOUSE_BUTTON_LEFT), worldPressed_);
        return;
    }
    ClearBackground(background);
    const auto layout = EntryViewport::current();
    if (state_ == AppState::characterSelect || entering)
        worlds_.drawBackdrop(previewArtwork, {28, -1208}, 600, state_ == AppState::characterSelect, rosterTime);
    if (state_ == AppState::characterCreate) {
        worlds_.drawBackdrop(previewArtwork, {27, creationLayouts[family_].cameraY}, 600, true);
        drawPreview(draft_, name_, 0, true, family_);
    }

    if (state_ == AppState::familySelect) {
        worlds_.drawBackdrop(previewArtwork, {28, -1208}, 600, true, rosterTime, familyBackground_.texture.get());
        const auto drawSprite = [&](const ButtonFrame& sprite, Vector2 at) {
            layout.drawAsset(*sprite.texture, layout.asset({-sprite.origin.x, -sprite.origin.y,
                static_cast<float>(sprite.texture->width), static_cast<float>(sprite.texture->height)}, at));
        };
        drawSprite(familyStep_, {42, -4});
        const auto mouse = layout.logical(GetMousePosition());
        const auto pressed = layout.logical(selectionPressed_);
        for (std::size_t i = 0; i < familyCards_.size(); ++i) {
            const auto area = familyOption(i, familyCards_[i][0]);
            const auto hovered = !familyPrompt_ && CheckCollisionPointRec(mouse, area);
            const auto held = hovered && IsMouseButtonDown(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(pressed, area);
            const auto& card = held ? familyCards_[i][2] : hovered ? familyCards_[i][1] :
                i == family_ ? familyFocus_[i] : familyCards_[i][0];
            layout.drawAsset(*card.texture, layout.screen(familyOption(i, card)));
        }
        drawButton(rosterBack_, rosterBack, !familyPrompt_);
        drawButton(rosterViewAll_, rosterViewAll, false);
        if (familyPrompt_) {
            drawSprite(familyPromptBackground_, {303, 204});
            drawSprite(familyPromptLabels_[family_], {362, 213});
            drawButton(familyConfirm_, confirmFamily, true);
            drawButton(familyCancel_, cancelFamily, true);
        }
        return;
    }
    if (state_ == AppState::characterCreate) {
        const auto& form = creationLayouts[family_];
        const auto& art = creationArt_[family_];
        const auto sprite = [&](const ButtonFrame& frame, Vector2 at) {
            layout.drawAsset(*frame.texture, layout.asset({-frame.origin.x, -frame.origin.y,
                static_cast<float>(frame.texture->width), static_cast<float>(frame.texture->height)}, at));
        };
        sprite(familyStep_, {42, -4});
        drawButton(rosterBack_, rosterBack, true);
        drawButton(rosterViewAll_, rosterViewAll, false);
        sprite(enteringName_ ? art.name : art.settings, form.panel);
        if (enteringName_) {
            const auto ink = family_ == 1 ? DARKBROWN : RAYWHITE;
            layout.text(name_.c_str(), static_cast<int>(form.nameText.x), static_cast<int>(form.nameText.y), 13, ink);
        } else {
            for (std::size_t i = 0; i < creationControlCount; ++i) {
                if (form.outfit && i == 5) continue;
                const auto y = creationRowY(form, i);
                const auto& stripe = form.outfit && i == 4 ? art.outfit : art.rows[i];
                sprite(stripe, {form.row.x, y});
                drawButton(art.left, creationArrow(form, i, false), true);
                drawButton(art.right, creationArrow(form, i, true), true);
                const auto name = optionName(i);
                const auto position = layout.point({form.arrows.x + 18, y + 3});
                const auto available = (form.arrows.y - form.arrows.x - 18) * layout.scale;
                int size = std::max(1, static_cast<int>(12 * layout.scale));
                while (size > 1 && MeasureText(name.c_str(), size) > available) --size;
                DrawText(name.c_str(), static_cast<int>(position.x), static_cast<int>(position.y),
                    size, i == group_ ? MAROON : DARKBROWN);
            }
        }
        const auto accept = nativeButton(enteringName_ ? form.nameAccept : form.accept, *art.accept[0].texture);
        const auto cancel = nativeButton(enteringName_ ? form.nameCancel : form.cancel, *art.cancel[0].texture);
        drawButton(art.accept, accept, !name_.empty());
        drawButton(art.cancel, cancel, true);
        if (!error_.empty()) layout.text(error_.c_str(), 420, 517, 14, ORANGE);
    } else {
        if (state_ == AppState::characterSelect) {
            const auto draw = [&](const ButtonFrame& sprite, Vector2 at) {
                layout.drawAsset(*sprite.texture, layout.asset({-sprite.origin.x, -sprite.origin.y,
                    static_cast<float>(sprite.texture->width), static_cast<float>(sprite.texture->height)}, at));
            };
            draw(rosterStep_, {42, -4});
            if (const auto channel = worlds_.channel()) {
                draw(rosterLocation_, {707, 35});
                layout.texture(*rosterWorld_.texture, {715, 45, 47, 14}, WHITE);
                layout.text(std::to_string(*channel + 1).c_str(), 782, 50, 9, RAYWHITE);
            }
            drawButton(rosterBack_, rosterBack, true);
            drawButton(rosterViewAll_, rosterViewAll, true);
        }
        drawButton(startButton_, entryButton, !characters_.empty());
        drawButton(newButton_, createButton, true);
        if (!entering) {
            drawButton(deleteButton_, deleteButton, !characters_.empty());
            if (rosterAction_) {
                const std::array<const Button*, 3> buttons{&startButton_, &newButton_, &deleteButton_};
                const auto action = *rosterAction_;
                const auto button = buttonBounds(*buttons[action], rosterActions[action]);
                const auto at = layout.logical({button.x, button.y});
                const auto& leaf = actionLeaves_[action];
                layout.drawAsset(*leaf.texture, layout.asset({-leaf.origin.x, -leaf.origin.y,
                    static_cast<float>(leaf.texture->width), static_cast<float>(leaf.texture->height)}, at));
            }
            const auto first = selection_ / visibleSlots * visibleSlots;
            for (std::size_t slot = 0; slot < visibleSlots; ++slot) {
                if (first + slot < characters_.size()) continue;
                const auto area = selectSlot(slot);
                layout.drawAsset(*emptySlot_.texture, layout.asset({-emptySlot_.origin.x, -emptySlot_.origin.y,
                    static_cast<float>(emptySlot_.texture->width), static_cast<float>(emptySlot_.texture->height)},
                    {area.x + area.width / 2, rosterFeet}));
            }
        }
        if (characters_.empty()) layout.text("Create a character to continue.", 154, 123, 13, LIGHTGRAY);
        if (!characters_.empty()) {
            const auto first = selection_ / visibleSlots * visibleSlots;
            if (state_ == AppState::characterSelect) {
                const auto elapsed = rosterTime.value_or(GetTime() - rosterOpenedAt_);
                const auto found = std::ranges::upper_bound(rosterSpotlight_, elapsed, {}, &SpotlightFrame::end);
                // The selected beam is held between selections after its opening sequence.
                const auto& beam = (found == rosterSpotlight_.end() ? rosterSpotlight_.back() : *found).sprite;
                const auto slot = selectSlot(selection_ - first);
                const auto height = static_cast<float>(rosterSpotlight_.back().sprite.texture->height);
                const Vector2 at{slot.x + slot.width / 2, rosterFeet - height};
                const auto bounds = layout.asset({-beam.origin.x, -beam.origin.y,
                    static_cast<float>(beam.texture->width), static_cast<float>(beam.texture->height)}, at);
                layout.drawAsset(*beam.texture, bounds);
            }
            for (std::size_t i = first; i < characters_.size() && i - first < visibleSlots; ++i) {
                const auto& character = characters_[i];
                drawPreview(character.look, character.name, i - first, i == selection_, character.family, rosterTime);
            }
            if (!entering) {
                const auto& character = selected();
                const auto elapsed = rosterTime.value_or(GetTime() - rosterOpenedAt_) - rosterRevealSeconds;
                if (elapsed >= 0) {
                    const auto frame = static_cast<std::size_t>(
                        std::ranges::upper_bound(rosterScrollEnds_, elapsed) - rosterScrollEnds_.begin());
                    const auto& page = rosterScroll_[frame];
                    const auto slot = selectSlot(selection_ - first);
                    const Vector2 at{slot.x + (slot.width - page.texture->width) / 2, 87};
                    layout.drawAsset(*page.texture, layout.asset({-page.origin.x, -page.origin.y,
                        static_cast<float>(page.texture->width), static_cast<float>(page.texture->height)}, at));
                    if (frame == rosterScroll_.size() - 1) {
                        const auto x = static_cast<int>(at.x) + 22;
                        const auto y = static_cast<int>(at.y) + 28;
                        layout.text(character.name.c_str(), x, y, 15, DARKBROWN);
                        if (const auto& vitals = character.startingVitals) {
                            const auto level = "Starting level  " + std::to_string(vitals->level);
                            const auto health = "HP  " + std::to_string(vitals->maxHp);
                            const auto mana = "MP  " + std::to_string(vitals->maxMp);
                            layout.text(level.c_str(), x, y + 25, 13, DARKBROWN);
                            layout.text(health.c_str(), x, y + 45, 13, DARKBROWN);
                            layout.text(mana.c_str(), x, y + 65, 13, DARKBROWN);
                        }
                    }
                }
            }
        }
    }
    if (state_ == AppState::characterSelect && deleteStage_ != DeleteStage::none) {
        const auto sprite = [&](const ButtonFrame& frame, Vector2 at) {
            layout.drawAsset(*frame.texture, layout.asset({-frame.origin.x, -frame.origin.y,
                static_cast<float>(frame.texture->width), static_cast<float>(frame.texture->height)}, at));
        };
        if (deleteStage_ == DeleteStage::pic) {
            sprite(softKeyBackground_, softKeyAt);
            layout.text(entryPic_ && gateway_ &&
                    gateway_->secondaryPasswordMode() == archive::v95::SecondaryPasswordMode::initialize
                ? "CREATE YOUR PIC." : "ENTER YOUR PIC.", 349, 214, 10, DARKGRAY);
            layout.text(std::string(deletePic_.size(), '*').c_str(), 348, 233, 15, DARKGRAY);
            constexpr std::array<int, 10> order{2, 7, 5, 3, 6, 0, 9, 1, 4, 8};
            for (std::size_t position = 0; position < order.size(); ++position) {
                const Rectangle area{343.0f + static_cast<float>(position % 3) * 39.0f,
                    279.0f + static_cast<float>(position / 3) * 35.0f, 40, 35};
                drawButton(softKeyDigits_[order[position]], area, true);
            }
            drawButton(softKeyDelete_, {382, 384, 40, 35}, !deletePic_.empty());
            drawButton(softKeyNext_, {421, 384, 40, 35}, false);
            drawButton(softKeyOk_, softKeyOk, deletePic_.size() >= 6);
            drawButton(softKeyCancel_, softKeyCancel, true);
            if (!error_.empty()) layout.text(error_.c_str(), 397, 260, 11, DARKGRAY);
        } else {
            sprite(deleteNotice_, {278, 237});
            if (deleteStage_ == DeleteStage::warning) {
                layout.text("If you delete your character,", 296, 252, 12, DARKBROWN);
                layout.text("the Cash Items you own will be", 296, 267, 12, DARKBROWN);
                layout.text("deleted.", 296, 282, 12, DARKBROWN);
                layout.text("Do you still with to delete your", 296, 302, 12, DARKBROWN);
                layout.text("character?", 296, 317, 12, DARKBROWN);
                drawButton(familyConfirm_, deleteNoticeOk, true);
                drawButton(familyCancel_, deleteNoticeCancel, true);
            } else {
                layout.text("You have entered an incorrect PIC.", 296, 277, 14, DARKBROWN);
                layout.text("Please try again.", 296, 296, 14, DARKBROWN);
                drawButton(familyConfirm_, {375, 342, 50, 23}, true);
            }
        }
    }
    if (entering) {
        DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Fade(BLACK, transitionOpacity));
    }
}

#ifndef OTONO_PRODUCTION_CLIENT
void EntryFlow::prepareLoginFeedbackCapture(std::string_view scenario) {
    harnessMode_ = true;
    login_.id = "Explorer";
    const bool join = scenario != "title_login_error";
    login_.password = scenario == "title_register_error" ? "tiny" : "Example passphrase";
    if (!join && !harnessSave_->registerAccount(login_.id, "Another passphrase"))
        throw wz::Error("Could not prepare account for login capture");
    submitLogin(join);
    if (state_ != AppState::titleLogin || login_.feedback.empty())
        throw wz::Error("Expected login feedback for capture");
}
#endif

void EntryFlow::submitLogin(bool join) {
    if (login_.id.empty() || login_.password.empty()) {
        login_.feedback = "Enter a login ID and password.";
        return;
    }
    if (!v95Host_.empty()) {
        try {
            gateway_ = std::make_unique<v95::Gateway>(v95Host_, v95Port_);
            const auto result = gateway_->login(login_.id, login_.password);
            login_.password.clear();
            if (!result.success()) {
                login_.feedback = result.code == 5 ? "Account registered. Log in again." : "Server rejected this login (code " + std::to_string(result.code) + ").";
                gateway_.reset(); return;
            }
            (void)gateway_->worlds(); login_.feedback.clear(); profile_ = -1; enter(); return;
        } catch (const std::exception& exception) {
            gateway_.reset(); login_.password.clear(); login_.feedback = std::string("Server connection failed: ") + exception.what(); return;
        }
    }
#ifndef OTONO_PRODUCTION_CLIENT
    if (harnessMode_) {
        if (join) {
            if (harnessSave_->registerAccount(login_.id, login_.password)) {
                login_.password.clear(); login_.feedback = "Account created.";
            } else if (harnessSave_->accountExists(login_.id)) {
                login_.password.clear();
                login_.feedback = "Account already exists. Use its existing password to log in.";
            } else login_.feedback = "Invalid test account.";
            return;
        }
        const auto profile = harnessSave_->authenticate(login_.id, login_.password);
        login_.password.clear();
        if (!profile) { login_.feedback = "Invalid login ID or password."; return; }
        if (login_.remember) harnessSave_->saveLogin(login_.id); else harnessSave_->saveLogin("");
        login_.feedback.clear(); profile_ = *profile; enter(); return;
    }
#endif
    (void)join;
    login_.password.clear();
    login_.feedback = "Configure v95_host and v95_port to connect.";
}

bool EntryFlow::run(FieldAudio& audio, const FieldCursor& pointer) {
    audio.change(title_.music());
    SetExitKey(KEY_NULL);
    const int entryWidth = GetScreenWidth();
    const int entryHeight = GetScreenHeight();
    bool worldEntrySizeLocked = false;
    std::optional<std::size_t> previousHover;
    auto previousScreen = state_;
    while (!WindowShouldClose() && state_ != AppState::inGame) {
        const bool needsFixedSize = state_ == AppState::titleLogin || state_ == AppState::worldSelect ||
            state_ == AppState::characterSelect || state_ == AppState::familySelect ||
            state_ == AppState::characterCreate;
        if (needsFixedSize != worldEntrySizeLocked) {
            if (needsFixedSize) {
                ClearWindowState(FLAG_WINDOW_RESIZABLE);
                SetWindowSize(800, 600);
            } else {
                SetWindowState(FLAG_WINDOW_RESIZABLE);
                SetWindowSize(entryWidth, entryHeight);
            }
            worldEntrySizeLocked = needsFixedSize;
        }
        audio.update();
        if (state_ == AppState::characterSelect && rosterPagePending_ &&
            GetTime() - rosterOpenedAt_ >= rosterRevealSeconds) {
            audio.entry(EntrySound::rosterPage);
            rosterPagePending_ = false;
        }
        const auto clicked = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        const auto cursor = GetMousePosition();
        const auto logical = EntryViewport::current().logical(cursor);
        std::optional<std::size_t> hover;
        if (IsCursorOnScreen()) {
            if (state_ == AppState::titleLogin) hover = TitleScreen::hoverTarget(cursor, login_);
            else if (state_ == AppState::familySelect) hover = familyHover(cursor);
            else if (cursorHover(cursor)) hover = 0;
        }
        if (hover && (hover != previousHover || previousScreen != state_)) audio.entry(EntrySound::hover);
        previousHover = hover;
        previousScreen = state_;
        if (state_ == AppState::characterSelect && deleteStage_ != DeleteStage::none) {
            const auto over = [&](Rectangle area) { return CheckCollisionPointRec(logical, area); };
            if (deleteStage_ == DeleteStage::pic) {
                constexpr std::array<int, 10> order{2, 7, 5, 3, 6, 0, 9, 1, 4, 8};
                if (clicked) {
                    for (std::size_t position = 0; position < order.size(); ++position) {
                        const Rectangle area{343.0f + static_cast<float>(position % 3) * 39.0f,
                            279.0f + static_cast<float>(position / 3) * 35.0f, 40, 35};
                        if (over(area) && deletePic_.size() < 16)
                            deletePic_.push_back(static_cast<char>('0' + order[position]));
                    }
                    if (over({382, 384, 40, 35}) && !deletePic_.empty()) deletePic_.pop_back();
                    if (over(softKeyCancel)) {
                        deleteStage_ = DeleteStage::none;
                        entryPic_ = false;
                        deletePic_.clear();
                        error_.clear();
                    } else if (over(softKeyOk)) {
                        if (deletePic_.size() < 6) error_ = "The PIC needs to be at least 6 characters long.";
                        else if (entryPic_) {
                            try { if (gateway_->migrate(selection_, deletePic_)) { deleteStage_ = DeleteStage::none; entryPic_ = false; state_ = AppState::inGame; } else deleteStage_ = DeleteStage::error; }
                            catch (const std::exception& exception) { error_ = exception.what(); deleteStage_ = DeleteStage::error; }
                        } else {
                            error_.clear();
                            deleteStage_ = DeleteStage::warning;
                        }
                    }
                }
                for (int key = GetCharPressed(); key != 0; key = GetCharPressed())
                    if (key >= '0' && key <= '9' && deletePic_.size() < 16) deletePic_.push_back(static_cast<char>(key));
                if (IsKeyPressed(KEY_BACKSPACE) && !deletePic_.empty()) deletePic_.pop_back();
                if (IsKeyPressed(KEY_ESCAPE)) {
                    deleteStage_ = DeleteStage::none;
                    entryPic_ = false;
                    deletePic_.clear();
                    error_.clear();
                } else if (IsKeyPressed(KEY_ENTER)) {
                    if (deletePic_.size() < 6) error_ = "The PIC needs to be at least 6 characters long.";
                    else if (entryPic_) {
                        try { if (gateway_->migrate(selection_, deletePic_)) { deleteStage_ = DeleteStage::none; entryPic_ = false; state_ = AppState::inGame; } else deleteStage_ = DeleteStage::error; }
                        catch (const std::exception& exception) { error_ = exception.what(); deleteStage_ = DeleteStage::error; }
                    } else {
                        error_.clear();
                        deleteStage_ = DeleteStage::warning;
                    }
                }
            } else if (deleteStage_ == DeleteStage::warning) {
                if ((clicked && over(deleteNoticeCancel)) || IsKeyPressed(KEY_ESCAPE)) {
                    deleteStage_ = DeleteStage::none;
                    deletePic_.clear();
                } else if ((clicked && over(deleteNoticeOk)) || IsKeyPressed(KEY_ENTER)) {
                    bool deleted = false;
                    try {
                        if (gateway_) deleted = gateway_->deleteCharacter(selection_, deletePic_) == 0;
#ifndef OTONO_PRODUCTION_CLIENT
                        else if (harnessMode_) deleted = harnessSave_->deleteCharacter(profile_, selected().id, deletePic_);
#endif
                    } catch (const std::exception& exception) {
                        error_ = exception.what();
                    }
                    if (deleted) {
                        if (gateway_) characters_.erase(characters_.begin() + static_cast<std::ptrdiff_t>(selection_));
#ifndef OTONO_PRODUCTION_CLIENT
                        else characters_ = harnessSave_->characters(profile_, WorldSelect::localWorldId);
#endif
                        if (!characters_.empty()) selection_ = std::min(selection_, characters_.size() - 1);
                        else selection_ = 0;
                        deleteStage_ = DeleteStage::none;
                        deletePic_.clear();
                        rosterOpenedAt_ = GetTime();
                        rosterPagePending_ = !characters_.empty();
                    } else {
                        deleteStage_ = DeleteStage::error;
                    }
                }
            } else if ((clicked && over({375, 342, 50, 23})) || IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_ESCAPE)) {
                deleteStage_ = DeleteStage::none;
                entryPic_ = false;
                deletePic_.clear();
            }
        } else if (state_ == AppState::titleLogin && !login_.feedback.empty()) {
            const bool ok = clicked && CheckCollisionPointRec(logical, TitleScreen::okBox);
            if (ok || IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_ESCAPE)) {
                audio.entry(EntrySound::click);
                login_.feedback.clear();
            }
        } else if (IsKeyPressed(KEY_ESCAPE)) {
            if (state_ == AppState::characterCreate || state_ == AppState::characterSelect)
                audio.entry(EntrySound::transition);
            if (state_ == AppState::characterCreate) {
                if (enteringName_) state_ = AppState::familySelect;
                else enteringName_ = true;
            }
            else if (state_ == AppState::familySelect) {
                if (familyPrompt_) familyPrompt_ = false;
                else state_ = AppState::characterSelect;
            }
            else if (state_ == AppState::characterSelect) state_ = AppState::worldSelect;
            else if (state_ == AppState::worldSelect) {
                profile_ = 0;
                state_ = AppState::titleLogin;
            }
            else break;
        } else if (state_ == AppState::titleLogin) {
            const auto over = [&](Rectangle box) { return CheckCollisionPointRec(logical, box); };
            if ((clicked && hover) || IsKeyPressed(KEY_ENTER)) audio.entry(EntrySound::click);
            if (clicked && over(TitleScreen::exitBox)) break;
            if (clicked && over(TitleScreen::idBox)) login_.passwordFocus = false;
            if (clicked && over(TitleScreen::passwordBox)) login_.passwordFocus = true;
            if (IsKeyPressed(KEY_TAB)) login_.passwordFocus = !login_.passwordFocus;
            auto& input = login_.passwordFocus ? login_.password : login_.id;
            const std::size_t limit = login_.passwordFocus ? 64 : 24;
            for (int ch = GetCharPressed(); ch; ch = GetCharPressed())
                if (ch >= 32 && ch <= 126 && input.size() < limit) input.push_back(static_cast<char>(ch));
            if (IsKeyPressed(KEY_BACKSPACE) && !input.empty()) input.pop_back();
            if (clicked && over(TitleScreen::rememberBox)) {
                login_.remember = !login_.remember;
#ifndef OTONO_PRODUCTION_CLIENT
                if (!login_.remember && harnessSave_) harnessSave_->saveLogin("");
#endif
            }
            if (clicked && over(TitleScreen::joinBox)) {
                submitLogin(true);
            } else if (IsKeyPressed(KEY_ENTER) || (clicked && over(TitleScreen::loginBox))) {
                submitLogin();
                if (state_ == AppState::worldSelect) audio.entry(EntrySound::transition);
            }
        } else if (state_ == AppState::worldSelect) {
            const auto previousChannel = worlds_.channel();
            if (IsKeyPressed(KEY_LEFT)) worlds_.move(-1);
            if (IsKeyPressed(KEY_RIGHT)) worlds_.move(1);
            if (IsKeyPressed(KEY_UP)) worlds_.move(-5);
            if (IsKeyPressed(KEY_DOWN)) worlds_.move(5);
            if (worlds_.channel() != previousChannel) audio.entry(EntrySound::channel);
            if (clicked) worldPressed_ = cursor;
            const bool released = IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
            if (released && worlds_.backClicked(cursor, worldPressed_)) {
                audio.entry(EntrySound::click);
                profile_ = 0;
                state_ = AppState::titleLogin;
            } else {
                const auto result = released ? worlds_.click(cursor, worldPressed_, GetTime()) : WorldSelect::ClickResult{};
                if (result.selectedChannel) audio.entry(EntrySound::channel);
                else if (result.touchedWorld || result.confirm) audio.entry(EntrySound::click);
                if (result.confirm || IsKeyPressed(KEY_ENTER)) {
                    enter();
                    if (state_ == AppState::characterSelect) {
                        audio.entry(EntrySound::transition);
                        if (!characters_.empty()) audio.entry(EntrySound::character);
                    }
                }
            }
        } else if (state_ == AppState::familySelect) {
            const auto count = familyCards_.size();
            if (!familyPrompt_) {
                if (IsKeyPressed(KEY_UP)) family_ = (family_ + count - 1) % count;
                if (IsKeyPressed(KEY_DOWN)) family_ = (family_ + 1) % count;
            }
            if (clicked) selectionPressed_ = cursor;
            std::optional<std::size_t> activation;
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                const auto target = familyHover(cursor);
                if (target && target == familyHover(selectionPressed_)) activation = target;
                selectionPressed_ = {-1, -1};
            } else if (IsKeyPressed(KEY_ENTER)) {
                activation = familyPrompt_ ? count + 1 : family_;
            }
            if (activation) {
                audio.entry(EntrySound::click);
                if (*activation < count) {
                    family_ = *activation;
                    familyPrompt_ = true;
                } else if (*activation == count) {
                    state_ = AppState::characterSelect;
                } else if (*activation == count + 1) {
                    audio.entry(EntrySound::transition);
                    enter();
                } else {
                    familyPrompt_ = false;
                }
            }
        } else if (state_ == AppState::characterCreate) {
            if (clicked) selectionPressed_ = cursor;
            const auto releasedOver = [&](const Button& button, Rectangle area) {
                const auto hit = buttonBounds(button, area);
                return IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(cursor, hit) &&
                    CheckCollisionPointRec(selectionPressed_, hit);
            };
            const auto& form = creationLayouts[family_];
            const auto& art = creationArt_[family_];
            const auto accept = nativeButton(enteringName_ ? form.nameAccept : form.accept, *art.accept[0].texture);
            const auto cancel = nativeButton(enteringName_ ? form.nameCancel : form.cancel, *art.cancel[0].texture);
            if (enteringName_) {
                for (int key = GetCharPressed(); key != 0; key = GetCharPressed()) {
                    if (key >= 32 && key <= 126 && name_.size() < 20) name_.push_back(static_cast<char>(key));
                }
                if (IsKeyPressed(KEY_BACKSPACE) && !name_.empty()) name_.pop_back();
            } else {
                if (IsKeyPressed(KEY_UP)) {
                    group_ = (group_ + creationControlCount - 1) % creationControlCount;
                    if (form.outfit && group_ == 5) --group_;
                }
                if (IsKeyPressed(KEY_DOWN)) {
                    group_ = (group_ + 1) % creationControlCount;
                    if (form.outfit && group_ == 5) ++group_;
                }
                if (IsKeyPressed(KEY_LEFT)) {
                    changeChoice(-1);
                    audio.entry(EntrySound::click);
                }
                if (IsKeyPressed(KEY_RIGHT)) {
                    changeChoice(1);
                    audio.entry(EntrySound::click);
                }
                for (std::size_t i = 0; i < creationControlCount; ++i) {
                    if (form.outfit && i == 5) continue;
                    const bool left = releasedOver(art.left, creationArrow(form, i, false));
                    const bool right = releasedOver(art.right, creationArrow(form, i, true));
                    if (left || right) {
                        group_ = i;
                        changeChoice(left ? -1 : 1);
                        audio.entry(EntrySound::click);
                        break;
                    }
                }
            }
            if (releasedOver(rosterBack_, rosterBack) || releasedOver(art.cancel, cancel)) {
                audio.entry(EntrySound::click);
                audio.entry(EntrySound::transition);
                if (enteringName_ || releasedOver(rosterBack_, rosterBack)) state_ = AppState::familySelect;
                else enteringName_ = true;
            } else if (IsKeyPressed(KEY_ENTER) || (!name_.empty() && releasedOver(art.accept, accept))) {
                audio.entry(EntrySound::click);
                enter();
                if (state_ == AppState::characterSelect) audio.entry(EntrySound::transition);
            }
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) selectionPressed_ = {-1, -1};
        } else {
            if (state_ == AppState::characterSelect) {
                if (clicked) selectionPressed_ = cursor;
                const auto releasedOver = [&](const Button& button, Rectangle area) {
                    const auto hit = buttonBounds(button, area);
                    return IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(cursor, hit) &&
                        CheckCollisionPointRec(selectionPressed_, hit);
                };
                if (releasedOver(rosterBack_, rosterBack)) {
                    audio.entry(EntrySound::click);
                    audio.entry(EntrySound::transition);
                    selectionPressed_ = {-1, -1};
                    state_ = AppState::worldSelect;
                    draw(&pointer);
                    continue;
                }
                if (IsKeyPressed(KEY_TAB)) {
                    if (rosterAction_) rosterAction_.reset();
                    else rosterAction_ = 0;
                }
                const auto up = IsKeyPressed(KEY_UP);
                const auto down = IsKeyPressed(KEY_DOWN);
                if (rosterAction_) {
                    const auto towardStart = up || IsKeyPressed(KEY_LEFT);
                    const auto towardDelete = down || IsKeyPressed(KEY_RIGHT);
                    if (towardStart) rosterAction_ = (*rosterAction_ + rosterActions.size() - 1) % rosterActions.size();
                    else if (towardDelete) rosterAction_ = (*rosterAction_ + 1) % rosterActions.size();
                }
                const auto activate = IsKeyPressed(KEY_ENTER);
                if (IsKeyPressed(KEY_N) || (activate && rosterAction_ == 1) || releasedOver(newButton_, createButton)) {
                    audio.entry(EntrySound::click);
                    audio.entry(EntrySound::transition);
                    chooseFamily();
                    draw(&pointer);
                    continue;
                }
                if (!characters_.empty() && ((activate && rosterAction_ == 2) ||
                    releasedOver(deleteButton_, deleteButton))) {
                    audio.entry(EntrySound::click);
                    deleteStage_ = DeleteStage::pic;
                    entryPic_ = false;
                    deletePic_.clear();
                    error_.clear();
                    selectionPressed_ = {-1, -1};
                    draw(&pointer);
                    continue;
                }
                const auto previousSelection = selection_;
                if (!rosterAction_) {
                    if (up && selection_ > 0) --selection_;
                    if (down && selection_ + 1 < characters_.size()) ++selection_;
                }
                if (clicked) {
                    const auto first = selection_ / visibleSlots * visibleSlots;
                    for (std::size_t i = first; i < characters_.size() && i - first < visibleSlots; ++i)
                        if (CheckCollisionPointRec(logical, selectSlot(i - first))) selection_ = i;
                }
                if (selection_ != previousSelection) {
                    audio.entry(EntrySound::character);
                    rosterOpenedAt_ = GetTime();
                    rosterPagePending_ = true;
                }
                if ((activate && (!rosterAction_ || (rosterAction_ == 0 && !characters_.empty()))) ||
                    (!characters_.empty() && releasedOver(startButton_, entryButton))) {
                    if (characters_.empty()) {
                        audio.entry(EntrySound::click);
                        audio.entry(EntrySound::transition);
                    }
                    enter();
                }
                if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) selectionPressed_ = {-1, -1};
            }
        }
        if (state_ != AppState::inGame) draw(&pointer);
    }
    // The loop exits as soon as character entry changes the state to inGame,
    // so its normal per-screen branch no longer gets another frame in which
    // to restore the resizable gameplay window.
    if (state_ == AppState::inGame && worldEntrySizeLocked) {
        SetWindowState(FLAG_WINDOW_RESIZABLE);
        SetWindowMinSize(800, 600);
        SetWindowSize(entryWidth, entryHeight);
    }
    // Escape is a UI-back/cancel action throughout the client. Window closure
    // remains available through the platform close button.
    SetExitKey(KEY_NULL);
    return state_ == AppState::inGame;
}

#ifndef OTONO_PRODUCTION_CLIENT
void EntryFlow::prepareCharacterCapture(bool creation, bool picker, bool confirmation, std::size_t family, bool name) {
    harnessMode_ = true;
    profile_ = harnessSave_->localProfile();
    enter();
    worlds_.prepareChannelCapture();
    enter();
    if (state_ != AppState::characterSelect) throw wz::Error("Could not prepare character capture");
    if (picker) {
        chooseFamily();
        familyPrompt_ = confirmation;
        if (confirmation) family_ = 1;
        return;
    }
    if (creation) {
        family_ = family;
        beginCreate();
        enteringName_ = name;
        name_ = "New Explorer";
        return;
    }
    const auto look = catalog_.defaults();
    if (!harnessSave_->createCharacter(profile_, "First Explorer", look, WorldSelect::localWorldId))
        throw wz::Error("Could not prepare saved character capture");
    beginCreate();
    changeChoice(1);
    name_ = "Second Explorer";
    family_ = 2;
    enteringName_ = false;
    enter();
    rosterOpenedAt_ = GetTime() - 1;
    if (state_ != AppState::characterSelect || characters_.size() != 2)
        throw wz::Error("Expected two saved characters");
}

void EntryFlow::prepareRosterControlsCapture() {
    harnessMode_ = true;
    profile_ = harnessSave_->localProfile();
    if (!harnessSave_->createCharacter(profile_, "First Explorer", catalog_.defaults(), WorldSelect::localWorldId))
        throw wz::Error("Could not prepare roster controls capture");
    enter();
    worlds_.prepareChannelCapture();
    enter();
    rosterAction_ = 0;
    rosterOpenedAt_ = GetTime() - 1;
}

void EntryFlow::prepareDeleteCapture() {
    prepareRosterControlsCapture();
    rosterAction_ = 2;
    deleteStage_ = DeleteStage::pic;
    deletePic_ = "000";
}

void EntryFlow::prepareEnteringCapture() {
    prepareCharacterCapture(false);
    enter();
    if (state_ != AppState::inGame) throw wz::Error("Could not prepare world entry capture");
}
#endif

void EntryFlow::showEntering(const FieldCursor& cursor) const {
    if (state_ != AppState::inGame) return;
    constexpr double duration = 0.25;
    const auto start = GetTime();
    float opacity = 0;
    while (opacity < 1 && !WindowShouldClose()) {
        opacity = static_cast<float>(std::min((GetTime() - start) / duration, 1.0));
        BeginDrawing();
        drawContent(opacity);
        cursor.drawPointer();
        EndDrawing();
    }
}

#ifndef OTONO_PRODUCTION_CLIENT
void EntryFlow::smoke() {
    harnessMode_ = true;
    const auto valid = [](const auto& button) {
        return std::all_of(button.begin(), button.end(), [](const ButtonFrame& frame) {
            return frame.texture && frame.texture->id > 0 && frame.texture->width > 0;
        });
    };
    if (!std::ranges::all_of(creationArt_, [&](const CreationArt& art) {
            return art.settings.texture->id && art.settings.texture->width > 0 &&
                art.name.texture->id && art.name.texture->width > 0 &&
                valid(art.rows) && valid(art.left) && valid(art.right) && valid(art.accept) && valid(art.cancel);
        }) || !title_.ready() || !valid(startButton_) || !valid(newButton_) ||
        !valid(rosterBack_) || !valid(rosterViewAll_) || !rosterStep_.texture->id ||
        !rosterLocation_.texture->id || !rosterWorld_.texture->id ||
        !std::ranges::all_of(rosterSpotlight_, [](const SpotlightFrame& frame) {
            return frame.sprite.texture && frame.sprite.texture->id && frame.sprite.texture->width > 0;
        }) || !std::ranges::all_of(familyCards_, valid) || !valid(familyFocus_) || !valid(familyPromptLabels_) || !valid(familyConfirm_) || !valid(familyCancel_) ||
        !valid(deleteButton_) || !valid(actionLeaves_) || !std::ranges::all_of(softKeyDigits_, valid) || !valid(softKeyDelete_) ||
        !valid(softKeyNext_) || !valid(softKeyOk_) || !valid(softKeyCancel_) || !softKeyBackground_.texture->id ||
        !deleteNotice_.texture->id || !emptySlot_.texture->id || emptySlot_.texture->width <= 0)
        throw wz::Error("Expected runtime entry textures");
    login_.id = "AccountSmoke";
    login_.password = "Example passphrase";
    submitLogin(true);
    if (login_.feedback != "Account created." || state_ != AppState::titleLogin || !login_.password.empty())
        throw wz::Error("Join did not create an account and return to login");
    login_.password = "Example passphrase";
    submitLogin(true);
    if (!login_.feedback.starts_with("Account already exists.")) throw wz::Error("Join did not report a duplicate account");
    login_.feedback.clear();
    login_.password = "Example passphrase";
    submitLogin();
    if (state_ != AppState::worldSelect || profile_ == 1)
        throw wz::Error("New account did not reach world selection");
    login_ = {};
    profile_ = harnessSave_->localProfile();
    state_ = AppState::titleLogin;
    draw();
    enter();
    if (state_ != AppState::worldSelect || profile_ != 1 || !worlds_.ready())
        throw wz::Error("Local profile did not open world selection");
    worlds_.verifyPointerNavigation();
    draw();
    enter();
    if (state_ != AppState::worldSelect) throw wz::Error("Placeholder list accepted keyboard selection");
    worlds_.prepareChannelCapture();
    worlds_.move(1);
    if (worlds_.channel() != 1) throw wz::Error("Could not change local channel");
    draw();
    enter();
    if (state_ != AppState::characterSelect) throw wz::Error("Channel selection did not open characters");
    if (characters_.empty()) {
        enter();
        if (state_ != AppState::familySelect) throw wz::Error("No route to family selection");
        draw();
        family_ = 1;
        enter();
        if (state_ != AppState::characterCreate) throw wz::Error("No route to character creation");
        draw();
        if (!optionName(1).ends_with("Hair") || optionName(2) != "Black" || optionName(3) != "Dark")
            throw wz::Error("Starter appearance labels did not match the reference naming rules");
        auto stringNames = std::move(equipmentStrings_);
        equipmentStrings_.reset();
        if (optionName(0) != "Option 1") throw wz::Error("Missing starter name did not receive its ordinal label");
        equipmentStrings_ = std::move(stringNames);
        name_ = "Invalid!";
        enter();
        enter();
        if (state_ != AppState::characterCreate || error_.empty())
            throw wz::Error("Invalid character name did not stay in creation with feedback");
        enteringName_ = true;
        error_.clear();
        name_ = "Smoke Explorer";
        enter();
        changeChoice(1);
        enter();
        if (state_ != AppState::characterSelect || selected().name != name_ || selected().look != draft_ ||
            selected().family != family_ || !selected().startingVitals)
            throw wz::Error("Created appearance was not restored from SQLite");
    }
    const auto first = selected();
    chooseFamily();
    family_ = 2;
    enter();
    name_ = "Alternate Explorer";
    enter();
    group_ = creationGender;
    changeChoice(1);
    if (!female_ || draft_ != creationCatalog().defaults())
        throw wz::Error("Gender choice did not load the female starter catalog");
    group_ = 0;
    changeChoice(1);
    enter();
    if (state_ != AppState::characterSelect || characters_.size() != 2 ||
        characters_.front().id != first.id || selected().name != name_ || selected().family != 2)
        throw wz::Error("Repeat character creation did not preserve both records");
    draw();
    enter();
    if (state_ != AppState::inGame) throw wz::Error("Selected character did not enter the field");
}
#endif

}
