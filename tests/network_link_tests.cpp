#include "network/battle_link.h"
#include "network/wire.h"
#include <stdexcept>

namespace {
void check(bool ok) {
    if (!ok) throw std::runtime_error("network battle link mismatch");
}
}

int main() {
    using namespace net;
    Room room;
    check(room.join());
    check(room.apply(Seat::Host, '2').empty() && room.apply(Seat::Guest, '1').empty());
    std::vector<std::string> toGuest, toHost;
    int refreshes = 0;
    BattleLink host(true, [&](auto line){ toGuest.push_back(line); }, [](auto&){});
    BattleLink guest(false, [&](auto line){ toHost.push_back(line); },
                     [&](const app::Update& u){ if (u.reselect) ++refreshes; });
    auto deliver = [&] {
        host.pump();
        for (const auto& line : toGuest) guest.receive(line);
        toGuest.clear();
        guest.pump();
    };
    auto start = [&] {
        check(room.apply(Seat::Guest, 'r').empty() && room.apply(Seat::Host, 'r').empty());
        check(room.apply(Seat::Host, 's').empty() && host.start(room));
        deliver();
        check(host.local().view() && guest.local().view());
    };
    start();
    check(guest.local().endTurn() && !guest.local().endTurn());
    guest.pump();
    check(toHost.size() == 1 && host.local().endTurn());
    host.pump();
    const auto delayed = toGuest.at(0);
    const auto old = toHost.at(0);
    host.receive(old);
    host.receive(old);
    deliver();
    check(refreshes == 1 && !guest.local().waiting() && !guest.local().view()->ended);
    check(guest.local().view()->version == 2 && guest.local().endTurn());
    guest.pump();
    host.receive(toHost.at(1));
    host.receive(toHost.at(1));
    deliver();
    check(host.local().view()->round == 2 && guest.local().view()->version == 3);
    host.leave();
    guest.leave();
    room.returnToLobby();
    start();
    host.receive(old);
    guest.receive(delayed);
    deliver();
    check(host.local().view()->version == 1 && guest.local().view()->battleId == 2);
    check(guest.local().view()->version == 1 && refreshes == 1);
}
