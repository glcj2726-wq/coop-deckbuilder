#include "adventure/adventure_scene.h"
#include "adventure/run.h"
#include "app/battle_cockpit.h"
#include "app/battle_scene.h"
#include "app/menu_scene.h"

#include <algorithm>
#include <memory>
#include <utility>

namespace adventure {
namespace {
using namespace cocos2d;
using namespace railui;
using std::string;
using std::to_string;
using Journey = std::shared_ptr<Run>;
const Color3B paper{255,235,195}, amber{255,187,93}, mint{128,228,192};

// Like the depot menu, lay out controls in the 960 x 540 design space.
Vec2 at(float x, float top) { return {x,540-top}; }

Label* text(Node* parent, const string& value, float x, float top, float size,
            Color3B color = paper) {
    auto* l = Label::createWithSystemFont(value,"Microsoft YaHei",size);
    if (size >= 17) l->enableBold();
    l->setPosition(at(x,top));
    l->setColor(color);
    l->enableShadow(Color4B(10,8,4,210),Size(1,-2));
    parent->addChild(l);
    return l;
}

void art(Node* parent, const string& file, float x, float top, float w, float h) {
    auto* sprite = Sprite::create("train/"+file+".png");
    if (!sprite) return;
    const auto size = sprite->getContentSize();
    sprite->setScale(w/size.width,h/size.height);
    sprite->setPosition(at(x,top));
    parent->addChild(sprite);
}

void panel(Node* parent, float x, float top, float w, float h) {
    auto* pen = DrawNode::create();
    parent->addChild(pen);
    pen->setPosition(at(x-w/2,top+h/2));
    auto plate = [&](float inset, Color4F color) {
        const float a = inset, r = w-a, t = h-a, cut = 12-a/2;
        const Vec2 corners[] = {{a,a+cut},{a+cut,a},{r-cut,a},{r,a+cut},
                                {r,t-cut},{r-cut,t},{a+cut,t},{a,t-cut}};
        pen->drawSolidPoly(corners,8,color);
    };
    plate(0,{.045f,.028f,.02f,.93f});
    plate(2,{.85f,.55f,.21f,1});
    plate(4,{.045f,.13f,.14f,1});
    for (float side : {14.f,w-14}) for (float edge : {13.f,h-13}) {
        pen->drawDot({side,edge},3.4f,Color4F::BLACK);
        pen->drawDot({side,edge+1},2.3f,{.87f,.60f,.31f,1});
    }
}

GameButton* button(Node* page, const string& label, float x, float top, float width,
                   Click action, bool primary = true) {
    Skin skin;
    if (primary) skin.buttonImage = "train/ui/action-button.png";
    else { skin.copper = 0x386160; skin.ink = 0xffeac4; }
    auto* b = GameButton::create({width,48},label,std::move(action),skin);
    b->setPosition(at(x,top));
    page->addChild(b);
    return b;
}

void home() { Director::getInstance()->replaceScene(createMenuScene()); }
void showStep(const Journey& run);

string stationName(Station station) {
    if (station == Station::Repair) return "维修站";
    if (station == Station::Supply) return "补给站";
    return "未进站";
}

string stageName(std::size_t index) {
    return to_string(index+1)+" / "+to_string(Run::chapter.size())+"    "+
           enemyArt(Run::chapter.at(index).enemy)->name;
}

string departureInfo(const Run& run) {
    string info = "下战开局车盾 +"+to_string(Run::stationShield);
    if (Run::chapter.at(run.battleIndex()+1).enemy == EnemyType::ArmoredCommander) {
        const int aid = run.firstAidAmount();
        info += "    ·    急救 +"+to_string(aid)+"    出发生命 "+
                to_string(run.seat().progress->health+aid)+"/"+to_string(run.character().health);
    }
    return info;
}

string stats(const Run& run) {
    const auto& progress = *run.seat().progress;
    return run.character().name+"    生命 "+to_string(progress.health)+"/"+to_string(run.character().health)
        +"      列车 "+to_string(run.train().current)+"/"+to_string(run.train().maximum)
        +"      牌组 "+to_string(progress.deck.size())+" 张";
}

// One page per choice. A page keeps its own selection until confirmation.
class StationScene final : public Scene {
public:
    CREATE_FUNC(StationScene);
    void display(const Journey& run) {
        run_ = run;
        revision_ = run->revision();
        art(this,"menu/depot",480,270,960,540);
        addChild(LayerColor::create(Color4B(9,14,20,92)));
        if (run->step() == Step::Summary) summary();
        else if (run->step() == Step::Route) route();
        else reward();
    }

private:
    Journey run_;
    Run::Revision revision_ = 0;
    std::vector<CardWidget*> cards_;
    GameButton* confirm_ = nullptr;
    Label* tip_ = nullptr;
    battle::Id selected_ = 0;

    void heading(const string& title) {
        panel(this,480,53,712,86);
        text(this,title,480,38,25,amber);
        text(this,stats(*run_),480,72,16);
    }

    void reward() {
        const bool supply = run_->step() == Step::Supply;
        heading(supply ? "补给站  ·  加选一张牌" :
                "击退"+enemyArt(run_->encounter().enemy)->name+"  ·  选择战利品");
        const auto& catalog = content::catalog();
        const auto& deck = run_->seat().progress->deck;
        panel(this,480,478,764,91);
        tip_ = text(this,supply ? "补给站已排除刚拿到的「"+catalog.names.at(run_->rewards().back())+"」"
                               : "点击一张牌，确认后加入本局牌组",344,463,18);
        text(this,supply ? departureInfo(*run_) :
                           "选牌后选择车站    ·    下一战  "+stageName(run_->battleIndex()+1),344,494,15,mint);
        confirm_ = button(this,supply ? "确认并出发" : "确认并选路线",718,478,217,[this] {
            if (run_->pick(revision_,selected_)) showStep(run_);
        });
        confirm_->setEnabled(false);
        for (const auto id : run_->choices()) {
            const auto& def = catalog.definitions.at(id);
            auto effect = content::cardLabel(id,def.effects).description;
            const auto split = effect.find("，");
            if (split != string::npos) effect.replace(split,string("，").size(),"\n");
            const auto copies = std::count(deck.begin(),deck.end(),id);
            CardData card{catalog.names.at(id),to_string(def.cost),"已持有 "+to_string(copies)+" 张",
                          effect,cockpit::cardArt(id)};
            auto* widget = CardWidget::create(card,[this,id] {
                selected_ = id;
                for (std::size_t i=0; i<cards_.size(); ++i)
                    cards_[i]->setSelected(run_->choices()[i] == id);
                tip_->setString("已选「"+content::catalog().names.at(id)+"」  ·  再次点击其他牌可改选");
                confirm_->setEnabled(true);
            });
            widget->setPosition(at(223.f+257.f*static_cast<float>(cards_.size()),265));
            addChild(widget);
            cards_.push_back(widget);
        }
    }

    void route() {
        const auto next = run_->battleIndex()+1;
        heading("选择车站    ·    下一战  "+stageName(next));
        const auto& train = run_->train();
        const int repair = run_->repairAmount();
        const auto count = run_->seat().progress->deck.size();
        for (const auto station : {Station::Repair,Station::Supply}) {
            const bool fix = station == Station::Repair;
            const float x = fix ? 277.f : 683.f;
            panel(this,x,268,374,310);
            art(this,fix ? "cockpit/nut" : "cockpit/book",x,172,fix ? 87.f : 110.f,84);
            text(this,stationName(station),x,237,26,amber);
            const string benefit = !fix ? "额外三选一，加入一张牌" :
                repair ? "修复列车 "+to_string(repair)+" 点耐久" : "耐久已满，直接出发";
            text(this,benefit,x,276,19);
            text(this,"耐久 "+to_string(train.current+(fix ? repair : 0))+"/"+to_string(train.maximum)
                      +"    ·    牌组 "+to_string(count+(fix ? 0 : 1))+" 张",x,313,18,mint);
            const string action = !fix ? "前往补给站" : repair ? "维修并出发" : "直接出发";
            button(this,action,x,369,216,[this,station] {
                if (run_->visit(revision_,station)) showStep(run_);
            });
        }
        panel(this,480,477,782,88);
        art(this,"cockpit/armor",144,477,39,46);
        text(this,"已获得「"+content::catalog().names.at(run_->rewards().back())+"」    ·    "+
                  departureInfo(*run_),501,461,17,mint);
        const bool boss = Run::chapter.at(next).enemy == EnemyType::ArmoredCommander;
        text(this,boss ? "首轮炮击列车。随后攻击乘员，回合开始时生命 ≤ 25 则集中攻击列车" :
                         "首轮冲撞列车。随后交替攻击乘员（4 点）和列车（8 点）",501,492,16,amber);
    }

    void summary() {
        const auto result = *run_->outcome();
        const bool won = result == battle::Outcome::Victory;
        const string reason = won ? "列车安全抵达终点" : result == battle::Outcome::TrainLost ?
            "列车损毁" : run_->character().name+"倒下";
        panel(this,480,270,794,464);
        text(this,won ? "护送成功" : "护送失败",480,91,35,won ? mint : amber);
        text(this,stageName(run_->battleIndex())+"    ·    "+reason,480,137,19);
        for (std::size_t i=0; i<Run::chapter.size(); ++i) {
            const bool cleared = i < run_->battleIndex() || won;
            const float x = 480.f + (static_cast<float>(i)-1)*222.f;
            const auto color = cleared ? mint : i == run_->battleIndex() ? amber : Color3B{155,160,154};
            text(this,enemyArt(Run::chapter[i].enemy)->name,x,192,21,color);
            const string status = cleared ? "已击退" : i == run_->battleIndex() ? "未击退" : "未到达";
            text(this,i < run_->stations().size() ? status+"  ·  "+stationName(run_->stations()[i]) :
                      status,x,222,16,color);
        }
        text(this,stats(*run_),480,277,19);
        string loot;
        for (auto id : run_->rewards()) loot += "「"+content::catalog().names.at(id)+"」";
        text(this,loot.empty() ? "本局未获得卡牌" : "本局获得  "+loot,480,321,18,amber);
        text(this,"重新护送会保留角色，重置车况、生命和牌组",480,372,15);
        button(this,"返回主菜单",350,425,210,home,false);
        button(this,"重新护送",610,425,210,[this] {
            if (run_->restart(revision_)) showStep(run_);
        });
    }
};

void showStep(const Journey& run) {
    Scene* scene = nullptr;
    if (run->step() == Step::Battle) {
        const auto ticket = run->revision();
        const auto& encounter = run->encounter();
        // The callback owns the run, never the scene that launched this battle.
        scene = createAdventureBattleScene(run->seat(),run->train(),encounter.seed,
            [run,ticket](battle::Result result) {
                if (run->finishBattle(ticket,result)) showStep(run);
            },encounter.enemy);
        if (scene) {
            auto* progress = Node::create();
            scene->addChild(progress,10);
            panel(progress,130,30,232,42);
            const auto& player = run->seat().progress;
            const auto count = player ? player->deck.size() : run->character().deck.size();
            text(progress,"护送  "+to_string(run->battleIndex()+1)+" / "+to_string(Run::chapter.size())+
                 "    ·    牌组 "+to_string(count)+" 张",130,30,16);
        } else {
            scene = Scene::create();
            text(scene,"无法开始战斗，请返回主菜单重新选择角色",480,226,21);
            button(scene,"返回主菜单",480,310,200,home);
        }
    } else {
        auto* page = StationScene::create();
        page->display(run);
        scene = page;
    }
    Director::getInstance()->replaceScene(scene);
}
} // namespace

void startEscort(battle::Id roleId) {
    showStep(std::make_shared<Run>(app::Seat{1,roleId},std::random_device{}()));
}
} // namespace adventure
