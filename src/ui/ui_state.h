#pragma once
#include "file_browser.h"
#include "scene/editor_scene.h"
#include "state/play_utils.h"
#include "templates/component_template.h"

#include "compiled/warning_off.h"
#include <filesystem>
#include <optional>
#include <array>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "compiled/warning_on.h"

namespace editor
{
enum class PendingAction : UInt8
{
    NONE,
    NEW_SCENE,
    OPEN_SCENE,
    QUIT
};

enum class FileBrowserPurpose : UInt8
{
    NONE,
    OPEN_SCENE,
    SAVE_SCENE,
    ADD_TEMPLATE_FOLDER,
    UPLOAD_FILES,
    CHOOSE_GAME_EXECUTABLE,
    DOWNLOAD_FILE,
    OPEN_PROJECT,
    NEW_PROJECT_FOLDER,
    IMPORT_ASSET
};

struct ViewportState
{
    Float centerX{0.0f};
    Float centerY{0.0f};
    Float zoom{32.0f};
    Bool showGrid{true};
    Bool showLabels{true};
    Bool showShapes{true};
    Bool showSprites{true};
    Bool showMapObjects{true};
    Bool requestFrameAll{true};
    Bool requestFrameSelection{false};
    // Dragged entities and dropped sprites land on multiples of this (0: no snapping)
    Float snap{0.0f};
    Bool isDraggingEntity{false};
    Int32 dragAxis{-1};
    Float dragStartWorldX{0.0f};
    Float dragStartWorldY{0.0f};
    Float dragStartMouseX{0.0f};
    Float dragStartMouseY{0.0f};
    // The other selected entities moving with the dragged one, and where each started
    std::vector<std::pair<EntityId, std::array<Float, 2>>> dragGroup;
    // Where the Scene view's context menu was opened, in scene units
    Float contextX{0.0f};
    Float contextY{0.0f};
    Float contextZ{0.0f};

    // 3D view: a perspective camera orbiting orbitTarget (yaw around +Y, pitch down from level)
    Bool is3D{false};
    // The scene the 2D/3D choice was last made for, so opening another scene picks again
    std::filesystem::path modeScene;
    Float orbitYaw{0.6f};
    Float orbitPitch{0.5f};
    Float orbitDistance{20.0f};
    std::array<Float, 3> orbitTarget{0.0f, 0.0f, 0.0f};
    // Moving in 3D: along one axis (0 X, 1 Y, 2 Z) or over a level plane at the grabbed height
    std::array<Float, 3> dragStart3D{0.0f, 0.0f, 0.0f};
    std::array<Float, 3> dragGrabOffset{0.0f, 0.0f, 0.0f};
    std::vector<std::pair<EntityId, std::array<Float, 3>>> dragGroup3D;
};

struct TemplateEditorState
{
    std::string selectedName;
    std::optional<ComponentTemplate> draft;
    Bool draftIsNew{false};
    Bool draftModified{false};
    std::string filter;
    std::string newTemplateName;
    std::filesystem::path newTemplateDirectory;
    std::string includesText;
    Bool requestNewPopup{false};
    Bool requestDeletePopup{false};
    Bool requestDiscardPopup{false};
    std::string pendingSelection;
    std::string originalName;
    UInt64 loadedGeneration{0};
    std::string error;
};

struct UiState
{
    Bool showHierarchy{true};
    Bool showInspector{true};
    Bool showViewport{true};
    Bool showTemplates{true};
    Bool showLog{true};
    Bool showSettings{false};
    Bool showShortcuts{false};
    Bool showDemo{false};
    Bool showProject{false};
    Bool showScripts{true};
    Bool showAssets{true};
    std::string assetsFilter;
    std::filesystem::path selectedAsset;
    // Assets > Import File: the project folder the chosen file is copied into, and where the
    // last import came from (the next one starts there)
    std::filesystem::path importTarget;
    std::filesystem::path lastImportSource;
    std::string newScriptName;
    std::string scriptsFilter;
    Bool requestNewProjectPopup{false};
    std::string newProjectName;
    std::filesystem::path newProjectFolder;
    Bool showHiddenFields{false};
    std::string newSystemName;
    // Set to start the game (Play, Play From Here); handled by EditorUi
    std::optional<PlayValues> playRequest;
    Bool gameRunning{false};
    Bool gameStopRequested{false};
    Bool gameConfigured{false};
    Bool layoutInitialized{false};

    std::string hierarchyFilter;
    EntityId renamingEntity{NO_ENTITY};
    std::string renameBuffer;
    Bool focusRename{false};
    EntityId scrollToEntity{NO_ENTITY};

    std::string addComponentFilter;
    std::set<std::string> rawQuaternionFields;

    PendingAction pendingAction{PendingAction::NONE};
    std::filesystem::path pendingOpenPath;
    Bool requestUnsavedPopup{false};

    FileBrowserState fileBrowser;
    FileBrowserPurpose fileBrowserPurpose{FileBrowserPurpose::NONE};

    ViewportState viewport;
    TemplateEditorState templateEditor;

    Bool logAutoScroll{true};
    Bool logShowInfo{true};
    Bool logShowWarnings{true};
    Bool logShowErrors{true};
    size_t lastSeenLogSize{0};
};
} // namespace editor
