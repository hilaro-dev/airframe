#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef NOGDI
#define NOGDI
#endif
#ifndef NOUSER
#define NOUSER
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

#include "input/VisionFrameReceiver.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace airframe {

namespace {

#ifdef _WIN32
using NativeSocket = SOCKET;
constexpr NativeSocket kNativeInvalidSocket = INVALID_SOCKET;

void CloseNativeSocket(NativeSocket s) noexcept {
    closesocket(s);
}

bool SetNonBlocking(NativeSocket s) noexcept {
    u_long nonBlocking = 1;
    return ioctlsocket(s, FIONBIO, &nonBlocking) == 0;
}
#else
using NativeSocket = int;
constexpr NativeSocket kNativeInvalidSocket = -1;

void CloseNativeSocket(NativeSocket s) noexcept {
    close(s);
}

bool SetNonBlocking(NativeSocket s) noexcept {
    const int flags = fcntl(s, F_GETFL, 0);
    if (flags < 0) {
        return false;
    }
    return fcntl(s, F_SETFL, flags | O_NONBLOCK) == 0;
}
#endif

NativeSocket CreateNonBlockingUdpSocket() noexcept {
    const NativeSocket sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock == kNativeInvalidSocket) {
        return kNativeInvalidSocket;
    }
    if (!SetNonBlocking(sock)) {
        CloseNativeSocket(sock);
        return kNativeInvalidSocket;
    }
    return sock;
}

bool IsJpegBuffer(const std::vector<unsigned char>& bytes) noexcept {
    return bytes.size() >= 4 && bytes[0] == 0xFF && bytes[1] == 0xD8;
}

}  // namespace

VisionFrameReceiver::VisionFrameReceiver(VisionFrameConfig config)
    : config_(std::move(config)),
      recvBuffer_(kMaxDatagramBytes, 0) {
    latestPacket_.reserve(kMaxDatagramBytes);
}

VisionFrameReceiver::~VisionFrameReceiver() {
    Shutdown();
}

bool VisionFrameReceiver::Initialize() {
    Shutdown();

#ifdef _WIN32
    WSADATA wsaData{};
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        bindError_ = true;
        return false;
    }
    winsockInitialized_ = true;
#endif

    const NativeSocket cmdSock = CreateNonBlockingUdpSocket();
    if (cmdSock != kNativeInvalidSocket) {
        cmdSocket_ = static_cast<std::uintptr_t>(cmdSock);
    }

    const NativeSocket recvSock = CreateNonBlockingUdpSocket();
    if (recvSock == kNativeInvalidSocket) {
        bindError_ = true;
        return false;
    }

    const int reuseAddr = 1;
    setsockopt(
        recvSock,
        SOL_SOCKET,
        SO_REUSEADDR,
        reinterpret_cast<const char*>(&reuseAddr),
        sizeof(reuseAddr));

    const int rcvBufBytes = 262144;
    setsockopt(
        recvSock,
        SOL_SOCKET,
        SO_RCVBUF,
        reinterpret_cast<const char*>(&rcvBufBytes),
        sizeof(rcvBufBytes));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(config_.videoPort);
    if (inet_pton(AF_INET, config_.bindAddress.c_str(), &addr.sin_addr) != 1 ||
        bind(recvSock, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
        CloseNativeSocket(recvSock);
        bindError_ = true;
        return false;
    }

    recvSocket_ = static_cast<std::uintptr_t>(recvSock);
    bindError_ = false;
    hasReceivedFrame_ = false;
    hasReceivedAnyPacket_ = false;
    timeSinceLastFrame_ = 0.0f;
    timeSinceLastPacket_ = 0.0f;
    recentFrameTimes_.clear();
    return true;
}

void VisionFrameReceiver::Shutdown() noexcept {
    if (hasTexture_ && texture_.id != 0) {
        if (IsWindowReady()) {
            UnloadTexture(texture_);
        }
        texture_ = Texture2D{};
        hasTexture_ = false;
    }

    if (recvSocket_ != kInvalidSocket) {
        CloseNativeSocket(static_cast<NativeSocket>(recvSocket_));
        recvSocket_ = kInvalidSocket;
    }

    if (cmdSocket_ != kInvalidSocket) {
        CloseNativeSocket(static_cast<NativeSocket>(cmdSocket_));
        cmdSocket_ = kInvalidSocket;
    }

#ifdef _WIN32
    if (winsockInitialized_) {
        WSACleanup();
        winsockInitialized_ = false;
    }
#endif
}

void VisionFrameReceiver::Update(float dt, bool decodeEnabled) noexcept {
    const float safeDt = std::max(0.0f, dt);
    clockSeconds_ += static_cast<double>(safeDt);

    bool receivedPacketThisFrame = false;
    bool hasNewPacket = false;

    if (recvSocket_ != kInvalidSocket) {
        const NativeSocket sock = static_cast<NativeSocket>(recvSocket_);
        constexpr int kMaxPacketsPerStep = 64;

        for (int iter = 0; iter < kMaxPacketsPerStep; ++iter) {
#ifdef _WIN32
            const int bytesReceived = recvfrom(
                sock,
                reinterpret_cast<char*>(recvBuffer_.data()),
                static_cast<int>(recvBuffer_.size()),
                0,
                nullptr,
                nullptr);
#else
            const ssize_t bytesReceived = recvfrom(
                sock,
                recvBuffer_.data(),
                recvBuffer_.size(),
                0,
                nullptr,
                nullptr);
#endif
            if (bytesReceived > 0) {
                receivedPacketThisFrame = true;
                if (decodeEnabled) {
                    const auto packetSize = static_cast<std::size_t>(bytesReceived);
                    latestPacket_.assign(
                        recvBuffer_.begin(),
                        recvBuffer_.begin() + static_cast<std::ptrdiff_t>(packetSize));
                    hasNewPacket = true;
                }
                continue;
            }

            if (bytesReceived == 0) {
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
            if (err == WSAEMSGSIZE) {
                if (decodeEnabled) {
                    ++decodeErrors_;
                }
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

    bool decodedThisFrame = false;
    if (decodeEnabled && hasNewPacket) {
        if (!IsJpegBuffer(latestPacket_)) {
            ++decodeErrors_;
        } else {
            SetTraceLogLevel(LOG_WARNING);
            Image decoded = LoadImageFromMemory(
                ".jpg",
                latestPacket_.data(),
                static_cast<int>(latestPacket_.size()));
            SetTraceLogLevel(LOG_INFO);

            if (decoded.data != nullptr && decoded.width > 0 && decoded.height > 0) {
                const bool canReuseTexture =
                    hasTexture_ &&
                    texture_.id != 0 &&
                    texture_.width == decoded.width &&
                    texture_.height == decoded.height &&
                    texture_.format == decoded.format;

                if (canReuseTexture) {
                    UpdateTexture(texture_, decoded.data);
                    decodedThisFrame = true;
                } else {
                    if (hasTexture_ && texture_.id != 0 && IsWindowReady()) {
                        UnloadTexture(texture_);
                    }
                    texture_ = LoadTextureFromImage(decoded);
                    hasTexture_ = (texture_.id != 0);
                    if (hasTexture_) {
                        SetTextureFilter(texture_, TEXTURE_FILTER_BILINEAR);
                        decodedThisFrame = true;
                    } else {
                        ++decodeErrors_;
                    }
                }
                UnloadImage(decoded);
            } else {
                if (decoded.data != nullptr) {
                    UnloadImage(decoded);
                }
                ++decodeErrors_;
            }
        }
    }

    if (receivedPacketThisFrame) {
        hasReceivedAnyPacket_ = true;
        timeSinceLastPacket_ = 0.0f;
    } else {
        timeSinceLastPacket_ += safeDt;
    }

    if (decodedThisFrame) {
        hasReceivedFrame_ = true;
        timeSinceLastFrame_ = 0.0f;
        ++framesDecoded_;
        recentFrameTimes_.push_back(clockSeconds_);
    } else {
        timeSinceLastFrame_ += safeDt;
        const float timeout = std::max(0.1f, config_.timeoutSeconds);
        if (!decodeEnabled || timeSinceLastFrame_ > timeout) {
            recentFrameTimes_.clear();
        }
    }

    while (!recentFrameTimes_.empty() && (clockSeconds_ - recentFrameTimes_.front()) > 1.0) {
        recentFrameTimes_.pop_front();
    }
}

bool VisionFrameReceiver::SendCommand(const char* command) const noexcept {
    if (command == nullptr || command[0] == '\0' || cmdSocket_ == kInvalidSocket) {
        return false;
    }

    sockaddr_in dest{};
    dest.sin_family = AF_INET;
    dest.sin_port = htons(config_.commandPort);
    if (inet_pton(AF_INET, config_.commandHost.c_str(), &dest.sin_addr) != 1) {
        return false;
    }

    const NativeSocket sock = static_cast<NativeSocket>(cmdSocket_);
    const std::size_t cmdLen = std::strlen(command);

#ifdef _WIN32
    const int sent = sendto(
        sock,
        command,
        static_cast<int>(cmdLen),
        0,
        reinterpret_cast<const sockaddr*>(&dest),
        sizeof(dest));
    return sent > 0;
#else
    const ssize_t sent = sendto(
        sock,
        command,
        cmdLen,
        0,
        reinterpret_cast<const sockaddr*>(&dest),
        sizeof(dest));
    return sent > 0;
#endif
}

bool VisionFrameReceiver::SendCalibrate() const noexcept {
    return SendCommand("CALIBRATE");
}

bool VisionFrameReceiver::SendToggleMode() const noexcept {
    return SendCommand("TOGGLE_MODE");
}

VisionFrameView VisionFrameReceiver::GetView() const noexcept {
    const float timeout = std::max(0.1f, config_.timeoutSeconds);
    const bool live =
        !bindError_ &&
        hasTexture_ &&
        texture_.id != 0 &&
        hasReceivedFrame_ &&
        (timeSinceLastFrame_ <= timeout);

    VisionFrameView view{};
    view.texture = hasTexture_ ? &texture_ : nullptr;
    view.hasLiveFrame = live;
    view.hasRecentPackets =
        !bindError_ && hasReceivedAnyPacket_ && (timeSinceLastPacket_ <= timeout);
    view.bindError = bindError_;
    view.frameRateHz = live ? static_cast<float>(recentFrameTimes_.size()) : 0.0f;
    view.width = texture_.width;
    view.height = texture_.height;
    view.videoPort = config_.videoPort;
    view.commandPort = config_.commandPort;
    view.framesDecoded = framesDecoded_;
    view.decodeErrors = decodeErrors_;
    return view;
}

const VisionFrameConfig& VisionFrameReceiver::GetConfig() const noexcept {
    return config_;
}

}  // namespace airframe
