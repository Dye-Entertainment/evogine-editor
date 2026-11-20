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
} // namespace editor
