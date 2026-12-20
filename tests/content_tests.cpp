#include "content/catalog.h"
#include <iostream>
#include <stdexcept>

#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while (false)

using namespace battle;
using content::Role;

void exercise(Role role, Id special) {
    const auto& data = content::catalog();
    auto pilot = data.starter(role, 7);
    CHECK(pilot.deck.size() == 10 && !pilot.preset);
    for (auto id : pilot.deck) CHECK(!data.names.at(id).empty());
    pilot.preset = pilot.deck; // deterministic only in tests
    const Actor train{Kind::Train, 8}, enemy{Kind::Enemy, 9};
    Setup setup{42, {pilot}, {train, 12}, {enemy, 28}, data.definitions, {{train, 10}}, 1};
    Battle b;
    auto open = b.start(setup);
    CHECK(open.state && open.state->hand.at(0).card.definition == special);
    auto instance = open.state->hand.at(0).card.instance;
    auto invalid = b.play({42, 7}, instance, train);
    CHECK(invalid.error != Error::None && invalid.events.empty());
    auto play = b.play({42, 7}, instance, enemy);
    CHECK(play.state && play.state->energy == 1 && play.state->enemy.health == 22);
    CHECK(play.state->train.shield == (role == Role::Engineer ? 6 : 0));
    CHECK(play.state->enemy.poison == (role == Role::Researcher ? 3 : 0));
    auto next = b.endTurn({42, 7});
    CHECK(next.state && next.state->train.health == (role == Role::Engineer ? 8 : 2));
    CHECK(next.state->enemy.health == (role == Role::Researcher ? 19 : 22));
}

int main(int argc, char** argv) {
    try {
        CHECK(argc == 2);
        std::string test = argv[1];
        if (test == "engineer") exercise(Role::Engineer, 6);
        else if (test == "researcher") exercise(Role::Researcher, 7);
        else {
            CHECK(test == "invalid_id");
            try { content::catalog().starter(Role::Engineer, 0); }
            catch (const std::invalid_argument&) { return 0; }
            throw std::runtime_error("accepted zero player id");
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
