#pragma once

#include "core/battle.h"

namespace adventure {

class RaiderBehavior final : public battle::EnemyBehavior {
public:
    battle::Intent chooseIntent(const battle::IntentContext& ctx) const override;
};

}  // namespace adventure
