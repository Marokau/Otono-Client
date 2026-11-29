#include "SaveGame.hpp"
#include "net/SocketTransport.hpp"
#include <chrono>
#include <iostream>
#include <thread>

namespace {
template<class Test> void eventually(Test test, const char* failure) {
    for (int i=0;i<200;++i) { if (test()) return; std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
    throw std::runtime_error(failure);
}
struct TemporarySave {
    TemporarySave(){path=std::filesystem::temp_directory_path()/("otono-lan-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".db");}
    ~TemporarySave(){std::error_code ignored;std::filesystem::remove(path,ignored);} std::filesystem::path path;
};
}

int main() try {
    archive::SocketServer listener;
    auto clientA=std::make_unique<archive::SocketClientTransport>("127.0.0.1",listener.port());
    auto serverA=listener.accept();
    auto clientB=std::make_unique<archive::SocketClientTransport>("127.0.0.1",listener.port());
    auto serverB=listener.accept();

    archive::Input a;a.horizontal=-1;a.jump=true;a.attack=true;clientA->send(a);
    archive::Input b;b.horizontal=1;b.skill=true;b.pickup=true;clientB->send(b);
    archive::Input receivedA,receivedB;
    eventually([&]{receivedA=serverA->receive();return receivedA.attack;},"Actor A input did not reach its server session");
    eventually([&]{receivedB=serverB->receive();return receivedB.skill;},"Actor B input did not reach its server session");
    if(receivedA.horizontal!=-1||receivedA.pickup||receivedB.horizontal!=1||receivedB.attack)
        throw std::runtime_error("LAN actor inputs crossed sessions");

    archive::Player playerA{{10,20},1,2,3,false,{31,50,11,25,7,40,3}};
    archive::Player playerB{{90,80},4,5,6,true,{49,60,22,30,9,50,4}};
    serverA->publish(playerA);serverB->publish(playerB);
    eventually([&]{return clientA->snapshot().position.x==10;},"Actor A snapshot was not published");
    eventually([&]{return clientB->snapshot().position.x==90;},"Actor B snapshot was not published");
    if(clientA->snapshot().vitals.level!=3||clientB->snapshot().vitals.level!=4)
        throw std::runtime_error("LAN snapshots crossed sessions");

    serverA->publishZone({"Map/Map0/000010000.img",{3,4}});
    serverA->publishMobs({{7,"100100",{5,6},archive::MobState::hit,true,8,10}});
    serverA->publishDrops({{9,2000000,{7,8},0.25}});
    serverA->publishDialogue({11,12,archive::DialogueKind::yesNo,"Continue?",{"Yes","No"}});
    std::optional<archive::ZoneChanged> zone;std::optional<archive::DialoguePrompt> prompt;
    eventually([&]{zone=clientA->receiveZone();return zone.has_value();},"Zone packet did not arrive");
    eventually([&]{return !clientA->mobs().empty()&&!clientA->drops().empty();},"Entity packets did not arrive");
    eventually([&]{prompt=clientA->receiveDialogue();return prompt.has_value();},"Dialogue packet did not arrive");
    clientA->sendDialogueReply({11,12,1,false});std::optional<archive::DialogueReply> reply;
    eventually([&]{reply=serverA->receiveDialogueReply();return reply.has_value();},"Dialogue reply did not arrive");
    if(zone->image!="Map/Map0/000010000.img"||clientA->mobs()[0].state!=archive::MobState::hit||
       clientA->drops()[0].itemId!=2000000||prompt->options.size()!=2||reply->selection!=1)
        throw std::runtime_error("LAN payload round-trip changed data");

    const TemporarySave temporary;
    std::int64_t characterA{},characterB{};
    {archive::SaveGame save(temporary.path);const auto profile=save.localProfile();
     if(!save.createCharacter(profile,"LanA",{},0)||!save.createCharacter(profile,"LanB",{},0))throw std::runtime_error("Could not create LAN save fixtures");
     const auto characters=save.characters(profile);characterA=characters[0].id;characterB=characters[1].id;
     save.storeProgress(characterA,{playerA.vitals,2,3});save.storeProgress(characterB,{playerB.vitals,5,6});}
    {archive::SaveGame reopened(temporary.path);if(reopened.progress(characterA)->vitals.level!=3||reopened.progress(characterB)->vitals.level!=4||
       reopened.progress(characterA)->weaponUpgrade==reopened.progress(characterB)->weaponUpgrade)throw std::runtime_error("LAN actor saves were not isolated");}

    clientA.reset();eventually([&]{return !serverA->connected();},"Disconnected actor was not cleaned up");
    auto clientC=std::make_unique<archive::SocketClientTransport>("127.0.0.1",listener.port());auto serverC=listener.accept();
    archive::Input reconnect;reconnect.reset=true;clientC->send(reconnect);
    eventually([&]{return serverC->receive().reset;},"Reconnected actor could not send input");
    if(!serverB->connected()||!serverC->connected())throw std::runtime_error("Reconnect disturbed another actor");
    std::cout<<"two actors joined, isolated, disconnected, and reconnected on port "<<listener.port()<<'\n';
    return 0;
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
