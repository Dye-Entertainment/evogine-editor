#include "game_process.h"

#include "compiled/warning_off.h"
#include <cstring>
#if !defined(__EMSCRIPTEN__) && !defined(_WIN32)
#include <cerrno>
#include <chrono>
#include <csignal>
#include <fcntl.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
extern char **environ;
#endif
#include "compiled/warning_on.h"

namespace editor
{
#if defined(__EMSCRIPTEN__) || defined(_WIN32)

GameProcess::~GameProcess() = default;

Bool GameProcess::Start(
    const std::filesystem::path &, const std::vector<std::string> &, const std::filesystem::path &,
    const std::vector<std::pair<std::string, std::string>> &, std::string &error
)
{
    error = "starting a game is not supported on this platform";
    return false;
}

void GameProcess::Poll(const std::function<void(const std::string &)> &) {}
void GameProcess::Stop() {}
void GameProcess::SetPaused(const Bool) {}
void GameProcess::ReadOutput(const std::function<void(const std::string &)> &, const Bool) {}

Bool GameProcess::IsPaused() const
{
    return false;
}

Bool GameProcess::IsRunning() const
{
    return false;
}

#else

namespace
{
Double Now()
{
    return std::chrono::duration<Double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::vector<std::string> BuildEnvironment(const std::vector<std::pair<std::string, std::string>> &overrides)
{
    std::vector<std::string> result;
    for (char **entry = environ; entry && *entry; ++entry)
    {
        const std::string variable(*entry);
        const auto name = variable.substr(0, variable.find('='));
        Bool overridden = false;
        for (const auto &[key, value] : overrides)
        {
            overridden = overridden || key == name;
        }
        if (!overridden)
        {
            result.push_back(variable);
        }
    }
    for (const auto &[key, value] : overrides)
    {
        result.push_back(key + "=" + value);
    }
    return result;
}

std::vector<char *> ToPointers(std::vector<std::string> &strings)
{
    std::vector<char *> pointers;
    for (auto &text : strings)
    {
        pointers.push_back(text.data());
    }
    pointers.push_back(nullptr);
    return pointers;
}
} // namespace

GameProcess::~GameProcess()
{
    if (!IsRunning())
    {
        return;
    }
    // The game must not outlive the editor: ask it to quit, then insist
    Stop();
    for (Int32 attempt = 0; attempt < 50 && IsRunning(); ++attempt)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        Poll([](const std::string &) {});
    }
    if (IsRunning())
    {
        kill(-processId, SIGKILL);
        waitpid(processId, nullptr, 0);
    }
    if (outputFd >= 0)
    {
        close(outputFd);
    }
}

Bool GameProcess::Start(
    const std::filesystem::path &executable, const std::vector<std::string> &arguments,
    const std::filesystem::path &working_directory,
    const std::vector<std::pair<std::string, std::string>> &environment, std::string &error
)
{
    if (IsRunning())
    {
        error = "the game is already running";
        return false;
    }
    std::error_code error_code;
    const auto program = std::filesystem::absolute(executable, error_code);
    if (error_code || !std::filesystem::is_regular_file(program, error_code))
    {
        error = "no executable at " + executable.string();
        return false;
    }
    if (access(program.c_str(), X_OK) != 0)
    {
        error = program.string() + " is not executable";
        return false;
    }
    const auto directory = working_directory.empty() ? program.parent_path() : working_directory;
    if (!std::filesystem::is_directory(directory, error_code))
    {
        error = "no working folder " + directory.string();
        return false;
    }

    // Everything the child needs is prepared here: after fork it may only call async-signal-safe
    // functions
    std::vector<std::string> argument_strings{program.string()};
    argument_strings.insert(argument_strings.end(), arguments.begin(), arguments.end());
    std::vector<std::string> environment_strings = BuildEnvironment(environment);
    const auto argv = ToPointers(argument_strings);
    const auto envp = ToPointers(environment_strings);
    const std::string directory_string = directory.string();

    Int32 pipe_fds[2];
    if (pipe(pipe_fds) != 0)
    {
        error = std::string("cannot create a pipe: ") + std::strerror(errno);
        return false;
    }
    const Int32 null_fd = open("/dev/null", O_RDONLY | O_CLOEXEC);
    const pid_t pid = fork();
    if (pid < 0)
    {
        error = std::string("cannot start the game: ") + std::strerror(errno);
        close(pipe_fds[0]);
        close(pipe_fds[1]);
        if (null_fd >= 0)
        {
            close(null_fd);
        }
        return false;
    }
    if (pid == 0)
    {
        // Its own process group, so Stop reaches any processes the game starts
        setpgid(0, 0);
        if (null_fd >= 0)
        {
            dup2(null_fd, STDIN_FILENO);
        }
        dup2(pipe_fds[1], STDOUT_FILENO);
        dup2(pipe_fds[1], STDERR_FILENO);
        close(pipe_fds[0]);
        close(pipe_fds[1]);
        if (chdir(directory_string.c_str()) != 0)
        {
            constexpr const char MESSAGE[] = "cannot enter the working folder\n";
            [[maybe_unused]] const auto written = write(STDERR_FILENO, MESSAGE, sizeof(MESSAGE) - 1);
            _exit(127);
        }
        execve(argv[0], argv.data(), envp.data());
        constexpr const char MESSAGE[] = "cannot run the executable\n";
        [[maybe_unused]] const auto written = write(STDERR_FILENO, MESSAGE, sizeof(MESSAGE) - 1);
        _exit(127);
    }
    setpgid(pid, pid);
    close(pipe_fds[1]);
    if (null_fd >= 0)
    {
        close(null_fd);
    }
    fcntl(pipe_fds[0], F_SETFL, fcntl(pipe_fds[0], F_GETFL) | O_NONBLOCK);
    fcntl(pipe_fds[0], F_SETFD, FD_CLOEXEC);
    processId = pid;
    outputFd = pipe_fds[0];
    pendingOutput.clear();
    exitCode.reset();
    stopRequestedAt = -1.0;
    return true;
}

void GameProcess::ReadOutput(const std::function<void(const std::string &)> &on_line, const Bool flush)
{
    if (outputFd >= 0)
    {
        char buffer[4096];
        for (;;)
        {
            const ssize_t count = read(outputFd, buffer, sizeof(buffer));
            if (count > 0)
            {
                pendingOutput.append(buffer, static_cast<size_t>(count));
                continue;
            }
            if (count == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR))
            {
                // End of output (the game and everything it started have closed the pipe)
                close(outputFd);
                outputFd = -1;
            }
            if (count < 0 && errno == EINTR)
            {
                continue;
            }
            break;
        }
    }
    size_t start = 0;
    for (size_t end = pendingOutput.find('\n'); end != std::string::npos; end = pendingOutput.find('\n', start))
    {
        std::string line = pendingOutput.substr(start, end - start);
        if (!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }
        on_line(line);
        start = end + 1;
    }
    pendingOutput.erase(0, start);
    if (flush && !pendingOutput.empty())
    {
        on_line(pendingOutput);
        pendingOutput.clear();
    }
}

void GameProcess::Poll(const std::function<void(const std::string &)> &on_line)
{
    if (processId < 0)
    {
        return;
    }
    ReadOutput(on_line, false);
    int status = 0;
    const pid_t result = waitpid(processId, &status, WNOHANG);
    if (result == processId)
    {
        ReadOutput(on_line, true);
        exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + (WIFSIGNALED(status) ? WTERMSIG(status) : 0);
        processId = -1;
        paused = false;
        stopRequestedAt = -1.0;
        if (outputFd >= 0)
        {
            // Processes the game started may still hold the pipe; stop listening to them
            close(outputFd);
            outputFd = -1;
        }
    }
    else if (stopRequestedAt >= 0.0 && Now() - stopRequestedAt > STOP_GRACE_SECONDS)
    {
        // Engine games quit on SIGTERM (SDL turns it into a quit event); one that does not is ended
        kill(-processId, SIGKILL);
        stopRequestedAt = -1.0;
    }
}

void GameProcess::SetPaused(const Bool pause)
{
    if (processId > 0 && pause != paused)
    {
        kill(-processId, pause ? SIGSTOP : SIGCONT);
        paused = pause;
    }
}

Bool GameProcess::IsPaused() const
{
    return paused;
}

void GameProcess::Stop()
{
    if (processId > 0)
    {
        // A stopped process cannot act on SIGTERM
        SetPaused(false);
        kill(-processId, SIGTERM);
        if (stopRequestedAt < 0.0)
        {
            stopRequestedAt = Now();
        }
    }
}

Bool GameProcess::IsRunning() const
{
    return processId > 0;
}

#endif

std::optional<Int32> GameProcess::GetExitCode() const
{
    return exitCode;
}
} // namespace editor
