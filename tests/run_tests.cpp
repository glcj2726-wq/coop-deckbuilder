#include "adventure/run.h"
#include <algorithm>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>

namespace {
using namespace adventure;
using battle::Id;
using battle::Outcome;
using content::Relic;
constexpr Id player = 73;

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error( \
    std::string(__func__) + ":" + std::to_string(__LINE__) + " " #expr); } while (false)

battle::Result win(int durability) {
    // Each new scene may reuse 1. Only the player-specific HP is authoritative.
    return {1, Outcome::Victory, 14, durability, {{player, 5}}};
}

void rewards() {
    for (const Id role : {1u, 2u}) {
        const auto pool = content::rewardPool(content::roleFromId(role));
        std::set<Id> seen;
        bool offeredAgain = false;
        for (unsigned seed = 0; seed < 32; ++seed) {
            Run run({player, role, {Relic::Battery}}, seed);
            const auto first = run.revision();
            auto invalid = win(8);
            invalid.healthByPlayer.clear();
            CHECK(!run.finishBattle(first, invalid));
            CHECK(run.finishBattle(first, win(8)) && run.step() == Step::Reward);
            CHECK(!run.finishBattle(first, win(12)));
            const auto verify = [&] {
                std::set<Id> unique(run.choices().begin(), run.choices().end());
                CHECK(unique.size() == 3 && run.choices().size() == 3);
                for (Id card : unique) {
                    CHECK(std::find(pool.begin(), pool.end(), card) != pool.end());
                    seen.insert(card);
                }
            };
            verify();
            const auto offers = run.choices();
            const auto reward = run.revision();
            CHECK(!run.pick(reward, 999) && run.choices() == offers);
            CHECK(!run.visit(reward, Station::Repair));
            CHECK(run.pick(reward, offers[0]) && run.step() == Step::Route);
            CHECK(!run.pick(reward, offers[0]));
            const auto route = run.revision();
            CHECK(run.visit(route, Station::Supply) && run.step() == Step::Supply);
            CHECK(!run.visit(route, Station::Repair));
            verify();
            for (Id card : run.choices()) {
                CHECK(card != offers[0]);
                offeredAgain |= card == offers[1] || card == offers[2];
            }
            const Id second = run.choices().front();
            const auto supply = run.revision();
            CHECK(!run.pick(reward, second) && !run.pick(supply, offers[0]));
            CHECK(run.pick(supply, second) && !run.pick(supply, second));
            auto expected = run.character().deck;
            expected.push_back(offers[0]);
            expected.push_back(second);
            CHECK(run.seat().progress->deck == expected && expected.size() == 12);
            CHECK(run.seat().progress->health == 5 && run.seat().roleId == role);
            CHECK(run.seat().equipment == std::vector<Relic>{Relic::Battery});
            CHECK(run.train().current == 8 && run.train().openingShield == 10);
            CHECK(!run.finishBattle(first, win(8)));
            CHECK(run.finishBattle(run.revision(), win(8)));
            CHECK(run.outcome() == Outcome::Victory && run.step() == Step::Summary);
        }
        CHECK(seen.size() == pool.size() && offeredAgain);
    }
}

void repair() {
    for (int durability : {1, 2, 8, 10, 12}) {
        Run run({player, 1}, 10);
        CHECK(run.finishBattle(run.revision(), win(durability)));
        CHECK(run.pick(run.revision(), run.choices().back()));
        const auto route = run.revision();
        CHECK(!run.visit(route, Station::None));
        CHECK(run.visit(route, Station::Repair) && !run.visit(route, Station::Repair));
        CHECK(run.step() == Step::SecondBattle && run.station() == Station::Repair);
        CHECK(run.train().current == (std::min)(12, durability+4));
        CHECK(run.train().maximum == 12 && run.train().openingShield == 10);
        CHECK(run.seat().progress->deck.size() == 11 && run.seat().progress->health == 5);
    }
}

void restart() {
    for (bool second : {false, true}) {
        for (auto outcome : {Outcome::Victory, Outcome::PlayerLost, Outcome::TrainLost}) {
            if (!second && outcome == Outcome::Victory) continue;
            Run run({player, 2, {Relic::Armor}}, 7);
            const auto original = run.revision();
            CHECK(!run.restart(original));
            if (second) {
                CHECK(run.finishBattle(original, win(2)));
                CHECK(run.pick(run.revision(), run.choices().front()));
                CHECK(run.visit(run.revision(), Station::Repair));
            }
            auto result = win(6);
            result.outcome = outcome;
            if (outcome == Outcome::TrainLost) result.durability = 0;
            if (outcome == Outcome::PlayerLost) result.healthByPlayer[player] = 0;
            CHECK(run.finishBattle(run.revision(), result));
            CHECK(run.step() == Step::Summary && run.outcome() == outcome);
            CHECK(run.rewards().size() == (second ? 1u : 0u));
            CHECK(run.restart(run.revision()) && run.step() == Step::FirstBattle);
            CHECK(!run.finishBattle(original, win(2)));
            CHECK(run.choices().empty() && run.rewards().empty() && !run.outcome());
            CHECK(run.seat().roleId == 2 && !run.seat().progress && run.station() == Station::None);
            CHECK(run.character().deck.size() == 10 && run.character().health == 14);
            CHECK(run.train().current == 12 && run.train().openingShield == 0);
        }
    }
}

// Model one menu-launched battle, including the fresh BattleHost per encounter.
struct Fight {
    app::Update last{};
    app::BattleHost host{[this](app::Update u) { last = std::move(u); }};
    app::Number request = 0;
    explicit Fight(const Run& run) {
        CHECK(host.start(player, {run.seat()}, 2026, run.train()) == battle::Error::None);
    }
    const battle::View& view() const { return last.reply.state.value(); }
    void action(std::optional<app::Play> play = std::nullopt) {
        CHECK(host.apply(player, {host.battleId(), ++request, host.version(), play}));
    }
    void play(Id id) {
        const auto& hand = view().hand;
        const auto card = std::find_if(hand.begin(), hand.end(),
            [id](const auto& c){return c.card.definition == id;});
        CHECK(card != hand.end());
        action(app::Play{card->card.instance, card->choices.empty() ?
            std::nullopt : std::optional<battle::Actor>(card->choices.front())});
    }
};

void realBattles() {
    for (const auto station : {Station::Repair, Station::Supply}) {
        Run run({player, 1, {Relic::Amplifier}}, 61);
        Fight first(run);
        CHECK(first.view().train.shield == 0);
        first.play(2); first.play(4); first.action();
        first.play(6); first.play(5); first.action();
        first.play(1);
        CHECK(run.finishBattle(run.revision(), first.last.reply.result.value()));
        CHECK(run.step() == Step::Reward && run.train().current == 8);
        CHECK(run.pick(run.revision(), run.choices().front()));
        CHECK(run.visit(run.revision(), station));
        if (station == Station::Supply) CHECK(run.pick(run.revision(), run.choices().back()));
        Fight second(run);
        CHECK(second.host.battleId() == first.host.battleId());
        const auto& v = second.view();
        CHECK(v.player.health == 5 && v.parts == 0 && v.train.shield == 10);
        CHECK(v.maxTrainDurability == 12 && v.train.health == (station == Station::Repair ? 12 : 8));
        CHECK(v.hand.size() + v.drawCount == (station == Station::Repair ? 11u : 12u));
        CHECK(v.relicIds == std::vector<Id>{static_cast<Id>(Relic::Amplifier)});
        second.action();
        CHECK(second.view().train.shield == 0 && second.view().train.health == run.train().current);
        second.action();
        CHECK(run.finishBattle(run.revision(), second.last.reply.result.value()));
        CHECK(run.outcome() == Outcome::PlayerLost && run.restart(run.revision()));
        Fight fresh(run);
        CHECK(fresh.view().player.health == 14 && fresh.view().train.shield == 0);
    }
    for (const Id role : {1u, 2u}) {
        for (const auto station : {Station::Repair, Station::Supply}) {
            Run run({player, role, {Relic::Armor}}, 10);
            CHECK(run.finishBattle(run.revision(), win(2)));
            CHECK(run.pick(run.revision(), run.choices().front()));
            CHECK(run.visit(run.revision(), station));
            if (station == Station::Supply) CHECK(run.pick(run.revision(), run.choices().front()));
            Fight second(run);
            CHECK(second.view().train.shield == 16);
            second.action();
            CHECK(second.view().train.shield == 0);
            CHECK(second.view().intent->damage == (station == Station::Repair ? 9 : 4));
        }
    }
}
} // namespace

int main(int argc, char** argv) {
    try {
        const std::string test = argc == 2 ? argv[1] : "";
        if (test == "rewards") rewards();
        else if (test == "repair") repair();
        else if (test == "restart") restart();
        else if (test == "real_battles") realBattles();
        else return 2;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
