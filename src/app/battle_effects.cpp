#include "app/battle_effects.h"

#include <algorithm>
#include <cmath>
#include <utility>

using namespace cocos2d;
using namespace battle;

namespace {
const char* atlas = "train/fx/battle-fx.png";
constexpr float pi = 3.14159265f;

float lerp(float a,float b,float t) { return a+(b-a)*t; }

Rect region(Texture2D* texture,int row,int col) {
    const auto size = texture->getContentSize();
    const float x1=std::floor(size.width*col/4.f)+2, x2=std::floor(size.width*(col+1)/4.f)-2;
    const float y1=std::floor(size.height*row/4.f)+2, y2=std::floor(size.height*(row+1)/4.f)-2;
    return {x1,y1,x2-x1,y2-y1};
}
}

Vec2 BattleEffects::enemyPoint(Vec2 fraction) const {
    const auto size = enemySprite_->getContentSize();
    return enemySprite_->convertToWorldSpace({size.width*fraction.x,size.height*fraction.y});
}

Vec2 BattleEffects::body(Actor actor) const {
    switch (actor.kind) {
    case Kind::Train: return {477,329};
    case Kind::Enemy: return enemyPoint({0.5f,0.5f});
    case Kind::Player: return {actor.id == 2 ? 348.f : 319.f,411};
    default: return {480,355};
    }
}

void BattleEffects::attach(Node* parent,const railui::Skin& skin,
                           const railui::EnemyArt& enemy,Sprite* sprite) {
    enemy_ = &enemy;
    enemySprite_ = sprite;
    font_=skin.font;
    effects_=Node::create();
    parent->addChild(effects_,3);
    aimLayer_=Node::create();
    parent->addChild(aimLayer_,2);
    guide_=DrawNode::create();
    aimLayer_->addChild(guide_);
}

void BattleEffects::reset() {
    effects_->stopAllActions();
    effects_->removeAllChildren();
    guide_->clear();
    time_=shake_=chase_=0;
}

void BattleEffects::update(float dt) {
    dt=std::clamp(dt,0.f,0.05f);
    time_+=dt;
    shake_=(std::max)(0.f,shake_-dt*30.f);
    chase_=(std::max)(0.f,chase_-dt*2.3f);
}

Vec2 BattleEffects::shake() const {
    return {std::sin(time_*98.f)*shake_,std::sin(time_*137.f)*shake_*0.44f};
}

void BattleEffects::later(float delay,std::function<void()> finish) {
    effects_->runAction(Sequence::create(DelayTime::create(delay),
        CallFunc::create(std::move(finish)),nullptr));
}

void BattleEffects::sheet(int row,int col,int frames,Vec2 at,float width,float seconds,bool flip) {
    auto* cache=Director::getInstance()->getTextureCache();
    if (!FileUtils::getInstance()->isFileExist(atlas)) return;
    auto* texture=cache->addImage(atlas);
    if (!texture) return;
    Vector<SpriteFrame*> animation;
    for (int i=0;i<frames;++i) animation.pushBack(SpriteFrame::createWithTexture(texture,region(texture,row,col+i)));
    auto* sprite=Sprite::createWithSpriteFrame(animation.front());
    sprite->setPosition(at);
    sprite->setFlippedX(flip);
    sprite->setScale(width/sprite->getContentSize().width);
    effects_->addChild(sprite);
    auto* fade=Sequence::create(DelayTime::create(seconds*0.43f),FadeOut::create(seconds*0.57f),nullptr);
    auto* grow=ScaleBy::create(seconds, row==1 ? 1.12f : 1.22f);
    if (frames>1) {
        auto* move=Animate::create(Animation::createWithSpriteFrames(animation,seconds/frames));
        sprite->runAction(Sequence::create(Spawn::create(move,fade,grow,nullptr),RemoveSelf::create(),nullptr));
    } else {
        sprite->runAction(Sequence::create(Spawn::create(fade,grow,nullptr),RemoveSelf::create(),nullptr));
    }
}

void BattleEffects::sparks(Vec2 at,bool big) {
    const int number=big ? 14 : 8;
    for (int i=0;i<number;++i) {
        auto* spark=DrawNode::create();
        spark->setPosition(at);
        const float angle=2*pi*static_cast<float>(i)/number;
        const Vec2 unit(std::cos(angle),std::sin(angle));
        spark->drawSegment(Vec2::ZERO,unit*(big ? 11.f : 6.f),1.25f,
                           Color4F(1,0.65f,0.21f,0.92f));
        effects_->addChild(spark);
        const float t=0.32f+0.013f*static_cast<float>(i%4);
        spark->runAction(Sequence::create(Spawn::create(
            EaseOut::create(MoveBy::create(t,unit*(34.f+13.f*static_cast<float>(i%5))),2.4f),
            FadeOut::create(t),nullptr),RemoveSelf::create(),nullptr));
    }
}

void BattleEffects::fire(Actor attacker,Actor target,bool big) {
    const auto from = attacker.kind == Kind::Enemy ? enemyPoint(enemy_->muzzle) : Vec2(600,359);
    const auto to = body(target);
    if (attacker.kind==Kind::Enemy) chase_=1;
    sheet(1,0,4,from+(to-from).getNormalized()*28.f,big ? 132.f : 103.f,0.26f,attacker.kind==Kind::Enemy);
    auto* tracer=DrawNode::create();
    tracer->setPosition(from);
    const Vec2 d=(to-from).getNormalized();
    tracer->drawSegment(-d*(big ? 59.f : 36.f),{0,0},big ? 4.f : 2.3f,Color4F(1,0.43f,0.12f,0.95f));
    tracer->drawSegment(-d*25.f,{0,0},1.2f,Color4F(1,0.93f,0.57f,1));
    tracer->drawDot({0,0},big ? 5.4f : 3.6f,Color4F(1,0.92f,0.62f,1));
    effects_->addChild(tracer);
    tracer->runAction(Sequence::create(MoveTo::create(big ? 0.135f : 0.10f,to),RemoveSelf::create(),nullptr));
}

void BattleEffects::impact(Actor target,int amount,bool poison,bool blocked,bool heavy) {
    const auto p=body(target);
    if (poison) sheet(2,0,4,p,127,0.64f);
    else if (blocked) sheet(3,0,1,p,104,0.38f);
    else sheet(0,0,4,p,heavy ? 151.f : 105.f,0.43f);
    if (!poison) {
        auto* flash=DrawNode::create();
        flash->setPosition(p);
        flash->drawSolidCircle({0,0},heavy ? 27.f : 18.f,0,22,Color4F(1,0.98f,0.89f,0.58f));
        flash->drawSegment({-28,15},{25,-8},3,Color4F(1,0.94f,0.76f,0.85f));
        effects_->addChild(flash);
        flash->runAction(Sequence::create(FadeOut::create(0.11f),RemoveSelf::create(),nullptr));
        sparks(p,heavy);
        shake_=(std::max)(shake_,heavy ? 5.4f : 2.7f);
    }
    text(blocked ? "盾 -"+std::to_string(amount) : (poison ? "毒伤 -" : "-")+std::to_string(amount),
         p+Vec2(blocked ? -23.f : 22.f,48.f),poison ? Color3B(209,246,102) :
         blocked ? Color3B(129,227,255) : Color3B(255,161,86),23);
}

void BattleEffects::effect(Actor target,int delta,int column) {
    const auto p=body(target);
    if (column==2) sheet(2,0,4,p,134,0.62f);
    else sheet(3,column,1,p,column==0 ? 115.f : 100.f,0.56f);
    const char* labels[]={"护盾 +","维修 +","中毒 +"};
    const Color3B colors[]={{119,226,252},{144,249,161},{196,247,80}};
    const Vec2 offsets[]={{-62,48},{54,57},{-20,56}};
    text(labels[column]+std::to_string(delta),p+offsets[column],colors[column],21);
}

void BattleEffects::text(std::string value,Vec2 at,Color3B tone,float size) {
    auto* label=Label::createWithSystemFont(value,font_,size);
    if (!label) return;
    label->enableBold();
    label->setColor(tone);
    label->enableShadow({24,16,10,230},{1,-2});
    label->setPosition(at);
    effects_->addChild(label,2);
    label->runAction(Sequence::create(Spawn::create(
        EaseOut::create(MoveBy::create(0.71f,{5,41}),2),
        Sequence::create(DelayTime::create(0.38f),FadeOut::create(0.33f),nullptr),nullptr),
        RemoveSelf::create(),nullptr));
}

void BattleEffects::banner(const std::string& value,bool terminal,bool victory) {
    const Vec2 center(480,terminal ? 342.f : 422.f);
    if (terminal) {
        sheet(3,victory ? 2 : 3,1,center,180,1.45f);
        sparks(center,victory);
        text(value,center+Vec2(0,6),victory ? Color3B(255,227,139) : Color3B(255,162,124),37);
    } else {
        auto* slash=DrawNode::create();
        slash->setPosition(center);
        slash->drawSegment({-143,0},{143,0},1.1f,Color4F(1,0.58f,0.18f,0.8f));
        effects_->addChild(slash);
        slash->runAction(Sequence::create(FadeOut::create(0.63f),RemoveSelf::create(),nullptr));
        text(value,center,Color3B(255,229,161),24);
    }
}

void BattleEffects::cardTrail(bool intoHand,std::size_t i,bool played) {
    const float slot=static_cast<float>(i%4);
    const Vec2 hand(316.f+slot*113.f,81.f);
    const Vec2 deck(193,intoHand ? 124.f : 73.f);
    auto* card=DrawNode::create();
    card->drawSolidRect({-13,-19},{13,19},Color4F(0.81f,0.61f,0.36f,0.78f));
    card->drawRect({-12,-18},{12,18},Color4F(1,0.84f,0.54f,0.97f));
    card->drawSegment({-8,-12},{8,12},1.2f,Color4F(0.38f,0.21f,0.1f,0.86f));
    card->setPosition(intoHand ? deck : hand);
    effects_->addChild(card);
    auto* travel=EaseOut::create(MoveTo::create(0.28f,intoHand ? hand : deck),2.5f);
    auto* spin=RotateBy::create(0.28f,intoHand ? 32.f : -38.f);
    if (played) {
        card->runAction(Sequence::create(
            Spawn::create(EaseOut::create(MoveTo::create(0.16f,{498,217}),2.4f),
                          ScaleTo::create(0.16f,1.45f),nullptr),
            Spawn::create(travel,spin,FadeOut::create(0.28f),nullptr),RemoveSelf::create(),nullptr));
    } else {
        card->runAction(Sequence::create(Spawn::create(travel,spin,FadeOut::create(0.28f),nullptr),
                                         RemoveSelf::create(),nullptr));
    }
}

void BattleEffects::aim(std::optional<Vec2> from,bool visible) {
    guide_->clear();
    if (!visible || !from) return;
    const auto target = enemyPoint({0.5f,0.5f});
    const float glow=0.55f+0.27f*std::sin(time_*8.f);
    const Vec2 bend((from->x+target.x)*0.5f,target.y+35);
    const auto curve=[&](float t) {
        const float q=1-t;
        return *from*(q*q)+bend*(2*q*t)+target*(t*t);
    };
    const float phase=std::fmod(time_*0.75f,1.f);
    for(int i=0;i<21;++i) {
        const float t=std::fmod(static_cast<float>(i)/21.f+phase,1.f);
        const float alpha=lerp(0.24f,glow,t);
        guide_->drawDot(curve(t),1.8f+2.1f*t,Color4F(1,0.71f,0.30f,alpha));
    }
    guide_->drawCircle(target,31.f+2.f*std::sin(time_*8.f),0,32,false,Color4F(1,0.72f,0.31f,glow));
    for (Vec2 axis : {Vec2(1,0),Vec2(0,1),Vec2(-1,0),Vec2(0,-1)})
        guide_->drawSegment(target+axis*25.f,target+axis*39.f,1.35f,Color4F(1,0.81f,0.38f,0.9f));
}

void BattleEffects::accept(const Reply& reply,const View* previous) {
    if (!reply.state || reply.error!=Error::None || reply.events.empty()) return;
    const auto& view=*reply.state;
    using Type=EventType;
    float delay=0.018f;
    std::size_t drawn=0,discarded=0;
    std::optional<Id> playedInstance;
    std::optional<Actor> lastAttack;
    std::optional<Id> lastCard;
    float lastImpact=0;
    for (const auto& e:reply.events) {
        const auto own=e.target==view.player.actor;
        const auto card=e.card ? std::optional<Id>(e.card->definition) : std::nullopt;
        if (e.type==Type::PlayAccepted && e.source==view.player.actor && e.card) {
            playedInstance=e.card->instance;
            std::size_t slot=0;
            if (previous) {
                const auto it=std::find_if(previous->hand.begin(),previous->hand.end(),
                    [&](const CardView& item){return item.card.instance==*playedInstance;});
                if (it!=previous->hand.end()) slot=static_cast<std::size_t>(it-previous->hand.begin());
            }
            later(delay,[this,slot]{cardTrail(false,slot,true);});
        } else if (own && (e.type==Type::Drew || e.type==Type::Discarded)) {
            if (e.type==Type::Discarded && e.card && playedInstance==e.card->instance) continue;
            const bool draw=e.type==Type::Drew;
            const auto index=draw ? drawn++ : discarded++;
            later(delay+0.045f*static_cast<float>(index),[this,draw,index]{cardTrail(draw,index);});
        } else if (e.type==Type::Shield && e.after>e.before) {
            later(delay,[this,e]{effect(e.target,e.after-e.before,0);});
            delay+=0.11f;
        } else if (e.type==Type::Health && e.after>e.before) {
            later(delay,[this,e]{effect(e.target,e.after-e.before,1);});
            delay+=0.13f;
        } else if (e.type==Type::Poison && e.card && e.before>0 && e.after==0) {
            later(delay,[this,e] {
                const auto at=body(e.target);
                sparks(at,true);
                text("催化 · 清毒 "+std::to_string(e.before),at+Vec2(-83,38),{182,247,101},20);
            });
            delay+=0.18f;
        } else if (e.type==Type::Poison && e.after>e.before) {
            later(delay,[this,e]{effect(e.target,e.after-e.before,2);});
            delay+=0.12f;
        } else if ((e.type==Type::Health || e.type==Type::Shield) && e.after<e.before &&
                   (e.type!=Type::Shield || e.source.kind!=Kind::System)) {
            const bool poison=e.type==Type::Health && e.target.kind==Kind::Enemy && !e.card;
            const bool heavy=card==2 || e.source.kind==Kind::Enemy;
            const bool blocked=e.type==Type::Shield;
            const bool continued=lastAttack==e.source && lastCard==card && !poison;
            if (!poison && !continued) {
                later(delay,[this,e,heavy]{fire(e.source,e.target,heavy);});
                lastAttack=e.source;
                lastCard=card;
                lastImpact=delay+0.13f;
            }
            const float at=poison ? delay : lastImpact + (continued ? 0.055f : 0.f);
            later(at,[this,e,poison,blocked,heavy]{impact(e.target,e.before-e.after,poison,blocked,heavy);});
            delay=(std::max)(delay,at+0.11f);
        }
    }
    if (reply.result) {
        const bool victory=reply.result->outcome==Outcome::Victory;
        later(delay+0.20f,[this,victory]{banner(victory ? "击退"+enemy_->name : "护送中止",true,victory);});
    } else if (!previous || previous->round!=view.round) {
        const auto round=view.round;
        later(delay+0.06f,[this,round]{banner("第 "+std::to_string(round)+" 回合",false);});
    }
}
