//2551687 ¼ÆËã»ú Àî¿¡³½
#include "network_fixture.h"
#include "network/tcp.h"
#include <chrono>
#include <conio.h>
#include <iostream>
#include <thread>
#include <stdexcept>

namespace
{
    using namespace net;
    using Clock = std::chrono::steady_clock;
    void show(const std::string &line)
    {
        std::cout << line << std::endl;
    }
    void host(Peer &peer)
    {
        demo::Match match;
        Number id = 0;
        auto deadline = Clock::now();
        auto publish = [&]() {
            show(match.snapshot(Seat::Host));
            if (match.room.full())
                peer.sendLine(match.snapshot(Seat::Guest));
        };
        auto handle = [&](Seat seat, Request r) {
            auto result = match.submit(seat, r);
            auto ack = "ACK " + std::to_string(result.id) + " " + std::to_string(result.version) + " " +
                       result.status;
            if (seat == Seat::Guest)
                peer.sendLine(ack);
            else
                show(ack);
            if (result.changed)
                publish();
            else if (seat == Seat::Guest)
                peer.sendLine(match.snapshot(Seat::Guest));
        };
        show("Host port " + std::to_string(peer.port()));
        publish();
        while (true)
        {
            if (peer.acceptNext())
                deadline = Clock::now() + std::chrono::seconds(5);
            try
            {
                std::string line;
                if (peer.pollLine(line))
                {
                    if (!match.room.full())
                    {
                        if (line != "JOIN 1")
                            throw std::runtime_error("Expected JOIN 1");
                        match.room.join();
                        match.session.guestJoined();
                        publish();
                    }
                    else
                    {
                        auto r = Request::parse(line);
                        if (!r)
                            throw std::runtime_error("Invalid command");
                        handle(Seat::Guest, *r);
                    }
                }
                if (peer.connected() && !match.room.full() && Clock::now() > deadline)
                    throw std::runtime_error("Join timeout");
                if (_kbhit())
                {
                    char key = static_cast<char>(_getch());
                    if (key == 'q')
                        return;
                    handle(Seat::Host, {match.session.game(), ++id, match.session.version(), key});
                }
            }
            catch (const std::runtime_error &error)
            {
                show(error.what());
                peer.disconnect();
                if (match.room.full())
                {
                    match.room.leave();
                    match.session.guestLeft();
                    publish();
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    void guest(Peer &peer)
    {
        peer.sendLine("JOIN 1");
        demo::View view;
        Number id = 0;
        bool pending = false;
        bool acknowledged = false;
        while (true)
        {
            std::string line;
            if (peer.pollLine(line))
            {
                if (line == "FULL")
                    throw std::runtime_error("Room full");
                if (line.rfind("ACK ", 0) == 0)
                {
                    acknowledged = true;
                    show(line);
                }
                else if (line.rfind("STATE ", 0) == 0)
                {
                    if (view.update(line))
                        show(line);
                    if (acknowledged)
                    {
                        pending = false;
                        acknowledged = false;
                    }
                }
                else
                    throw std::runtime_error("Unknown protocol");
            }
            if (_kbhit())
            {
                char key = static_cast<char>(_getch());
                if (key == 'q')
                    return;
                if (!pending && view.version)
                {
                    peer.sendLine(Request{view.game, ++id, view.version, key}.encode());
                    pending = true;
                }
                else
                    show("Waiting for host");
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
}
int main(int argc, char **argv)
{
    try
    {
        if (argc < 2 || argc > 3 ||
            (std::string(argv[1]) == "host" ? argc != 2 : std::string(argv[1]) != "join" || argc != 3))
        {
            show("network_demo host | network_demo join <IPv4>");
            return 1;
        }
        Peer peer;
        show("1 Engineer  2 Researcher  0 Clear  r Ready/Cancel  s Start (host)");
        show("a Attack  e End turn  b Return after victory (host)  q Quit");
        if (argc == 2)
        {
            peer.listenOn(28888);
            host(peer);
        }
        else
        {
            peer.connectTo(argv[2], 28888);
            guest(peer);
        }
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << std::endl;
        return 1;
    }
}
