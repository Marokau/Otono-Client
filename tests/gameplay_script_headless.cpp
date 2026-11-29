#include "scripting/GameplayScript.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>

namespace {
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
}

int main(int argc, char** argv) try {
    if (argc != 3) return 1;
    archive::InMemoryTransport transport;
    archive::ScriptCharacter character{.id = 42, .map = "start"};
    archive::GameplayScript script(transport, character);
    check(script.start(argv[1]) && script.active(), "Script did not start");

    auto prompt = transport.receiveDialogue();
    check(prompt && prompt->kind == archive::DialogueKind::say, "Missing opening say prompt");
    transport.sendDialogueReply({script.session(), prompt->sequence, 1, false});
    check(script.update(), "Valid say reply was rejected");
    prompt = transport.receiveDialogue();
    check(prompt && prompt->kind == archive::DialogueKind::yesNo, "Missing yes/no prompt");

    transport.sendDialogueReply({script.session(), prompt->sequence - 1, 1, false});
    check(!script.update() && script.active(), "Stale reply advanced the script");
    transport.sendDialogueReply({script.session(), prompt->sequence, 1, false});
    check(script.update(), "Valid yes reply was rejected");
    auto menu = transport.receiveDialogue();
    check(menu && menu->kind == archive::DialogueKind::menu && menu->options.size() == 2, "Missing menu");
    transport.sendDialogueReply({script.session(), prompt->sequence, 1, false});
    check(!script.update() && script.active(), "Duplicate reply advanced the script");
    transport.sendDialogueReply({script.session(), menu->sequence, 1, false});
    check(script.update(), "Valid menu reply was rejected");
    prompt = transport.receiveDialogue();
    check(prompt && prompt->kind == archive::DialogueKind::say, "Missing closing say prompt");
    transport.sendDialogueReply({script.session(), prompt->sequence, 1, false});
    check(script.update() && !script.active() && !script.failed(), "Script did not complete");
    check(character.inventory[2000000] == 1, "Server-authoritative item grant missing");
    check(character.experience == 25 && character.mesos == 10, "Currency or experience binding failed");
    check(character.map == "Map/Map0/000020000.img", "Warp binding failed");
    check(character.spawnedMobs == std::vector<std::int32_t>{100100}, "Mob spawn binding failed");
    check(character.quests[1000] == 1, "Quest state bindings failed");

    archive::InMemoryTransport declineTransport;
    archive::ScriptCharacter declineCharacter{.id = 43};
    archive::GameplayScript decline(declineTransport, declineCharacter);
    check(decline.start(argv[1]), "Decline script did not start");
    auto declinePrompt = declineTransport.receiveDialogue();
    declineTransport.sendDialogueReply({decline.session(), declinePrompt->sequence, 1, false});
    check(decline.update(), "Decline opening reply failed");
    declinePrompt = declineTransport.receiveDialogue();
    declineTransport.sendDialogueReply({decline.session(), declinePrompt->sequence, 0, false});
    check(decline.update(), "No reply failed");
    declinePrompt = declineTransport.receiveDialogue();
    check(declinePrompt && declinePrompt->text == "Perhaps another time.", "Decline branch was not selected");

    archive::InMemoryTransport cancelTransport;
    archive::ScriptCharacter cancelCharacter{.id = 44};
    archive::GameplayScript cancelled(cancelTransport, cancelCharacter);
    check(cancelled.start(argv[1]), "Cancel script did not start");
    auto cancelPrompt = cancelTransport.receiveDialogue();
    cancelTransport.sendDialogueReply({cancelled.session(), cancelPrompt->sequence, 0, true});
    check(cancelled.update() && !cancelled.active() && !cancelled.failed(), "Cancel did not cleanly end the session");
    check(!cancelTransport.receiveDialogue(), "Cancel published another prompt");

    const std::filesystem::path bad(argv[2]);
    { std::ofstream output(bad); output << "error('controlled failure')\n"; }
    archive::InMemoryTransport failureTransport;
    archive::ScriptCharacter failureCharacter{.id = 99};
    archive::GameplayScript failure(failureTransport, failureCharacter);
    check(!failure.start(bad) && failure.failed() && failure.error().find("controlled failure") != std::string::npos,
        "Script error was not contained");
    std::filesystem::remove(bad);
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
