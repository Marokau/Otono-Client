#include "FieldAudio.hpp"
#include "physics/Field.hpp"

#include <iostream>
#include <raylib.h>

int main(int argc, char** argv) try {
    if (argc != 3) throw std::runtime_error("Expected Map.wz and Sound.wz paths");
    const wz::WzArchive maps(argv[1], 95);
    const auto field = archive::Field::read(maps, "Map/Map0/000010000.img");
    archive::FieldAudio audio(argv[2], true);
    if (!audio.playbackReady()) return 77;

    audio.change(field.bgm);
    audio.update();
    if (!audio.musicPlaying()) throw std::runtime_error("Field BGM did not begin streaming");
    audio.jump();
    if (!audio.jumpPlaying()) throw std::runtime_error("Jump sound did not begin playback");
    audio.portal();
    if (!audio.portalPlaying()) throw std::runtime_error("Portal sound did not begin playback");
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
