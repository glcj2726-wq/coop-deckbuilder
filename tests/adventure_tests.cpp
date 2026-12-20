#include "adventure/raider_behavior.h"
#include "content/catalog.h"

#include <algorithm>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

namespace {
using namespace battle;
using content::Role;

// Keep checks active in Release builds.
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error( \
    std::string(__func__) + ":" + std::to_string(__LINE__) + " " #expr); } while (false)

constexpr Actor player{Kind::Player, 31}, train{Kind::Train, 52}, enemy{Kind::Enemy, 73};
constexpr Action me{104, player.id};
constexpr Id gas = 5, coveringShot = 6, corrosiveRound = 7;

void threshold() {
    const adventure::RaiderBehavior raider;
    IntentContext ctx{1, {player, 14}, {train, 2}, {enemy, 28}};
    auto check = [&](Actor target, int damage) {
        const auto intent = raider.chooseIntent(ctx);
        CHECK(intent.target == target && intent.damage == damage);
    };
    check(train, 10);
    ctx.round = 2;
    ctx.train.health = 4;
    check(train, 4);
    ctx.train.health = 5;
    check(player, 9);
    ctx.train.health = 4;
    check(train, 4);
    ctx.round = 3;
    check(train, 4);
}

Setup encounter(Role role, Id firstCard, int enemyHealth = 28) {
    const auto& data = content::catalog();
    auto pilot = data.starter(role, player.id);
    // Pin only the card under test without depending on catalog order.
    pilot.preset = pilot.deck;
    auto& order = *pilot.preset;
    auto first = std::find(order.begin(), order.end(), firstCard);
    CHECK(first != order.end());
    std::iter_swap(order.begin(), first);
    Setup setup{me.battleId, {pilot}, {train, 12}, {enemy, enemyHealth}, data.definitions, {}};
    setup.makeEnemyBehavior = [] { return std::make_unique<adventure::RaiderBehavior>(); };
    return setup;
}

int count(const Reply& reply, EventType type) {
    return static_cast<int>(std::count_if(reply.events.begin(), reply.events.end(),
        [type](const Event& e) { return e.type == type; }));
}

void checkPreview(const View& view, Actor target, int damage) {
    CHECK(view.intent && view.intent->target == target && view.intent->damage == damage);
}

void checkAnnouncement(const Reply& reply, Actor target, int damage) {
    CHECK(reply.error == Error::None && reply.state);
    checkPreview(*reply.state, target, damage);
    CHECK(count(reply, EventType::Announced) == 1);
    for (const auto& e : reply.events) {
        if (e.type == EventType::Announced) {
            CHECK(e.source == enemy && e.target == target && e.after == damage);
        }
    }
}

void playOpening(Battle& battle, const Setup& setup) {
    const auto open = battle.start(setup);
    checkAnnouncement(open, train, 10);
    CHECK(open.state->round == 1 && !open.state->hand.empty());
    const auto play = battle.play(me, open.state->hand.front().card.instance, enemy);
    CHECK(play.error == Error::None && play.state);
    CHECK(count(play, EventType::Announced) == 0);
    checkPreview(*play.state, train, 10);
    const auto view = battle.view(me);
    CHECK(view && view->version == play.state->version);
    checkPreview(*view, train, 10);
}

void roleScenario(Role role) {
    Battle battle;
    const bool engineer = role == Role::Engineer;
    playOpening(battle, encounter(role, engineer ? coveringShot : corrosiveRound));
    const auto second = battle.endTurn(me);
    checkAnnouncement(second, engineer ? player : train, engineer ? 9 : 4);
    CHECK(second.state->round == 2 && second.state->player.health == 14);
    CHECK(second.state->train.health == (engineer ? 8 : 2));
    const auto afterAttack = battle.endTurn(me);
    CHECK(afterAttack.error == Error::None && afterAttack.state);
    if (engineer) {
        CHECK(!afterAttack.result && afterAttack.state->round == 3);
        CHECK(afterAttack.state->player.health == 5 && afterAttack.state->train.health == 8);
        checkAnnouncement(afterAttack, player, 9);
    } else {
        CHECK(afterAttack.result && afterAttack.result->outcome == Outcome::TrainLost);
        CHECK(afterAttack.state->player.health == 14 && afterAttack.state->train.health == 0);
        CHECK(!afterAttack.state->intent && count(afterAttack, EventType::Announced) == 0);
    }
}

void poisonCancel() {
    Battle battle;
    playOpening(battle, encounter(Role::Researcher, gas, 4));
    const auto end = battle.endTurn(me);
    CHECK(end.result && end.result->outcome == Outcome::Victory);
    CHECK(end.state && !end.state->intent && end.state->enemy.health == 0);
    CHECK(end.state->train.health == 12 && end.state->player.health == 14);
    CHECK(count(end, EventType::AttackCancelled) == 1);
    CHECK(count(end, EventType::Announced) == 0);
}
}  // namespace

int main(int argc, char** argv) {
    try {
        CHECK(argc == 2);
        const std::string test = argv[1];
        if (test == "threshold") threshold();
        else if (test == "engineer") roleScenario(Role::Engineer);
        else if (test == "researcher") roleScenario(Role::Researcher);
        else if (test == "poison_cancel") poisonCancel();
        else throw std::runtime_error("Unknown adventure test: " + test);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
