#include "app/battle_book.h"
#include "app/battle_cockpit.h"
#include "content/battle_adapter.h"
#include <algorithm>

namespace cockpit {
namespace {
using namespace cocos2d;
using namespace battle;
using namespace railui;
using std::string;
using std::to_string;
const Color3B ivory{255,235,198}, mint{122,223,192}, amber{248,184,96};
Vec2 pos(float x,float y) { return {x,540-y}; }

void label(Node* parent,const Skin& skin,string body,float x,float y,float px,
           float width,Color3B color = ivory,bool left = false) {
    auto* l=Label::createWithSystemFont(body,skin.font,px);
    if (px>=18) l->enableBold();
    l->setColor(color);
    if (left) l->setAnchorPoint({0,0.5f});
    if (l->getContentSize().width>width) l->setScale(width/l->getContentSize().width);
    l->setPosition(pos(x,y));
    parent->addChild(l);
}

struct Entry {
    Id id;
    int count, cost;
    std::string name, description, note;
};

std::vector<Entry> rows(const View& v,const app::PersonalPiles& piles,Page tab) {
    std::vector<Entry> entries;
    if (tab == Page::Hand) {
        for (const auto& card : v.hand) {
            const auto info = app::inspect(card,v);
            string note = info.unavailable;
            if (v.ended) note = "本回合已结束";
            if (note.empty()) note = card.choices.empty() ? "直接使用" : "点击敌人";
            entries.push_back({card.card.definition,1,card.cost,info.name,info.detail,note});
        }
    } else if (piles.complete()) {
        const auto& pile = tab==Page::Draw ? piles.draw() : piles.discard();
        const auto& defs = content::catalog().definitions;
        for (const auto& [id,n] : pile) {
            const auto it=defs.find(id);
            if (it==defs.end()) continue;
            entries.push_back({id,n,it->second.cost,content::catalog().names.at(id),app::cardRules(id),{}});
        }
    }
    return entries;
}
} // namespace

void book(Node* root,const Skin& skin,const View& v,const app::PersonalPiles& piles,
          Page tab,int index,bool online,Navigate open,Click close,Click quit) {
    const auto button=[&](int x,int y,int w,const string& value,Click click) {
        auto* b=GameButton::create({float(w),42},value,std::move(click),skin);
        b->setPosition(pos(x,y));
        root->addChild(b);
    };
    const auto panel=[&](int x,int y,int w,int h) {
        auto* face=GamePanel::create({float(w),float(h)},skin);
        face->setPosition(pos(x,y));
        root->addChild(face);
    };
    if (tab==Page::Pause || tab==Page::Quit) {
        const bool confirm = tab==Page::Quit;
        panel(480,269,492,229);
        label(root,skin,confirm ? "确认离开护送？" : "战斗暂停",480,206,26,430,amber);
        label(root,skin,confirm ? "退出后本局进度将丢失，不会结算奖励。" : "单机已暂停，继续后保留当前选择。",
              480,261,18,438);
        // Put the destructive action away from the first click, even on a double tap.
        if (confirm) {
            button(374,329,182,"确认退出",std::move(quit));
            button(586,329,182,"取消退出",[open]{open(Page::Pause,0);});
        } else {
            button(374,329,182,"继续战斗",std::move(close));
            button(586,329,182,"回主菜单",[open]{open(Page::Quit,0);});
        }
        return;
    }
    panel(480,270,816,482);
    const auto role = v.roleId.value_or(0);
    label(root,skin,roleName(v.roleId)+"  /  "+(online ? "联机 · 战斗仍在进行" : "个人战斗手册"),
          480,67,22,690,amber);
    const auto section=[&](Page page,const string& name,float x) {
        if (page==tab) label(root,skin,name,x,121,20,164,mint);
        else button(static_cast<int>(x),121,154,name,[open,page]{ open(page,0); });
    };
    section(Page::Hand,"手牌 "+to_string(v.hand.size()),192);
    section(Page::Draw,"抽牌堆 "+to_string(v.drawCount),384);
    section(Page::Discard,"弃牌堆 "+to_string(v.discardCount),576);
    section(Page::Status,"状态与遗物",768);
    if (tab==Page::Status) {
        const auto row=[&](int y,const string& title,const string& description) {
            label(root,skin,title,167,y,17,130,amber);
            label(root,skin,description,245,y,16,605,ivory,true);
        };
        row(179,role==1 ? "零件 "+to_string(v.parts)+"/3" : "研究员",app::skillText(role));
        row(215,"敌人毒层 "+to_string(v.enemy.poison),"出手前按剩余毒层扣血，无视护盾，随后减 1 层。毒伤致死则取消攻击。");
        row(251,"护盾","受到普通伤害时先消耗护盾。列车和玩家在下回合开始时清盾。");
        row(287,"待发车盾 "+to_string(v.pendingTrainShield),"遗物为你存下的列车护盾，下回合清盾后生效。");
        if (v.relicIds.empty()) row(348,"随身遗物","尚未装备。单人选角页的「遗物体验」可以试玩。");
        int y=330;
        for (const auto id : v.relicIds) {
            if (id<1 || id>3) {
                row(y,relicName(id),"当前版本暂无这件遗物的说明。");
                y+=43;
                continue;
            }
            const auto relic = content::relicLabel(static_cast<content::Relic>(id));
            row(y,relic.name,relic.description);
            y+=43;
        }
    } else {
        const auto cards=rows(v,piles,tab);
        const int count=static_cast<int>(cards.size());
        const int pages=(std::max)(1,(count+3)/4);
        const int page=std::clamp(index,0,pages-1);
        const bool missing=tab!=Page::Hand && !piles.complete();
        label(root,skin,tab==Page::Hand ? "按手牌位置展示  ·  当前出牌预览，伤害为抵盾前数值" :
              "按牌种合并  ·  仅显示自己的牌，不代表抽取顺序",480,167,16,718);
        if (!count) label(root,skin,missing ? "牌堆记录不完整，仅显示张数。" : "这里暂时没有牌。",480,309,21,530);
        for (int i=0;i<4 && page*4+i<count;++i) {
            const auto& entry = cards[page*4+i];
            const float x=292.f+376*(i%2), y=249.f+125*(i/2);
            panel(static_cast<int>(x),static_cast<int>(y),365,114);
            if (auto* image=Sprite::create(cardArt(entry.id))) {
                const auto size=image->getContentSize();
                image->setScale(87/size.width,87/size.height);
                image->setPosition(pos(x-120,y));
                root->addChild(image);
            }
            const auto name=entry.name+(tab==Page::Hand ? "" : "  × "+to_string(entry.count));
            label(root,skin,name,x-62,y-28,18,152,amber,true);
            label(root,skin,to_string(entry.cost)+" 能量",x+129,y-28,16,73);
            label(root,skin,entry.description,x-62,y+(tab==Page::Hand ? 3 : 15),16,224,ivory,true);
            if (!entry.note.empty()) label(root,skin,entry.note,x-62,y+30,15,220,mint,true);
        }
        if (page>0) button(250,470,126,"上一页",[open,tab,page]{ open(tab,page-1); });
        if (page+1<pages) button(710,470,126,"下一页",[open,tab,page]{ open(tab,page+1); });
        if (pages>1) label(root,skin,to_string(page+1)+" / "+to_string(pages),480,440,14,100);
    }
    button(480,470,170,"返回战斗",std::move(close));
}
} // namespace cockpit
