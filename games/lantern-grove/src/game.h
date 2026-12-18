#pragma once
#include "audio/ecs/systems/audio_system.h"
#include "ecs/core/game_application.h"
#include "physics2d/system.h"
#include "script/ecs/ecs_bindings.h"
#include "script/script_runtime.h"

#include "compiled/warning_off.h"
#include <memory>
#include "compiled/warning_on.h"

namespace audio
{
class AudioBackend;
}

// Lantern Grove's host: the engine systems (rendering, 2D physics, audio) run on the ECS scene the
// Haxe scripts work on. The scripts own the gameplay; when they load another scene file the
// systems are set up again on it.
class Game final : public GameApplication
{
  public:
    Bool Initialize(const core::WindowInfo &window_info) override;
    Bool DerrivedInitialize() override;
    Bool UpdateLoop(const Double elapsed_seconds) override;
    void Destroy() override;

  private:
    void InitializeAudio();
    Bool InitializeScripts();
    void FindEntryPoints();
    // Points the scene runner, physics and audio at the script scene when it changed
    void BindScene();
    void UnbindScene();

    script::Runtime runtime;
    std::unique_ptr<script::EcsScene> scriptScene;
    std::unique_ptr<physics2d::System> physics;
    std::unique_ptr<audio::AudioBackend> audioBackend;
    ecs::AudioSystem audioSystem;
    ecs::Scene *boundScene = nullptr;
    script::Value update;
};
