#pragma once

#include "physics/Field.hpp"

#include <queue>
#include <string>
#include <utility>

namespace archive {

struct ZoneChanged {
    std::string image;
    Point spawn;
};

enum class MobState { idle, patrol, alert, hit, defeated };

struct MobSnapshot {
    std::size_t spawnIndex;
    std::string species;
    Point position;
    MobState state;
    bool facingRight;
    std::int64_t hp{}, maxHp{};
};

struct DropSnapshot { std::uint64_t id{}; std::int32_t itemId{}; Point position{}; double age{}; };

enum class DialogueKind { say, yesNo, menu, questAccept };

struct DialoguePrompt {
    std::uint64_t session{};
    std::uint64_t sequence{};
    DialogueKind kind{};
    std::string text;
    std::vector<std::string> options;
};

struct DialogueReply {
    std::uint64_t session{};
    std::uint64_t sequence{};
    int selection{};
    bool cancelled{};
};

class ITransport {
public:
    virtual ~ITransport() = default;
    virtual void send(Input input) = 0;
    virtual Input receive() = 0;
    virtual void publish(Player player) = 0;
    virtual Player snapshot() const = 0;
    virtual void publishZone(ZoneChanged zone) = 0;
    virtual std::optional<ZoneChanged> receiveZone() = 0;
    virtual void publishMobs(std::vector<MobSnapshot> mobs) = 0;
    virtual const std::vector<MobSnapshot>& mobs() const = 0;
    virtual void publishDrops(std::vector<DropSnapshot> drops) = 0;
    virtual const std::vector<DropSnapshot>& drops() const = 0;
    virtual void publishDialogue(DialoguePrompt prompt) = 0;
    virtual std::optional<DialoguePrompt> receiveDialogue() = 0;
    virtual void sendDialogueReply(DialogueReply reply) = 0;
    virtual std::optional<DialogueReply> receiveDialogueReply() = 0;
};

class InMemoryTransport final : public ITransport {
public:
    void send(Input input) override { inputs_.push(input); }
    Input receive() override {
        Input input{horizontal_};
        input.vertical = vertical_;
        while (!inputs_.empty()) {
            const auto next = inputs_.front();
            inputs_.pop();
            input.horizontal = next.horizontal;
            input.vertical = next.vertical;
            input.jump |= next.jump;
            input.reset |= next.reset;
            input.usePortal |= next.usePortal;
            input.attack |= next.attack;
            input.skill |= next.skill;
            input.pickup |= next.pickup;
        }
        horizontal_ = input.horizontal;
        vertical_ = input.vertical;
        return input;
    }
    void publish(Player player) override { snapshot_ = player; }
    Player snapshot() const override { return snapshot_; }
    void publishZone(ZoneChanged zone) override { zone_ = std::move(zone); }
    std::optional<ZoneChanged> receiveZone() override { return std::exchange(zone_, std::nullopt); }
    void publishMobs(std::vector<MobSnapshot> mobs) override { mobs_ = std::move(mobs); }
    const std::vector<MobSnapshot>& mobs() const override { return mobs_; }
    void publishDrops(std::vector<DropSnapshot> drops) override { drops_ = std::move(drops); }
    const std::vector<DropSnapshot>& drops() const override { return drops_; }
    void publishDialogue(DialoguePrompt prompt) override { prompts_.push(std::move(prompt)); }
    std::optional<DialoguePrompt> receiveDialogue() override {
        if (prompts_.empty()) return std::nullopt;
        auto prompt = std::move(prompts_.front());
        prompts_.pop();
        return prompt;
    }
    void sendDialogueReply(DialogueReply reply) override { replies_.push(std::move(reply)); }
    std::optional<DialogueReply> receiveDialogueReply() override {
        if (replies_.empty()) return std::nullopt;
        auto reply = std::move(replies_.front());
        replies_.pop();
        return reply;
    }
private:
    std::vector<MobSnapshot> mobs_;
    std::vector<DropSnapshot> drops_;
    std::queue<Input> inputs_;
    int horizontal_ = 0;
    int vertical_ = 0;
    Player snapshot_{};
    std::optional<ZoneChanged> zone_;
    std::queue<DialoguePrompt> prompts_;
    std::queue<DialogueReply> replies_;
};

}
