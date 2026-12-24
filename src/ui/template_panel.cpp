#include "template_panel.h"
#include "panel_utils.h"
#include "ui_state.h"
#include "platform/host_platform.h"
#include "scene/editor_scene_utils.h"
#include "state/editor_state_utils.h"
#include "templates/component_template_utils.h"
#include "templates/field_type_utils.h"

#include "compiled/warning_off.h"
#include <algorithm>
#include <imgui.h>
#include <map>
#include <misc/cpp/imgui_stdlib.h>
#include <sstream>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
const ImVec4 WARNING_COLOR{1.0f, 0.75f, 0.3f, 1.0f};
const ImVec4 ERROR_COLOR{1.0f, 0.45f, 0.4f, 1.0f};
const ImVec4 NOTE_COLOR{0.6f, 0.75f, 1.0f, 1.0f};

std::string JoinLines(const std::vector<std::string> &lines)
{
    std::string text;
    for (const auto &line : lines)
    {
        text += line + "\n";
    }
    return text;
}

std::vector<std::string> SplitLines(const std::string &text)
{
    std::vector<std::string> lines;
    std::stringstream stream(text);
    std::string line;
    while (std::getline(stream, line))
    {
        line.erase(0, line.find_first_not_of(" \t\r"));
        line.erase(line.find_last_not_of(" \t\r") + 1);
        if (!line.empty())
        {
            lines.push_back(line);
        }
    }
    return lines;
}

void LoadDraft(EditorState &state, TemplateEditorState &editor, const std::string &name)
{
    editor.selectedName = name;
    editor.draft.reset();
    editor.draftIsNew = false;
    editor.draftModified = false;
    editor.error.clear();
    editor.loadedGeneration = state.registry.GetGeneration();
    if (const auto *component_template = state.registry.Find(name))
    {
        editor.draft = *component_template;
        editor.originalName = component_template->name;
        editor.includesText = JoinLines(component_template->includes);
    }
}

void RequestSelection(EditorState &state, TemplateEditorState &editor, const std::string &name)
{
    if (editor.draftModified && name != editor.selectedName)
    {
        editor.pendingSelection = name;
        editor.requestDiscardPopup = true;
        return;
    }
    LoadDraft(state, editor, name);
}

size_t CountUsage(const EditorState &state, const std::string &name)
{
    size_t count = 0;
    for (const auto &[id, entity] : state.scene.entities)
    {
        count += FindComponent(entity, name) ? 1 : 0;
    }
    return count;
}

void RenameComponentInstances(EditorState &state, const std::string &old_name, const std::string &new_name)
{
    for (auto &[id, entity] : state.scene.entities)
    {
        for (auto &component : entity.components)
        {
            if (component.templateName == old_name)
            {
                component.templateName = new_name;
            }
        }
    }
}

void SaveDraft(EditorState &state, TemplateEditorState &editor)
{
    if (!editor.draft)
    {
        return;
    }
    ComponentTemplate finalized = *editor.draft;
    FinalizeComponentTemplate(finalized);
    if (!finalized.errors.empty())
    {
        editor.error = "Fix the errors before saving";
        return;
    }

    const std::filesystem::path directory = finalized.sourcePath.parent_path();
    const std::filesystem::path target = directory / (PascalToSnake(finalized.name) + ".json");
    std::error_code error_code;
    const Bool renaming_file = !editor.draftIsNew && target != finalized.sourcePath;
    if ((editor.draftIsNew || renaming_file) && std::filesystem::exists(target, error_code))
    {
        editor.error = "A file named " + target.filename().string() + " already exists in " + directory.string();
        return;
    }

    std::string error;
    if (!SaveComponentTemplate(finalized, target, error))
    {
        editor.error = error;
        return;
    }
    if (renaming_file)
    {
        std::filesystem::remove(finalized.sourcePath, error_code);
    }

    const Bool renamed = !editor.draftIsNew && editor.originalName != finalized.name;
    if (renamed && CountUsage(state, editor.originalName) > 0)
    {
        RecordUndo(state, "Rename component " + editor.originalName + " to " + finalized.name);
        RenameComponentInstances(state, editor.originalName, finalized.name);
    }
    if (!editor.draftIsNew && editor.originalName != finalized.name)
    {
        EDITOR_LOG(state, LogLevel::INFO, "Renamed template " + editor.originalName + " to " + finalized.name + " (" + target.filename().string() + ")");
    }

    EDITOR_LOG(state, LogLevel::INFO, "Saved template " + target.string());
    if (finalized.isEngineTemplate)
    {
        EDITOR_LOG(state, LogLevel::WARNING, "Engine template changed: rebuild projects that compile this component so evogen regenerates it");
    }
    ReloadTemplates(state);
    LoadDraft(state, editor, finalized.name);
}

void DrawTypeSelector(FieldTemplate &field, Bool &modified)
{
    ImGui::SetNextItemWidth(-ImGui::GetFrameHeight() - ImGui::GetStyle().ItemInnerSpacing.x);
    if (ImGui::InputText("##type", &field.typeName))
    {
        modified = true;
    }
    ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
    if (ImGui::ArrowButton("##type_menu", ImGuiDir_Down))
    {
        ImGui::OpenPopup("##type_popup");
    }
    if (ImGui::BeginPopup("##type_popup"))
    {
        for (const auto &type : GetFieldTypes())
        {
            if (type.isAlias && type.name != "ecs::EntityID")
            {
                continue;
            }
            if (ImGui::Selectable(type.name.c_str(), field.typeName == type.name))
            {
                field.typeName = type.name;
                modified = true;
            }
        }
        ImGui::EndPopup();
    }
}

void DrawTemplateList(EditorState &state, TemplateEditorState &editor)
{
    if (ImGui::Button("New Template"))
    {
        editor.requestNewPopup = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Reload"))
    {
        ReloadTemplates(state);
    }
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##template_filter", "Filter...", &editor.filter);

    std::map<std::string, std::vector<const ComponentTemplate *>> groups;
    for (const auto &component_template : state.registry.GetTemplates())
    {
        if (ContainsCaseInsensitive(component_template.name, editor.filter))
        {
            groups[GetTemplateDirectoryLabel(state.registry, component_template.sourceDirectory)].push_back(&component_template);
        }
    }

    if (ImGui::BeginChild("##template_list", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders))
    {
        if (editor.draftIsNew && editor.draft)
        {
            ImGui::SeparatorText("unsaved");
            ImGui::Selectable((editor.draft->name + " *").c_str(), true);
        }
        for (const auto &[group, templates] : groups)
        {
            ImGui::SeparatorText(group.c_str());
            for (const auto *component_template : templates)
            {
                std::string label = component_template->name;
                if (editor.selectedName == component_template->name && editor.draftModified)
                {
                    label += " *";
                }
                const Bool selected = !editor.draftIsNew && editor.selectedName == component_template->name;
                if (ImGui::Selectable(label.c_str(), selected))
                {
                    RequestSelection(state, editor, component_template->name);
                }
                if (!component_template->errors.empty() || !component_template->warnings.empty())
                {
                    ImGui::SameLine();
                    ImGui::TextColored(component_template->errors.empty() ? WARNING_COLOR : ERROR_COLOR, "(!)");
                }
            }
        }
        for (const auto &load_error : state.registry.GetLoadErrors())
        {
            ImGui::TextColored(ERROR_COLOR, "%s", load_error.path.filename().string().c_str());
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("%s\n%s", load_error.path.string().c_str(), load_error.message.c_str());
            }
        }
    }
    ImGui::EndChild();
}

void DrawPropertiesTable(TemplateEditorState &editor, const ComponentTemplate &finalized)
{
    ComponentTemplate &draft = *editor.draft;
    const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp;
    if (!ImGui::BeginTable("##properties", 7, flags))
    {
        return;
    }
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1.2f);
    ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthStretch, 1.4f);
    ImGui::TableSetupColumn("Array", ImGuiTableColumnFlags_WidthFixed, 70.0f);
    ImGui::TableSetupColumn("Default", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn("Hidden", ImGuiTableColumnFlags_WidthFixed, 50.0f);
    ImGui::TableSetupColumn("Offset / Size", ImGuiTableColumnFlags_WidthFixed, 90.0f);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 24.0f);
    ImGui::TableHeadersRow();

    Int32 remove_index = -1;
    for (size_t index = 0; index < draft.fields.size(); ++index)
    {
        FieldTemplate &field = draft.fields[index];
        ImGui::PushID(static_cast<Int32>(index));
        ImGui::TableNextRow();

        ImGui::TableSetColumnIndex(0);
        ImGui::SetNextItemWidth(-FLT_MIN);
        editor.draftModified |= ImGui::InputText("##name", &field.name, ImGuiInputTextFlags_CharsNoBlank);

        ImGui::TableSetColumnIndex(1);
        DrawTypeSelector(field, editor.draftModified);

        ImGui::TableSetColumnIndex(2);
        Int32 array_count = static_cast<Int32>(field.arrayCount);
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputInt("##array", &array_count, 0, 0))
        {
            field.arrayCount = static_cast<UInt32>(std::max(1, array_count));
            editor.draftModified = true;
        }

        ImGui::TableSetColumnIndex(3);
        ImGui::SetNextItemWidth(-FLT_MIN);
        editor.draftModified |= ImGui::InputTextWithHint("##default", "{}", &field.defaultValue);

        ImGui::TableSetColumnIndex(4);
        Bool hidden = field.hasEditorVisible && !field.editorVisible;
        if (ImGui::Checkbox("##hidden", &hidden))
        {
            field.hasEditorVisible = hidden || field.source.contains("editorvisible");
            field.editorVisible = !hidden;
            editor.draftModified = true;
        }
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("Writes \"editorvisible\": \"false\" so the inspector hides this property");
        }

        ImGui::TableSetColumnIndex(5);
        if (const auto *layout = FindField(finalized, field.name))
        {
            if (layout->type.kind == FieldKind::OPAQUE)
            {
                ImGui::TextDisabled("runtime");
            }
            else
            {
                ImGui::Text("%u / %u", layout->offset, layout->size);
            }
        }

        ImGui::TableSetColumnIndex(6);
        if (ImGui::SmallButton("x"))
        {
            remove_index = static_cast<Int32>(index);
        }
        ImGui::PopID();
    }
    ImGui::EndTable();

    if (remove_index >= 0)
    {
        draft.fields.erase(draft.fields.begin() + remove_index);
        editor.draftModified = true;
    }
    if (ImGui::Button("+ Property"))
    {
        FieldTemplate field;
        std::string name = "property";
        for (UInt32 suffix = 1; FindField(draft, name); ++suffix)
        {
            name = "property" + std::to_string(suffix);
        }
        field.name = name;
        field.typeName = "Float";
        draft.fields.push_back(field);
        editor.draftModified = true;
    }
}

void DrawDraftEditor(EditorState &state, TemplateEditorState &editor)
{
    if (!editor.draft)
    {
        ImGui::TextDisabled("Select a template on the left, or create a new one.");
        return;
    }
    ComponentTemplate &draft = *editor.draft;
    ComponentTemplate finalized = draft;
    FinalizeComponentTemplate(finalized);

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Name");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(260.0f);
    editor.draftModified |= ImGui::InputText("##template_name", &draft.name, ImGuiInputTextFlags_CharsNoBlank);
    ImGui::SameLine();
    ImGui::TextDisabled("%s", (PascalToSnake(draft.name) + ".json").c_str());

    ImGui::TextDisabled("%s", draft.sourcePath.string().c_str());
    ImGui::TextDisabled("%u bytes, align %u, used by %zu entit%s in this scene", finalized.size, finalized.alignment,
                        CountUsage(state, editor.originalName), CountUsage(state, editor.originalName) == 1 ? "y" : "ies");
    if (draft.isEngineTemplate)
    {
        ImGui::TextColored(NOTE_COLOR, "Engine template: changes apply to every project; compiled code picks them up after a CMake rebuild.");
    }

    ImGui::Spacing();
    DrawPropertiesTable(editor, finalized);

    ImGui::Spacing();
    ImGui::TextUnformatted("Includes (one per line)");
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputTextMultiline("##includes", &editor.includesText, ImVec2(0.0f, ImGui::GetTextLineHeight() * 4.5f)))
    {
        draft.includes = SplitLines(editor.includesText);
        editor.draftModified = true;
    }
    const auto missing_includes = GetMissingIncludes(draft);
    if (!missing_includes.empty())
    {
        std::string text = "Missing for compilation: ";
        for (const auto &include : missing_includes)
        {
            text += include + "  ";
        }
        ImGui::TextColored(WARNING_COLOR, "%s", text.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Add"))
        {
            draft.includes.insert(draft.includes.end(), missing_includes.begin(), missing_includes.end());
            editor.includesText = JoinLines(draft.includes);
            editor.draftModified = true;
        }
    }

    for (const auto &error : finalized.errors)
    {
        ImGui::TextColored(ERROR_COLOR, "Error: %s", error.c_str());
    }
    for (const auto &warning : finalized.warnings)
    {
        ImGui::TextColored(WARNING_COLOR, "Warning: %s", warning.c_str());
    }
    if (!editor.error.empty())
    {
        ImGui::TextColored(ERROR_COLOR, "%s", editor.error.c_str());
    }

    ImGui::Spacing();
    ImGui::BeginDisabled(!finalized.errors.empty() || (!editor.draftModified && !editor.draftIsNew));
    if (ImGui::Button(editor.draftIsNew ? "Create" : "Save"))
    {
        SaveDraft(state, editor);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!editor.draftModified);
    if (ImGui::Button(editor.draftIsNew ? "Discard" : "Revert"))
    {
        if (editor.draftIsNew)
        {
            editor.draft.reset();
            editor.draftIsNew = false;
            editor.draftModified = false;
            editor.selectedName.clear();
        }
        else
        {
            LoadDraft(state, editor, editor.selectedName);
        }
    }
    ImGui::EndDisabled();
    if (!editor.draftIsNew)
    {
        ImGui::SameLine();
        if (ImGui::Button("Delete..."))
        {
            editor.requestDeletePopup = true;
        }
    }

    if (ImGui::CollapsingHeader("Generated struct (evogen layout)"))
    {
        const std::string preview = GenerateStructPreview(finalized);
        ImGui::InputTextMultiline("##preview", const_cast<char *>(preview.c_str()), preview.size() + 1,
                                  ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * (4.0f + static_cast<Float>(finalized.fields.size()))),
                                  ImGuiInputTextFlags_ReadOnly);
    }
}

void DrawNewTemplatePopup(EditorState &state, TemplateEditorState &editor)
{
    if (editor.requestNewPopup)
    {
        editor.requestNewPopup = false;
        editor.newTemplateName = "NewComponent";
        editor.newTemplateDirectory = GetDefaultNewTemplateDirectory(state);
        editor.error.clear();
        ImGui::OpenPopup("New Component Template");
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("New Component Template", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        return;
    }
    ImGui::SetNextItemWidth(320.0f);
    ImGui::InputText("Name", &editor.newTemplateName, ImGuiInputTextFlags_CharsNoBlank);

    const std::string preview_label = editor.newTemplateDirectory.string();
    ImGui::SetNextItemWidth(320.0f);
    if (ImGui::BeginCombo("Folder", preview_label.c_str()))
    {
        for (const auto &directory : state.registry.GetDirectories())
        {
            const std::string label = GetTemplateDirectoryLabel(directory) + "  (" + directory.path.string() + ")";
            if (ImGui::Selectable(label.c_str(), editor.newTemplateDirectory == directory.path))
            {
                editor.newTemplateDirectory = directory.path;
            }
        }
        const auto local = host::GetWorkDirectory() / "templates";
        if (ImGui::Selectable(("new folder: " + local.string()).c_str()))
        {
            editor.newTemplateDirectory = local;
        }
        ImGui::EndCombo();
    }

    const std::string file_name = PascalToSnake(editor.newTemplateName) + ".json";
    const std::filesystem::path target = editor.newTemplateDirectory / file_name;
    std::error_code error_code;
    std::string problem;
    if (!IsValidIdentifier(editor.newTemplateName))
    {
        problem = "Name must be a valid C++ identifier (PascalCase recommended)";
    }
    else if (SnakeToPascal(PascalToSnake(editor.newTemplateName)) != editor.newTemplateName)
    {
        problem = "Name does not round-trip through the snake_case file name; use PascalCase";
    }
    else if (std::filesystem::exists(target, error_code))
    {
        problem = "File already exists: " + target.string();
    }
    ImGui::TextDisabled("File: %s", target.string().c_str());
    if (state.registry.Find(editor.newTemplateName) && problem.empty())
    {
        ImGui::TextColored(WARNING_COLOR, "A template with this name exists; folders later in the list override earlier ones.");
    }
    if (!problem.empty())
    {
        ImGui::TextColored(ERROR_COLOR, "%s", problem.c_str());
    }

    ImGui::BeginDisabled(!problem.empty());
    if (ImGui::Button("Create", ImVec2(120.0f, 0.0f)))
    {
        ComponentTemplate component_template;
        component_template.name = editor.newTemplateName;
        component_template.sourcePath = target;
        component_template.sourceDirectory = editor.newTemplateDirectory;
        component_template.includes = {"platform/types.h"};
        component_template.isEngineTemplate = std::any_of(
            state.registry.GetDirectories().begin(), state.registry.GetDirectories().end(),
            [&editor](const TemplateDirectory &directory) { return directory.isEngine && directory.path == editor.newTemplateDirectory; }
        );
        editor.draft = component_template;
        editor.draftIsNew = true;
        editor.draftModified = true;
        editor.originalName = component_template.name;
        editor.selectedName = component_template.name;
        editor.includesText = JoinLines(component_template.includes);

        const Bool known = std::any_of(
            state.registry.GetDirectories().begin(), state.registry.GetDirectories().end(),
            [&editor](const TemplateDirectory &directory) { return directory.path == editor.newTemplateDirectory; }
        );
        if (!known)
        {
            state.settings.projectTemplateDirectories.push_back(editor.newTemplateDirectory);
            state.registry.AddDirectory(editor.newTemplateDirectory, false);
            SaveSettings(state);
            EDITOR_LOG(state, LogLevel::INFO, "Added template folder " + editor.newTemplateDirectory.string());
        }
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(120.0f, 0.0f)))
    {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void DrawConfirmPopups(EditorState &state, TemplateEditorState &editor)
{
    if (editor.requestDeletePopup)
    {
        editor.requestDeletePopup = false;
        ImGui::OpenPopup("Delete Template?");
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Delete Template?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        if (editor.draft)
        {
            ImGui::Text("Delete %s?", editor.draft->sourcePath.string().c_str());
            const size_t usage = CountUsage(state, editor.originalName);
            if (usage > 0)
            {
                ImGui::TextColored(WARNING_COLOR, "%zu entities use it; their values are kept as a missing-template component.", usage);
            }
        }
        if (ImGui::Button("Delete", ImVec2(120.0f, 0.0f)) && editor.draft)
        {
            std::error_code error_code;
            if (std::filesystem::remove(editor.draft->sourcePath, error_code))
            {
                EDITOR_LOG(state, LogLevel::INFO, "Deleted template " + editor.draft->sourcePath.string());
                editor.draft.reset();
                editor.selectedName.clear();
                editor.draftModified = false;
                ReloadTemplates(state);
            }
            else
            {
                EDITOR_LOG(state, LogLevel::ERROR, "Could not delete template: " + error_code.message());
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120.0f, 0.0f)))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (editor.requestDiscardPopup)
    {
        editor.requestDiscardPopup = false;
        ImGui::OpenPopup("Discard Template Changes?");
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Discard Template Changes?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::Text("Discard unsaved changes to %s?", editor.draft ? editor.draft->name.c_str() : "");
        if (ImGui::Button("Discard", ImVec2(120.0f, 0.0f)))
        {
            LoadDraft(state, editor, editor.pendingSelection);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Keep Editing", ImVec2(120.0f, 0.0f)))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}
} // namespace

void DrawTemplatePanel(EditorState &state, UiState &ui)
{
    TemplateEditorState &editor = ui.templateEditor;
    if (!state.focusTemplateName.empty())
    {
        ui.showTemplates = true;
        RequestSelection(state, editor, state.focusTemplateName);
        state.focusTemplateName.clear();
        ImGui::SetWindowFocus("Component Templates");
    }
    if (!editor.draftModified && !editor.draftIsNew && editor.loadedGeneration != state.registry.GetGeneration() && !editor.selectedName.empty())
    {
        LoadDraft(state, editor, editor.selectedName);
    }
    if (!ui.showTemplates)
    {
        return;
    }
    if (!ImGui::Begin("Component Templates", &ui.showTemplates))
    {
        ImGui::End();
        return;
    }
    if (ImGui::BeginTable("##template_layout", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV))
    {
        ImGui::TableSetupColumn("list", ImGuiTableColumnFlags_WidthFixed, 240.0f);
        ImGui::TableSetupColumn("editor", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        DrawTemplateList(state, editor);
        ImGui::TableSetColumnIndex(1);
        if (ImGui::BeginChild("##draft_editor"))
        {
            DrawDraftEditor(state, editor);
        }
        ImGui::EndChild();
        ImGui::EndTable();
    }
    DrawNewTemplatePopup(state, editor);
    DrawConfirmPopups(state, editor);
    ImGui::End();
}
} // namespace editor
