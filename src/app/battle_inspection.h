#pragma once
#include "core/battle.h"

#include <map>
#include <string>

namespace app {
using CardCounts = std::map<battle::Id, int>;

// Derived from one endpoint's own events. Never retain instances or draw order.
class PersonalPiles {
public:
    void open(const std::vector<battle::Id>& deck);
    void observe(const battle::View& view, const std::vector<battle::Event>& events);
    const CardCounts& draw() const { return draw_; }
    const CardCounts& discard() const { return discard_; }
    bool initialized() const { return !deck_.empty(); }
    bool complete() const { return complete_; }
private:
    CardCounts deck_, draw_, discard_;
    bool complete_ = false;
};

struct CardInfo {
    std::string name, compact, detail, unavailable;
};
CardInfo inspect(const battle::CardView& card, const battle::View& view);
std::string cardRules(battle::Id id);
bool researcherHasCatalyst();
std::string skillText(battle::Id role);
} // namespace app
