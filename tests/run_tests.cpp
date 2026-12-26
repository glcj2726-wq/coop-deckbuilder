#include "adventure/run.h"
#include "content_policy.h"
#include <algorithm>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>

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
            CHECK(!run.outcome() && run.step() == Step::Reward);
            verify();
            const Id latest = *std::find_if(run.choices().begin(), run.choices().end(),
                                            [&](Id id) { return id != offers[0]; });
            CHECK(run.pick(run.revision(), latest));
            CHECK(run.visit(run.revision(), Station::Supply));
            verify();
            CHECK(std::find(run.choices().begin(), run.choices().end(), latest) == run.choices().end());
            CHECK(run.pick(run.revision(), run.choices().front()));
            CHECK(run.seat().progress->deck.size() == 14 && run.stations().size() == 2);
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
        CHECK(run.step() == Step::Battle && run.stations() == std::vector<Station>{Station::Repair});
        CHECK(run.encounter().enemy == EnemyType::TrackBreaker);
        CHECK(run.train().current == (std::min)(12, durability+4));
        CHECK(run.train().maximum == 12 && run.train().openingShield == 10);
        CHECK(run.seat().progress->deck.size() == 11 && run.seat().progress->health == 5);
    }
}

void firstAid() {
    for (const auto station : {Station::Repair, Station::Supply}) {
        for (int hp : {1, 5, 8, 12, 14}) {
            Run run({player, 1}, 42);
            const auto first = run.revision();
            CHECK(run.finishBattle(first, win(8)));
            CHECK(run.pick(run.revision(), run.choices().front()));
            CHECK(run.firstAidAmount() == 0);
            CHECK(run.visit(run.revision(), Station::Repair));
            CHECK(run.seat().progress->health == 5);
            const auto battle = run.revision();
            auto result = win(10);
            result.healthByPlayer[player] = hp;
            CHECK(run.finishBattle(battle, result) && !run.finishBattle(battle, result));
            CHECK(run.pick(run.revision(), run.choices().front()));
            const auto expected = (std::min)(hp + 6, 14);
            CHECK(run.firstAidAmount() == expected - hp && !run.train().openingShield);
            const auto route = run.revision();
            CHECK(run.visit(route, station) && !run.visit(route, station));
            if (station == Station::Supply) {
                CHECK(run.seat().progress->health == hp && run.stations().size() == 1);
                CHECK(run.firstAidAmount() == expected - hp);
                const auto choose = run.revision();
                const auto card = run.choices().front();
                CHECK(run.pick(choose, card) && !run.pick(choose, card));
            }
            CHECK(!run.visit(route, Station::Repair) && !run.visit(run.revision(), Station::Supply));
            CHECK(run.step() == Step::Battle && run.encounter().enemy == EnemyType::ArmoredCommander);
            CHECK(run.seat().progress->health == expected && run.firstAidAmount() == 0);
            CHECK(run.train().current == (station == Station::Repair ? 12 : 10));
            CHECK(run.train().openingShield == 10 && run.stations().size() == 2);
            CHECK(!run.finishBattle(first, result) && !run.finishBattle(battle, result));
        }
    }
}

void restart() {
    for (std::size_t stage = 0; stage < Run::chapter.size(); ++stage) {
        for (auto outcome : {Outcome::Victory, Outcome::PlayerLost, Outcome::TrainLost}) {
            if (stage < 2 && outcome == Outcome::Victory) continue;
            Run run({player, 2, {Relic::Armor}}, 7);
            const auto original = run.revision();
            CHECK(!run.restart(original));
            for (std::size_t i = 0; i < stage; ++i) {
                CHECK(run.finishBattle(run.revision(), win(2)));
                CHECK(run.pick(run.revision(), run.choices().front()));
                CHECK(run.visit(run.revision(), Station::Repair));
            }
            auto result = win(6);
            result.outcome = outcome;
            if (outcome == Outcome::TrainLost) result.durability = 0;
            if (outcome == Outcome::PlayerLost) result.healthByPlayer[player] = 0;
            CHECK(run.finishBattle(run.revision(), result));
            CHECK(run.step() == Step::Summary && run.outcome() == outcome);
            CHECK(run.rewards().size() == stage && run.battleIndex() == stage);
            const auto terminal = run.revision();
            CHECK(run.restart(terminal) && !run.restart(terminal) && run.step() == Step::Battle);
            CHECK(!run.finishBattle(original, win(2)));
            CHECK(run.choices().empty() && run.rewards().empty() && !run.outcome());
            CHECK(run.seat().roleId == 2 && !run.seat().progress && run.stations().empty());
            CHECK(run.encounter().enemy == EnemyType::Raider && run.firstAidAmount() == 0);
            CHECK(run.character().deck.size() == 10 && run.character().health == 14);
            CHECK(run.train().current == 12 && run.train().openingShield == 0);
        }
    }
}

// Scripted first fights must not rely on a particular MSVC shuffle implementation.
// Battle::start checks the preset against the real starter deck.
app::BattleHost::Starter openingOrder(Id roleId, std::vector<Id> order) {
    if (order.empty()) return {};
    return [roleId, order = std::move(order)](content::Role, Id id) {
        auto starter = content::makeStarter(id, roleId);
        starter.preset = order;
        return starter;
    };
}

// Model one menu-launched battle, including the fresh BattleHost per encounter.
struct Fight {
    app::Update last{};
    app::BattleHost host;
    app::Number request = 0;
    explicit Fight(const Run& run, std::vector<Id> preset = {})
        : host([this](app::Update u) { last = std::move(u); },
               openingOrder(run.seat().roleId, std::move(preset))) {
        const auto& current = run.encounter();
        CHECK(host.start(player, {run.seat()}, current.seed, run.train(), current.enemy) == battle::Error::None);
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
        Fight first(run, {2, 4, 3, 3,  6, 5, 4, 4,  1, 1});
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
        CHECK(second.view().enemy.health == 36 && second.view().intent->damage == 4);
        second.action();
        CHECK(second.view().player.health == 1 && second.view().intent->damage == 8);
        second.action();
        if (station == Station::Repair) second.action();
        CHECK(run.finishBattle(run.revision(), second.last.reply.result.value()));
        CHECK(run.outcome() == (station == Station::Repair ? Outcome::PlayerLost : Outcome::TrainLost));
        CHECK(run.restart(run.revision()));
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
            CHECK(second.view().intent->damage == 4 &&
                  second.view().intent->target == second.view().player.actor);
        }
    }
}

// The researcher has only one train guard. Prefer it, then offense.
void chooseReward(Run& run) {
    const auto& offer = run.choices();
    CHECK(offer.size() == 3);
    Id card = offer.front();
    if (run.seat().roleId == 2) {
        for (Id id : {4u, 7u, 2u, 5u, 8u}) {
            if (std::find(offer.begin(), offer.end(), id) != offer.end()) {
                card = id;
                break;
            }
        }
    }
    CHECK(run.pick(run.revision(), card));
}

void fragileTrain() {
    // Reproduce the low-durability entry from #30 with the post-#38 starter deck.
    Run run({player, 2}, 1);
    Fight opener(run, {2, 5, 1, 8,  7, 3, 3, 4,  5, 5});
    opener.play(2); opener.play(5); opener.action();
    opener.play(7); opener.action();
    CHECK(opener.last.reply.result && opener.last.reply.result->durability == 2);
    CHECK(run.finishBattle(run.revision(), *opener.last.reply.result));
    CHECK(run.pick(run.revision(), run.choices().front()));
    CHECK(run.visit(run.revision(), Station::Supply));
    CHECK(run.pick(run.revision(), run.choices().front()));
    Fight breaker(run);
    breaker.action();
    CHECK(breaker.view().train.health == 2 && breaker.view().train.shield == 0);
    breaker.action();
    CHECK(breaker.view().intent->damage == 8);
    breaker.action();
    CHECK(breaker.last.reply.result && run.finishBattle(run.revision(), *breaker.last.reply.result));
    CHECK(run.step() == Step::Summary && run.outcome() == Outcome::TrainLost);
    CHECK(run.train().current == 0 && run.stations().size() == 1 && run.rewards().size() == 2);
}

// Exercise the actual sessions, including the researcher's new catalyst and the
// complete shuffled deck after both rewards, without predicting the next draw.
void chapter() {
    for (const Id role : {1u, 2u}) {
        for (const auto first : {Station::Repair, Station::Supply}) {
            for (const auto second : {Station::Repair, Station::Supply}) {
                Run run({player, role}, 1);
                const Station route[] = {first, second};
                bool catalyzed = false;
                for (std::size_t index = 0; index < 3; ++index) {
                    CHECK(run.battleIndex() == index && run.step() == Step::Battle);
                    Fight fight(run);
                    const auto& start = fight.view();
                    CHECK(start.enemy.health == (index == 0 ? 28 : index == 1 ? 36 : 50));
                    CHECK(start.enemy.shield == (index == 2 ? 6 : 0));
                    CHECK(start.train.shield == (index == 0 ? 0 : 10));
                    CHECK(start.hand.size() + start.drawCount == 10 + run.rewards().size());
                    CHECK(start.player.health == (index ? run.seat().progress->health : 14));
                    for (int action = 0; !fight.last.reply.result; ++action) {
                        CHECK(action < 100);
                        const auto& v = fight.view();
                        if (v.enemy.poison >= v.enemy.health) {
                            fight.action();
                        } else if (v.enemy.poison >= 3 && v.energy && std::any_of(v.hand.begin(), v.hand.end(),
                                [](const auto& c) { return c.card.definition == content::catalystId; })) {
                            fight.play(content::catalystId);
                            CHECK(fight.view().enemy.poison == 0);
                            catalyzed = true;
                        } else if (const auto* pick = simulation::choose(v, true)) {
                            fight.play(pick->card.definition);
                        } else {
                            fight.action();
                        }
                    }
                    const auto& result = *fight.last.reply.result;
                    std::cout << "role=" << role << " stage=" << index+1 << " life=" << result.playerHealth
                              << " train=" << result.durability << " rounds=" << fight.view().round << '\n';
                    CHECK(result.outcome == Outcome::Victory && run.finishBattle(run.revision(), result));
                    if (index == 2) break;
                    CHECK(run.step() == Step::Reward);
                    chooseReward(run);
                    CHECK(run.visit(run.revision(), route[index]));
                    if (route[index] == Station::Supply) chooseReward(run);
                }
                CHECK(run.step() == Step::Summary && run.outcome() == Outcome::Victory);
                CHECK(run.seat().progress->deck.size() == 12u + (first == Station::Supply) + (second == Station::Supply));
                CHECK((run.stations() == std::vector<Station>{first, second}));
                if (role == 2 && first == Station::Supply && second == Station::Supply) CHECK(catalyzed);
            }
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
        else if (test == "first_aid") firstAid();
        else if (test == "chapter") chapter();
        else if (test == "fragile_train") fragileTrain();
        else return 2;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
