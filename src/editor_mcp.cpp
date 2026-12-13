#include "main.hpp"
#include "editor.hpp"
#include "editor_ui.hpp"
#include "entity.hpp"
#include "player.hpp"
#include "files.hpp"
#include "editor_mcp.hpp"

#include "rapidjson/document.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <chrono>
#include <condition_variable>
#include <iterator>
#include <map>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <cerrno>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#if defined(WINDOWS)
#include <direct.h>
#include <sys/stat.h>
#else
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
#endif

namespace
{
#if !defined(WINDOWS)
    struct PendingRequest
    {
        std::string request;
        std::string response;
        std::mutex mutex;
        std::condition_variable condition;
        bool complete = false;
    };

    std::atomic<bool> gMcpRunning{ false };
    std::thread gMcpThread;
    std::mutex gPendingMutex;
    std::deque<std::shared_ptr<PendingRequest>> gPendingRequests;
    std::shared_ptr<PendingRequest> gActivePendingRequest;
    int gMcpServerFd = -1;
    std::string gMcpSocketPath;
    std::string gMcpPreferenceDirectory;
    unsigned int gPreviewCounter = 0;
#endif

    using Json = rapidjson::Value;
    using Allocator = rapidjson::Document::AllocatorType;

    const Json* member(const Json& object, const char* key)
    {
        if (!object.IsObject()) return nullptr;
        auto it = object.FindMember(key);
        return it == object.MemberEnd() ? nullptr : &it->value;
    }

    int intValue(const Json& object, const char* key, int fallback)
    {
        const Json* value = member(object, key);
        if (!value) return fallback;
        if (value->IsInt()) return value->GetInt();
        if (value->IsUint()) return static_cast<int>(value->GetUint());
        if (value->IsNumber()) return static_cast<int>(value->GetDouble());
        return fallback;
    }

    double numberValue(const Json& object, const char* key, double fallback)
    {
        const Json* value = member(object, key);
        return value && value->IsNumber() ? value->GetDouble() : fallback;
    }

    bool boolValue(const Json& object, const char* key, bool fallback)
    {
        const Json* value = member(object, key);
        return value && value->IsBool() ? value->GetBool() : fallback;
    }

    std::string stringValue(const Json& object, const char* key, const std::string& fallback = std::string())
    {
        const Json* value = member(object, key);
        return value && value->IsString() ? std::string(value->GetString(), value->GetStringLength()) : fallback;
    }

    void addString(Json& object, const char* key, const std::string& value, Allocator& allocator)
    {
        Json text;
        text.SetString(value.c_str(), static_cast<rapidjson::SizeType>(value.size()), allocator);
        object.AddMember(rapidjson::StringRef(key), text, allocator);
    }

    void addError(Json& response, const std::string& error, Allocator& allocator)
    {
        response.SetObject();
        response.AddMember("ok", false, allocator);
        addString(response, "error", error, allocator);
    }

    std::string serialize(const rapidjson::Document& document)
    {
        rapidjson::StringBuffer buffer;
        rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
        document.Accept(writer);
        return std::string(buffer.GetString(), buffer.GetSize());
    }

    std::string safeMapFilename(const std::string& requested)
    {
        if (requested.empty()) return std::string();
        if (requested.find_first_of("/\\") != std::string::npos || requested.find("..") != std::string::npos
            || requested.find_first_of("\r\n\t") != std::string::npos)
            throw std::runtime_error("Map filename must be a simple filename without directories or '..'.");
        std::string result = requested;
        if (result.size() < 4 || result.substr(result.size() - 4) != ".lmp") result += ".lmp";
        if (result.size() >= sizeof(filename)) throw std::runtime_error("Map filename is too long.");
        return result;
    }

    int tileIndex(int x, int y, int layer)
    {
        return layer + y * MAPLAYERS + x * MAPLAYERS * static_cast<int>(map.height);
    }

    bool inMap(int x, int y)
    {
        return x >= 0 && y >= 0 && x < static_cast<int>(map.width) && y < static_cast<int>(map.height);
    }

    struct Bounds
    {
        int x1 = 0;
        int y1 = 0;
        int x2 = -1;
        int y2 = -1;
    };

    Bounds parseBounds(const Json& args, bool useSelectionIfMissing = false)
    {
        Bounds bounds;
        const Json* source = member(args, "bounds");
        if (source && source->IsObject())
        {
            bounds.x1 = intValue(*source, "x1", intValue(*source, "x", 0));
            bounds.y1 = intValue(*source, "y1", intValue(*source, "y", 0));
            bounds.x2 = intValue(*source, "x2", bounds.x1 + intValue(*source, "width", 1) - 1);
            bounds.y2 = intValue(*source, "y2", bounds.y1 + intValue(*source, "height", 1) - 1);
        }
        else if (member(args, "x1") || member(args, "y1") || member(args, "x2") || member(args, "y2") || member(args, "x") || member(args, "y") || member(args, "width") || member(args, "height"))
        {
            bounds.x1 = intValue(args, "x1", intValue(args, "x", 0));
            bounds.y1 = intValue(args, "y1", intValue(args, "y", 0));
            bounds.x2 = intValue(args, "x2", bounds.x1 + intValue(args, "width", 1) - 1);
            bounds.y2 = intValue(args, "y2", bounds.y1 + intValue(args, "height", 1) - 1);
        }
        else if (useSelectionIfMissing && selectedarea)
        {
            bounds.x1 = selectedarea_x1;
            bounds.y1 = selectedarea_y1;
            bounds.x2 = selectedarea_x2;
            bounds.y2 = selectedarea_y2;
        }
        else
        {
            bounds.x1 = 0;
            bounds.y1 = 0;
            bounds.x2 = static_cast<int>(map.width) - 1;
            bounds.y2 = static_cast<int>(map.height) - 1;
        }
        if (bounds.x1 > bounds.x2) std::swap(bounds.x1, bounds.x2);
        if (bounds.y1 > bounds.y2) std::swap(bounds.y1, bounds.y2);
        if (!inMap(bounds.x1, bounds.y1) || !inMap(bounds.x2, bounds.y2))
            throw std::runtime_error("Bounds are outside the current map. Coordinates are zero-based tile coordinates.");
        return bounds;
    }

    void requireMap()
    {
        if (!map.tiles || map.width == 0 || map.height == 0 || !map.entities)
            throw std::runtime_error("The editor has no active map. Open or create a map first.");
    }

    std::string tileName(int index)
    {
        if (index < 0 || index >= NUM_EDITOR_TILES) return std::string();
        return std::string(tileEditorNameStrings[index]);
    }

    std::string spriteName(int index)
    {
        if (index < 0 || static_cast<size_t>(index) >= spriteEditorNameStrings.size()) return std::string();
        const char* name = spriteEditorNameStrings[static_cast<size_t>(index)];
        return name ? std::string(name) : std::string();
    }

    Entity* entityById(const Json& args, int* foundIndex = nullptr)
    {
        requireMap();
        const int requestedIndex = intValue(args, "entity_index", intValue(args, "index", -1));
        const int requestedUid = intValue(args, "entity_uid", -1);
        int index = 0;
        for (node_t* node = map.entities->first; node; node = node->next, ++index)
        {
            Entity* entity = static_cast<Entity*>(node->element);
            if ((requestedUid >= 0 && entity->getUID() == static_cast<Uint32>(requestedUid))
                || (requestedUid < 0 && requestedIndex == index))
            {
                if (foundIndex) *foundIndex = index;
                return entity;
            }
        }
        throw std::runtime_error("Entity not found. Use get_map to refresh entity_index/entity_uid values after edits.");
    }

    void clearEntitySelection(Entity* entity)
    {
        for (int i = 0; i < MAXPLAYERS; ++i)
        {
            if (selectedEntity[i] == entity) selectedEntity[i] = nullptr;
            if (lastSelectedEntity[i] == entity) lastSelectedEntity[i] = nullptr;
        }
    }

    void appendEntity(Json& output, Entity* entity, int index, Allocator& allocator)
    {
        Json object(rapidjson::kObjectType);
        object.AddMember("entity_index", index, allocator);
        object.AddMember("entity_uid", static_cast<uint64_t>(entity->getUID()), allocator);
        object.AddMember("sprite_index", entity->sprite, allocator);
        addString(object, "sprite_name", spriteName(entity->sprite), allocator);
        object.AddMember("sprite_type", checkSpriteType(entity->sprite), allocator);
        object.AddMember("x_pixels", static_cast<int>(entity->x), allocator);
        object.AddMember("y_pixels", static_cast<int>(entity->y), allocator);
        object.AddMember("x", static_cast<int>(std::floor(entity->x / 16.0)), allocator);
        object.AddMember("y", static_cast<int>(std::floor(entity->y / 16.0)), allocator);
        object.AddMember("z", static_cast<double>(entity->z), allocator);
        object.AddMember("yaw", static_cast<double>(entity->yaw), allocator);
        Json skills(rapidjson::kArrayType);
        for (int i = 0; i < NUMENTITYSKILLS; ++i) skills.PushBack(entity->skill[i], allocator);
        object.AddMember("skills", skills, allocator);
        if (checkSpriteType(entity->sprite) == 16)
        {
            std::string text;
            for (int i = 4; i < NUMENTITYSKILLS && text.size() < 220; ++i)
            {
                if (i == 28) continue; // reserved for circuit state in the native format
                Uint32 word = static_cast<Uint32>(entity->skill[i]);
                for (int b = 0; b < 4 && text.size() < 220; ++b)
                {
                    char ch = static_cast<char>((word >> (b * 8)) & 0xFF);
                    if (!ch) { i = NUMENTITYSKILLS; break; }
                    text.push_back(ch);
                }
            }
            addString(object, "text", text, allocator);
            object.AddMember("text_source_is_script", entity->skill[3], allocator);
            object.AddMember("text_source_delay", entity->skill[2], allocator);
            object.AddMember("text_source_color_rgb", entity->skill[0], allocator);
            object.AddMember("once_only", ((static_cast<Uint32>(entity->skill[1]) >> 8) & 0xFF) != 0, allocator);
        }
        output.PushBack(object, allocator);
    }

    void validateLayer(int layer)
    {
        if (layer < 0 || layer >= MAPLAYERS) throw std::runtime_error("Layer must be 0 (floor), 1 (walls/obstacles), or 2 (ceiling).");
    }

    void setTile(int x, int y, int layer, int tile)
    {
        validateLayer(layer);
        if (!inMap(x, y)) throw std::runtime_error("Tile coordinates are outside the map.");
        if (tile < 0 || (numtiles > 0 && static_cast<Uint32>(tile) >= numtiles)) throw std::runtime_error("Tile index is outside the loaded tile catalog.");
        map.tiles[tileIndex(x, y, layer)] = tile;
    }

    std::string savePreview(SDL_Surface* surface)
    {
#if !defined(WINDOWS)
        if (!surface) throw std::runtime_error("No surface is available to preview.");
        if (gMcpPreferenceDirectory.empty()) throw std::runtime_error("MCP preview directory is unavailable.");
        const std::string path = gMcpPreferenceDirectory + "mcp-preview-" + std::to_string(static_cast<unsigned long long>(getpid()))
            + "-" + std::to_string(++gPreviewCounter) + ".png";
        if (IMG_SavePNG(surface, path.c_str()) != 0)
            throw std::runtime_error(std::string("Could not export preview PNG: ") + IMG_GetError());
        return path;
#else
        (void)surface;
        throw std::runtime_error("Image previews are not available in this MCP build.");
#endif
    }

    void addMapStatus(Json& result, Allocator& allocator)
    {
        result.AddMember("width", static_cast<unsigned int>(map.width), allocator);
        result.AddMember("height", static_cast<unsigned int>(map.height), allocator);
        result.AddMember("skybox", static_cast<unsigned int>(map.skybox), allocator);
        addString(result, "name", map.name, allocator);
        addString(result, "author", map.author, allocator);
        addString(result, "filename", filename, allocator);
        Json layers(rapidjson::kArrayType);
        layers.PushBack("floor", allocator);
        layers.PushBack("walls", allocator);
        layers.PushBack("ceiling", allocator);
        result.AddMember("layers", layers, allocator);
        Json flags(rapidjson::kArrayType);
        for (int i = 0; i < MAPFLAGS; ++i) flags.PushBack(map.flags[i], allocator);
        result.AddMember("map_flags", flags, allocator);
        result.AddMember("selection_active", selectedarea, allocator);
        if (selectedarea)
        {
            Json bounds(rapidjson::kObjectType);
            bounds.AddMember("x1", selectedarea_x1, allocator);
            bounds.AddMember("y1", selectedarea_y1, allocator);
            bounds.AddMember("x2", selectedarea_x2, allocator);
            bounds.AddMember("y2", selectedarea_y2, allocator);
            result.AddMember("selection_bounds", bounds, allocator);
        }
        int entityCount = 0;
        if (map.entities) for (node_t* node = map.entities->first; node; node = node->next) ++entityCount;
        result.AddMember("entity_count", entityCount, allocator);
        result.AddMember("tile_count", static_cast<unsigned int>(numtiles), allocator);
        result.AddMember("sprite_count", static_cast<unsigned int>(numsprites), allocator);
        addString(result, "tile_attribute_persistence", "Runtime-only map.tileAttributes; these values are not serialized in native .lmp files.", allocator);
    }

    rapidjson::Document dispatch(const std::string& request)
    {
        rapidjson::Document response;
        response.SetObject();
        Allocator& a = response.GetAllocator();
        try
        {
            rapidjson::Document input;
            input.Parse(request.c_str());
            if (input.HasParseError() || !input.IsObject()) throw std::runtime_error("Invalid JSON request.");
            const std::string op = stringValue(input, "op");
            const Json* argsPtr = member(input, "args");
            const Json empty(rapidjson::kObjectType);
            const Json& args = argsPtr ? *argsPtr : empty;
            Json result(rapidjson::kObjectType);

            if (op == "get_editor_status")
            {
                if (map.tiles && map.width && map.height) addMapStatus(result, a);
                else addString(result, "status", "Editor initialized; no active map loaded.", a);
                result.AddMember("editor_running", true, a);
                result.AddMember("modern_ui", useModernEditorUI, a);
                result.AddMember("active_layer", drawlayer, a);
                result.AddMember("active_tool", selectedTool, a);
            }
            else if (op == "list_maps")
            {
                editorRefreshMapNames();
                Json maps(rapidjson::kArrayType);
                for (const auto& name : mapNames)
                {
                    Json value;
                    value.SetString(name.c_str(), static_cast<rapidjson::SizeType>(name.size()), a);
                    maps.PushBack(value, a);
                }
                result.AddMember("maps", maps, a);
                Json groups(rapidjson::kArrayType);
                for (const auto& group : EditorUI::listMapGroups())
                {
                    Json item(rapidjson::kObjectType);
                    addString(item, "name", group.first, a);
                    Json entries(rapidjson::kArrayType);
                    for (const auto& filenameValue : group.second)
                    {
                        Json value;
                        value.SetString(filenameValue.c_str(), static_cast<rapidjson::SizeType>(filenameValue.size()), a);
                        entries.PushBack(value, a);
                    }
                    item.AddMember("maps", entries, a);
                    groups.PushBack(item, a);
                }
                result.AddMember("groups", groups, a);
            }
            else if (op == "list_map_groups")
            {
                editorRefreshMapNames();
                Json groups(rapidjson::kArrayType);
                for (const auto& group : EditorUI::listMapGroups())
                {
                    Json item(rapidjson::kObjectType);
                    addString(item, "name", group.first, a);
                    Json entries(rapidjson::kArrayType);
                    for (const auto& filenameValue : group.second)
                    {
                        Json value;
                        value.SetString(filenameValue.c_str(), static_cast<rapidjson::SizeType>(filenameValue.size()), a);
                        entries.PushBack(value, a);
                    }
                    item.AddMember("maps", entries, a);
                    groups.PushBack(item, a);
                }
                const int groupCount = static_cast<int>(groups.Size());
                result.AddMember("groups", groups, a);
                result.AddMember("group_count", groupCount, a);
            }
            else if (op == "set_map_group")
            {
                const std::string mapFilename = safeMapFilename(stringValue(args, "map_filename"));
                if (mapFilename.empty()) throw std::runtime_error("map_filename is required.");
                const std::string groupName = stringValue(args, "group_name");
                const bool applyFamily = boolValue(args, "apply_to_family", false);
                makeAIUndo();
                if (!EditorUI::setMapGroup(mapFilename, groupName, applyFamily)) throw std::runtime_error("Map group could not be updated.");
                result.AddMember("updated", true, a);
                addString(result, "map_filename", mapFilename, a);
                addString(result, "group_name", groupName, a);
                result.AddMember("apply_to_family", applyFamily, a);
            }
            else if (op == "list_tiles")
            {
                const std::string filter = stringValue(args, "filter");
                const int offset = std::max(0, intValue(args, "offset", 0));
                const int limit = std::max(1, std::min(500, intValue(args, "limit", 100)));
                Json entries(rapidjson::kArrayType);
                int matched = 0;
                for (Uint32 i = 0; i < numtiles && i < NUM_EDITOR_TILES; ++i)
                {
                    std::string name = tileName(static_cast<int>(i));
                    if (!filter.empty() && name.find(filter) == std::string::npos) continue;
                    if (matched++ < offset) continue;
                    if (static_cast<int>(entries.Size()) >= limit) continue;
                    Json item(rapidjson::kObjectType);
                    item.AddMember("tile_index", static_cast<unsigned int>(i), a);
                    addString(item, "name", name, a);
                    if (tiles && tiles[i])
                    {
                        item.AddMember("width", tiles[i]->w, a);
                        item.AddMember("height", tiles[i]->h, a);
                    }
                    entries.PushBack(item, a);
                }
                result.AddMember("tiles", entries, a);
                result.AddMember("total_matching", matched, a);
                result.AddMember("offset", offset, a);
                result.AddMember("limit", limit, a);
            }
            else if (op == "list_sprites")
            {
                const std::string filter = stringValue(args, "filter");
                const int offset = std::max(0, intValue(args, "offset", 0));
                const int limit = std::max(1, std::min(500, intValue(args, "limit", 100)));
                Json entries(rapidjson::kArrayType);
                int matched = 0;
                for (size_t i = 0; i < spriteEditorNameStrings.size() && i < numsprites; ++i)
                {
                    const std::string name = spriteName(static_cast<int>(i));
                    if (!filter.empty() && name.find(filter) == std::string::npos) continue;
                    ++matched;
                    if (matched <= offset || static_cast<int>(entries.Size()) >= limit) continue;
                    Json item(rapidjson::kObjectType);
                    item.AddMember("sprite_index", static_cast<int>(i), a);
                    addString(item, "name", name, a);
                    item.AddMember("sprite_type", checkSpriteType(static_cast<int>(i)), a);
                    if (sprites && i < numsprites && sprites[i])
                    {
                        item.AddMember("width", sprites[i]->w, a);
                        item.AddMember("height", sprites[i]->h, a);
                    }
                    entries.PushBack(item, a);
                }
                result.AddMember("sprites", entries, a);
                result.AddMember("total_matching", matched, a);
                result.AddMember("offset", offset, a);
                result.AddMember("limit", limit, a);
            }
            else if (op == "get_map")
            {
                requireMap();
                const Bounds bounds = parseBounds(args, true);
                const int width = bounds.x2 - bounds.x1 + 1;
                const int height = bounds.y2 - bounds.y1 + 1;
                if (static_cast<long long>(width) * height > 16384)
                    throw std::runtime_error("Requested map region exceeds 16,384 tiles. Supply smaller bounds.");
                Json mapInfo(rapidjson::kObjectType);
                addMapStatus(mapInfo, a);
                Json region(rapidjson::kObjectType);
                region.AddMember("x1", bounds.x1, a); region.AddMember("y1", bounds.y1, a);
                region.AddMember("x2", bounds.x2, a); region.AddMember("y2", bounds.y2, a);
                mapInfo.AddMember("returned_bounds", region, a);
                Json layers(rapidjson::kArrayType);
                const Json* requestedLayers = member(args, "layers");
                for (int layer = 0; layer < MAPLAYERS; ++layer)
                {
                    bool include = true;
                    if (requestedLayers && requestedLayers->IsArray())
                    {
                        include = false;
                        for (auto it = requestedLayers->Begin(); it != requestedLayers->End(); ++it)
                            if (it->IsInt() && it->GetInt() == layer) include = true;
                    }
                    if (!include) continue;
                    Json layerObject(rapidjson::kObjectType);
                    layerObject.AddMember("layer", layer, a);
                    addString(layerObject, "name", layer == 0 ? "floor" : layer == 1 ? "walls" : "ceiling", a);
                    Json rows(rapidjson::kArrayType);
                    for (int y = bounds.y1; y <= bounds.y2; ++y)
                    {
                        Json row(rapidjson::kArrayType);
                        for (int x = bounds.x1; x <= bounds.x2; ++x)
                            row.PushBack(map.tiles[tileIndex(x, y, layer)], a);
                        rows.PushBack(row, a);
                    }
                    layerObject.AddMember("tiles", rows, a);
                    layers.PushBack(layerObject, a);
                }
                mapInfo.AddMember("tile_layers", layers, a);
                Json entities(rapidjson::kArrayType);
                int index = 0;
                for (node_t* node = map.entities->first; node; node = node->next, ++index)
                {
                    Entity* entity = static_cast<Entity*>(node->element);
                    const int x = static_cast<int>(std::floor(entity->x / 16.0));
                    const int y = static_cast<int>(std::floor(entity->y / 16.0));
                    if (x >= bounds.x1 && x <= bounds.x2 && y >= bounds.y1 && y <= bounds.y2)
                        appendEntity(entities, entity, index, a);
                }
                mapInfo.AddMember("entities", entities, a);
                Json attributes(rapidjson::kArrayType);
                for (int y = bounds.y1; y <= bounds.y2; ++y)
                {
                    for (int x = bounds.x1; x <= bounds.x2; ++x)
                    {
                        for (int layer = 0; layer < MAPLAYERS; ++layer)
                        {
                            auto found = map.tileAttributes.find(tileIndex(x, y, layer));
                            if (found == map.tileAttributes.end() || found->second == 0) continue;
                            Json entry(rapidjson::kObjectType);
                            entry.AddMember("x", x, a); entry.AddMember("y", y, a); entry.AddMember("layer", layer, a);
                            entry.AddMember("mask", found->second, a);
                            Json names(rapidjson::kArrayType);
                            if (found->second & map_t::TILE_ATTRIBUTE_NODIG) names.PushBack("no_dig", a);
                            if (found->second & map_t::TILE_ATTRIBUTE_SLIPPERY) names.PushBack("slippery", a);
                            if (found->second & map_t::TILE_ATTRIBUTE_SLOW) names.PushBack("slow", a);
                            if (found->second & map_t::TILE_ATTRIBUTE_GREASE) names.PushBack("grease", a);
                            if (found->second & map_t::TILE_ATTRIBUTE_TREASURE_ROOM) names.PushBack("treasure_room", a);
                            entry.AddMember("attributes", names, a);
                            entry.AddMember("persisted_in_lmp", false, a);
                            attributes.PushBack(entry, a);
                        }
                    }
                }
                mapInfo.AddMember("runtime_tile_attributes", attributes, a);
                result.Swap(mapInfo);
            }
            else if (op == "get_entity")
            {
                requireMap();
                int index = -1;
                Entity* entity = entityById(args, &index);
                Json entities(rapidjson::kArrayType);
                appendEntity(entities, entity, index, a);
                result.AddMember("entity", entities[0], a);
            }
            else if (op == "set_map_bounds")
            {
                requireMap();
                const Bounds bounds = parseBounds(args);
                selectedarea_x1 = bounds.x1; selectedarea_y1 = bounds.y1;
                selectedarea_x2 = bounds.x2; selectedarea_y2 = bounds.y2;
                selectedarea = true;
                result.AddMember("selection_active", true, a);
                result.AddMember("x1", bounds.x1, a); result.AddMember("y1", bounds.y1, a);
                result.AddMember("x2", bounds.x2, a); result.AddMember("y2", bounds.y2, a);
                addString(result, "meaning", "Inclusive, zero-based tile bounds. Later tools may omit bounds to use this selection.", a);
            }
            else if (op == "clear_map_bounds")
            {
                selectedarea = false;
                result.AddMember("selection_active", false, a);
            }
            else if (op == "new_map")
            {
                const int width = intValue(args, "width", 32);
                const int height = intValue(args, "height", 32);
                if (width < static_cast<int>(MINWIDTH) || width > static_cast<int>(MAXWIDTH)
                    || height < static_cast<int>(MINHEIGHT) || height > static_cast<int>(MAXHEIGHT))
                    throw std::runtime_error("Map width and height must each be between 1 and 2000.");
                const std::string name = stringValue(args, "name", "New Map");
                const std::string author = stringValue(args, "author");
                if (name.size() >= sizeof(map.name) || author.size() >= sizeof(map.author))
                    throw std::runtime_error("Map name and author must each be shorter than 32 bytes.");
                const int floorTile = intValue(args, "floor_tile", 1);
                const int wallTile = intValue(args, "wall_tile", 2);
                const int ceilingTile = intValue(args, "ceiling_tile", 1);
                if (floorTile < 0 || wallTile < 0 || ceilingTile < 0
                    || (numtiles > 0 && (static_cast<Uint32>(floorTile) >= numtiles || static_cast<Uint32>(wallTile) >= numtiles || static_cast<Uint32>(ceilingTile) >= numtiles)))
                    throw std::runtime_error("Default floor/wall/ceiling tile IDs must be in the loaded tile catalog.");
                const std::string requestedFilename = stringValue(args, "filename");
                const std::string cleanedFilename = requestedFilename.empty() ? std::string() : safeMapFilename(requestedFilename);
                clearUndos();
                clearAIUndos();
                if (map.tiles) free(map.tiles);
                if (camera.vismap) free(camera.vismap);
                if (map.entities) list_FreeAll(map.entities);
                if (!map.entities) map.entities = static_cast<list_t*>(malloc(sizeof(list_t)));
                if (!map.entities) throw std::runtime_error("Could not allocate the map entity list.");
                map.entities->first = nullptr; map.entities->last = nullptr;
                if (map.trapexcludelocations) { free(map.trapexcludelocations); map.trapexcludelocations = nullptr; }
                if (map.monsterexcludelocations) { free(map.monsterexcludelocations); map.monsterexcludelocations = nullptr; }
                if (map.lootexcludelocations) { free(map.lootexcludelocations); map.lootexcludelocations = nullptr; }
                map.tileAttributes.clear();
                map.liquidSfxPlayedTiles.clear();
                map.entities_map.clear();
                map.width = static_cast<unsigned int>(width);
                map.height = static_cast<unsigned int>(height);
                map.skybox = static_cast<unsigned int>(std::max(0, intValue(args, "skybox", 0)));
                std::snprintf(map.name, sizeof(map.name), "%s", name.c_str());
                std::snprintf(map.author, sizeof(map.author), "%s", author.c_str());
                std::fill(std::begin(map.flags), std::end(map.flags), 0);
                map.tiles = static_cast<Sint32*>(malloc(sizeof(Sint32) * width * height * MAPLAYERS));
                camera.vismap = static_cast<bool*>(calloc(static_cast<size_t>(width) * height, sizeof(bool)));
                if (!map.tiles || !camera.vismap) throw std::runtime_error("Could not allocate map memory.");
                for (int y = 0; y < height; ++y)
                {
                    for (int x = 0; x < width; ++x)
                    {
                        map.tiles[tileIndex(x, y, 0)] = floorTile;
                        map.tiles[tileIndex(x, y, 1)] = (x == 0 || y == 0 || x == width - 1 || y == height - 1) ? wallTile : 0;
                        map.tiles[tileIndex(x, y, 2)] = ceilingTile;
                    }
                }
                for (int i = 0; i < MAXPLAYERS; ++i) { selectedEntity[i] = nullptr; lastSelectedEntity[i] = nullptr; }
                for (int i = 0; i < MAXPLAYERS + 1; ++i)
                {
                    lightmaps[i].clear();
                    lightmaps[i].resize(static_cast<size_t>(width) * height);
                    lightmapsSmoothed[i].clear();
                    lightmapsSmoothed[i].resize(static_cast<size_t>(width + 2) * (height + 2));
                }
                selectedarea = false;
                filename[0] = 0;
                map.filename[0] = 0;
                addString(result, "created", "New map created in the native editor map structure. Save it with an explicit filename.", a);
                if (!cleanedFilename.empty()) addString(result, "suggested_filename", cleanedFilename, a);
                addMapStatus(result, a);
            }
            else if (op == "open_map")
            {
                const std::string mapFilename = safeMapFilename(stringValue(args, "filename"));
                if (mapFilename.empty()) throw std::runtime_error("filename is required.");
                clearUndos();
                clearAIUndos();
                const std::string formatted = physfsFormatMapName(mapFilename.c_str());
                if (loadMap(formatted.c_str(), &map, map.entities, map.creatures) == -1)
                    throw std::runtime_error("Could not open map '" + mapFilename + "'. Check the editor's active map directory.");
                std::snprintf(filename, sizeof(filename), "%s", mapFilename.c_str());
                for (int i = 0; i < MAXPLAYERS; ++i) { selectedEntity[i] = nullptr; lastSelectedEntity[i] = nullptr; }
                selectedarea = false;
                result.AddMember("opened", true, a);
                addMapStatus(result, a);
            }
            else if (op == "save_map")
            {
                requireMap();
                const std::string requested = stringValue(args, "filename", filename);
                const std::string mapFilename = safeMapFilename(requested);
                if (mapFilename.empty()) throw std::runtime_error("filename is required for an unnamed map; pass a filename to save it.");
                std::string directory = physfs_saveDirectory;
                if (!directory.empty() && directory.back() != '/' && directory.back() != '\\') directory += "/";
                directory += "maps";
#if defined(WINDOWS)
                if (_mkdir(directory.c_str()) != 0 && errno != EEXIST)
                    throw std::runtime_error("Could not create maps directory for saving.");
                struct _stat directoryInfo{};
                if (_stat(directory.c_str(), &directoryInfo) != 0 || (directoryInfo.st_mode & _S_IFDIR) == 0)
                    throw std::runtime_error("The selected maps save directory is not available.");
#else
                if (mkdir(directory.c_str(), 0755) != 0 && errno != EEXIST)
                    throw std::runtime_error("Could not create maps directory for saving.");
                struct stat directoryInfo{};
                if (stat(directory.c_str(), &directoryInfo) != 0 || !S_ISDIR(directoryInfo.st_mode))
                    throw std::runtime_error("The selected maps save directory is not available.");
#endif
                const std::string path = directory + "/" + mapFilename;
#if defined(WINDOWS)
                struct _stat existingInfo{};
                const bool exists = _stat(path.c_str(), &existingInfo) == 0;
#else
                struct stat existingInfo{};
                const bool exists = stat(path.c_str(), &existingInfo) == 0;
#endif
                if (exists && !boolValue(args, "overwrite", false) && mapFilename != filename)
                    throw std::runtime_error("Destination already exists. Set overwrite=true to replace it.");
                if (saveMap(path.c_str()) != 0) throw std::runtime_error("saveMap() failed for '" + path + "'.");
                std::snprintf(filename, sizeof(filename), "%s", mapFilename.c_str());
                std::snprintf(map.filename, sizeof(map.filename), "%s", mapFilename.c_str());
                result.AddMember("saved", true, a);
                addString(result, "filename", mapFilename, a);
                addString(result, "path", path, a);
            }
            else if (op == "set_tile")
            {
                requireMap();
                const int x = intValue(args, "x", -1), y = intValue(args, "y", -1);
                const int layer = intValue(args, "layer", 0), tile = intValue(args, "tile_index", -1);
                validateLayer(layer);
                if (!inMap(x, y) || tile < 0 || (numtiles > 0 && static_cast<Uint32>(tile) >= numtiles))
                    throw std::runtime_error("Tile coordinates or tile_index are outside valid bounds.");
                makeAIUndo(); setTile(x, y, layer, tile);
                result.AddMember("updated", true, a); result.AddMember("x", x, a); result.AddMember("y", y, a);
                result.AddMember("layer", layer, a); result.AddMember("tile_index", tile, a);
                addString(result, "tile_name", tileName(tile), a);
            }
            else if (op == "paint_rect" || op == "paint_circle")
            {
                requireMap();
                const bool hasBounds = member(args, "bounds") || member(args, "x1") || member(args, "y1")
                    || member(args, "x2") || member(args, "y2") || member(args, "x") || member(args, "y")
                    || member(args, "width") || member(args, "height");
                if (!hasBounds && !selectedarea) throw std::runtime_error("Supply explicit bounds or set_map_bounds before painting a rectangle or circle.");
                const Bounds bounds = parseBounds(args, true);
                if (static_cast<long long>(bounds.x2 - bounds.x1 + 1) * (bounds.y2 - bounds.y1 + 1) > 1000000)
                    throw std::runtime_error("Painting is limited to 1,000,000 tiles per operation. Split the area into smaller bounds.");
                const int layer = intValue(args, "layer", 0), tile = intValue(args, "tile_index", -1);
                validateLayer(layer);
                if (tile < 0 || (numtiles > 0 && static_cast<Uint32>(tile) >= numtiles)) throw std::runtime_error("Invalid tile_index.");
                const bool filled = boolValue(args, "filled", true);
                makeAIUndo();
                const double cx = (bounds.x1 + bounds.x2) / 2.0, cy = (bounds.y1 + bounds.y2) / 2.0;
                const double rx = std::max(0.5, (bounds.x2 - bounds.x1 + 1) / 2.0);
                const double ry = std::max(0.5, (bounds.y2 - bounds.y1 + 1) / 2.0);
                for (int y = bounds.y1; y <= bounds.y2; ++y)
                {
                    for (int x = bounds.x1; x <= bounds.x2; ++x)
                    {
                        bool paint = true;
                        if (op == "paint_rect" && !filled)
                            paint = x == bounds.x1 || x == bounds.x2 || y == bounds.y1 || y == bounds.y2;
                        else if (op == "paint_circle")
                        {
                            const double nx = (x - cx) / rx, ny = (y - cy) / ry;
                            const double value = nx * nx + ny * ny;
                            paint = filled ? value <= 1.0 : value <= 1.0 && value >= 0.64;
                        }
                        if (paint) setTile(x, y, layer, tile);
                    }
                }
                result.AddMember("painted", true, a);
                result.AddMember("x1", bounds.x1, a); result.AddMember("y1", bounds.y1, a);
                result.AddMember("x2", bounds.x2, a); result.AddMember("y2", bounds.y2, a);
                result.AddMember("layer", layer, a); result.AddMember("tile_index", tile, a); result.AddMember("filled", filled, a);
                addString(result, "shape", op == "paint_rect" ? "rectangle" : "ellipse/circle fitted to supplied bounds", a);
            }
            else if (op == "draw_line")
            {
                requireMap();
                int x0 = intValue(args, "x1", -1), y0 = intValue(args, "y1", -1);
                const int x1 = intValue(args, "x2", -1), y1 = intValue(args, "y2", -1);
                const int layer = intValue(args, "layer", 0), tile = intValue(args, "tile_index", -1);
                validateLayer(layer);
                if (!inMap(x0, y0) || !inMap(x1, y1) || tile < 0 || (numtiles > 0 && static_cast<Uint32>(tile) >= numtiles))
                    throw std::runtime_error("Line endpoints or tile_index are outside valid bounds.");
                makeAIUndo();
                const int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
                const int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
                int error = dx + dy;
                while (true)
                {
                    setTile(x0, y0, layer, tile);
                    if (x0 == x1 && y0 == y1) break;
                    const int e2 = 2 * error;
                    if (e2 >= dy) { error += dy; x0 += sx; }
                    if (e2 <= dx) { error += dx; y0 += sy; }
                }
                result.AddMember("drawn", true, a);
            }
            else if (op == "fill_region")
            {
                requireMap();
                const int startX = intValue(args, "x", -1), startY = intValue(args, "y", -1);
                const int layer = intValue(args, "layer", 0), tile = intValue(args, "tile_index", -1);
                validateLayer(layer);
                if (!inMap(startX, startY) || tile < 0 || (numtiles > 0 && static_cast<Uint32>(tile) >= numtiles))
                    throw std::runtime_error("Fill start or tile_index is invalid.");
                const int source = map.tiles[tileIndex(startX, startY, layer)];
                if (source == tile) { result.AddMember("filled_tiles", 0, a); }
                else
                {
                    std::vector<int> stack;
                    stack.push_back(startY * static_cast<int>(map.width) + startX);
                    std::vector<unsigned char> visited(static_cast<size_t>(map.width) * map.height, 0);
                    const int maxTiles = std::max(1, std::min(4000000, intValue(args, "max_tiles", 250000)));
                    makeAIUndo();
                    int filledCount = 0;
                    while (!stack.empty() && filledCount < maxTiles)
                    {
                        const int id = stack.back(); stack.pop_back();
                        if (id < 0 || static_cast<size_t>(id) >= visited.size() || visited[static_cast<size_t>(id)]) continue;
                        visited[static_cast<size_t>(id)] = 1;
                        const int x = id % static_cast<int>(map.width), y = id / static_cast<int>(map.width);
                        if (map.tiles[tileIndex(x, y, layer)] != source) continue;
                        setTile(x, y, layer, tile); ++filledCount;
                        if (x > 0) stack.push_back(id - 1); if (x + 1 < static_cast<int>(map.width)) stack.push_back(id + 1);
                        if (y > 0) stack.push_back(id - static_cast<int>(map.width)); if (y + 1 < static_cast<int>(map.height)) stack.push_back(id + static_cast<int>(map.width));
                    }
                    result.AddMember("filled_tiles", filledCount, a);
                    result.AddMember("limit_reached", !stack.empty(), a);
                }
            }
            else if (op == "undo" || op == "redo" || op == "ai_undo" || op == "ai_redo")
            {
                const bool undoing = op == "undo" || op == "ai_undo";
                int conflicts = 0;
                const bool available = undoing ? aiUndo(&conflicts) : aiRedo(&conflicts);
                for (int i = 0; i < MAXPLAYERS; ++i) { selectedEntity[i] = nullptr; lastSelectedEntity[i] = nullptr; }
                result.AddMember("completed", available, a);
                result.AddMember("conflicts", conflicts, a);
                result.AddMember("undo_remaining", static_cast<unsigned int>(aiUndoCount()), a);
                result.AddMember("redo_remaining", static_cast<unsigned int>(aiRedoCount()), a);
                addString(result, "operation", undoing ? "ai_undo" : "ai_redo", a);
                addString(result, "history", "AI-only; the user's Ctrl+Z/Ctrl+Y history is separate.", a);
                if (!available) addString(result, "message", undoing ? "There are no AI edits to undo." : "There are no AI edits to redo.", a);
                else if (conflicts) addString(result, "message", "Some fields were changed after the AI operation and were preserved rather than overwritten.", a);
                addMapStatus(result, a);
            }
            else if (op == "get_ai_undo_status")
            {
                result.AddMember("undo_available", static_cast<unsigned int>(aiUndoCount()), a);
                result.AddMember("redo_available", static_cast<unsigned int>(aiRedoCount()), a);
                result.AddMember("max_history", 50, a);
                addString(result, "scope", "AI/MCP edits only. User Ctrl+Z/Ctrl+Y history is independent.", a);
            }
            else if (op == "clear_ai_undo")
            {
                clearAIUndos();
                result.AddMember("cleared", true, a);
            }
            else if (op == "validate_map")
            {
                requireMap();
                int invalidTiles = 0, invalidSprites = 0, outOfBoundsEntities = 0;
                Json problems(rapidjson::kArrayType);
                for (int x = 0; x < static_cast<int>(map.width); ++x)
                {
                    for (int y = 0; y < static_cast<int>(map.height); ++y)
                    {
                        for (int layer = 0; layer < MAPLAYERS; ++layer)
                        {
                            const int tile = map.tiles[tileIndex(x, y, layer)];
                            if (tile < 0 || (numtiles > 0 && static_cast<Uint32>(tile) >= numtiles))
                            {
                                ++invalidTiles;
                                if (problems.Size() < 256)
                                {
                                    Json problem(rapidjson::kObjectType);
                                    addString(problem, "type", "invalid_tile", a);
                                    problem.AddMember("x", x, a); problem.AddMember("y", y, a);
                                    problem.AddMember("layer", layer, a); problem.AddMember("tile_index", tile, a);
                                    problems.PushBack(problem, a);
                                }
                            }
                        }
                    }
                }
                int index = 0;
                for (node_t* node = map.entities->first; node; node = node->next, ++index)
                {
                    Entity* entity = static_cast<Entity*>(node->element);
                    if (entity->sprite < 0 || static_cast<Uint32>(entity->sprite) >= numsprites)
                    {
                        ++invalidSprites;
                        if (problems.Size() < 256)
                        {
                            Json problem(rapidjson::kObjectType);
                            addString(problem, "type", "invalid_sprite", a);
                            problem.AddMember("entity_index", index, a);
                            problem.AddMember("sprite_index", entity->sprite, a);
                            problems.PushBack(problem, a);
                        }
                    }
                    const int tx = static_cast<int>(std::floor(entity->x / 16.0));
                    const int ty = static_cast<int>(std::floor(entity->y / 16.0));
                    if (!inMap(tx, ty))
                    {
                        ++outOfBoundsEntities;
                        if (problems.Size() < 256)
                        {
                            Json problem(rapidjson::kObjectType);
                            addString(problem, "type", "entity_out_of_bounds", a);
                            problem.AddMember("entity_index", index, a);
                            problem.AddMember("entity_uid", static_cast<uint64_t>(entity->getUID()), a);
                            problem.AddMember("x", tx, a); problem.AddMember("y", ty, a);
                            problems.PushBack(problem, a);
                        }
                    }
                }
                result.AddMember("valid", invalidTiles == 0 && invalidSprites == 0 && outOfBoundsEntities == 0, a);
                result.AddMember("invalid_tile_count", invalidTiles, a);
                result.AddMember("invalid_sprite_count", invalidSprites, a);
                result.AddMember("out_of_bounds_entity_count", outOfBoundsEntities, a);
                result.AddMember("reported_problem_limit", 256, a);
                result.AddMember("problems", problems, a);
            }
            else if (op == "set_map_flag")
            {
                requireMap();
                const int index = intValue(args, "flag_index", -1);
                if (index < 0 || index >= MAPFLAGS) throw std::runtime_error("flag_index must be from 0 to 15.");
                const int newValue = intValue(args, "value", 0);
                if (map.flags[index] != newValue) makeAIUndo();
                map.flags[index] = newValue;
                result.AddMember("updated", true, a); result.AddMember("flag_index", index, a); result.AddMember("value", map.flags[index], a);
            }
            else if (op == "set_tile_attribute")
            {
                requireMap();
                const int x = intValue(args, "x", -1), y = intValue(args, "y", -1), layer = intValue(args, "layer", 1);
                validateLayer(layer);
                if (!inMap(x, y)) throw std::runtime_error("Tile coordinates are outside the map.");
                const std::string attribute = stringValue(args, "attribute");
                Uint32 mask = 0;
                if (attribute == "no_dig") mask = map_t::TILE_ATTRIBUTE_NODIG;
                else if (attribute == "slippery") mask = map_t::TILE_ATTRIBUTE_SLIPPERY;
                else if (attribute == "slow") mask = map_t::TILE_ATTRIBUTE_SLOW;
                else if (attribute == "grease") mask = map_t::TILE_ATTRIBUTE_GREASE;
                else if (attribute == "treasure_room") mask = map_t::TILE_ATTRIBUTE_TREASURE_ROOM;
                else throw std::runtime_error("Unknown attribute. Use no_dig, slippery, slow, grease, or treasure_room.");
                const int key = tileIndex(x, y, layer);
                const Uint32 previousAttributes = map.tileAttributes.count(key) ? map.tileAttributes[key] : 0;
                Uint32 nextAttributes = previousAttributes;
                if (boolValue(args, "enabled", true)) nextAttributes |= mask;
                else nextAttributes &= ~mask;
                if (nextAttributes != previousAttributes) makeAIUndo();
                if (nextAttributes) map.tileAttributes[key] = nextAttributes;
                else map.tileAttributes.erase(key);
                result.AddMember("updated", true, a); result.AddMember("x", x, a); result.AddMember("y", y, a);
                result.AddMember("layer", layer, a); addString(result, "attribute", attribute, a);
                result.AddMember("enabled", boolValue(args, "enabled", true), a);
                result.AddMember("persisted_in_lmp", false, a);
                result.AddMember("native_undo_supported", false, a);
                result.AddMember("ai_undo_supported", true, a);
                addString(result, "warning", "This is a runtime map.tileAttributes value: the current native .lmp serializer does not save it. It is tracked by the separate AI undo stream.", a);
            }
            else if (op == "add_sprite")
            {
                requireMap();
                const int x = intValue(args, "x", -1), y = intValue(args, "y", -1);
                if (!inMap(x, y)) throw std::runtime_error("Sprite tile coordinates are outside the map.");
                int sprite = intValue(args, "sprite_index", -1);
                const std::string requestedName = stringValue(args, "sprite_name");
                if (sprite < 0 && !requestedName.empty())
                {
                    for (size_t i = 0; i < spriteEditorNameStrings.size(); ++i)
                        if (spriteName(static_cast<int>(i)) == requestedName) { sprite = static_cast<int>(i); break; }
                }
                if (sprite < 0 || static_cast<Uint32>(sprite) >= numsprites) throw std::runtime_error("sprite_index or sprite_name is not in the loaded sprite catalog.");
                makeAIUndo();
                Entity* entity = newEntity(sprite, 0, map.entities, nullptr);
                if (!entity) throw std::runtime_error("Could not allocate sprite entity.");
                setSpriteAttributes(entity, nullptr, nullptr);
                entity->x = static_cast<real_t>(x * 16);
                entity->y = static_cast<real_t>(y * 16);
                result.AddMember("added", true, a);
                const int index = static_cast<int>(list_Size(map.entities) - 1);
                Json added(rapidjson::kArrayType);
                appendEntity(added, entity, index, a);
                result.AddMember("entity", added[0], a);
            }
            else if (op == "move_sprite")
            {
                requireMap();
                const int x = intValue(args, "x", -1), y = intValue(args, "y", -1);
                if (!inMap(x, y)) throw std::runtime_error("Sprite tile coordinates are outside the map.");
                int index = -1; entityById(args, &index);
                makeAIUndo();
                Entity* entity = entityById(args, &index);
                entity->x = static_cast<real_t>(x * 16); entity->y = static_cast<real_t>(y * 16);
                result.AddMember("moved", true, a);
                Json moved(rapidjson::kArrayType);
                appendEntity(moved, entity, index, a);
                result.AddMember("entity", moved[0], a);
            }
            else if (op == "delete_sprite")
            {
                requireMap();
                int index = -1; Entity* entity = entityById(args, &index);
                const Uint32 uid = entity->getUID();
                makeAIUndo();
                // Re-find the entity after beginning the independent AI undo transaction.
                Entity* target = entityById(args, &index);
                clearEntitySelection(target);
                for (node_t* node = map.entities->first; node; node = node->next)
                    if (node->element == target) { list_RemoveNode(node); break; }
                result.AddMember("deleted", true, a); result.AddMember("entity_uid", static_cast<uint64_t>(uid), a); result.AddMember("entity_index", index, a);
            }
            else if (op == "set_sprite_properties")
            {
                requireMap();
                const Json* properties = member(args, "properties");
                if (!properties || !properties->IsObject()) throw std::runtime_error("properties must be a JSON object.");
                int index = -1; Entity* entity = entityById(args, &index);
                makeAIUndo(); entity = entityById(args, &index);
                static const std::map<std::string, int> skillProperties = {
                    {"signal_activate_delay", 1}, {"signal_timer_interval", 2},
                    {"signal_timer_repeat_count", 3}, {"signal_timer_latch_input", 4},
                    {"signal_input_direction", 5}, {"signal_gate_and_power_count", 9},
                    {"signal_invert_output", 10},
                    {"sound_source_fired", 0}, {"sound_source_to_play", 1},
                    {"sound_source_volume", 2}, {"sound_source_latch_on", 3},
                    {"sound_source_delay", 4}, {"sound_source_delay_counter", 5},
                    {"sound_source_origin", 6},
                    {"light_source_brightness", 0}, {"light_source_always_on", 1},
                    {"light_source_invert_power", 2}, {"light_source_latch_on", 3},
                    {"light_source_radius", 4}, {"light_source_flicker", 5},
                    {"light_source_delay", 6}, {"light_source_delay_counter", 7},
                    {"light_source_rgb", 11},
                    {"wall_lock_state", 0}, {"wall_lock_invert_power", 1},
                    {"wall_lock_turnable", 3}, {"wall_lock_material", 4},
                    {"wall_lock_direction", 5}, {"wall_lock_power", 8},
                    {"wall_lock_pickable", 11}, {"wall_lock_pick_health", 12}
                };
                for (auto it = properties->MemberBegin(); it != properties->MemberEnd(); ++it)
                {
                    const std::string key(it->name.GetString(), it->name.GetStringLength());
                    const Json& value = it->value;
                    const bool isSkillArray = key == "skill";
                    const bool isSkillSlot = key.compare(0, 6, "skill_") == 0;
                    const bool isNamedSkill = skillProperties.find(key) != skillProperties.end();
                    const bool isCommon = key == "x" || key == "y" || key == "x_pixels" || key == "y_pixels" || key == "z" || key == "yaw";
                    const bool isText = key == "text" || key == "text_source_is_script" || key == "text_source_delay"
                        || key == "text_source_color_rgb" || key == "once_only";
                    if (!isSkillArray && !isSkillSlot && !isNamedSkill && !isCommon && !isText)
                        throw std::runtime_error("Unsupported sprite property: " + key + ". Use documented names or skill_N.");
                    if ((key == "x" || key == "y" || key == "x_pixels" || key == "y_pixels" || key == "z" || key == "yaw") && !value.IsNumber())
                        throw std::runtime_error("Property '" + key + "' must be numeric.");
                    if (key == "x" || key == "y")
                    {
                        if (key == "x") entity->x = static_cast<real_t>(value.GetDouble() * 16.0);
                        else entity->y = static_cast<real_t>(value.GetDouble() * 16.0);
                    }
                    else if (key == "x_pixels") entity->x = static_cast<real_t>(value.GetDouble());
                    else if (key == "y_pixels") entity->y = static_cast<real_t>(value.GetDouble());
                    else if (key == "z") entity->z = static_cast<real_t>(value.GetDouble());
                    else if (key == "yaw") entity->yaw = static_cast<real_t>(value.GetDouble());
                    else if (key == "text")
                    {
                        if (!value.IsString()) throw std::runtime_error("Property 'text' must be a string.");
                        if (checkSpriteType(entity->sprite) != 16) throw std::runtime_error("text can only be assigned to a text source sprite (132).");
                        const std::string text(value.GetString(), value.GetStringLength());
                        if (text.size() > 220 || text.find('\0') != std::string::npos)
                            throw std::runtime_error("Text source text is limited to 220 UTF-8 bytes and cannot contain a NUL byte.");
                        for (int i = 4; i < NUMENTITYSKILLS; ++i) if (i != 28) entity->skill[i] = 0;
                        size_t offset = 0;
                        for (int i = 4; i < NUMENTITYSKILLS && offset < text.size(); ++i)
                        {
                            if (i == 28) continue;
                            Uint32 word = 0;
                            for (int b = 0; b < 4 && offset < text.size(); ++b, ++offset)
                                word |= static_cast<Uint32>(static_cast<unsigned char>(text[offset])) << (b * 8);
                            entity->skill[i] = static_cast<Sint32>(word);
                        }
                    }
                    else if (key == "text_source_is_script")
                    {
                        if (checkSpriteType(entity->sprite) != 16) throw std::runtime_error("Text-source properties require sprite type 16.");
                        if (value.IsBool()) entity->skill[3] = value.GetBool() ? 1 : 0;
                        else if (value.IsInt()) entity->skill[3] = value.GetInt();
                        else throw std::runtime_error("text_source_is_script must be a boolean or integer.");
                    }
                    else if (key == "text_source_delay" || key == "text_source_color_rgb")
                    {
                        if (checkSpriteType(entity->sprite) != 16 || !value.IsInt()) throw std::runtime_error(key + " requires a text source and integer value.");
                        entity->skill[key == "text_source_delay" ? 2 : 0] = value.GetInt();
                    }
                    else if (key == "once_only")
                    {
                        if (checkSpriteType(entity->sprite) != 16) throw std::runtime_error("once_only requires a text source.");
                        if (!value.IsBool() && !value.IsInt()) throw std::runtime_error("once_only must be a boolean or integer.");
                        const bool once = value.IsBool() ? value.GetBool() : value.GetInt() != 0;
                        Uint32 variables = static_cast<Uint32>(entity->skill[1]);
                        variables &= ~(0xFFu << 8);
                        if (once) variables |= (1u << 8);
                        entity->skill[1] = static_cast<Sint32>(variables);
                    }
                    else if (isSkillArray)
                    {
                        if (!value.IsArray()) throw std::runtime_error("skill must be an array of integers.");
                        const rapidjson::SizeType count = std::min<rapidjson::SizeType>(value.Size(), NUMENTITYSKILLS);
                        for (rapidjson::SizeType i = 0; i < count; ++i)
                        {
                            if (!value[i].IsInt()) throw std::runtime_error("Every skill array entry must be an integer.");
                            entity->skill[i] = value[i].GetInt();
                        }
                    }
                    else if (isSkillSlot)
                    {
                        char* end = nullptr;
                        const long skillIndex = std::strtol(key.c_str() + 6, &end, 10);
                        if (!end || end == key.c_str() + 6 || *end != '\0' || skillIndex < 0 || skillIndex >= NUMENTITYSKILLS)
                            throw std::runtime_error("skill_N index must be from 0 to 59.");
                        if (!value.IsInt()) throw std::runtime_error(key + " must be an integer.");
                        entity->skill[skillIndex] = value.GetInt();
                    }
                    else if (isNamedSkill)
                    {
                        if (!value.IsInt()) throw std::runtime_error(key + " must be an integer.");
                        if (key.compare(0, 13, "sound_source_") == 0 && checkSpriteType(entity->sprite) != 14)
                            throw std::runtime_error("sound_source_* properties require a sound source sprite.");
                        if (key.compare(0, 13, "light_source_") == 0 && checkSpriteType(entity->sprite) != 15)
                            throw std::runtime_error("light_source_* properties require a light source sprite.");
                        if (key.compare(0, 10, "wall_lock_") == 0 && checkSpriteType(entity->sprite) != 30)
                            throw std::runtime_error("wall_lock_* properties require a wall lock sprite.");
                        entity->skill[skillProperties.find(key)->second] = value.GetInt();
                    }
                }
                result.AddMember("updated", true, a);
                Json updated(rapidjson::kArrayType);
                appendEntity(updated, entity, index, a);
                result.AddMember("entity", updated[0], a);
                addString(result, "note", "All 60 native skill slots are exposed. Named signal, sound, light, and lock properties alias native skill slots.", a);
            }
            else if (op == "get_tile_preview" || op == "get_sprite_preview")
            {
                const int index = intValue(args, op == "get_tile_preview" ? "tile_index" : "sprite_index", -1);
                SDL_Surface* source = nullptr;
                if (op == "get_tile_preview")
                {
                    if (index < 0 || static_cast<Uint32>(index) >= numtiles || !tiles || !tiles[index]) throw std::runtime_error("Tile index is not loaded.");
                    source = tiles[index];
                    addString(result, "name", tileName(index), a);
                }
                else
                {
                    if (index < 0 || static_cast<Uint32>(index) >= numsprites || !sprites || !sprites[index]) throw std::runtime_error("Sprite index is not loaded.");
                    source = sprites[index];
                    addString(result, "name", spriteName(index), a);
                    result.AddMember("sprite_type", checkSpriteType(index), a);
                }
                result.AddMember("width", source->w, a); result.AddMember("height", source->h, a);
                addString(result, "_image_path", savePreview(source), a);
            }
            else if (op == "render_map_preview")
            {
                requireMap();
                const Bounds bounds = parseBounds(args, true);
                const int width = bounds.x2 - bounds.x1 + 1, height = bounds.y2 - bounds.y1 + 1;
                if (width > 256 || height > 256) throw std::runtime_error("Preview bounds are limited to 256x256 tiles.");
                SDL_Surface* preview = SDL_CreateRGBSurfaceWithFormat(0, width * 16, height * 16, 32, SDL_PIXELFORMAT_RGBA32);
                if (!preview) throw std::runtime_error("Could not allocate preview surface.");
                SDL_FillRect(preview, nullptr, SDL_MapRGBA(preview->format, 24, 24, 28, 255));
                for (int layer = 0; layer < MAPLAYERS; ++layer)
                {
                    for (int y = bounds.y1; y <= bounds.y2; ++y)
                    {
                        for (int x = bounds.x1; x <= bounds.x2; ++x)
                        {
                            const int tile = map.tiles[tileIndex(x, y, layer)];
                            if (tile >= 0 && static_cast<Uint32>(tile) < numtiles && tiles && tiles[tile])
                            {
                                SDL_Rect dst{ (x - bounds.x1) * 16, (y - bounds.y1) * 16, 16, 16 };
                                SDL_BlitScaled(tiles[tile], nullptr, preview, &dst);
                            }
                        }
                    }
                }
                if (boolValue(args, "include_sprites", true))
                {
                    for (node_t* node = map.entities->first; node; node = node->next)
                    {
                        Entity* entity = static_cast<Entity*>(node->element);
                        const int x = static_cast<int>(entity->x / 16), y = static_cast<int>(entity->y / 16);
                        if (x < bounds.x1 || x > bounds.x2 || y < bounds.y1 || y > bounds.y2) continue;
                        if (entity->sprite < 0 || static_cast<Uint32>(entity->sprite) >= numsprites || !sprites || !sprites[entity->sprite]) continue;
                        SDL_Surface* sprite = sprites[entity->sprite];
                        SDL_Rect dst{ (x - bounds.x1) * 16, (y - bounds.y1) * 16, std::max(16, sprite->w), std::max(16, sprite->h) };
                        SDL_BlitScaled(sprite, nullptr, preview, &dst);
                    }
                }
                addString(result, "_image_path", savePreview(preview), a);
                result.AddMember("width_pixels", preview->w, a); result.AddMember("height_pixels", preview->h, a);
                result.AddMember("x1", bounds.x1, a); result.AddMember("y1", bounds.y1, a);
                result.AddMember("x2", bounds.x2, a); result.AddMember("y2", bounds.y2, a);
                SDL_FreeSurface(preview);
            }
            else
            {
                throw std::runtime_error("Unknown editor MCP operation: " + op);
            }
            response.AddMember("ok", true, a);
            response.AddMember("result", result, a);
            finishAIUndo();
        }
        catch (const std::exception& exception)
        {
            finishAIUndo();
            addError(response, exception.what(), a);
        }
        catch (...)
        {
            finishAIUndo();
            addError(response, "Unknown native MCP error.", a);
        }
        return response;
    }

#if !defined(WINDOWS)
    bool readLine(int fd, std::string& output)
    {
        output.clear();
        char buffer[4096];
        while (output.size() < 32 * 1024 * 1024)
        {
            const ssize_t received = recv(fd, buffer, sizeof(buffer), 0);
            if (received <= 0) return !output.empty();
            for (ssize_t i = 0; i < received; ++i)
            {
                if (buffer[i] == '\n') return true;
                output.push_back(buffer[i]);
            }
        }
        return false;
    }

    void writeAll(int fd, const std::string& output)
    {
        size_t offset = 0;
        while (offset < output.size())
        {
            const ssize_t sent = send(fd, output.data() + offset, output.size() - offset, MSG_NOSIGNAL);
            if (sent <= 0) return;
            offset += static_cast<size_t>(sent);
        }
    }

    void mcpTransportLoop()
    {
        while (gMcpRunning.load())
        {
            const int client = accept(gMcpServerFd, nullptr, nullptr);
            if (client < 0)
            {
                if (!gMcpRunning.load()) break;
                continue;
            }
            std::string request;
            if (readLine(client, request))
            {
                std::shared_ptr<PendingRequest> pending = std::make_shared<PendingRequest>();
                pending->request = std::move(request);
                {
                    std::lock_guard<std::mutex> lock(gPendingMutex);
                    gPendingRequests.push_back(pending);
                    gActivePendingRequest = pending;
                }
                std::unique_lock<std::mutex> lock(pending->mutex);
                if (pending->condition.wait_for(lock, std::chrono::seconds(120), [&pending] { return pending->complete; }))
                    writeAll(client, pending->response + "\n");
                else
                    writeAll(client, "{\"ok\":false,\"error\":\"Editor did not process the request before timeout.\"}\n");
                lock.unlock();
                {
                    std::lock_guard<std::mutex> pendingLock(gPendingMutex);
                    if (gActivePendingRequest == pending) gActivePendingRequest.reset();
                }
            }
            close(client);
        }
    }
#endif
}

namespace EditorMCP
{
    bool init()
    {
#if defined(WINDOWS)
        printlog("Editor MCP: Unix-domain socket transport is currently disabled on Windows builds.\n");
        return false;
#else
        if (gMcpRunning.load()) return true;
        char* preferencePath = SDL_GetPrefPath("Barony", "LevelEditor");
        if (!preferencePath)
        {
            printlog("Editor MCP: SDL_GetPrefPath failed: %s\n", SDL_GetError());
            return false;
        }
        gMcpPreferenceDirectory = preferencePath;
        SDL_free(preferencePath);
        struct stat preferenceInfo{};
        if (stat(gMcpPreferenceDirectory.c_str(), &preferenceInfo) != 0 && mkdir(gMcpPreferenceDirectory.c_str(), 0700) != 0 && errno != EEXIST)
        {
            printlog("Editor MCP: could not access preference directory %s\n", gMcpPreferenceDirectory.c_str());
            return false;
        }
        const char* overridePath = std::getenv("BARONY_EDITOR_MCP_SOCKET");
        gMcpSocketPath = overridePath && overridePath[0] ? overridePath : gMcpPreferenceDirectory + "barony-editor-mcp.sock";
        if (gMcpSocketPath.size() >= sizeof(((sockaddr_un*)nullptr)->sun_path))
        {
            printlog("Editor MCP: socket path is too long: %s\n", gMcpSocketPath.c_str());
            return false;
        }
        gMcpServerFd = socket(AF_UNIX, SOCK_STREAM, 0);
        if (gMcpServerFd < 0) { printlog("Editor MCP: socket() failed.\n"); return false; }
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        std::snprintf(address.sun_path, sizeof(address.sun_path), "%s", gMcpSocketPath.c_str());
        unlink(gMcpSocketPath.c_str());
        if (bind(gMcpServerFd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0)
        {
            printlog("Editor MCP: bind() failed for %s.\n", gMcpSocketPath.c_str());
            close(gMcpServerFd); gMcpServerFd = -1; return false;
        }
        chmod(gMcpSocketPath.c_str(), S_IRUSR | S_IWUSR);
        if (listen(gMcpServerFd, 8) != 0)
        {
            printlog("Editor MCP: listen() failed.\n");
            close(gMcpServerFd); gMcpServerFd = -1; unlink(gMcpSocketPath.c_str()); return false;
        }
        gMcpRunning.store(true);
        gMcpThread = std::thread(mcpTransportLoop);
        printlog("Editor MCP listening at %s\n", gMcpSocketPath.c_str());
        return true;
#endif
    }

    void processPending()
    {
#if !defined(WINDOWS)
        // Small batches prevent a burst of tool calls from starving input/rendering.
        for (int count = 0; count < 8; ++count)
        {
            std::shared_ptr<PendingRequest> pending;
            {
                std::lock_guard<std::mutex> lock(gPendingMutex);
                if (gPendingRequests.empty()) break;
                pending = gPendingRequests.front();
                gPendingRequests.pop_front();
            }
            const std::string response = serialize(dispatch(pending->request));
            {
                std::lock_guard<std::mutex> lock(pending->mutex);
                pending->response = response;
                pending->complete = true;
            }
            pending->condition.notify_one();
        }
#endif
    }

    void shutdown()
    {
#if !defined(WINDOWS)
        if (!gMcpRunning.exchange(false)) return;
        if (gMcpServerFd >= 0)
        {
            ::shutdown(gMcpServerFd, SHUT_RDWR);
            close(gMcpServerFd);
            gMcpServerFd = -1;
        }
        {
            std::lock_guard<std::mutex> lock(gPendingMutex);
            if (gActivePendingRequest)
            {
                std::lock_guard<std::mutex> pendingLock(gActivePendingRequest->mutex);
                gActivePendingRequest->response = "{\"ok\":false,\"error\":\"Editor MCP is shutting down.\"}";
                gActivePendingRequest->complete = true;
                gActivePendingRequest->condition.notify_one();
            }
            for (const auto& pending : gPendingRequests)
            {
                std::lock_guard<std::mutex> pendingLock(pending->mutex);
                pending->response = "{\"ok\":false,\"error\":\"Editor MCP is shutting down.\"}";
                pending->complete = true;
                pending->condition.notify_one();
            }
        }
        if (gMcpThread.joinable()) gMcpThread.join();
        if (!gMcpSocketPath.empty()) unlink(gMcpSocketPath.c_str());
        std::lock_guard<std::mutex> lock(gPendingMutex);
        gPendingRequests.clear();
        gActivePendingRequest.reset();
#endif
    }
}
