#include "FieldAudio.hpp"

#include <algorithm>
#include <limits>

namespace archive {
namespace {

constexpr std::array<std::string_view, static_cast<std::size_t>(EntrySound::count)> entryNodes{
    "BtMouseOver", "BtMouseClick", "WorldSelect", "CharSelect", "ScrollUp", "RollDown"
};

const wz::Sound* find(const wz::WzImage& image, std::string_view path) {
    const auto* property = image.find(path);
    return property ? std::get_if<wz::Sound>(&property->value) : nullptr;
}

int size(const std::vector<std::uint8_t>& data) {
    if (data.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        throw wz::Error("Sound exceeds Raylib's buffer size");
    return static_cast<int>(data.size());
}

Wave decode(const wz::Sound* sound) {
    return sound ? LoadWaveFromMemory(".mp3", sound->data.data(), size(sound->data)) : Wave{};
}

Sound upload(const wz::Sound* sound) {
    const auto wave = decode(sound);
    if (!wave.data) return {};
    const auto result = LoadSoundFromWave(wave);
    UnloadWave(wave);
    return result;
}

}

FieldAudio::FieldAudio(const std::filesystem::path& file, bool playback) {
    if (!std::filesystem::exists(file)) return;
    archive_.emplace(file, 95);
    effects_ = archive_->loadImage("Game.img");
    if (playback) {
        InitAudioDevice();
        device_ = IsAudioDeviceReady();
        if (device_) {
            jump_ = upload(find(*effects_, "Jump"));
            portal_ = upload(find(*effects_, "Portal"));
            if (archive_->root().image("UI.img")) {
                const auto ui = archive_->loadImage("UI.img");
                for (std::size_t i = 0; i < entryNodes.size(); ++i)
                    entrySounds_[i] = upload(find(ui, entryNodes[i]));
                const auto hover = entrySounds_[static_cast<std::size_t>(EntrySound::hover)];
                if (IsSoundValid(hover))
                    for (auto& voice : hoverVoices_) voice = LoadSoundAlias(hover);
            }
        }
    }
}

FieldAudio::~FieldAudio() {
    if (!device_) return;
    if (IsMusicValid(music_)) UnloadMusicStream(music_);
    if (IsSoundValid(jump_)) UnloadSound(jump_);
    if (IsSoundValid(portal_)) UnloadSound(portal_);
    for (const auto voice : hoverVoices_)
        if (IsSoundValid(voice)) UnloadSoundAlias(voice);
    for (const auto voice : characterVoices_) UnloadSoundAlias(voice);
    for (const auto sound : entrySounds_)
        if (IsSoundValid(sound)) UnloadSound(sound);
    CloseAudioDevice();
}

std::vector<std::uint8_t> FieldAudio::musicBytes(std::string_view bgm) const {
    const auto slash = bgm.find('/');
    if (!archive_ || slash == bgm.npos) return {};
    const auto file = std::string(bgm.substr(0, slash)) + ".img";
    if (!archive_->root().image(file)) return {};
    const auto image = archive_->loadImage(file);
    const auto* sound = find(image, bgm.substr(slash + 1));
    return sound ? sound->data : std::vector<std::uint8_t>{};
}

void FieldAudio::change(std::string_view bgm) {
    if (!device_ || current_ == bgm) return;
    auto next = musicBytes(bgm);
    if (IsMusicValid(music_)) UnloadMusicStream(music_);
    music_ = {};
    track_ = std::move(next);
    current_ = bgm;
    if (track_.empty()) return;
    music_ = LoadMusicStreamFromMemory(".mp3", track_.data(), size(track_));
    if (IsMusicValid(music_)) {
        SetMusicVolume(music_, 0.6f);
        PlayMusicStream(music_);
    }
}

void FieldAudio::update() {
    if (device_ && IsMusicValid(music_)) UpdateMusicStream(music_);
}

void FieldAudio::jump() const {
    if (device_ && IsSoundValid(jump_)) PlaySound(jump_);
}

void FieldAudio::portal() const {
    if (device_ && IsSoundValid(portal_)) PlaySound(portal_);
}

bool FieldAudio::musicPlaying() const {
    return device_ && IsMusicValid(music_) && IsMusicStreamPlaying(music_);
}

bool FieldAudio::jumpPlaying() const {
    return device_ && IsSoundValid(jump_) && IsSoundPlaying(jump_);
}

bool FieldAudio::portalPlaying() const {
    return device_ && IsSoundValid(portal_) && IsSoundPlaying(portal_);
}

void FieldAudio::entry(EntrySound cue) {
    const auto sound = entrySounds_[static_cast<std::size_t>(cue)];
    if (!device_ || !IsSoundValid(sound)) return;
    if (cue == EntrySound::character) {
        const auto idle = std::ranges::find_if(characterVoices_, [](Sound voice) { return !IsSoundPlaying(voice); });
        if (idle != characterVoices_.end()) {
            PlaySound(*idle);
        } else {
            // Reserve the vector slot before acquiring a Raylib resource.
            characterVoices_.emplace_back();
            const auto voice = LoadSoundAlias(sound);
            if (!IsSoundValid(voice)) {
                characterVoices_.pop_back();
                return;
            }
            characterVoices_.back() = voice;
            PlaySound(voice);
        }
        return;
    }
    if (cue != EntrySound::hover) {
        PlaySound(sound);
        return;
    }

    // Each alias has its own playback position. Never restart a voice mid-cue.
    for (const auto voice : hoverVoices_) {
        if (IsSoundValid(voice) && !IsSoundPlaying(voice)) {
            PlaySound(voice);
            return;
        }
    }
    // The original buffer is another voice if the aliases are busy or unavailable.
    if (!IsSoundPlaying(sound)) PlaySound(sound);
}

bool FieldAudio::verifyCharacterOverlap() {
    if (!device_) return false;
    const auto alreadyPlaying = std::ranges::count_if(characterVoices_, IsSoundPlaying);
    constexpr int triggers = 12;
    for (int i = 1; i <= triggers; ++i) {
        entry(EntrySound::character);
        if (std::ranges::count_if(characterVoices_, IsSoundPlaying) != alreadyPlaying + i)
            return false;
    }
    return true;
}

bool FieldAudio::verifyEntrySounds() const {
    if (!archive_ || !archive_->root().image("UI.img")) return false;
    const auto ui = archive_->loadImage("UI.img");
    for (const auto node : entryNodes) {
        const auto wave = decode(find(ui, node));
        if (!wave.data) return false;
        const bool valid = wave.frameCount > 0;
        UnloadWave(wave);
        if (!valid) return false;
    }
    return true;
}

bool FieldAudio::verify(std::string_view bgm) const {
    const auto track = musicBytes(bgm);
    if (track.empty() || !effects_) return false;
    const auto music = LoadWaveFromMemory(".mp3", track.data(), size(track));
    const auto jump = decode(find(*effects_, "Jump"));
    const auto portal = decode(find(*effects_, "Portal"));
    const bool valid = music.data && music.frameCount && jump.data && jump.frameCount && portal.data && portal.frameCount;
    if (music.data) UnloadWave(music);
    if (jump.data) UnloadWave(jump);
    if (portal.data) UnloadWave(portal);
    return valid;
}

}
