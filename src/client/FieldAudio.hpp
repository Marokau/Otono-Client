#pragma once

#include "wz/WzArchive.hpp"
#include <array>
#include <optional>
#include <raylib.h>

namespace archive {

enum class EntrySound { hover, click, channel, character, transition, rosterPage, count };

class FieldAudio {
public:
    explicit FieldAudio(const std::filesystem::path& file, bool playback);
    ~FieldAudio();
    FieldAudio(const FieldAudio&) = delete;
    FieldAudio& operator=(const FieldAudio&) = delete;
    void change(std::string_view bgm);
    void update();
    void jump() const;
    void portal() const;
    void entry(EntrySound cue);
    bool verifyCharacterOverlap();
    bool verifyEntrySounds() const;
    bool verify(std::string_view bgm) const;
    bool playbackReady() const { return device_; }
    bool musicPlaying() const;
    bool jumpPlaying() const;
    bool portalPlaying() const;
private:
    std::vector<std::uint8_t> musicBytes(std::string_view bgm) const;
    std::optional<wz::WzArchive> archive_;
    std::optional<wz::WzImage> effects_;
    std::vector<std::uint8_t> track_;
    std::string current_;
    Music music_{};
    Sound jump_{}, portal_{};
    std::array<Sound, static_cast<std::size_t>(EntrySound::count)> entrySounds_{};
    std::array<Sound, 8> hoverVoices_{};
    std::vector<Sound> characterVoices_;
    bool device_{};
};

}
