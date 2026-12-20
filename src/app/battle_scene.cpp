#include "battle_scene.h"
#include "app/ui/train_stage.h"
#include "adventure/raider_behavior.h"
#include "content/catalog.h"

namespace {
using namespace cocos2d;
using namespace railui;
using namespace battle;
using std::string;
using std::to_string;

constexpr int enemyMax = 28;
constexpr int pageSize = 10;
const Rect enemyArea(710,212,230,226);

string nameOf(Actor actor) {
    switch (actor.kind) {
    case Kind::Player: return "工程师";
    case Kind::Train: return "列车";
    case Kind::Enemy: return "掠夺者";
    default: return "系统";
    }
}

CardData describe(const CardView& item) {
    static const char* files[] = {"", "01-shot", "02-cannon", "03-guard",
                                  "04-brace", "05-gas", "06-cover", "07-corrosion"};
    const auto id = item.card.definition;
    CardData data{content::catalog().names.at(id),to_string(item.cost),"",""};
    if (id < std::size(files)) data.image = string("train/cards/")+files[id]+".png";
    for (const auto& effect : item.effects) {
        if (!data.effect.empty()) data.effect += "\n";
        data.effect += effect.recipient == Recipient::Train ? "列车" :
                       effect.recipient == Recipient::Self ? "自己" : "敌人";
        data.effect += " · " + to_string(effect.amount);
        data.effect += effect.type == EffectType::Shield ? " 盾" :
                       effect.type == EffectType::Damage ? " 伤害" : " 层毒";
    }
    return data;
}

// Use the core's sequence numbers. Played is not a second play, and is absent on lethal hits.
string explain(const battle::Event& e) {
    using T = battle::EventType;
    const auto source = nameOf(e.source), target = nameOf(e.target);
    const auto delta = to_string(e.before)+" → "+to_string(e.after);
    switch (e.type) {
    case T::Started: return "战斗开始";
    case T::Shuffled: return "洗牌";
    case T::Announced: return "预告   掠夺者将攻击"+target+"   "+to_string(e.after);
    case T::PlayAccepted:
        return source+"打出「"+content::catalog().names.at(e.card->definition)+"」"+
               (e.target.kind == Kind::System ? "" : "指向"+target);
    case T::Energy: return "能量   "+delta;
    case T::Shield:
        return (e.source.kind == Kind::System ? "回合清盾" :
                e.after > e.before ? source+"加盾" : source+"攻击被抵挡")+"   "+target+"护盾 "+delta;
    case T::Health:
        return (e.target.kind == Kind::Enemy && !e.card ? "毒伤" : source+"攻击")+
               "   "+target+(e.target.kind == Kind::Train ? "耐久 " : "生命 ")+delta;
    case T::Poison: return (e.card ? source+"施毒" : "毒层衰减")+"   "+target+"中毒 "+delta;
    case T::Ended: return "工程师结束回合";
    case T::AttackCancelled: return "掠夺者中毒身亡，取消对"+target+"的攻击";
    case T::Finished: return "战斗结束";
    default: return {};
    }
}

class BattleScene final : public TrainStage {
    Battle fight_;
    battle::Action actor_{0,1};
    std::uint32_t seed_;
    battle::View state_{};
    std::optional<Result> result_;
    std::optional<Id> selected_;
    std::vector<string> history_;
    bool reading_ = false;

    void restart() {
        fight_ = Battle{};
        history_.clear();
        selected_.reset();
        result_.reset();
        reading_ = false;
        const auto& catalog = content::catalog();
        Setup setup;
        setup.battleId = ++actor_.battleId;
        setup.players.push_back(catalog.starter(content::Role::Engineer,actor_.playerId));
        setup.train = {{Kind::Train,1},12};
        setup.enemy = {{Kind::Enemy,1},enemyMax};
        setup.definitions = catalog.definitions;
        setup.seed = seed_;
        setup.makeEnemyBehavior = [] { return std::make_unique<adventure::RaiderBehavior>(); };
        receive(fight_.start(setup));
    }

    void receive(const Reply& reply) {
        if (!reply.state) {
            if (reply.error == battle::Error::InsufficientEnergy) render("能量不足，未出牌");
            else if (reply.error == battle::Error::InvalidTarget) render("目标无效，请点击掠夺者");
            else addChild(Dialog::create(getContentSize(),"操作失败",
                "核心错误 "+to_string(static_cast<int>(reply.error))),100);
            return;
        }
        selected_.reset();
        state_ = *reply.state;
        result_ = reply.result;
        for (const auto& e : reply.events) {
            const auto line = explain(e);
            if (!line.empty()) history_.push_back(to_string(e.sequence)+"    "+line);
        }
        render();
    }

    void choose(Id instance) {
        if (selected_ == instance) {
            selected_.reset();
            render("已取消选牌");
            return;
        }
        if (selected_) {
            render("请先取消选牌，或点击掠夺者");
            return;
        }
        const auto current = fight_.view(actor_);
        if (!current) return;
        for (const auto& item : current->hand) {
            if (item.card.instance != instance) continue;
            if (item.choices.empty() || item.cost > current->energy) {
                receive(fight_.play(actor_,instance));
            } else {
                selected_ = instance;
                render();
            }
            return;
        }
    }

    void target(Vec2 point) {
        if (!selected_ || reading_ || result_) return;
        if (!Rect(0,0,960,540).containsPoint(point)) return;
        if (enemyArea.containsPoint(point)) receive(fight_.play(actor_,*selected_,state_.enemy.actor));
        else render("目标无效，请点击掠夺者");
    }

    void button(float x, float top, float width, const string& label, Click click) {
        auto* b = GameButton::create({width,42},label,std::move(click),skin_);
        b->setPosition(x,540-top);
        hud_->addChild(b);
    }

    void status(const Unit& unit, int maximum, float top) {
        plaque(14,top,280,33);
        text(nameOf(unit.actor),53,top+16,15);
        text(to_string(unit.health)+" / "+to_string(maximum),121,top+16,16);
        text("盾 "+to_string(unit.shield),259,top+16,15);
        auto* gauge = DrawNode::create();
        gauge->setPosition(162,540-top-21);
        gauge->drawSolidRect({0,0},{65,10},Color4F(0.2f,0.28f,0.28f,1));
        if (unit.health > 0)
            gauge->drawSolidRect({0,0},{65.f*unit.health/maximum,10},Color4F(0.46f,0.84f,0.76f,1));
        hud_->addChild(gauge);
    }

    void render(const string& feedback = {}) {
        hud_->removeAllChildren();
        reading_ = false;
        const auto& v = state_;
        status(v.train,v.maxTrainDurability,12);
        status(v.player,content::catalog().characters.at(content::Role::Engineer).health,50);
        plaque(414,12,132,35);
        text("第 "+to_string(v.round)+" 回合",480,29,17);
        button(870,34,148,"战斗日志",[this]{ showLog(static_cast<int>(history_.size())); });
        plaque(716,105,218,34,true);
        text(v.intent ? "将攻击"+nameOf(v.intent->target)+"   "+to_string(v.intent->damage) :
                        "战斗结束",825,122,16);
        plaque(716,140,218,30,true);
        text("掠夺者  "+to_string(v.enemy.health)+" / "+to_string(enemyMax)+
             "    毒 "+to_string(v.enemy.poison),825,155,15);
        text("能量",88,414,16);
        text(to_string(v.energy),87,462,31);
        text("抽牌堆 "+to_string(v.drawCount)+"    弃牌堆 "+to_string(v.discardCount),107,510,15);
        if (result_) {
            showResult();
            return;
        }
        if (selected_) {
            auto* outline = DrawNode::create();
            outline->drawRect(enemyArea.origin,{enemyArea.getMaxX(),enemyArea.getMaxY()},
                              Color4F(1,0.85f,0.32f,1));
            hud_->addChild(outline);
        }
        const float start = 480.f-66.5f*(static_cast<float>(v.hand.size())-1);
        int index = 0;
        for (const auto& item : v.hand) {
            const auto id = item.card.instance;
            auto* card = CardWidget::create(describe(item),[this,id]{ choose(id); },skin_);
            card->setPosition(start+133*index++,99.5f);
            card->setSelected(selected_ == id);
            hud_->addChild(card);
        }
        if (!feedback.empty() || selected_) {
            plaque(299,51,362,34,!feedback.empty());
            text(feedback.empty() ? "点击掠夺者，再点此牌取消" : feedback,480,68,16);
        }
        text(selected_ ? "等待选择目标" : "点手牌出牌",849,410,15);
        if (selected_) button(849,461,190,"取消选牌",[this]{ selected_.reset(); render(); });
        else button(849,461,190,"结束回合",[this]{ receive(fight_.endTurn(actor_)); });
    }

    void showResult() {
        const auto& r = *result_;
        plaque(265,160,430,217);
        text(r.outcome == Outcome::Victory ? "胜利 · 击退掠夺者" :
             r.outcome == Outcome::TrainLost ? "失败 · 列车损毁" : "失败 · 工程师倒下",480,206,26);
        text("工程师 "+to_string(r.playerHealth)+"    列车 "+to_string(r.durability)+
             "    掠夺者 "+to_string(state_.enemy.health),480,253,18);
        text("种子 "+to_string(seed_),480,287,15);
        button(480,333,184,"重新开始",[this]{ restart(); });
    }

    // Page backwards from the latest entry. Only the oldest page may be short.
    void showLog(int last) {
        reading_ = true;
        hud_->removeAllChildren();
        const int count = static_cast<int>(history_.size());
        const int first = (std::max)(0,last-pageSize);
        plaque(165,38,630,464);
        text("战斗日志    "+to_string(first+1)+"–"+to_string(last)+" / "+to_string(count)+
             "     种子 "+to_string(seed_),480,78,20);
        for (int i=first;i<last;++i) {
            auto* row = Label::createWithSystemFont(history_[i],skin_.font,17);
            row->setAnchorPoint({0,0.5f});
            row->setPosition(209,414.f-31*(i-first));
            row->setColor({255,232,191});
            hud_->addChild(row);
        }
        if (first>0) button(302,458,145,"较早记录",[this,first]{ showLog(first); });
        button(480,458,145,"返回",[this]{ render(); });
        if (last<count) button(658,458,145,"较新记录",[this,last]{ showLog(last+pageSize); });
    }

public:
    bool launch(std::uint32_t seed) {
        if (!TrainStage::init()) return false;
        seed_ = seed;
        auto* world = EventListenerTouchOneByOne::create();
        world->onTouchBegan = [this](Touch*,cocos2d::Event*) { return selected_ && !reading_; };
        world->onTouchEnded = [this](Touch* t,cocos2d::Event*) { target(t->getLocation()); };
        _eventDispatcher->addEventListenerWithSceneGraphPriority(world,this);
        restart();
        return true;
    }
};
} // namespace

cocos2d::Scene* createBattleScene(std::uint32_t seed) {
    auto* scene = new BattleScene();
    if (!scene->launch(seed)) {
        scene->release();
        return nullptr;
    }
    scene->autorelease();
    return scene;
}
