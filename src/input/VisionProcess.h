#pragma once

#include <cstdint>
#include <string>

namespace airframe {

enum class VisionProcessState : int {
    Stopped = 0,
    Starting = 1,
    Running = 2,
    Error = 3
};

inline constexpr const char* VisionProcessStateToString(VisionProcessState state) noexcept {
    switch (state) {
        case VisionProcessState::Stopped:
            return "Stopped";
        case VisionProcessState::Starting:
            return "Starting...";
        case VisionProcessState::Running:
            return "Running";
        case VisionProcessState::Error:
            return "Error";
    }
    return "Stopped";
}

struct VisionProcessTelemetry {
    VisionProcessState state = VisionProcessState::Stopped;
    bool isRunning = false;
    float uptimeSeconds = 0.0f;
    std::string launcherUsed;
    std::string scriptPath;
    std::string lastLaunchError;
};

class VisionProcess {
public:
    VisionProcess() = default;
    ~VisionProcess();

    VisionProcess(const VisionProcess&) = delete;
    VisionProcess& operator=(const VisionProcess&) = delete;

    bool Start();
    void Stop() noexcept;
    bool IsRunning() noexcept;
    void Update(float dt, bool hasStreamActivity) noexcept;

    const std::string& GetLastLaunchError() const noexcept;
    VisionProcessTelemetry GetTelemetry() const noexcept;

private:
#ifdef _WIN32
    void* processHandle_ = nullptr;
    void* jobHandle_ = nullptr;
#else
    std::intptr_t childPid_ = -1;
#endif
    VisionProcessState state_ = VisionProcessState::Stopped;
    bool readyObserved_ = false;
    float uptimeSeconds_ = 0.0f;
    std::string launcherUsed_;
    std::string scriptPath_;
    std::string lastLaunchError_;
};

}  // namespace airframe
