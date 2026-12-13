#include "main.hpp"
#include "editor.hpp"
#include "editor_ui.hpp"
#include "entity.hpp"
#include "player.hpp"

#include "imgui/imgui.h"
#include "imgui/imgui_impl_sdl.h"
#include "imgui/imgui_impl_opengl3.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <map>
#include <vector>
#include <cstring>
#include <string>
#include <cmath>
#include <cctype>
#include <fstream>
#include <sstream>

extern std::vector<std::string> mapNames;
extern Sint32 mousex, mousey;

namespace
{
    bool gInitialized = false;
    bool gOpenDialogRequested = false;
    bool gAttributesDialogRequested = false;
    bool gHelpDialogRequested = false;
    bool gSaveDialogRequested = false;
    bool gSpriteDialogRequested = false;
    bool gTileDialogRequested = false;
    bool gShortcutDialogRequested = false;
    bool gNewMapDialogRequested = false;
    bool gModalVisible = false;
    bool gOpenFocusRequested = false;
    bool gSaveFocusRequested = false;
    int gCaptureShortcut = -1;
    bool gShortcutConflict = false;
    int gSelectedSpriteIndex = 0;
    char gOpenFilter[96] = "";
    char gOpenFilename[128] = "";
    char gTileFilter[96] = "";
    char gSpriteFilter[96] = "";
    char gSaveName[128] = "";
    char gGroupName[96] = "";
    char gGroupEditTarget[128] = "";
    bool gShowGroupEditor = false;
    bool gGroupApplyToFamily = true;
    std::map<std::string, std::string> gManualMapGroups;
    bool gMapGroupsLoaded = false;
    bool gUiSettingsLoaded = false;
    float gToolRailWidth = 76.0f;
    float gInspectorWidth = 304.0f;
    bool gUseGeneratorFilename = true;
    int gGeneratorRole = 1; // 0 = level-set base, 1 = sublevel, 2 = subroom variant
    int gGeneratorIndex = 0;
    int gGeneratorVariant = 1; // 1..26 = a..z
    bool gGeneratorAutoIndex = true;
    bool gGeneratorAutoVariant = true;
    char gGeneratorFamily[64] = "mine";
    std::map<int, GLuint> gTileTextures;
    std::map<int, GLuint> gSpriteTextures;

    struct ShortcutBinding
    {
        const char* id;     // Stable persistence key; do not change when UI labels change.
        const char* label;
        SDL_Keycode key;
        SDL_Keymod mods;
    };
    ShortcutBinding gShortcuts[] = {
        { "tool.pencil", "Pencil tool",SDLK_1, KMOD_NONE }, { "tool.point-select", "Point / select sprite",SDLK_2, KMOD_NONE },
        { "tool.brush", "Brush tool",SDLK_3, KMOD_NONE }, { "tool.area-select", "Area select tool",SDLK_4, KMOD_NONE },
        { "tool.fill", "Fill tool",SDLK_5, KMOD_NONE }, { "tool.eraser", "Eraser tool",SDLK_6, KMOD_NONE },
        { "tool.rectangle", "Rectangle tool",SDLK_7, KMOD_NONE }, { "tool.ellipse", "Ellipse tool",SDLK_8, KMOD_NONE },
        { "tool.eyedropper", "Eyedropper tool",SDLK_i, KMOD_NONE }, { "sprite.add", "Add sprite",SDLK_b, KMOD_NONE },
        { "sprite.edit", "Edit selected sprite",SDLK_F2, KMOD_NONE }, { "file.new-map", "New map",SDLK_n, KMOD_CTRL },
        { "file.open-map", "Open map",SDLK_o, KMOD_CTRL }, { "file.save-map", "Save map",SDLK_s, KMOD_CTRL },
        { "file.save-as", "Save map as",SDLK_s, static_cast<SDL_Keymod>(KMOD_CTRL | KMOD_SHIFT) },
        { "edit.undo", "Undo",SDLK_z, KMOD_CTRL }, { "edit.redo", "Redo",SDLK_y, KMOD_CTRL },
        { "map.attributes", "Map attributes",SDLK_m, KMOD_CTRL }, { "help.open", "Editor help",SDLK_F1, KMOD_NONE },
        { "shortcuts.open", "Keyboard shortcuts",SDLK_k, KMOD_CTRL },
        { "edit.cut", "Cut selection",SDLK_x, KMOD_CTRL }, { "edit.copy", "Copy selection",SDLK_c, KMOD_CTRL },
        { "edit.paste", "Paste selection",SDLK_v, KMOD_CTRL }, { "edit.select-all", "Select all",SDLK_a, KMOD_CTRL },
        { "edit.delete", "Delete selection",SDLK_DELETE, KMOD_NONE }, { "view.grid", "Toggle grid",SDLK_g, KMOD_CTRL },
        { "view.all-layers", "Toggle all layers",SDLK_l, KMOD_CTRL }, { "view.status-bar", "Toggle status bar",SDLK_i, KMOD_CTRL },
        { "view.toolbox", "Toggle toolbox",SDLK_t, KMOD_CTRL }, { "view.sprites", "Toggle sprites",SDLK_e, KMOD_CTRL },
        { "view.hover-labels", "Toggle hover labels",SDLK_h, KMOD_CTRL }, { "view.3d", "Toggle 3D view",SDLK_f, KMOD_NONE },
        { "file.map-directory", "Open map directory",SDLK_d, KMOD_CTRL },
        { "edit.clear-map", "Clear map",SDLK_n, static_cast<SDL_Keymod>(KMOD_CTRL | KMOD_SHIFT) },
        { "file.next-map", "Open next map",SDLK_PAGEDOWN, KMOD_CTRL },
        { "file.previous-map", "Open previous map",SDLK_PAGEUP, KMOD_CTRL },
        { "palette.choose-tile", "Choose tile",SDLK_t, KMOD_NONE },
        { "sprite.cycle-under-cursor", "Cycle sprites under cursor",SDLK_c, KMOD_NONE },
        { "palette.slot-1", "Select palette slot 1",SDLK_KP_7, KMOD_NONE },
        { "palette.slot-2", "Select palette slot 2",SDLK_KP_8, KMOD_NONE },
        { "palette.slot-3", "Select palette slot 3",SDLK_KP_9, KMOD_NONE },
        { "palette.slot-4", "Select palette slot 4",SDLK_KP_4, KMOD_NONE },
        { "palette.slot-5", "Select palette slot 5",SDLK_KP_5, KMOD_NONE },
        { "palette.slot-6", "Select palette slot 6",SDLK_KP_6, KMOD_NONE },
        { "palette.slot-7", "Select palette slot 7",SDLK_KP_1, KMOD_NONE },
        { "palette.slot-8", "Select palette slot 8",SDLK_KP_2, KMOD_NONE },
        { "palette.slot-9", "Select palette slot 9",SDLK_KP_3, KMOD_NONE },
        { "palette.next", "Next tile palette",SDLK_KP_PLUS, KMOD_NONE },
        { "palette.previous", "Previous tile palette",SDLK_KP_MINUS, KMOD_NONE },
        { "palette.lock", "Lock tile palette",SDLK_KP_MULTIPLY, KMOD_NONE },
        { "palette.random-texturing", "Toggle random palette texturing",SDLK_r, KMOD_NONE },
        { "view.zoom-in", "Zoom in",SDLK_EQUALS, KMOD_CTRL },
        { "view.zoom-out", "Zoom out",SDLK_MINUS, KMOD_CTRL },
        { "view.zoom-reset", "Reset zoom",SDLK_0, KMOD_CTRL }
    };
    constexpr int ShortcutCount = sizeof(gShortcuts) / sizeof(gShortcuts[0]);
    bool gShortcutsLoaded = false;

    constexpr float MenuHeight = 28.0f;
    constexpr float StatusHeight = 28.0f;

    std::string editorPreferencePath(const char* filename)
    {
        char* pref = SDL_GetPrefPath("Barony", "LevelEditor");
        if (!pref) return std::string();
        std::string path(pref);
        SDL_free(pref);
        path += filename;
        return path;
    }

    void loadEditorUiSettings()
    {
        if (gUiSettingsLoaded) return;
        gUiSettingsLoaded = true;
        const std::string path = editorPreferencePath("editor-ui.cfg");
        if (path.empty()) return;
        FILE* file = fopen(path.c_str(), "r");
        if (!file) return;
        char line[256];
        while (fgets(line, sizeof(line), file))
        {
            float value = 0.0f;
            int integer = 0;
            if (sscanf(line, "tool_rail_width=%f", &value) == 1) gToolRailWidth = std::max(60.0f, std::min(260.0f, value));
            else if (sscanf(line, "inspector_width=%f", &value) == 1) gInspectorWidth = std::max(240.0f, std::min(620.0f, value));
            else if (sscanf(line, "left_mouse_tool=%d", &integer) == 1) editorLeftMouseTool = std::max(-1, std::min(8, integer));
            else if (sscanf(line, "right_mouse_tool=%d", &integer) == 1) editorRightMouseTool = std::max(-1, std::min(8, integer));
        }
        fclose(file);
    }

    void saveEditorUiSettings()
    {
        const std::string path = editorPreferencePath("editor-ui.cfg");
        if (path.empty()) return;
        FILE* file = fopen(path.c_str(), "w");
        if (!file) return;
        fprintf(file, "tool_rail_width=%.1f\n", gToolRailWidth);
        fprintf(file, "inspector_width=%.1f\n", gInspectorWidth);
        fprintf(file, "left_mouse_tool=%d\n", editorLeftMouseTool);
        fprintf(file, "right_mouse_tool=%d\n", editorRightMouseTool);
        fclose(file);
    }

    void loadMapGroupOverrides()
    {
        if (gMapGroupsLoaded) return;
        gMapGroupsLoaded = true;
        const std::string path = editorPreferencePath("editor-map-groups.cfg");
        if (path.empty()) return;
        std::ifstream file(path.c_str());
        std::string line;
        while (std::getline(file, line))
        {
            const size_t tab = line.find('\t');
            if (tab == std::string::npos || tab == 0 || tab + 1 >= line.size()) continue;
            gManualMapGroups[line.substr(0, tab)] = line.substr(tab + 1);
        }
    }

    void saveMapGroupOverrides()
    {
        const std::string path = editorPreferencePath("editor-map-groups.cfg");
        if (path.empty()) return;
        std::ofstream file(path.c_str(), std::ios::trunc);
        if (!file) return;
        for (const auto& entry : gManualMapGroups)
        {
            if (entry.first.find('\t') == std::string::npos && entry.second.find('\t') == std::string::npos && entry.second.find('\n') == std::string::npos)
                file << entry.first << '\t' << entry.second << '\n';
        }
    }

    std::string mapStem(const std::string& name)
    {
        if (name.size() >= 4 && name.substr(name.size() - 4) == ".lmp") return name.substr(0, name.size() - 4);
        return name;
    }

    std::string titleCaseFamily(const std::string& value)
    {
        if (value.empty()) return "Other maps";
        std::string result = value;
        bool upper = true;
        for (char& c : result)
        {
            if (c == '_' || c == '-') { c = ' '; upper = true; }
            else if (upper) { c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); upper = false; }
        }
        return result;
    }

    std::string automaticMapFamily(const std::string& filenameValue)
    {
        std::string stem = mapStem(filenameValue);
        size_t digitEnd = stem.size();
        if (!stem.empty() && std::isalpha(static_cast<unsigned char>(stem.back())) && digitEnd >= 3
            && std::isdigit(static_cast<unsigned char>(stem[digitEnd - 2]))
            && std::isdigit(static_cast<unsigned char>(stem[digitEnd - 3]))) --digitEnd;
        if (digitEnd >= 2 && std::isdigit(static_cast<unsigned char>(stem[digitEnd - 1]))
            && std::isdigit(static_cast<unsigned char>(stem[digitEnd - 2])))
            stem.resize(digitEnd - 2);
        return stem;
    }

    std::string manualGroupForMap(const std::string& filenameValue)
    {
        auto perMap = gManualMapGroups.find(filenameValue);
        if (perMap != gManualMapGroups.end() && !perMap->second.empty()) return perMap->second;
        const std::string familyKey = std::string("@family:") + automaticMapFamily(filenameValue);
        auto perFamily = gManualMapGroups.find(familyKey);
        return perFamily != gManualMapGroups.end() ? perFamily->second : std::string();
    }

    struct MapBrowserTree
    {
        std::map<std::string, std::map<std::string, std::vector<std::string>>> groups;
    };

    bool hasNumberedFamilyChildren(const std::string& family)
    {
        for (const std::string& file : mapNames)
        {
            if (file.size() < 4 || file.substr(file.size() - 4) != ".lmp") continue;
            const std::string candidate = mapStem(file);
            if (candidate.size() < family.size() + 2 || candidate.compare(0, family.size(), family) != 0) continue;
            if (std::isdigit(static_cast<unsigned char>(candidate[family.size()]))
                && std::isdigit(static_cast<unsigned char>(candidate[family.size() + 1]))) return true;
        }
        return false;
    }

    MapBrowserTree buildMapBrowserTree()
    {
        loadMapGroupOverrides();
        MapBrowserTree tree;
        for (const std::string& file : mapNames)
        {
            if (file.size() < 4 || file.substr(file.size() - 4) != ".lmp") continue;
            const std::string stem = mapStem(file);
            std::string group;
            std::string root = stem;
            const std::string customGroup = manualGroupForMap(file);
            if (!customGroup.empty())
            {
                group = customGroup;
            }
            else
            {
                size_t digitEnd = stem.size();
                if (!stem.empty() && std::isalpha(static_cast<unsigned char>(stem.back())) && digitEnd >= 3
                    && std::isdigit(static_cast<unsigned char>(stem[digitEnd - 2]))
                    && std::isdigit(static_cast<unsigned char>(stem[digitEnd - 3])))
                    --digitEnd; // trailing letter is a random subroom variant
                if (digitEnd >= 2 && std::isdigit(static_cast<unsigned char>(stem[digitEnd - 1]))
                    && std::isdigit(static_cast<unsigned char>(stem[digitEnd - 2])))
                {
                    group = titleCaseFamily(automaticMapFamily(file));
                    root = stem.substr(0, digitEnd);
                }
                else if (hasNumberedFamilyChildren(stem))
                {
                    // The unsuffixed family map (for example mine.lmp) is the
                    // level-set base, so show it in the same group as mine00+.
                    group = titleCaseFamily(stem);
                }
                else
                {
                    group = "Other maps";
                }
            }
            tree.groups[group][root].push_back(file);
        }
        for (auto& group : tree.groups)
            for (auto& root : group.second)
                std::sort(root.second.begin(), root.second.end());
        return tree;
    }

    std::string automaticMapGroup(const std::string& filenameValue)
    {
        const std::string family = automaticMapFamily(filenameValue);
        const std::string stem = mapStem(filenameValue);
        if (family != stem || hasNumberedFamilyChildren(stem)) return titleCaseFamily(family);
        return "Other maps";
    }

    bool mapNameExists(const std::string& stem)
    {
        const std::string candidate = stem + ".lmp";
        if (candidate == filename) return true;
        return std::find(mapNames.begin(), mapNames.end(), candidate) != mapNames.end();
    }

    int nextConnectedSublevelIndex(const std::string& family)
    {
        // generateDungeon loads 00, 01, ... and stops at the first missing map.
        // Always use that first gap; placing a higher number there would make
        // the game silently stop before reaching it.
        for (int i = 0; i < 100; ++i)
        {
            char suffix[8];
            snprintf(suffix, sizeof(suffix), "%02d", i);
            if (!mapNameExists(family + suffix)) return i;
        }
        return 99;
    }

    int nextConnectedVariantIndex(const std::string& family, int level)
    {
        for (int i = 0; i < 26; ++i)
        {
            char suffix[8];
            snprintf(suffix, sizeof(suffix), "%02d%c", std::max(0, std::min(99, level)), static_cast<char>('a' + i));
            if (!mapNameExists(family + suffix)) return i;
        }
        return 25;
    }

    bool generatorSequenceGapForManualChoice(const std::string& family, int level, int choice, bool subroom)
    {
        const int firstAvailable = subroom ? nextConnectedVariantIndex(family, level) : nextConnectedSublevelIndex(family);
        return choice > firstAvailable;
    }

    std::string makeGeneratorFilename()
    {
        std::string family(gGeneratorFamily);
        while (!family.empty() && (family.back() == ' ' || family.back() == '\t')) family.pop_back();
        size_t first = family.find_first_not_of(" \t");
        if (first == std::string::npos) return std::string();
        family.erase(0, first);
        for (char& c : family)
        {
            if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-')) return std::string();
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        char suffix[8] = "";
        if (gGeneratorRole == 1)
        {
            const int index = gGeneratorAutoIndex ? nextConnectedSublevelIndex(family) : std::max(0, std::min(99, gGeneratorIndex));
            snprintf(suffix, sizeof(suffix), "%02d", index);
        }
        else if (gGeneratorRole == 2)
        {
            const int level = std::max(0, std::min(99, gGeneratorIndex));
            const int variant = gGeneratorAutoVariant ? nextConnectedVariantIndex(family, level) : std::max(0, std::min(25, gGeneratorVariant - 1));
            snprintf(suffix, sizeof(suffix), "%02d%c", level, static_cast<char>('a' + variant));
        }
        return family + suffix + ".lmp";
    }

    void inferGeneratorFamilyFromCurrentMap()
    {
        std::string stem = mapStem(filename);
        if (stem.empty()) stem = "mine";
        size_t digitEnd = stem.size();
        if (!stem.empty() && std::isalpha(static_cast<unsigned char>(stem.back())) && digitEnd >= 3
            && std::isdigit(static_cast<unsigned char>(stem[digitEnd - 2]))
            && std::isdigit(static_cast<unsigned char>(stem[digitEnd - 3])))
        {
            gGeneratorVariant = stem.back() - 'a' + 1;
            --digitEnd;
            gGeneratorRole = 2;
        }
        else
        {
            gGeneratorVariant = 1;
            gGeneratorRole = 1;
        }
        if (digitEnd >= 2 && std::isdigit(static_cast<unsigned char>(stem[digitEnd - 1])) && std::isdigit(static_cast<unsigned char>(stem[digitEnd - 2])))
        {
            gGeneratorIndex = std::atoi(stem.substr(digitEnd - 2, 2).c_str());
            snprintf(gGeneratorFamily, sizeof(gGeneratorFamily), "%s", stem.substr(0, digitEnd - 2).c_str());
        }
        else
        {
            // When the current file is already a saved level-set base, default
            // to creating its first missing sublevel instead of suggesting the
            // same base filename and accidentally replacing it.
            gGeneratorRole = mapNameExists(stem) ? 1 : 0;
            gGeneratorIndex = 0;
            gGeneratorVariant = 1;
            gGeneratorAutoIndex = true;
            gGeneratorAutoVariant = true;
            snprintf(gGeneratorFamily, sizeof(gGeneratorFamily), "%s", stem.c_str());
        }
        if (!gGeneratorFamily[0]) snprintf(gGeneratorFamily, sizeof(gGeneratorFamily), "mine");
    }

    ImVec4 color(float r, float g, float b, float a = 1.0f)
    {
        return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a);
    }

    bool containsInsensitive(const char* haystack, const char* needle)
    {
        if (!needle || !needle[0])
        {
            return true;
        }
        if (!haystack)
        {
            return false;
        }

        std::string source(haystack);
        std::string query(needle);
        for (char& c : source)
        {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        for (char& c : query)
        {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return source.find(query) != std::string::npos;
    }

    GLuint tileTexture(int tileIndex)
    {
        if (tileIndex < 0 || static_cast<Uint32>(tileIndex) >= numtiles || !tiles || !tiles[tileIndex])
        {
            return 0;
        }

        auto existing = gTileTextures.find(tileIndex);
        if (existing != gTileTextures.end())
        {
            return existing->second;
        }

        SDL_Surface* converted = SDL_ConvertSurfaceFormat(tiles[tileIndex], SDL_PIXELFORMAT_RGBA32, 0);
        if (!converted)
        {
            return 0;
        }
        if (SDL_MUSTLOCK(converted) && SDL_LockSurface(converted) != 0)
        {
            SDL_FreeSurface(converted);
            return 0;
        }

        // Upload on texture unit zero and restore the caller's GL pixel/texture state.
        GLint previousActiveTexture = GL_TEXTURE0;
        GLint previousTextureBinding = 0;
        GLint previousUnpackAlignment = 4;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &previousActiveTexture);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTextureBinding);
        glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousUnpackAlignment);

        GLuint texture = 0;
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, converted->w, converted->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, converted->pixels);
        glPixelStorei(GL_UNPACK_ALIGNMENT, previousUnpackAlignment);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTextureBinding));
        glActiveTexture(static_cast<GLenum>(previousActiveTexture));

        if (SDL_MUSTLOCK(converted))
        {
            SDL_UnlockSurface(converted);
        }
        SDL_FreeSurface(converted);

        if (texture != 0)
        {
            gTileTextures[tileIndex] = texture;
        }

        return texture;
    }

    GLuint spriteTexture(int spriteIndex)
    {
        if (spriteIndex < 0 || static_cast<Uint32>(spriteIndex) >= numsprites || !sprites || !sprites[spriteIndex])
        {
            return 0;
        }
        auto existing = gSpriteTextures.find(spriteIndex);
        if (existing != gSpriteTextures.end()) return existing->second;
        SDL_Surface* converted = SDL_ConvertSurfaceFormat(sprites[spriteIndex], SDL_PIXELFORMAT_RGBA32, 0);
        if (!converted) return 0;
        if (SDL_MUSTLOCK(converted) && SDL_LockSurface(converted) != 0)
        {
            SDL_FreeSurface(converted);
            return 0;
        }
        GLint previousActiveTexture = GL_TEXTURE0;
        GLint previousTextureBinding = 0;
        GLint previousUnpackAlignment = 4;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &previousActiveTexture);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTextureBinding);
        glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousUnpackAlignment);
        GLuint texture = 0;
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, converted->w, converted->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, converted->pixels);
        glPixelStorei(GL_UNPACK_ALIGNMENT, previousUnpackAlignment);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTextureBinding));
        glActiveTexture(static_cast<GLenum>(previousActiveTexture));
        if (SDL_MUSTLOCK(converted)) SDL_UnlockSurface(converted);
        SDL_FreeSurface(converted);
        if (texture) gSpriteTextures[spriteIndex] = texture;
        return texture;
    }

    SDL_Keymod normalizeShortcutMods(Uint16 mods)
    {
        const Uint16 bits = mods;
        SDL_Keymod normalized = KMOD_NONE;
        if (bits & static_cast<Uint16>(KMOD_CTRL)) normalized = static_cast<SDL_Keymod>(normalized | KMOD_CTRL);
        if (bits & static_cast<Uint16>(KMOD_SHIFT)) normalized = static_cast<SDL_Keymod>(normalized | KMOD_SHIFT);
        if (bits & static_cast<Uint16>(KMOD_ALT)) normalized = static_cast<SDL_Keymod>(normalized | KMOD_ALT);
        if (bits & static_cast<Uint16>(KMOD_GUI)) normalized = static_cast<SDL_Keymod>(normalized | KMOD_GUI);
        return normalized;
    }

    void loadShortcuts()
    {
        if (gShortcutsLoaded) return;
        gShortcutsLoaded = true;
        const std::string path = editorPreferencePath("editor-shortcuts.cfg");
        if (path.empty()) return;
        FILE* file = fopen(path.c_str(), "r");
        if (!file) return;
        char line[512];
        while (fgets(line, sizeof(line), file))
        {
            int key = 0, mods = 0, index = -1;
            if (sscanf(line, "%d %d %d", &index, &key, &mods) == 3 && index >= 0 && index < ShortcutCount)
            {
                // Read the previous index-based format so existing user bindings migrate automatically.
                gShortcuts[index].key = static_cast<SDL_Keycode>(key);
                gShortcuts[index].mods = static_cast<SDL_Keymod>(mods);
                continue;
            }
            char actionKey[256] = "";
            if (sscanf(line, "%255[^\t]\t%d\t%d", actionKey, &key, &mods) == 3)
            {
                for (int i = 0; i < ShortcutCount; ++i)
                {
                    // Accept the previous label-keyed format as well as stable IDs.
                    if (strcmp(gShortcuts[i].id, actionKey) == 0 || strcmp(gShortcuts[i].label, actionKey) == 0)
                    {
                        gShortcuts[i].key = static_cast<SDL_Keycode>(key);
                        gShortcuts[i].mods = static_cast<SDL_Keymod>(mods);
                        break;
                    }
                }
            }
        }
        fclose(file);
    }

    void saveShortcuts()
    {
        const std::string path = editorPreferencePath("editor-shortcuts.cfg");
        if (path.empty()) return;
        FILE* file = fopen(path.c_str(), "w");
        if (!file) return;
        fprintf(file, "# Barony editor shortcuts; stable action IDs preserve bindings when labels or ordering change.\n");
        for (int i = 0; i < ShortcutCount; ++i)
            fprintf(file, "%s\t%d\t%d\n", gShortcuts[i].id, static_cast<int>(gShortcuts[i].key), static_cast<int>(gShortcuts[i].mods));
        fclose(file);
    }

    std::string shortcutText(int index)
    {
        if (index < 0 || index >= ShortcutCount || gShortcuts[index].key == SDLK_UNKNOWN) return "Unbound";
        std::string result;
        const SDL_Keymod mods = normalizeShortcutMods(gShortcuts[index].mods);
        if (mods & KMOD_CTRL) result += "Ctrl+";
        if (mods & KMOD_SHIFT) result += "Shift+";
        if (mods & KMOD_ALT) result += "Alt+";
        if (mods & KMOD_GUI) result += "Meta+";
        const char* name = SDL_GetKeyName(gShortcuts[index].key);
        result += name ? name : "Unknown";
        return result;
    }

    bool shortcutConflicts(int index, SDL_Keycode key, SDL_Keymod mods)
    {
        if (key == SDLK_UNKNOWN) return false;
        const SDL_Keymod normalized = normalizeShortcutMods(mods);
        for (int i = 0; i < ShortcutCount; ++i)
        {
            if (i != index && gShortcuts[i].key == key && normalizeShortcutMods(gShortcuts[i].mods) == normalized) return true;
        }
        return false;
    }

    ImTextureID textureId(GLuint texture)
    {
        return reinterpret_cast<ImTextureID>(static_cast<intptr_t>(texture));
    }

    void drawTileImage(int tileIndex, ImVec2 size)
    {
        GLuint texture = tileTexture(tileIndex);
        if (texture != 0)
        {
            ImGui::Image(textureId(texture), size, ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
        }
        else
        {
            ImGui::Dummy(size);
        }
    }

    const char* toolName(int tool)
    {
        switch (tool)
        {
            case 0: return "Pencil";
            case 1: return "Point";
            case 2: return "Brush";
            case 3: return "Select";
            case 4: return "Fill";
            case 5: return "Eraser";
            case 6: return "Rectangle";
            case 7: return "Ellipse";
            case 8: return "Eyedropper";
            default: return "Unknown";
        }
    }

    const char* layerName(int layer)
    {
        switch (layer)
        {
            case 0: return "Floor";
            case 1: return "Walls";
            case 2: return "Ceiling";
            default: return "Layer";
        }
    }

    void activateTool(int tool)
    {
        // A held sprite is a modal placement operation. Keep it on the Point
        // tool until it is placed or cancelled with Escape.
        if (editorHoldingSprite)
        {
            tool = 1;
        }
        selectedTool = tool;
        selectedarea = false;
        if (tool != 1 && !editorHoldingSprite) selectedEntity[0] = nullptr;
        switch (tool)
        {
            case 0: buttonPencil(nullptr); break;
            case 1: buttonPoint(nullptr); break;
            case 2: buttonBrush(nullptr); break;
            case 3: buttonSelect(nullptr); break;
            case 4: buttonFill(nullptr); break;
            case 5: buttonEraser(nullptr); break;
            case 6: buttonRectangle(nullptr); break;
            case 7: buttonEllipse(nullptr); break;
            case 8: selectedTool = 8; selectedEntity[0] = nullptr; break;
            default: break;
        }
    }

    bool toolButton(const char* label, const char* shortcut, int tool)
    {
        const bool active = selectedTool == tool;
        if (active)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, color(166, 111, 53));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, color(188, 132, 69));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, color(133, 85, 40));
        }

        char buttonLabel[48];
        snprintf(buttonLabel, sizeof(buttonLabel), "%s\n%s", label, shortcut);
        const bool clicked = ImGui::Button(buttonLabel, ImVec2(54.0f, 43.0f));

        if (active)
        {
            ImGui::PopStyleColor(3);
        }
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("%s tool - Shortcut %s", label, shortcut);
        }
        if (clicked)
        {
            activateTool(tool);
        }
        return clicked;
    }

    void drawTopBar()
    {
        loadShortcuts();
        if (!ImGui::BeginMainMenuBar())
        {
            return;
        }

        ImGui::TextColored(color(225, 180, 112), "BARONY");
        ImGui::SameLine(0.0f, 6.0f);
        ImGui::TextDisabled("LEVEL EDITOR");
        ImGui::SameLine(0.0f, 18.0f);

        if (ImGui::BeginMenu("File"))
        {
            if (ImGui::MenuItem("New map", shortcutText(11).c_str())) buttonNew(nullptr);
            if (ImGui::MenuItem("Open map...", shortcutText(12).c_str())) buttonOpen(nullptr);
            if (ImGui::MenuItem("Open directory...", shortcutText(32).c_str())) buttonOpenDirectory(nullptr);
            if (ImGui::MenuItem("Next map", shortcutText(34).c_str())) buttonOpenNextMap(nullptr);
            if (ImGui::MenuItem("Previous map", shortcutText(35).c_str())) buttonOpenPrevMap(nullptr);
            ImGui::Separator();
            if (ImGui::MenuItem("Save", shortcutText(13).c_str())) buttonSave(nullptr);
            if (ImGui::MenuItem("Save as...", shortcutText(14).c_str())) buttonSaveAs(nullptr);
            ImGui::Separator();
            if (ImGui::MenuItem("Exit", "Alt+F4")) buttonExit(nullptr);
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Edit"))
        {
            if (ImGui::MenuItem("Undo", shortcutText(15).c_str())) buttonUndo(nullptr);
            if (ImGui::MenuItem("Redo", shortcutText(16).c_str())) buttonRedo(nullptr);
            ImGui::Separator();
            if (ImGui::MenuItem("Cut", shortcutText(20).c_str())) buttonCut(nullptr);
            if (ImGui::MenuItem("Copy", shortcutText(21).c_str())) buttonCopy(nullptr);
            if (ImGui::MenuItem("Paste", shortcutText(22).c_str())) buttonPaste(nullptr);
            if (ImGui::MenuItem("Delete", shortcutText(24).c_str())) buttonDelete(nullptr);
            if (ImGui::MenuItem("Choose tile...", shortcutText(36).c_str())) EditorUI::showTileDialog();
            if (ImGui::MenuItem("Add sprite...", shortcutText(9).c_str())) EditorUI::showSpriteDialog();
            if (ImGui::MenuItem("Edit selected sprite...", shortcutText(10).c_str(), false, selectedEntity[0] != nullptr)) editorEditSelectedSprite();
            if (ImGui::MenuItem("Cycle sprites under cursor", shortcutText(37).c_str())) buttonCycleSprites(nullptr);
            ImGui::Separator();
            ImGui::MenuItem("Random palette texturing", shortcutText(50).c_str(), &randomPaletteTexturing);
            ImGui::Separator();
            if (ImGui::MenuItem("Select all", shortcutText(23).c_str())) buttonSelectAll(nullptr);
            ImGui::Separator();
            if (ImGui::MenuItem("Keyboard shortcuts...", shortcutText(19).c_str())) EditorUI::showShortcutDialog();
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("View"))
        {
            if (ImGui::MenuItem("Toolbox", shortcutText(28).c_str(), toolbox != 0)) buttonToolbox(nullptr);
            if (ImGui::MenuItem("Status bar", shortcutText(27).c_str(), statusbar != 0)) buttonStatusBar(nullptr);
            ImGui::Separator();
            if (ImGui::MenuItem("All layers", shortcutText(26).c_str(), alllayers != 0)) buttonAllLayers(nullptr);
            if (ImGui::MenuItem("Sprites", shortcutText(29).c_str(), viewsprites != 0)) buttonViewSprites(nullptr);
            if (ImGui::MenuItem("Grid", shortcutText(25).c_str(), showgrid != 0)) buttonGrid(nullptr);
            if (ImGui::MenuItem("Hover labels", shortcutText(30).c_str(), hovertext != 0)) buttonHoverText(nullptr);
            ImGui::Separator();
            if (ImGui::MenuItem("Zoom in", shortcutText(51).c_str())) editorZoomIn();
            if (ImGui::MenuItem("Zoom out", shortcutText(52).c_str())) editorZoomOut();
            if (ImGui::MenuItem("Reset zoom", shortcutText(53).c_str())) editorZoomReset();
            ImGui::Separator();
            if (ImGui::MenuItem("3D view", shortcutText(31).c_str(), mode3d)) button3DMode(nullptr);
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Map"))
        {
            if (ImGui::MenuItem("Map attributes...", shortcutText(17).c_str())) buttonAttributes(nullptr);
            if (ImGui::MenuItem("Clear map...", shortcutText(33).c_str())) buttonClearMap(nullptr);
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Help"))
        {
            if (ImGui::MenuItem("Editor help", shortcutText(18).c_str())) EditorUI::showHelpDialog();
            if (ImGui::MenuItem("Keyboard shortcuts...", shortcutText(19).c_str())) EditorUI::showShortcutDialog();
            if (ImGui::MenuItem("About")) buttonAbout(nullptr);
            ImGui::EndMenu();
        }

        ImGui::SameLine(0.0f, 20.0f);
        if (ImGui::SmallButton("New")) buttonNew(nullptr);
        ImGui::SameLine();
        if (ImGui::SmallButton("Open")) buttonOpen(nullptr);
        ImGui::SameLine();
        if (ImGui::SmallButton("Save")) buttonSave(nullptr);
        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        if (ImGui::SmallButton("Undo")) buttonUndo(nullptr);
        ImGui::SameLine();
        if (ImGui::SmallButton("Redo")) buttonRedo(nullptr);

        const float titleWidth = ImGui::CalcTextSize(map.name[0] ? map.name : "Untitled map").x;
        ImGui::SameLine(ImGui::GetWindowWidth() - titleWidth - 28.0f);
        ImGui::TextColored(color(198, 202, 211), "%s", map.name[0] ? map.name : "Untitled map");
        ImGui::EndMainMenuBar();
    }

    void drawToolRail()
    {
        const float height = ImGui::GetIO().DisplaySize.y - MenuHeight - (statusbar ? StatusHeight : 8.0f);
        loadEditorUiSettings();
        ImGui::SetNextWindowPos(ImVec2(0.0f, MenuHeight), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(gToolRailWidth, height), ImGuiCond_Always);
        ImGui::Begin("##editor-tools", nullptr,
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);

        ImGui::TextColored(color(220, 185, 132), "TOOLS");
        ImGui::Separator();
        loadShortcuts();
        toolButton("Pencil", shortcutText(0).c_str(), 0);
        toolButton("Point", shortcutText(1).c_str(), 1);
        toolButton("Brush", shortcutText(2).c_str(), 2);
        toolButton("Select", shortcutText(3).c_str(), 3);
        toolButton("Fill", shortcutText(4).c_str(), 4);
        toolButton("Eraser", shortcutText(5).c_str(), 5);
        toolButton("Rect", shortcutText(6).c_str(), 6);
        toolButton("Ellipse", shortcutText(7).c_str(), 7);
        toolButton("Picker", shortcutText(8).c_str(), 8);
        const ImVec2 resizeMin(gToolRailWidth - 4.0f, MenuHeight);
        ImGui::SetCursorScreenPos(resizeMin);
        ImGui::InvisibleButton("##tool-rail-resize", ImVec2(8.0f, height));
        const bool resizeHovered = ImGui::IsItemHovered() || ImGui::IsItemActive();
        if (ImGui::IsItemActive())
        {
            const float nextWidth = std::max(60.0f, std::min(260.0f, ImGui::GetIO().MousePos.x));
            if (fabsf(nextWidth - gToolRailWidth) > 0.5f) gToolRailWidth = nextWidth;
        }
        if (ImGui::IsItemDeactivated()) saveEditorUiSettings();
        ImGui::GetWindowDrawList()->AddLine(ImVec2(gToolRailWidth - 1.0f, MenuHeight), ImVec2(gToolRailWidth - 1.0f, MenuHeight + height), resizeHovered ? IM_COL32(220, 165, 91, 255) : IM_COL32(100, 110, 124, 180), resizeHovered ? 2.0f : 1.0f);
        ImGui::End();
    }

    void drawLayerSelector()
    {
        ImGui::TextColored(color(220, 185, 132), "TILE LAYER");
        ImGui::SameLine();
        ImGui::TextDisabled("%d / 3", drawlayer + 1);

        const char* labels[] = { "Floor", "Walls", "Ceiling" };
        for (int i = 0; i < 3; ++i)
        {
            if (i > 0) ImGui::SameLine(0.0f, 4.0f);
            if (drawlayer == i)
            {
                ImGui::PushStyleColor(ImGuiCol_Button, color(166, 111, 53));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, color(188, 132, 69));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, color(133, 85, 40));
            }
            if (ImGui::Button(labels[i], ImVec2(84.0f, 30.0f)))
            {
                drawlayer = i;
            }
            if (drawlayer == i)
            {
                ImGui::PopStyleColor(3);
            }
        }
        if (mode3d)
        {
            ImGui::TextWrapped("These are the map's three tile roles. 3D view displays them together; camera altitude is controlled separately.");
        }
    }

    void draw3DCameraControls()
    {
        if (!mode3d) return;

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextColored(color(220, 185, 132), "3D CAMERA");
        if (ImGui::Button("Reset camera", ImVec2(112.0f, 26.0f)))
        {
            editorReset3DCamera();
        }

        // camera.z is the inverse of world altitude in the OpenGL view matrix.
        float altitude = static_cast<float>(-camera.z);
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::SliderFloat("Altitude", &altitude, -256.0f, 256.0f, "%.1f"))
        {
            camera.z = -static_cast<real_t>(altitude);
            camera_vel.z = 0.0;
        }

        float pitchDegrees = static_cast<float>(camera.vang * 180.0 / PI);
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::SliderFloat("Look angle", &pitchDegrees, -77.0f, 77.0f, "%.0f deg"))
        {
            camera.vang = static_cast<real_t>(pitchDegrees * PI / 180.0);
            camera_vel.vang = 0.0;
        }
        ImGui::TextDisabled("Move: WASD / arrows    Strafe: A / D");
        ImGui::TextDisabled("Rise / descend: E / Q, PgUp / PgDn, or mouse wheel");
        ImGui::TextDisabled("Turn: left / right    Tilt: Home / End");
    }

    void drawRecentTiles()
    {
        ImGui::TextColored(color(220, 185, 132), "TILE PALETTE");
        char paletteLabel[32];
        snprintf(paletteLabel, sizeof(paletteLabel), "Palette %d", recentUsedTilePalette + 1);
        ImGui::SetNextItemWidth(142.0f);
        if (ImGui::BeginCombo("##active-tile-palette", paletteLabel))
        {
            for (int palette = 0; palette < 9; ++palette)
            {
                char label[32];
                snprintf(label, sizeof(label), "Palette %d", palette + 1);
                if (ImGui::Selectable(label, recentUsedTilePalette == palette))
                {
                    recentUsedTilePalette = palette;
                    lastPaletteTileSelected = 0;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("<"))
        {
            recentUsedTilePalette = (recentUsedTilePalette + 8) % 9;
            lastPaletteTileSelected = 0;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton(">"))
        {
            recentUsedTilePalette = (recentUsedTilePalette + 1) % 9;
            lastPaletteTileSelected = 0;
        }
        ImGui::SameLine();
        bool locked = lockTilePalette[recentUsedTilePalette] != 0;
        if (ImGui::SmallButton(locked ? "Unlock" : "Lock"))
            lockTilePalette[recentUsedTilePalette] = !locked;

        if (ImGui::BeginChild("##recent-tile-strip", ImVec2(0.0f, 76.0f), true, ImGuiWindowFlags_HorizontalScrollbar))
        {
            for (int slot = 0; slot < 9; ++slot)
            {
                if (slot) ImGui::SameLine(0.0f, 5.0f);
                const int tile = recentUsedTiles[recentUsedTilePalette][slot];
                ImGui::PushID(slot);
                const ImVec2 itemSize(54.0f, 62.0f);
                ImGui::InvisibleButton("##palette-slot", itemSize);
                const ImVec2 min = ImGui::GetItemRectMin();
                const ImVec2 max = ImGui::GetItemRectMax();
                const bool active = lastPaletteTileSelected == slot;
                ImDrawList* draw = ImGui::GetWindowDrawList();
                draw->AddRectFilled(min, max, ImGui::GetColorU32(active ? color(77, 59, 39) : color(36, 42, 51)), 5.0f);
                draw->AddRect(min, max, ImGui::GetColorU32(active ? color(220, 165, 91) : color(63, 71, 83)), 5.0f, 0, active ? 2.0f : 1.0f);
                const GLuint texture = tileTexture(tile);
                if (texture)
                    draw->AddImage(textureId(texture), ImVec2(min.x + 8.0f, min.y + 4.0f), ImVec2(min.x + 46.0f, min.y + 42.0f), ImVec2(0, 1), ImVec2(1, 0));
                char tileLabel[16];
                snprintf(tileLabel, sizeof(tileLabel), "%03d", tile);
                const ImVec2 labelSize = ImGui::CalcTextSize(tileLabel);
                draw->AddText(ImVec2(min.x + (itemSize.x - labelSize.x) * 0.5f, min.y + 45.0f), ImGui::GetColorU32(color(190, 196, 205)), tileLabel);
                if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
                {
                    selectedTile = tile;
                    lastPaletteTileSelected = slot;
                }
                if (ImGui::IsItemClicked(ImGuiMouseButton_Right) && !locked)
                    recentUsedTiles[recentUsedTilePalette][slot] = 0;
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Palette slot %d\nTile %d\nLeft click: select\nRight click: clear slot", slot + 1, tile);
                ImGui::PopID();
            }
        }
        ImGui::EndChild();
    }

    void drawTileBrowser()
    {
        ImGui::TextColored(color(220, 185, 132), "TILE BROWSER");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##tile-filter", "Search tiles by name or ID...", gTileFilter, sizeof(gTileFilter));

        if (ImGui::BeginChild("##tile-list", ImVec2(0.0f, 174.0f), true))
        {
            const int count = std::min<int>(NUM_EDITOR_TILES, static_cast<int>(numtiles));
            for (int i = 0; i < count; ++i)
            {
                char idText[16];
                snprintf(idText, sizeof(idText), "%d", i);
                if (!containsInsensitive(tileEditorNameStrings[i], gTileFilter) && !containsInsensitive(idText, gTileFilter))
                {
                    continue;
                }
                ImGui::PushID(i);
                const bool clicked = ImGui::Selectable("##tile-row", selectedTile == i, 0, ImVec2(0.0f, 42.0f));
                const ImVec2 rowMin = ImGui::GetItemRectMin();
                const ImVec2 rowMax = ImGui::GetItemRectMax();
                const GLuint preview = tileTexture(i);
                if (preview)
                {
                    ImGui::GetWindowDrawList()->AddImage(textureId(preview), ImVec2(rowMin.x + 5.0f, rowMin.y + 4.0f), ImVec2(rowMin.x + 37.0f, rowMin.y + 36.0f), ImVec2(0, 1), ImVec2(1, 0));
                }
                ImGui::GetWindowDrawList()->AddText(ImVec2(rowMin.x + 45.0f, rowMin.y + 12.0f), ImGui::GetColorU32(color(223, 227, 233)), idText);
                ImGui::GetWindowDrawList()->AddText(ImVec2(rowMin.x + 88.0f, rowMin.y + 12.0f), ImGui::GetColorU32(color(162, 171, 183)), tileEditorNameStrings[i]);
                if (clicked)
                {
                    selectedTile = i;
                    updateRecentTileList(i);
                }
                ImGui::PopID();
            }
        }
        ImGui::EndChild();
    }

    int hoveredTileIndex()
    {
        if (!map.tiles || drawx < 0 || drawx >= map.width || drawy < 0 || drawy >= map.height)
        {
            return -1;
        }
        return map.tiles[drawlayer + drawy * MAPLAYERS + drawx * MAPLAYERS * map.height];
    }

    // The 2D canvas is the entire window minus the ImGui chrome, and the
    // renderer places tile (x, y) at ((x * TEXTURESIZE - camx) * editorZoom,
    // (y * TEXTURESIZE - camy) * editorZoom) framebuffer pixels (see
    // drawLayer). This returns the canvas bounds in framebuffer pixels and
    // the matching visible world rectangle in TEXTURESIZE units, so the
    // minimap can show the actual field of view at any zoom.
    struct MinimapCanvas
    {
        float left = 0.0f;     // framebuffer px
        float top = 0.0f;      // framebuffer px
        float width = 0.0f;    // framebuffer px
        float height = 0.0f;   // framebuffer px
        float worldX0 = 0.0f;  // TEXTURESIZE world units
        float worldY0 = 0.0f;
        float worldX1 = 0.0f;
        float worldY1 = 0.0f;
        float mapW = 0.0f;     // map extent in TEXTURESIZE world units
        float mapH = 0.0f;
    };

    static MinimapCanvas editorMinimapCanvas()
    {
        const ImGuiIO& io = ImGui::GetIO();
        const float scaleX = static_cast<float>(xres) / std::max(1.0f, io.DisplaySize.x);
        const float scaleY = static_cast<float>(yres) / std::max(1.0f, io.DisplaySize.y);
        const float zoom = std::max(0.01f, editorZoom);

        MinimapCanvas canvas;
        canvas.left = gToolRailWidth * scaleX;
        canvas.top = MenuHeight * scaleY;
        const float right = (toolbox ? gInspectorWidth : 0.0f) * scaleX;
        const float bottom = (statusbar ? StatusHeight : 0.0f) * scaleY;
        canvas.width = std::max(0.0f, static_cast<float>(xres) - canvas.left - right);
        canvas.height = std::max(0.0f, static_cast<float>(yres) - canvas.top - bottom);
        canvas.mapW = static_cast<float>(map.width) * TEXTURESIZE;
        canvas.mapH = static_cast<float>(map.height) * TEXTURESIZE;
        canvas.worldX0 = static_cast<float>(camx) + canvas.left / zoom;
        canvas.worldY0 = static_cast<float>(camy) + canvas.top / zoom;
        canvas.worldX1 = static_cast<float>(camx) + (canvas.left + canvas.width) / zoom;
        canvas.worldY1 = static_cast<float>(camy) + (canvas.top + canvas.height) / zoom;
        return canvas;
    }

    void drawMinimap()
    {
        if (!map.tiles || map.width <= 0 || map.height <= 0) return;
        ImGui::TextColored(color(220, 185, 132), "MINIMAP");
        const ImVec2 size(264.0f, 112.0f);
        ImGui::InvisibleButton("##editor-minimap", size, ImGuiButtonFlags_MouseButtonLeft);
        const ImVec2 min = ImGui::GetItemRectMin();
        const ImVec2 max = ImGui::GetItemRectMax();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(min, max, ImGui::GetColorU32(color(13, 17, 22)), 4.0f);

        const MinimapCanvas canvas = editorMinimapCanvas();
        // Uniform scale keeps the map's real aspect ratio; the box is
        // letterboxed when the map aspect differs from the box aspect.
        const float unit = std::min(size.x / canvas.mapW, size.y / canvas.mapH);
        const float offX = min.x + (size.x - canvas.mapW * unit) * 0.5f;
        const float offY = min.y + (size.y - canvas.mapH * unit) * 0.5f;
        const float tileUnit = TEXTURESIZE * unit;
        const unsigned int mapWidth = static_cast<unsigned int>(map.width);
        const unsigned int mapHeight = static_cast<unsigned int>(map.height);
        // Sample so each drawn cell covers at least one pixel.
        const unsigned int step = std::max(1u, static_cast<unsigned int>(std::ceil(1.0f / std::max(1e-6f, tileUnit) - 1e-6f)));
        for (unsigned int y = 0; y < mapHeight; y += step)
        {
            for (unsigned int x = 0; x < mapWidth; x += step)
            {
                const int tile = map.tiles[drawlayer + y * MAPLAYERS + x * MAPLAYERS * mapHeight];
                if (tile == 0) continue;
                const unsigned int hue = static_cast<unsigned int>(tile * 2654435761u);
                const ImU32 tint = IM_COL32(65 + ((hue >> 16) & 63), 75 + ((hue >> 8) & 63), 76 + (hue & 63), 255);
                const unsigned int xEnd = std::min(mapWidth, x + step);
                const unsigned int yEnd = std::min(mapHeight, y + step);
                const ImVec2 a(offX + static_cast<float>(x) * tileUnit, offY + static_cast<float>(y) * tileUnit);
                const ImVec2 b(offX + static_cast<float>(xEnd) * tileUnit, offY + static_cast<float>(yEnd) * tileUnit);
                draw->AddRectFilled(a, b, tint);
            }
        }
        // The actual visible rectangle of the 2D canvas at the current zoom.
        ImVec2 fovMin(offX + canvas.worldX0 * unit, offY + canvas.worldY0 * unit);
        ImVec2 fovMax(offX + canvas.worldX1 * unit, offY + canvas.worldY1 * unit);
        fovMin.x = std::max(min.x, std::min(max.x, fovMin.x));
        fovMin.y = std::max(min.y, std::min(max.y, fovMin.y));
        fovMax.x = std::max(min.x, std::min(max.x, fovMax.x));
        fovMax.y = std::max(min.y, std::min(max.y, fovMax.y));
        // Keep a minimum size so the indicator stays visible and clickable at
        // high zoom on large maps; the dot marks the exact canvas center.
        const float minFovW = std::min(8.0f, size.x);
        const float minFovH = std::min(8.0f, size.y);
        if (fovMax.x - fovMin.x < minFovW || fovMax.y - fovMin.y < minFovH)
        {
            const float cx = (fovMin.x + fovMax.x) * 0.5f;
            const float cy = (fovMin.y + fovMax.y) * 0.5f;
            fovMin.x = std::max(min.x, cx - minFovW * 0.5f);
            fovMin.y = std::max(min.y, cy - minFovH * 0.5f);
            fovMax.x = std::min(max.x, cx + minFovW * 0.5f);
            fovMax.y = std::min(max.y, cy + minFovH * 0.5f);
            draw->AddCircleFilled(ImVec2(cx, cy), 2.0f, IM_COL32(236, 177, 98, 255));
        }
        draw->AddRect(fovMin, fovMax, IM_COL32(236, 177, 98, 255), 1.0f, 0, 1.5f);
        draw->AddRect(min, max, IM_COL32(72, 82, 96, 255), 4.0f);
        if (ImGui::IsItemHovered() && ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            const ImVec2 mouse = ImGui::GetIO().MousePos;
            float wx = (mouse.x - offX) / unit;
            float wy = (mouse.y - offY) / unit;
            wx = std::max(0.0f, std::min(canvas.mapW, wx));
            wy = std::max(0.0f, std::min(canvas.mapH, wy));
            // Center the canvas (not the whole window) on the clicked point.
            const float zoom = std::max(0.01f, editorZoom);
            camx = static_cast<long>(wx - (canvas.left + canvas.width * 0.5f) / zoom);
            camy = static_cast<long>(wy - (canvas.top + canvas.height * 0.5f) / zoom);
            camx -= camx % TEXTURESIZE;
            camy -= camy % TEXTURESIZE;
        }
    }

    void drawFloatingMinimap()
    {
        if (toolbox || !map.tiles || map.width <= 0 || map.height <= 0) return;
        const ImVec2 displaySize = ImGui::GetIO().DisplaySize;
        // 9 top padding + 13 title + 7 spacing + 112 minimap + 9 bottom
        // padding = 150; keep 2px slack so the box is never clipped.
        const float minimapWindowHeight = 152.0f;
        ImGui::SetNextWindowPos(ImVec2(displaySize.x - 284.0f, displaySize.y - (statusbar ? minimapWindowHeight + StatusHeight : minimapWindowHeight)), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(284.0f, minimapWindowHeight), ImGuiCond_Always);
        ImGui::Begin("##editor-floating-minimap", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
        drawMinimap();
        ImGui::End();
    }

    void drawShapePreview()
    {
        if (!shapeDragging || (shapeTool != 6 && shapeTool != 7) || mode3d) return;
        const double x1 = std::min(shapeStartX, shapeEndX);
        const double x2 = std::max(shapeStartX, shapeEndX);
        const double y1 = std::min(shapeStartY, shapeEndY);
        const double y2 = std::max(shapeStartY, shapeEndY);
        const ImGuiIO& io = ImGui::GetIO();
        const float scaleX = io.DisplaySize.x / std::max(1.0f, static_cast<float>(xres));
        const float scaleY = io.DisplaySize.y / std::max(1.0f, static_cast<float>(yres));
        // Tiles are TEXTURESIZE world units wide in the 2D camera (see drawLayer).
        const float left = static_cast<float>((x1 * TEXTURESIZE - camx) * editorZoom) * scaleX;
        const float top = static_cast<float>((y1 * TEXTURESIZE - camy) * editorZoom) * scaleY;
        const float right = static_cast<float>(((x2 + 1.0) * TEXTURESIZE - camx) * editorZoom) * scaleX;
        const float bottom = static_cast<float>(((y2 + 1.0) * TEXTURESIZE - camy) * editorZoom) * scaleY;
        ImDrawList* draw = ImGui::GetForegroundDrawList();
        const ImVec2 clipMin(gToolRailWidth, MenuHeight);
        const ImVec2 clipMax(io.DisplaySize.x - (toolbox ? gInspectorWidth : 0.0f), io.DisplaySize.y - (statusbar ? StatusHeight : 0.0f));
        draw->PushClipRect(clipMin, clipMax, true);
        const ImU32 outline = IM_COL32(246, 180, 94, 240);
        if (shapeTool == 6)
        {
            draw->AddRect(ImVec2(left, top), ImVec2(right, bottom), outline, 0.0f, 0, 2.0f);
        }
        else
        {
            const float cx = (left + right) * 0.5f;
            const float cy = (top + bottom) * 0.5f;
            const int width = static_cast<int>(x2 - x1 + 1.0);
            const int height = static_cast<int>(y2 - y1 + 1.0);
            const float rx = static_cast<float>(width) * 0.5f * TEXTURESIZE * editorZoom * scaleX;
            const float ry = static_cast<float>(height) * 0.5f * TEXTURESIZE * editorZoom * scaleY;
            ImVec2 points[97];
            for (int i = 0; i <= 96; ++i)
            {
                const float a = static_cast<float>(i) * 6.28318530718f / 96.0f;
                points[i] = ImVec2(cx + std::cos(a) * rx, cy + std::sin(a) * ry);
            }
            draw->AddPolyline(points, 97, outline, ImDrawFlags_Closed, 2.0f);
        }
        draw->PopClipRect();
    }

    void drawInspector()
    {
        if (!toolbox)
        {
            return;
        }

        const ImVec2 displaySize = ImGui::GetIO().DisplaySize;
        const float height = displaySize.y - MenuHeight - (statusbar ? StatusHeight : 8.0f);
        loadEditorUiSettings();
        ImGui::SetNextWindowPos(ImVec2(displaySize.x - gInspectorWidth, MenuHeight), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(gInspectorWidth, height), ImGuiCond_Always);
        ImGui::Begin("##editor-inspector", nullptr,
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
        ImGui::BeginChild("##editor-inspector-scroll", ImVec2(0.0f, 0.0f), false, ImGuiWindowFlags_AlwaysVerticalScrollbar);

        ImGui::TextColored(color(238, 240, 244), "INSPECTOR");
        ImGui::SameLine();
        ImGui::TextDisabled("MAP");
        ImGui::Separator();
        ImGui::TextColored(color(220, 185, 132), "%s", map.name[0] ? map.name : "Untitled map");
        ImGui::TextDisabled("%d x %d tiles", map.width, map.height);
        ImGui::Spacing();
        drawMinimap();
        ImGui::Spacing();

        drawLayerSelector();
        draw3DCameraControls();
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::TextColored(color(220, 185, 132), "SELECTED TILE");
        ImGui::BeginGroup();
        ImGui::BeginChild("##selected-tile-preview", ImVec2(88.0f, 88.0f), true, ImGuiWindowFlags_NoScrollbar);
        drawTileImage(selectedTile, ImVec2(64.0f, 64.0f));
        ImGui::EndChild();
        ImGui::EndGroup();
        ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::Text("ID  %d", selectedTile);
        if (selectedTile >= 0 && selectedTile < NUM_EDITOR_TILES)
        {
            ImGui::TextWrapped("%s", tileEditorNameStrings[selectedTile]);
        }
        ImGui::TextDisabled("Active tool: %s", toolName(selectedTool));
        ImGui::EndGroup();

        const int hoveredTile = hoveredTileIndex();
        ImGui::Spacing();
        ImGui::BeginChild("##hovered-tile-preview", ImVec2(0.0f, 70.0f), true, ImGuiWindowFlags_NoScrollbar);
        if (hoveredTile >= 0 && hoveredTile < NUM_EDITOR_TILES)
        {
            drawTileImage(hoveredTile, ImVec2(46.0f, 46.0f));
            ImGui::SameLine();
            ImGui::BeginGroup();
            ImGui::TextColored(color(220, 185, 132), "HOVERED TILE");
            ImGui::Text("ID  %d", hoveredTile);
            ImGui::TextDisabled("%s", tileEditorNameStrings[hoveredTile]);
            ImGui::EndGroup();
        }
        else
        {
            ImGui::TextDisabled("Move over the map to inspect a tile");
        }
        ImGui::EndChild();

        ImGui::Spacing();
        if (ImGui::Button("Choose tile...", ImVec2(136.0f, 30.0f))) EditorUI::showTileDialog();
        ImGui::SameLine();
        if (ImGui::Button("Add sprite...", ImVec2(136.0f, 30.0f))) EditorUI::showSpriteDialog();
        ImGui::Spacing();
        ImGui::Checkbox("Randomize from active palette while painting", &randomPaletteTexturing);
        if (randomPaletteTexturing)
            ImGui::TextDisabled("Each painted tile is sampled from palette %d", recentUsedTilePalette + 1);
        if (editorHoldingSprite && editorHeldSpriteIndex >= 0)
        {
            ImGui::Separator();
            ImGui::TextColored(color(220, 185, 132), "HELD SPRITE");
            ImGui::Text("Sprite %d", editorHeldSpriteIndex);
            if (editorHeldSpriteIndex < static_cast<int>(spriteEditorNameStrings.size()))
                ImGui::TextWrapped("%s", spriteEditorNameStrings[editorHeldSpriteIndex]);
            ImGui::TextDisabled("Move over the map and click to place. Escape cancels.");
            if (ImGui::Button("Cancel sprite placement", ImVec2(-1.0f, 30.0f))) editorCancelHeldSprite();
        }
        if (!selectedEntity[0] && !editorHoldingSprite)
        {
            ImGui::TextDisabled("Point tool (%s): click a map sprite to select it", shortcutText(1).c_str());
        }
        if (selectedEntity[0])
        {
            ImGui::Separator();
            ImGui::TextColored(color(220, 185, 132), "SELECTED SPRITE");
            ImGui::Text("Sprite %d", selectedEntity[0]->sprite);
            ImGui::SetNextItemWidth(100.0f);
            int sx = static_cast<int>(selectedEntity[0]->x / 16);
            const bool changedX = ImGui::InputInt("Tile X", &sx);
            if (ImGui::IsItemActivated()) makeUndo();
            if (changedX) selectedEntity[0]->x = static_cast<real_t>(sx * 16);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(100.0f);
            int sy = static_cast<int>(selectedEntity[0]->y / 16);
            const bool changedY = ImGui::InputInt("Tile Y", &sy);
            if (ImGui::IsItemActivated()) makeUndo();
            if (changedY) selectedEntity[0]->y = static_cast<real_t>(sy * 16);
            const double radiansToDegrees = 180.0 / 3.14159265358979323846;
            double yawDegrees = static_cast<double>(selectedEntity[0]->yaw) * radiansToDegrees;
            const bool changedYaw = ImGui::InputDouble("Rotation (degrees)", &yawDegrees, 1.0, 15.0, "%.1f");
            if (ImGui::IsItemActivated()) makeUndo();
            if (changedYaw) selectedEntity[0]->yaw = static_cast<real_t>(yawDegrees / radiansToDegrees);
            double scaleX = selectedEntity[0]->scalex;
            double scaleY = selectedEntity[0]->scaley;
            ImGui::SetNextItemWidth(100.0f);
            const bool changedScaleX = ImGui::InputDouble("Scale X", &scaleX, 0.05, 0.25, "%.2f");
            if (ImGui::IsItemActivated()) makeUndo();
            if (changedScaleX) selectedEntity[0]->scalex = static_cast<real_t>(std::max(0.01, scaleX));
            ImGui::SameLine();
            ImGui::SetNextItemWidth(100.0f);
            const bool changedScaleY = ImGui::InputDouble("Scale Y", &scaleY, 0.05, 0.25, "%.2f");
            if (ImGui::IsItemActivated()) makeUndo();
            if (changedScaleY) selectedEntity[0]->scaley = static_cast<real_t>(std::max(0.01, scaleY));
            ImGui::TextDisabled("Point tool: %s   Edit properties: %s", shortcutText(1).c_str(), shortcutText(10).c_str());
            if (ImGui::Button("Edit sprite behavior & properties", ImVec2(-1.0f, 32.0f))) editorEditSelectedSprite();
        }
        ImGui::Spacing();
        ImGui::Separator();
        drawRecentTiles();

        ImGui::Spacing();
        ImGui::Separator();
        drawTileBrowser();

        ImGui::EndChild();
        ImGui::SetCursorScreenPos(ImVec2(displaySize.x - gInspectorWidth - 4.0f, MenuHeight));
        ImGui::InvisibleButton("##inspector-resize", ImVec2(8.0f, height));
        const bool resizeHovered = ImGui::IsItemHovered() || ImGui::IsItemActive();
        if (ImGui::IsItemActive())
        {
            const float nextWidth = std::max(240.0f, std::min(620.0f, displaySize.x - ImGui::GetIO().MousePos.x));
            if (fabsf(nextWidth - gInspectorWidth) > 0.5f) gInspectorWidth = nextWidth;
        }
        if (ImGui::IsItemDeactivated()) saveEditorUiSettings();
        ImGui::GetWindowDrawList()->AddLine(ImVec2(displaySize.x - gInspectorWidth, MenuHeight), ImVec2(displaySize.x - gInspectorWidth, MenuHeight + height), resizeHovered ? IM_COL32(220, 165, 91, 255) : IM_COL32(100, 110, 124, 180), resizeHovered ? 2.0f : 1.0f);
        ImGui::End();
    }

    void drawStatusBar()
    {
        if (!statusbar)
        {
            return;
        }

        const ImVec2 displaySize = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos(ImVec2(0.0f, displaySize.y - StatusHeight), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(displaySize.x, StatusHeight), ImGuiCond_Always);
        ImGui::Begin("##editor-status", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);

        if (mode3d)
        {
            ImGui::Text("Camera X %.1f   Y %.1f   Altitude %.1f", camera.x, camera.y, -camera.z);
        }
        else
        {
            ImGui::Text("X %d   Y %d   Tile layer %d / 3", drawx, drawy, drawlayer + 1);
        }
        ImGui::SameLine(0.0f, 18.0f);
        ImGui::TextDisabled("%s", toolName(selectedTool));
        ImGui::SameLine(0.0f, 18.0f);
        ImGui::TextDisabled("%s", mode3d ? "3D view" : "2D view");
        ImGui::SameLine(0.0f, 18.0f);
        ImGui::TextDisabled("%d x %d", map.width, map.height);
        if (!mode3d)
        {
            ImGui::SameLine(0.0f, 18.0f);
            ImGui::TextDisabled("Zoom %d%%", (int)(editorZoom * 100.0f + 0.5f));
        }
        ImGui::SameLine(ImGui::GetWindowWidth() - 100.0f);
        ImGui::TextDisabled("%.0f FPS", fps);
        ImGui::End();
    }

    void selectMapFile(const std::string& name)
    {
        snprintf(gOpenFilename, sizeof(gOpenFilename), "%s", name.c_str());
        auto found = std::find(mapNames.begin(), mapNames.end(), name);
        if (found != mapNames.end()) selectedFile = static_cast<int>(found - mapNames.begin());
        const std::string customGroup = manualGroupForMap(name);
        const std::string currentGroup = !customGroup.empty() ? customGroup : automaticMapGroup(name);
        snprintf(gGroupName, sizeof(gGroupName), "%s", currentGroup.c_str());
    }

    void drawOpenDialog()
    {
        if (gOpenDialogRequested)
        {
            ImGui::OpenPopup("Open map##modern");
            gOpenDialogRequested = false;
        }
        ImGui::SetNextWindowSize(ImVec2(700.0f, 620.0f), ImGuiCond_Appearing);
        if (ImGui::BeginPopupModal("Open map##modern", nullptr, ImGuiWindowFlags_NoCollapse))
        {
            ImGui::TextColored(color(220, 185, 132), "MAP LIBRARY");
            ImGui::SameLine();
            ImGui::TextDisabled("%s/maps", physfs_openDirectory.c_str());
            ImGui::Separator();
            ImGui::TextDisabled("File name");
            ImGui::SetNextItemWidth(-1.0f);
            if (gOpenFocusRequested) { ImGui::SetKeyboardFocusHere(); gOpenFocusRequested = false; }
            const bool enterToOpen = ImGui::InputTextWithHint("##map-filename", "Type a map name or select one below", gOpenFilename, sizeof(gOpenFilename), ImGuiInputTextFlags_EnterReturnsTrue);
            const ImVec2 inputMin = ImGui::GetItemRectMin();
            const ImVec2 inputMax = ImGui::GetItemRectMax();
            SDL_Rect textRect = { static_cast<int>(inputMin.x), static_cast<int>(inputMin.y), static_cast<int>(inputMax.x - inputMin.x), static_cast<int>(inputMax.y - inputMin.y) };
            SDL_SetTextInputRect(&textRect);
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::InputTextWithHint("##map-filter", "Filter maps and groups...", gOpenFilter, sizeof(gOpenFilter));

            const MapBrowserTree tree = buildMapBrowserTree();
            if (ImGui::BeginChild("##map-files-grouped", ImVec2(0.0f, 365.0f), true))
            {
                for (const auto& group : tree.groups)
                {
                    bool groupMatches = containsInsensitive(group.first.c_str(), gOpenFilter);
                    bool groupHasMatches = false;
                    for (const auto& root : group.second)
                    {
                        if (containsInsensitive(root.first.c_str(), gOpenFilter)) groupHasMatches = true;
                        for (const std::string& file : root.second)
                            if (containsInsensitive(file.c_str(), gOpenFilter)) groupHasMatches = true;
                    }
                    if (!groupMatches && !groupHasMatches) continue;
                    ImGui::PushID(group.first.c_str());
                    const std::string currentGroup = automaticMapGroup(filename);
                    if (gOpenFilter[0]) ImGui::SetNextItemOpen(groupMatches || groupHasMatches, ImGuiCond_Always);
                    else ImGui::SetNextItemOpen(group.first == currentGroup, ImGuiCond_Once);
                    if (ImGui::CollapsingHeader(group.first.c_str()))
                    {
                        for (const auto& root : group.second)
                        {
                            std::vector<std::string> mainFiles;
                            std::vector<std::string> variants;
                            for (const std::string& file : root.second)
                            {
                                const std::string stem = mapStem(file);
                                if (stem == root.first) mainFiles.push_back(file);
                                else variants.push_back(file);
                            }
                            const bool rootMatches = groupMatches || containsInsensitive(root.first.c_str(), gOpenFilter);
                            bool anyVariantMatch = false;
                            for (const auto& variant : variants) if (containsInsensitive(variant.c_str(), gOpenFilter)) anyVariantMatch = true;
                            if (!rootMatches && !anyVariantMatch) continue;
                            ImGui::PushID(root.first.c_str());
                            char rootLabel[160];
                            snprintf(rootLabel, sizeof(rootLabel), "%s", (root.first + ".lmp").c_str());
                            if (variants.empty())
                            {
                                const std::string& onlyFile = mainFiles.empty() ? root.second.front() : mainFiles.front();
                                if ((rootMatches || containsInsensitive(onlyFile.c_str(), gOpenFilter)) && ImGui::Selectable(rootLabel, gOpenFilename == onlyFile))
                                    selectMapFile(onlyFile);
                            }
                            else
                            {
                                if (gOpenFilter[0]) ImGui::SetNextItemOpen(rootMatches || anyVariantMatch, ImGuiCond_Always);
                                else ImGui::SetNextItemOpen(root.first == mapStem(filename), ImGuiCond_Once);
                                if (ImGui::TreeNodeEx("##map-level", 0, "%s", rootLabel))
                            {
                                for (const std::string& mainFile : mainFiles)
                                {
                                    if (!rootMatches && !containsInsensitive(mainFile.c_str(), gOpenFilter)) continue;
                                    if (ImGui::Selectable(mainFile.c_str(), gOpenFilename == mainFile)) selectMapFile(mainFile);
                                }
                                for (const std::string& variant : variants)
                                {
                                    if (!rootMatches && !containsInsensitive(variant.c_str(), gOpenFilter)) continue;
                                    ImGui::Indent(12.0f);
                                    if (ImGui::Selectable((std::string("↳ ") + variant).c_str(), gOpenFilename == variant)) selectMapFile(variant);
                                    ImGui::Unindent(12.0f);
                                }
                                ImGui::TreePop();
                                }
                            }
                            ImGui::PopID();
                        }
                    }
                    ImGui::PopID();
                }
                if (tree.groups.empty()) ImGui::TextDisabled("No .lmp maps were found in this maps folder.");
            }
            ImGui::EndChild();

            if (gOpenFilename[0])
            {
                ImGui::TextDisabled("Selected: %s", gOpenFilename);
                if (ImGui::SmallButton(gShowGroupEditor ? "Close group editor" : "Add selected map to group..."))
                {
                    gShowGroupEditor = !gShowGroupEditor;
                    snprintf(gGroupEditTarget, sizeof(gGroupEditTarget), "%s", gOpenFilename);
                    const std::string customGroup = manualGroupForMap(gOpenFilename);
                    const std::string currentGroup = !customGroup.empty() ? customGroup : automaticMapGroup(gOpenFilename);
                    snprintf(gGroupName, sizeof(gGroupName), "%s", currentGroup.c_str());
                }
                if (gShowGroupEditor)
                {
                    ImGui::SetNextItemWidth(230.0f);
                    ImGui::InputText("Group name", gGroupName, sizeof(gGroupName));
                    ImGui::Checkbox("Apply to all maps in this family", &gGroupApplyToFamily);
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Apply group") && gGroupName[0])
                    {
                        if (gGroupApplyToFamily)
                        {
                            const std::string family = automaticMapFamily(gGroupEditTarget);
                            // One family rule applies to existing and future files
                            // that follow the same generator naming pattern.
                            for (auto it = gManualMapGroups.begin(); it != gManualMapGroups.end(); )
                            {
                                if (it->first.compare(0, 8, "@family:") != 0 && automaticMapFamily(it->first) == family)
                                    it = gManualMapGroups.erase(it);
                                else ++it;
                            }
                            gManualMapGroups[std::string("@family:") + family] = gGroupName;
                        }
                        else gManualMapGroups[gGroupEditTarget] = gGroupName;
                        saveMapGroupOverrides();
                        gShowGroupEditor = false;
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Use automatic"))
                    {
                        if (gGroupApplyToFamily)
                        {
                            const std::string family = automaticMapFamily(gGroupEditTarget);
                            gManualMapGroups.erase(std::string("@family:") + family);
                            for (auto it = gManualMapGroups.begin(); it != gManualMapGroups.end(); )
                            {
                                if (it->first.compare(0, 8, "@family:") != 0 && automaticMapFamily(it->first) == family)
                                    it = gManualMapGroups.erase(it);
                                else ++it;
                            }
                        }
                        else gManualMapGroups.erase(gGroupEditTarget);
                        saveMapGroupOverrides();
                        gShowGroupEditor = false;
                    }
                    ImGui::TextDisabled("Automatic groups follow familyNN / familyNNa-z naming. Family assignments also include future matching maps; settings are saved in your editor preferences.");
                }
            }
            ImGui::Separator();
            const bool openClicked = ImGui::Button("Open map", ImVec2(130.0f, 34.0f));
            if ((enterToOpen || openClicked) && gOpenFilename[0])
            {
                snprintf(filename, sizeof(filename), "%s", gOpenFilename);
                ImGui::CloseCurrentPopup();
                buttonOpenConfirm(nullptr);
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(110.0f, 34.0f)))
            {
                ImGui::CloseCurrentPopup();
                buttonCloseSubwindow(nullptr);
            }
            ImGui::EndPopup();
        }
    }

    void drawNewMapDialog()
    {
        if (gNewMapDialogRequested)
        {
            ImGui::OpenPopup("New map##modern");
            gNewMapDialogRequested = false;
        }
        ImGui::SetNextWindowSize(ImVec2(620.0f, 500.0f), ImGuiCond_Appearing);
        if (ImGui::BeginPopupModal("New map##modern", nullptr, ImGuiWindowFlags_NoCollapse))
        {
            ImGui::TextColored(color(220, 185, 132), "CREATE NEW MAP");
            ImGui::TextDisabled("Configure the map and its generator filename");
            ImGui::Separator();
            ImGui::SetNextItemWidth(-1.0f); ImGui::InputText("Map name", nametext, sizeof(nametext));
            ImGui::SetNextItemWidth(-1.0f); ImGui::InputText("Author", authortext, sizeof(authortext));
            ImGui::Spacing();
            ImGui::SetNextItemWidth(150.0f); ImGui::InputText("Width", widthtext, sizeof(widthtext), ImGuiInputTextFlags_CharsDecimal);
            ImGui::SameLine(); ImGui::SetNextItemWidth(150.0f); ImGui::InputText("Height", heighttext, sizeof(heighttext), ImGuiInputTextFlags_CharsDecimal);
            ImGui::SetNextItemWidth(150.0f); ImGui::InputText("Skybox", skyboxtext, sizeof(skyboxtext), ImGuiInputTextFlags_CharsDecimal);
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Checkbox("Generate connected-map filename", &gUseGeneratorFilename);
            ImGui::TextDisabled("The game uses the base map as a level set, numbered sublevels, then lettered random subrooms.");
            ImGui::SetNextItemWidth(240.0f);
            ImGui::InputTextWithHint("Map family / set", "e.g. mine, caves, swamp", gGeneratorFamily, sizeof(gGeneratorFamily));
            const char* roles[] = { "Level-set base  (family.lmp)", "Sublevel  (family00.lmp)", "Random subroom  (family00a.lmp)" };
            ImGui::SetNextItemWidth(280.0f);
            ImGui::Combo("Generator role", &gGeneratorRole, roles, 3);
            if (gGeneratorRole == 1)
            {
                ImGui::Checkbox("Automatically choose the next sequential sublevel", &gGeneratorAutoIndex);
                if (!gGeneratorAutoIndex)
                {
                    ImGui::SetNextItemWidth(130.0f);
                    ImGui::InputInt("Sublevel number", &gGeneratorIndex);
                    gGeneratorIndex = std::max(0, std::min(99, gGeneratorIndex));
                }
                else
                {
                    ImGui::TextDisabled("Uses the first missing number in the 00–99 sequence.");
                }
            }
            else if (gGeneratorRole == 2)
            {
                ImGui::SetNextItemWidth(130.0f);
                ImGui::InputInt("Sublevel number", &gGeneratorIndex);
                gGeneratorIndex = std::max(0, std::min(99, gGeneratorIndex));
                ImGui::Checkbox("Automatically choose the next lettered variant", &gGeneratorAutoVariant);
                if (!gGeneratorAutoVariant)
                {
                    const char* variants[] = { "a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m", "n", "o", "p", "q", "r", "s", "t", "u", "v", "w", "x", "y", "z" };
                    ImGui::SetNextItemWidth(90.0f);
                    int variant = std::max(0, std::min(25, gGeneratorVariant - 1));
                    if (ImGui::Combo("Variant", &variant, variants, 26)) gGeneratorVariant = variant + 1;
                }
            }
            const std::string generatedFilename = makeGeneratorFilename();
            const bool generatedNameAlreadyExists = gUseGeneratorFilename && !generatedFilename.empty()
                && mapNameExists(mapStem(generatedFilename));
            const std::string normalizedFamily = [&]() { std::string v(gGeneratorFamily); for (char& c : v) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return v; }();
            const bool manualSequenceGap = gUseGeneratorFilename
                && ((gGeneratorRole == 1 && !gGeneratorAutoIndex && generatorSequenceGapForManualChoice(normalizedFamily, gGeneratorIndex, gGeneratorIndex, false))
                    || (gGeneratorRole == 2 && !gGeneratorAutoVariant && generatorSequenceGapForManualChoice(normalizedFamily, gGeneratorIndex, gGeneratorVariant - 1, true)));
            ImGui::TextColored(color(220, 185, 132), "Save filename: %s", gUseGeneratorFilename && !generatedFilename.empty() ? generatedFilename.c_str() : "(enter manually with Save As)");
            if (gUseGeneratorFilename && generatedFilename.empty()) ImGui::TextColored(color(235, 125, 105), "Use only letters, numbers, underscores or hyphens for the map family.");
            if (generatedNameAlreadyExists) ImGui::TextColored(color(235, 125, 105), "That map filename already exists. Choose another family, number or variant.");
            if (manualSequenceGap) ImGui::TextColored(color(235, 125, 105), "The generator stops at the first missing number/letter. Fill earlier slots first or use automatic numbering.");
            if (gUseGeneratorFilename && gGeneratorRole > 0)
            {
                std::string family(gGeneratorFamily);
                for (char& c : family) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                if (!mapNameExists(family))
                    ImGui::TextColored(color(235, 175, 110), "Generator note: create/save %s.lmp as the level-set base first.", family.c_str());
            }
            ImGui::Separator();
            if (ImGui::Button("Create map", ImVec2(140.0f, 36.0f)))
            {
                if (!gUseGeneratorFilename || (!generatedFilename.empty() && !generatedNameAlreadyExists && !manualSequenceGap))
                {
                    newwindow = 1;
                    ImGui::CloseCurrentPopup();
                    buttonNewConfirm(nullptr);
                    if (gUseGeneratorFilename) snprintf(filename, sizeof(filename), "%s", generatedFilename.c_str());
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(110.0f, 36.0f))) { ImGui::CloseCurrentPopup(); buttonCloseSubwindow(nullptr); }
            ImGui::EndPopup();
        }
    }

    void drawSaveDialog()
    {
        if (gSaveDialogRequested)
        {
            ImGui::OpenPopup("Save map##modern");
            gSaveDialogRequested = false;
        }
        ImGui::SetNextWindowSize(ImVec2(520.0f, 240.0f), ImGuiCond_Appearing);
        if (ImGui::BeginPopupModal("Save map##modern", nullptr, ImGuiWindowFlags_NoCollapse))
        {
            ImGui::TextColored(color(220, 185, 132), "SAVE MAP");
            ImGui::TextDisabled("Maps folder: %s/maps", physfs_saveDirectory.c_str());
            ImGui::Separator();
            ImGui::SetNextItemWidth(-1.0f);
            if (gSaveFocusRequested) { ImGui::SetKeyboardFocusHere(); gSaveFocusRequested = false; }
            const bool enterToSave = ImGui::InputTextWithHint("Filename", "level-name.lmp", gSaveName, sizeof(gSaveName), ImGuiInputTextFlags_EnterReturnsTrue);
            const bool saveClicked = ImGui::Button("Save map", ImVec2(130.0f, 36.0f));
            if ((enterToSave || saveClicked) && gSaveName[0])
            {
                std::string name(gSaveName);
                if (name.size() < 4 || name.substr(name.size() - 4) != ".lmp") name += ".lmp";
                snprintf(filename, sizeof(filename), "%s", name.c_str());
                ImGui::CloseCurrentPopup();
                buttonSave(nullptr);
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(110.0f, 36.0f)))
            {
                ImGui::CloseCurrentPopup();
                buttonCloseSubwindow(nullptr);
            }
            ImGui::EndPopup();
        }
    }

    void drawSpriteDialog()
    {
        if (gSpriteDialogRequested)
        {
            ImGui::OpenPopup("Add sprite##modern");
            gSpriteDialogRequested = false;
        }
        ImGui::SetNextWindowSize(ImVec2(620.0f, 560.0f), ImGuiCond_Appearing);
        if (ImGui::BeginPopupModal("Add sprite##modern", nullptr, ImGuiWindowFlags_NoCollapse))
        {
            ImGui::TextColored(color(220, 185, 132), "SPRITE LIBRARY");
            ImGui::TextDisabled("Choose a sprite; it will stay attached to the cursor until you click the map");
            ImGui::Separator();
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::InputTextWithHint("##sprite-filter", "Search sprite names or IDs...", gSpriteFilter, sizeof(gSpriteFilter));
            ImGui::Spacing();
            if (gSelectedSpriteIndex >= 0 && static_cast<Uint32>(gSelectedSpriteIndex) < numsprites && sprites[gSelectedSpriteIndex])
            {
                const GLuint preview = spriteTexture(gSelectedSpriteIndex);
                if (preview)
                {
                    const float scale = std::min(1.0f, 100.0f / std::max(sprites[gSelectedSpriteIndex]->w, sprites[gSelectedSpriteIndex]->h));
                    ImGui::Image(textureId(preview), ImVec2(sprites[gSelectedSpriteIndex]->w * scale, sprites[gSelectedSpriteIndex]->h * scale), ImVec2(0, 1), ImVec2(1, 0));
                    ImGui::SameLine();
                }
                ImGui::BeginGroup();
                ImGui::Text("Sprite %d", gSelectedSpriteIndex);
                if (gSelectedSpriteIndex < static_cast<int>(spriteEditorNameStrings.size())) ImGui::TextWrapped("%s", spriteEditorNameStrings[gSelectedSpriteIndex]);
                ImGui::EndGroup();
            }
            ImGui::Separator();
            if (ImGui::BeginChild("##sprite-results", ImVec2(0.0f, 360.0f), true))
            {
                for (Uint32 i = 0; i < numsprites; ++i)
                {
                    if (!sprites || !sprites[i]) continue;
                    const char* name = i < spriteEditorNameStrings.size() ? spriteEditorNameStrings[i] : "Unnamed sprite";
                    char idText[20];
                    snprintf(idText, sizeof(idText), "%u", i);
                    if (!containsInsensitive(name, gSpriteFilter) && !containsInsensitive(idText, gSpriteFilter)) continue;
                    ImGui::PushID(static_cast<int>(i));
                    const bool selected = gSelectedSpriteIndex == static_cast<int>(i);
                    const bool clicked = ImGui::Selectable("##sprite-row", selected, ImGuiSelectableFlags_AllowDoubleClick, ImVec2(0.0f, 56.0f));
                    const ImVec2 rowMin = ImGui::GetItemRectMin();
                    const ImVec2 rowMax = ImGui::GetItemRectMax();
                    const GLuint preview = spriteTexture(static_cast<int>(i));
                    if (preview)
                    {
                        const float scale = std::min(40.0f / std::max(1, sprites[i]->w), 40.0f / std::max(1, sprites[i]->h));
                        const float w = sprites[i]->w * scale;
                        const float h = sprites[i]->h * scale;
                        const ImVec2 center(rowMin.x + 29.0f, (rowMin.y + rowMax.y) * 0.5f);
                        ImGui::GetWindowDrawList()->AddImage(textureId(preview), ImVec2(center.x - w * 0.5f, center.y - h * 0.5f), ImVec2(center.x + w * 0.5f, center.y + h * 0.5f), ImVec2(0, 1), ImVec2(1, 0));
                    }
                    ImGui::GetWindowDrawList()->AddText(ImVec2(rowMin.x + 58.0f, rowMin.y + 10.0f), ImGui::GetColorU32(color(223, 227, 233)), name);
                    char subLabel[48];
                    snprintf(subLabel, sizeof(subLabel), "SPRITE %04u", i);
                    ImGui::GetWindowDrawList()->AddText(ImVec2(rowMin.x + 58.0f, rowMin.y + 31.0f), ImGui::GetColorU32(color(139, 150, 164)), subLabel);
                    if (clicked)
                    {
                        gSelectedSpriteIndex = static_cast<int>(i);
                        if (ImGui::IsMouseDoubleClicked(0))
                        {
                            ImGui::CloseCurrentPopup();
                            editorBeginSpritePlacement(static_cast<int>(i));
                        }
                    }
                    ImGui::PopID();
                }
            }
            ImGui::EndChild();
            const bool hasSelectedSprite = gSelectedSpriteIndex >= 0
                && static_cast<Uint32>(gSelectedSpriteIndex) < numsprites
                && sprites && sprites[gSelectedSpriteIndex];
            if (!hasSelectedSprite) ImGui::BeginDisabled();
            if (ImGui::Button("Hold selected sprite", ImVec2(180.0f, 36.0f)) && hasSelectedSprite)
            {
                ImGui::CloseCurrentPopup();
                editorBeginSpritePlacement(gSelectedSpriteIndex);
            }
            if (!hasSelectedSprite) ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(110.0f, 36.0f))) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }

    void drawTileDialog()
    {
        if (gTileDialogRequested)
        {
            ImGui::OpenPopup("Choose tile##modern");
            gTileDialogRequested = false;
        }
        ImGui::SetNextWindowSize(ImVec2(620.0f, 560.0f), ImGuiCond_Appearing);
        if (ImGui::BeginPopupModal("Choose tile##modern", nullptr, ImGuiWindowFlags_NoCollapse))
        {
            ImGui::TextColored(color(220, 185, 132), "TILE LIBRARY");
            ImGui::TextDisabled("Search and preview tiles before making a selection");
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::InputTextWithHint("##tile-dialog-filter", "Search tile name or ID...", gTileFilter, sizeof(gTileFilter));
            ImGui::Separator();
            if (ImGui::BeginChild("##tile-dialog-list", ImVec2(0.0f, 420.0f), true))
            {
                const int count = std::min<int>(NUM_EDITOR_TILES, static_cast<int>(numtiles));
                bool foundTile = false;
                for (int i = 0; i < count; ++i)
                {
                    char id[16];
                    snprintf(id, sizeof(id), "%d", i);
                    if (!containsInsensitive(tileEditorNameStrings[i], gTileFilter) && !containsInsensitive(id, gTileFilter)) continue;
                    foundTile = true;
                    ImGui::PushID(i);
                    const bool clicked = ImGui::Selectable("##tile-row", selectedTile == i, ImGuiSelectableFlags_AllowDoubleClick, ImVec2(0.0f, 48.0f));
                    const ImVec2 rowMin = ImGui::GetItemRectMin();
                    const GLuint preview = tileTexture(i);
                    if (preview)
                        ImGui::GetWindowDrawList()->AddImage(textureId(preview), ImVec2(rowMin.x + 5.0f, rowMin.y + 5.0f), ImVec2(rowMin.x + 43.0f, rowMin.y + 43.0f), ImVec2(0, 1), ImVec2(1, 0));
                    char sublabel[32];
                    snprintf(sublabel, sizeof(sublabel), "TILE %04d", i);
                    ImGui::GetWindowDrawList()->AddText(ImVec2(rowMin.x + 53.0f, rowMin.y + 5.0f), ImGui::GetColorU32(color(139, 150, 164)), sublabel);
                    ImGui::GetWindowDrawList()->AddText(ImVec2(rowMin.x + 53.0f, rowMin.y + 24.0f), ImGui::GetColorU32(color(223, 227, 233)), tileEditorNameStrings[i]);
                    if (clicked)
                    {
                        selectedTile = i;
                        updateRecentTileList(i);
                        if (ImGui::IsMouseDoubleClicked(0)) ImGui::CloseCurrentPopup();
                    }
                    ImGui::PopID();
                }
                if (!foundTile) ImGui::TextDisabled("No tiles match this search.");
            }
            ImGui::EndChild();
            if (ImGui::Button("Use selected tile", ImVec2(150.0f, 36.0f))) ImGui::CloseCurrentPopup();
            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(110.0f, 36.0f))) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }

    void drawShortcutDialog()
    {
        if (gShortcutDialogRequested)
        {
            ImGui::OpenPopup("Keyboard shortcuts##modern");
            gShortcutDialogRequested = false;
        }
        ImGui::SetNextWindowSize(ImVec2(760.0f, 700.0f), ImGuiCond_Appearing);
        if (ImGui::BeginPopupModal("Keyboard shortcuts##modern", nullptr, ImGuiWindowFlags_NoCollapse))
        {
            ImGui::TextColored(color(220, 185, 132), "CUSTOM SHORTCUTS");
            ImGui::TextDisabled("Select Bind, then press the key combination you want");
            if (gShortcutConflict) ImGui::TextColored(color(235, 125, 105), "That key combination is already assigned. Choose another one.");
            ImGui::Separator();
            if (ImGui::BeginChild("##shortcut-list", ImVec2(0.0f, 405.0f), true))
            {
                for (int i = 0; i < ShortcutCount; ++i)
                {
                    ImGui::PushID(i);
                    ImGui::Text("%s", gShortcuts[i].label);
                    ImGui::SameLine(300.0f);
                    ImGui::TextDisabled("%s", gCaptureShortcut == i ? "Press a key..." : shortcutText(i).c_str());
                    ImGui::SameLine();
                    if (ImGui::SmallButton(gCaptureShortcut == i ? "Waiting" : "Bind")) { gCaptureShortcut = i; gShortcutConflict = false; }
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Clear")) { gShortcuts[i].key = SDLK_UNKNOWN; gShortcuts[i].mods = KMOD_NONE; saveShortcuts(); }
                    ImGui::PopID();
                }
            }
            ImGui::EndChild();
            ImGui::Separator();
            ImGui::TextColored(color(220, 185, 132), "MOUSE BUTTON TOOLS");
            const char* leftMouseToolNames[] = { "Use selected tool", "Pencil", "Brush", "Fill", "Eraser", "Eyedropper" };
            const char* rightMouseToolNames[] = { "Legacy right-click behavior", "Pencil", "Brush", "Fill", "Eraser", "Eyedropper" };
            const int mouseToolValues[] = { -1, 0, 2, 4, 5, 8 };
            int leftChoice = 0, rightChoice = 0;
            for (int i = 0; i < 6; ++i) { if (mouseToolValues[i] == editorLeftMouseTool) leftChoice = i; if (mouseToolValues[i] == editorRightMouseTool) rightChoice = i; }
            ImGui::SetNextItemWidth(250.0f);
            if (ImGui::Combo("Left button", &leftChoice, leftMouseToolNames, 6)) { editorLeftMouseTool = mouseToolValues[leftChoice]; saveEditorUiSettings(); }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(250.0f);
            if (ImGui::Combo("Right button", &rightChoice, rightMouseToolNames, 6)) { editorRightMouseTool = mouseToolValues[rightChoice]; saveEditorUiSettings(); }
            ImGui::TextDisabled("Example: Left = Pencil, Right = Eraser. With the default right setting, right-click picks a tile or duplicates a selected sprite. These bindings and panel widths persist in your editor preferences.");
            if (ImGui::Button("Restore defaults", ImVec2(150.0f, 34.0f)))
            {
                const SDL_Keycode defaults[ShortcutCount] = { SDLK_1, SDLK_2, SDLK_3, SDLK_4, SDLK_5, SDLK_6, SDLK_7, SDLK_8, SDLK_i, SDLK_b, SDLK_F2, SDLK_n, SDLK_o, SDLK_s, SDLK_s, SDLK_z, SDLK_y, SDLK_m, SDLK_F1, SDLK_k, SDLK_x, SDLK_c, SDLK_v, SDLK_a, SDLK_DELETE, SDLK_g, SDLK_l, SDLK_i, SDLK_t, SDLK_e, SDLK_h, SDLK_f, SDLK_d, SDLK_n, SDLK_PAGEDOWN, SDLK_PAGEUP, SDLK_t, SDLK_c, SDLK_KP_7, SDLK_KP_8, SDLK_KP_9, SDLK_KP_4, SDLK_KP_5, SDLK_KP_6, SDLK_KP_1, SDLK_KP_2, SDLK_KP_3, SDLK_KP_PLUS, SDLK_KP_MINUS, SDLK_KP_MULTIPLY, SDLK_r, SDLK_EQUALS, SDLK_MINUS, SDLK_0 };
                const SDL_Keymod mods[ShortcutCount] = { KMOD_NONE, KMOD_NONE, KMOD_NONE, KMOD_NONE, KMOD_NONE, KMOD_NONE, KMOD_NONE, KMOD_NONE, KMOD_NONE, KMOD_NONE, KMOD_NONE, KMOD_CTRL, KMOD_CTRL, KMOD_CTRL, static_cast<SDL_Keymod>(KMOD_CTRL | KMOD_SHIFT), KMOD_CTRL, KMOD_CTRL, KMOD_CTRL, KMOD_NONE, KMOD_CTRL, KMOD_CTRL, KMOD_CTRL, KMOD_CTRL, KMOD_CTRL, KMOD_NONE, KMOD_CTRL, KMOD_CTRL, KMOD_CTRL, KMOD_CTRL, KMOD_CTRL, KMOD_CTRL, KMOD_NONE, KMOD_CTRL, static_cast<SDL_Keymod>(KMOD_CTRL | KMOD_SHIFT), KMOD_CTRL, KMOD_CTRL, KMOD_NONE, KMOD_NONE, KMOD_NONE, KMOD_NONE, KMOD_NONE, KMOD_NONE, KMOD_NONE, KMOD_NONE, KMOD_NONE, KMOD_NONE, KMOD_NONE, KMOD_NONE, KMOD_NONE, KMOD_NONE, KMOD_NONE, KMOD_CTRL, KMOD_CTRL, KMOD_CTRL };
                for (int i = 0; i < ShortcutCount; ++i) { gShortcuts[i].key = defaults[i]; gShortcuts[i].mods = mods[i]; }
                saveShortcuts();
            }
            ImGui::SameLine();
            if (ImGui::Button("Close", ImVec2(110.0f, 34.0f))) { gCaptureShortcut = -1; gShortcutConflict = false; ImGui::CloseCurrentPopup(); }
            ImGui::EndPopup();
        }
    }

    void drawAttributesDialog()
    {
        if (gAttributesDialogRequested)
        {
            ImGui::OpenPopup("Map attributes##modern");
            gAttributesDialogRequested = false;
        }
        ImGui::SetNextWindowSize(ImVec2(650.0f, 590.0f), ImGuiCond_Appearing);
        if (ImGui::BeginPopupModal("Map attributes##modern", nullptr, ImGuiWindowFlags_NoCollapse))
        {
            ImGui::TextColored(color(220, 185, 132), "MAP CONFIGURATION");
            ImGui::TextDisabled("Metadata, dimensions and generation settings");
            ImGui::Separator();
            if (ImGui::BeginTabBar("##map-attribute-tabs"))
            {
                if (ImGui::BeginTabItem("General"))
                {
                    ImGui::Spacing();
                    ImGui::Text("Identity");
                    ImGui::SetNextItemWidth(-1.0f);
                    ImGui::InputText("Map name", nametext, sizeof(nametext));
                    ImGui::SetNextItemWidth(-1.0f);
                    ImGui::InputText("Author", authortext, sizeof(authortext));
                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::Text("Dimensions");
                    ImGui::SetNextItemWidth(150.0f);
                    ImGui::InputText("Width", widthtext, sizeof(widthtext), ImGuiInputTextFlags_CharsDecimal);
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(150.0f);
                    ImGui::InputText("Height", heighttext, sizeof(heighttext), ImGuiInputTextFlags_CharsDecimal);
                    ImGui::SetNextItemWidth(150.0f);
                    ImGui::InputText("Skybox tile", skyboxtext, sizeof(skyboxtext), ImGuiInputTextFlags_CharsDecimal);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Generation & flags"))
                {
                    ImGui::Spacing();
                    ImGui::TextDisabled("Values are preserved in the map's existing flag fields.");
                    if (ImGui::BeginChild("##map-flags", ImVec2(0.0f, 420.0f), true))
                    {
                        static const char* flagNames[MAPFLAGTEXTS] = {
                            "Ceiling tile", "Disable traps", "Disable monsters", "Disable loot",
                            "Total generation minimum", "Total generation maximum",
                            "Monster generation minimum", "Monster generation maximum",
                            "Loot generation minimum", "Loot generation maximum",
                            "Decoration generation minimum", "Decoration generation maximum",
                            "Disable digging", "Disable teleportation", "Disable levitation",
                            "Generate adjacent rooms", "Disable opening", "Disable messages",
                            "Disable hunger", "Perimeter gap"
                        };
                        for (int i = 0; i < MAPFLAGTEXTS; ++i)
                        {
                            const char* label = flagNames[i];
                            if (mapflagtext[i][0] == '[')
                            {
                                bool enabled = mapflagtext[i][1] == 'x';
                                if (ImGui::Checkbox(label, &enabled))
                                    snprintf(mapflagtext[i], sizeof(mapflagtext[i]), enabled ? "[x]" : "[ ]");
                            }
                            else
                            {
                                ImGui::SetNextItemWidth(110.0f);
                                ImGui::InputText(label, mapflagtext[i], sizeof(mapflagtext[i]), ImGuiInputTextFlags_CharsDecimal);
                            }
                        }
                    }
                    ImGui::EndChild();
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
            ImGui::Separator();
            if (ImGui::Button("Apply changes", ImVec2(150.0f, 36.0f)))
            {
                ImGui::CloseCurrentPopup();
                buttonAttributesConfirm(nullptr);
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(110.0f, 36.0f)))
            {
                ImGui::CloseCurrentPopup();
                buttonCloseSubwindow(nullptr);
            }
            ImGui::EndPopup();
        }
    }

    void drawHelpDialog()
    {
        if (gHelpDialogRequested)
        {
            ImGui::OpenPopup("Editor help##modern");
            gHelpDialogRequested = false;
        }
        ImGui::SetNextWindowSize(ImVec2(620.0f, 510.0f), ImGuiCond_Appearing);
        if (ImGui::BeginPopupModal("Editor help##modern", nullptr, ImGuiWindowFlags_NoCollapse))
        {
            ImGui::TextColored(color(220, 185, 132), "EDITOR QUICK REFERENCE");
            ImGui::TextDisabled("Tools, navigation and common actions");
            ImGui::Separator();
            if (ImGui::BeginTabBar("##help-tabs"))
            {
                if (ImGui::BeginTabItem("Tools"))
                {
                    const char* names[] = { "Pencil", "Point / inspect", "Brush", "Select", "Fill", "Eraser", "Rectangle", "Ellipse", "Eyedropper" };
                    for (int i = 0; i < 9; ++i)
                    {
                        ImGui::BulletText("%s  —  %s", names[i], shortcutText(i).c_str());
                    }
                    ImGui::Separator();
                    ImGui::TextWrapped("Use the left tool rail or the assigned number keys to switch tools. Eyedropper samples the tile under the cursor; Alt + left-click temporarily samples while using another paint tool. The inspector shows selected and hovered tiles.");
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Editing"))
                {
                    ImGui::BulletText("%s / %s    Undo / redo", shortcutText(15).c_str(), shortcutText(16).c_str());
                    ImGui::BulletText("%s / %s / %s    Cut / copy / paste", shortcutText(20).c_str(), shortcutText(21).c_str(), shortcutText(22).c_str());
                    ImGui::BulletText("%s    Delete selection", shortcutText(24).c_str());
                    ImGui::BulletText("%s    Select all", shortcutText(23).c_str());
                    ImGui::BulletText("Esc    Cancel a held sprite or close the active dialog");
                    ImGui::BulletText("Sprite picker    Choose Hold selected sprite, then click the map to place it");
                    ImGui::BulletText("Point tool    Click a sprite to select it; use the Edit selected sprite shortcut for its data");
                    ImGui::BulletText("Random texturing    Samples a tile from the active palette for each painted tile");
                    ImGui::BulletText("Mouse buttons    Bind left/right to Pencil, Brush, Fill, Eraser or Eyedropper in Keyboard shortcuts");
                    ImGui::BulletText("Ellipse    Drag from one corner to the opposite corner to fill an oval");
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Files & view"))
                {
                    ImGui::BulletText("%s    New map", shortcutText(11).c_str());
                    ImGui::BulletText("%s    Open map", shortcutText(12).c_str());
                    ImGui::BulletText("%s    Save map", shortcutText(13).c_str());
                    ImGui::BulletText("%s    Map attributes", shortcutText(17).c_str());
                    ImGui::BulletText("%s    Toggle grid", shortcutText(25).c_str());
                    ImGui::BulletText("%s    Toggle all layers", shortcutText(26).c_str());
                    ImGui::BulletText("%s    Toggle 3D view", shortcutText(31).c_str());
                    ImGui::BulletText("%s    Change map directories", shortcutText(32).c_str());
                    ImGui::BulletText("New map    Select a level-set base, numbered sublevel or lettered subroom; automatic numbering uses the first valid gap");
                    ImGui::BulletText("Open map    Existing familyNN / familyNNa-z maps are grouped automatically; groups and levels can collapse");
                    ImGui::BulletText("Add selected map to group    Apply a custom group to one map or its entire family");
                    ImGui::BulletText("Sidebars    Drag their inner vertical edges to resize; widths are saved");
                    ImGui::BulletText("%s    Clear map", shortcutText(33).c_str());
                    ImGui::BulletText("%s    Choose tile", shortcutText(36).c_str());
                    ImGui::BulletText("%s    Cycle sprites under cursor", shortcutText(37).c_str());
                    ImGui::BulletText("%s    Next tile palette", shortcutText(47).c_str());
                    ImGui::BulletText("%s    Previous tile palette", shortcutText(48).c_str());
                    ImGui::BulletText("%s    Lock tile palette", shortcutText(49).c_str());
                    ImGui::BulletText("%s    Toggle random palette texturing", shortcutText(50).c_str());
                    ImGui::BulletText("Palette slots 1–9: %s, %s, %s, %s, %s, %s, %s, %s, %s", shortcutText(38).c_str(), shortcutText(39).c_str(), shortcutText(40).c_str(), shortcutText(41).c_str(), shortcutText(42).c_str(), shortcutText(43).c_str(), shortcutText(44).c_str(), shortcutText(45).c_str(), shortcutText(46).c_str());
                    ImGui::BulletText("%s / %s    Next / previous map", shortcutText(34).c_str(), shortcutText(35).c_str());
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
            ImGui::Separator();
            ImGui::TextDisabled("Bindings are stored in the SDL user preference folder and survive editor restarts and updates. Escape cancels a key capture; conflicting bindings are rejected.");
            if (ImGui::Button("Close", ImVec2(110.0f, 34.0f))) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }

    void applyStyle()
    {
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowRounding = 8.0f;
        style.ChildRounding = 6.0f;
        style.FrameRounding = 5.0f;
        style.PopupRounding = 6.0f;
        style.ScrollbarRounding = 8.0f;
        style.GrabRounding = 5.0f;
        style.FramePadding = ImVec2(9.0f, 6.0f);
        style.ItemSpacing = ImVec2(8.0f, 7.0f);
        style.ItemInnerSpacing = ImVec2(6.0f, 5.0f);
        style.WindowPadding = ImVec2(10.0f, 9.0f);
        style.WindowBorderSize = 1.0f;
        style.FrameBorderSize = 0.0f;
        style.ScrollbarSize = 12.0f;

        ImVec4* c = style.Colors;
        c[ImGuiCol_Text] = color(224, 228, 234);
        c[ImGuiCol_TextDisabled] = color(127, 137, 150);
        c[ImGuiCol_WindowBg] = color(24, 28, 35, 0.98f);
        c[ImGuiCol_ChildBg] = color(18, 22, 28, 1.0f);
        c[ImGuiCol_PopupBg] = color(29, 34, 42, 0.98f);
        c[ImGuiCol_Border] = color(59, 68, 80, 0.85f);
        c[ImGuiCol_FrameBg] = color(37, 43, 52);
        c[ImGuiCol_FrameBgHovered] = color(52, 61, 73);
        c[ImGuiCol_FrameBgActive] = color(66, 76, 89);
        c[ImGuiCol_TitleBg] = color(20, 24, 30);
        c[ImGuiCol_TitleBgActive] = color(26, 31, 39);
        c[ImGuiCol_MenuBarBg] = color(20, 24, 30);
        c[ImGuiCol_ScrollbarBg] = color(19, 23, 29);
        c[ImGuiCol_ScrollbarGrab] = color(67, 76, 88);
        c[ImGuiCol_ScrollbarGrabHovered] = color(88, 99, 114);
        c[ImGuiCol_ScrollbarGrabActive] = color(112, 124, 141);
        c[ImGuiCol_CheckMark] = color(223, 171, 98);
        c[ImGuiCol_SliderGrab] = color(192, 137, 72);
        c[ImGuiCol_SliderGrabActive] = color(224, 171, 98);
        c[ImGuiCol_Button] = color(45, 52, 63);
        c[ImGuiCol_ButtonHovered] = color(65, 75, 89);
        c[ImGuiCol_ButtonActive] = color(88, 99, 115);
        c[ImGuiCol_Header] = color(63, 74, 87);
        c[ImGuiCol_HeaderHovered] = color(78, 91, 107);
        c[ImGuiCol_HeaderActive] = color(95, 108, 125);
        c[ImGuiCol_Separator] = color(57, 66, 78);
        c[ImGuiCol_SeparatorHovered] = color(151, 116, 75);
        c[ImGuiCol_SeparatorActive] = color(190, 139, 78);
        c[ImGuiCol_ResizeGrip] = color(151, 116, 75, 0.35f);
        c[ImGuiCol_ResizeGripHovered] = color(190, 139, 78, 0.75f);
        c[ImGuiCol_ResizeGripActive] = color(220, 165, 91);
        c[ImGuiCol_Tab] = color(36, 42, 51);
        c[ImGuiCol_TabHovered] = color(77, 88, 103);
        c[ImGuiCol_TabActive] = color(56, 65, 78);
        c[ImGuiCol_NavHighlight] = color(220, 165, 91);
    }
}

namespace EditorUI
{
    bool init()
    {
        if (gInitialized)
        {
            return true;
        }

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        applyStyle();

        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NoMouseCursorChange;
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        io.FontGlobalScale = 1.0f;

        if (!ImGui_ImplSDL2_InitForOpenGL(screen, renderer))
        {
            ImGui::DestroyContext();
            return false;
        }
        if (!ImGui_ImplOpenGL3_Init())
        {
            ImGui_ImplSDL2_Shutdown();
            ImGui::DestroyContext();
            return false;
        }

        loadEditorUiSettings();
        loadShortcuts();
        loadMapGroupOverrides();
        gInitialized = true;
        return true;
    }

    void shutdown()
    {
        if (!gInitialized)
        {
            return;
        }

        for (auto& entry : gTileTextures)
        {
            glDeleteTextures(1, &entry.second);
        }
        gTileTextures.clear();
        for (auto& entry : gSpriteTextures) glDeleteTextures(1, &entry.second);
        gSpriteTextures.clear();
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext();
        gInitialized = false;
    }

    void processEvent(const SDL_Event* event)
    {
        if (gInitialized && event)
        {
            ImGui_ImplSDL2_ProcessEvent(event);
        }
    }

    bool handleShortcut(const SDL_Event* event)
    {
        if (!gInitialized || !event || event->type != SDL_KEYDOWN || event->key.repeat) return false;
        loadShortcuts();
        const SDL_Keycode key = event->key.keysym.sym;
        if (gCaptureShortcut >= 0)
        {
            if (key == SDLK_LCTRL || key == SDLK_RCTRL || key == SDLK_LSHIFT || key == SDLK_RSHIFT || key == SDLK_LALT || key == SDLK_RALT || key == SDLK_LGUI || key == SDLK_RGUI) return true;
            if (key == SDLK_ESCAPE) { gCaptureShortcut = -1; gShortcutConflict = false; return true; }
            const SDL_Keymod mods = normalizeShortcutMods(event->key.keysym.mod);
            if (!shortcutConflicts(gCaptureShortcut, key, mods))
            {
                gShortcuts[gCaptureShortcut].key = key;
                gShortcuts[gCaptureShortcut].mods = mods;
                saveShortcuts();
                gCaptureShortcut = -1;
                gShortcutConflict = false;
            }
            else gShortcutConflict = true;
            return true;
        }
        if (gModalVisible || subwindow || tilepalette || spritepalette || ImGui::GetIO().WantCaptureKeyboard)
        {
            return false; // Let ImGui/legacy modal handlers own Escape while a dialog is open.
        }
        if (key == SDLK_ESCAPE && editorHoldingSprite)
        {
            editorCancelHeldSprite();
            return true;
        }
        const SDL_Keymod mods = normalizeShortcutMods(event->key.keysym.mod);
        for (int i = 0; i < ShortcutCount; ++i)
        {
            if (gShortcuts[i].key != key || gShortcuts[i].mods != mods) continue;
            if (i <= 8) activateTool(i);
            else switch (i)
            {
                case 9: EditorUI::showSpriteDialog(); break;
                case 10: editorEditSelectedSprite(); break;
                case 11: buttonNew(nullptr); break;
                case 12: buttonOpen(nullptr); break;
                case 13: buttonSave(nullptr); break;
                case 14: buttonSaveAs(nullptr); break;
                case 15: buttonUndo(nullptr); break;
                case 16: buttonRedo(nullptr); break;
                case 17: buttonAttributes(nullptr); break;
                case 18: EditorUI::showHelpDialog(); break;
                case 19: EditorUI::showShortcutDialog(); break;
                case 20: buttonCut(nullptr); break;
                case 21: buttonCopy(nullptr); break;
                case 22: buttonPaste(nullptr); break;
                case 23: buttonSelectAll(nullptr); reselectEntityGroup(); break;
                case 24: buttonDelete(nullptr); break;
                case 25: buttonGrid(nullptr); break;
                case 26: buttonAllLayers(nullptr); break;
                case 27: buttonStatusBar(nullptr); break;
                case 28: buttonToolbox(nullptr); break;
                case 29: buttonViewSprites(nullptr); break;
                case 30: buttonHoverText(nullptr); break;
                case 31: button3DMode(nullptr); break;
                case 32: buttonOpenDirectory(nullptr); break;
                case 33: buttonClearMap(nullptr); break;
                case 34: buttonOpenNextMap(nullptr); break;
                case 35: buttonOpenPrevMap(nullptr); break;
                case 36: EditorUI::showTileDialog(); break;
                case 37: buttonCycleSprites(nullptr); break;
                case 38: selectedTile = recentUsedTiles[recentUsedTilePalette][0]; break;
                case 39: selectedTile = recentUsedTiles[recentUsedTilePalette][1]; break;
                case 40: selectedTile = recentUsedTiles[recentUsedTilePalette][2]; break;
                case 41: selectedTile = recentUsedTiles[recentUsedTilePalette][3]; break;
                case 42: selectedTile = recentUsedTiles[recentUsedTilePalette][4]; break;
                case 43: selectedTile = recentUsedTiles[recentUsedTilePalette][5]; break;
                case 44: selectedTile = recentUsedTiles[recentUsedTilePalette][6]; break;
                case 45: selectedTile = recentUsedTiles[recentUsedTilePalette][7]; break;
                case 46: selectedTile = recentUsedTiles[recentUsedTilePalette][8]; break;
                case 47: recentUsedTilePalette = (recentUsedTilePalette + 1) % 9; break;
                case 48: recentUsedTilePalette = (recentUsedTilePalette + 8) % 9; break;
                case 49: lockTilePalette[recentUsedTilePalette] = !lockTilePalette[recentUsedTilePalette]; break;
                case 50: randomPaletteTexturing = !randomPaletteTexturing; break;
                case 51: editorZoomIn(); break;
                case 52: editorZoomOut(); break;
                case 53: editorZoomReset(); break;
            }
            return true;
        }
        return false;
    }

    bool isOverChrome()
    {
        if (!gInitialized) return false;
        const ImGuiIO& io = ImGui::GetIO();
        if (gModalVisible) return true;
        // SDL editor coordinates are framebuffer pixels, while ImGui layout is
        // expressed in window coordinates. Convert the live mouse position so
        // docking hit-tests and custom cursors use one coordinate system.
        const float mx = static_cast<float>(mousex) * io.DisplaySize.x / std::max(1.0f, static_cast<float>(xres));
        const float my = static_cast<float>(mousey) * io.DisplaySize.y / std::max(1.0f, static_cast<float>(yres));
        const bool overDock = my < MenuHeight
            || mx < gToolRailWidth + 4.0f
            || (toolbox && mx >= io.DisplaySize.x - gInspectorWidth - 4.0f)
            || (statusbar && my >= io.DisplaySize.y - StatusHeight);
        const bool overFloatingMinimap = !toolbox
            && mx >= io.DisplaySize.x - 284.0f
            && my >= io.DisplaySize.y - (statusbar ? 180.0f : 152.0f)
            && my <= io.DisplaySize.y - (statusbar ? 28.0f : 0.0f);
        return overDock || overFloatingMinimap;
    }

    bool wantsMouse()
    {
        return gInitialized && (ImGui::GetIO().WantCaptureMouse || gModalVisible || isOverChrome());
    }

    bool wantsKeyboard()
    {
        return gInitialized && (ImGui::GetIO().WantCaptureKeyboard || gModalVisible || gCaptureShortcut >= 0);
    }

    bool isAvailable()
    {
        return gInitialized;
    }

    void showOpenDialog()
    {
        subwindow = 0; openwindow = 0; savewindow = 0; newwindow = 0; menuVisible = 0;
        tilepalette = 0; spritepalette = 0;
        editorRefreshMapNames();
        gOpenFilter[0] = '\0';
        // Start with an empty filename so the focused entry is immediately
        // usable; the current map is not implicitly selected for reopening.
        gOpenFilename[0] = '\0';
        gOpenDialogRequested = true;
        gOpenFocusRequested = true;
        gModalVisible = true;
        SDL_StartTextInput();
    }

    void showNewMapDialog()
    {
        subwindow = 0; openwindow = 0; savewindow = 0; tilepalette = 0; spritepalette = 0; menuVisible = 0;
        editorRefreshMapNames();
        inferGeneratorFamilyFromCurrentMap();
        gNewMapDialogRequested = true;
        gModalVisible = true;
        SDL_StartTextInput();
    }

    void showSaveDialog()
    {
        subwindow = 0; openwindow = 0; savewindow = 0; newwindow = 0; tilepalette = 0; spritepalette = 0; menuVisible = 0;
        snprintf(gSaveName, sizeof(gSaveName), "%s", filename);
        gSaveDialogRequested = true;
        gSaveFocusRequested = true;
        gModalVisible = true;
        SDL_StartTextInput();
    }

    void showSpriteDialog()
    {
        subwindow = 0; openwindow = 0; savewindow = 0; newwindow = 0; tilepalette = 0; spritepalette = 0; menuVisible = 0;
        gSpriteFilter[0] = '\0';
        gSelectedSpriteIndex = 0;
        while (gSelectedSpriteIndex < static_cast<int>(numsprites) && (!sprites || !sprites[gSelectedSpriteIndex])) ++gSelectedSpriteIndex;
        if (gSelectedSpriteIndex >= static_cast<int>(numsprites)) gSelectedSpriteIndex = -1;
        gSpriteDialogRequested = true;
        gModalVisible = true;
        SDL_StartTextInput();
    }

    void showTileDialog()
    {
        subwindow = 0; openwindow = 0; savewindow = 0; newwindow = 0; tilepalette = 0; spritepalette = 0; menuVisible = 0;
        gTileFilter[0] = '\0';
        gTileDialogRequested = true;
        gModalVisible = true;
        SDL_StartTextInput();
    }

    void showShortcutDialog()
    {
        subwindow = 0; openwindow = 0; savewindow = 0; newwindow = 0; tilepalette = 0; spritepalette = 0; menuVisible = 0;
        gShortcutDialogRequested = true;
        gModalVisible = true;
        loadShortcuts();
    }

    void showAttributesDialog()
    {
        subwindow = 0; openwindow = 0; savewindow = 0; newwindow = 0; tilepalette = 0; spritepalette = 0; menuVisible = 0;
        gAttributesDialogRequested = true;
        gModalVisible = true;
        SDL_StartTextInput();
    }

    void showHelpDialog()
    {
        subwindow = 0; openwindow = 0; savewindow = 0; newwindow = 0; tilepalette = 0; spritepalette = 0; menuVisible = 0;
        gHelpDialogRequested = true;
        gModalVisible = true;
    }

    std::vector<std::pair<std::string, std::vector<std::string>>> listMapGroups()
    {
        editorRefreshMapNames();
        const MapBrowserTree tree = buildMapBrowserTree();
        std::vector<std::pair<std::string, std::vector<std::string>>> result;
        for (const auto& group : tree.groups)
        {
            std::vector<std::string> files;
            for (const auto& root : group.second)
            {
                files.insert(files.end(), root.second.begin(), root.second.end());
            }
            std::sort(files.begin(), files.end());
            result.emplace_back(group.first, std::move(files));
        }
        return result;
    }

    std::map<std::string, std::string> getMapGroupOverrides()
    {
        loadMapGroupOverrides();
        return gManualMapGroups;
    }

    bool replaceMapGroupOverrides(const std::map<std::string, std::string>& overrides)
    {
        loadMapGroupOverrides();
        gManualMapGroups = overrides;
        saveMapGroupOverrides();
        return true;
    }

    bool setMapGroup(const std::string& mapFilename, const std::string& groupName, bool applyToFamily)
    {
        if (mapFilename.empty() || mapFilename.find_first_of("\\/\t\r\n") != std::string::npos
            || groupName.find_first_of("\t\r\n") != std::string::npos)
        {
            return false;
        }
        loadMapGroupOverrides();
        if (applyToFamily)
        {
            const std::string family = automaticMapFamily(mapFilename);
            if (family.empty()) return false;
            for (auto it = gManualMapGroups.begin(); it != gManualMapGroups.end(); )
            {
                if (it->first.compare(0, 8, "@family:") != 0 && automaticMapFamily(it->first) == family)
                    it = gManualMapGroups.erase(it);
                else
                    ++it;
            }
            const std::string key = std::string("@family:") + family;
            if (groupName.empty()) gManualMapGroups.erase(key);
            else gManualMapGroups[key] = groupName;
        }
        else
        {
            if (groupName.empty()) gManualMapGroups.erase(mapFilename);
            else gManualMapGroups[mapFilename] = groupName;
        }
        saveMapGroupOverrides();
        return true;
    }

    void render()
    {
        if (!gInitialized)
        {
            return;
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        drawOpenDialog();
        drawNewMapDialog();
        drawSaveDialog();
        drawSpriteDialog();
        drawTileDialog();
        drawAttributesDialog();
        drawHelpDialog();
        drawShortcutDialog();
        gModalVisible = gOpenDialogRequested || gNewMapDialogRequested || gSaveDialogRequested || gSpriteDialogRequested || gTileDialogRequested
            || gAttributesDialogRequested || gHelpDialogRequested || gShortcutDialogRequested
            || ImGui::IsPopupOpen("Open map##modern") || ImGui::IsPopupOpen("New map##modern") || ImGui::IsPopupOpen("Save map##modern")
            || ImGui::IsPopupOpen("Add sprite##modern") || ImGui::IsPopupOpen("Choose tile##modern")
            || ImGui::IsPopupOpen("Map attributes##modern") || ImGui::IsPopupOpen("Editor help##modern")
            || ImGui::IsPopupOpen("Keyboard shortcuts##modern");
        if (gModalVisible && !SDL_IsTextInputActive()) SDL_StartTextInput();
        else if (!gModalVisible && !subwindow && SDL_IsTextInputActive()) SDL_StopTextInput();

        // Do not discard this frame when a legacy editor modal is open. The
        // previous EndFrame/return path displayed controls but dropped their
        // input/render queue, which broke typing in the new file dialog.
        if (!subwindow && !tilepalette && !spritepalette)
        {
            drawTopBar();
            drawToolRail();
            drawInspector();
            drawFloatingMinimap();
            drawStatusBar();
        }
        drawShapePreview();

        // Keep cursor selection based on stable dock/modal bounds. ImGui's
        // per-frame AnyWindow hover result can flicker around overlapping
        // child windows and was swapping the pencil and system cursor.
        const bool overChrome = isOverChrome() || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup);
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        // SDL cursor changes are centralized here; legacy drawing no longer
        // switches between OS and tool cursors during the same frame.
        SDL_Cursor* desired = cursorArrow;
        if (!overChrome)
        {
            switch (selectedTool)
            {
                case 0: desired = cursorPencil; break;
                case 1: desired = cursorPoint; break;
                case 2: desired = cursorBrush; break;
                case 3: desired = cursorSelect; break;
                case 4: desired = cursorFill; break;
                case 5: desired = cursorEraser; break;
                case 6: desired = cursorRect; break;
                case 7: desired = cursorCircle; break;
                case 8: desired = cursorPoint; break;
                default: break;
            }
        }
        if (SDL_ShowCursor(SDL_QUERY) != SDL_ENABLE) SDL_ShowCursor(SDL_ENABLE);
        if (desired && SDL_GetCursor() != desired) SDL_SetCursor(desired);
    }
}

// Editor-only replacement for the deprecated game-menu callback. The legacy
// editor button loop removes focused modal buttons after subwindow becomes 0.
// Keep this implementation in editor_ui.cpp so it is linked only into the
// editor target; the game continues using menu.cpp's existing implementation.
void buttonCloseSubwindow(button_t* my)
{
    (void)my;
    menuVisible = 0;
    subwindow = 0;
    openwindow = 0;
    savewindow = 0;
    newwindow = 0;
}
