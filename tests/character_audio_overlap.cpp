#include "FieldAudio.hpp"

#include <iostream>

int main(int argc, char** argv) try {
    if (argc != 2) return 1;
    archive::FieldAudio audio(argv[1], true);
    if (!IsAudioDeviceReady()) {
        std::cerr << "No output device available for Raylib audio-state verification\n";
        return 77;
    }
    SetMasterVolume(0);
    if (!audio.verifyCharacterOverlap()) {
        std::cerr << "A rapid character cue did not leave all earlier voices playing\n";
        return 1;
    }
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
