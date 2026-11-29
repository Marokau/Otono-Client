#pragma once
#include "V95Codec.hpp"
#include <asio.hpp>
#include <deque>
#include <memory>
#include <string_view>

namespace archive::v95 {
class Session {
public:
    Session(std::string_view host, std::uint16_t port);
    const Handshake& handshake() const { return handshake_; }
    void send(std::span<const std::uint8_t> plaintext);
    std::vector<std::uint8_t> receive();
    std::vector<std::vector<std::uint8_t>> poll();
    bool connected() const;
    void close();
private:
    std::shared_ptr<asio::io_context> context_;
    asio::ip::tcp::socket socket_;
    Handshake handshake_;
    std::array<std::uint8_t, 4> sendIv_{};
    std::unique_ptr<StreamDecoder> decoder_;
    std::deque<std::vector<std::uint8_t>> pending_;
};
}
