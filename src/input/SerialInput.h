#pragma once

#include "core/ControlState.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>

namespace airframe {

enum class SerialLinkStatus : int {
    Disconnected = 0,
    Connected = 1
};

inline constexpr const char* SerialLinkStatusToString(SerialLinkStatus status) noexcept {
    switch (status) {
        case SerialLinkStatus::Disconnected:
            return "DISCONNECTED";
        case SerialLinkStatus::Connected:
            return "CONNECTED";
    }
    return "DISCONNECTED";
}

struct SerialInputConfig {
#ifdef _WIN32
    std::string portName = "COM3";
#else
    std::string portName = "/dev/ttyUSB0";
#endif
    std::uint32_t baudRate = 115200;
    float timeoutSeconds = 0.5f;
    float failsafeReturnRate = 4.0f;
};

struct SerialInputTelemetry {
    SerialLinkStatus status = SerialLinkStatus::Disconnected;
    bool portOpen = false;
    float packetRateHz = 0.0f;
    std::uint64_t packetsReceived = 0;
    std::uint64_t invalidPackets = 0;
    std::string activePort;
    std::string lastRawLine;
    std::string lastError;
};

class SerialInput {
public:
    explicit SerialInput(SerialInputConfig config = {});
    ~SerialInput();

    SerialInput(const SerialInput&) = delete;
    SerialInput& operator=(const SerialInput&) = delete;

    bool Connect(const std::string& portName);
    bool Connect();
    void Disconnect() noexcept;
    bool IsPortOpen() const noexcept;

    void Update(ControlState& state,
                float dt,
                bool writeToControlState = true,
                bool freezeFlightControls = false) noexcept;

    void SyncThrottle(float throttle) noexcept;
    void Reset() noexcept;

    SerialInputConfig& GetMutableConfig() noexcept;
    const SerialInputConfig& GetConfig() const noexcept;
    SerialInputTelemetry GetTelemetry() const noexcept;

private:
    struct SharedState {
        bool portOpen = false;
        bool hasReceivedPacket = false;
        std::chrono::steady_clock::time_point lastPacketTime{};

        float rawPitch = 0.0f;
        float rawRoll = 0.0f;
        float rawYaw = 0.0f;
        float rawThrottle = 0.0f;
        int pendingCameraToggles = 0;

        std::deque<std::chrono::steady_clock::time_point> recentPacketTimes;
        std::uint64_t packetsReceived = 0;
        std::uint64_t invalidPackets = 0;
        std::string activePort;
        std::string lastRawLine;
        std::string lastError;
    };

    void ReaderLoop() noexcept;
    void ClosePortHandle() noexcept;

    static constexpr std::intptr_t kInvalidPort = -1;

    SerialInputConfig config_;
    std::intptr_t portHandle_ = kInvalidPort;
    std::atomic<bool> stopRequested_{false};
    std::thread readerThread_;
    mutable std::mutex dataMutex_;
    SharedState shared_{};

    SerialLinkStatus status_ = SerialLinkStatus::Disconnected;
    float packetRateHz_ = 0.0f;
    float filteredPitch_ = 0.0f;
    float filteredRoll_ = 0.0f;
    float filteredYaw_ = 0.0f;
    float filteredThrottle_ = 0.0f;
};

}  // namespace airframe
