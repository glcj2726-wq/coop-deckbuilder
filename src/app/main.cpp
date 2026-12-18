#include "cocos2d.h"

namespace {
class Application final : public cocos2d::Application {
    void initGLContextAttrs() override {
        GLContextAttrs attrs{8, 8, 8, 8, 24, 8, 0};
        cocos2d::GLView::setGLContextAttrs(attrs);
    }

    bool applicationDidFinishLaunching() override {
        auto* director = cocos2d::Director::getInstance();
        auto* view = cocos2d::GLViewImpl::createWithRect(
            "Coop Deckbuilder", cocos2d::Rect(0, 0, 960, 540));
        if (!view) {
            return false;
        }
        director->setOpenGLView(view);
        director->setDisplayStats(false);
        auto* scene = cocos2d::Scene::create();
        // Cocos2d-x 4.0 GL may release an uninitialized vertex buffer on
        // shutdown if nothing was drawn. Keep a real, solid background draw.
        scene->addChild(cocos2d::LayerColor::create(cocos2d::Color4B(20, 33, 46, 255)));
        director->runWithScene(scene);
        return true;
    }

    void applicationDidEnterBackground() override {
        cocos2d::Director::getInstance()->stopAnimation();
    }

    void applicationWillEnterForeground() override {
        cocos2d::Director::getInstance()->startAnimation();
    }
};
}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    Application app;
    return app.run();
}
