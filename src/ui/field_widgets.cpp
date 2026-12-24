#include "field_widgets.h"
#include "asset_utils.h"
#include "ui_state.h"
#include "scene/editor_scene_utils.h"
#include "scene/scene_serializer.h"
#include "scene/transform_utils.h"
#include "state/editor_state_utils.h"
#include "templates/component_template_utils.h"
#include "templates/field_type_utils.h"
#include "resource/sprite_atlas_utils.h"

#include "compiled/warning_off.h"
#include <array>
#include <cstring>
#include <imgui.h>
#include <limits>
#include <misc/cpp/imgui_stdlib.h>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
// Integer properties that hold an engine enum, shown as a dropdown (value = index into names)
struct EnumHint
{
    const Char *component;
    const Char *field;
    std::vector<const Char *> names;
};

const std::vector<EnumHint> &GetEnumHints()
{
    static const std::vector<EnumHint> hints = {
        {"Sprite", "drawMode", {"Simple", "Sliced", "Tiled"}},
        {"Rigidbody", "bodyType", {"Static", "Dynamic", "Kinematic"}},
        {"Rigidbody2D", "type", {"Static", "Dynamic", "Kinematic"}},
        {"HingeJoint", "motorMode", {"Off", "Velocity", "Position"}},
        {"SliderJoint", "motorMode", {"Off", "Velocity", "Position"}},
        {"PostProcessing", "tonemapper", {"None", "AgX", "ACES"}},
        {"MeshPrimitive", "shape", {"Box", "Sphere", "Cylinder", "Capsule", "Plane", "Cone"}},
    };
    return hints;
}

Bool IsColorField(const FieldTemplate &field)
{
    if (field.arrayCount != 1 || field.type.scalarKind != FieldKind::FLOAT || (field.type.kind != FieldKind::FVEC3 && field.type.kind != FieldKind::FVEC4))
    {
        return false;
    }
    static const std::vector<std::string> names = {"color", "tint", "diffuse", "ambient", "specular", "emissive"};
    const std::string &name = field.name;
    const Bool ends_with_color = name.size() > 5 && name.compare(name.size() - 5, 5, "Color") == 0;
    return ends_with_color || std::find(names.begin(), names.end(), name) != names.end();
}

const std::vector<const Char *> *FindEnumNames(const std::string &component_name, const FieldTemplate &field)
{
    if (field.arrayCount != 1 || !IsIntegerKind(field.type.kind) || field.type.size > sizeof(Int64))
    {
        return nullptr;
    }
    for (const auto &hint : GetEnumHints())
    {
        if (component_name == hint.component && field.name == hint.field)
        {
            return &hint.names;
        }
    }
    return nullptr;
}

Bool DrawEnumCombo(const FieldTemplate &field, const std::vector<const Char *> &names, Byte *data)
{
    const UInt32 size = field.type.size;
    Int64 value = 0;
    if (IsSignedKind(field.type.kind))
    {
        std::array<Byte, sizeof(Int64)> bytes{};
        std::memcpy(bytes.data(), data, size);
        // Sign-extend from the field's width (little endian)
        if (size < sizeof(Int64) && (bytes[size - 1] & 0x80) != 0)
        {
            std::memset(bytes.data() + size, 0xFF, sizeof(Int64) - size);
        }
        std::memcpy(&value, bytes.data(), sizeof(Int64));
    }
    else
    {
        UInt64 unsigned_value = 0;
        std::memcpy(&unsigned_value, data, size);
        value = static_cast<Int64>(unsigned_value);
    }
    const Bool known = value >= 0 && value < static_cast<Int64>(names.size());
    const std::string preview = known ? names[static_cast<size_t>(value)] : std::to_string(value) + " (unknown)";
    Bool changed = false;
    if (ImGui::BeginCombo("##enum", preview.c_str()))
    {
        for (size_t index = 0; index < names.size(); ++index)
        {
            const Bool selected = known && static_cast<size_t>(value) == index;
            if (ImGui::Selectable(names[index], selected) && !selected)
            {
                const auto new_value = static_cast<Int64>(index);
                std::memcpy(data, &new_value, size);
                changed = true;
            }
            if (selected)
            {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}

ImGuiDataType ToImGuiDataType(const FieldKind kind)
{
    switch (kind)
    {
    case FieldKind::UINT8:
        return ImGuiDataType_U8;
    case FieldKind::UINT16:
        return ImGuiDataType_U16;
    case FieldKind::UINT32:
        return ImGuiDataType_U32;
    case FieldKind::UINT64:
        return ImGuiDataType_U64;
    case FieldKind::INT8:
    case FieldKind::CHAR:
        return ImGuiDataType_S8;
    case FieldKind::INT16:
        return ImGuiDataType_S16;
    case FieldKind::INT32:
        return ImGuiDataType_S32;
    case FieldKind::INT64:
        return ImGuiDataType_S64;
    case FieldKind::WCHAR:
        return sizeof(WChar) == 2 ? ImGuiDataType_U16 : ImGuiDataType_S32;
    case FieldKind::DOUBLE:
        return ImGuiDataType_Double;
    default:
        return ImGuiDataType_Float;
    }
}

Float DragSpeedFor(const FieldKind kind)
{
    return IsFloatingKind(kind) ? 0.01f : 0.2f;
}

std::string DescribeEntity(const EditorState &state, const EntityId id)
{
    if (id == NO_ENTITY)
    {
        return "None";
    }
    if (const auto *entity = FindEntity(state.scene, id))
    {
        return entity->name + "  #" + std::to_string(id);
    }
    if (id == std::numeric_limits<UInt64>::max())
    {
        return "INVALID_ENTITY_ID";
    }
    return "#" + std::to_string(id) + " (missing)";
}

Bool DrawEntityReference(EditorState &state, Byte *data, const EntityId self)
{
    EntityId value{};
    std::memcpy(&value, data, sizeof(value));
    Bool changed = false;
    const std::string preview = DescribeEntity(state, value);
    if (ImGui::BeginCombo("##entity", preview.c_str(), ImGuiComboFlags_HeightLarge))
    {
        if (ImGui::Selectable("None", value == NO_ENTITY))
        {
            value = NO_ENTITY;
            changed = true;
        }
        for (const auto id : CollectPreOrder(state.scene))
        {
            if (id == self)
            {
                continue;
            }
            const std::string label = DescribeEntity(state, id);
            if (ImGui::Selectable(label.c_str(), value == id))
            {
                value = id;
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload *payload = ImGui::AcceptDragDropPayload("EDITOR_ENTITY"))
        {
            std::memcpy(&value, payload->Data, sizeof(value));
            changed = true;
        }
        ImGui::EndDragDropTarget();
    }
    if (changed)
    {
        std::memcpy(data, &value, sizeof(value));
    }
    return changed;
}

Bool DrawQuaternion(UiState &ui, const std::string &raw_key, Byte *data)
{
    Quaternion quaternion;
    std::memcpy(&quaternion, data, sizeof(quaternion));
    if (ui.rawQuaternionFields.count(raw_key))
    {
        if (ImGui::DragScalarN("##quat", ImGuiDataType_Float, &quaternion.x, 4, 0.005f, nullptr, nullptr, "%.4f"))
        {
            std::memcpy(data, &quaternion, sizeof(quaternion));
            return true;
        }
        return false;
    }
    Vector3 euler = QuaternionToEulerDegrees(quaternion);
    if (ImGui::DragScalarN("##euler", ImGuiDataType_Float, &euler.x, 3, 0.5f, nullptr, nullptr, "%.2f deg"))
    {
        quaternion = EulerDegreesToQuaternion(euler);
        std::memcpy(data, &quaternion, sizeof(quaternion));
        return true;
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
    {
        ImGui::SetTooltip("x %.4f  y %.4f  z %.4f  w %.4f", quaternion.x, quaternion.y, quaternion.z, quaternion.w);
    }
    return false;
}

Bool SetText(const FieldTemplate &field, Byte *component_data, const std::string &text)
{
    if (field.type.kind != FieldKind::CHAR || field.arrayCount <= 1 || text.size() >= field.arrayCount)
    {
        return false;
    }
    Byte *data = component_data + field.offset;
    std::memset(data, 0, field.arrayCount);
    std::memcpy(data, text.data(), text.size());
    return true;
}

std::string GetText(const FieldTemplate &field, const Byte *component_data)
{
    const auto *text = reinterpret_cast<const Char *>(component_data + field.offset);
    return std::string(text, strnlen(text, field.arrayCount));
}

// The atlas a sprite or animation name refers to: the component's own 'atlas' property, else the
// entity's Sprite's
const PreviewSpriteAtlas *FindAtlasFor(
    const EditorState &state, const ComponentTemplate *component_template, const Byte *component_data, const EntityId entity_id
)
{
    std::string reference;
    if (const FieldTemplate *atlas_field = component_template ? FindField(*component_template, "atlas") : nullptr;
        atlas_field && atlas_field->type.kind == FieldKind::CHAR && atlas_field->arrayCount > 1)
    {
        reference = GetText(*atlas_field, component_data);
    }
    if (reference.empty())
    {
        const auto *entity = FindEntity(state.scene, entity_id);
        const auto *sprite_template = state.registry.Find("Sprite");
        const auto *sprite = entity ? FindComponent(*entity, "Sprite") : nullptr;
        if (sprite && sprite_template)
        {
            reference = ReadTextField(*sprite, *sprite_template, "atlas").value_or("");
        }
    }
    return reference.empty() ? nullptr : GetSpriteAtlasCache().Get(ResolveTexturePath(state, reference), state.time);
}

// A picker next to a Sprite's 'sprite' or a SpriteAnimator's 'animation': the atlas's sprites (with
// previews) or animations
Bool DrawAtlasPicker(EditorState &state, const FieldTemplate &field, Byte *component_data, const PreviewSpriteAtlas &atlas, const Bool animations)
{
    Bool changed = false;
    if (ImGui::Button("...##pick"))
    {
        ImGui::OpenPopup("##atlas_picker");
    }
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip(animations ? "Choose an animation of the atlas" : "Choose a sprite of the atlas");
    }
    ImGui::SetNextWindowSizeConstraints(ImVec2(240.0f, 60.0f), ImVec2(420.0f, 420.0f));
    if (ImGui::BeginPopup("##atlas_picker"))
    {
        const std::string current = GetText(field, component_data);
        if (animations)
        {
            if (ImGui::Selectable("(none)", current.empty()))
            {
                changed = SetText(field, component_data, "");
            }
            for (const auto &animation : atlas.atlas.animations)
            {
                const std::string &name = animation.name.empty() ? animation.key : animation.name;
                if (!animation.frames.empty())
                {
                    DrawAtlasSprite(state, atlas, animation.frames[0].spriteIndex, ImVec2(20.0f, 20.0f));
                    ImGui::SameLine();
                }
                if (ImGui::Selectable(name.c_str(), name == current))
                {
                    changed = SetText(field, component_data, name);
                }
            }
        }
        else
        {
            constexpr Float CELL = 44.0f;
            const Int32 columns = 8;
            for (size_t index = 0; index < atlas.atlas.sprites.size(); ++index)
            {
                const auto &sprite = atlas.atlas.sprites[index];
                const std::string &name = sprite.name.empty() ? sprite.id : sprite.name;
                if (index % columns != 0)
                {
                    ImGui::SameLine();
                }
                ImGui::PushID(static_cast<Int32>(index));
                const ImVec2 position = ImGui::GetCursorScreenPos();
                const Bool selected = name == current;
                ImGui::GetWindowDrawList()->AddRectFilled(
                    position, ImVec2(position.x + CELL, position.y + CELL), selected ? IM_COL32(70, 110, 170, 255) : IM_COL32(40, 40, 48, 255), 3.0f
                );
                if (ImGui::InvisibleButton("##sprite", ImVec2(CELL, CELL)))
                {
                    changed = SetText(field, component_data, name);
                    ImGui::CloseCurrentPopup();
                }
                if (ImGui::IsItemHovered())
                {
                    ImGui::SetTooltip("%s", name.c_str());
                }
                ImGui::SetCursorScreenPos(position);
                DrawAtlasSprite(state, atlas, static_cast<UInt32>(index), ImVec2(CELL, CELL));
                ImGui::PopID();
            }
        }
        ImGui::EndPopup();
    }
    return changed;
}

// Assets dragged from the Assets panel onto a text property: an atlas sprite sets a 'sprite' (and
// the component's atlas), an animation an 'animation', any file its path
Bool AcceptAssetDrop(const ComponentTemplate *component_template, const FieldTemplate &field, Byte *component_data)
{
    Bool changed = false;
    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload *payload = ImGui::AcceptDragDropPayload(ASSET_PAYLOAD))
        {
            AssetDrag drag;
            std::memcpy(&drag, payload->Data, std::min(sizeof(drag), static_cast<size_t>(payload->DataSize)));
            if (field.name == "animation" && drag.animation[0] != 0)
            {
                changed = SetText(field, component_data, drag.animation);
            }
            else if (field.name == "sprite" && drag.sprite[0] != 0)
            {
                changed = SetText(field, component_data, drag.sprite);
                if (const FieldTemplate *atlas_field = component_template ? FindField(*component_template, "atlas") : nullptr)
                {
                    SetText(*atlas_field, component_data, drag.reference);
                }
            }
            else
            {
                changed = SetText(field, component_data, drag.reference);
            }
        }
        ImGui::EndDragDropTarget();
    }
    return changed;
}

Bool DrawElement(
    EditorState &state, UiState &ui, const FieldTemplate &field, Byte *data, const EntityId entity_id,
    const std::string &raw_key
)
{
    const auto &type = field.type;
    if (IsEntityReferenceType(field.typeName))
    {
        return DrawEntityReference(state, data, entity_id);
    }
    switch (type.kind)
    {
    case FieldKind::BOOL:
    {
        Bool value = false;
        std::memcpy(&value, data, sizeof(value));
        if (ImGui::Checkbox("##bool", &value))
        {
            std::memcpy(data, &value, sizeof(value));
            return true;
        }
        return false;
    }
    case FieldKind::QUAT:
        return DrawQuaternion(ui, raw_key, data);
    case FieldKind::MAT4:
    {
        Bool changed = false;
        for (Int32 row = 0; row < 4; ++row)
        {
            ImGui::PushID(row);
            ImGui::SetNextItemWidth(-FLT_MIN);
            changed |= ImGui::DragScalarN("##row", ImGuiDataType_Float, data + row * 16, 4, 0.01f, nullptr, nullptr, "%.3f");
            ImGui::PopID();
        }
        return changed;
    }
    case FieldKind::OPAQUE:
        ImGui::TextDisabled("%s", field.typeName.c_str());
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("Runtime-managed type: not editable and not stored in scene files");
        }
        return false;
    default:
        break;
    }
    const ImGuiDataType data_type = ToImGuiDataType(type.scalarKind);
    const Char *format = IsFloatingKind(type.scalarKind) ? "%.3f" : nullptr;
    if (type.scalarCount == 1)
    {
        return ImGui::DragScalar("##value", data_type, data, DragSpeedFor(type.scalarKind), nullptr, nullptr, format);
    }
    return ImGui::DragScalarN(
        "##value", data_type, data, static_cast<Int32>(type.scalarCount), DragSpeedFor(type.scalarKind),
        nullptr, nullptr, format
    );
}

Bool DrawFieldValue(
    EditorState &state, UiState &ui, const std::string &component_name, const FieldTemplate &field,
    Byte *component_data, const EntityId entity_id, const std::string &raw_key
)
{
    Byte *data = component_data + field.offset;
    if (field.type.kind == FieldKind::CHAR && field.arrayCount > 1)
    {
        std::string text(reinterpret_cast<const Char *>(data), strnlen(reinterpret_cast<const Char *>(data), field.arrayCount));
        const ComponentTemplate *component_template = state.registry.Find(component_name);
        const Bool names_sprite = field.name == "sprite" || field.name == "animation";
        const PreviewSpriteAtlas *atlas = names_sprite ? FindAtlasFor(state, component_template, component_data, entity_id) : nullptr;
        Bool picked = false;
        if (atlas)
        {
            if (field.name == "sprite")
            {
                if (const auto index = resource::FindSpriteIndex(atlas->atlas, text))
                {
                    DrawAtlasSprite(state, *atlas, *index, ImVec2(ImGui::GetFrameHeight(), ImGui::GetFrameHeight()));
                    ImGui::SameLine();
                }
            }
            picked = DrawAtlasPicker(state, field, component_data, *atlas, field.name == "animation");
            ImGui::SameLine();
        }
        ImGui::SetNextItemWidth(-FLT_MIN);
        const Bool typed = ImGui::InputText("##text", &text);
        if (AcceptAssetDrop(component_template, field, component_data) || picked)
        {
            return true;
        }
        if (typed)
        {
            if (text.size() > field.arrayCount - 1)
            {
                text.resize(field.arrayCount - 1);
            }
            std::memset(data, 0, field.arrayCount);
            std::memcpy(data, text.data(), text.size());
            return true;
        }
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        {
            ImGui::SetTooltip("Max %u characters", field.arrayCount - 1);
        }
        return false;
    }
    if (const auto *enum_names = FindEnumNames(component_name, field))
    {
        ImGui::SetNextItemWidth(-FLT_MIN);
        return DrawEnumCombo(field, *enum_names, data);
    }
    if (IsColorField(field))
    {
        // Lights take values above 1, so the picker is HDR with plain number inputs
        const ImGuiColorEditFlags flags = ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR;
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (field.type.kind == FieldKind::FVEC4)
        {
            return ImGui::ColorEdit4("##color", reinterpret_cast<Float *>(data), flags | ImGuiColorEditFlags_AlphaBar);
        }
        return ImGui::ColorEdit3("##color", reinterpret_cast<Float *>(data), flags);
    }
    if (field.arrayCount == 1)
    {
        ImGui::SetNextItemWidth(-FLT_MIN);
        return DrawElement(state, ui, field, data, entity_id, raw_key);
    }
    Bool changed = false;
    if (ImGui::TreeNodeEx("##array", ImGuiTreeNodeFlags_SpanAvailWidth, "%u elements", field.arrayCount))
    {
        for (UInt32 index = 0; index < field.arrayCount; ++index)
        {
            ImGui::PushID(static_cast<Int32>(index));
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("[%u]", index);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-FLT_MIN);
            changed |= DrawElement(state, ui, field, data + index * field.type.size, entity_id, raw_key);
            ImGui::PopID();
        }
        ImGui::TreePop();
    }
    return changed;
}

void DrawFieldContextMenu(
    EditorState &state, UiState &ui, const ComponentTemplate &component_template, const FieldTemplate &field,
    ComponentInstance &component, const std::string &raw_key
)
{
    if (!ImGui::BeginPopupContextItem("##field_context"))
    {
        return;
    }
    if (field.type.kind != FieldKind::OPAQUE)
    {
        if (ImGui::MenuItem("Reset to default"))
        {
            RecordUndo(state, "Reset " + component.templateName + "." + field.name);
            std::memcpy(component.data.data() + field.offset, component_template.defaultData.data() + field.offset, field.size);
        }
        if (ImGui::MenuItem("Copy value"))
        {
            ImGui::SetClipboardText(FieldToJson(field, component.data.data()).dump().c_str());
        }
        if (ImGui::MenuItem("Paste value"))
        {
            const Char *clipboard = ImGui::GetClipboardText();
            try
            {
                const auto value = nlohmann::json::parse(clipboard ? clipboard : "");
                std::vector<Byte> candidate = component.data;
                std::string error;
                if (FieldFromJson(field, value, candidate.data(), error))
                {
                    RecordUndo(state, "Paste " + component.templateName + "." + field.name);
                    component.data = std::move(candidate);
                }
                else
                {
                    EDITOR_LOG(state, LogLevel::WARNING, "Paste failed: " + error);
                }
            }
            catch (const std::exception &)
            {
                EDITOR_LOG(state, LogLevel::WARNING, "Clipboard does not contain a JSON value");
            }
        }
    }
    if (field.type.kind == FieldKind::QUAT)
    {
        Bool raw = ui.rawQuaternionFields.count(raw_key) > 0;
        if (ImGui::MenuItem("Edit as raw quaternion", nullptr, &raw))
        {
            if (raw)
            {
                ui.rawQuaternionFields.insert(raw_key);
            }
            else
            {
                ui.rawQuaternionFields.erase(raw_key);
            }
        }
    }
    ImGui::EndPopup();
}
} // namespace

Bool DrawComponentFields(
    EditorState &state, UiState &ui, const ComponentTemplate &component_template,
    ComponentInstance &component, const EntityId entity_id
)
{
    if (component.data.size() != component_template.size)
    {
        ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "Component data does not match template layout");
        return false;
    }

    Bool changed_any = false;
    const ImGuiTableFlags table_flags = ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings;
    if (!ImGui::BeginTable("##fields", 2, table_flags))
    {
        return false;
    }
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 0.38f);
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 0.62f);

    for (const auto &field : component_template.fields)
    {
        if (!ui.showHiddenFields &&
            ((field.hasEditorVisible && !field.editorVisible) || field.type.kind == FieldKind::OPAQUE))
        {
            continue;
        }
        const std::string raw_key = std::to_string(entity_id) + "/" + component.templateName + "/" + field.name;
        ImGui::PushID(field.name.c_str());
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        const Bool is_default = field.type.kind == FieldKind::OPAQUE ||
                                std::memcmp(component.data.data() + field.offset, component_template.defaultData.data() + field.offset, field.size) == 0;
        const Bool has_orphan = component.orphanedValues.contains(field.name);
        if (has_orphan)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.75f, 0.3f, 1.0f));
        }
        else if (!is_default)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.78f, 1.0f, 1.0f));
        }
        ImGui::Selectable(field.name.c_str(), false, ImGuiSelectableFlags_AllowOverlap);
        if (has_orphan || !is_default)
        {
            ImGui::PopStyleColor();
        }
        if (has_orphan && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        {
            ImGui::SetTooltip(
                "The scene file stores %s for this property, which does not fit %s.\nThe file value is kept on save until you edit this field.",
                component.orphanedValues[field.name].dump().c_str(), field.typeName.c_str()
            );
        }
        else if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        {
            ImGui::SetTooltip(
                "%s%s\noffset %u, size %u\ndefault: %s%s", field.typeName.c_str(),
                field.arrayCount > 1 ? ("[" + std::to_string(field.arrayCount) + "]").c_str() : "",
                field.offset, field.size, field.defaultValue.empty() ? "{}" : field.defaultValue.c_str(),
                is_default ? "" : "\n(modified, right-click to reset)"
            );
        }
        DrawFieldContextMenu(state, ui, component_template, field, component, raw_key);

        ImGui::TableSetColumnIndex(1);
        const std::vector<Byte> before = component.data;
        if (DrawFieldValue(state, ui, component_template.name, field, component.data.data(), entity_id, raw_key))
        {
            if (!state.history.pendingEdit)
            {
                std::vector<Byte> after = component.data;
                component.data = before;
                BeginContinuousEdit(state, "Edit " + component.templateName + "." + field.name);
                component.data = std::move(after);
            }
            component.orphanedValues.erase(field.name);
            MarkDirty(state);
            changed_any = true;
        }
        ImGui::PopID();
    }
    ImGui::EndTable();
    return changed_any;
}
} // namespace editor
