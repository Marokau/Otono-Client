#pragma once

#include "SaveGame.hpp"
#include "TitleScreen.hpp"
#include "WorldSelect.hpp"
#include "CharacterRenderer.hpp"
#include "net/V95Gateway.hpp"

namespace archive {

class FieldAudio;
class FieldCursor;

enum class AppState { titleLogin, worldSelect, characterSelect, familySelect, characterCreate, inGame };

class EntryFlow {
public:
    EntryFlow(const std::filesystem::path& assets, const wz::WzArchive& maps,
              std::string v95Host, std::uint16_t v95Port = 8484);
    EntryFlow(SaveGame& save, const std::filesystem::path& assets, const wz::WzArchive& maps,
              std::string v95Host = {}, std::uint16_t v95Port = 8484, bool harnessMode = false);
    bool run(FieldAudio& audio, const FieldCursor& cursor);
    std::string_view loginMusic() const { return title_.music(); }
    void smoke();
    void prepareCharacterCapture(bool creation, bool picker = false, bool confirmation = false, std::size_t family = 2, bool name = false);
    void prepareEnteringCapture();
    void prepareRosterControlsCapture();
    void prepareDeleteCapture();
    void prepareLoginFeedbackCapture(std::string_view scenario);
    void showEntering(const FieldCursor& cursor) const;
    void drawContent(float transitionOpacity = 0.65f, std::optional<double> rosterTime = std::nullopt) const;
    const SavedCharacter& selected() const { return characters_.at(selection_); }
    bool serverBacked() const { return static_cast<bool>(gateway_); }
    std::unique_ptr<v95::Gateway> takeGateway() { return std::move(gateway_); }
private:
    SaveGame* harnessSave_{};
    std::filesystem::path assets_;
    AppState state_ = AppState::titleLogin;
    std::int64_t profile_{};
    StarterCatalog catalog_;
    std::optional<StarterCatalog> familyCatalog_;
    std::optional<StarterCatalog> femaleCatalog_;
    const StarterCatalog& creationCatalog() const;
    std::optional<wz::WzImage> equipmentStrings_;
    std::string optionName(std::size_t group) const;
    std::vector<SavedCharacter> characters_;
    std::size_t selection_{}, group_{};
    StarterLook draft_{};
    std::size_t family_{};
    bool familyPrompt_{}, enteringName_{}, female_{};
    enum class DeleteStage { none, pic, warning, error };
    DeleteStage deleteStage_ = DeleteStage::none;
    std::string deletePic_;
    std::optional<std::size_t> rosterAction_;
    double rosterOpenedAt_{};
    bool rosterPagePending_{};
    std::string name_, error_;
    std::string v95Host_;
    std::uint16_t v95Port_{};
    std::unique_ptr<v95::Gateway> gateway_;
    bool entryPic_{};
    bool harnessMode_{};
    TitleScreen title_;
    WorldSelect worlds_;
    TitleScreen::Form login_;
    void submitLogin(bool join = false);
    Vector2 worldPressed_{-1, -1};
    wz::WzTextureCache cache_;
    struct ButtonFrame { wz::WzTextureCache::Handle texture; Vector2 origin{}; };
    using Button = std::array<ButtonFrame, 4>;
    std::array<Button, characterFamilies.size()> familyCards_;
    std::array<ButtonFrame, characterFamilies.size()> familyFocus_;
    std::array<ButtonFrame, characterFamilies.size()> familyStands_{};
    struct SpotlightFrame { ButtonFrame sprite; double end; };
    std::vector<SpotlightFrame> rosterSpotlight_;
    std::array<ButtonFrame, 4> rosterScroll_;
    std::array<double, 3> rosterScrollEnds_{};
    ButtonFrame familyBackground_, familyStep_, familyPromptBackground_, emptySlot_;
    std::array<ButtonFrame, characterFamilies.size()> familyPromptLabels_;
    Button familyConfirm_, familyCancel_;
    std::array<ButtonFrame, 3> actionLeaves_;
    Button deleteButton_;
    ButtonFrame softKeyBackground_, deleteNotice_;
    std::array<Button, 10> softKeyDigits_;
    Button softKeyDelete_, softKeyNext_, softKeyOk_, softKeyCancel_;
    struct CreationArt {
        ButtonFrame settings, name;
        std::array<ButtonFrame, starterLabels.size() + 1> rows;
        ButtonFrame outfit;
        Button left, right, accept, cancel;
    };
    std::array<CreationArt, characterFamilies.size()> creationArt_;
    ButtonFrame rosterStep_, rosterLocation_, rosterWorld_;
    Button startButton_, newButton_, rosterBack_, rosterViewAll_;

    Vector2 selectionPressed_{-1, -1};
    Rectangle buttonBounds(const Button& button, Rectangle area, std::size_t state = 0) const;
    void drawButton(const Button& button, Rectangle hitBox, bool enabled) const;
    mutable std::array<std::optional<StarterLook>, 3> previewLooks_;
    mutable std::array<std::unique_ptr<CharacterRenderer>, 3> previews_;

    void enter();
    void beginCreate();
    void chooseFamily();
    void changeChoice(int direction);
    bool cursorHover(Vector2 pointer) const;
    std::optional<std::size_t> familyHover(Vector2 pointer) const;
    void draw(const FieldCursor* cursor = nullptr) const;
    Rectangle familyOption(std::size_t index, const ButtonFrame& frame) const;
    void drawPreview(const StarterLook& look, const std::string& name, std::size_t slot,
                     bool selected, std::size_t family, std::optional<double> previewTime = std::nullopt) const;
};

}
