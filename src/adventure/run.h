#pragma once

#include "app/battle_session.h"
#include <random>

namespace adventure {

enum class Step { FirstBattle, Reward, Route, Supply, SecondBattle, Summary };
enum class Station { None, Repair, Supply };

// Each scene captures the run and its current revision. A revision is consumed
// once, even if successive BattleHosts both assign battleId 1.
class Run {
public:
    using Revision = std::uint64_t;
    static constexpr int repairLimit = 4;
    static constexpr int stationShield = 10;

    Run(app::Seat starter, std::uint32_t rewardSeed);
    Step step() const { return step_; }
    Revision revision() const { return revision_; }
    Station station() const { return station_; }
    const app::Seat& seat() const { return seat_; }
    const app::TrainCondition& train() const { return train_; }
    const content::Character& character() const;
    const std::vector<battle::Id>& choices() const { return choices_; }
    const std::vector<battle::Id>& rewards() const { return rewards_; }
    std::optional<battle::Outcome> outcome() const { return outcome_; }
    int repairAmount() const;

    bool finishBattle(Revision expected, const battle::Result& result);
    bool pick(Revision expected, battle::Id card);
    bool visit(Revision expected, Station station);
    bool restart(Revision expected);

private:
    void advance(Step next);
    void offerCards(bool supply);
    void depart();

    app::Seat seat_;
    app::TrainCondition train_;
    std::mt19937 random_;
    Step step_ = Step::FirstBattle;
    Revision revision_ = 0;
    Station station_ = Station::None;
    std::vector<battle::Id> choices_, rewards_;
    std::optional<battle::Outcome> outcome_;
};
} // namespace adventure
