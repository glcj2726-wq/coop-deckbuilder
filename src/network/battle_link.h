#pragma once
#include "room.h"
#include "app/battle_session.h"
#include <deque>

namespace net {
// Call pump on the game thread after input. Transport callbacks only enqueue.
class BattleLink {
public:
    using Send = std::function<void(const std::string&)>;
    BattleLink(bool host, Send send, app::BattleSession::Notify notify);
    bool start(const Room& room);
    void receive(const std::string& line);
    void pump();
    void leave();
    app::BattleSession& local() { return endpoint; }
private:
    void apply(app::Id player, const app::Request& request);
    Send send;
    std::deque<app::Request> requests;
    std::deque<app::Update> updates;
    std::unique_ptr<app::BattleHost> game;
    app::BattleSession endpoint;
    app::Number last[2]{};
    app::Id confirmed = 0;
};
}
