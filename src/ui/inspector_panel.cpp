#include "inspector_panel.h"
#include "field_widgets.h"
#include "panel_utils.h"
#include "ui_state.h"
#include "scene/editor_scene_utils.h"
#include "scene/scene_serializer.h"
#include "state/editor_state_utils.h"

#include "compiled/warning_off.h"
#include <imgui.h>
#include <map>
#include <misc/cpp/imgui_stdlib.h>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
const ImVec4 WARNING_COLOR{1.0f, 0.75f, 0.3f, 1.0f};
const ImVec4 ERROR_COLOR{1.0f, 0.45f, 0.4f, 1.0f};

void DrawAddComponentPopup(EditorState &state, UiState &ui, EditorEntity &entity)
{
    if (!ImGui::BeginPopup("AddComponentPopup"))
    {
        return;
    }
    if (ImGui::IsWindowAppearing())
    {
        ui.addComponentFilter.clear();
        ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(280.0f);
    const Bool submitted = ImGui::InputTextWithHint("##filter", "Search templates...", &ui.addComponentFilter, ImGuiInputTextFlags_EnterReturnsTrue);

    std::map<std::string, std::vector<const ComponentTemplate *>> groups;
    for (const auto &component_template : state.registry.GetTemplates())
    {
        if (FindComponent(entity, component_template.name) || !ContainsCaseInsensitive(component_template.name, ui.addComponentFilter))
        {
            continue;
        }
        groups[GetTemplateDirectoryLabel(state.registry, component_template.sourceDirectory)].push_back(&component_template);
    }

    const ComponentTemplate *chosen = nullptr;
    if (ImGui::BeginChild("##templates", ImVec2(280.0f, 320.0f)))
    {
        for (const auto &[group, templates] : groups)
        {
            ImGui::SeparatorText(group.c_str());
            for (const auto *component_template : templates)
            {
                if (submitted && !chosen)
                {
                    chosen = component_template;
                }
                if (ImGui::Selectable(component_template->name.c_str()))
                {
                    chosen = component_template;
                }
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
                {
                    ImGui::SetTooltip(
                        "%zu properties, %u bytes\n%s", component_template->fields.size(),
                        component_template->size, component_template->sourcePath.string().c_str()
                    );
                }
            }
        }
        if (groups.empty())
        {
            ImGui::TextDisabled("No matching templates");
        }
    }
    ImGui::EndChild();

    if (chosen)
    {
        RecordUndo(state, "Add " + chosen->name);
        AddComponent(entity, *chosen);
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void DrawOrphanedValues(EditorState &state, ComponentInstance &component)
{
    if (!component.orphanedValues.is_object() || component.orphanedValues.empty())
    {
        return;
    }
    ImGui::PushStyleColor(ImGuiCol_Text, WARNING_COLOR);
    const Bool open = ImGui::TreeNode("##orphaned", "%zu value(s) without a matching property", component.orphanedValues.size());
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("These values come from the scene file but the template no longer has\nthese properties (or the value type changed). They are kept on save.");
    }
    if (!open)
    {
        return;
    }
    for (const auto &[key, value] : component.orphanedValues.items())
    {
        ImGui::BulletText("%s = %s", key.c_str(), value.dump().c_str());
    }
    if (!component.templateMissing && ImGui::SmallButton("Discard orphaned values"))
    {
        RecordUndo(state, "Discard orphaned values");
        component.orphanedValues = nlohmann::json::object();
    }
    ImGui::TreePop();
}

Bool DrawComponentHeaderMenu(EditorState &state, UiState &ui, EditorEntity &entity, ComponentInstance &component, const ComponentTemplate *component_template)
{
    Bool removed = false;
    if (!ImGui::BeginPopupContextItem("##component_context"))
    {
        return false;
    }
    if (component_template && ImGui::MenuItem("Reset to defaults"))
    {
        RecordUndo(state, "Reset " + component.templateName);
        ResetComponent(component, *component_template);
    }
    if (ImGui::MenuItem("Copy as JSON"))
    {
        ImGui::SetClipboardText(ComponentToJson(component, state.registry).dump(2).c_str());
    }
    if (component_template && ImGui::MenuItem("Paste values from JSON"))
    {
        try
        {
            const Char *clipboard = ImGui::GetClipboardText();
            const auto values = nlohmann::json::parse(clipboard ? clipboard : "");
            std::vector<std::string> warnings;
            auto pasted = ComponentFromJson(component.templateName, values, state.registry, warnings);
            RecordUndo(state, "Paste " + component.templateName);
            component = std::move(pasted);
            for (const auto &warning : warnings)
            {
                Log(state, LogLevel::WARNING, warning);
            }
        }
        catch (const std::exception &)
        {
            Log(state, LogLevel::WARNING, "Clipboard does not contain a JSON object");
        }
    }
    if (component_template && ImGui::MenuItem("Open template"))
    {
        ui.showTemplates = true;
        state.focusTemplateName = component.templateName;
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Remove component"))
    {
        RecordUndo(state, "Remove " + component.templateName);
        RemoveComponent(entity, component.templateName);
        removed = true;
    }
    ImGui::EndPopup();
    return removed;
}
} // namespace

void DrawInspectorPanel(EditorState &state, UiState &ui)
{
    if (!ui.showInspector)
    {
        return;
    }
    if (!ImGui::Begin("Inspector", &ui.showInspector))
    {
        ImGui::End();
        return;
    }

    EditorEntity *entity = FindEntity(state.scene, state.selection);
    if (!entity)
    {
        ImGui::TextDisabled("Select an entity in the Hierarchy or Scene view.");
        ImGui::End();
        return;
    }

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Name");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-90.0f);
    std::string name = entity->name;
    if (ImGui::InputText("##entity_name", &name))
    {
        if (!state.history.pendingEdit)
        {
            BeginContinuousEdit(state, "Rename entity");
        }
        entity->name = name;
        MarkDirty(state);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("#%llu", static_cast<unsigned long long>(entity->id));
    if (const auto *parent = FindEntity(state.scene, entity->parent))
    {
        ImGui::TextDisabled("Child of %s", parent->name.c_str());
    }
    ImGui::Checkbox("Show hidden fields", &ui.showHiddenFields);
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Show properties whose template sets \"editorvisible\": \"false\"");
    }
    ImGui::Separator();

    for (size_t index = 0; index < entity->components.size(); ++index)
    {
        ComponentInstance &component = entity->components[index];
        const ComponentTemplate *component_template = component.templateMissing ? nullptr : state.registry.Find(component.templateName);
        ImGui::PushID(component.templateName.c_str());

        Bool keep = true;
        std::string header = component.templateName;
        if (!component_template)
        {
            header += "  (template missing)";
        }
        ImGui::SetNextItemOpen(true, ImGuiCond_Once);
        const Bool open = ImGui::CollapsingHeader(header.c_str(), &keep, ImGuiTreeNodeFlags_AllowOverlap);
        Bool removed = DrawComponentHeaderMenu(state, ui, *entity, component, component_template);
        if (!keep && !removed)
        {
            RecordUndo(state, "Remove " + component.templateName);
            RemoveComponent(*entity, component.templateName);
            removed = true;
        }
        if (removed)
        {
            ImGui::PopID();
            break;
        }
        if (open)
        {
            ImGui::Indent(4.0f);
            if (!component_template)
            {
                ImGui::TextColored(ERROR_COLOR, "No template named '%s' is loaded.", component.templateName.c_str());
                ImGui::TextWrapped("Its values are preserved and written back on save. Add the template's folder in Settings to edit it.");
            }
            else
            {
                if (component_template->fields.empty())
                {
                    ImGui::TextDisabled("Tag component (no properties)");
                }
                else
                {
                    DrawComponentFields(state, ui, *component_template, component, entity->id);
                }
            }
            DrawOrphanedValues(state, component);
            ImGui::Unindent(4.0f);
            ImGui::Spacing();
        }
        ImGui::PopID();
    }

    ImGui::Spacing();
    const Float button_width = 200.0f;
    ImGui::SetCursorPosX(std::max(0.0f, (ImGui::GetContentRegionAvail().x - button_width) * 0.5f));
    if (ImGui::Button("Add Component", ImVec2(button_width, 0.0f)))
    {
        ImGui::OpenPopup("AddComponentPopup");
    }
    DrawAddComponentPopup(state, ui, *entity);
    ImGui::End();
}
} // namespace editor
