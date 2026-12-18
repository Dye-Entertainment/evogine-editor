#include "panel_utils.h"

#include "compiled/warning_off.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cctype>
#include "compiled/warning_on.h"

namespace editor
{
std::string GetTemplateDirectoryLabel(const TemplateDirectory &directory)
{
    std::filesystem::path path = directory.path;
    if (path.filename() == "component_templates")
    {
        path = path.parent_path();
    }
    if (directory.isEngine)
    {
        std::string label;
        std::filesystem::path current = path;
        while (!current.empty() && current.filename() != "shared" && current.has_parent_path() &&
               current != current.parent_path())
        {
            label = label.empty() ? current.filename().string() : current.filename().string() + "/" + label;
            current = current.parent_path();
        }
        return "engine: " + (label.empty() ? path.filename().string() : label);
    }
    return "project: " + (path.parent_path().filename() / path.filename()).string();
}

std::string GetTemplateDirectoryLabel(const TemplateRegistry &registry, const std::filesystem::path &path)
{
    for (const auto &directory : registry.GetDirectories())
    {
        if (directory.path == path)
        {
            return GetTemplateDirectoryLabel(directory);
        }
    }
    return path.string();
}

Bool ContainsCaseInsensitive(const std::string &text, const std::string &filter)
{
    if (filter.empty())
    {
        return true;
    }
    const auto it = std::search(
        text.begin(), text.end(), filter.begin(), filter.end(),
        [](const char left, const char right)
        { return std::tolower(static_cast<unsigned char>(left)) == std::tolower(static_cast<unsigned char>(right)); }
    );
    return it != text.end();
}
void DockNextToIfNew(const Char *window_name, const Char *next_to)
{
    if (ImGui::FindWindowSettingsByID(ImHashStr(window_name)) != nullptr || ImGui::FindWindowByName(window_name) != nullptr)
    {
        return;
    }
    const ImGuiWindow *neighbour = ImGui::FindWindowByName(next_to);
    if (neighbour && neighbour->DockId != 0)
    {
        ImGui::SetNextWindowDockID(neighbour->DockId, ImGuiCond_Always);
    }
}
} // namespace editor
