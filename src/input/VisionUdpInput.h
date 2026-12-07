#pragma once

#include "core/ControlState.h"

#include <cstdint>
#include <deque>
#include <string>

namespace airframe {

enum class VisionLinkStatus : int {
    Waiting = 0,
    Connected = 1,
    Disconnected = 2,
    BindError = 3
};

inline constexpr const char* VisionLinkStatusToString(VisionLinkStatus status) noexcept {
    switch (status) {
        case VisionLinkStatus::Waiting:
            return "WAITING";
        case VisionLinkStatus::Connected:
            return "CONNECTED";
        case VisionLinkStatus::Disconnected:
            return "DISCONNECTED";
        case VisionLinkStatus::BindError:
            return "BIND ERROR";
    }
    return "WAITING";
}

struct VisionUdpConfig {
    std::string bindAddress = "127.0.0.1";
    std::uint16_t port = 5005;
    float deadzone = 0.05f;
    float smoothing = 0.60f;
    float timeoutSeconds = 0.5f;
    float failsafeReturnRate = 4.0f;
};

struct VisionUdpTelemetry {
    VisionLinkStatus status = VisionLinkStatus::Waiting;
    float packetRateHz = 0.0f;
    std::uint64_t packetsReceived = 0;
    std::uint64_t invalidPackets = 0;
    std::uint16_t port = 5005;
};

struct VisionWriteMask {
    bool pitch = true;
    bool roll = true;
    bool yaw = true;
    bool throttle = true;
};

class VisionUdpInput {
public:
    explicit VisionUdpInput(VisionUdpConfig config = {});
    ~VisionUdpInput();

    VisionUdpInput(const VisionUdpInput&) = delete;
    VisionUdpInput& operator=(const VisionUdpInput&) = delete;

    bool Initialize();
    void Shutdown() noexcept;

    void Update(ControlState& state,
                float dt,
                bool writeToControlState = true,
                bool freezeFlightControls = false,
                VisionWriteMask mask = {}) noexcept;

    void SyncThrottle(float throttle) noexcept;
    void Reset() noexcept;

    VisionUdpConfig& GetMutableConfig() noexcept;
    const VisionUdpConfig& GetConfig() const noexcept;
    VisionUdpTelemetry GetTelemetry() const noexcept;

private:
    static constexpr std::uintptr_t kInvalidSocket = ~std::uintptr_t{0};

    VisionUdpConfig config_;
    std::uintptr_t socketHandle_ = kInvalidSocket;
    bool winsockInitialized_ = false;

    VisionLinkStatus status_ = VisionLinkStatus::Waiting;
    bool hasReceivedAnyPacket_ = false;
    float timeSinceLastPacket_ = 0.0f;
    double clockSeconds_ = 0.0;

    float rawPitch_ = 0.0f;
    float rawRoll_ = 0.0f;
    float rawYaw_ = 0.0f;
    float rawThrottle_ = 0.0f;

    float filteredPitch_ = 0.0f;
    float filteredRoll_ = 0.0f;
    float filteredYaw_ = 0.0f;
    float filteredThrottle_ = 0.0f;

    std::deque<double> recentPacketTimes_;
    std::uint64_t packetsReceived_ = 0;
    std::uint64_t invalidPackets_ = 0;
};

}  // namespace airframe
