#include "input/SerialInput.h"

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
#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <utility>

namespace airframe {

namespace {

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

CameraMode NextCameraMode(CameraMode mode) noexcept {
    switch (mode) {
        case CameraMode::Chase:
            return CameraMode::Nose;
        case CameraMode::Nose:
            return CameraMode::Tower;
        case CameraMode::Tower:
            return CameraMode::Chase;
    }
    return CameraMode::Chase;
}

std::string TrimWhitespace(const std::string& text) {
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return {};
    }
    const std::size_t last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

std::string SanitizeForDisplay(const std::string& text) {
    std::string sanitized;
    sanitized.reserve(text.size());
    for (char c : text) {
        const unsigned char uc = static_cast<unsigned char>(c);
        sanitized.push_back((uc < 0x20U || uc > 0x7EU) ? '?' : c);
    }
    return sanitized;
}

const char* SkipWhitespace(const char* p) noexcept {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
        ++p;
    }
    return p;
}

bool TryParseSerialPacket(const char* buffer,
                          float& outPitch,
                          float& outRoll,
                          float& outYaw,
                          float& outThrottle,
                          int& outCamToggle) noexcept {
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

        if (*cursor != ',') {
            return false;
        }
        ++cursor;
    }

    cursor = SkipWhitespace(cursor);
    char* camEndPtr = nullptr;
    const float camToggleVal = std::strtof(cursor, &camEndPtr);
    if (camEndPtr == cursor || !std::isfinite(camToggleVal)) {
        return false;
    }

    int parsedCamToggle = 0;
    if (std::fabs(camToggleVal - 1.0f) <= 0.01f) {
        parsedCamToggle = 1;
    } else if (std::fabs(camToggleVal) <= 0.01f) {
        parsedCamToggle = 0;
    } else {
        return false;
    }

    cursor = SkipWhitespace(camEndPtr);
    if (*cursor != '\0') {
        return false;
    }

    outPitch = std::clamp(values[0], -1.0f, 1.0f);
    outRoll = std::clamp(values[1], -1.0f, 1.0f);
    outYaw = std::clamp(values[2], -1.0f, 1.0f);
    outThrottle = std::clamp(values[3], 0.0f, 1.0f);
    outCamToggle = parsedCamToggle;
    return true;
}

#ifdef _WIN32
bool IsFatalWin32SerialError(DWORD err) noexcept {
    switch (err) {
        case ERROR_ACCESS_DENIED:
        case ERROR_INVALID_HANDLE:
        case ERROR_BAD_COMMAND:
        case ERROR_GEN_FAILURE:
        case ERROR_OPERATION_ABORTED:
        case ERROR_DEVICE_NOT_CONNECTED:
            return true;
        default:
            return false;
    }
}
#else
speed_t BaudToPosixSpeed(std::uint32_t baudRate) noexcept {
    switch (baudRate) {
        case 9600:
            return B9600;
        case 19200:
            return B19200;
        case 38400:
            return B38400;
        case 57600:
            return B57600;
        case 115200:
            return B115200;
#ifdef B230400
        case 230400:
            return B230400;
#endif
        default:
            return B115200;
    }
}
#endif

}  // namespace

SerialInput::SerialInput(SerialInputConfig config)
    : config_(std::move(config)) {}

SerialInput::~SerialInput() {
    Disconnect();
}

bool SerialInput::Connect(const std::string& portName) {
    Disconnect();

    const std::string trimmedPort = TrimWhitespace(portName);
    if (trimmedPort.empty()) {
        std::lock_guard<std::mutex> lock(dataMutex_);
        shared_.lastError = "Serial port name cannot be empty.";
        return false;
    }

    config_.portName = trimmedPort;

#ifdef _WIN32
    std::string devicePath = trimmedPort;
    if (devicePath.rfind("\\\\.\\", 0) != 0 && devicePath.rfind("\\\\?\\", 0) != 0) {
        devicePath = "\\\\.\\" + devicePath;
    }

    HANDLE handle = CreateFileA(
        devicePath.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        0,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);

    if (handle == INVALID_HANDLE_VALUE) {
        const DWORD err = GetLastError();
        std::lock_guard<std::mutex> lock(dataMutex_);
        if (err == ERROR_ACCESS_DENIED) {
            shared_.lastError =
                "CreateFileA(" + devicePath + ") failed: GetLastError=" +
                std::to_string(err) + " (access denied / port busy)";
        } else if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) {
            shared_.lastError =
                "CreateFileA(" + devicePath + ") failed: GetLastError=" +
                std::to_string(err) + " (port not found)";
        } else {
            shared_.lastError =
                "CreateFileA(" + devicePath + ") failed: GetLastError=" +
                std::to_string(err);
        }
        return false;
    }

    SetupComm(handle, 4096, 4096);

    DCB dcb{};
    dcb.DCBlength = sizeof(DCB);
    if (!GetCommState(handle, &dcb)) {
        const DWORD err = GetLastError();
        CloseHandle(handle);
        std::lock_guard<std::mutex> lock(dataMutex_);
        shared_.lastError = "GetCommState failed: GetLastError=" + std::to_string(err);
        return false;
    }

    dcb.BaudRate = (config_.baudRate == 115200)
        ? CBR_115200
        : static_cast<DWORD>(config_.baudRate);
    dcb.ByteSize = 8;
    dcb.StopBits = ONESTOPBIT;
    dcb.Parity = NOPARITY;
    dcb.fBinary = TRUE;
    dcb.fParity = FALSE;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fOutxDsrFlow = FALSE;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fDsrSensitivity = FALSE;
    dcb.fTXContinueOnXoff = TRUE;
    dcb.fOutX = FALSE;
    dcb.fInX = FALSE;
    dcb.fErrorChar = FALSE;
    dcb.fNull = FALSE;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    dcb.fAbortOnError = FALSE;

    if (!SetCommState(handle, &dcb)) {
        const DWORD err = GetLastError();
        CloseHandle(handle);
        std::lock_guard<std::mutex> lock(dataMutex_);
        shared_.lastError = "SetCommState failed: GetLastError=" + std::to_string(err);
        return false;
    }

    EscapeCommFunction(handle, SETDTR);
    EscapeCommFunction(handle, SETRTS);

    COMMTIMEOUTS timeouts{};
    timeouts.ReadIntervalTimeout = MAXDWORD;
    timeouts.ReadTotalTimeoutMultiplier = 0;
    timeouts.ReadTotalTimeoutConstant = 10;
    timeouts.WriteTotalTimeoutMultiplier = 0;
    timeouts.WriteTotalTimeoutConstant = 10;

    if (!SetCommTimeouts(handle, &timeouts)) {
        const DWORD err = GetLastError();
        CloseHandle(handle);
        std::lock_guard<std::mutex> lock(dataMutex_);
        shared_.lastError = "SetCommTimeouts failed: GetLastError=" + std::to_string(err);
        return false;
    }

    PurgeComm(handle, PURGE_RXCLEAR | PURGE_TXCLEAR);
    DWORD commErrors = 0;
    ClearCommError(handle, &commErrors, nullptr);
    portHandle_ = reinterpret_cast<std::intptr_t>(handle);
#else
    const int fd = ::open(trimmedPort.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) {
        const int err = errno;
        std::lock_guard<std::mutex> lock(dataMutex_);
        if (err == EACCES || err == EPERM) {
            shared_.lastError = "Permission denied opening serial port.";
        } else if (err == ENOENT) {
            shared_.lastError = "Serial port not found.";
        } else if (err == EBUSY) {
            shared_.lastError = "Serial port busy (close Serial Monitor).";
        } else {
            shared_.lastError = std::string("Failed to open serial port: ") + std::strerror(err);
        }
        return false;
    }

    struct termios tty {};
    if (::tcgetattr(fd, &tty) != 0) {
        ::close(fd);
        std::lock_guard<std::mutex> lock(dataMutex_);
        shared_.lastError = "Failed to read serial termios settings.";
        return false;
    }

    const speed_t speed = BaudToPosixSpeed(config_.baudRate);
    ::cfsetispeed(&tty, speed);
    ::cfsetospeed(&tty, speed);

    tty.c_iflag &= ~static_cast<tcflag_t>(
        IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON | IXOFF | IXANY);
    tty.c_oflag &= ~static_cast<tcflag_t>(OPOST);
    tty.c_lflag &= ~static_cast<tcflag_t>(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
    tty.c_cflag &= ~static_cast<tcflag_t>(CSIZE | PARENB | CSTOPB);
#ifdef CRTSCTS
    tty.c_cflag &= ~static_cast<tcflag_t>(CRTSCTS);
#endif
    tty.c_cflag |= static_cast<tcflag_t>(CS8 | CREAD | CLOCAL);
    tty.c_cc[VMIN] = 0;
    tty.c_cc[VTIME] = 0;

    ::tcflush(fd, TCIOFLUSH);
    if (::tcsetattr(fd, TCSANOW, &tty) != 0) {
        ::close(fd);
        std::lock_guard<std::mutex> lock(dataMutex_);
        shared_.lastError = "Failed to apply serial port settings (115200 8N1).";
        return false;
    }

    portHandle_ = static_cast<std::intptr_t>(fd);
#endif

    {
        std::lock_guard<std::mutex> lock(dataMutex_);
        shared_.portOpen = true;
        shared_.hasReceivedPacket = false;
        shared_.pendingCameraToggles = 0;
        shared_.recentPacketTimes.clear();
        shared_.activePort = trimmedPort;
        shared_.lastRawLine.clear();
        shared_.lastError.clear();
    }

    stopRequested_.store(false, std::memory_order_release);
    readerThread_ = std::thread(&SerialInput::ReaderLoop, this);
    return true;
}

bool SerialInput::Connect() {
    return Connect(config_.portName);
}

void SerialInput::Disconnect() noexcept {
    stopRequested_.store(true, std::memory_order_release);
    if (readerThread_.joinable()) {
        readerThread_.join();
    }

    ClosePortHandle();

    {
        std::lock_guard<std::mutex> lock(dataMutex_);
        shared_.portOpen = false;
        shared_.hasReceivedPacket = false;
        shared_.pendingCameraToggles = 0;
        shared_.recentPacketTimes.clear();
        shared_.lastRawLine.clear();
        shared_.lastError.clear();
    }

    status_ = SerialLinkStatus::Disconnected;
    packetRateHz_ = 0.0f;
}

bool SerialInput::IsPortOpen() const noexcept {
    std::lock_guard<std::mutex> lock(dataMutex_);
    return shared_.portOpen;
}

void SerialInput::ClosePortHandle() noexcept {
    if (portHandle_ == kInvalidPort) {
        return;
    }
#ifdef _WIN32
    CloseHandle(reinterpret_cast<HANDLE>(portHandle_));
#else
    ::close(static_cast<int>(portHandle_));
#endif
    portHandle_ = kInvalidPort;
}

void SerialInput::ReaderLoop() noexcept {
    std::string lineBuffer;
    lineBuffer.reserve(128);
    bool discardUntilNewline = false;
    char chunk[256];

    while (!stopRequested_.load(std::memory_order_acquire)) {
        int bytesRead = 0;

#ifdef _WIN32
        HANDLE handle = reinterpret_cast<HANDLE>(portHandle_);
        DWORD winBytesRead = 0;
        if (!ReadFile(handle, chunk, static_cast<DWORD>(sizeof(chunk)), &winBytesRead, nullptr)) {
            const DWORD err = GetLastError();
            if (!IsFatalWin32SerialError(err)) {
                DWORD commErrors = 0;
                COMSTAT comStat{};
                if (ClearCommError(handle, &commErrors, &comStat)) {
                    {
                        std::lock_guard<std::mutex> lock(dataMutex_);
                        if (!stopRequested_.load(std::memory_order_acquire)) {
                            shared_.lastError =
                                "Transient ReadFile error: GetLastError=" + std::to_string(err);
                        }
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(5));
                    continue;
                }
            }

            ClosePortHandle();
            std::lock_guard<std::mutex> lock(dataMutex_);
            shared_.portOpen = false;
            if (!stopRequested_.load(std::memory_order_acquire)) {
                shared_.lastError = "ReadFile failed: GetLastError=" + std::to_string(err);
            }
            break;
        }
        if (winBytesRead == 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            continue;
        }
        bytesRead = static_cast<int>(winBytesRead);
#else
        const int fd = static_cast<int>(portHandle_);
        struct pollfd pfd {};
        pfd.fd = fd;
        pfd.events = POLLIN;

        const int pollResult = ::poll(&pfd, 1, 20);
        if (pollResult < 0) {
            if (errno == EINTR) {
                continue;
            }
            ClosePortHandle();
            std::lock_guard<std::mutex> lock(dataMutex_);
            shared_.portOpen = false;
            if (!stopRequested_.load(std::memory_order_acquire)) {
                shared_.lastError = "Serial poll error.";
            }
            break;
        }

        if (pollResult == 0) {
            continue;
        }

        if ((pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
            ClosePortHandle();
            std::lock_guard<std::mutex> lock(dataMutex_);
            shared_.portOpen = false;
            if (!stopRequested_.load(std::memory_order_acquire)) {
                shared_.lastError = "Serial device disconnected.";
            }
            break;
        }

        if ((pfd.revents & POLLIN) != 0) {
            const ssize_t n = ::read(fd, chunk, sizeof(chunk));
            if (n < 0) {
                if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
                    continue;
                }
                ClosePortHandle();
                std::lock_guard<std::mutex> lock(dataMutex_);
                shared_.portOpen = false;
                if (!stopRequested_.load(std::memory_order_acquire)) {
                    shared_.lastError = "Serial read failed.";
                }
                break;
            }
            if (n == 0) {
                ClosePortHandle();
                std::lock_guard<std::mutex> lock(dataMutex_);
                shared_.portOpen = false;
                if (!stopRequested_.load(std::memory_order_acquire)) {
                    shared_.lastError = "Serial device disconnected.";
                }
                break;
            }
            bytesRead = static_cast<int>(n);
        }
#endif

        for (int i = 0; i < bytesRead; ++i) {
            const char ch = chunk[i];
            if (ch == '\r') {
                continue;
            }

            if (ch == '\n') {
                if (discardUntilNewline) {
                    discardUntilNewline = false;
                    lineBuffer.clear();
                    continue;
                }

                const std::string trimmedLine = TrimWhitespace(lineBuffer);
                lineBuffer.clear();
                if (trimmedLine.empty()) {
                    continue;
                }

                const std::string displayLine = SanitizeForDisplay(trimmedLine);

                float p = 0.0f;
                float r = 0.0f;
                float y = 0.0f;
                float t = 0.0f;
                int camToggle = 0;
                const bool valid = TryParseSerialPacket(trimmedLine.c_str(), p, r, y, t, camToggle);

                const auto now = std::chrono::steady_clock::now();
                std::lock_guard<std::mutex> lock(dataMutex_);
                shared_.lastRawLine = displayLine;
                if (valid) {
                    shared_.rawPitch = p;
                    shared_.rawRoll = r;
                    shared_.rawYaw = y;
                    shared_.rawThrottle = t;
                    if (camToggle == 1) {
                        ++shared_.pendingCameraToggles;
                    }
                    shared_.hasReceivedPacket = true;
                    shared_.lastPacketTime = now;
                    ++shared_.packetsReceived;
                    shared_.lastError.clear();
                    shared_.recentPacketTimes.push_back(now);
                    while (!shared_.recentPacketTimes.empty() &&
                           std::chrono::duration<double>(
                               now - shared_.recentPacketTimes.front()).count() > 1.0) {
                        shared_.recentPacketTimes.pop_front();
                    }
                } else {
                    ++shared_.invalidPackets;
                    shared_.lastError = "Malformed packet (expected 5 CSV values)";
                }
                continue;
            }

            if (discardUntilNewline) {
                continue;
            }

            if (lineBuffer.size() >= 128) {
                discardUntilNewline = true;
                lineBuffer.clear();
                std::lock_guard<std::mutex> lock(dataMutex_);
                ++shared_.invalidPackets;
                continue;
            }

            lineBuffer.push_back(ch);
        }
    }
}

void SerialInput::Update(ControlState& state,
                         float dt,
                         bool writeToControlState,
                         bool freezeFlightControls) noexcept {
    const float safeDt = std::max(0.0f, dt);
    const auto now = std::chrono::steady_clock::now();

    bool portOpen = false;
    bool hasReceivedPacket = false;
    std::chrono::steady_clock::time_point lastPacketTime{};
    float rawPitch = 0.0f;
    float rawRoll = 0.0f;
    float rawYaw = 0.0f;
    float rawThrottle = 0.0f;
    int cameraToggles = 0;
    std::size_t recentCount = 0;

    {
        std::lock_guard<std::mutex> lock(dataMutex_);
        while (!shared_.recentPacketTimes.empty() &&
               std::chrono::duration<double>(
                   now - shared_.recentPacketTimes.front()).count() > 1.0) {
            shared_.recentPacketTimes.pop_front();
        }
        portOpen = shared_.portOpen;
        hasReceivedPacket = shared_.hasReceivedPacket;
        lastPacketTime = shared_.lastPacketTime;
        rawPitch = shared_.rawPitch;
        rawRoll = shared_.rawRoll;
        rawYaw = shared_.rawYaw;
        rawThrottle = shared_.rawThrottle;
        cameraToggles = shared_.pendingCameraToggles;
        shared_.pendingCameraToggles = 0;
        recentCount = shared_.recentPacketTimes.size();
    }

    const float timeout = std::max(0.05f, config_.timeoutSeconds);
    const float elapsed = hasReceivedPacket
        ? std::chrono::duration<float>(now - lastPacketTime).count()
        : std::numeric_limits<float>::infinity();

    if (portOpen && hasReceivedPacket && elapsed <= timeout) {
        status_ = SerialLinkStatus::Connected;
        packetRateHz_ = static_cast<float>(recentCount);
        filteredPitch_ = rawPitch;
        filteredRoll_ = rawRoll;
        filteredYaw_ = rawYaw;
        filteredThrottle_ = rawThrottle;
    } else {
        status_ = SerialLinkStatus::Disconnected;
        packetRateHz_ = 0.0f;
        const float returnDelta = std::max(0.0f, config_.failsafeReturnRate) * safeDt;
        filteredPitch_ = MoveToward(filteredPitch_, 0.0f, returnDelta);
        filteredRoll_ = MoveToward(filteredRoll_, 0.0f, returnDelta);
        filteredYaw_ = MoveToward(filteredYaw_, 0.0f, returnDelta);
    }

    if (writeToControlState) {
        for (int i = 0; i < cameraToggles; ++i) {
            state.cameraMode = NextCameraMode(state.cameraMode);
        }
        if (!freezeFlightControls) {
            state.pitch = filteredPitch_;
            state.roll = filteredRoll_;
            state.yaw = filteredYaw_;
            state.throttle = filteredThrottle_;
            state.Clamp();
        }
    }
}

void SerialInput::SyncThrottle(float throttle) noexcept {
    const float clamped = std::clamp(throttle, 0.0f, 1.0f);
    {
        std::lock_guard<std::mutex> lock(dataMutex_);
        shared_.rawThrottle = clamped;
    }
    filteredThrottle_ = clamped;
}

void SerialInput::Reset() noexcept {
    {
        std::lock_guard<std::mutex> lock(dataMutex_);
        shared_.rawPitch = 0.0f;
        shared_.rawRoll = 0.0f;
        shared_.rawYaw = 0.0f;
        shared_.rawThrottle = 0.0f;
        shared_.pendingCameraToggles = 0;
    }
    filteredPitch_ = 0.0f;
    filteredRoll_ = 0.0f;
    filteredYaw_ = 0.0f;
    filteredThrottle_ = 0.0f;
}

SerialInputConfig& SerialInput::GetMutableConfig() noexcept {
    return config_;
}

const SerialInputConfig& SerialInput::GetConfig() const noexcept {
    return config_;
}

SerialInputTelemetry SerialInput::GetTelemetry() const noexcept {
    SerialInputTelemetry telemetry{};
    const auto now = std::chrono::steady_clock::now();

    std::lock_guard<std::mutex> lock(dataMutex_);
    telemetry.portOpen = shared_.portOpen;
    telemetry.packetsReceived = shared_.packetsReceived;
    telemetry.invalidPackets = shared_.invalidPackets;
    telemetry.activePort = shared_.activePort;
    telemetry.lastRawLine = shared_.lastRawLine;
    telemetry.lastError = shared_.lastError;

    const float timeout = std::max(0.05f, config_.timeoutSeconds);
    const float elapsed = shared_.hasReceivedPacket
        ? std::chrono::duration<float>(now - shared_.lastPacketTime).count()
        : std::numeric_limits<float>::infinity();

    if (shared_.portOpen && shared_.hasReceivedPacket && elapsed <= timeout) {
        telemetry.status = SerialLinkStatus::Connected;
        std::size_t count = 0;
        for (const auto& t : shared_.recentPacketTimes) {
            if (std::chrono::duration<double>(now - t).count() <= 1.0) {
                ++count;
            }
        }
        telemetry.packetRateHz = static_cast<float>(count);
    } else {
        telemetry.status = SerialLinkStatus::Disconnected;
        telemetry.packetRateHz = 0.0f;
    }
    return telemetry;
}

}  // namespace airframe
