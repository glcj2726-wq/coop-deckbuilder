#include "adventure/raider_behavior.h"

namespace adventure {

battle::Intent RaiderBehavior::chooseIntent(const battle::IntentContext& ctx) const {
    // The opening salvo always targets the train, even after a costly encounter.
    if (ctx.round == 1) return {ctx.train.actor, 10};

    constexpr int pursuitThreshold = 4;
    if (ctx.train.health <= pursuitThreshold) return {ctx.train.actor, 4};
    return {ctx.player.actor, 9};
}

}  // namespace adventure
