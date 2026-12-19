#include "asset_utils.h"
#include "editor_ui.h"
#include "panel_utils.h"
#include "platform/host_platform.h"
#include "scene/prefab_utils.h"
#include "state/editor_state_utils.h"

#include "compiled/warning_off.h"
#include <algorithm>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
constexpr Float THUMBNAIL_SIZE = 40.0f;
constexpr size_t MAX_FILTER_RESULTS = 400;

enum class AssetKind : UInt8
{
    OTHER,
    IMAGE,
    ATLAS,
    TILED_MAP,
    SCENE,
    PREFAB,
    SOUND,
    SCRIPT,
    JSON
};

Bool EndsWith(const std::string &text, const std::string &suffix)
{
    return text.size() >= suffix.size() && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

AssetKind GetAssetKind(const EditorState &state, const std::filesystem::path &file)
{
    const std::string name = file.filename().string();
    std::string extension = file.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](const unsigned char c) { return static_cast<Char>(std::tolower(c)); });
    if (EndsWith(name, ".scene.json"))
    {
        return AssetKind::SCENE;
    }
    if (EndsWith(name, PREFAB_EXTENSION))
    {
        return AssetKind::PREFAB;
    }
    if (extension == ".png" || extension == ".jpg" || extension == ".jpeg" || extension == ".bmp" || extension == ".tga")
    {
        return AssetKind::IMAGE;
    }
    if (extension == ".wav" || extension == ".ogg" || extension == ".mp3" || extension == ".flac")
    {
        return AssetKind::SOUND;
    }
    if (extension == ".hx" || extension == ".js")
    {
        return AssetKind::SCRIPT;
    }
    if (extension == ".tmj")
    {
        return AssetKind::TILED_MAP;
    }
    if (extension == ".json")
    {
        return GetSpriteAtlasCache().Get(file, state.time) ? AssetKind::ATLAS : AssetKind::JSON;
    }
    return AssetKind::OTHER;
}

const Char *GetAssetTag(const AssetKind kind)
{
    switch (kind)
    {
    case AssetKind::IMAGE:
        return "img";
    case AssetKind::ATLAS:
        return "atl";
    case AssetKind::TILED_MAP:
        return "map";
    case AssetKind::SCENE:
        return "scn";
    case AssetKind::PREFAB:
        return "pfb";
    case AssetKind::SOUND:
        return "snd";
    case AssetKind::SCRIPT:
        return "src";
    case AssetKind::JSON:
        return "jsn";
    default:
        return "   ";
    }
}

ImVec4 GetAssetColor(const AssetKind kind)
{
    switch (kind)
    {
    case AssetKind::IMAGE:
        return ImVec4(0.55f, 0.8f, 1.0f, 1.0f);
    case AssetKind::ATLAS:
        return ImVec4(0.6f, 0.9f, 0.6f, 1.0f);
    case AssetKind::TILED_MAP:
        return ImVec4(0.9f, 0.8f, 0.5f, 1.0f);
    case AssetKind::SCENE:
        return ImVec4(1.0f, 0.7f, 0.4f, 1.0f);
    case AssetKind::PREFAB:
        return ImVec4(0.45f, 0.85f, 0.95f, 1.0f);
    case AssetKind::SOUND:
        return ImVec4(0.85f, 0.6f, 0.95f, 1.0f);
    case AssetKind::SCRIPT:
        return ImVec4(0.95f, 0.95f, 0.6f, 1.0f);
    default:
        return ImVec4(0.6f, 0.6f, 0.65f, 1.0f);
    }
}

// Folders first, then files, each by name; hidden entries left out
std::vector<std::filesystem::directory_entry> ListFolder(const std::filesystem::path &folder)
{
    std::vector<std::filesystem::directory_entry> entries;
    std::error_code error;
    for (const auto &entry : std::filesystem::directory_iterator(folder, std::filesystem::directory_options::skip_permission_denied, error))
    {
        if (entry.path().filename().string().rfind('.', 0) != 0)
        {
            entries.push_back(entry);
        }
    }
    std::sort(
        entries.begin(), entries.end(),
        [](const auto &a, const auto &b)
        {
            const Bool a_folder = a.is_directory();
            const Bool b_folder = b.is_directory();
            if (a_folder != b_folder)
            {
                return a_folder;
            }
            return a.path().filename() < b.path().filename();
        }
    );
    return entries;
}

std::vector<std::pair<std::string, std::filesystem::path>> GetAssetRoots(const EditorState &state)
{
    std::vector<std::pair<std::string, std::filesystem::path>> roots;
    if (state.project)
    {
        for (const auto &[name, folder] : state.project->mounts)
        {
            roots.emplace_back(name + "://", folder);
        }
        if (!state.project->scriptsFolder.empty())
        {
            roots.emplace_back("scripts", state.project->scriptsFolder);
        }
    }
    else if (!state.scenePath.empty())
    {
        roots.emplace_back("scene folder", state.scenePath.parent_path());
    }
    return roots;
}

void BeginAssetDragSource(const AssetDrag &drag, const std::string &label)
{
    if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
    {
        ImGui::SetDragDropPayload(ASSET_PAYLOAD, &drag, sizeof(drag));
        ImGui::TextUnformatted(label.c_str());
        if (drag.sprite[0] != 0 || drag.animation[0] != 0)
        {
            ImGui::TextDisabled("Drop on the Scene view to place it, or on a property");
        }
        ImGui::EndDragDropSource();
    }
}

std::string GetSpriteName(const resource::SpriteAtlas &atlas, const size_t index)
{
    const auto &sprite = atlas.sprites[index];
    return sprite.name.empty() ? sprite.id : sprite.name;
}

std::string GetAnimationName(const resource::SpriteAnimation &animation)
{
    return animation.name.empty() ? animation.key : animation.name;
}

// Whether a sprite or animation of the atlas has the filter in its name
Bool AtlasHasMatch(const EditorState &state, const std::filesystem::path &file, const std::string &filter)
{
    const auto *atlas = GetSpriteAtlasCache().Get(file, state.time);
    if (!atlas)
    {
        return false;
    }
    for (size_t index = 0; index < atlas->atlas.sprites.size(); ++index)
    {
        if (ContainsCaseInsensitive(GetSpriteName(atlas->atlas, index), filter))
        {
            return true;
        }
    }
    return std::any_of(atlas->atlas.animations.begin(), atlas->atlas.animations.end(),
                       [&filter](const auto &animation) { return ContainsCaseInsensitive(GetAnimationName(animation), filter); });
}

// The atlas's sprites and animations, only those whose name has the filter when one is given
void DrawAtlasContents(const EditorState &state, const std::filesystem::path &file, const std::string &reference, const std::string &filter)
{
    const auto *atlas = GetSpriteAtlasCache().Get(file, state.time);
    if (!atlas)
    {
        return;
    }
    const Float available = ImGui::GetContentRegionAvail().x;
    const Float cell = THUMBNAIL_SIZE + ImGui::GetStyle().ItemSpacing.x;
    const Int32 columns = std::max(1, static_cast<Int32>(available / cell));
    const auto &sprites = atlas->atlas.sprites;
    size_t drawn = 0;
    for (size_t index = 0; index < sprites.size(); ++index)
    {
        if (!filter.empty() && !ContainsCaseInsensitive(GetSpriteName(atlas->atlas, index), filter))
        {
            continue;
        }
        if (drawn++ % static_cast<size_t>(columns) != 0)
        {
            ImGui::SameLine();
        }
        ImGui::PushID(static_cast<Int32>(index));
        const ImVec2 position = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddRectFilled(position, ImVec2(position.x + THUMBNAIL_SIZE, position.y + THUMBNAIL_SIZE), IM_COL32(40, 40, 48, 255), 3.0f);
        DrawAtlasSprite(state, *atlas, static_cast<UInt32>(index), ImVec2(THUMBNAIL_SIZE, THUMBNAIL_SIZE));
        const std::string &name = sprites[index].name.empty() ? sprites[index].id : sprites[index].name;
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("%s  (%dx%d)\nDrag onto the Scene view to place it", name.c_str(), sprites[index].width, sprites[index].height);
        }
        BeginAssetDragSource(MakeAssetDrag(reference, name), name);
        ImGui::PopID();
    }
    const Bool any_animation = std::any_of(atlas->atlas.animations.begin(), atlas->atlas.animations.end(),
                                           [&filter](const auto &animation) { return filter.empty() || ContainsCaseInsensitive(GetAnimationName(animation), filter); });
    if (any_animation)
    {
        ImGui::TextDisabled("Animations");
        for (const auto &animation : atlas->atlas.animations)
        {
            const std::string name = GetAnimationName(animation);
            if (!filter.empty() && !ContainsCaseInsensitive(name, filter))
            {
                continue;
            }
            ImGui::PushID(name.c_str());
            const std::string first = animation.frames.empty() || animation.frames[0].spriteIndex >= sprites.size()
                                          ? std::string{}
                                          : (sprites[animation.frames[0].spriteIndex].name.empty() ? sprites[animation.frames[0].spriteIndex].id
                                                                                                   : sprites[animation.frames[0].spriteIndex].name);
            if (!animation.frames.empty() && animation.frames[0].spriteIndex < sprites.size())
            {
                DrawAtlasSprite(state, *atlas, animation.frames[0].spriteIndex, ImVec2(18.0f, 18.0f));
                ImGui::SameLine();
            }
            ImGui::Selectable(name.c_str());
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("%zu frames, %.2f s%s\nDrag onto the Scene view to place it playing", animation.frames.size(), animation.totalDurationSeconds,
                                  animation.loop ? ", loops" : "");
            }
            BeginAssetDragSource(MakeAssetDrag(reference, first, name), name);
            ImGui::PopID();
        }
    }
}
} // namespace

void EditorUi::ActivateAsset(EditorState &state, const std::filesystem::path &file)
{
    switch (GetAssetKind(state, file))
    {
    case AssetKind::SCENE:
    case AssetKind::PREFAB:
        ui.pendingOpenPath = file;
        RunOrConfirm(state, PendingAction::OPEN_SCENE);
        break;
    case AssetKind::SCRIPT:
    case AssetKind::JSON:
        OpenInCodeEditor(state, file, 1);
        break;
    default:
        break;
    }
}

void EditorUi::DrawAssetFile(EditorState &state, const std::filesystem::path &file, const std::string &contentFilter)
{
    const AssetKind kind = GetAssetKind(state, file);
    const std::string reference = MakeAssetReference(state, file);
    const std::string name = file.filename().string();
    ImGui::PushID(file.string().c_str());
    ImGui::TextColored(GetAssetColor(kind), "%s", GetAssetTag(kind));
    ImGui::SameLine();
    Bool open = false;
    if (kind == AssetKind::ATLAS)
    {
        if (!contentFilter.empty())
        {
            ImGui::SetNextItemOpen(true, ImGuiCond_Always);
        }
        open = ImGui::TreeNodeEx("##atlas", ImGuiTreeNodeFlags_SpanAvailWidth | (ui.selectedAsset == file ? ImGuiTreeNodeFlags_Selected : 0), "%s", name.c_str());
    }
    else if (ImGui::Selectable(name.c_str(), ui.selectedAsset == file, ImGuiSelectableFlags_AllowDoubleClick))
    {
        ui.selectedAsset = file;
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        {
            ActivateAsset(state, file);
        }
    }
    if (ImGui::IsItemClicked())
    {
        ui.selectedAsset = file;
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
    {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted(reference.c_str());
        if (kind == AssetKind::IMAGE)
        {
            if (const auto *texture = GetTextureCache().Get(file, state.time))
            {
                const Float scale = std::min(1.0f, 192.0f / static_cast<Float>(std::max(texture->width, texture->height)));
                ImGui::Image(texture->id, ImVec2(static_cast<Float>(texture->width) * scale, static_cast<Float>(texture->height) * scale));
                ImGui::TextDisabled("%d x %d", texture->width, texture->height);
            }
        }
        else if (kind == AssetKind::SCENE)
        {
            ImGui::TextDisabled("Double-click to open");
        }
        else if (kind == AssetKind::PREFAB)
        {
            ImGui::TextDisabled("Drag onto the Scene view to place a copy; double-click to edit it");
        }
        else if (kind == AssetKind::SCRIPT || kind == AssetKind::JSON)
        {
            ImGui::TextDisabled("Double-click to open in the code editor");
        }
        ImGui::TextDisabled("Drag onto a property to use it; right-click to copy its path");
        ImGui::EndTooltip();
    }
    BeginAssetDragSource(MakeAssetDrag(reference), reference);
    if (ImGui::BeginPopupContextItem("##asset_context"))
    {
        if (ImGui::MenuItem("Copy path"))
        {
            ImGui::SetClipboardText(reference.c_str());
        }
        if (ImGui::MenuItem("Open", nullptr, false, kind == AssetKind::SCENE || kind == AssetKind::PREFAB || kind == AssetKind::SCRIPT || kind == AssetKind::JSON || kind == AssetKind::ATLAS))
        {
            if (kind == AssetKind::ATLAS)
            {
                OpenInCodeEditor(state, file, 1);
            }
            else
            {
                ActivateAsset(state, file);
            }
        }
        ImGui::EndPopup();
    }
    if (open)
    {
        DrawAtlasContents(state, file, reference, contentFilter);
        ImGui::TreePop();
    }
    ImGui::PopID();
}

void EditorUi::DrawAssetFolderMenu(const std::filesystem::path &folder)
{
    if (!ImGui::BeginPopupContextItem("##folder_context"))
    {
        return;
    }
    if (ImGui::MenuItem("Import File..."))
    {
        ui.importTarget = folder;
        ui.fileBrowserPurpose = FileBrowserPurpose::IMPORT_ASSET;
        const std::filesystem::path start = ui.lastImportSource.empty() ? host::GetWorkDirectory() : ui.lastImportSource;
        OpenFileBrowser(ui.fileBrowser, FileBrowserMode::OPEN_FILE, "Import into " + folder.filename().string(), start, "");
    }
    if (ImGui::MenuItem("Copy path"))
    {
        ImGui::SetClipboardText(folder.string().c_str());
    }
    ImGui::EndPopup();
}

void EditorUi::DrawAssetFolder(EditorState &state, const std::filesystem::path &folder, const Int32 depth)
{
    for (const auto &entry : ListFolder(folder))
    {
        if (entry.is_directory())
        {
            ImGui::PushID(entry.path().string().c_str());
            const Bool open = ImGui::TreeNodeEx("##folder", ImGuiTreeNodeFlags_SpanAvailWidth, "%s/", entry.path().filename().string().c_str());
            DrawAssetFolderMenu(entry.path());
            if (open)
            {
                if (depth < 12)
                {
                    DrawAssetFolder(state, entry.path(), depth + 1);
                }
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
        else
        {
            DrawAssetFile(state, entry.path());
        }
    }
}

void EditorUi::DrawAssetsPanel(EditorState &state)
{
    if (!ui.showAssets)
    {
        return;
    }
    DockNextToIfNew("Assets", "Log");
    if (!ImGui::Begin("Assets", &ui.showAssets))
    {
        ImGui::End();
        return;
    }
    const auto roots = GetAssetRoots(state);
    if (roots.empty())
    {
        ImGui::TextWrapped("Open a project (File > Open Project...) or save the scene to browse its files here.");
        ImGui::End();
        return;
    }
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##assets_filter", "Filter files, sprites and animations...", &ui.assetsFilter);
    ImGui::Separator();
    ImGui::BeginChild("##assets_tree");
    if (!ui.assetsFilter.empty())
    {
        size_t shown = 0;
        for (const auto &[label, folder] : roots)
        {
            std::error_code error;
            for (auto it = std::filesystem::recursive_directory_iterator(folder, std::filesystem::directory_options::skip_permission_denied, error);
                 it != std::filesystem::recursive_directory_iterator() && shown < MAX_FILTER_RESULTS; it.increment(error))
            {
                if (error)
                {
                    break;
                }
                if (!it->is_regular_file())
                {
                    continue;
                }
                if (ContainsCaseInsensitive(it->path().filename().string(), ui.assetsFilter))
                {
                    DrawAssetFile(state, it->path());
                    ++shown;
                }
                else if (GetAssetKind(state, it->path()) == AssetKind::ATLAS && AtlasHasMatch(state, it->path(), ui.assetsFilter))
                {
                    DrawAssetFile(state, it->path(), ui.assetsFilter);
                    ++shown;
                }
            }
        }
        if (shown == 0)
        {
            ImGui::TextDisabled("Nothing matches");
        }
    }
    else
    {
        for (const auto &[label, folder] : roots)
        {
            ImGui::PushID(label.c_str());
            const Bool open = ImGui::TreeNodeEx("##root", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth, "%s", label.c_str());
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("%s\nRight-click to import a file here", folder.string().c_str());
            }
            DrawAssetFolderMenu(folder);
            if (open)
            {
                DrawAssetFolder(state, folder, 0);
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    ImGui::End();
}
} // namespace editor
