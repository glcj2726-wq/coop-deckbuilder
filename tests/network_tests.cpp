//2551687 ¼ÆËã»ú Àî¿¡³½
#include "network_fixture.h"
#include <iostream>
#include <stdexcept>
#ifdef _WIN32
#include "network/tcp.h"
#include <thread>
#include <atomic>
#include <chrono>
#endif

namespace
{
    using namespace net;
    constexpr Seat H = Seat::Host, G = Seat::Guest;
    void check(bool ok, const char *label)
    {
        if (!ok)
            throw std::runtime_error(label);
    }
    void lobby()
    {
        Room room;
        check(!room.apply(H, 's').empty() && !room.apply(G, '1').empty(), "missing guest");
        check(room.join() && !room.join(), "two seats");
        check(!room.apply(H, 'r').empty(), "need role");
        check(room.apply(H, '2').empty() && room.apply(H, 'r').empty(), "host ready");
        check(room.apply(G, '2') == "role-taken", "exclusive");
        check(room.apply(H, '1').empty() && !room.player(H).ready, "change resets");
        room.apply(G, '2');
        room.apply(G, 'r');
        check(room.apply(H, 's') == "not-ready", "both ready");
        room.apply(H, 'r');
        check(room.apply(G, 's') == "host-only" && room.apply(H, 's').empty(), "host starts");
        room.leave();
        check(!room.playing() && !room.full() && !room.player(H).ready && room.join(), "replacement");
    }
    void sync()
    {
        demo::Match m;
        m.room.join();
        m.session.guestJoined();
        Number n = 0;
        auto act = [&](Seat seat, char key) {
            auto result = m.submit(seat, {m.session.game(), ++n, m.session.version(), key});
            check(result.changed, "action rejected");
        };
        act(H, '1');
        act(G, '2');
        act(H, 'r');
        act(G, 'r');
        act(H, 's');
        auto start = m.snapshot(H);
        demo::View view;
        check(start.find("XXX") != std::string::npos && start.find("YYY") == std::string::npos &&
                  m.snapshot(G).find("XXX") == std::string::npos,
              "personal view");
        Request hit{1, ++n, m.session.version(), 'a'};
        check(Request::parse(hit.encode()).has_value() && !Request::parse(hit.encode() + " host") &&
                  !Request::parse("DO -1 1 2 a"),
              "protocol");
        auto accepted = m.submit(G, hit);
        auto retry = m.submit(G, hit);
        check(accepted.changed && !retry.changed && retry.status == "ok" &&
                  retry.version == accepted.version && m.hp == 90,
              "retry");
        auto conflict = hit;
        conflict.key = 'e';
        check(m.submit(G, conflict).status == "id-conflict", "id reuse");
        check(m.submit(H, hit).status == "stale" && m.hp == 90, "concurrent");
        check(view.update(m.snapshot(H)) && !view.update(start), "old snapshot");
        act(H, 'e');
        check(m.submit(H, {1, ++n, m.session.version(), 'a'}).status == "already-ended", "ended");
        act(G, 'a');
        act(G, 'e');
        check(m.round == 2, "one advance");
        while (m.hp)
        {
            for (auto seat : {H, G})
            {
                while (m.hp && m.turns[static_cast<unsigned>(seat)].energy)
                    act(seat, 'a');
                if (m.hp)
                    act(seat, 'e');
            }
        }
        act(H, 'b');
        act(H, 'r');
        act(G, 'r');
        act(H, 's');
        check(m.session.game() == 2 && m.hp == 100 && m.round == 1, "restart");
        check(m.submit(G, {1, ++n, m.session.version(), 'a'}).status == "wrong-game", "old game");
    }
#ifdef _WIN32
    std::string receive(Peer &peer)
    {
        std::string line;
        for (int i = 0; i < 1000; ++i)
        {
            if (peer.pollLine(line))
                return line;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        throw std::runtime_error("receive timeout");
    }
    void tcp()
    {
        Peer server, client, extra;
        server.listenOn(0);
        const std::atomic_bool cancelled{true};
        bool stopped = false;
        try
        {
            client.connectTo("127.0.0.1", server.port(), &cancelled);
        }
        catch (const std::runtime_error &)
        {
            stopped = true;
        }
        check(stopped && !client.connected(), "cancelled join");
        client.connectTo("127.0.0.1", server.port());
        check(server.acceptNext(), "accept");
        client.sendLine("JOIN 1");
        client.sendLine(std::string(512, 'x'));
        check(receive(server) == "JOIN 1" && receive(server) == std::string(512, 'x'), "framing");
        extra.connectTo("127.0.0.1", server.port());
        check(!server.acceptNext() && receive(extra) == "FULL", "full");
        server.sendLine("STATE 0 1 Lobby");
        check(receive(client) == "STATE 0 1 Lobby", "reply");
        client.disconnect();
        bool lost = false;
        try
        {
            receive(server);
        }
        catch (const std::runtime_error &e)
        {
            lost = std::string(e.what()) == "Peer disconnected";
        }
        check(lost, "disconnect");
        server.disconnect();
        client.connectTo("127.0.0.1", server.port());
        check(server.acceptNext(), "rejoin");
    }
#endif
}
int main(int argc, char **argv)
{
    try
    {
        if (argc != 2)
            return 1;
        std::string name = argv[1];
        if (name == "lobby")
            lobby();
        else if (name == "sync")
            sync();
#ifdef _WIN32
        else if (name == "tcp")
            tcp();
#endif
        else
            return 1;
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << std::endl;
        return 1;
    }
}
