#pragma once
#include "InMemoryTransport.hpp"
#include <asio.hpp>
#include <memory>

namespace archive {
class SocketEndpoint : public ITransport {
public:
    ~SocketEndpoint() override;
    SocketEndpoint(SocketEndpoint&&) noexcept;
    SocketEndpoint& operator=(SocketEndpoint&&) noexcept;
    void send(Input) override;
    Input receive() override;
    void publish(Player) override;
    Player snapshot() const override;
    void publishZone(ZoneChanged) override;
    std::optional<ZoneChanged> receiveZone() override;
    void publishMobs(std::vector<MobSnapshot>) override;
    const std::vector<MobSnapshot>& mobs() const override;
    void publishDrops(std::vector<DropSnapshot>) override;
    const std::vector<DropSnapshot>& drops() const override;
    void publishDialogue(DialoguePrompt) override;
    std::optional<DialoguePrompt> receiveDialogue() override;
    void sendDialogueReply(DialogueReply) override;
    std::optional<DialogueReply> receiveDialogueReply() override;
    bool connected() const;
protected:
    explicit SocketEndpoint(asio::ip::tcp::socket socket, std::shared_ptr<asio::io_context> context);
    SocketEndpoint(std::string_view host, std::uint16_t port);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

class SocketServerTransport final : public SocketEndpoint {
    friend class SocketServer;
    SocketServerTransport(asio::ip::tcp::socket socket, std::shared_ptr<asio::io_context> context)
        : SocketEndpoint(std::move(socket), std::move(context)) {}
};

class SocketServer {
public:
    explicit SocketServer(std::uint16_t port = 0, std::string_view address = "127.0.0.1");
    std::uint16_t port() const;
    std::unique_ptr<SocketServerTransport> accept();
private:
    std::shared_ptr<asio::io_context> context_;
    asio::ip::tcp::acceptor acceptor_;
};

class SocketClientTransport final : public SocketEndpoint {
public:
    SocketClientTransport(std::string_view host, std::uint16_t port);
};
}
