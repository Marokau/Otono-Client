#include "SocketTransport.hpp"
#include <bit>
#include <cstring>
#include <deque>
#include <span>
#include <stdexcept>

namespace archive {
namespace {
enum class Kind : std::uint8_t { input=1, player, zone, mobs, drops, prompt, reply };
struct Writer {
    std::vector<std::uint8_t> data;
    void u8(std::uint8_t v){data.push_back(v);} void u32(std::uint32_t v){for(int i=0;i<4;++i)u8(static_cast<std::uint8_t>(v>>(i*8)));}
    void u64(std::uint64_t v){for(int i=0;i<8;++i)u8(static_cast<std::uint8_t>(v>>(i*8)));} void i32(std::int32_t v){u32(std::bit_cast<std::uint32_t>(v));}
    void i64(std::int64_t v){u64(std::bit_cast<std::uint64_t>(v));} void f64(double v){u64(std::bit_cast<std::uint64_t>(v));}
    void text(std::string_view v){u32(static_cast<std::uint32_t>(v.size()));data.insert(data.end(),v.begin(),v.end());}
};
struct Reader {
    std::span<const std::uint8_t> data; std::size_t at{};
    std::uint8_t u8(){if(at>=data.size())throw std::runtime_error("Truncated LAN packet");return data[at++];}
    std::uint32_t u32(){std::uint32_t v=0;for(int i=0;i<4;++i)v|=std::uint32_t(u8())<<(i*8);return v;}
    std::uint64_t u64(){std::uint64_t v=0;for(int i=0;i<8;++i)v|=std::uint64_t(u8())<<(i*8);return v;}
    std::int32_t i32(){return std::bit_cast<std::int32_t>(u32());} std::int64_t i64(){return std::bit_cast<std::int64_t>(u64());}
    double f64(){return std::bit_cast<double>(u64());}
    std::string text(){const auto n=u32();if(n>data.size()-at)throw std::runtime_error("Invalid LAN string");std::string v(reinterpret_cast<const char*>(data.data()+at),n);at+=n;return v;}
};
void point(Writer&w,Point v){w.f64(v.x);w.f64(v.y);} Point point(Reader&r){return {r.f64(),r.f64()};}
void vitals(Writer&w,const PlayerVitals&v){w.i32(v.hp);w.i32(v.maxHp);w.i32(v.mp);w.i32(v.maxMp);w.i32(v.experience);w.i32(v.nextLevel);w.i32(v.level);}
PlayerVitals vitals(Reader&r){return {r.i32(),r.i32(),r.i32(),r.i32(),r.i32(),r.i32(),r.i32()};}
}

struct SocketEndpoint::Impl {
    Impl(asio::ip::tcp::socket value,std::shared_ptr<asio::io_context> owner):context(std::move(owner)),socket(std::move(value)){socket.non_blocking(true);}
    std::shared_ptr<asio::io_context> context; mutable asio::ip::tcp::socket socket; mutable bool open{true}; mutable std::vector<std::uint8_t> bytes;
    mutable Input input{}; mutable Player player{}; mutable std::optional<ZoneChanged> zone;
    mutable std::vector<MobSnapshot> mobs; mutable std::vector<DropSnapshot> drops;
    mutable std::deque<DialoguePrompt> prompts; mutable std::deque<DialogueReply> replies;
    void send(Kind kind,const Writer&payload){
        Writer frame;frame.u32(static_cast<std::uint32_t>(payload.data.size()+1));frame.u8(static_cast<std::uint8_t>(kind));frame.data.insert(frame.data.end(),payload.data.begin(),payload.data.end());
        asio::error_code error;socket.non_blocking(false,error);if(!error)asio::write(socket,asio::buffer(frame.data),error);
        asio::error_code ignored;socket.non_blocking(true,ignored);if(error)open=false;
    }
    void poll() const {
        if(!open)return;asio::error_code error;
        for(;;){std::array<std::uint8_t,4096> block{};const auto n=socket.read_some(asio::buffer(block),error);if(n)bytes.insert(bytes.end(),block.begin(),block.begin()+n);if(error==asio::error::would_block||error==asio::error::try_again)break;if(error){open=false;break;}if(!n)break;}
        while(bytes.size()>=4){Reader header{std::span<const std::uint8_t>(bytes.data(),4)};const auto size=header.u32();if(size<1||size>4*1024*1024){open=false;return;}if(bytes.size()<4+size)break;Reader r{std::span<const std::uint8_t>(bytes.data()+5,size-1)};const auto kind=static_cast<Kind>(bytes[4]);
            try{switch(kind){
            case Kind::input:{input.horizontal=r.i32();input.vertical=r.i32();const auto f=r.u8();input.jump=f&1;input.reset=f&2;input.usePortal=f&4;input.attack=f&8;input.skill=f&16;input.pickup=f&32;break;}
            case Kind::player:{player.position=point(r);player.vx=r.f64();player.vy=r.f64();player.ground=r.i32();player.climbing=r.u8()!=0;player.vitals=archive::vitals(r);break;}
            case Kind::zone:zone=ZoneChanged{r.text(),point(r)};break;
            case Kind::mobs:{mobs.clear();const auto count=r.u32();if(count>100000)throw std::runtime_error("Invalid mob count");for(std::uint32_t i=0;i<count;++i)mobs.push_back({static_cast<std::size_t>(r.u64()),r.text(),point(r),static_cast<MobState>(r.u8()),r.u8()!=0,r.i64(),r.i64()});break;}
            case Kind::drops:{drops.clear();const auto count=r.u32();if(count>100000)throw std::runtime_error("Invalid drop count");for(std::uint32_t i=0;i<count;++i)drops.push_back({r.u64(),r.i32(),point(r),r.f64()});break;}
            case Kind::prompt:{DialoguePrompt p{r.u64(),r.u64(),static_cast<DialogueKind>(r.u8()),r.text(),{}};const auto count=r.u32();if(count>1000)throw std::runtime_error("Invalid option count");for(std::uint32_t i=0;i<count;++i)p.options.push_back(r.text());prompts.push_back(std::move(p));break;}
            case Kind::reply:replies.push_back({r.u64(),r.u64(),r.i32(),r.u8()!=0});break;
            }}catch(...){open=false;return;}bytes.erase(bytes.begin(),bytes.begin()+4+size);
        }
    }
};

SocketEndpoint::SocketEndpoint(asio::ip::tcp::socket socket,std::shared_ptr<asio::io_context> context):impl_(std::make_unique<Impl>(std::move(socket),std::move(context))){}
SocketEndpoint::SocketEndpoint(std::string_view host,std::uint16_t port) {
    auto context=std::make_shared<asio::io_context>();asio::ip::tcp::resolver resolver(*context);asio::ip::tcp::socket socket(*context);
    asio::connect(socket,resolver.resolve(std::string(host),std::to_string(port)));impl_=std::make_unique<Impl>(std::move(socket),std::move(context));
}
SocketEndpoint::~SocketEndpoint(){if(impl_){asio::error_code e;impl_->socket.shutdown(asio::ip::tcp::socket::shutdown_both,e);impl_->socket.close(e);}}
SocketEndpoint::SocketEndpoint(SocketEndpoint&&) noexcept=default;SocketEndpoint& SocketEndpoint::operator=(SocketEndpoint&&) noexcept=default;
void SocketEndpoint::send(Input v){Writer w;w.i32(v.horizontal);w.i32(v.vertical);w.u8((v.jump?1:0)|(v.reset?2:0)|(v.usePortal?4:0)|(v.attack?8:0)|(v.skill?16:0)|(v.pickup?32:0));impl_->send(Kind::input,w);}
Input SocketEndpoint::receive(){impl_->poll();return std::exchange(impl_->input,Input{});}
void SocketEndpoint::publish(Player v){Writer w;point(w,v.position);w.f64(v.vx);w.f64(v.vy);w.i32(v.ground);w.u8(v.climbing);vitals(w,v.vitals);impl_->send(Kind::player,w);}
Player SocketEndpoint::snapshot()const{impl_->poll();return impl_->player;}
void SocketEndpoint::publishZone(ZoneChanged v){Writer w;w.text(v.image);point(w,v.spawn);impl_->send(Kind::zone,w);}
std::optional<ZoneChanged> SocketEndpoint::receiveZone(){impl_->poll();return std::exchange(impl_->zone,std::nullopt);}
void SocketEndpoint::publishMobs(std::vector<MobSnapshot> v){Writer w;w.u32(static_cast<std::uint32_t>(v.size()));for(const auto&m:v){w.u64(m.spawnIndex);w.text(m.species);point(w,m.position);w.u8(static_cast<std::uint8_t>(m.state));w.u8(m.facingRight);w.i64(m.hp);w.i64(m.maxHp);}impl_->send(Kind::mobs,w);}
const std::vector<MobSnapshot>& SocketEndpoint::mobs()const{impl_->poll();return impl_->mobs;}
void SocketEndpoint::publishDrops(std::vector<DropSnapshot> v){Writer w;w.u32(static_cast<std::uint32_t>(v.size()));for(const auto&d:v){w.u64(d.id);w.i32(d.itemId);point(w,d.position);w.f64(d.age);}impl_->send(Kind::drops,w);}
const std::vector<DropSnapshot>& SocketEndpoint::drops()const{impl_->poll();return impl_->drops;}
void SocketEndpoint::publishDialogue(DialoguePrompt v){Writer w;w.u64(v.session);w.u64(v.sequence);w.u8(static_cast<std::uint8_t>(v.kind));w.text(v.text);w.u32(static_cast<std::uint32_t>(v.options.size()));for(const auto&o:v.options)w.text(o);impl_->send(Kind::prompt,w);}
std::optional<DialoguePrompt> SocketEndpoint::receiveDialogue(){impl_->poll();if(impl_->prompts.empty())return {};auto v=std::move(impl_->prompts.front());impl_->prompts.pop_front();return v;}
void SocketEndpoint::sendDialogueReply(DialogueReply v){Writer w;w.u64(v.session);w.u64(v.sequence);w.i32(v.selection);w.u8(v.cancelled);impl_->send(Kind::reply,w);}
std::optional<DialogueReply> SocketEndpoint::receiveDialogueReply(){impl_->poll();if(impl_->replies.empty())return {};auto v=impl_->replies.front();impl_->replies.pop_front();return v;}
bool SocketEndpoint::connected()const{impl_->poll();return impl_->open;}
SocketServer::SocketServer(std::uint16_t port,std::string_view address):context_(std::make_shared<asio::io_context>()),
    acceptor_(*context_,{asio::ip::make_address(std::string(address)),port}){}
std::uint16_t SocketServer::port()const{return acceptor_.local_endpoint().port();}
std::unique_ptr<SocketServerTransport> SocketServer::accept(){return std::unique_ptr<SocketServerTransport>(new SocketServerTransport(acceptor_.accept(),context_));}
SocketClientTransport::SocketClientTransport(std::string_view host,std::uint16_t port):SocketEndpoint(host,port){}
}
