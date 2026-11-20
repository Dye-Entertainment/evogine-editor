#include "file_browser.h"

#include "compiled/warning_off.h"
#include <algorithm>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include <vector>
#include "compiled/warning_on.h"

namespace editor
{
namespace
{
struct DirectoryListing
{
    std::vector<std::filesystem::path> directories;
    std::vector<std::filesystem::path> files;
};

DirectoryListing ListDirectory(const FileBrowserState &browser)
{
    DirectoryListing listing;
    std::error_code error_code;
    for (const auto &entry : std::filesystem::directory_iterator(
             browser.directory, std::filesystem::directory_options::skip_permission_denied, error_code
         ))
    {
        const auto name = entry.path().filename().string();
        if (name.empty() || name[0] == '.')
        {
            continue;
        }
        std::error_code entry_error;
        if (entry.is_directory(entry_error))
        {
            listing.directories.push_back(entry.path());
        }
        else if (browser.mode != FileBrowserMode::SELECT_FOLDER &&
                 (browser.extension.empty() || (name.size() >= browser.extension.size() &&
                                                   name.compare(
                                                       name.size() - browser.extension.size(),
                                                       browser.extension.size(), browser.extension
                                                   ) == 0)))
        {
            listing.files.push_back(entry.path());
        }
    }
    std::sort(listing.directories.begin(), listing.directories.end());
    std::sort(listing.files.begin(), listing.files.end());
    return listing;
}

void NavigateTo(FileBrowserState &browser, const std::filesystem::path &directory)
{
    std::error_code error_code;
    const auto canonical = std::filesystem::weakly_canonical(directory, error_code);
    browser.directory = error_code ? directory : canonical;
    browser.pathInput = browser.directory.string();
    browser.error.clear();
}
} // namespace

void OpenFileBrowser(
    FileBrowserState &browser, const FileBrowserMode mode, const std::string &title,
    const std::filesystem::path &start_path, const std::string &extension
)
{
    browser.requestOpen = true;
    browser.mode = mode;
    browser.title = title;
    browser.extension = extension;
    browser.fileName.clear();
    std::error_code error_code;
    std::filesystem::path directory = start_path.empty() ? std::filesystem::current_path() : start_path;
    if (!std::filesystem::is_directory(directory, error_code))
    {
        if (mode != FileBrowserMode::SELECT_FOLDER)
        {
            browser.fileName = directory.filename().string();
        }
        directory = directory.parent_path();
    }
    if (directory.empty() || !std::filesystem::is_directory(directory, error_code))
    {
        directory = std::filesystem::current_path();
    }
    NavigateTo(browser, directory);
}

std::optional<std::filesystem::path> DrawFileBrowser(FileBrowserState &browser)
{
    const std::string popup_id = browser.title + "###FileBrowser";
    if (browser.requestOpen)
    {
        ImGui::OpenPopup(popup_id.c_str());
        browser.requestOpen = false;
    }

    std::optional<std::filesystem::path> result;
    ImGui::SetNextWindowSize(ImVec2(640.0f, 460.0f), ImGuiCond_Appearing);
    const ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(popup_id.c_str(), nullptr))
    {
        return result;
    }

    if (ImGui::Button("Up") && browser.directory.has_parent_path())
    {
        NavigateTo(browser, browser.directory.parent_path());
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputText("##path", &browser.pathInput, ImGuiInputTextFlags_EnterReturnsTrue))
    {
        std::error_code error_code;
        if (std::filesystem::is_directory(browser.pathInput, error_code))
        {
            NavigateTo(browser, browser.pathInput);
        }
        else
        {
            browser.error = "Not a directory: " + browser.pathInput;
        }
    }

    const Float footer_height = ImGui::GetFrameHeightWithSpacing() * 2.5f;
    if (ImGui::BeginChild("##entries", ImVec2(0.0f, -footer_height), ImGuiChildFlags_Borders))
    {
        const auto listing = ListDirectory(browser);
        std::optional<std::filesystem::path> navigate;
        for (const auto &directory : listing.directories)
        {
            const std::string label = "[dir]  " + directory.filename().string();
            if (ImGui::Selectable(label.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick))
            {
                if (browser.mode == FileBrowserMode::SELECT_FOLDER && !ImGui::IsMouseDoubleClicked(0))
                {
                    browser.fileName = directory.filename().string();
                }
                else
                {
                    navigate = directory;
                }
            }
        }
        for (const auto &file : listing.files)
        {
            const std::string name = file.filename().string();
            if (ImGui::Selectable(name.c_str(), browser.fileName == name, ImGuiSelectableFlags_AllowDoubleClick))
            {
                browser.fileName = name;
                if (ImGui::IsMouseDoubleClicked(0))
                {
                    result = file;
                }
            }
        }
        if (navigate)
        {
            NavigateTo(browser, *navigate);
            browser.fileName.clear();
        }
    }
    ImGui::EndChild();

    const Char *name_label = browser.mode == FileBrowserMode::SELECT_FOLDER ? "Folder" : "File";
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(name_label);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-200.0f);
    const Bool submitted = ImGui::InputText("##name", &browser.fileName, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    const Char *confirm_label = browser.mode == FileBrowserMode::SAVE_FILE ? "Save" : (browser.mode == FileBrowserMode::SELECT_FOLDER ? "Select" : "Open");
    if (ImGui::Button(confirm_label, ImVec2(90.0f, 0.0f)) || submitted)
    {
        std::filesystem::path chosen = browser.fileName.empty() ? browser.directory : browser.directory / browser.fileName;
        if (std::filesystem::path(browser.fileName).is_absolute())
        {
            chosen = browser.fileName;
        }
        std::error_code error_code;
        if (browser.mode == FileBrowserMode::SAVE_FILE)
        {
            if (browser.fileName.empty())
            {
                browser.error = "Enter a file name";
            }
            else
            {
                if (!browser.extension.empty() && !(chosen.string().size() >= browser.extension.size() && chosen.string().compare(chosen.string().size() - browser.extension.size(), browser.extension.size(), browser.extension) == 0))
                {
                    chosen += browser.extension;
                }
                result = chosen;
            }
        }
        else if (browser.mode == FileBrowserMode::SELECT_FOLDER)
        {
            result = chosen;
        }
        else if (std::filesystem::is_regular_file(chosen, error_code))
        {
            result = chosen;
        }
        else
        {
            browser.error = "File does not exist: " + chosen.string();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(90.0f, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
    {
        ImGui::CloseCurrentPopup();
    }
    if (!browser.error.empty())
    {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s", browser.error.c_str());
    }
    if (result)
    {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
    return result;
}
} // namespace editor
