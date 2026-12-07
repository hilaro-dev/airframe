#pragma once

#include "raylib.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace airframe {

struct VisionFrameConfig {
    std::string bindAddress = "127.0.0.1";
    std::uint16_t videoPort = 5006;
    std::string commandHost = "127.0.0.1";
    std::uint16_t commandPort = 5007;
    float timeoutSeconds = 1.0f;
};

struct VisionFrameView {
    const Texture2D* texture = nullptr;
    bool hasLiveFrame = false;
    bool hasRecentPackets = false;
    bool bindError = false;
    float frameRateHz = 0.0f;
    int width = 0;
    int height = 0;
    std::uint16_t videoPort = 5006;
    std::uint16_t commandPort = 5007;
    std::uint64_t framesDecoded = 0;
    std::uint64_t decodeErrors = 0;
};

class VisionFrameReceiver {
public:
    explicit VisionFrameReceiver(VisionFrameConfig config = {});
    ~VisionFrameReceiver();

    VisionFrameReceiver(const VisionFrameReceiver&) = delete;
    VisionFrameReceiver& operator=(const VisionFrameReceiver&) = delete;

    bool Initialize();
    void Shutdown() noexcept;

    void Update(float dt, bool decodeEnabled = true) noexcept;

    bool SendCommand(const char* command) const noexcept;
    bool SendCalibrate() const noexcept;
    bool SendToggleMode() const noexcept;

    VisionFrameView GetView() const noexcept;
    const VisionFrameConfig& GetConfig() const noexcept;

private:
    static constexpr std::uintptr_t kInvalidSocket = ~std::uintptr_t{0};
    static constexpr std::size_t kMaxDatagramBytes = 65536;

    VisionFrameConfig config_;
    std::uintptr_t recvSocket_ = kInvalidSocket;
    std::uintptr_t cmdSocket_ = kInvalidSocket;
    bool winsockInitialized_ = false;
    bool bindError_ = false;

    Texture2D texture_{};
    bool hasTexture_ = false;
    bool hasReceivedFrame_ = false;
    bool hasReceivedAnyPacket_ = false;
    float timeSinceLastFrame_ = 0.0f;
    float timeSinceLastPacket_ = 0.0f;
    double clockSeconds_ = 0.0;

    std::vector<unsigned char> recvBuffer_;
    std::vector<unsigned char> latestPacket_;
    std::deque<double> recentFrameTimes_;
    std::uint64_t framesDecoded_ = 0;
    std::uint64_t decodeErrors_ = 0;
};

}  // namespace airframe
