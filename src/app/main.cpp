#include "network/game_room.h"
#include "battle_scene.h"
#include <sstream>

namespace {
class Application final : public cocos2d::Application {
public:
    explicit Application(const std::wstring& args) {
        std::wistringstream input(args);
        std::wstring arg;
        while (input >> arg) {
            if (arg == L"--lan") lan_ = true;
            if (arg == L"--large") large_ = true;
            if (arg == L"--seed") input >> battle_.seed;
            if (arg == L"--researcher") battle_.roleId = 2;
            if (arg == L"--coop-demo") battle_.coopDemo = true;
            if (arg == L"--demo-relics") battle_.demoRelics = true;
        }
    }
private:
    bool large_ = false, lan_ = false;
    LocalBattleOptions battle_;
    void initGLContextAttrs() override {
        GLContextAttrs attrs{8, 8, 8, 8, 24, 8, 0};
        cocos2d::GLView::setGLContextAttrs(attrs);
    }

    bool applicationDidFinishLaunching() override {
        auto* director = cocos2d::Director::getInstance();
        auto* view = cocos2d::GLViewImpl::createWithRect(
            "Coop Deckbuilder", large_ ? cocos2d::Rect(0, 0, 1200, 720) : cocos2d::Rect(0, 0, 960, 540));
        if (!view) {
            return false;
        }
        director->setOpenGLView(view);
        director->setDisplayStats(false);
        view->setDesignResolutionSize(960, 540, ResolutionPolicy::SHOW_ALL);
        auto* scene = lan_ ? net::openRoom() : createBattleScene(battle_);
        if (!scene) return false;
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

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR args, int) {
    Application app(args);
    return app.run();
}
