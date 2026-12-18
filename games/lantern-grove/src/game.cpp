#include "game.h"
#include "audio/audio_manager.h"
#include "box2d/physics2d/backend_system.h"
#include "core/scene_manager.h"
#include "ecs/core/scene_runner.h"
#include "input/manager.h"
#include "miniaudio/audio/audio_backend.h"
#include "script/audio/audio_bindings.h"
#include "script/input/input_bindings.h"
#include "script/physics2d/body2d_bindings.h"
#include "script/physics2d/world2d_bindings.h"
#include "script/save_bindings.h"
#include "script/time_bindings.h"
#include "utils/logger.h"

namespace
{
constexpr const Char *SCRIPT_PATH = "game://scripts/game.js";
constexpr const Char *SCENE_NAME = "Game";
} // namespace

Bool Game::Initialize(const core::WindowInfo &window_info)
{
    if (!GameApplication::Initialize(window_info))
    {
        return false;
    }
    InitializeAudio();
    return InitializeScripts();
}

Bool Game::DerrivedInitialize()
{
    return true;
}

void Game::InitializeAudio()
{
    audioBackend = std::make_unique<audio::miniaudio::AudioBackend>();
    if (!audio::AudioManager::CreateInstance()->Initialize(audioBackend.get()))
    {
        LOGWARNING("No audio device: the game runs without sound");
        delete audio::AudioManager::GetInstance();
        audioBackend.reset();
    }
}

Bool Game::InitializeScripts()
{
    if (!runtime.Initialize())
    {
        return false;
    }
    scriptScene = std::make_unique<script::EcsScene>();
    physics = std::make_unique<physics2d::System>(physics2d::box2d::GetBackendSystem());
    // The old scene is destroyed right after: nothing may keep pointing into it
    scriptScene->OnClear([this] { UnbindScene(); });

    os::SettingsLocation settings;
    settings.fileName = ".lantern-grove.cfg";
    settings.keyPrefix = "lantern-grove.";
    os::SaveLocation saves;
    saves.settings = settings;

    script::RegisterEcsBindings(runtime, *scriptScene);
    script::RegisterInputBindings(runtime, input::Manager::GetInstance()->GetActionMap(), settings);
    script::RegisterBody2DBindings(runtime, *physics, *scriptScene);
    script::RegisterWorld2DBindings(runtime, *physics);
    script::RegisterAudioBindings(runtime);
    script::RegisterSaveBindings(runtime, saves);
    script::RegisterTimeBindings(runtime, GetFrameScheduler().GetFixedTimestep());
    runtime.SetHotReload(true);
    runtime.OnBeforeReload([this] { update = {}; });
    runtime.OnAfterReload([this] { FindEntryPoints(); });
    if (!runtime.RunFile(SCRIPT_PATH))
    {
        LOGERROR("The game scripts failed to start; build them with `haxe build.hxml` in scripts/");
        return false;
    }
    FindEntryPoints();
    BindScene();
    return update.IsFunction();
}

void Game::BindScene()
{
    ecs::Scene *scene = &scriptScene->Get();
    if (scene == boundScene)
    {
        return;
    }
    UnbindScene();
    boundScene = scene;
    physics->Initialize(*scene, physics2d::WorldOptions{FVec2{0.0f, 0.0f}});
    audioSystem.Initialize(*scene);
    core::SceneManager::GetInstance()->AddScene(SCENE_NAME, new ecs::SceneRunner(scene));
}

void Game::UnbindScene()
{
    if (!boundScene)
    {
        return;
    }
    audioSystem.StopAll();
    physics->Destroy();
    core::SceneManager::GetInstance()->DestroyScene(SCENE_NAME);
    boundScene = nullptr;
}

Bool Game::UpdateLoop(const Double elapsed_seconds)
{
    runtime.PollReload();
    if (update.IsFunction())
    {
        update.Call({runtime.Number(elapsed_seconds)});
    }
    BindScene();
    physics->Update(static_cast<Float>(elapsed_seconds), *boundScene);
    audioSystem.Update(*boundScene, elapsed_seconds);
    if (auto *audio_manager = audio::AudioManager::GetInstance())
    {
        audio_manager->Update(static_cast<Float>(elapsed_seconds));
    }
    return true;
}

void Game::Destroy()
{
    update = {};
    UnbindScene();
    runtime.Destroy();
    physics.reset();
    scriptScene.reset();
    if (auto *audio_manager = audio::AudioManager::GetInstance())
    {
        audio_manager->Destroy();
        delete audio_manager;
    }
    audioBackend.reset();
    GameApplication::Destroy();
}

void Game::FindEntryPoints()
{
    update = runtime.Global("game.update");
    if (!update.IsFunction())
    {
        LOGERROR("The game scripts did not set game.update");
    }
}
