#pragma once

#include "adventure/raider_behavior.h"
#include <stdexcept>

namespace adventure {

enum class EnemyType { Raider, TrackBreaker, ArmoredCommander };

// Temporary adapter for #30. Replace the two aliases here when their behaviors arrive.
// Unit identity belongs to the encounter, never to the art or the enemy type.
inline void configureEnemy(battle::Setup& setup, EnemyType type, battle::Id enemyId) {
    switch (type) {
    case EnemyType::Raider:
    case EnemyType::TrackBreaker:
    case EnemyType::ArmoredCommander:
        configureRaider(setup, enemyId);
        return;
    }
    throw std::invalid_argument("Unknown enemy type");
}

} // namespace adventure
