#include "net/V95Codec.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>

namespace {
std::vector<std::uint8_t> hex(std::string_view value) {
    auto digit=[](char c)->std::uint8_t{return c>='A'?std::uint8_t(c-'A'+10):std::uint8_t(c-'0');};
    if(value.size()%2)throw std::runtime_error("odd fixture hex length");
    std::vector<std::uint8_t> out(value.size()/2);
    for(std::size_t i=0;i<out.size();++i)out[i]=std::uint8_t(digit(value[i*2])<<4|digit(value[i*2+1]));
    return out;
}
std::map<std::string,std::string> fixture(const std::filesystem::path& path){
    std::ifstream in(path);if(!in)throw std::runtime_error("could not open wire fixture");
    std::map<std::string,std::string> values;std::string line;
    while(std::getline(in,line))if(!line.empty()&&line[0]!='#'){auto at=line.find('=');if(at==std::string::npos)throw std::runtime_error("bad fixture line");values.emplace(line.substr(0,at),line.substr(at+1));}
    return values;
}
std::array<std::uint8_t,4> iv(const std::string& value){auto b=hex(value);if(b.size()!=4)throw std::runtime_error("bad IV");return {b[0],b[1],b[2],b[3]};}
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
}

int main(int argc,char**argv)try{
    if(argc!=2)throw std::runtime_error("fixture path required");auto f=fixture(argv[1]);
    auto handshakeBytes=hex(f.at("handshake_frame"));auto h=archive::v95::parseHandshake(handshakeBytes);
    require(h.version==95&&h.patch=="1"&&h.locale==8,"handshake metadata changed");
    require(h.clientSendIv==iv(f.at("handshake_client_send_iv"))&&h.clientReceiveIv==iv(f.at("handshake_client_receive_iv")),"handshake IVs changed");

    auto clientIv=iv(f.at("client_pre_iv"));auto clientPlain=hex(f.at("client_plaintext"));
    auto clientFrame=archive::v95::encodeClient(clientPlain,clientIv);
    require(clientFrame==hex(f.at("client_frame")),"C++ client frame differs from Java oracle");
    require(clientIv==iv(f.at("client_post_iv")),"C++ client IV advancement differs from Java oracle");
    auto clientDecodeIv=iv(f.at("client_pre_iv"));
    require(archive::v95::decodeClient(clientFrame,clientDecodeIv)==clientPlain&&clientDecodeIv==clientIv,"client round-trip failed");

    auto serverIv=iv(f.at("server_pre_iv"));auto serverPlain=hex(f.at("server_plaintext"));
    auto serverFrame=archive::v95::encodeServer(serverPlain,serverIv);
    require(serverFrame==hex(f.at("server_frame")),"C++ server frame differs from Java oracle");
    require(serverIv==iv(f.at("server_post_iv")),"C++ server IV advancement differs from Java oracle");
    auto serverDecodeIv=iv(f.at("server_pre_iv"));
    require(archive::v95::decodeServer(serverFrame,serverDecodeIv)==serverPlain&&serverDecodeIv==serverIv,"server round-trip failed");

    for(std::size_t length:{0U,1U,15U,16U,17U,0x5AFU,0x5B0U,0x5B1U,0xB64U,0xB65U}){
        std::vector<std::uint8_t> plain(length);for(std::size_t i=0;i<length;++i)plain[i]=std::uint8_t(i*37+11);
        std::array<std::uint8_t,4> send{1,2,3,4},receive=send;
        auto frame=archive::v95::encodeClient(plain,send);
        require(archive::v95::decodeClient(frame,receive)==plain&&receive==send,"AES segment boundary round-trip failed");
    }
    std::array<std::uint8_t,4> sequenceSend{9,8,7,6},sequenceReceive=sequenceSend;
    for(std::uint8_t index=0;index<3;++index){
        std::vector<std::uint8_t> plain{index,std::uint8_t(index+1),std::uint8_t(index+2)};
        auto frame=archive::v95::encodeServer(plain,sequenceSend);
        require(archive::v95::decodeServer(frame,sequenceReceive)==plain&&sequenceReceive==sequenceSend,"consecutive cipher state diverged");
    }

    bool rejected=false;try{auto bad=clientFrame;bad[0]^=1;auto badIv=iv(f.at("client_pre_iv"));(void)archive::v95::decodeClient(bad,badIv);}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"invalid sequence was accepted");
    rejected=false;try{auto shortFrame=clientFrame;shortFrame.pop_back();auto badIv=iv(f.at("client_pre_iv"));(void)archive::v95::decodeClient(shortFrame,badIv);}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"truncated frame was accepted");

    std::array<std::uint8_t,4> streamSend{0x21,0x43,0x65,0x87};
    auto streamStart=streamSend;std::vector<std::uint8_t> first{1,2,3,4},second{5,6,7};
    auto firstFrame=archive::v95::encodeServer(first,streamSend);auto secondFrame=archive::v95::encodeServer(second,streamSend);
    std::vector<std::uint8_t> joined=firstFrame;joined.insert(joined.end(),secondFrame.begin(),secondFrame.end());
    archive::v95::StreamDecoder stream(true,streamStart);
    require(stream.feed(std::span(joined).first(2)).empty(),"partial header emitted a packet");
    require(stream.feed(std::span(joined).subspan(2,firstFrame.size()-3)).empty(),"partial payload emitted a packet");
    auto packets=stream.feed(std::span(joined).subspan(firstFrame.size()-1));
    require(packets.size()==2&&packets[0]==first&&packets[1]==second&&stream.iv()==streamSend,"fragmented/coalesced stream decode failed");
    std::cout<<"C++ v95 codec matches Java handshake, frames, and cipher states\n";return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
