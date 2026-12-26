#include "app/battle_inspection.h"
#include "content/battle_adapter.h"

namespace app {
using namespace battle;
using std::to_string;

void PersonalPiles::open(const std::vector<Id>& deck) {
    *this = {};
    for (const auto id : deck) ++deck_[id];
}

void PersonalPiles::observe(const View& view, const std::vector<Event>& events) {
    for (const auto& e : events) {
        if (!(e.target == view.player.actor)) continue;
        if (e.type == EventType::Shuffled) discard_.clear();
        if (e.type == EventType::Discarded && e.card) ++discard_[e.card->definition];
    }
    // The initial deck is a multiset. A stale refresh may lack discard events:
    // suppress both pile lists if the snapshot cannot be reconciled.
    complete_ = false;
    draw_ = deck_;
    const auto take = [this](Id id, int copies) {
        auto it = draw_.find(id);
        if (it == draw_.end() || it->second < copies) return false;
        if ((it->second -= copies) == 0) draw_.erase(it);
        return true;
    };
    for (const auto& item : view.hand)
        if (!take(item.card.definition,1)) return;
    std::size_t discarded = 0, drawn = 0;
    for (const auto& [id,n] : discard_) {
        if (!take(id,n)) return;
        discarded += n;
    }
    for (const auto& item : draw_) drawn += item.second;
    complete_ = drawn == view.drawCount && discarded == view.discardCount;
}

std::string cardRules(Id id) {
    const auto& card = content::catalog().definitions.at(id);
    auto text = content::cardLabel(id,card.effects).description;
    const auto comma = text.find("，");
    if (comma != std::string::npos) text.replace(comma,std::string("，").size(),"\n");
    const auto stop = text.find("。");
    if (stop != std::string::npos && stop+std::string("。").size()<text.size())
        text.insert(stop+std::string("。").size(),"\n");
    return text;
}

std::string skillText(Id role) {
    if (role == 1) return "每打出一张给列车加盾的牌得 1 个零件，集满 3 个自动消耗，修复 4 点耐久。";
    if (role == 2) return "打出施毒牌积累毒层。敌人行动前，按毒层数扣血，再减少 1 层。";
    return "此角色暂无能力说明。";
}

CardInfo inspect(const CardView& card, const View& view) {
    CardInfo info;
    const auto id = card.card.definition;
    const auto& names = content::catalog().names;
    const auto name = names.find(id);
    info.name = id == content::catalystId ? content::catalystLabel().name :
                name == names.end() ? "卡牌 "+to_string(id) : name->second;
    for (const auto& e : card.effects) {
        const auto n = to_string(e.amount);
        if (!info.compact.empty()) info.compact += "\n";
        if (!info.detail.empty()) info.detail += "，";
        if (e.type == EffectType::Detonate) {
            // CardView already holds the total, before shields, even on a lethal play.
            if (!view.enemy.poison) info.unavailable = "无毒，无法催化";
            info.compact = view.enemy.poison ? "清毒 · "+n+" 伤害" : "无毒 · 不可用";
            info.detail = "消耗全部 "+to_string(view.enemy.poison)+" 层毒，抵盾前伤害 "+n;
            continue;
        }
        const std::string who = e.recipient == Recipient::Train ? "列车" :
                                e.recipient == Recipient::Self ? "自己" : "敌人";
        const auto unit = e.type == EffectType::Shield ? " 盾" :
                          e.type == EffectType::Damage ? " 伤害" : " 层毒";
        info.compact += who+" · "+n+unit;
        info.detail += who+(e.type == EffectType::Damage ? "受到 " : "获得 ")+n+unit;
    }
    if (info.unavailable.empty() && card.cost>view.energy) info.unavailable = "能量不足";
    return info;
}
} // namespace app
