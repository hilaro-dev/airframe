#include "input/VisionProcess.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

namespace airframe {

namespace {

std::filesystem::path GetExecutableDirectory() {
    std::error_code ec;
#ifdef _WIN32
    std::vector<char> buffer(1024, '\0');
    for (;;) {
        const DWORD len = GetModuleFileNameA(
            nullptr,
            buffer.data(),
            static_cast<DWORD>(buffer.size()));
        if (len == 0) {
            return {};
        }
        if (len < buffer.size() - 1) {
            return std::filesystem::path(std::string(buffer.data(), len)).parent_path();
        }
        if (buffer.size() >= 32768) {
            return {};
        }
        buffer.resize(buffer.size() * 2, '\0');
    }
#else
    std::vector<char> buffer(4096, '\0');
    const ssize_t len = readlink("/proc/self/exe", buffer.data(), buffer.size() - 1);
    if (len <= 0) {
        return {};
    }
    return std::filesystem::path(std::string(buffer.data(), static_cast<std::size_t>(len)))
        .parent_path();
#endif
}

void AppendVisionScriptCandidates(std::vector<std::filesystem::path>& out,
                                  const std::filesystem::path& baseDir) {
    if (baseDir.empty()) {
        return;
    }
    std::filesystem::path dir = baseDir.lexically_normal();
    if (!dir.has_filename() && dir.has_parent_path()) {
        dir = dir.parent_path();
    }
    out.push_back(dir / "vision" / "hand_controller.py");
    if (dir.has_parent_path()) {
        const std::filesystem::path parent = dir.parent_path();
        out.push_back(parent / "vision" / "hand_controller.py");
        if (parent.has_parent_path()) {
            out.push_back(parent.parent_path() / "vision" / "hand_controller.py");
        }
    }
}

std::filesystem::path FindVisionScriptPath() {
    std::vector<std::filesystem::path> candidates;
    AppendVisionScriptCandidates(candidates, GetExecutableDirectory());

    std::error_code ec;
    const std::filesystem::path cwd = std::filesystem::current_path(ec);
    if (!ec) {
        AppendVisionScriptCandidates(candidates, cwd);
    }

    for (const std::filesystem::path& candidate : candidates) {
        if (!candidate.empty() && std::filesystem::is_regular_file(candidate, ec)) {
            return candidate.lexically_normal();
        }
    }
    return {};
}

#ifdef _WIN32

bool LaunchWindowsProcess(const std::string& commandLine,
                          const std::string& workingDir,
                          void*& outProcessHandle,
                          void*& outJobHandle,
                          unsigned long& outErrorCode) {
    outProcessHandle = nullptr;
    outJobHandle = nullptr;
    outErrorCode = 0;

    HANDLE job = CreateJobObjectA(nullptr, nullptr);
    if (job != nullptr) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!SetInformationJobObject(
                job,
                JobObjectExtendedLimitInformation,
                &limits,
                sizeof(limits))) {
            CloseHandle(job);
            job = nullptr;
        }
    }

    STARTUPINFOA startupInfo{};
    startupInfo.cb = sizeof(startupInfo);
    startupInfo.dwFlags = STARTF_USESHOWWINDOW;
    startupInfo.wShowWindow = SW_HIDE;

    PROCESS_INFORMATION procInfo{};
    std::vector<char> cmdBuffer(commandLine.begin(), commandLine.end());
    cmdBuffer.push_back('\0');

    const char* workDirPtr = workingDir.empty() ? nullptr : workingDir.c_str();
    const BOOL created = CreateProcessA(
        nullptr,
        cmdBuffer.data(),
        nullptr,
        nullptr,
        FALSE,
        CREATE_NO_WINDOW | CREATE_SUSPENDED,
        nullptr,
        workDirPtr,
        &startupInfo,
        &procInfo);

    if (!created) {
        outErrorCode = GetLastError();
        if (job != nullptr) {
            CloseHandle(job);
        }
        return false;
    }

    if (job != nullptr) {
        if (!AssignProcessToJobObject(job, procInfo.hProcess)) {
            CloseHandle(job);
            job = nullptr;
        }
    }

    ResumeThread(procInfo.hThread);
    CloseHandle(procInfo.hThread);

    outProcessHandle = procInfo.hProcess;
    outJobHandle = job;
    return true;
}

#endif  // _WIN32

}  // namespace

VisionProcess::~VisionProcess() {
    Stop();
}

bool VisionProcess::Start() {
    if (IsRunning()) {
        return true;
    }

    lastLaunchError_.clear();
    launcherUsed_.clear();

    const std::filesystem::path scriptPath = FindVisionScriptPath();
    if (scriptPath.empty()) {
        scriptPath_.clear();
        state_ = VisionProcessState::Error;
        lastLaunchError_ = "Could not locate vision/hand_controller.py next to executable.";
        return false;
    }

    scriptPath_ = scriptPath.string();
    std::string workDir;
    const std::filesystem::path visionDir = scriptPath.parent_path();
    if (visionDir.has_parent_path()) {
        workDir = visionDir.parent_path().string();
    }

#ifdef _WIN32
    const std::string quotedScript = "\"" + scriptPath_ + "\"";
    const std::string pythonCmd = "python " + quotedScript + " --no-window";
    const std::string pyCmd = "py " + quotedScript + " --no-window";

    void* procHandle = nullptr;
    void* jobHandle = nullptr;
    unsigned long pythonErr = 0;

    if (LaunchWindowsProcess(pythonCmd, workDir, procHandle, jobHandle, pythonErr)) {
        processHandle_ = procHandle;
        jobHandle_ = jobHandle;
        launcherUsed_ = "python";
    } else {
        unsigned long pyErr = 0;
        if (LaunchWindowsProcess(pyCmd, workDir, procHandle, jobHandle, pyErr)) {
            processHandle_ = procHandle;
            jobHandle_ = jobHandle;
            launcherUsed_ = "py";
        } else {
            state_ = VisionProcessState::Error;
            lastLaunchError_ =
                "Failed to launch Python vision tracker (python error " +
                std::to_string(pythonErr) +
                ", py error " +
                std::to_string(pyErr) +
                "). Ensure Python is installed and on PATH.";
            return false;
        }
    }
#else
    const pid_t pid = fork();
    if (pid < 0) {
        state_ = VisionProcessState::Error;
        lastLaunchError_ =
            std::string("fork() failed for vision tracker: ") + std::strerror(errno);
        return false;
    }

    if (pid == 0) {
        setsid();
        const int devNull = open("/dev/null", O_RDWR);
        if (devNull >= 0) {
            dup2(devNull, STDIN_FILENO);
            dup2(devNull, STDOUT_FILENO);
            dup2(devNull, STDERR_FILENO);
            if (devNull > STDERR_FILENO) {
                close(devNull);
            }
        }

        if (!workDir.empty()) {
            if (chdir(workDir.c_str()) != 0) {
                // Best-effort working directory switch
            }
        }

        char argFlag[] = "--no-window";
        std::vector<char> scriptArg(scriptPath_.begin(), scriptPath_.end());
        scriptArg.push_back('\0');

        char py3Exe[] = "python3";
        char* argvPy3[] = {py3Exe, scriptArg.data(), argFlag, nullptr};
        execvp(py3Exe, argvPy3);

        char pyExe[] = "python";
        char* argvPy[] = {pyExe, scriptArg.data(), argFlag, nullptr};
        execvp(pyExe, argvPy);

        _exit(127);
    }

    childPid_ = static_cast<std::intptr_t>(pid);
    launcherUsed_ = "python3";
#endif

    state_ = VisionProcessState::Starting;
    readyObserved_ = false;
    uptimeSeconds_ = 0.0f;
    return true;
}

void VisionProcess::Stop() noexcept {
#ifdef _WIN32
    if (jobHandle_ != nullptr) {
        TerminateJobObject(static_cast<HANDLE>(jobHandle_), 0);
    }
    if (processHandle_ != nullptr) {
        const HANDLE proc = static_cast<HANDLE>(processHandle_);
        TerminateProcess(proc, 0);
        WaitForSingleObject(proc, 1000);
        CloseHandle(proc);
        processHandle_ = nullptr;
    }
    if (jobHandle_ != nullptr) {
        CloseHandle(static_cast<HANDLE>(jobHandle_));
        jobHandle_ = nullptr;
    }
#else
    if (childPid_ > 0) {
        const pid_t pid = static_cast<pid_t>(childPid_);
        if (kill(-pid, SIGTERM) != 0) {
            kill(pid, SIGTERM);
        }

        bool exited = false;
        int status = 0;
        for (int attempt = 0; attempt < 30; ++attempt) {
            const pid_t res = waitpid(pid, &status, WNOHANG);
            if (res == pid || res < 0) {
                exited = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }

        if (!exited) {
            if (kill(-pid, SIGKILL) != 0) {
                kill(pid, SIGKILL);
            }
            waitpid(pid, &status, 0);
        }
        childPid_ = -1;
    }
#endif

    state_ = VisionProcessState::Stopped;
    readyObserved_ = false;
    uptimeSeconds_ = 0.0f;
    lastLaunchError_.clear();
}

bool VisionProcess::IsRunning() noexcept {
#ifdef _WIN32
    if (processHandle_ == nullptr) {
        return false;
    }
    const HANDLE proc = static_cast<HANDLE>(processHandle_);
    const DWORD waitResult = WaitForSingleObject(proc, 0);
    if (waitResult == WAIT_TIMEOUT) {
        return true;
    }

    DWORD exitCode = 0;
    GetExitCodeProcess(proc, &exitCode);
    CloseHandle(proc);
    processHandle_ = nullptr;
    if (jobHandle_ != nullptr) {
        TerminateJobObject(static_cast<HANDLE>(jobHandle_), 0);
        CloseHandle(static_cast<HANDLE>(jobHandle_));
        jobHandle_ = nullptr;
    }

    state_ = VisionProcessState::Error;
    if (exitCode == 9009) {
        lastLaunchError_ =
            "Python not found (Windows exit 9009 / Store stub). Install Python 3.9-3.12 with vision/requirements.txt.";
    } else {
        lastLaunchError_ =
            "Vision tracker exited unexpectedly (code " +
            std::to_string(exitCode) +
            "). Check webcam access and vision/requirements.txt.";
    }
    return false;
#else
    if (childPid_ <= 0) {
        return false;
    }
    const pid_t pid = static_cast<pid_t>(childPid_);
    int status = 0;
    const pid_t res = waitpid(pid, &status, WNOHANG);
    if (res == 0) {
        return true;
    }

    childPid_ = -1;
    state_ = VisionProcessState::Error;
    if (WIFEXITED(status)) {
        const int code = WEXITSTATUS(status);
        if (code == 127) {
            lastLaunchError_ =
                "python3 not found on PATH. Install Python 3.9-3.12 and vision/requirements.txt.";
        } else {
            lastLaunchError_ =
                "Vision tracker exited unexpectedly (code " +
                std::to_string(code) +
                "). Check webcam access and vision/requirements.txt.";
        }
    } else if (WIFSIGNALED(status)) {
        lastLaunchError_ =
            "Vision tracker terminated by signal " + std::to_string(WTERMSIG(status)) + ".";
    } else {
        lastLaunchError_ = "Vision tracker exited unexpectedly.";
    }
    return false;
#endif
}

void VisionProcess::Update(float dt, bool hasStreamActivity) noexcept {
    if (!IsRunning()) {
        return;
    }
    uptimeSeconds_ += std::max(0.0f, dt);
    if (hasStreamActivity) {
        readyObserved_ = true;
    }
    state_ = readyObserved_
        ? VisionProcessState::Running
        : VisionProcessState::Starting;
}

const std::string& VisionProcess::GetLastLaunchError() const noexcept {
    return lastLaunchError_;
}

VisionProcessTelemetry VisionProcess::GetTelemetry() const noexcept {
    VisionProcessTelemetry telemetry{};
    telemetry.state = state_;
    telemetry.isRunning =
        (state_ == VisionProcessState::Starting || state_ == VisionProcessState::Running);
    telemetry.uptimeSeconds = uptimeSeconds_;
    telemetry.launcherUsed = launcherUsed_;
    telemetry.scriptPath = scriptPath_;
    telemetry.lastLaunchError = lastLaunchError_;
    return telemetry;
}

}  // namespace airframe
