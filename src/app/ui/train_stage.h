#pragma once
#include "app/ui/components.h"

namespace railui {
// Static painted scenery shared by the gallery and the playable scene.
class TrainStage : public cocos2d::Scene {
protected:
    bool init() override;
    bool initCockpit();
    void text(const std::string& str, float x, float top, float px);
    void plaque(float x, float top, float w, float h, bool enemy = false);
    Skin skin_;
    cocos2d::Node* hud_ = nullptr;
private:
    bool buildStage(bool cockpit);
    cocos2d::Sprite* layer(const char* path, float left, float top, float width);
};
} // namespace railui
