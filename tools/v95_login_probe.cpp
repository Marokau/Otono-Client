#include "net/V95Gateway.hpp"
#include "quest/QuestCatalog.hpp"
#include "physics/Field.hpp"
#include <algorithm>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <chrono>
#include <set>
#include <functional>
#include <queue>
#include <unordered_map>
#include <stdexcept>
#include <thread>

namespace {
const char* loginFailure(std::uint8_t code){switch(code){case 2:return "blocked or deleted account";case 4:return "incorrect password";case 5:return "not registered (an auto-created account may require one retry)";case 6:return "system error";case 7:return "already connected";case 13:return "unable to log on";default:return "server-defined failure";}}
}

int main(int argc,char**argv)try{
    if(argc>2&&std::string_view(argv[1])=="--list-images"){
        const wz::WzArchive archive(argv[2],95);std::function<void(const wz::WzDirectory&,std::string)> visit=[&](const wz::WzDirectory&dir,std::string path){if(!dir.name.empty())path+=path.empty()?dir.name:"/"+dir.name;for(const auto&image:dir.images)std::cout<<(path.empty()?"":path+"/")<<image.name()<<'\n';for(const auto&child:dir.directories)visit(child,path);};visit(archive.root(),"");return 0;
    }
    if(argc>3&&std::string_view(argv[1])=="--dump-image"){
        const wz::WzArchive archive(argv[2],95);const auto image=archive.loadImage(argv[3]);
        std::function<void(const wz::Property&,std::string)> visit=[&](const wz::Property&node,std::string path){path+=path.empty()?node.name:"/"+node.name;std::cout<<path;if(const auto*c=std::get_if<wz::Canvas>(&node.value))std::cout<<" [Canvas "<<c->width<<'x'<<c->height<<']';else if(const auto*s=std::get_if<std::string>(&node.value))std::cout<<" = "<<*s;else if(const auto*i=std::get_if<std::int64_t>(&node.value))std::cout<<" = "<<*i;std::cout<<'\n';for(const auto&child:node.children)visit(child,path);};visit(image.root,"");return 0;
    }
    if(argc>2&&std::string_view(argv[1])=="--find-map"){
        std::string query=argv[2];std::ranges::transform(query,query.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
        const wz::WzArchive strings("assets/String.wz",95);const auto names=strings.loadImage("Map.img");
        std::function<void(const wz::Property&)> visit=[&](const wz::Property&node){for(const auto&child:node.children)if(child.name=="mapName")if(const auto*value=std::get_if<std::string>(&child.value)){auto candidate=*value;std::ranges::transform(candidate,candidate.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});if(candidate.find(query)!=std::string::npos)std::cout<<node.name<<' '<<*value<<'\n';}for(const auto&child:node.children)visit(child);};visit(names.root);return 0;
    }
    if(argc>2&&std::string_view(argv[1])=="--map-only"){
        const auto mapId=static_cast<std::uint32_t>(std::stoul(argv[2]));std::ostringstream digits;digits<<std::setw(9)<<std::setfill('0')<<mapId;
        const auto image="Map/Map"+digits.str().substr(0,1)+"/"+digits.str()+".img";
        const wz::WzArchive maps("assets/Map.wz",95);const auto field=archive::Field::read(maps,image);
        std::string mapName;
        try{const wz::WzArchive strings("assets/String.wz",95);const auto names=strings.loadImage("Map.img");const auto key=std::to_string(mapId);std::function<const wz::Property*(const wz::Property&)> find=[&](const wz::Property&node)->const wz::Property*{if(node.name==key)return &node;for(const auto&child:node.children)if(const auto*found=find(child))return found;return nullptr;};if(const auto*entry=find(names.root))for(const auto&child:entry->children)if(child.name=="mapName")if(const auto*value=std::get_if<std::string>(&child.value))mapName=*value;}catch(const std::exception&){}
        std::cout<<"Map "<<mapId<<' '<<mapName<<'\n';for(const auto&portal:field.portals)std::cout<<"  "<<portal.name<<" type="<<portal.type<<" at "<<portal.position.x<<','<<portal.position.y<<" target="<<portal.targetMap<<':'<<portal.targetName<<" script="<<portal.script<<'\n';return 0;
    }
    if(argc>1&&std::string_view(argv[1])=="--quest-only"){
        archive::QuestCatalog quests("assets/Quest.wz");
        for(const auto id:{1000,1031})if(const auto q=quests.definition(id))std::cout<<"Quest "<<id<<" startNpc="<<q->startNpc<<" endNpc="<<q->endNpc<<" opening="<<q->opening.size()<<" completion="<<q->completion.size()<<" supported="<<q->supported<<" reason="<<q->unsupportedReason<<'\n';
        const wz::WzArchive maps("assets/Map.wz",95);
        const auto field=archive::Field::read(maps,"Map/Map0/000010000.img");
        for(std::size_t i=0;i<field.portals.size();++i)std::cout<<"Portal "<<i<<" "<<field.portals[i].name<<" at "<<field.portals[i].position.x<<','<<field.portals[i].position.y<<" target="<<field.portals[i].targetMap<<':'<<field.portals[i].targetName<<" script="<<field.portals[i].script<<'\n';
        for(const auto& foothold:field.footholds)if(foothold.left.x==foothold.right.x)std::cout<<"Wall "<<foothold.id<<" x="<<foothold.left.x<<" y="<<foothold.left.y<<".."<<foothold.right.y<<" prev="<<foothold.previous<<" next="<<foothold.next<<'\n';
        return 0;
    }
    const std::string host=argc>1?argv[1]:"127.0.0.1";const std::uint16_t port=argc>2?static_cast<std::uint16_t>(std::stoi(argv[2])):8484;
    const bool migrate=argc>4&&std::string_view(argv[3])=="--select";const std::size_t selected=migrate?static_cast<std::size_t>(std::stoul(argv[4])):0;
    const bool selectNpc=argc>5&&std::string_view(argv[5])=="--npc-first";
    const bool completeQuest=argc>7&&std::string_view(argv[5])=="--complete";
    const std::uint16_t completeQuestId=completeQuest?static_cast<std::uint16_t>(std::stoul(argv[6])):0;
    const std::uint32_t completeNpcId=completeQuest?static_cast<std::uint32_t>(std::stoul(argv[7])):0;
    const bool usePortal=argc>6&&std::string_view(argv[5])=="--portal";
    const std::string portalName=usePortal?argv[6]:"";
    const bool routeTo=argc>6&&std::string_view(argv[5])=="--route-to";
    const auto routeTarget=routeTo?static_cast<std::uint32_t>(std::stoul(argv[6])):0;
    std::string username,password;std::cout<<"Username: ";std::getline(std::cin,username);std::cout<<"Password (visible): ";std::getline(std::cin,password);
    archive::v95::Gateway gateway(host,port);auto login=gateway.login(username,password);if(!login.success()){std::cout<<"Login rejected: code "<<unsigned(login.code)<<" ("<<loginFailure(login.code)<<")\n";return 2;}
    std::cout<<"Login accepted; character slots="<<login.slots<<'\n';auto worlds=gateway.worlds();if(worlds.empty())throw std::runtime_error("server returned no worlds");
    for(const auto& world:worlds){std::cout<<"World "<<unsigned(world.id)<<" "<<world.name<<" channels="<<world.channels.size()<<'\n';for(const auto& channel:world.channels)std::cout<<"  "<<channel.name<<" id="<<unsigned(channel.id)<<" users="<<channel.users<<'\n';}
    if(worlds.front().channels.empty())throw std::runtime_error("server returned no channels");auto characters=gateway.characters(worlds.front().id,worlds.front().channels.front().id);
    std::cout<<"Character list: "<<characters.size()<<" of "<<login.slots<<" slots\n";for(std::size_t i=0;i<characters.size();++i){const auto& c=characters[i];std::cout<<"  ["<<i<<"] "<<c.name<<" level="<<unsigned(c.level)<<" job="<<c.job<<" map="<<c.map<<'\n';}
    if(!migrate)return 0;if(selected>=characters.size())throw std::runtime_error("selected character index is out of range");std::string pic;std::cout<<"PIC (visible): ";std::getline(std::cin,pic);if(!gateway.migrate(selected,pic))throw std::runtime_error("secondary password or character selection rejected");
    const auto& field=gateway.fieldEntry();std::cout<<"Migration accepted; SetField map="<<field.map<<" portal="<<unsigned(field.portal)<<" level="<<unsigned(field.level)<<" hp="<<field.hp<<'/'<<field.maxHp<<" mp="<<field.mp<<'/'<<field.maxMp<<"\n";
    std::set<std::uint16_t> opcodes;const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(2);while(std::chrono::steady_clock::now()<until){for(auto opcode:gateway.pollChannel())opcodes.insert(opcode);std::this_thread::sleep_for(std::chrono::milliseconds(10));}std::cout<<"Initial channel opcodes:";for(auto opcode:opcodes)std::cout<<' '<<opcode;std::cout<<'\n';
    archive::QuestCatalog quests("assets/Quest.wz");
    for(const auto id:{1000,1001,1031})if(const auto q=quests.definition(id)){std::cout<<"Quest "<<id<<" startNpc="<<q->startNpc<<" endNpc="<<q->endNpc<<" opening="<<q->opening.size()<<" completion="<<q->completion.size()<<" supported="<<q->supported<<" level="<<q->minimumLevel<<" prerequisite="<<(q->prerequisite?std::to_string(q->prerequisite->first)+":"+std::to_string(q->prerequisite->second):"none")<<" items=";for(const auto&[item,count]:q->completionItems)std::cout<<item<<':'<<count<<',';std::cout<<" mobs=";for(const auto&[mob,count]:q->completionMobs)std::cout<<mob<<':'<<count<<',';std::cout<<'\n';}
    std::cout<<"Active quest records:";for(const auto& quest:gateway.fieldEntry().quests)std::cout<<' '<<quest.questId<<':'<<unsigned(quest.state);std::cout<<'\n';
    std::cout<<"Inventory:";for(const auto& item:gateway.fieldEntry().inventory)std::cout<<' '<<item.itemId<<':'<<item.quantity<<'@'<<item.position;std::cout<<'\n';
    for(const auto& [id,npc]:gateway.npcs()){std::cout<<"NPC object="<<id<<" template="<<npc.templateId<<" position="<<npc.x<<','<<npc.y;const auto starts=quests.questsStartingAt(npc.templateId);std::cout<<" opening quests=";for(const auto quest:starts)std::cout<<quest<<',';std::cout<<'\n';}
    if(completeQuest){
        const auto record=std::ranges::find(gateway.fieldEntry().quests,completeQuestId,&archive::v95::QuestRecordState::questId);
        const auto definition=quests.definition(completeQuestId);
        if(record==gateway.fieldEntry().quests.end()||record->state!=1)throw std::runtime_error("quest is not active");
        if(!definition||definition->endNpc!=static_cast<std::int32_t>(completeNpcId))throw std::runtime_error("quest end NPC does not match installed WZ data");
        for(const auto&[itemId,count]:definition->completionItems){int owned=0;for(const auto&item:gateway.fieldEntry().inventory)if(item.itemId==static_cast<std::uint32_t>(itemId))owned+=item.quantity;if(owned<count)throw std::runtime_error("quest item requirements are not met");}
        if(!definition->completionMobs.empty())throw std::runtime_error("mob progress guard is not implemented");
        gateway.sendQuestComplete(completeQuestId,completeNpcId,0,0);
        const auto completionUntil=std::chrono::steady_clock::now()+std::chrono::seconds(3);
        while(std::chrono::steady_clock::now()<completionUntil&&!gateway.questResult()){gateway.pollChannel();std::this_thread::sleep_for(std::chrono::milliseconds(10));}
        const auto result=gateway.takeQuestResult();
        if(!result)throw std::runtime_error("server returned no quest result");
        std::cout<<"Quest result type="<<unsigned(result->type)<<" id="<<result->questId<<" npc="<<result->templateId<<" next="<<result->nextQuestId<<'\n';
        const auto updated=std::ranges::find(gateway.fieldEntry().quests,completeQuestId,&archive::v95::QuestRecordState::questId);
        std::cout<<"Quest state after result="<<(updated==gateway.fieldEntry().quests.end()?0:unsigned(updated->state))<<'\n';
    }
    if(usePortal){
        std::ostringstream digits;digits<<std::setw(9)<<std::setfill('0')<<gateway.fieldEntry().map;
        const auto image="Map/Map"+digits.str().substr(0,1)+"/"+digits.str()+".img";
        const wz::WzArchive maps("assets/Map.wz",95);
        const auto current=archive::Field::read(maps,image);
        const auto portal=std::ranges::find(current.portals,portalName,&archive::Portal::name);
        if(portal==current.portals.end())throw std::runtime_error("portal is not present in installed WZ map");
        if(!portal->script.empty())throw std::runtime_error("script portal requires dialogue automation");
        if(portal->targetMap<0||portal->targetMap==999999999)throw std::runtime_error("portal has no destination map");
        gateway.sendPortal(portal->name,portal->script,static_cast<std::uint32_t>(portal->targetMap),
            static_cast<std::int16_t>(portal->position.x),static_cast<std::int16_t>(portal->position.y),
            static_cast<std::int16_t>(portal->position.x),static_cast<std::int16_t>(portal->position.y));
        const auto transferUntil=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        std::optional<archive::v95::FieldEntry> update;
        while(std::chrono::steady_clock::now()<transferUntil&&!update){gateway.pollChannel();update=gateway.takeFieldUpdate();std::this_thread::sleep_for(std::chrono::milliseconds(10));}
        if(!update)throw std::runtime_error("server returned no SetField after portal transfer");
        std::cout<<"Portal transfer map="<<update->map<<" portal="<<unsigned(update->portal)<<'\n';
    }
    if(routeTo){
        const wz::WzArchive maps("assets/Map.wz",95);
        const auto mapPath=[](std::uint32_t id){std::ostringstream digits;digits<<std::setw(9)<<std::setfill('0')<<id;return "Map/Map"+digits.str().substr(0,1)+"/"+digits.str()+".img";};
        struct Step{std::uint32_t prior{};std::string portal;};std::unordered_map<std::uint32_t,Step> parent;std::queue<std::uint32_t> pending;const auto startMap=gateway.fieldEntry().map;parent.emplace(startMap,Step{});pending.push(startMap);
        while(!pending.empty()&&!parent.contains(routeTarget)){const auto map=pending.front();pending.pop();archive::Field routeField;try{routeField=archive::Field::read(maps,mapPath(map));}catch(const std::exception&){continue;}for(const auto&portal:routeField.portals){if(!portal.script.empty()||portal.targetMap<0||portal.targetMap==999999999||static_cast<std::uint32_t>(portal.targetMap)==map)continue;const auto target=static_cast<std::uint32_t>(portal.targetMap);if(parent.emplace(target,Step{map,portal.name}).second)pending.push(target);}}
        if(!parent.contains(routeTarget))throw std::runtime_error("no installed non-script portal route to target map");
        std::vector<std::pair<std::uint32_t,std::string>> route;for(auto map=routeTarget;map!=startMap;map=parent.at(map).prior)route.emplace_back(map,parent.at(map).portal);std::ranges::reverse(route);
        auto currentMap=startMap;for(const auto&[target,name]:route){const auto current=archive::Field::read(maps,mapPath(currentMap));const auto portal=std::ranges::find(current.portals,name,&archive::Portal::name);if(portal==current.portals.end())throw std::runtime_error("route portal disappeared from installed WZ map");gateway.sendPortal(portal->name,portal->script,target,static_cast<std::int16_t>(portal->position.x),static_cast<std::int16_t>(portal->position.y),static_cast<std::int16_t>(portal->position.x),static_cast<std::int16_t>(portal->position.y));const auto transferDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);std::optional<archive::v95::FieldEntry> update;while(std::chrono::steady_clock::now()<transferDeadline&&!update){gateway.pollChannel();update=gateway.takeFieldUpdate();std::this_thread::sleep_for(std::chrono::milliseconds(10));}if(!update||update->map!=target)throw std::runtime_error("server portal route diverged before target map");currentMap=update->map;std::cout<<"Route portal "<<name<<" -> "<<currentMap<<'\n';}
    }
    if(selectNpc){if(gateway.npcs().empty())throw std::runtime_error("field returned no NPCs");const auto npc=std::ranges::min_element(gateway.npcs(),{},[](const auto& row){return row.first;});const auto opening=quests.questsStartingAt(npc->second.templateId);if(opening.empty())gateway.sendSelectNpc(npc->first,0,0);else gateway.sendQuestScript(static_cast<std::uint16_t>(opening.front()),npc->second.templateId,false,0,0);std::cout<<"Selected NPC object="<<npc->first<<" template="<<npc->second.templateId<<(opening.empty()?"":" quest="+std::to_string(opening.front()))<<'\n';const auto responseUntil=std::chrono::steady_clock::now()+std::chrono::seconds(2);while(std::chrono::steady_clock::now()<responseUntil&&!gateway.scriptMessage()){gateway.pollChannel();std::this_thread::sleep_for(std::chrono::milliseconds(10));}if(const auto& message=gateway.scriptMessage();message)std::cout<<"Script message type="<<unsigned(message->type)<<" speaker="<<message->speaker<<" text="<<message->text<<'\n';else std::cout<<"No decoded ScriptMessage response\n";}
    return 0;
}catch(const std::exception& exception){std::cerr<<"Probe failed: "<<exception.what()<<'\n';return 1;}
