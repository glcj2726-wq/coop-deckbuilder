#pragma once
#include "room.h"
#include <functional>

namespace cocos2d { class Scene; }

namespace net {
struct LobbyView {
    bool connected = false, host = false, full = false, busy = false;
    Player local{}, other{};
    std::string address, message;
};

using LobbyClick = std::function<void(char, std::string)>;
cocos2d::Scene* createLobbyScene(const LobbyView& view, LobbyClick click);
}
