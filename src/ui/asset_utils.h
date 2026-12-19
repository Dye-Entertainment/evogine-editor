#pragma once
#include "scene/editor_scene.h"
#include "sprite_atlas_cache.h"
#include "texture_cache.h"
#include "tiled_map_cache.h"

#include "compiled/warning_off.h"
#include <filesystem>
#include <imgui.h>
#include <optional>
#include <string>
#include "compiled/warning_on.h"

namespace editor
{
struct EditorState;
struct ComponentTemplate;

TextureCache &GetTextureCache();
SpriteAtlasCache &GetSpriteAtlasCache();
TiledMapCache &GetTiledMapCache();

// An asset path written in a component as a file: a mount prefix such as game:// resolves through
// the open project's mounts, anything else is relative to the scene file (or the work directory
// for an unsaved scene)
std::filesystem::path ResolveTexturePath(const EditorState &state, const std::string &texture);
// The other way: how a component refers to a file, as a mount path when the project has one
// that holds it, else relative to the scene's folder
std::string MakeAssetReference(const EditorState &state, const std::filesystem::path &file);

std::optional<std::string> ReadTextField(const ComponentInstance &component, const ComponentTemplate &component_template, const Char *name);
// False when the component has no such text property or the text does not fit
Bool WriteTextField(ComponentInstance &component, const ComponentTemplate &component_template, const Char *name, const std::string &text);

// What dragging an asset (from the Assets panel) carries: the asset as a component would name
// it, and for an atlas, one sprite or animation of it
constexpr const Char *ASSET_PAYLOAD = "EDITOR_ASSET";
struct AssetDrag
{
    Char reference[384]{};
    Char sprite[64]{};
    Char animation[64]{};
};
AssetDrag MakeAssetDrag(const std::string &reference, const std::string &sprite = {}, const std::string &animation = {});

// Draws one sprite of an atlas fitted into a box (keeping its aspect); false when the atlas image
// is missing
Bool DrawAtlasSprite(const EditorState &state, const PreviewSpriteAtlas &atlas, const UInt32 sprite_index, const ImVec2 &box);

// A new entity named after the sprite, with a Transform at (x, y) and a Sprite of the dragged
// atlas sprite (and a SpriteAnimator playing it when an animation was dragged); NO_ENTITY when the
// templates are missing
EntityId CreateSpriteEntity(EditorState &state, const AssetDrag &drag, const Float x, const Float y);

// Saves the entity and its children as <prefabs folder>/<name>.prefab.json (the project's
// prefabs folder, else the scene's folder); the file, or nullopt after logging why not
std::optional<std::filesystem::path> SaveAsPrefab(EditorState &state, const EntityId id);
// A copy of the prefab's entities as a new root of the scene, its root moved to (x, y); selects
// it. NO_ENTITY after logging why not
// Copies a file into a project folder, with a numbered name if that name is taken. An atlas
// (.json) brings the image of the same name next to it. Returns the copied file.
std::optional<std::filesystem::path> ImportAsset(EditorState &state, const std::filesystem::path &source, const std::filesystem::path &folder);

EntityId PlacePrefab(EditorState &state, const std::string &reference, const Float x, const Float y);
} // namespace editor
