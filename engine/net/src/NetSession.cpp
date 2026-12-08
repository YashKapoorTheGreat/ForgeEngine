#include "forge/net/NetSession.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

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
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace forge::net {

namespace {

constexpr std::uint32_t kMagicWorld = 0x464E5731U; // FNW1
constexpr std::uint32_t kMagicInput = 0x464E4931U; // FNI1

template <typename T>
void AppendPod(std::vector<std::uint8_t>& buf, const T& val) {
    const auto* ptr = reinterpret_cast<const std::uint8_t*>(&val);
    buf.insert(buf.end(), ptr, ptr + sizeof(T));
}

template <typename T>
bool ReadPod(const std::uint8_t* data, std::size_t size, std::size_t& offset, T& out) {
    if (offset + sizeof(T) > size) {
        return false;
    }
    std::memcpy(&out, data + offset, sizeof(T));
    offset += sizeof(T);
    return true;
}

float LerpAngleRad(float a, float b, float t) {
    float diff = std::fmod(b - a + 3.14159265f, 6.2831853f) - 3.14159265f;
    if (diff < -3.14159265f) diff += 6.2831853f;
    return a + diff * t;
}

} // namespace

std::vector<std::uint8_t> NetWorldPacket::Encode() const {
    std::vector<std::uint8_t> out;
    out.reserve(32ULL + actors.size() * sizeof(ActorSnapshotState));
    AppendPod(out, kMagicWorld);
    AppendPod(out, sequence);
    AppendPod(out, serverTime);
    AppendPod(out, safeZoneRadius);
    const std::uint16_t count = static_cast<std::uint16_t>(std::min<std::size_t>(actors.size(), 64ULL));
    AppendPod(out, count);
    for (std::uint16_t i = 0; i < count; ++i) {
        AppendPod(out, actors[i]);
    }
    return out;
}

bool NetWorldPacket::Decode(const std::uint8_t* data,
                            std::size_t size,
                            NetWorldPacket& outPacket) {
    if (data == nullptr) return false;
    std::size_t off = 0;
    std::uint32_t magic = 0;
    if (!ReadPod(data, size, off, magic) || magic != kMagicWorld) {
        return false;
    }
    if (!ReadPod(data, size, off, outPacket.sequence) ||
        !ReadPod(data, size, off, outPacket.serverTime) ||
        !ReadPod(data, size, off, outPacket.safeZoneRadius)) {
        return false;
    }
    std::uint16_t count = 0;
    if (!ReadPod(data, size, off, count) || count > 64U) {
        return false;
    }
    outPacket.actors.resize(count);
    for (std::uint16_t i = 0; i < count; ++i) {
        if (!ReadPod(data, size, off, outPacket.actors[i])) {
            return false;
        }
    }
    return true;
}

std::vector<std::uint8_t> ClientInputPacket::Encode() const {
    std::vector<std::uint8_t> out;
    AppendPod(out, kMagicInput);
    AppendPod(out, clientSeq);
    AppendPod(out, moveX);
    AppendPod(out, moveZ);
    AppendPod(out, yaw);
    AppendPod(out, fire);
    AppendPod(out, jump);
    return out;
}

bool ClientInputPacket::Decode(const std::uint8_t* data,
                               std::size_t size,
                               ClientInputPacket& outPacket) {
    if (data == nullptr) return false;
    std::size_t off = 0;
    std::uint32_t magic = 0;
    if (!ReadPod(data, size, off, magic) || magic != kMagicInput) {
        return false;
    }
    return ReadPod(data, size, off, outPacket.clientSeq) &&
           ReadPod(data, size, off, outPacket.moveX) &&
           ReadPod(data, size, off, outPacket.moveZ) &&
           ReadPod(data, size, off, outPacket.yaw) &&
           ReadPod(data, size, off, outPacket.fire) &&
           ReadPod(data, size, off, outPacket.jump);
}

void SnapshotBuffer::PushSnapshot(const NetWorldPacket& pkt) {
    if (!m_history.empty() && pkt.serverTime <= m_history.back().serverTime) {
        return;
    }
    m_history.push_back(pkt);
    while (m_history.size() > 32ULL) {
        m_history.pop_front();
    }
}

bool SnapshotBuffer::SampleActor(std::uint32_t entityId,
                                 float localClockSec,
                                 ActorSnapshotState& outState) const {
    if (m_history.empty()) {
        return false;
    }
    const float targetTime = localClockSec - m_delaySec;
    auto findActor = [&](const NetWorldPacket& pkt, ActorSnapshotState& st) -> bool {
        for (const auto& a : pkt.actors) {
            if (a.entityId == entityId) {
                st = a;
                return true;
            }
        }
        return false;
    };

    if (m_history.size() == 1ULL || targetTime <= m_history.front().serverTime) {
        return findActor(m_history.front(), outState);
    }
    if (targetTime >= m_history.back().serverTime) {
        return findActor(m_history.back(), outState);
    }

    for (std::size_t i = 0; i + 1ULL < m_history.size(); ++i) {
        const auto& a = m_history[i];
        const auto& b = m_history[i + 1ULL];
        if (targetTime >= a.serverTime && targetTime <= b.serverTime) {
            ActorSnapshotState sa, sb;
            if (!findActor(a, sa) || !findActor(b, sb)) {
                return findActor(b, outState) || findActor(a, outState);
            }
            const float span = std::max(0.0001f, b.serverTime - a.serverTime);
            const float t = std::clamp((targetTime - a.serverTime) / span, 0.0f, 1.0f);
            outState = sb;
            outState.x = sa.x + (sb.x - sa.x) * t;
            outState.y = sa.y + (sb.y - sa.y) * t;
            outState.z = sa.z + (sb.z - sa.z) * t;
            outState.yaw = LerpAngleRad(sa.yaw, sb.yaw, t);
            return true;
        }
    }
    return findActor(m_history.back(), outState);
}

struct LanSession::Impl {
#ifdef _WIN32
    SOCKET sock{INVALID_SOCKET};
    bool wsaInit{false};
#else
    int sock{-1};
#endif

    bool InitSocket(std::uint16_t bindPort) {
        CloseSocket();
#ifdef _WIN32
        WSADATA wsa{};
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
            return false;
        }
        wsaInit = true;
        sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (sock == INVALID_SOCKET) {
            CloseSocket();
            return false;
        }
        u_long nb = 1;
        ioctlsocket(sock, FIONBIO, &nb);
#else
        sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (sock < 0) {
            return false;
        }
        const int flags = fcntl(sock, F_GETFL, 0);
        fcntl(sock, F_SETFL, flags | O_NONBLOCK);
#endif
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(static_cast<std::uint32_t>(INADDR_ANY));
        addr.sin_port = htons(bindPort);
        if (bind(sock, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
            CloseSocket();
            return false;
        }
        return true;
    }

    void CloseSocket() {
#ifdef _WIN32
        if (sock != INVALID_SOCKET) {
            closesocket(sock);
            sock = INVALID_SOCKET;
        }
        if (wsaInit) {
            WSACleanup();
            wsaInit = false;
        }
#else
        if (sock >= 0) {
            close(sock);
            sock = -1;
        }
#endif
    }

    [[nodiscard]] bool Valid() const {
#ifdef _WIN32
        return sock != INVALID_SOCKET;
#else
        return sock >= 0;
#endif
    }

    [[nodiscard]] std::uint16_t BoundPort() const {
        if (!Valid()) return 0;
        sockaddr_in addr{};
#ifdef _WIN32
        int len = sizeof(addr);
#else
        socklen_t len = sizeof(addr);
#endif
        if (getsockname(sock, reinterpret_cast<sockaddr*>(&addr), &len) == 0) {
            return ntohs(addr.sin_port);
        }
        return 0;
    }

    void SendTo(const std::string& ip, std::uint16_t port, const std::vector<std::uint8_t>& bytes) {
        if (!Valid() || bytes.empty()) return;
        sockaddr_in dst{};
        dst.sin_family = AF_INET;
        dst.sin_port = htons(port);
        inet_pton(AF_INET, ip.c_str(), &dst.sin_addr);
#ifdef _WIN32
        sendto(sock, reinterpret_cast<const char*>(bytes.data()), static_cast<int>(bytes.size()), 0,
               reinterpret_cast<const sockaddr*>(&dst), sizeof(dst));
#else
        sendto(sock, bytes.data(), bytes.size(), 0, reinterpret_cast<const sockaddr*>(&dst),
               sizeof(dst));
#endif
    }
};

LanSession::LanSession() : m_impl(std::make_unique<Impl>()) {}
LanSession::~LanSession() { Shutdown(); }

bool LanSession::StartHost(std::uint16_t port) {
    Shutdown();
    m_isHost = true;
    return m_impl->InitSocket(port);
}

bool LanSession::ConnectClient(const std::string& hostIp, std::uint16_t hostPort) {
    Shutdown();
    m_isHost = false;
    m_remoteIp = hostIp;
    m_remotePort = hostPort;
    return m_impl->InitSocket(0);
}

void LanSession::Shutdown() {
    m_peers.clear();
    m_impl->CloseSocket();
}

bool LanSession::IsActive() const {
    return m_impl->Valid();
}

std::uint16_t LanSession::LocalPort() const {
    return m_impl->BoundPort();
}

void LanSession::BroadcastSnapshot(const NetWorldPacket& pkt) {
    if (!m_impl->Valid() || m_peers.empty()) return;
    const auto bytes = pkt.Encode();
    for (const auto& p : m_peers) {
        m_impl->SendTo(p.ip, p.port, bytes);
    }
}

void LanSession::SendInput(const ClientInputPacket& input) {
    if (!m_impl->Valid()) return;
    m_impl->SendTo(m_remoteIp, m_remotePort, input.Encode());
}

void LanSession::PollPackets(std::vector<NetWorldPacket>& outSnapshots,
                             std::vector<ClientInputPacket>& outInputs) {
    outSnapshots.clear();
    outInputs.clear();
    if (!m_impl->Valid()) return;

    std::array<std::uint8_t, 2048> buf{};
    for (int iter = 0; iter < 32; ++iter) {
        sockaddr_in src{};
#ifdef _WIN32
        int srcLen = sizeof(src);
        const int r = recvfrom(m_impl->sock, reinterpret_cast<char*>(buf.data()),
                               static_cast<int>(buf.size()), 0,
                               reinterpret_cast<sockaddr*>(&src), &srcLen);
#else
        socklen_t srcLen = sizeof(src);
        const ssize_t r = recvfrom(m_impl->sock, buf.data(), buf.size(), 0,
                                   reinterpret_cast<sockaddr*>(&src), &srcLen);
#endif
        if (r <= 0) {
            break;
        }
        const std::size_t nBytes = static_cast<std::size_t>(r);

        char ipStr[INET_ADDRSTRLEN]{};
        inet_ntop(AF_INET, &src.sin_addr, ipStr, sizeof(ipStr));
        const std::uint16_t srcPort = ntohs(src.sin_port);

        NetWorldPacket wp;
        if (NetWorldPacket::Decode(buf.data(), nBytes, wp)) {
            outSnapshots.push_back(std::move(wp));
            continue;
        }
        ClientInputPacket cip;
        if (ClientInputPacket::Decode(buf.data(), nBytes, cip)) {
            if (m_isHost) {
                const bool known = std::any_of(m_peers.begin(), m_peers.end(), [&](const PeerAddr& p) {
                    return p.ip == ipStr && p.port == srcPort;
                });
                if (!known && m_peers.size() < 16ULL) {
                    m_peers.push_back({ipStr, srcPort});
                }
            }
            outInputs.push_back(cip);
        }
    }
}

} // namespace forge::net
