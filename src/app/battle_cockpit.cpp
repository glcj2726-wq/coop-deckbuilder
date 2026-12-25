#include "app/battle_cockpit.h"
#include "content/battle_adapter.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace cockpit {
namespace {
using namespace cocos2d;
using namespace battle;
using namespace railui;
using std::string;
using std::to_string;

const Color3B cream{255,236,197};
const Color3B ink{53,32,19};
const Color3B muted{192,168,132};
const Color3B green{207,231,82};

Vec2 at(float x, float top) { return {x,540-top}; }

Label* write(Node* parent, const Skin& skin, const string& value, Vec2 position,
             float size, Color3B color = cream, float maxWidth = 0) {
    auto* label = Label::createWithSystemFont(value,skin.font,size);
    if (size >= 16) label->enableBold();
    label->setColor(color);
    const auto natural = label->getContentSize();
    const float scale = maxWidth > 0 && natural.width > maxWidth ? maxWidth/natural.width : 1.f;
    label->setScale(scale);
    const Vec2 half(natural.width*scale*0.5f,natural.height*scale*0.5f);
    label->setPosition(std::round(position.x-half.x)+half.x,std::round(position.y-half.y)+half.y);
    parent->addChild(label);
    return label;
}

Sprite* picture(Node* parent, const string& path, Vec2 position, Size size) {
    if (!FileUtils::getInstance()->isFileExist(path)) return nullptr;
    auto* image = Sprite::create(path);
    if (!image) return nullptr;
    const auto source = image->getContentSize();
    image->setScale(size.width/source.width,size.height/source.height);
    image->setPosition(position);
    parent->addChild(image);
    return image;
}

Sprite* asset(Node* parent, const string& name, Vec2 position, Size size) {
    return picture(parent,"train/cockpit/"+name+".png",position,size);
}

void divider(DrawNode* canvas, float x) {
    canvas->drawSegment(at(x,325),at(x,355),1.f,Color4F(0.55f,0.37f,0.18f,1));
    canvas->drawSegment(at(x+2,327),at(x+2,353),0.7f,Color4F(0.22f,0.16f,0.10f,1));
}

void bar(DrawNode* canvas, float x, float y, float width, int current, int max,
         int prior, bool enemy = false) {
    const auto a = at(x,y+6);
    canvas->drawSolidRect(a,a+Vec2(width,7),Color4F(0.68f,0.48f,0.25f,1));
    canvas->drawSolidRect(a+Vec2(1,1),a+Vec2(width-1,6),Color4F(0.08f,0.15f,0.16f,1));
    if (max<=0) return;
    const auto ratio=[max](int hp){return std::clamp(static_cast<float>(hp)/max,0.f,1.f);};
    auto* fill=DrawNode::create();
    fill->drawSolidRect({0,0},{width-4,4},
        enemy ? Color4F(0.91f,0.33f,0.18f,1) : Color4F(0.28f,0.84f,0.72f,1));
    fill->setPosition(a+Vec2(2,1.5f));
    fill->setScaleX(ratio(prior));
    canvas->addChild(fill);
    if (prior!=current) fill->runAction(EaseOut::create(ScaleTo::create(0.34f,ratio(current),1),2.5f));
}

int roleHealth(std::optional<Id> role, int current) {
    if (role == 1 || role == 2)
        return (std::max)(current,content::catalog().characters.at(content::roleFromId(*role)).health);
    return (std::max)(1,current);
}

std::pair<const char*,Size> relicTile(Id id) {
    switch (static_cast<content::Relic>(id)) {
    case content::Relic::Armor: return {"armor",{17,20}};
    case content::Relic::Amplifier: return {"amplifier",{17,19}};
    case content::Relic::Battery: return {"battery",{16,19}};
    }
    return {"",{0,0}};
}

class PaintedControl final : public Control {
public:
    static PaintedControl* create(Size size, Click action) {
        auto* control = make<PaintedControl>(size);
        control->rim_ = DrawNode::create();
        control->addChild(control->rim_, 2);
        control->bind(std::move(action));
        return control;
    }

    void setFace(Sprite* face) { face_ = face; }
    void frameCards(bool selected) { card_ = true; selected_ = selected; refresh(); }

private:
    void refresh() override {
        if (face_) {
            const GLubyte tone = !enabled_ ? 143 : pressed_ ? 204 : 255;
            face_->setColor({tone,tone,tone});
        }
        rim_->clear();
        if (card_ && getParent()) {
            const float zoom=enabled_ && hot_ && !selected_ ? 1.085f : 1.f;
            if (zoom!=zoom_) {
                zoom_=zoom;
                stopActionByTag(171);
                auto* hover=EaseOut::create(ScaleTo::create(0.11f,zoom),2.f);
                hover->setTag(171);
                runAction(hover);
            }
            setLocalZOrder(selected_ ? 3 : zoom>1.f ? 2 : 1);
        }
        if (card_ && !enabled_)
            rim_->drawSolidRect({2,2},{getContentSize().width-2,getContentSize().height-2},Color4F(0,0,0,0.38f));
        if (card_ && (selected_ || (enabled_ && hot_))) {
            const auto size = getContentSize();
            rim_->drawRect({2,2},{size.width-2,size.height-2},
                           selected_ ? Color4F(1,0.76f,0.23f,1) : Color4F(1,0.83f,0.45f,0.68f));
        }
    }

    Sprite* face_ = nullptr;
    DrawNode* rim_ = nullptr;
    bool card_ = false;
    bool selected_ = false;
    float zoom_ = 1;
};

void plate(Node* parent, Vec2 center, Size size) {
    auto* draw = DrawNode::create();
    const Vec2 low(center.x-size.width/2,center.y-size.height/2);
    const Vec2 hi(center.x+size.width/2,center.y+size.height/2);
    draw->drawSolidRect(low,hi,Color4F(0.58f,0.36f,0.14f,1));
    draw->drawSolidRect(low+Vec2(1.5f,1.5f),hi-Vec2(1.5f,1.5f),Color4F(0.08f,0.13f,0.14f,1));
    parent->addChild(draw);
}

void croppedArt(Node* parent, const string& path, Vec2 center, Size size) {
    if (!FileUtils::getInstance()->isFileExist(path)) return;
    auto* texture = Director::getInstance()->getTextureCache()->addImage(path);
    if (!texture) return;
    const auto source = texture->getContentSize();
    const float zoom = (std::max)(size.width/source.width,size.height/source.height);
    const auto w = size.width/zoom, h = size.height/zoom;
    auto* sprite = Sprite::createWithTexture(texture,{(source.width-w)/2,(source.height-h)*0.36f,w,h});
    sprite->setScale(zoom);
    sprite->setPosition(center);
    parent->addChild(sprite);
}
} // namespace

std::string cardArt(battle::Id id) {
    static const char* files[] = {"", "01-shot", "02-cannon", "03-guard",
                                  "04-brace", "05-gas", "06-cover", "07-corrosion"};
    if (!id || id >= std::size(files)) return {};
    return std::string("train/cards/")+files[id]+".png";
}

std::string roleName(std::optional<battle::Id> role) {
    if (role == 1 || role == 2) return content::roleLabel(content::roleFromId(*role)).name;
    return "玩家";
}

std::string actorName(const battle::View& view, battle::Actor actor, const string& enemyName) {
    switch (actor.kind) {
    case Kind::Player:
        for (const auto& player : view.players)
            if (player.unit.actor == actor) return roleName(player.roleId);
        return "玩家";
    case Kind::Train: return "列车";
    case Kind::Enemy: return enemyName;
    default: return "系统";
    }
}

std::string relicName(battle::Id id) {
    if (*relicTile(id).first) return content::relicLabel(static_cast<content::Relic>(id)).name;
    return "遗物 "+to_string(id);
}

void status(Node* hud, const Skin& skin, const View& v,
            const EnemyArt& enemy, int enemyMax, const View* before) {
    const bool coop = v.players.size() > 1;
    const float playerX = 260, enemyX = coop ? 717.f : 646.f;
    auto* draw = DrawNode::create();
    hud->addChild(draw);
    divider(draw,playerX);
    divider(draw,enemyX);
    if (coop) divider(draw,494);

    write(hud,skin,"列车  "+to_string(v.train.health)+"/"+to_string(v.maxTrainDurability),at(77,333),14);
    write(hud,skin,"盾 "+to_string(v.train.shield),at(146,333),14);
    bar(draw,24,346,140,v.train.health,v.maxTrainDurability,before ? before->train.health : v.train.health);
    if (v.relicIds.empty()) {
        write(hud,skin,"无遗物",at(211,341),14,muted);
    } else {
        for (std::size_t i=0;i<v.relicIds.size();++i) {
            const auto pos = at(206.f+(static_cast<float>(i)-(v.relicIds.size()-1)*0.5f)*25.f,340);
            const auto [name,size] = relicTile(v.relicIds[i]);
            auto* badge = PaintedControl::create({22,25},{});
            badge->setPosition(pos);
            hud->addChild(badge);
            plate(badge,{11,12.5f},{22,25});
            if (*name) asset(badge,name,{11,12.5f},size);
            else write(badge,skin,to_string(v.relicIds[i]),{11,12.5f},11);
            auto* tip = Tooltip::create(relicName(v.relicIds[i]),skin);
            hud->addChild(tip,4);
            badge->setHoverHandler([tip,pos](bool inside, Vec2) {
                if (inside) tip->showAt(pos);
                else tip->hide();
            });
        }
    }

    asset(hud,v.roleId == 2 ? "researcher" : "engineer",at(287,340),{47,47});
    const auto maxHealth = roleHealth(v.roleId,v.player.health);
    write(hud,skin,roleName(v.roleId)+"  "+to_string(v.player.health)+"/"+to_string(maxHealth),
          at(376,333),14);
    write(hud,skin,"盾 "+to_string(v.player.shield),at(458,333),14);
    bar(draw,318,346,v.roleId == 1 && coop ? 77.f : 126.f,v.player.health,maxHealth,
        before ? before->player.health : v.player.health);
    if (v.roleId == 1) {
        const float partStart = coop ? 412.f : 500.f;
        for (int i=0;i<3;++i)
            asset(hud,i<v.parts ? "nut" : "socket",at(partStart+i*20,349),{17,16});
        write(hud,skin,to_string(v.parts)+"/3",at(partStart+68,348),13);
    }

    for (const auto& peer : v.players) {
        if (peer.unit.actor == v.player.actor) continue;
        asset(hud,peer.roleId == 2 ? "researcher" : "engineer",at(520,340),{43,43});
        const auto maxPeer = roleHealth(peer.roleId,peer.unit.health);
        write(hud,skin,roleName(peer.roleId)+" "+to_string(peer.unit.health)+"/"+to_string(maxPeer)+
              "  盾"+to_string(peer.unit.shield),at(615,332),14,cream,143);
        int peerBefore=peer.unit.health;
        if (before) for (const auto& previous : before->players)
            if (previous.unit.actor==peer.unit.actor) peerBefore=previous.unit.health;
        bar(draw,546,353,79,peer.unit.health,maxPeer,peerBefore);
        write(hud,skin,"能"+to_string(peer.energy)+"  牌"+to_string(peer.handCount)+
              (v.phase == Phase::Finished ? "" : peer.ended ? "  已结束" : "  行动中"),at(625,346),13,cream,145);
    }

    const auto center = at(enemyX+27,341);
    if (enemy.type == adventure::EnemyType::Raider) {
        asset(hud,"raider",center,{40,40});
    } else {
        // Use the same texture as the world sprite, cropped to the driver's face.
        auto* face = Sprite::create(string("train/")+enemy.image,enemy.portrait);
        if (face) {
            face->setScale(40.f/face->getContentSize().width);
            face->setPosition(center);
            hud->addChild(face);
        }
    }
    write(hud,skin,enemy.name+"  "+to_string(v.enemy.health)+"/"+to_string(enemyMax),
          at(enemyX+(coop ? 109.f : 116.f),333),14,cream,coop ? 109.f : 130.f);
    bar(draw,enemyX+53,346,103,v.enemy.health,enemyMax,before ? before->enemy.health : v.enemy.health,true);
    if (auto* poison = picture(hud,"train/icons/poison-bottle.png",at(898,333),{16,16}))
        poison->setColor(green);
    write(hud,skin,"毒 "+to_string(v.enemy.poison),at(926,333),14,green);
    write(hud,skin,"盾 "+to_string(v.enemy.shield),at(914,347),13);
}

void turn(Node* hud, const Skin& skin, const View& v, const EnemyArt& enemy) {
    asset(hud,"round",at(480,30),{153,48});
    write(hud,skin,"第 "+to_string(v.round)+" 回合",at(480,30),17,cream,102);
    if (v.intent) {
        const float y = enemy.intentY;
        asset(hud,"intent",at(enemy.centerX,y),{216,67});
        write(hud,skin,"攻击"+actorName(v,v.intent->target,enemy.name)+"  "+to_string(v.intent->damage),
              at(enemy.centerX+21,y-14),17,cream,164);
    }
}

void instruments(Node* hud, const Skin& skin, const View& v,const View* before) {
    asset(hud,"dial",at(86,443),{140,141});
    const Vec2 axle = at(86-70+191.f*140/382,443-70.5f+275.f*141/386);
    auto* needle = DrawNode::create();
    hud->addChild(needle);
    const auto ray = [](float amount, float r) {
        constexpr float pi = 3.14159265f;
        const float t = (145.f-110.f*amount/3.f)*pi/180.f;
        return Vec2(std::cos(t)*r,std::sin(t)*r);
    };
    for (int value=0;value<=3;++value)
        write(hud,skin,to_string(value),axle+ray(static_cast<float>(value),41),14,ink);
    needle->setPosition(axle);
    const Vec2 tip = ray(static_cast<float>(std::clamp(v.energy,0,3)),54);
    const Vec2 side = tip.getNormalized().getPerp()*2.8f;
    const Vec2 poly[] = {side, tip, -side};
    if (before && before->energy!=v.energy) {
        needle->setRotation(36.67f*static_cast<float>(before->energy-v.energy));
        needle->runAction(EaseOut::create(RotateTo::create(0.28f,0),2.f));
    }
    needle->drawSolidPoly(poly,3,Color4F(0.78f,0.29f,0.09f,1));
    needle->drawDot(Vec2::ZERO,4.f,Color4F(0.38f,0.20f,0.08f,1));
    needle->drawDot(Vec2::ZERO,2.f,Color4F(1,0.71f,0.24f,1));
    plate(hud,at(86,516),{109,27});
    write(hud,skin,"能量 "+to_string(v.energy)+"/3",at(86,515),16);
    for (const auto& [y,value] : {std::pair<float,string>{416.f,"抽牌 "+to_string(v.drawCount)},
                                 {468.f,"弃牌 "+to_string(v.discardCount)}}) {
        plate(hud,at(193,y),{67,40});
        write(hud,skin,value,at(193,y),14);
    }
}

Node* handCard(Node* hud, const Skin& skin, const CardData& data, Vec2 center,
              float angle, bool enabled, bool selected, Click click) {
    const Size size(113,151);
    auto* card = PaintedControl::create(size,std::move(click));
    card->setPosition(center);
    card->setRotation(angle);
    hud->addChild(card,selected ? 2 : 1);
    if (auto* face = asset(card,"paper",{56.5f,75.5f},size)) card->setFace(face);
    else plate(card,{56.5f,75.5f},size);
    croppedArt(card,data.image,{56.5f,99},{100,87});
    auto* badge = DrawNode::create();
    card->addChild(badge);
    badge->drawDot({14,136},14,Color4F(0.9f,0.65f,0.31f,1));
    badge->drawDot({14,136},12,Color4F(0.05f,0.14f,0.16f,1));
    write(card,skin,data.cost,{14,136},16);
    write(card,skin,data.title,{57,44},17,ink,101);
    auto* effects = write(card,skin,data.effect,{57,21},13,ink,101);
    if (effects->getContentSize().height*effects->getScale() > 28)
        effects->setScale(28/effects->getContentSize().height);
    card->frameCards(selected);
    card->setEnabled(enabled);
    return card;
}

void lever(Node* hud, const Skin& skin, const string& caption, bool enabled, Click click) {
    auto* control = PaintedControl::create({175,98},std::move(click));
    control->setPosition(at(856,475));
    hud->addChild(control);
    control->setFace(asset(control,"lever",{87.5f,57},{175,124}));
    if (!enabled) control->setEnabled(false);
    write(control,skin,caption,{87.5f,37},19,cream,140);
}

void hint(Node* hud, const Skin& skin, const string& message) {
    write(hud,skin,message,at(884,419),14,cream,104);
}

void logButton(Node* hud, const Skin& skin, Click click) {
    auto* control = PaintedControl::create({94,34},std::move(click));
    control->setPosition(at(891,387));
    hud->addChild(control);
    plate(control,{47,17},{94,33});
    control->setFace(asset(control,"book",{21,17},{34,27}));
    write(control,skin,"日志",{62,17},14);
}
} // namespace cockpit
