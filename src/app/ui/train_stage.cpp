#include "app/ui/train_stage.h"

namespace railui {
using namespace cocos2d;

// World layers use top-left coordinates in the 960 x 540 art layout.
Sprite* TrainStage::layer(const char* path, float left, float top, float width) {
    auto* sprite = Sprite::create(std::string("train/")+path);
    if (!sprite) return nullptr;
    sprite->setAnchorPoint({0,1});
    sprite->setPosition(left,540-top);
    sprite->setScale(width/sprite->getContentSize().width);
    addChild(sprite);
    return sprite;
}

void TrainStage::text(const std::string& str, float x, float top, float px) {
    auto* title = Label::createWithSystemFont(str,skin_.font,px);
    title->enableBold();
    title->setColor({255,236,202});
    title->setPosition(x,540-top);
    hud_->addChild(title);
}

void TrainStage::plaque(float x, float top, float w, float h, bool enemy) {
    auto* d = DrawNode::create();
    hud_->addChild(d);
    d->setPosition(x,540-top-h);
    d->drawSolidRect({0,-2},{w,h},Color4F(0,0,0,0.5f));
    d->drawSolidRect({0,0},{w,h},Color4F(0.61f,0.46f,0.33f,1));
    d->drawSolidRect({2,2},{w-2,h-2},enemy ? Color4F(0.46f,0.15f,0.11f,1)
                                           : Color4F(0.10f,0.12f,0.13f,1));
}

bool TrainStage::init() { return buildStage(false); }
bool TrainStage::initCockpit() { return buildStage(true); }

bool TrainStage::buildStage(bool cockpit) {
    if (!Scene::init()) return false;
    skin_.compactCard = true;
    skin_.cardFrame = "train/ui/card-frame.png";
    skin_.buttonImage = "train/ui/action-button.png";
    layer("world/dusk.png",0,-52,960);
    layer("world/ruins.png",0,cockpit ? -19 : 10,960);
    layer("world/track.png",0,cockpit ? 89 : 142,960);
    if (!cockpit) layer("world/engineer.png",241,98,134);
    if (auto* smoke = layer("fx/smoke.png",cockpit ? 329 : 320,cockpit ? -38 : 20,cockpit ? 151 : 138)) {
        smoke->setFlippedX(true);
        smoke->setOpacity(217);
    }
    if (cockpit) layer("world/engineer.png",242,52,141);
    layer("world/engine.png",cockpit ? 13 : -12,cockpit ? 81 : 121,cockpit ? 607 : 650);
    layer("world/raider.png",715,cockpit ? 137 : 182,221);

    if (cockpit) {
        auto* console = layer("cockpit/console.png",0,318,960);
        if (!console) return false;
        console->setScaleY(222.f / console->getContentSize().height);
    } else {
        auto* base = LayerGradient::create({38,43,46,255},{20,23,25,255});
        base->setContentSize({960,145});
        addChild(base);
        auto* rim = DrawNode::create();
        addChild(rim);
        rim->drawSolidRect({0,145},{960,151},Color4F(0.13f,0.12f,0.11f,1));
        rim->drawSolidRect({0,145},{960,148},Color4F(0.54f,0.41f,0.31f,1));
        if (auto* bolt = layer("icons/lightning-trio.png",25,444,34))
            bolt->setColor({255,244,154});
    }
    hud_ = Node::create();
    hud_->setContentSize(getContentSize());
    addChild(hud_);
    return true;
}
} // namespace railui
