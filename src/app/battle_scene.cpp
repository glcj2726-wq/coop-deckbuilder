#include "battle_scene.h"
#include "menu_scene.h"
#include "app/battle_cockpit.h"
#include "app/battle_book.h"
#include "app/battle_effects.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace {
using namespace cocos2d;
using namespace railui;
using namespace battle;
using std::string;
using std::to_string;

constexpr int pageSize = 10;

using cockpit::roleName;
using cockpit::actorName;
using cockpit::relicName;

string cardName(Id id) {
    if (id == content::catalystId) return content::catalystLabel().name;
    const auto& names = content::catalog().names;
    const auto found = names.find(id);
    return found == names.end() ? "卡牌 "+to_string(id) : found->second;
}

CardData describe(const CardView& item, const View& v) {
    const auto info = app::inspect(item,v);
    CardData data{info.name,to_string(item.cost),"",info.compact};
    data.image = cockpit::cardArt(item.card.definition);
    return data;
}

// Use the core's sequence numbers. Played is not a second play.
string explain(const battle::Event& e, const View& view, const string& enemyName) {
    using T = battle::EventType;
    const auto source = actorName(view,e.source,enemyName), target = actorName(view,e.target,enemyName);
    const auto delta = to_string(e.before)+" → "+to_string(e.after);
    const auto origin = e.relicId ? source+"的"+relicName(*e.relicId) : source;
    const bool catalyst = e.card && e.card->definition == content::catalystId;
    switch (e.type) {
    case T::Started: return "战斗开始";
    case T::Shuffled: return target+"洗牌";
    case T::Announced: return "预告   "+enemyName+"将攻击"+target+"   "+to_string(e.after);
    case T::PlayAccepted:
        if (!e.card) return {};
        return source+"打出「"+cardName(e.card->definition)+"」"+
               (e.target.kind == Kind::System ? "" : "指向"+target);
    case T::Energy: return target+"能量   "+delta;
    case T::Shield:
        return (e.source.kind == Kind::System ? "回合清盾" :
                e.after > e.before ? origin+"加盾" : catalyst ? "催化被抵挡" : source+"攻击被抵挡")+"   "+target+"护盾 "+delta;
    case T::Health:
        return (e.after > e.before ? origin+"维修" :
                e.target.kind == Kind::Enemy && !e.card ? "毒伤" : catalyst ? "催化伤害" : source+"攻击")+
               "   "+target+(e.target.kind == Kind::Train ? "耐久 " : "生命 ")+delta;
    case T::Poison:
        if (e.card && e.before>0 && e.after==0)
            return source+"催化清毒   "+target+"毒层 "+delta;
        return (e.after > e.before ? origin+"施毒" : "毒层衰减")+"   "+target+"中毒 "+delta;
    case T::Parts: return source+"零件   "+delta;
    case T::PendingTrainShield: return origin+"待发车盾   "+delta;
    case T::Ended: return source+"结束回合";
    case T::AttackCancelled: return enemyName+"中毒身亡，取消对"+target+"的攻击";
    case T::Finished: return "战斗结束";
    default: return {};
    }
}

class BattleScene final : public SessionBattleScene {
    struct Endpoint {
        Id id = 0;
        std::unique_ptr<app::BattleSession> session;
        std::optional<Result> result;
        std::vector<string> history;
        string feedback;
        int enemyMax = 0;
        std::optional<View> presented;
        app::PersonalPiles piles;
    };

    const EnemyArt& opponent_;
    std::array<Endpoint, 2> players_;
    std::size_t active_ = 0;
    std::optional<LocalBattleOptions> local_;
    std::unique_ptr<app::BattleHost> host_;
    std::vector<std::pair<Id, app::Request>> requests_;
    std::vector<app::Update> deliveries_;
    std::function<void()> returnToRoom_;
    std::function<void(Result)> onFinished_;
    std::optional<Id> selected_;
    bool reading_ = false;
    Node* overlay_ = nullptr;
    cockpit::Page tab_ = cockpit::Page::Hand;
    int sheet_ = 0;
    bool paused_ = false;
    bool failed_ = false;
    BattleEffects fx_;
    std::optional<Vec2> aimFrom_;

    Endpoint& active() { return players_[active_]; }
    const View& view() { return active().session->view().value(); }

    void addEndpoint(std::size_t i, Id id, app::BattleSession::Send send) {
        auto& endpoint = players_[i];
        endpoint.id = id;
        endpoint.session = std::make_unique<app::BattleSession>(id, std::move(send),
            [this, i](const app::Update& update) { notified(i, update); });
    }

    void restart() {
        for (auto& endpoint : players_) {
            if (endpoint.session) endpoint.session->leave();
            endpoint.history.clear();
            endpoint.result.reset();
            endpoint.feedback.clear();
            endpoint.presented.reset();
            endpoint.piles = {};
        }
        selected_.reset();
        reading_ = false;
        requests_.clear();
        deliveries_.clear();
        host_->leave();
        fx_.reset();
        resetBattleMotion();
        setBattleCrew(false,false);
        std::vector<app::Seat> seats;
        const auto add = [&](Id id, Id role) {
            app::Seat seat{id, role};
            if (local_->demoRelics) {
                seat.equipment = {role == 1 ? content::Relic::Armor : content::Relic::Amplifier,
                                  content::Relic::Battery};
            }
            seats.push_back(std::move(seat));
        };
        add(players_[0].id, local_->roleId);
        if (local_->coopDemo) add(players_[1].id, local_->roleId == 1 ? 2 : 1);
        failed_ = host_->start(players_[0].id, std::move(seats), local_->seed) != battle::Error::None;
        if (!failed_) drainDeliveries(host_->battleId());
        render();
    }

    void drainDeliveries(std::optional<Id> opening = std::nullopt) {
        for (const auto& update : deliveries_) {
            const std::size_t i = update.recipient == players_[0].id ? 0 : 1;
            auto& endpoint = players_[i];
            if (!endpoint.session || endpoint.id != update.recipient) continue;
            if (opening) endpoint.session->enter(*opening, update);
            else endpoint.session->receive(update);
        }
        deliveries_.clear();
    }

    void update(float dt) override {
        if (paused_) return;
        fx_.update(dt);
        const bool running=active().session && active().session->view() && !active().result;
        advanceBattle(dt,running,fx_.chase(),fx_.shake());
        fx_.aim(aimFrom_,selected_.has_value() && !reading_);
        if (!host_) return;
        // Deliver all of one operation before the host resolves the next.
        auto pending = std::move(requests_);
        requests_.clear();
        for (const auto& [id, request] : pending) {
            host_->apply(id, request);
            drainDeliveries();
        }
    }

    void notified(std::size_t i, const app::Update& update) {
        auto& endpoint = players_[i];
        const auto& reply = update.reply;
        endpoint.feedback.clear();
        if (update.reselect) endpoint.feedback = "战况更新，请重选";
        if (reply.error == battle::Error::ConditionNotMet) endpoint.feedback = "催化条件未满足";
        else if (reply.error == battle::Error::InsufficientEnergy) endpoint.feedback = "能量不足";
        else if (reply.error == battle::Error::InvalidTarget) endpoint.feedback = "目标无效，请重选";
        else if (reply.error == battle::Error::WrongPhase) endpoint.feedback = "本回合已结束";
        else if (reply.error == battle::Error::NotInHand) endpoint.feedback = "手牌已变化，请重选";
        else if (reply.error != battle::Error::None)
            endpoint.feedback = "操作失败（" + to_string(static_cast<int>(reply.error)) + "）";

        if (reply.result) endpoint.result = reply.result;
        const auto& state = endpoint.session->view();
        if (state) {
            if (state->version == 1) {
                endpoint.enemyMax = state->enemy.health;
                if ((state->roleId==1 || state->roleId==2) && !endpoint.piles.initialized()) {
                    const auto role=content::roleFromId(*state->roleId);
                    endpoint.piles.open(content::catalog().characters.at(role).deck);
                }
            }
            if (update.reply.state) endpoint.piles.observe(*state,reply.events);
            for (const auto& event : reply.events) {
                const auto line = explain(event, *state, opponent_.name);
                if (!line.empty()) endpoint.history.push_back(to_string(event.sequence)+"    "+line);
            }
        }
        if (i == active_) {
            selected_.reset();
            if (reading_ && endpoint.result) {
                dismiss();
                reading_ = false;
            } else if (overlay_ && reply.state) open(tab_,sheet_);
            if (!update.reselect && state)
                fx_.accept(reply,endpoint.presented ? &*endpoint.presented : nullptr);
            if (!reading_) render(state && endpoint.presented ? &*endpoint.presented : nullptr);
        }
        if (state) endpoint.presented=*state;
    }

    bool canAct() {
        return !reading_ && active().session->view() && view().phase == Phase::Player &&
               !view().ended && !active().session->waiting();
    }

    void play(Id instance, std::optional<Actor> target = std::nullopt) {
        selected_.reset();
        active().feedback.clear();
        active().session->play(instance, target);
        render();
    }

    void choose(Id instance) {
        if (!canAct()) return;
        if (selected_ == instance) {
            selected_.reset();
            active().feedback = "已取消选牌";
            render();
            return;
        }
        const auto& hand = view().hand;
        const auto item = std::find_if(hand.begin(), hand.end(),
            [instance](const CardView& card) { return card.card.instance == instance; });
        if (item == hand.end()) return;
        const auto blocked = app::inspect(*item,view()).unavailable;
        if (!blocked.empty()) {
            selected_.reset();
            active().feedback = blocked;
            render();
        } else if (item->choices.empty()) {
            play(instance);
        } else {
            selected_ = instance;
            active().feedback.clear();
            render();
        }
    }

    void target(Vec2 point) {
        if (!selected_ || !canAct()) return;
        if (!Rect(0,0,960,540).containsPoint(point)) return;
        const auto& hand = view().hand;
        const auto item = std::find_if(hand.begin(), hand.end(),
            [this](const CardView& card) { return card.card.instance == *selected_; });
        const auto local = enemySprite_->getParent()->convertToNodeSpace(point);
        if (item != hand.end() && enemySprite_->getBoundingBox().containsPoint(local) &&
            std::find(item->choices.begin(), item->choices.end(), view().enemy.actor) != item->choices.end()) {
            play(*selected_, view().enemy.actor);
        } else {
            active().feedback = "请点击"+opponent_.name;
            render();
        }
    }

    // Pause this scene's actors and actions, never the Director or the TCP scheduler.
    static void freeze(Node* node,bool stop) {
        if (stop) node->pause();
        else node->resume();
        for (auto* child : node->getChildren()) freeze(child,stop);
    }

    void dismiss() {
        if (!overlay_) return;
        overlay_->removeFromParent();
        overlay_ = nullptr;
        if (paused_) {
            paused_ = false;
            for (auto* child : getChildren()) freeze(child,false);
        }
        reading_ = false;
    }

    void open(cockpit::Page tab, int sheet=0) {
        if (!active().session->view() || active().result) return;
        const bool stop = tab==cockpit::Page::Pause || tab==cockpit::Page::Quit;
        if (stop && !host_) return;
        if (overlay_) overlay_->removeFromParent();
        if (stop && !paused_) {
            paused_ = true;
            for (auto* child : getChildren()) freeze(child,true);
        }
        tab_=tab;
        sheet_=sheet;
        reading_=true;
        fx_.aim({},false);
        overlay_=LayerColor::create({7,13,17,193},960,540);
        addChild(overlay_,24);
        auto* block=EventListenerTouchOneByOne::create();
        block->setSwallowTouches(true);
        block->onTouchBegan=[](Touch*,cocos2d::Event*) { return true; };
        _eventDispatcher->addEventListenerWithSceneGraphPriority(block,overlay_);
        cockpit::book(overlay_,skin_,view(),active().piles,tab,sheet,!!returnToRoom_,
            [this](cockpit::Page p,int i){ open(p,i); },
            [this]{ dismiss(); render(); },
            [this]{
                if (!paused_ || tab_!=cockpit::Page::Quit) return;
                onFinished_ = {};
                Director::getInstance()->replaceScene(createMenuScene());
            });
    }

    void button(float x, float top, float width, const string& label, Click click,
                bool enabled = true) {
        auto* b = GameButton::create({width,42},label,std::move(click),skin_);
        b->setPosition(x,540-top);
        b->setEnabled(enabled);
        hud_->addChild(b);
    }

    void render(const View* before = nullptr) {
        hud_->removeAllChildren();
        aimFrom_.reset();
        reading_ = false;
        if (!active().session->view()) {
            plaque(265,188,430,135);
            text(failed_ ? "无法开启战斗" : "等待房间确认开战",480,228,23);
            if (failed_) button(480,280,184,"重试",[this]{ restart(); });
            else if (returnToRoom_) button(480,280,184,"返回房间",returnToRoom_);
            return;
        }

        const auto& v = view();
        bool engineer=false, researcher=false;
        for (const auto& player : v.players) {
            engineer = engineer || player.roleId==1;
            researcher = researcher || player.roleId==2;
        }
        setBattleCrew(engineer,researcher);
        cockpit::status(hud_,skin_,v,opponent_,active().enemyMax,before);
        cockpit::turn(hud_,skin_,v,opponent_);
        cockpit::instruments(hud_,skin_,v,before);
        cockpit::logButton(hud_,skin_,[this] {
            const int count = static_cast<int>(active().history.size());
            showLog(count,count);
        });
        if (local_ && local_->coopDemo)
            button(193,514,78,"换视角",[this]{ active_ = 1-active_; selected_.reset(); fx_.reset(); render(); });
        if (local_ && local_->demoRelics) text("演示遗物",797,385,12);
        else if (local_ && local_->coopDemo) text("同机双人",797,385,12);

        if (active().result) {
            showResult();
            return;
        }
        using cockpit::Page;
        const auto tab = [this](float x,float y,float w,const string& label,Page target) {
            button(x,y,w,label,[this,target]{ open(target); });
        };
        tab(193,416,86,"抽牌 "+to_string(v.drawCount),Page::Draw);
        tab(193,468,86,"弃牌 "+to_string(v.discardCount),Page::Discard);
        tab(315,30,110,"手牌详情",Page::Hand);
        tab(626,30,92,"状态",Page::Status);
        if (host_) tab(70,88,95,"暂停",Page::Pause);
        else text("联机中",65,85,15);
        const bool enabled = canAct();
        for (std::size_t i=0;i<v.hand.size();++i) {
            const auto& item = v.hand[i];
            const auto id = item.card.instance;
            const auto slot = static_cast<float>(i)-(static_cast<float>(v.hand.size())-1)*0.5f;
            const bool selected = selected_ == id;
            const float top = 444.f + std::abs(slot)*4.f - (selected ? 9.f : 0.f);
            const Vec2 position(485.f+slot*113.f,540.f-top);
            auto* card=cockpit::handCard(hud_,skin_,describe(item,v),position,
                                        slot*6.2f,enabled,selected,[this,id]{ choose(id); });
            if (selected) aimFrom_=position+Vec2(0,52);
            const bool fresh=before && std::none_of(before->hand.begin(),before->hand.end(),
                [id](const CardView& old){ return old.card.instance==id; });
            if (fresh) {
                card->setPosition(position+Vec2(-13,-14));
                card->runAction(EaseOut::create(MoveTo::create(0.20f+0.035f*static_cast<float>(i),position),2.f));
            }
        }
        const auto& feedback = active().feedback;
        const bool waiting = active().session->waiting();
        if (!feedback.empty()) cockpit::hint(hud_,skin_,feedback);
        else if (waiting) cockpit::hint(hud_,skin_,"等待房主响应");
        else if (v.ended) cockpit::hint(hud_,skin_,"等待队友结束");
        else if (selected_) cockpit::hint(hud_,skin_,"点击"+opponent_.name);

        if (selected_) cockpit::lever(hud_,skin_,"取消选牌",enabled,[this]{ selected_.reset(); render(); });
        else cockpit::lever(hud_,skin_,waiting ? "等待响应" : v.ended ? "本回合已结束" : "结束回合",enabled,
            [this]{
                active().feedback.clear();
                active().session->endTurn();
                render();
            });
    }

    void showResult() {
        const auto& result = *active().result;
        const auto& v = view();
        text(result.outcome == Outcome::Victory ? "胜利 · 击退"+opponent_.name :
             result.outcome == Outcome::TrainLost ? "失败 · 列车损毁" : "失败 · 玩家倒下",485,414,26);
        string health;
        for (const auto& player : v.players) {
            const auto it = result.healthByPlayer.find(player.unit.actor.id);
            const int hp = it == result.healthByPlayer.end() ? player.unit.health : it->second;
            health += roleName(player.roleId)+" "+to_string(hp)+"    ";
        }
        text(health+"列车 "+to_string(result.durability),485,455,18);
        // Each adventure encounter has its own host, so its battle ID is not a stage number.
        if (local_) text("种子 "+to_string(local_->seed),485,495,15);
        else if (returnToRoom_) text("战斗 "+to_string(v.battleId),485,495,15);
        else text("本场共 "+to_string(v.round)+" 回合",485,495,15);
        if (local_) {
            button(674,495,134,"返回主菜单",[] {
                Director::getInstance()->replaceScene(createMenuScene());
            });
            cockpit::lever(hud_,skin_,"重新开始",true,[this]{ restart(); });
        } else if (returnToRoom_) cockpit::lever(hud_,skin_,"返回房间",true,returnToRoom_);
        else {
            const bool boss = opponent_.type == adventure::EnemyType::ArmoredCommander;
            const char* action = result.outcome != Outcome::Victory ? "结束冒险" :
                                 boss ? "查看结算" : "继续冒险";
            cockpit::lever(hud_,skin_,action,static_cast<bool>(onFinished_),[this]{ finishAdventure(); });
        }
    }

    void finishAdventure() {
        if (!onFinished_ || !active().result) return;
        // Consume the callback before redrawing. The caller may replace this scene immediately.
        auto finish = std::exchange(onFinished_, {});
        auto result = *active().result;
        render();
        finish(std::move(result));
    }

    // Page backwards from the latest entry. Only the oldest page may be short.
    void showLog(int last, int count) {
        reading_ = true;
        hud_->removeAllChildren();
        const auto& history = active().history;
        const int first = (std::max)(0,last-pageSize);
        plaque(165,38,630,464);
        text("战斗日志    "+to_string(last ? first+1 : 0)+"–"+to_string(last)+" / "+to_string(count)+
             (local_ ? "     种子 "+to_string(local_->seed) : ""),480,78,20);
        for (int i=first;i<last;++i) {
            auto* row = Label::createWithSystemFont(history[i],skin_.font,17);
            row->setAnchorPoint({0,0.5f});
            row->setPosition(209,414.f-31*(i-first));
            row->setColor({255,232,191});
            hud_->addChild(row);
        }
        if (first>0) button(302,458,145,"较早记录",[this,first,count]{ showLog(first,count); });
        button(480,458,145,"返回",[this]{ render(); });
        if (last<count) button(658,458,145,"较新记录",[this,last,count]{ showLog((std::min)(count,last+pageSize),count); });
    }

    explicit BattleScene(const EnemyArt& opponent) : opponent_(opponent) {}

public:
    static BattleScene* create(adventure::EnemyType type = adventure::EnemyType::Raider) {
        const auto* art = enemyArt(type);
        if (!art) return nullptr;
        auto* scene = new (std::nothrow) BattleScene(*art);
        if (scene && scene->init()) {
            scene->autorelease();
            return scene;
        }
        delete scene;
        return nullptr;
    }

    bool init() override {
        if (!TrainStage::initMovingBattle(opponent_)) return false;
        fx_.attach(this,skin_,opponent_,enemySprite_);
        auto* keys=EventListenerKeyboard::create();
        keys->onKeyReleased=[this](EventKeyboard::KeyCode key,cocos2d::Event*) {
            if (key!=EventKeyboard::KeyCode::KEY_ESCAPE) return;
            if (overlay_) {
                if (tab_==cockpit::Page::Quit) open(cockpit::Page::Pause);
                else { dismiss(); render(); }
            } else if (reading_) render();
            else if (host_ && !active().result) open(cockpit::Page::Pause);
        };
        _eventDispatcher->addEventListenerWithSceneGraphPriority(keys,this);
        auto* world = EventListenerTouchOneByOne::create();
        world->onTouchBegan = [this](Touch*,cocos2d::Event*) { return selected_ && !reading_; };
        world->onTouchEnded = [this](Touch* t,cocos2d::Event*) { target(t->getLocation()); };
        _eventDispatcher->addEventListenerWithSceneGraphPriority(world,this);
        return true;
    }

    void createHost(Id playerId, bool coop) {
        host_ = std::make_unique<app::BattleHost>(
            [this](app::Update u) { deliveries_.push_back(std::move(u)); });
        const auto add = [this](std::size_t i, Id id) {
            addEndpoint(i, id, [this, id](app::Request r) { requests_.emplace_back(id, std::move(r)); });
        };
        add(0, playerId);
        if (coop) add(1, 2);
    }

    bool launchAdventure(app::Seat seat, app::TrainCondition train, std::uint32_t seed,
                         std::function<void(Result)> onFinished) {
        createHost(seat.playerId, false);
        onFinished_ = std::move(onFinished);
        const auto playerId = seat.playerId;
        if (seat.progress) active().piles.open(seat.progress->deck);
        if (host_->start(playerId, {std::move(seat)}, seed, train, opponent_.type) != battle::Error::None)
            return false;
        drainDeliveries(host_->battleId());
        scheduleUpdate();
        return active().session->view().has_value();
    }

    void launchLocal(const LocalBattleOptions& options) {
        local_ = options;
        createHost(1, options.coopDemo);
        restart();
        scheduleUpdate();
    }

    void launchRoom(Id local, app::BattleSession::Send send, std::function<void()> returnToRoom) {
        returnToRoom_ = std::move(returnToRoom);
        addEndpoint(0, local, std::move(send));
        render();
        scheduleUpdate();
    }

    bool enter(Id confirmedBattle, const app::Update& opening) override {
        return !host_ && active().session->enter(confirmedBattle, opening);
    }

    bool receive(const app::Update& update) override {
        if (host_) return false;
        auto& session = *active().session;
        const bool wasWaiting = session.waiting();
        const bool accepted = session.receive(update);
        if (!accepted && wasWaiting && !session.waiting() && !reading_) render();
        return accepted;
    }
};
} // namespace

cocos2d::Scene* createBattleScene(const LocalBattleOptions& options) {
    auto* scene = BattleScene::create();
    if (scene) scene->launchLocal(options);
    return scene;
}

cocos2d::Scene* createAdventureBattleScene(
    app::Seat seat, app::TrainCondition train, std::uint32_t seed,
    std::function<void(battle::Result)> onFinished, adventure::EnemyType enemyType) {
    if (!onFinished) return nullptr;
    auto* scene = BattleScene::create(enemyType);
    if (!scene || !scene->launchAdventure(std::move(seat), train, seed, std::move(onFinished)))
        return nullptr;
    return scene;
}

SessionBattleScene* createSessionBattleScene(Id local, app::BattleSession::Send send,
                                             std::function<void()> returnToRoom) {
    if (!local || !send || !returnToRoom) return nullptr;
    auto* scene = BattleScene::create();
    if (scene) scene->launchRoom(local, std::move(send), std::move(returnToRoom));
    return scene;
}
