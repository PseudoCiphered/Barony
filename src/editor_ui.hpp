#pragma once

#include <SDL2/SDL.h>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace EditorUI
{
    bool init();
    void shutdown();
    void processEvent(const SDL_Event* event);
    bool handleShortcut(const SDL_Event* event);
    bool wantsMouse();
    bool wantsKeyboard();
    bool isOverChrome();
    bool isAvailable();
    void render();
    std::vector<std::pair<std::string, std::vector<std::string>>> listMapGroups();
    bool setMapGroup(const std::string& mapFilename, const std::string& groupName, bool applyToFamily);
    std::map<std::string, std::string> getMapGroupOverrides();
    bool replaceMapGroupOverrides(const std::map<std::string, std::string>& overrides);
    void showOpenDialog();
    void showSaveDialog();
    void showNewMapDialog();
    void showSpriteDialog();
    void showTileDialog();
    void showShortcutDialog();
    void showAttributesDialog();
    void showHelpDialog();
}
