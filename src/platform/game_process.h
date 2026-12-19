#pragma once
#include "platform/types.h"

#include "compiled/warning_off.h"
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "compiled/warning_on.h"

namespace editor
{
// A game started from the editor: its output (stdout and stderr) is read line by line without
// blocking. Desktop only; on the web Start always fails.
class GameProcess final
{
  public:
    GameProcess() = default;
    GameProcess(const GameProcess &) = delete;
    GameProcess &operator=(const GameProcess &) = delete;
    ~GameProcess();

    static constexpr Bool IsSupported()
    {
#if defined(__EMSCRIPTEN__) || defined(_WIN32)
        return false;
#else
        return true;
#endif
    }

    // The environment holds variables to set on top of the editor's own
    Bool Start(
        const std::filesystem::path &executable, const std::vector<std::string> &arguments,
        const std::filesystem::path &working_directory,
        const std::vector<std::pair<std::string, std::string>> &environment, std::string &error
    );
    // Reads the output that is ready and checks whether the game has exited; call every frame
    void Poll(const std::function<void(const std::string &line)> &on_line);
    // Asks the game to quit (SIGTERM); a game still running STOP_GRACE_SECONDS later is ended
    // (SIGKILL) by Poll. Poll notices when it has exited.
    void Stop();
    static constexpr Double STOP_GRACE_SECONDS = 2.0;
    // Freezes the game where it is (SIGSTOP) or lets it go on (SIGCONT)
    void SetPaused(const Bool pause);
    Bool IsPaused() const;
    Bool IsRunning() const;
    // Set once the game has exited: its exit code, or 128 + the signal that ended it
    std::optional<Int32> GetExitCode() const;

  private:
    void ReadOutput(const std::function<void(const std::string &line)> &on_line, const Bool flush);

    Int32 processId{-1};
    Int32 outputFd{-1};
    std::string pendingOutput;
    std::optional<Int32> exitCode;
    Double stopRequestedAt{-1.0};
    Bool paused{false};
};
} // namespace editor
