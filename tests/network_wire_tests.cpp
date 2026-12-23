#include "network/wire.h"
#include <stdexcept>

namespace {
void check(bool ok) {
    if (!ok) throw std::runtime_error("network wire check failed");
}
}

int main() {
    const app::Request play{1, 42, 7, app::Play{3, battle::Actor{battle::Kind::Enemy, 9}}};
    const auto request = net::decodeRequest(net::encode(play));
    check(request && request->card && request->card->target == play.card->target);
    check(request->card->instance == 3 && request->requestId == 42 && request->expectedVersion == 7);
    for (auto invalid : {"", "1 2 3 0 extra", "-1 2 3 0", "1 2 3 2", "1 2 3 1 5 1 9 1",
                         "1 18446744073709551616 0 0"})
        check(!net::decodeRequest(invalid));

    std::vector<std::string> lines;
    app::BattleHost game([&](app::Update u) { lines.push_back(net::encode(u)); });
    check(game.start(11, {{11, 2}, {31, 1}}, 2026) == battle::Error::None);
    check(lines.size() == 2 && lines[0] != lines[1]);
    for (const auto& line : lines) {
        auto update = net::decodeUpdate(line);
        check(update && update->reply.state && net::encode(*update) == line);
        const auto& view = *update->reply.state;
        check(view.player.actor.id == update->recipient && !view.hand.empty());
        check(view.roleId == (update->recipient == 11 ? 2u : 1u));
        for (const auto& event : update->reply.events)
            if (event.type == battle::EventType::Drew && event.card)
                check(event.target.id == update->recipient);
        check(!net::decodeUpdate(line.substr(0, line.rfind(' '))));
        check(!net::decodeUpdate(line + " 0"));
    }
    app::Update finalUpdate{1, 11, 4, {}};
    finalUpdate.reply.result = battle::Result{1, battle::Outcome::Victory, 12, 5, {{11, 10}, {31, 12}}};
    auto result = net::decodeUpdate(net::encode(finalUpdate));
    check(result && result->reply.result &&
          result->reply.result->healthByPlayer == finalUpdate.reply.result->healthByPlayer);
    check(!net::decodeUpdate("1 11 4 0 0 999999999 0 0"));
}
