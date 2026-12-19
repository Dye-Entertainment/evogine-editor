#include "hierarchy_panel.h"
#include "asset_utils.h"
#include "panel_utils.h"
#include "ui_state.h"
#include "scene/editor_scene_utils.h"
#include "scene/transform_utils.h"
#include "state/editor_state_utils.h"

#include "compiled/warning_off.h"
#include <algorithm>
#include <cstring>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
constexpr const Char *ENTITY_PAYLOAD = "EDITOR_ENTITY";

struct HierarchyAction
{
    EntityId moveEntity{NO_ENTITY};
    EntityId moveParent{NO_ENTITY};
    Int64 moveIndex{-1};
    Bool hasMove{false};
    EntityId createChildOf{NO_ENTITY};
    Bool createChild{false};
    EntityId deleteEntity{NO_ENTITY};
    EntityId duplicateEntity{NO_ENTITY};
};

// A click selects the entity alone; Ctrl+click adds it to or removes it from the selection
void ClickSelect(EditorState &state, const EntityId id)
{
    if (ImGui::GetIO().KeyCtrl)
    {
        ToggleSelected(state, id);
    }
    else
    {
        Select(state, id);
    }
}

void DrawEntityContextMenu(EditorState &state, UiState &ui, const EditorEntity &entity, HierarchyAction &action)
{
    if (!ImGui::BeginPopupContextItem("##entity_context"))
    {
        return;
    }
    if (!IsSelected(state, entity.id))
    {
        Select(state, entity.id);
    }
    if (ImGui::MenuItem("Create Child"))
    {
        action.createChild = true;
        action.createChildOf = entity.id;
    }
    if (ImGui::MenuItem("Duplicate", "Ctrl+D"))
    {
        action.duplicateEntity = entity.id;
    }
    if (ImGui::MenuItem("Rename", "F2"))
    {
        BeginRename(state, ui, entity.id);
    }
    if (ImGui::MenuItem("Save as Prefab"))
    {
        SaveAsPrefab(state, entity.id);
    }
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Writes this entity and its children to a .prefab.json in the prefabs folder.\nDrag it from the Assets panel into scenes, or spawn it from scripts (Prefab.spawn).");
    }
    ImGui::Separator();
    const auto &siblings = GetSiblingList(state.scene, entity.parent);
    const auto position = std::find(siblings.begin(), siblings.end(), entity.id) - siblings.begin();
    if (ImGui::MenuItem("Move Up", nullptr, false, position > 0))
    {
        action = HierarchyAction{entity.id, entity.parent, position - 1, true};
    }
    if (ImGui::MenuItem("Move Down", nullptr, false, position + 1 < static_cast<Int64>(siblings.size())))
    {
        action = HierarchyAction{entity.id, entity.parent, position + 2, true};
    }
    if (ImGui::MenuItem("Unparent", nullptr, false, entity.parent != NO_ENTITY))
    {
        action = HierarchyAction{entity.id, NO_ENTITY, -1, true};
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Delete", "Del"))
    {
        action.deleteEntity = entity.id;
    }
    ImGui::EndPopup();
}

void AcceptEntityDrop(const EntityId parent, const Int64 index, HierarchyAction &action)
{
    if (!ImGui::BeginDragDropTarget())
    {
        return;
    }
    if (const ImGuiPayload *payload = ImGui::AcceptDragDropPayload(ENTITY_PAYLOAD))
    {
        EntityId dragged = NO_ENTITY;
        std::memcpy(&dragged, payload->Data, sizeof(dragged));
        action = HierarchyAction{dragged, parent, index, true};
    }
    ImGui::EndDragDropTarget();
}

void DrawEntityLabelExtras(const EditorState &state, const EditorEntity &entity)
{
    if (entity.components.empty())
    {
        return;
    }
    ImGui::SameLine();
    const Bool missing = std::any_of(
        entity.components.begin(), entity.components.end(),
        [](const ComponentInstance &component) { return component.templateMissing; }
    );
    if (missing)
    {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "(!)");
        return;
    }
    ImGui::TextDisabled("%zu", entity.components.size());
    (void)state;
}

void DrawEntityNode(EditorState &state, UiState &ui, const EntityId id, HierarchyAction &action)
{
    const EditorEntity *entity = FindEntity(state.scene, id);
    if (!entity)
    {
        return;
    }
    ImGui::PushID(static_cast<Int32>(id));

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick |
                               ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DefaultOpen |
                               ImGuiTreeNodeFlags_FramePadding;
    if (entity->children.empty())
    {
        flags |= ImGuiTreeNodeFlags_Leaf;
    }
    if (IsSelected(state, id))
    {
        flags |= ImGuiTreeNodeFlags_Selected;
    }
    if (ui.scrollToEntity == id)
    {
        ImGui::SetScrollHereY();
        ui.scrollToEntity = NO_ENTITY;
    }

    if (ui.renamingEntity == id)
    {
        if (ui.focusRename)
        {
            ImGui::SetKeyboardFocusHere();
            ui.focusRename = false;
        }
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputText("##rename", &ui.renameBuffer, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll))
        {
            if (!ui.renameBuffer.empty() && ui.renameBuffer != entity->name)
            {
                RecordUndo(state, "Rename entity");
                FindEntity(state.scene, id)->name = ui.renameBuffer;
            }
            ui.renamingEntity = NO_ENTITY;
        }
        else if (ImGui::IsItemDeactivated() || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            ui.renamingEntity = NO_ENTITY;
        }
        if (!entity->children.empty())
        {
            ImGui::Indent();
            for (const auto child : entity->children)
            {
                DrawEntityNode(state, ui, child, action);
            }
            ImGui::Unindent();
        }
        ImGui::PopID();
        return;
    }

    const Bool open = ImGui::TreeNodeEx("##node", flags, "%s", entity->name.empty() ? "<unnamed>" : entity->name.c_str());
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
    {
        ClickSelect(state, id);
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && entity->children.empty())
    {
        BeginRename(state, ui, id);
    }
    if (ImGui::BeginDragDropSource())
    {
        ImGui::SetDragDropPayload(ENTITY_PAYLOAD, &id, sizeof(id));
        ImGui::Text("%s", entity->name.c_str());
        ImGui::EndDragDropSource();
    }
    AcceptEntityDrop(id, -1, action);
    DrawEntityContextMenu(state, ui, *entity, action);
    DrawEntityLabelExtras(state, *entity);

    if (open)
    {
        const auto children = entity->children;
        for (const auto child : children)
        {
            DrawEntityNode(state, ui, child, action);
        }
        ImGui::TreePop();
    }
    ImGui::PopID();
}

void ApplyAction(EditorState &state, UiState &ui, const HierarchyAction &action)
{
    if (action.hasMove)
    {
        const auto *entity = FindEntity(state.scene, action.moveEntity);
        if (entity && action.moveEntity != action.moveParent && !IsAncestor(state.scene, action.moveEntity, action.moveParent))
        {
            RecordUndo(state, "Move entity");
            Reparent(state.scene, action.moveEntity, action.moveParent, action.moveIndex);
        }
    }
    if (action.createChild)
    {
        Select(state, CreateEntityWithDefaults(state, action.createChildOf));
        BeginRename(state, ui, state.selection);
    }
    if (action.duplicateEntity != NO_ENTITY)
    {
        if (!IsSelected(state, action.duplicateEntity))
        {
            Select(state, action.duplicateEntity);
        }
        DuplicateSelectedEntity(state);
    }
    if (action.deleteEntity != NO_ENTITY)
    {
        if (!IsSelected(state, action.deleteEntity))
        {
            Select(state, action.deleteEntity);
        }
        DeleteSelectedEntity(state);
    }
}
} // namespace

EntityId CreateEntityWithDefaults(EditorState &state, const EntityId parent)
{
    RecordUndo(state, "Create entity");
    const EntityId id = CreateEntity(state.scene, MakeUniqueName(state.scene, "Entity", parent), parent);
    if (const auto *transform = state.registry.Find(TRANSFORM_COMPONENT_NAME))
    {
        AddComponent(*FindEntity(state.scene, id), *transform);
    }
    return id;
}

void DeleteSelectedEntity(EditorState &state)
{
    const auto roots = GetSelectedRoots(state);
    if (roots.empty())
    {
        return;
    }
    const auto *primary = FindEntity(state.scene, roots.front());
    RecordUndo(state, roots.size() == 1 ? "Delete " + primary->name : "Delete " + std::to_string(roots.size()) + " entities");
    EntityId parent = primary->parent;
    for (const auto id : roots)
    {
        DestroyEntity(state.scene, id);
    }
    Select(state, FindEntity(state.scene, parent) ? parent : NO_ENTITY);
}

void DuplicateSelectedEntity(EditorState &state)
{
    const auto roots = GetSelectedRoots(state);
    if (roots.empty())
    {
        return;
    }
    RecordUndo(state, roots.size() == 1 ? "Duplicate entity" : "Duplicate " + std::to_string(roots.size()) + " entities");
    std::vector<EntityId> copies;
    for (const auto id : roots)
    {
        copies.push_back(DuplicateEntity(state.scene, id));
    }
    Select(state, copies.front());
    state.extraSelection.assign(copies.begin() + 1, copies.end());
}

void BeginRename(EditorState &state, UiState &ui, const EntityId id)
{
    if (const auto *entity = FindEntity(state.scene, id))
    {
        ui.renamingEntity = id;
        ui.renameBuffer = entity->name;
        ui.focusRename = true;
    }
}

void DrawHierarchyPanel(EditorState &state, UiState &ui)
{
    if (!ui.showHierarchy)
    {
        return;
    }
    if (!ImGui::Begin("Hierarchy", &ui.showHierarchy))
    {
        ImGui::End();
        return;
    }

    if (ImGui::Button("+ Entity"))
    {
        Select(state, CreateEntityWithDefaults(state, NO_ENTITY));
        ui.scrollToEntity = state.selection;
        BeginRename(state, ui, state.selection);
    }
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Create a root entity with a Transform (Ctrl+Shift+N)");
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##filter", "Filter...", &ui.hierarchyFilter);
    ImGui::Separator();

    HierarchyAction action;
    if (ImGui::BeginChild("##tree"))
    {
        if (!ui.hierarchyFilter.empty())
        {
            for (const auto id : CollectPreOrder(state.scene))
            {
                const auto &entity = state.scene.entities.at(id);
                Bool matches = ContainsCaseInsensitive(entity.name, ui.hierarchyFilter);
                for (const auto &component : entity.components)
                {
                    matches |= ContainsCaseInsensitive(component.templateName, ui.hierarchyFilter);
                }
                if (!matches)
                {
                    continue;
                }
                ImGui::PushID(static_cast<Int32>(id));
                if (ImGui::Selectable(entity.name.c_str(), IsSelected(state, id)))
                {
                    ClickSelect(state, id);
                }
                DrawEntityContextMenu(state, ui, entity, action);
                ImGui::PopID();
            }
        }
        else
        {
            const auto roots = state.scene.roots;
            for (const auto root : roots)
            {
                DrawEntityNode(state, ui, root, action);
            }
            if (state.scene.roots.empty())
            {
                ImGui::TextDisabled("Empty scene. Use '+ Entity' to start.");
            }
        }

        const ImVec2 remaining = ImGui::GetContentRegionAvail();
        ImGui::InvisibleButton("##drop_root", ImVec2(std::max(remaining.x, 1.0f), std::max(remaining.y, 40.0f)));
        AcceptEntityDrop(NO_ENTITY, -1, action);
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
        {
            Select(state, NO_ENTITY);
        }
        if (ImGui::BeginPopupContextItem("##background_context"))
        {
            if (ImGui::MenuItem("Create Entity"))
            {
                action.createChild = true;
                action.createChildOf = NO_ENTITY;
            }
            ImGui::EndPopup();
        }
    }
    ImGui::EndChild();
    ApplyAction(state, ui, action);
    ImGui::End();
}
} // namespace editor
