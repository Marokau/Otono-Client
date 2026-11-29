#include "V95Session.hpp"
#include <array>
#include <stdexcept>

namespace archive::v95 { namespace {
std::vector<std::uint8_t> readExact(asio::ip::tcp::socket& socket,std::size_t size){
    std::vector<std::uint8_t> bytes(size);asio::read(socket,asio::buffer(bytes));return bytes;
}
}

Session::Session(std::string_view host,std::uint16_t port)
    :context_(std::make_shared<asio::io_context>()),socket_(*context_){
    asio::ip::tcp::resolver resolver(*context_);asio::connect(socket_,resolver.resolve(std::string(host),std::to_string(port)));
    auto frame=readExact(socket_,2);auto size=std::size_t(frame[0]|std::uint16_t(frame[1])<<8);auto payload=readExact(socket_,size);frame.insert(frame.end(),payload.begin(),payload.end());
    handshake_=parseHandshake(frame);sendIv_=handshake_.clientSendIv;decoder_=std::make_unique<StreamDecoder>(true,handshake_.clientReceiveIv);
}
void Session::send(std::span<const std::uint8_t> plaintext){auto frame=encodeClient(plaintext,sendIv_);asio::write(socket_,asio::buffer(frame));}
std::vector<std::uint8_t> Session::receive(){
    while(pending_.empty()){
        std::array<std::uint8_t,4096> bytes{};std::error_code error;auto count=socket_.read_some(asio::buffer(bytes),error);
        if(error==asio::error::eof)throw std::runtime_error("v95 server disconnected");if(error)throw std::system_error(error);
        auto packets=decoder_->feed(std::span(bytes).first(count));for(auto& packet:packets)pending_.push_back(std::move(packet));
    }
    auto packet=std::move(pending_.front());pending_.pop_front();return packet;
}
std::vector<std::vector<std::uint8_t>> Session::poll(){
    std::vector<std::vector<std::uint8_t>> packets;
    while(!pending_.empty()){packets.push_back(std::move(pending_.front()));pending_.pop_front();}
    for(;;){std::error_code error;auto available=socket_.available(error);if(error)throw std::system_error(error);if(!available)break;std::vector<std::uint8_t> bytes(std::min<std::size_t>(available,4096));auto count=socket_.read_some(asio::buffer(bytes),error);if(error==asio::error::eof){close();break;}if(error)throw std::system_error(error);bytes.resize(count);auto decoded=decoder_->feed(bytes);for(auto& packet:decoded)packets.push_back(std::move(packet));}
    return packets;
}
bool Session::connected()const{return socket_.is_open();}
void Session::close(){std::error_code ignored;socket_.shutdown(asio::ip::tcp::socket::shutdown_both,ignored);socket_.close(ignored);}
}
