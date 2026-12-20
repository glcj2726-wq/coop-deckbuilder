#include "core/battle.h"

#include <algorithm>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>

namespace {
using namespace battle;

// These checks run even when Release defines NDEBUG.
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error( \
    std::string(__func__) + ":" + std::to_string(__LINE__) + " " #expr); } while (false)

constexpr Actor player{Kind::Player, 7}, train{Kind::Train, 8}, enemy{Kind::Enemy, 9};
constexpr Action me{42, player.id};
enum : Id { Shot = 1, Cannon, Guard, Fortify, Gas };

Setup example() {
    const PlayerSetup pilot{
        {player, 14},
        {Shot, Shot, Cannon, Guard, Guard, Fortify, Fortify, Gas},
        std::vector<Id>{Shot, Guard, Fortify, Gas, Cannon, Shot, Guard, Fortify}};
    return {me.battleId, {pilot}, {train, 12}, {enemy, 28},
            {{Shot, {1, {{EffectType::Damage, Recipient::SelectedEnemy, 5}}}},
             {Cannon, {2, {{EffectType::Damage, Recipient::SelectedEnemy, 12}}}},
             {Guard, {1, {{EffectType::Shield, Recipient::Self, 5}}}},
             {Fortify, {1, {{EffectType::Shield, Recipient::Train, 6}}}},
             {Gas, {1, {{EffectType::Poison, Recipient::SelectedEnemy, 4}}}}},
            {{train, 10}, {player, 9}}, 314159};
}

View ok(const Reply& reply) {
    CHECK(reply.error == Error::None && reply.state && !reply.events.empty());
    for (std::size_t i = 1; i < reply.events.size(); ++i) {
        CHECK(reply.events[i].sequence == reply.events[i - 1].sequence + 1);
    }
    CHECK((reply.state->phase == Phase::Finished) == reply.result.has_value());
    return *reply.state;
}

std::size_t count(const Reply& r, EventType type) {
    return std::count_if(r.events.begin(), r.events.end(),
                         [type](const Event& e) { return e.type == type; });
}

void denied(const Reply& reply, Error expected) {
    CHECK(reply.error == expected);
    CHECK(!reply.result && reply.events.empty() && !reply.state);
}

void checkAccepted(const Reply& r, Actor source, Card card, Actor selected = {}) {
    CHECK(count(r, EventType::PlayAccepted) == 1);
    const auto& e = r.events.front();
    CHECK(e.type == EventType::PlayAccepted && e.source == source && e.target == selected);
    CHECK(e.card && e.card->definition == card.definition && e.card->instance == card.instance);
}

void sameEffects(const std::vector<Effect>& actual, const std::vector<Effect>& expected) {
    CHECK(actual.size() == expected.size());
    for (std::size_t i = 0; i < actual.size(); ++i) {
        CHECK(actual[i].type == expected[i].type && actual[i].recipient == expected[i].recipient);
        CHECK(actual[i].amount == expected[i].amount);
    }
}

std::vector<Id> hand(const View& view) {
    std::vector<Id> ids;
    for (const auto& c : view.hand) ids.push_back(c.card.definition);
    return ids;
}

// Test-only observation and fault injection, independent of any enemy's rules.
struct IntentProbe {
    Intent answer;
    std::vector<IntentContext> calls{};
    int created = 0;
};

struct StubBehavior final : EnemyBehavior {
    IntentProbe& probe;
    explicit StubBehavior(IntentProbe& p) : probe(p) { ++probe.created; }
    Intent chooseIntent(const IntentContext& context) const override {
        probe.calls.push_back(context);
        return probe.answer;
    }
};

void behaviorScenario() {
    const Actor pilot{Kind::Player, 71}, car{Kind::Train, 82};
    const Action action{me.battleId, pilot.id};
    auto s = example();
    s.players.front().unit.actor = pilot;
    s.train.actor = car;
    s.intents.clear();
    IntentProbe probe{{car, 2}};
    s.makeEnemyBehavior = [&] { return std::make_unique<StubBehavior>(probe); };
    Battle b;
    const auto start = b.start(s);
    const auto first = ok(start);
    CHECK(probe.created == 1 && probe.calls.size() == 1);
    const auto initial = probe.calls.front();
    CHECK(initial.round == 1 && initial.player.actor == pilot && initial.train.actor == car);
    CHECK(initial.enemy.actor == enemy && initial.enemy.health == 28);
    CHECK(first.intent && first.intent->target == car && first.intent->damage == 2);
    CHECK(count(start, EventType::Announced) == 1 && start.events.size() >= 3);
    const auto& announcement = start.events[start.events.size() - 2];
    CHECK(start.events[start.events.size() - 3].type == EventType::Drew);
    CHECK(announcement.type == EventType::Announced && announcement.source == enemy);
    CHECK(announcement.target == car && announcement.after == 2);
    CHECK(start.events.back().type == EventType::PhaseChanged);
    CHECK(start.events.back().after == static_cast<int>(Phase::Player));

    probe.answer = {pilot, 1};
    CHECK(b.view(action).value().intent.value().target == car);
    const auto gas = b.play(action, first.hand[3].card.instance, enemy);
    CHECK(ok(gas).intent.value().target == car && count(gas, EventType::Announced) == 0);
    CHECK(probe.calls.size() == 1);
    const auto turn = b.endTurn(action);
    const auto second = ok(turn);
    CHECK(probe.created == 1 && probe.calls.size() == 2 && probe.calls.back().round == 2);
    CHECK(probe.calls.back().train.health == 10 && probe.calls.back().enemy.health == 24);
    CHECK(probe.calls.back().enemy.poison == 3 && second.train.health == 10);
    CHECK(count(turn, EventType::Announced) == 1);
    CHECK(second.intent && second.intent->target == pilot && second.intent->damage == 1);
    probe.answer = {car, 0};
    const auto third = ok(b.endTurn(action));
    CHECK(third.player.health == 13 && third.train.health == 10);
    CHECK(third.intent && third.intent->target == car && third.intent->damage == 0);
    CHECK(probe.created == 1 && probe.calls.size() == 3);

    // Reusing the setup creates another instance. A poison kill skips the next choice.
    Battle other;
    s.enemy.health = 4;
    probe.answer = {car, 2};
    const auto opening = ok(other.start(s));
    CHECK(probe.created == 2 && probe.calls.size() == 4 && probe.calls.back().round == 1);
    ok(other.play(action, opening.hand[3].card.instance, enemy));
    const auto victory = other.endTurn(action);
    CHECK(ok(victory).train.health == 12 && victory.result && victory.result->outcome == Outcome::Victory);
    CHECK(count(victory, EventType::AttackCancelled) == 1);
    CHECK(count(victory, EventType::Announced) == 0 && probe.calls.size() == 4);
}

void scenario() {
    behaviorScenario();
    Battle b;
    const auto start = b.start(example());
    auto v = ok(start);
    CHECK(start.events.front().type == EventType::Started && start.events.front().sequence == 1);
    CHECK(count(start, EventType::Shuffled) == 0 && count(start, EventType::Drew) == 4);
    CHECK(v.round == 1 && v.version == 1 && v.phase == Phase::Player && !v.ended);
    CHECK(v.energy == 3 && v.drawCount == 4 && v.discardCount == 0);
    CHECK(hand(v) == std::vector<Id>({Shot, Guard, Fortify, Gas}));
    CHECK(v.intent && v.intent->target == train && v.intent->damage == 10);
    CHECK(v.hand[0].choices == std::vector<Actor>{enemy} && v.hand[1].choices.empty());
    sameEffects(v.hand[1].effects, {{EffectType::Shield, Recipient::Self, 5}});
    CHECK(v.hand[2].choices.empty());
    sameEffects(v.hand[2].effects, {{EffectType::Shield, Recipient::Train, 6}});
    sameEffects(v.hand[3].effects, {{EffectType::Poison, Recipient::SelectedEnemy, 4}});
    const auto first = b.play(me, v.hand[2].card.instance);
    checkAccepted(first, player, v.hand[2].card);
    CHECK(first.events.size() == 5 && first.events.back().target == train);
    CHECK(first.events.front().sequence == start.events.back().sequence + 1);
    CHECK(ok(first).train.shield == 6 && count(first, EventType::Played) == 1);
    ok(b.play(me, v.hand[3].card.instance, enemy));
    v = ok(b.play(me, v.hand[0].card.instance, enemy));
    CHECK(v.enemy.health == 23 && v.enemy.poison == 4 && v.energy == 0);
    CHECK(v.discardCount == 3 && v.train.shield == 6 && v.hand.size() == 1);

    const auto next = b.endTurn(me);
    v = ok(next);
    CHECK(v.version == 5 && v.round == 2 && v.energy == 3 && !v.ended);
    CHECK(v.enemy.health == 19 && v.enemy.poison == 3);
    CHECK(v.train.health == 8 && v.train.shield == 0 && v.player.health == 14);
    CHECK(v.drawCount == 0 && v.discardCount == 4 && count(next, EventType::RoundEnded) == 1);
    CHECK(hand(v) == std::vector<Id>({Cannon, Shot, Guard, Fortify}));
    CHECK(v.intent && v.intent->target == player && v.intent->damage == 9);
    std::vector<Id> changed;
    for (const auto& e : next.events) {
        if (e.type == EventType::Health) {
            changed.push_back(e.target.id);
            if (e.target == train) CHECK(e.before == 12 && e.after == 8 && e.source == enemy);
        }
    }
    CHECK(changed == std::vector<Id>({enemy.id, train.id}));
    ok(b.play(me, v.hand[0].card.instance, enemy));
    v = ok(b.play(me, v.hand[1].card.instance, enemy));
    CHECK(v.energy == 0 && v.enemy.health == 2);
    const auto last = b.endTurn(me);
    v = ok(last);
    CHECK(last.result && last.result->outcome == Outcome::Victory);
    CHECK(last.result->playerHealth == 14 && last.result->durability == 8);
    CHECK(!v.intent && v.enemy.health == 0 && v.round == 2);
    CHECK(count(last, EventType::AttackCancelled) == 1);
    CHECK(count(last, EventType::PlayAccepted) == 0);
    CHECK(count(last, EventType::RoundEnded) == 0 && count(last, EventType::Health) == 1);
    CHECK(last.events.back().type == EventType::Finished);
    denied(b.endTurn(me), Error::Finished);
    denied(b.play(me, 1, enemy), Error::Finished);
    CHECK(b.view(me)->version == v.version);
}

void setup() {
    Battle b;
    CHECK(!b.view(me));
    denied(b.play(me, 1, enemy), Error::NotStarted);
    denied(b.endTurn(me), Error::NotStarted);
    auto s = example();
    s.players.front().preset->pop_back();
    denied(b.start(s), Error::InvalidPreset);
    s.players.front().preset->push_back(Gas);
    denied(b.start(s), Error::InvalidPreset);
    s = example();
    s.intents.front().target = enemy;
    denied(b.start(s), Error::InvalidSetup);
    s = example();
    s.definitions.at(Shot).effects.push_back({EffectType::Damage, Recipient::Self, 1});
    denied(b.start(s), Error::InvalidSetup);
    s = example();
    s.definitions.erase(Guard);
    denied(b.start(s), Error::InvalidSetup);
    s = example();
    s.intents.back().damage = -1;
    denied(b.start(s), Error::InvalidSetup);
    s.intents.clear();
    denied(b.start(s), Error::InvalidSetup);
    s.makeEnemyBehavior = [] { return std::unique_ptr<EnemyBehavior>{}; };
    denied(b.start(s), Error::InvalidSetup);
    IntentProbe probe{{train, 0}};
    s.makeEnemyBehavior = [&] { return std::make_unique<StubBehavior>(probe); };
    s.intents = {{train, 1}};
    denied(b.start(s), Error::InvalidSetup);
    CHECK(probe.created == 0);
    CHECK(!b.view(me));
    const auto start = b.start(example());
    CHECK(ok(start).version == 1 && start.events.front().sequence == 1);
    denied(b.start(example()), Error::AlreadyStarted);
}

void instances() {
    auto s = example();
    s.players.front().preset = s.players.front().deck;
    Battle b;
    const auto v = ok(b.start(s));
    const auto first = v.hand[0].card;
    const auto second = v.hand[1].card;
    CHECK(first.definition == second.definition && first.instance != second.instance);
    const auto r = b.play(me, second.instance, enemy);
    const auto now = ok(r);
    checkAccepted(r, player, second, enemy);
    CHECK(now.energy == 2 && now.enemy.health == 23 && now.discardCount == 1);
    CHECK(now.hand.size() == 3 && now.hand.front().card.instance == first.instance);
    CHECK(count(r, EventType::Played) == 1 && count(r, EventType::Energy) == 1);
    for (const auto& event : r.events) CHECK(event.card && event.card->instance == second.instance);
    denied(b.play(me, second.instance, enemy), Error::NotInHand);
}

void sameState(const View& a, const View& b) {
    CHECK(a.roleId == b.roleId && a.relicIds == b.relicIds);
    CHECK(a.parts == b.parts && a.pendingTrainShield == b.pendingTrainShield);
    CHECK(a.maxTrainDurability == b.maxTrainDurability);
    CHECK(a.battleId == b.battleId && a.round == b.round && a.version == b.version);
    CHECK(a.phase == b.phase && a.energy == b.energy && a.ended == b.ended);
    CHECK(a.drawCount == b.drawCount && a.discardCount == b.discardCount);
    CHECK(a.intent.has_value() == b.intent.has_value());
    if (a.intent) CHECK(a.intent->target == b.intent->target && a.intent->damage == b.intent->damage);
    const auto sameUnit = [](const Unit& x, const Unit& y) {
        return x.actor == y.actor && x.health == y.health && x.shield == y.shield && x.poison == y.poison;
    };
    CHECK(sameUnit(a.player, b.player) && sameUnit(a.enemy, b.enemy) && sameUnit(a.train, b.train));
    CHECK(hand(a) == hand(b));
    for (std::size_t i = 0; i < a.hand.size(); ++i) {
        CHECK(a.hand[i].card.instance == b.hand[i].card.instance);
        CHECK(a.hand[i].cost == b.hand[i].cost && a.hand[i].choices == b.hand[i].choices);
        sameEffects(a.hand[i].effects, b.hand[i].effects);
    }
}

struct InactiveAbility final : PlayerAbility {
    int& live;
    explicit InactiveAbility(int& count) : live(count) { ++live; }
    ~InactiveAbility() override { --live; }
    AbilityPlan onEvent(const AbilityContext&, const Event&) const override {
        throw std::runtime_error("Unexpected ability dispatch");
    }
};

void abilityState() {
    int live = 0;
    Battle b;
    auto s = example();
    s.train.health = 8;
    auto& pilot = s.players.front();
    for (int limit : {-1, 0, 7}) {
        s.maxTrainDurability = limit;
        denied(b.start(s), Error::InvalidSetup);
    }
    s.maxTrainDurability = 12;
    pilot.roleId = 0;
    denied(b.start(s), Error::InvalidSetup);
    pilot.roleId = 41;
    pilot.relicIds = {3, 0};
    denied(b.start(s), Error::InvalidSetup);
    pilot.relicIds = {3, 1, 3};
    denied(b.start(s), Error::InvalidSetup);
    pilot.relicIds = {3, 1, 2};
    pilot.makePlayerAbility = [] { return std::unique_ptr<PlayerAbility>{}; };
    denied(b.start(s), Error::InvalidSetup);
    CHECK(!b.view(me));

    pilot.makePlayerAbility = [&] { return std::make_unique<InactiveAbility>(live); };
    const auto opening = b.start(s);
    const auto first = ok(opening);
    CHECK(first.version == 1 && opening.events.front().sequence == 1 && live == 1);
    CHECK(first.roleId == 41 && first.relicIds == pilot.relicIds);
    CHECK(first.train.health == 8 && first.maxTrainDurability == 12);
    CHECK(first.parts == 0 && first.pendingTrainShield == 0);
    {
        Battle other;
        sameState(first, ok(other.start(s)));
        CHECK(live == 2);
        ok(other.play(me, first.hand[2].card.instance));
        const auto next = ok(other.endTurn(me));
        CHECK(next.train.health == 4 && next.maxTrainDurability == 12);
        CHECK(next.parts == 0 && next.pendingTrainShield == 0);
        sameState(first, b.view(me).value());
    }
    CHECK(live == 1);
    pilot.roleId.reset();
    pilot.relicIds.clear();
    s.maxTrainDurability = 8;
    auto copy = b.view(me).value();
    copy.roleId = 99;
    copy.relicIds.clear();
    copy.parts = copy.pendingTrainShield = copy.maxTrainDurability = 99;
    sameState(first, b.view(me).value());
}

void roster() {
    abilityState();
    Battle b;
    auto s = example();
    s.players.clear();
    denied(b.start(s), Error::InvalidSetup);

    s = example();
    const PlayerSetup second{{{Kind::Player, 55}, 10}, {Guard}, std::nullopt};
    s.players.push_back(second);
    denied(b.start(s), Error::InvalidSetup);
    s.players.back() = s.players.front();
    denied(b.start(s), Error::InvalidSetup);

    s = example();
    s.players.front().deck.clear();
    s.players.front().preset.reset();
    denied(b.start(s), Error::InvalidSetup);
    CHECK(!b.view(me));
    const auto start = b.start(example());
    CHECK(ok(start).version == 1 && start.events.front().sequence == 1);
    CHECK(!start.state->roleId && start.state->relicIds.empty());
    CHECK(start.state->parts == 0 && start.state->pendingTrainShield == 0);
    CHECK(start.state->maxTrainDurability == start.state->train.health);
}

void playerId() {
    auto s = example();
    const Actor pilot{Kind::Player, 70001};
    const Action action{s.battleId, pilot.id};
    s.players = {{{pilot, 21}, {Shot, Guard, Fortify, Gas, Cannon},
                  std::vector<Id>{Fortify, Guard, Shot, Gas, Cannon}}};
    s.intents = {{pilot, 8}, {train, 9}};
    Battle b;
    const auto start = b.start(s);
    const auto first = ok(start);
    CHECK(first.player.actor == pilot && first.player.health == 21);
    CHECK(first.train.actor == train && first.train.health == 12);
    CHECK(first.drawCount == 1 && first.energy == 3);
    CHECK(hand(first) == std::vector<Id>({Fortify, Guard, Shot, Gas}));
    CHECK(first.intent && first.intent->target == pilot);
    for (const auto& e : start.events) {
        if (e.type == EventType::Drew || e.type == EventType::Energy) CHECK(e.target == pilot);
    }

    // Once started, the battle owns its state independently of the caller.
    s.players.clear();
    s.train.health = 1;
    sameState(first, b.view(action).value());
    const auto fortify = b.play(action, first.hand[0].card.instance);
    const auto shielded = ok(fortify);
    CHECK(shielded.energy == 2 && shielded.hand.size() == 3 && shielded.discardCount == 1);
    CHECK(shielded.train.shield == 6 && shielded.player.shield == 0);
    checkAccepted(fortify, pilot, first.hand[0].card);
    CHECK(fortify.events.size() == 5);
    CHECK(fortify.events[1].type == EventType::Energy && fortify.events[1].target == pilot);
    CHECK(fortify.events[2].type == EventType::Discarded && fortify.events[2].source == pilot);
    CHECK(fortify.events[3].type == EventType::Shield && fortify.events[3].target == train);
    CHECK(fortify.events[4].type == EventType::Played && fortify.events[4].source == pilot);

    const auto guard = ok(b.play(action, first.hand[1].card.instance));
    CHECK(guard.player.shield == 5 && guard.train.shield == 6 && guard.energy == 1);
    const auto next = ok(b.endTurn(action));
    CHECK(next.player.actor == pilot && next.player.health == 18 && next.player.shield == 0);
    CHECK(next.train.health == 12 && next.train.shield == 0);
    CHECK(next.round == 2 && next.energy == 3 && next.hand.size() == 4);
    CHECK(next.hand.front().card.definition == Cannon && next.drawCount == 1);
    const auto third = ok(b.endTurn(action));
    CHECK(third.train.health == 3 && third.player.health == 18);
}

void invalidPlayer() {
    Battle b;
    auto s = example();
    s.intents = {{train, 1}};  // Invalid identity must fail even without a player-targeted intent.
    s.players.front().unit.actor.id = 0;
    denied(b.start(s), Error::InvalidSetup);
    s.players.front().unit.actor = enemy;
    denied(b.start(s), Error::InvalidSetup);
    s.players.front().unit.actor = player;
    s.intents = {{{Kind::Player, 99}, 8}};
    denied(b.start(s), Error::InvalidSetup);

    const auto start = b.start(example());
    const auto before = ok(start);
    const auto shot = before.hand.front().card.instance;
    for (Id id : {Id{0}, Id{1}, train.id, enemy.id, Id{70001}}) {
        const Action invalid{me.battleId, id};
        CHECK(!b.view(invalid));
        denied(b.play(invalid, shot, enemy), Error::WrongPlayer);
        denied(b.endTurn(invalid), Error::WrongPlayer);
        CHECK(!b.view(invalid));
        sameState(before, b.view(me).value());
    }
    const auto accepted = b.play(me, shot, enemy);
    CHECK(ok(accepted).version == before.version + 1);
    CHECK(accepted.events.front().sequence == start.events.back().sequence + 1);
}

void sameStep(const Reply& left, const Reply& right) {
    sameState(ok(left), ok(right));
    CHECK(left.events.size() == right.events.size());
    for (std::size_t j = 0; j < left.events.size(); ++j) {
        const auto& x = left.events[j];
        const auto& y = right.events[j];
        CHECK(x.sequence == y.sequence && x.type == y.type);
        CHECK(x.source == y.source && x.target == y.target && x.before == y.before && x.after == y.after);
        CHECK(x.card.has_value() == y.card.has_value());
        if (x.card) CHECK(x.card->instance == y.card->instance && x.card->definition == y.card->definition);
    }
}

void intentRollback(bool withAbility) {
    int live = 0;
    auto fixed = example();
    fixed.players.front().deck = {Shot, Guard, Fortify, Gas};
    fixed.players.front().preset.reset();  // Shuffle on start and every subsequent round.
    fixed.intents = {{train, 1}};
    if (withAbility) {
        fixed.maxTrainDurability = 18;
        fixed.players.front().roleId = 42;
        fixed.players.front().relicIds = {2, 1};
    }
    auto dynamic = fixed;
    if (withAbility) {
        dynamic.players.front().makePlayerAbility = [&] {
            return std::make_unique<InactiveAbility>(live);
        };
    }
    dynamic.intents.clear();
    IntentProbe probe{{train, 1}};
    dynamic.makeEnemyBehavior = [&] { return std::make_unique<StubBehavior>(probe); };
    Battle b, control;
    const std::vector<Intent> invalid{
        {enemy, 0}, {{Kind::Player, 999}, 1}, {{Kind::Train, player.id}, 2}, {train, -1}};
    for (const auto& intent : invalid) {
        probe.answer = intent;
        denied(b.start(dynamic), Error::InvalidIntent);
        CHECK(!b.view(me) && live == 0);
    }
    probe.answer = fixed.intents.front();
    const auto start = b.start(dynamic);
    sameStep(start, control.start(fixed));
    CHECK(start.events.front().sequence == 1 && start.state->version == 1);
    const auto& cards = start.state->hand;
    const auto gas = std::find_if(cards.begin(), cards.end(), [](const CardView& c) {
        return c.card.definition == Gas;
    });
    CHECK(gas != cards.end());
    sameStep(b.play(me, gas->card.instance, enemy), control.play(me, gas->card.instance, enemy));
    const auto before = b.view(me).value();
    for (const auto& intent : invalid) {
        probe.answer = intent;
        denied(b.endTurn(me), Error::InvalidIntent);
        sameState(before, b.view(me).value());
        CHECK(probe.calls.back().round == 2 && probe.calls.back().train.health == 11);
        CHECK(probe.calls.back().enemy.health == 24 && probe.calls.back().enemy.poison == 3);
    }
    probe.answer = fixed.intents.front();
    for (int i = 0; i < 5; ++i) {
        const auto retry = b.endTurn(me);
        sameStep(retry, control.endTurn(me));
        CHECK(count(retry, EventType::Shuffled) == 1);
        CHECK(live == (withAbility ? 1 : 0));
    }
}

void rejection() {
    intentRollback(false);
    intentRollback(true);
    Battle b;
    Battle control;
    auto s = example();
    s.intents = {{train, 0}};
    auto v = ok(b.start(s));
    ok(control.start(s));
    const Id shot = v.hand[0].card.instance;
    CHECK(!b.view({43, player.id}) && !b.view({42, 88}));
    denied(b.play({43, player.id}, shot, enemy), Error::WrongBattle);
    denied(b.endTurn({42, 88}), Error::WrongPlayer);
    denied(b.play({42, 88}, shot, enemy), Error::WrongPlayer);
    denied(b.play(me, shot), Error::InvalidTarget);
    denied(b.play(me, shot, train), Error::InvalidTarget);
    denied(b.play(me, shot, Actor{Kind::Enemy, 100}), Error::InvalidTarget);
    denied(b.play(me, v.hand[2].card.instance, enemy), Error::InvalidTarget);
    sameState(v, b.view(me).value());
    for (int index : {0, 1, 2}) {
        const auto target = index == 0 ? std::optional<Actor>(enemy) : std::nullopt;
        ok(b.play(me, v.hand[index].card.instance, target));
        ok(control.play(me, v.hand[index].card.instance, target));
    }
    denied(b.play(me, shot, enemy), Error::NotInHand);
    denied(b.play(me, v.hand[3].card.instance, enemy), Error::InsufficientEnergy);
    sameState(control.view(me).value(), b.view(me).value());
    for (int i = 0; i < 6; ++i) {
        const auto actual = b.endTurn(me);
        const auto expected = control.endTurn(me);
        sameState(ok(expected), ok(actual));
        CHECK(actual.events.back().sequence == expected.events.back().sequence);
    }
}

void piles() {
    auto s = example();
    s.intents = {{player, 0}};
    s.players.front().deck.push_back(Gas);
    s.players.front().preset->push_back(Gas);
    Battle b;
    const auto first = ok(b.start(s));
    const auto second = ok(b.endTurn(me));
    CHECK(second.drawCount == 1 && second.discardCount == 4);
    const auto round = b.endTurn(me);
    const auto third = ok(round);
    CHECK(third.drawCount == 5 && third.discardCount == 0 && third.hand.size() == 4);
    CHECK(third.hand.front().card.definition == Gas && count(round, EventType::Shuffled) == 1);
    std::vector<EventType> order;
    for (const auto& event : round.events) {
        if (event.type == EventType::Drew || event.type == EventType::Shuffled) order.push_back(event.type);
    }
    CHECK(order == std::vector<EventType>({EventType::Drew, EventType::Shuffled, EventType::Drew,
                                          EventType::Drew, EventType::Drew}));
    std::map<Id, Id> instances;
    for (const auto& v : {first, second}) {
        for (const auto& c : v.hand) instances.emplace(c.card.instance, c.card.definition);
    }
    CHECK(instances.size() == 8 && !instances.count(third.hand[0].card.instance));
    for (std::size_t i = 1; i < third.hand.size(); ++i) {
        const auto c = third.hand[i].card;
        CHECK(instances.at(c.instance) == c.definition);
        instances.erase(c.instance);
    }

    Battle shortDeck;
    s.players.front().deck = {Guard};
    s.players.front().preset = s.players.front().deck;
    const auto single = ok(shortDeck.start(s));
    CHECK(single.hand.size() == 1 && single.drawCount == 0 && single.discardCount == 0);
    const auto again = ok(shortDeck.endTurn(me));
    CHECK(again.hand.size() == 1 && again.hand[0].card.instance == single.hand[0].card.instance);
}

void shields() {
    auto s = example();
    s.players.front().unit.shield = 2;
    s.train.shield = 12;
    s.enemy.shield = 7;
    Battle b;
    auto v = ok(b.start(s));
    CHECK(v.player.shield == 2 && v.train.shield == 12 && v.enemy.shield == 7);
    sameEffects(v.hand[0].effects, {{EffectType::Damage, Recipient::SelectedEnemy, 5}});
    v = ok(b.play(me, v.hand[0].card.instance, enemy));
    CHECK(v.enemy.health == 28 && v.enemy.shield == 2);
    v = ok(b.play(me, v.hand[0].card.instance));
    CHECK(v.player.shield == 7 && v.train.shield == 12);
    v = ok(b.play(me, v.hand.back().card.instance, enemy));
    CHECK(v.enemy.poison == 4);
    v = ok(b.endTurn(me));
    CHECK(v.enemy.health == 24 && v.enemy.shield == 0 && v.enemy.poison == 3);
    CHECK(v.player.shield == 0 && v.train.shield == 0 && v.train.health == 12);
    ok(b.play(me, v.hand[2].card.instance));
    v = ok(b.endTurn(me));
    CHECK(v.player.health == 10 && v.player.shield == 0 && v.enemy.poison == 2);

    Battle stacking;
    s.players.front().deck = {Gas, Gas};
    s.players.front().preset = s.players.front().deck;
    v = ok(stacking.start(s));
    ok(stacking.play(me, v.hand[0].card.instance, enemy));
    CHECK(ok(stacking.play(me, v.hand[1].card.instance, enemy)).enemy.poison == 8);
    v = ok(stacking.endTurn(me));
    CHECK(v.enemy.health == 20 && v.enemy.poison == 7);
}

void lethal() {
    for (Actor victim : {train, player}) {
        auto s = example();
        s.train.health = 8;
        s.train.shield = 6;
        s.intents = {{victim, 14}};
        Battle b;
        ok(b.start(s));
        const auto r = b.endTurn(me);
        const auto v = ok(r);
        CHECK(r.result && r.result->battleId == me.battleId);
        CHECK(r.result->outcome == (victim == train ? Outcome::TrainLost : Outcome::PlayerLost));
        CHECK(r.result->durability == (victim == train ? 0 : 8));
        CHECK(r.result->playerHealth == (victim == player ? 0 : 14));
        CHECK(v.phase == Phase::Finished && !v.intent && count(r, EventType::RoundEnded) == 0);
        denied(b.play(me, 1, enemy), Error::Finished);
        denied(b.endTurn(me), Error::Finished);
        sameState(v, b.view(me).value());
    }
    // A synthetic combination checks effect ordering without adding a sixth card.
    auto s = example();
    s.definitions.at(Shot).effects.push_back({EffectType::Shield, Recipient::Train, 6});
    for (int health : {5, 6}) {
        s.enemy.health = health;
        Battle b;
        const auto start = b.start(s);
        const auto v = ok(start);
        const auto& combo = v.hand.front();
        const auto id = combo.card.instance;
        CHECK(combo.cost == 1 && combo.choices == std::vector<Actor>{enemy});
        sameEffects(combo.effects, {{EffectType::Damage, Recipient::SelectedEnemy, 5},
                                    {EffectType::Shield, Recipient::Train, 6}});
        auto copy = b.view(me).value();
        sameState(v, copy);
        copy.hand.front().effects.front().amount = 99;
        copy.hand.front().effects.pop_back();
        sameState(v, b.view(me).value());
        denied(b.play(me, id, train), Error::InvalidTarget);
        sameState(v, b.view(me).value());
        const auto r = b.play(me, id, enemy);
        const auto next = ok(r);
        checkAccepted(r, player, combo.card, enemy);
        CHECK(r.events.front().sequence == start.events.back().sequence + 1);
        CHECK(r.events.size() == 6);
        CHECK(r.events[1].type == EventType::Energy && r.events[2].type == EventType::Discarded);
        CHECK(r.events[3].type == EventType::Health && r.events[3].target == enemy);
        CHECK(next.version == v.version + 1 && next.energy == v.energy - 1);
        CHECK(next.enemy.health == health - 5);
        CHECK(next.train.shield == (health == 5 ? 0 : 6));
        CHECK(count(r, EventType::Played) == (health == 5 ? 0u : 1u));
        if (health == 5) {
            CHECK(r.events[4].type == EventType::PhaseChanged && r.events[5].type == EventType::Finished);
            CHECK(r.result && r.result->outcome == Outcome::Victory);
        } else {
            CHECK(r.events[4].type == EventType::Shield && r.events[4].target == train);
            CHECK(r.events[5].type == EventType::Played && r.events[5].target == enemy);
        }
    }
}

void replay() {
    auto s = example();
    s.players.front().preset.reset();
    s.intents = {{train, 0}};
    Battle a, b;
    auto left = a.start(s);
    auto right = b.start(s);
    CHECK(count(left, EventType::Shuffled) == 1);
    std::vector<Id> opening;
    for (const auto& c : ok(left).hand) opening.push_back(c.card.instance);
    bool differs = false;
    for (unsigned seed = 1; seed <= 4; ++seed) {
        Battle other;
        s.seed = seed;
        std::vector<Id> order;
        for (const auto& c : ok(other.start(s)).hand) order.push_back(c.card.instance);
        if (order != opening) differs = true;
    }
    CHECK(differs);
    for (int i = 0; i < 12; ++i) {
        sameStep(left, right);
        auto copy = a.view(me).value();
        copy.hand.clear();
        sameState(a.view(me).value(), b.view(me).value());
        left = a.endTurn(me);
        right = b.endTurn(me);
    }
}

}  // namespace

int main(int argc, char** argv) {
    const std::map<std::string, void(*)()> cases{
        {"scenario", scenario}, {"setup", setup}, {"instances", instances}, {"rejection", rejection},
        {"roster", roster}, {"player_id", playerId}, {"invalid_player", invalidPlayer},
        {"piles", piles}, {"shields", shields}, {"lethal", lethal}, {"replay", replay}};
    if (argc != 2 || !cases.count(argv[1])) return 2;
    try {
        cases.at(argv[1])();
        std::cout << argv[1] << " passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
