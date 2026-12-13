#pragma once
#include "platform/types.h"

#include "compiled/warning_off.h"
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>
#include "compiled/warning_on.h"

namespace editor
{
using EntityId = UInt64;

constexpr EntityId NO_ENTITY = 0;

struct ComponentInstance
{
    std::string templateName;
    std::vector<Byte> data;
    nlohmann::json orphanedValues = nlohmann::json::object();
    Bool templateMissing{false};
};

struct EditorEntity
{
    EntityId id{NO_ENTITY};
    std::string name;
    EntityId parent{NO_ENTITY};
    std::vector<EntityId> children;
    std::vector<ComponentInstance> components;
};

struct EditorScene
{
    std::map<EntityId, EditorEntity> entities;
    std::vector<EntityId> roots;
    // The systems a game runs for this scene, in order (the file's "systems"; for a script
    // runtime these are class names such as game.systems.PlayerSystem)
    std::vector<std::string> systems;
    EntityId nextId{1};
};
} // namespace editor
