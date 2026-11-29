#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace archive::v95 {
struct Handshake {
    std::uint16_t version{};
    std::string patch;
    std::array<std::uint8_t, 4> clientSendIv{};
    std::array<std::uint8_t, 4> clientReceiveIv{};
    std::uint8_t locale{};
};

Handshake parseHandshake(std::span<const std::uint8_t> frame);
std::vector<std::uint8_t> encodeClient(std::span<const std::uint8_t> plaintext,
                                       std::array<std::uint8_t, 4>& iv);
std::vector<std::uint8_t> encodeServer(std::span<const std::uint8_t> plaintext,
                                       std::array<std::uint8_t, 4>& iv);
std::vector<std::uint8_t> decodeClient(std::span<const std::uint8_t> frame,
                                       std::array<std::uint8_t, 4>& iv);
std::vector<std::uint8_t> decodeServer(std::span<const std::uint8_t> frame,
                                       std::array<std::uint8_t, 4>& iv);

class StreamDecoder {
public:
    StreamDecoder(bool fromServer, std::array<std::uint8_t, 4> iv);
    std::vector<std::vector<std::uint8_t>> feed(std::span<const std::uint8_t> bytes);
    const std::array<std::uint8_t, 4>& iv() const { return iv_; }
private:
    bool fromServer_;
    std::array<std::uint8_t, 4> iv_;
    std::vector<std::uint8_t> buffered_;
};
}
