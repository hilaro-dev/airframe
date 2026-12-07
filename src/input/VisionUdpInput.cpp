#include "input/VisionUdpInput.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace airframe {

namespace {

#ifdef _WIN32
using NativeSocket = SOCKET;
void CloseNativeSocket(NativeSocket s) noexcept {
    closesocket(s);
}
#else
using NativeSocket = int;
void CloseNativeSocket(NativeSocket s) noexcept {
    close(s);
}
#endif

float MoveToward(float current, float target, float maxDelta) noexcept {
    if (maxDelta <= 0.0f) {
        return current;
    }
    const float diff = target - current;
    if (std::fabs(diff) <= maxDelta) {
        return target;
    }
    return current + ((diff > 0.0f) ? maxDelta : -maxDelta);
}

float ApplySignedDeadzone(float value, float deadzone) noexcept {
    const float clamped = std::clamp(value, -1.0f, 1.0f);
    if (deadzone <= 0.0f) {
        return clamped;
    }
    const float mag = std::fabs(clamped);
    if (mag <= deadzone) {
        return 0.0f;
    }
    const float rescaled = (mag - deadzone) / std::max(1.0f - deadzone, 1e-4f);
    return (clamped >= 0.0f) ? rescaled : -rescaled;
}

float ApplyThrottleDeadzone(float value, float deadzone) noexcept {
    const float clamped = std::clamp(value, 0.0f, 1.0f);
    if (deadzone <= 0.0f) {
        return clamped;
    }
    if (clamped <= deadzone) {
        return 0.0f;
    }
    return std::clamp((clamped - deadzone) / std::max(1.0f - deadzone, 1e-4f), 0.0f, 1.0f);
}

const char* SkipWhitespace(const char* p) noexcept {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
        ++p;
    }
    return p;
}

bool TryParsePacket(const char* buffer,
                    float& outPitch,
                    float& outRoll,
                    float& outYaw,
                    float& outThrottle) noexcept {
    if (buffer == nullptr) {
        return false;
    }

    float values[4]{0.0f, 0.0f, 0.0f, 0.0f};
    const char* cursor = buffer;

    for (int i = 0; i < 4; ++i) {
        cursor = SkipWhitespace(cursor);
        char* endPtr = nullptr;
        const float parsed = std::strtof(cursor, &endPtr);
        if (endPtr == cursor || !std::isfinite(parsed)) {
            return false;
        }
        values[i] = parsed;
        cursor = SkipWhitespace(endPtr);

        if (i < 3) {
            if (*cursor != ',') {
                return false;
            }
            ++cursor;
        }
    }

    cursor = SkipWhitespace(cursor);
    if (*cursor != '\0') {
        return false;
    }

    outPitch = std::clamp(values[0], -1.0f, 1.0f);
    outRoll = std::clamp(values[1], -1.0f, 1.0f);
    outYaw = std::clamp(values[2], -1.0f, 1.0f);
    outThrottle = std::clamp(values[3], 0.0f, 1.0f);
    return true;
}

}  // namespace

VisionUdpInput::VisionUdpInput(VisionUdpConfig config)
    : config_(std::move(config)) {}

VisionUdpInput::~VisionUdpInput() {
    Shutdown();
}

bool VisionUdpInput::Initialize() {
    if (socketHandle_ != kInvalidSocket || winsockInitialized_) {
        Shutdown();
    }

#ifdef _WIN32
    WSADATA wsaData{};
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        status_ = VisionLinkStatus::BindError;
        return false;
    }
    winsockInitialized_ = true;

    const NativeSocket sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock == INVALID_SOCKET) {
        Shutdown();
        status_ = VisionLinkStatus::BindError;
        return false;
    }
#else
    const NativeSocket sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        status_ = VisionLinkStatus::BindError;
        return false;
    }
#endif

    const int reuseAddr = 1;
    setsockopt(
        sock,
        SOL_SOCKET,
        SO_REUSEADDR,
        reinterpret_cast<const char*>(&reuseAddr),
        sizeof(reuseAddr));

#ifdef _WIN32
    u_long nonBlocking = 1;
    if (ioctlsocket(sock, FIONBIO, &nonBlocking) != 0) {
        CloseNativeSocket(sock);
        Shutdown();
        status_ = VisionLinkStatus::BindError;
        return false;
    }
#else
    const int flags = fcntl(sock, F_GETFL, 0);
    if (flags < 0 || fcntl(sock, F_SETFL, flags | O_NONBLOCK) < 0) {
        CloseNativeSocket(sock);
        status_ = VisionLinkStatus::BindError;
        return false;
    }
#endif

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(config_.port);
    if (inet_pton(AF_INET, config_.bindAddress.c_str(), &addr.sin_addr) != 1) {
        CloseNativeSocket(sock);
        Shutdown();
        status_ = VisionLinkStatus::BindError;
        return false;
    }

    if (bind(sock, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
        CloseNativeSocket(sock);
        Shutdown();
        status_ = VisionLinkStatus::BindError;
        return false;
    }

    socketHandle_ = static_cast<std::uintptr_t>(sock);
    status_ = VisionLinkStatus::Waiting;
    hasReceivedAnyPacket_ = false;
    timeSinceLastPacket_ = 0.0f;
    return true;
}

void VisionUdpInput::Shutdown() noexcept {
    if (socketHandle_ != kInvalidSocket) {
        CloseNativeSocket(static_cast<NativeSocket>(socketHandle_));
        socketHandle_ = kInvalidSocket;
    }

#ifdef _WIN32
    if (winsockInitialized_) {
        WSACleanup();
        winsockInitialized_ = false;
    }
#endif
}

void VisionUdpInput::Update(ControlState& state,
                            float dt,
                            bool writeToControlState,
                            bool freezeFlightControls,
                            VisionWriteMask mask) noexcept {
    const float safeDt = std::max(0.0f, dt);
    clockSeconds_ += static_cast<double>(safeDt);

    bool receivedValidThisStep = false;

    if (socketHandle_ != kInvalidSocket) {
        const NativeSocket sock = static_cast<NativeSocket>(socketHandle_);
        char buffer[256];
        constexpr int kMaxPacketsPerStep = 256;

        for (int iter = 0; iter < kMaxPacketsPerStep; ++iter) {
            const int bytesReceived = static_cast<int>(recvfrom(
                sock,
                buffer,
                static_cast<int>(sizeof(buffer) - 1),
                0,
                nullptr,
                nullptr));

            if (bytesReceived > 0) {
                buffer[bytesReceived] = '\0';
                float p = 0.0f;
                float r = 0.0f;
                float y = 0.0f;
                float t = 0.0f;
                if (TryParsePacket(buffer, p, r, y, t)) {
                    rawPitch_ = p;
                    rawRoll_ = r;
                    rawYaw_ = y;
                    rawThrottle_ = t;
                    receivedValidThisStep = true;
                    ++packetsReceived_;
                    recentPacketTimes_.push_back(clockSeconds_);
                } else {
                    ++invalidPackets_;
                }
                continue;
            }

            if (bytesReceived == 0) {
                ++invalidPackets_;
                continue;
            }

#ifdef _WIN32
            const int err = WSAGetLastError();
            if (err == WSAEWOULDBLOCK) {
                break;
            }
            if (err == WSAECONNRESET) {
                continue;
            }
            break;
#else
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                break;
            }
            if (errno == EINTR) {
                continue;
            }
            break;
#endif
        }
    }

    while (!recentPacketTimes_.empty() && (clockSeconds_ - recentPacketTimes_.front()) > 1.0) {
        recentPacketTimes_.pop_front();
    }

    const float timeout = std::max(0.05f, config_.timeoutSeconds);
    if (socketHandle_ == kInvalidSocket) {
        status_ = VisionLinkStatus::BindError;
        recentPacketTimes_.clear();
    } else if (receivedValidThisStep) {
        hasReceivedAnyPacket_ = true;
        timeSinceLastPacket_ = 0.0f;
        status_ = VisionLinkStatus::Connected;
    } else {
        timeSinceLastPacket_ += safeDt;
        if (hasReceivedAnyPacket_ && timeSinceLastPacket_ > timeout) {
            status_ = VisionLinkStatus::Disconnected;
            recentPacketTimes_.clear();
        } else if (!hasReceivedAnyPacket_) {
            status_ = VisionLinkStatus::Waiting;
        } else {
            status_ = VisionLinkStatus::Connected;
        }
    }

    const float deadzone = std::clamp(config_.deadzone, 0.0f, 0.45f);
    const float smoothing = std::clamp(config_.smoothing, 0.0f, 0.95f);

    if (status_ == VisionLinkStatus::Connected && hasReceivedAnyPacket_) {
        const float targetPitch = ApplySignedDeadzone(rawPitch_, deadzone);
        const float targetRoll = ApplySignedDeadzone(rawRoll_, deadzone);
        const float targetYaw = ApplySignedDeadzone(rawYaw_, deadzone);
        const float targetThrottle = ApplyThrottleDeadzone(rawThrottle_, deadzone);

        const float alpha = (smoothing <= 0.001f)
            ? 1.0f
            : (1.0f - std::pow(smoothing, safeDt * 60.0f));

        filteredPitch_ += (targetPitch - filteredPitch_) * alpha;
        filteredRoll_ += (targetRoll - filteredRoll_) * alpha;
        filteredYaw_ += (targetYaw - filteredYaw_) * alpha;
        filteredThrottle_ += (targetThrottle - filteredThrottle_) * alpha;
    } else {
        const float returnDelta = std::max(0.0f, config_.failsafeReturnRate) * safeDt;
        filteredPitch_ = MoveToward(filteredPitch_, 0.0f, returnDelta);
        filteredRoll_ = MoveToward(filteredRoll_, 0.0f, returnDelta);
        filteredYaw_ = MoveToward(filteredYaw_, 0.0f, returnDelta);
    }

    if (writeToControlState && !freezeFlightControls) {
        if (mask.pitch) {
            state.pitch = filteredPitch_;
        }
        if (mask.roll) {
            state.roll = filteredRoll_;
        }
        if (mask.yaw) {
            state.yaw = filteredYaw_;
        }
        if (mask.throttle) {
            state.throttle = filteredThrottle_;
        }
        state.Clamp();
    }
}

void VisionUdpInput::SyncThrottle(float throttle) noexcept {
    const float clamped = std::clamp(throttle, 0.0f, 1.0f);
    rawThrottle_ = clamped;
    filteredThrottle_ = clamped;
}

void VisionUdpInput::Reset() noexcept {
    hasReceivedAnyPacket_ = false;
    timeSinceLastPacket_ = 0.0f;
    rawPitch_ = 0.0f;
    rawRoll_ = 0.0f;
    rawYaw_ = 0.0f;
    rawThrottle_ = 0.0f;
    filteredPitch_ = 0.0f;
    filteredRoll_ = 0.0f;
    filteredYaw_ = 0.0f;
    filteredThrottle_ = 0.0f;
    recentPacketTimes_.clear();
    status_ = (socketHandle_ != kInvalidSocket)
        ? VisionLinkStatus::Waiting
        : VisionLinkStatus::BindError;
}

VisionUdpConfig& VisionUdpInput::GetMutableConfig() noexcept {
    return config_;
}

const VisionUdpConfig& VisionUdpInput::GetConfig() const noexcept {
    return config_;
}

VisionUdpTelemetry VisionUdpInput::GetTelemetry() const noexcept {
    VisionUdpTelemetry telemetry{};
    telemetry.status = status_;
    telemetry.packetRateHz =
        (status_ == VisionLinkStatus::Connected)
            ? static_cast<float>(recentPacketTimes_.size())
            : 0.0f;
    telemetry.packetsReceived = packetsReceived_;
    telemetry.invalidPackets = invalidPackets_;
    telemetry.port = config_.port;
    return telemetry;
}

}  // namespace airframe
