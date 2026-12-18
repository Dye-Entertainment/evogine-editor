#pragma once
#include "templates/template_registry.h"

#include "compiled/warning_off.h"
#include <filesystem>
#include <string>
#include "compiled/warning_on.h"

namespace editor
{
std::string GetTemplateDirectoryLabel(const TemplateDirectory &directory);
std::string GetTemplateDirectoryLabel(const TemplateRegistry &registry, const std::filesystem::path &path);
Bool ContainsCaseInsensitive(const std::string &text, const std::string &filter);
// Docks a window that has no saved place yet as a tab next to another window (layouts saved before
// the window existed leave it floating otherwise); call before ImGui::Begin
void DockNextToIfNew(const Char *window_name, const Char *next_to);
} // namespace editor
