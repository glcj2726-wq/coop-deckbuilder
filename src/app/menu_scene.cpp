#include "menu_scene.h"
#include "battle_scene.h"
#include "battle_cockpit.h"
#include "content/battle_adapter.h"

#include <array>
#include <map>
#include <utility>

namespace {
using namespace cocos2d;
using namespace railui;
using std::string;
using std::to_string;

const Color3B parchment{255,225,159}, brass{255,181,85}, ivory{255,239,210};
const Color4F gold{1.f,.74f,.32f,1}, steel{.032f,.106f,.113f,1};

// The painted controls use top-left coordinates in the 960 x 540 design space.
Vec2 at(float x, float top) { return {x,540-top}; }

void art(Node* parent, const string& file, Vec2 center, float w, float h) {
    auto* sprite = Sprite::create("train/menu/"+file+".png");
    const auto size = sprite->getContentSize();
    sprite->setScale(w/size.width,h/size.height);
    sprite->setPosition(center);
    parent->addChild(sprite);
}

void caption(Node* parent, const string& value, float x, float top, float size,
             Color3B color = parchment, bool left = false) {
    auto* label = Label::createWithSystemFont(value,"Microsoft YaHei",size);
    if (size>=17) label->enableBold();
    label->setColor(color);
    label->enableShadow(Color4B(15,8,4,210),Size(1,-2));
    if (left) label->setAnchorPoint({0,.5f});
    label->setPosition(at(x,top));
    parent->addChild(label);
}

// A painted sprite and its hit box move together, including in letterboxed windows.
class MenuControl final : public railui::Control {
public:
    static MenuControl* add(Node* parent, float x, float top, float w, float h, Click action) {
        auto* control = make<MenuControl>({w,h});
        control->setPosition(at(x,top));
        control->setCascadeColorEnabled(true);
        control->bind(std::move(action));
        parent->addChild(control);
        return control;
    }
private:
    void refresh() override {
        setScale(pressed_ ? .98f : hot_ ? 1.018f : 1.f);
        setColor(pressed_ ? Color3B(224,190,163) : Color3B::WHITE);
    }
};

void imageButton(Node* parent, const string& file, float x, float top, float w, float h, Click action) {
    auto* button = MenuControl::add(parent,x,top,w,h,std::move(action));
    art(button,file,{w/2,h/2},w,h);
}

// Bevelled carriage plates. Separate borders keep both portraits selectable.
std::array<Vec2,8> outline(float x, float top, float w, float h, float c) {
    return {at(x+c,top),at(x,top+c),at(x,top+h-c),at(x+c,top+h),
                           at(x+w-c,top+h),at(x+w,top+h-c),at(x+w,top+c),at(x+w-c,top)};
}

void plate(DrawNode* pen, float x, float top, float w, float h, float cut, Color4F fill) {
    const auto corners = outline(x,top,w,h,cut);
    pen->drawSolidPoly(corners.data(),8,fill);
}

void trim(DrawNode* pen, float x, float top, float w, float h, float c, float radius, Color4F color) {
    const auto points = outline(x,top,w,h,c);
    for (int i=0; i<8; ++i) pen->drawSegment(points[i],points[(i+1)%8],radius,color);
}

void plaque(Node* page,float x,float top,float w,float h) {
    auto* pen = DrawNode::create();
    page->addChild(pen);
    plate(pen,x-3,top-3,w+6,h+9,17,{.04f,.023f,.012f,.96f});
    plate(pen,x,top,w,h,15,steel);
    trim(pen,x,top,w,h,15,2,gold);
    trim(pen,x+5,top+5,w-10,h-10,12,.7f,{.7f,.42f,.18f,1});
    for (float i : {x+13,x+w-13}) for (float j : {top+14,top+h-14}) {
        pen->drawDot(at(i,j),3.4f,Color4F::BLACK);
        pen->drawDot(at(i,j),2.4f,gold);
    }
}

class MenuScene final : public Scene {
public:
    CREATE_FUNC(MenuScene);
    bool init() override {
        if (!Scene::init()) return false;
        auto* keys = EventListenerKeyboard::create();
        keys->onKeyReleased = [this](EventKeyboard::KeyCode key, Event*) {
            if (key == EventKeyboard::KeyCode::KEY_ESCAPE && back_) {
                auto action = back_;
                action();
            }
        };
        _eventDispatcher->addEventListenerWithSceneGraphPriority(keys,this);
        home();
        return true;
    }

private:
    battle::Id chosen_ = 1;
    Click back_;

    void page(const string& background, Click back = {}) {
        removeAllChildren();
        back_ = std::move(back);
        art(this,background,at(480,270),960,540);
        if (back_) imageButton(this,"back",73,31,128,45,back_);
    }

    void home() {
        page("title-bg");
        const Click actions[] = {
            [this]{ selectCrew(); }, [this]{ cooperation(); },
            [this]{ rules(); }, []{ Director::getInstance()->end(); }
        };
        for (int i=0; i<4; ++i) {
            auto* button = MenuControl::add(this,158,257+64.f*i,260,62,actions[i]);
            auto* sign = Sprite::create("train/menu/buttons.png",Rect(0,i*111.f,460,110));
            sign->setPosition(130,31);
            sign->setScale(960.f/1672);
            button->addChild(sign);
        }
    }

    static void launch(const LocalBattleOptions& options) {
        Director::getInstance()->replaceScene(createBattleScene(options));
    }

    void selectCrew() {
        page("depot",[this]{ home(); });
        art(this,"heading",at(480,46),500,74);
        portrait(1,271,"engineer","护车  ·  维修");
        portrait(2,687,"researcher","施毒  ·  持续伤害");
        imageButton(this,"go",480,485,456,81,[this] {
            LocalBattleOptions options;
            options.roleId = chosen_;
            launch(options);
        });
    }

    void portrait(battle::Id id, float x, const string& file, const string& style) {
        const auto& member = content::catalog().characters.at(content::roleFromId(id));
        const bool selected = chosen_ == id;
        auto* card = MenuControl::add(this,x,268,400,328,[this,id] {
            if (chosen_ == id) return;
            chosen_ = id;
            selectCrew();
        });
        // Use the same coordinate system as the page for the framed artwork.
        auto* face = Node::create();
        face->setPosition(Vec2(200,164)-at(x,268));
        card->addChild(face);
        auto* base = DrawNode::create();
        face->addChild(base);
        plate(base,x-204,102,408,336,20,{.027f,.012f,.006f,.92f});
        plate(base,x-198,106,396,323,16,steel);
        art(face,file,at(x,230),390,239);
        auto* rim = DrawNode::create();
        face->addChild(rim);
        const Color4F copper{.72f,.41f,.16f,1};
        const Color4F bright{1,.86f,.47f,1};
        if (selected) {
            for (float radius : {9.f,6.f,4.f})
                trim(rim,x-199,105,398,326,18,radius,{1,.32f,.015f,.23f});
        }
        trim(rim,x-199,105,398,326,18,3.6f,selected ? Color4F(1,.32f,.01f,1) : copper);
        trim(rim,x-199,105,398,326,18,1.6f,selected ? bright : gold);
        trim(rim,x-195,109,390,318,15,.9f,selected ? gold : copper);
        rim->drawSegment(at(x-194,359),at(x-184,349),1,gold);
        rim->drawSegment(at(x-184,349),at(x+184,349),1,gold);
        rim->drawSegment(at(x+184,349),at(x+194,359),1,gold);
        // The original tick was cut out of the engineer portrait. Both slots share one badge.
        if (selected) {
            art(face,"check",at(x+163,132),71,52);
        } else {
            const Vec2 corner[] = {at(x+123,110),at(x+160,142),at(x+185,148),
                                   at(x+194,158),at(x+194,124),at(x+180,110)};
            rim->drawSolidPoly(corner,6,{.18f,.083f,.028f,1});
            rim->drawPoly(corner,6,true,gold);
            rim->drawDot(at(x+174,126),5,Color4F::BLACK);
            rim->drawDot(at(x+174,126),3.6f,copper);
            rim->drawSegment(at(x+172,127),at(x+176,125),.7f,gold);
        }
        caption(face,member.name,x-165,371,29,parchment,true);
        rim->drawSegment(at(x-55,362),at(x-55,383),.65f,gold);
        art(face,"heart",at(x-33,372),22,21);
        caption(face,to_string(member.health),x-6,371,22);
        rim->drawSegment(at(x-176,392),at(x+5,392),.65f,gold);
        caption(face,style,x-165,407,18,parchment,true);
        imageButton(face,"book",x+106,389,154,42,[this,id]{ deck(id); });
    }

    void deck(battle::Id role) {
        page("depot",[this]{ selectCrew(); });
        const auto& catalog = content::catalog();
        const auto& member = catalog.characters.at(content::roleFromId(role));
        std::map<battle::Id,int> counts;
        for (auto id : member.deck) ++counts[id];
        plaque(this,148,15,664,61);
        caption(this,member.name+"    /    初始牌组   "+to_string(member.deck.size())+" 张",480,45,24);
        int i = 0;
        for (const auto& [id,count] : counts) {
            const auto& card = catalog.definitions.at(id);
            const float x = 52.f+438.f*(i%2), top = 94.f+135.f*(i/2);
            plaque(this,x,top,418,121);
            const auto path = cockpit::cardArt(id);
            if (!path.empty()) {
                auto* image = Sprite::create(path);
                const auto size = image->getContentSize();
                image->setPosition(at(x+65,top+60));
                image->setScale(98/size.width,87/size.height);
                addChild(image);
            }
            caption(this,catalog.names.at(id),x+133,top+31,21,parchment,true);
            caption(this,"× "+to_string(count),x+262,top+31,18,brass);
            caption(this,to_string(card.cost)+" 能量",x+350,top+31,16,ivory);
            auto description = content::cardLabel(id,card.effects).description;
            const auto split = description.find("，");
            if (split != string::npos) description.replace(split,string("，").size(),"\n");
            caption(this,description,x+133,top+76,16,ivory,true);
            ++i;
        }
        caption(this,"同名牌合并显示，右侧标注每次出牌的能量消耗。",480,510,16);
    }

    void cooperation() {
        page("depot",[this]{ home(); });
        plaque(this,169,111,622,318);
        caption(this,"双人合作",480,165,30);
        caption(this,"局域网房间请用 CoopDeckbuilder.exe --lan 打开。",480,225,18,ivory);
        caption(this,"点击「换视角」，轮流操作工程师和研究员。",480,264,18,ivory);
        caption(this,"两人都结束回合后，掠夺者才会行动。",480,297,17,ivory);
        auto* demo = GameButton::create({246,52},"开始同机双人演示",[] {
            LocalBattleOptions options;
            options.coopDemo = true;
            launch(options);
        });
        demo->setPosition(at(480,366));
        addChild(demo);
    }

    void rules() {
        page("depot",[this]{ home(); });
        plaque(this,120,68,720,404);
        caption(this,"游戏说明",480,114,30);
        const auto row = [this](float top,const string& heading,const string& detail) {
            caption(this,heading,207,top,20,brass);
            caption(this,detail,282,top,17,ivory,true);
        };
        row(179,"护送目标","击退掠夺者。列车耐久或任一成员生命归零就会失败。");
        row(232,"敌人预告","先看敌人要攻击谁、打多少，再决定给自己或列车加盾。");
        row(285,"出牌","选中攻击牌后点敌人出牌，点原牌取消。防御牌直接生效。");
        row(338,"结束回合","打完想出的牌，点击右侧拉杆。下回合恢复能量并抽牌。");
        row(391,"战斗记录","点击右下方的「日志」，查看伤害、护盾和中毒记录。");
        caption(this,"同机双人可切换视角，双方都结束回合后统一结算。",480,439,15);
    }
};
} // namespace

cocos2d::Scene* createMenuScene() {
    return MenuScene::create();
}
