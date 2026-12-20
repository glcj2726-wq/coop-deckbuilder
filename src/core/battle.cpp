#include "battle.h"

#include <algorithm>
#include <limits>
#include <set>
#include <utility>

namespace battle {
namespace {

bool needsTarget(const Definition& def) {
    return std::any_of(def.effects.begin(), def.effects.end(), [](const Effect& e) {
        return e.recipient == Recipient::SelectedEnemy;
    });
}

bool valid(const Effect& e) {
    if (e.amount <= 0) return false;
    switch (e.type) {
    case EffectType::Damage:
    case EffectType::Poison:
        return e.recipient == Recipient::SelectedEnemy;
    case EffectType::Shield:
        return e.recipient == Recipient::Self || e.recipient == Recipient::Train;
    }
    return false;
}

bool validIntent(const Intent& intent, Actor player, Actor train) {
    return intent.damage >= 0 && (intent.target == player || intent.target == train);
}

bool validSetup(const Setup& s) {
    const auto unitOk = [](const Unit& unit, Kind kind) {
        return unit.actor.kind == kind && unit.actor.id != 0 && unit.health > 0 &&
               unit.shield >= 0 && unit.poison == 0;
    };
    if (s.players.size() != 1) return false;
    const auto& player = s.players.front();
    if (!s.battleId || !unitOk(player.unit, Kind::Player) || !unitOk(s.train, Kind::Train) ||
        !unitOk(s.enemy, Kind::Enemy) || player.deck.empty()) {
        return false;
    }
    if (s.maxTrainDurability && *s.maxTrainDurability < s.train.health) return false;
    if (player.roleId == 0) return false;
    std::set<Id> equipped;
    for (Id id : player.relicIds) {
        if (!id || !equipped.insert(id).second) return false;
    }
    const bool fixed = !s.intents.empty();
    if (fixed == static_cast<bool>(s.makeEnemyBehavior)) return false;
    for (const auto& intent : s.intents) {
        if (!validIntent(intent, player.unit.actor, s.train.actor)) return false;
    }
    for (const auto& [id, def] : s.definitions) {
        if (!id || def.cost < 0 || def.effects.empty() ||
            !std::all_of(def.effects.begin(), def.effects.end(), valid)) return false;
    }
    for (Id id : player.deck) {
        if (!s.definitions.count(id)) return false;
    }
    return true;
}

int increase(int value, int amount) {
    return value + std::min(amount, std::numeric_limits<int>::max() - value);
}

}  // namespace

Reply Battle::start(const Setup& setup) {
    if (phase_ != Phase::Idle) return reject(Error::AlreadyStarted);
    if (!validSetup(setup)) return reject(Error::InvalidSetup);

    const auto& config = setup.players.front();
    auto order = config.deck;
    if (config.preset) {
        auto sorted = *config.preset;
        std::sort(order.begin(), order.end());
        std::sort(sorted.begin(), sorted.end());
        if (order != sorted) return reject(Error::InvalidPreset);
        order = *config.preset;
    }

    // Keep this battle idle until the first announcement succeeds.
    Battle next;
    if (setup.makeEnemyBehavior) {
        next.behavior_ = setup.makeEnemyBehavior();
        if (!next.behavior_) return reject(Error::InvalidSetup);
    }
    next.id_ = setup.battleId;
    auto& player = next.players_.try_emplace(config.unit.actor.id).first->second;
    player.unit = config.unit;
    player.roleId = config.roleId;
    player.relicIds = config.relicIds;
    if (config.makePlayerAbility) {
        player.ability = config.makePlayerAbility();
        if (!player.ability) return reject(Error::InvalidSetup);
    }
    next.train_ = setup.train;
    next.maxTrainDurability_ = setup.maxTrainDurability.value_or(setup.train.health);
    next.enemy_ = setup.enemy;
    next.definitions_ = setup.definitions;
    next.intents_ = setup.intents;
    next.shuffleRng_.seed(setup.seed);
    // The back of the draw pile is the next card. Assign IDs before shuffling.
    for (std::size_t i = order.size(); i > 0; --i) {
        player.draw.push_back({order[i - 1], static_cast<Id>(i)});
    }
    next.emit(EventType::Started);
    if (!config.preset) next.shuffle(player);
    auto reply = next.beginRound(player);
    if (reply.error == Error::None) *this = std::move(next);
    return reply;
}

std::optional<View> Battle::view(Action viewer) const {
    if (phase_ == Phase::Idle || viewer.battleId != id_) return std::nullopt;
    const auto it = players_.find(viewer.playerId);
    if (it == players_.end()) return std::nullopt;
    const auto& player = it->second;

    View snapshot{id_, version_, round_, phase_, player.unit, train_, enemy_,
                  player.energy, player.ended, {}, player.draw.size(),
                  player.discard.size(), announced_, player.roleId, player.relicIds,
                  player.parts, player.pendingTrainShield, maxTrainDurability_};
    for (Card card : player.hand) {
        const auto& def = definitions_.at(card.definition);
        CardView item{card, def.cost, {}, def.effects};
        if (phase_ == Phase::Player && needsTarget(def)) {
            item.choices.push_back(enemy_.actor);
        }
        snapshot.hand.push_back(std::move(item));
    }
    return snapshot;
}

Error Battle::check(Action actor) const {
    if (phase_ == Phase::Idle) return Error::NotStarted;
    if (actor.battleId != id_) return Error::WrongBattle;
    const auto it = players_.find(actor.playerId);
    if (it == players_.end()) return Error::WrongPlayer;
    if (phase_ == Phase::Finished) return Error::Finished;
    if (phase_ != Phase::Player || it->second.ended) return Error::WrongPhase;
    return Error::None;
}

Reply Battle::reject(Error error) const {
    Reply reply;
    reply.error = error;
    return reply;
}

Reply Battle::accepted(const PlayerState& player) {
    ++version_;
    Reply reply;
    reply.state = view({id_, player.unit.actor.id});
    reply.events.swap(events_);
    if (phase_ == Phase::Finished) {
        const auto outcome = player.unit.health == 0 ? Outcome::PlayerLost :
                             train_.health == 0 ? Outcome::TrainLost : Outcome::Victory;
        reply.result = Result{id_, outcome, player.unit.health, train_.health};
    }
    return reply;
}

void Battle::emit(EventType type, Actor source, Actor target, int before, int after,
                  std::optional<Card> card) {
    events_.push_back({++sequence_, type, source, target, before, after, card});
}

void Battle::changePhase(Phase next) {
    emit(EventType::PhaseChanged, {}, {}, static_cast<int>(phase_), static_cast<int>(next));
    phase_ = next;
}

void Battle::change(int& value, int next, EventType type, Actor source, Actor target,
                    std::optional<Card> card) {
    if (value != next) emit(type, source, target, value, next, card);
    value = next;
}

void Battle::shuffle(PlayerState& player) {
    std::shuffle(player.draw.begin(), player.draw.end(), shuffleRng_);
    emit(EventType::Shuffled, {}, player.unit.actor);
}

Reply Battle::beginRound(PlayerState& player) {
    changePhase(Phase::RoundStart);
    if (++round_ > 1) {
        change(player.unit.shield, 0, EventType::Shield, {}, player.unit.actor);
        change(train_.shield, 0, EventType::Shield, {}, train_.actor);
    }
    player.ended = false;
    change(player.energy, 3, EventType::Energy, {}, player.unit.actor);
    for (int i = 0; i < 4; ++i) {
        if (player.draw.empty()) {
            if (player.discard.empty()) break;
            player.draw.swap(player.discard);
            shuffle(player);
        }
        const Card card = player.draw.back();
        player.draw.pop_back();
        player.hand.push_back(card);
        emit(EventType::Drew, {}, player.unit.actor, 0, 0, card);
    }
    const Intent intent = behavior_
        ? behavior_->chooseIntent({round_, player.unit, train_, enemy_})
        : intents_[(round_ - 1) % intents_.size()];
    if (!validIntent(intent, player.unit.actor, train_.actor)) return reject(Error::InvalidIntent);
    announced_ = intent;
    emit(EventType::Announced, enemy_.actor, announced_->target, 0, announced_->damage);
    changePhase(Phase::Player);
    return accepted(player);
}

void Battle::damage(Unit& target, int amount, Actor source, std::optional<Card> card) {
    const int absorbed = std::min(amount, target.shield);
    change(target.shield, target.shield - absorbed, EventType::Shield, source, target.actor, card);
    change(target.health, std::max(0, target.health - (amount - absorbed)),
           EventType::Health, source, target.actor, card);
}

void Battle::apply(PlayerState& player, const Effect& effect, Card card) {
    const auto source = player.unit.actor;
    switch (effect.type) {
    case EffectType::Damage:
        damage(enemy_, effect.amount, source, card);
        break;
    case EffectType::Shield: {
        auto& target = effect.recipient == Recipient::Self ? player.unit : train_;
        change(target.shield, increase(target.shield, effect.amount),
               EventType::Shield, source, target.actor, card);
        break;
    }
    case EffectType::Poison:
        change(enemy_.poison, increase(enemy_.poison, effect.amount),
               EventType::Poison, source, enemy_.actor, card);
        break;
    }
}

bool Battle::finishIfNeeded(const PlayerState& player) {
    if (player.unit.health && train_.health && enemy_.health) return false;
    announced_.reset();
    changePhase(Phase::Finished);
    emit(EventType::Finished);
    return true;
}

Reply Battle::play(Action actor, Id instance, std::optional<Actor> target) {
    const Error error = check(actor);
    if (error != Error::None) return reject(error);
    auto& player = players_.at(actor.playerId);
    auto& hand = player.hand;
    const auto it = std::find_if(hand.begin(), hand.end(), [instance](Card c) {
        return c.instance == instance;
    });
    if (it == hand.end()) return reject(Error::NotInHand);
    const Card card = *it;
    const auto& def = definitions_.at(card.definition);
    if (player.energy < def.cost) return reject(Error::InsufficientEnergy);
    if (needsTarget(def) != target.has_value() ||
        (target && !(*target == enemy_.actor && enemy_.health > 0))) {
        return reject(Error::InvalidTarget);
    }

    // Validation of the entire action precedes all mutations.
    const Actor source = player.unit.actor;
    emit(EventType::PlayAccepted, source, target.value_or(Actor{}), 0, 0, card);
    change(player.energy, player.energy - def.cost, EventType::Energy, source, source, card);
    hand.erase(it);
    player.discard.push_back(card);
    emit(EventType::Discarded, source, source, 0, 0, card);
    for (const Effect& effect : def.effects) {
        apply(player, effect, card);
        if (finishIfNeeded(player)) return accepted(player);
    }
    const Actor automatic = def.effects.front().recipient == Recipient::Train ? train_.actor : source;
    emit(EventType::Played, source, target.value_or(automatic), 0, 0, card);
    return accepted(player);
}

Reply Battle::endTurn(Action actor) {
    const Error error = check(actor);
    if (error != Error::None) return reject(error);
    if (!behavior_) return resolveTurn(players_.at(actor.playerId));

    // Only a dynamic choice can fail after damage, discards and shuffling.
    Battle next = *this;
    auto reply = next.resolveTurn(next.players_.at(actor.playerId));
    if (reply.error == Error::None) *this = std::move(next);
    return reply;
}

Reply Battle::resolveTurn(PlayerState& player) {
    const auto source = player.unit.actor;
    player.ended = true;
    emit(EventType::Ended, source);
    for (const Card card : player.hand) {
        player.discard.push_back(card);
        emit(EventType::Discarded, source, source, 0, 0, card);
    }
    player.hand.clear();

    changePhase(Phase::Enemy);
    const Intent action = *announced_;
    announced_.reset();
    change(enemy_.shield, 0, EventType::Shield, {}, enemy_.actor);
    if (enemy_.poison > 0) {
        change(enemy_.health, std::max(0, enemy_.health - enemy_.poison),
               EventType::Health, source, enemy_.actor);
        change(enemy_.poison, enemy_.poison - 1, EventType::Poison, source, enemy_.actor);
        if (enemy_.health == 0) {
            emit(EventType::AttackCancelled, enemy_.actor, action.target);
            finishIfNeeded(player);
            return accepted(player);
        }
    }
    Unit& target = action.target == train_.actor ? train_ : players_.at(action.target.id).unit;
    damage(target, action.damage, enemy_.actor);
    if (finishIfNeeded(player)) return accepted(player);

    changePhase(Phase::RoundEnd);
    emit(EventType::RoundEnded);
    return beginRound(player);
}

}  // namespace battle
