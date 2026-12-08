#pragma once

#include "forge/core/Math.hpp"

#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

namespace forge::net {

struct ActorSnapshotState {
    std::uint32_t entityId{0};
    float x{0.0f};
    float y{0.0f};
    float z{0.0f};
    float yaw{0.0f};
    std::uint8_t hp{100};
    std::uint8_t alive{1};
    std::uint8_t weaponId{0};
    std::uint8_t flags{0};
};

struct NetWorldPacket {
    std::uint32_t sequence{0};
    float serverTime{0.0f};
    float safeZoneRadius{80.0f};
    std::vector<ActorSnapshotState> actors;

    [[nodiscard]] std::vector<std::uint8_t> Encode() const;
    [[nodiscard]] static bool Decode(const std::uint8_t* data,
                                     std::size_t size,
                                     NetWorldPacket& outPacket);
};

struct ClientInputPacket {
    std::uint32_t clientSeq{0};
    float moveX{0.0f};
    float moveZ{0.0f};
    float yaw{0.0f};
    std::uint8_t fire{0};
    std::uint8_t jump{0};

    [[nodiscard]] std::vector<std::uint8_t> Encode() const;
    [[nodiscard]] static bool Decode(const std::uint8_t* data,
                                     std::size_t size,
                                     ClientInputPacket& outPacket);
};

/// @brief 100 ms snapshot interpolation buffer for smooth remote actor playback.
class SnapshotBuffer {
public:
    explicit SnapshotBuffer(float interpDelaySec = 0.10f) : m_delaySec(interpDelaySec) {}

    void PushSnapshot(const NetWorldPacket& pkt);
    [[nodiscard]] bool SampleActor(std::uint32_t entityId,
                                   float localClockSec,
                                   ActorSnapshotState& outState) const;
    void Clear() { m_history.clear(); }
    [[nodiscard]] std::size_t Count() const { return m_history.size(); }

private:
    float m_delaySec{0.10f};
    std::deque<NetWorldPacket> m_history;
};

/// @brief Non-blocking cross-platform UDP socket + LAN Host/Client session manager.
class LanSession {
public:
    LanSession();
    ~LanSession();

    LanSession(const LanSession&) = delete;
    LanSession& operator=(const LanSession&) = delete;

    bool StartHost(std::uint16_t port = 27015);
    bool ConnectClient(const std::string& hostIp, std::uint16_t hostPort = 27015);
    void Shutdown();

    [[nodiscard]] bool IsActive() const;
    [[nodiscard]] bool IsHost() const { return m_isHost; }
    [[nodiscard]] std::uint16_t LocalPort() const;
    [[nodiscard]] std::size_t PeerCount() const { return m_peers.size(); }

    void BroadcastSnapshot(const NetWorldPacket& pkt);
    void SendInput(const ClientInputPacket& input);
    void PollPackets(std::vector<NetWorldPacket>& outSnapshots,
                     std::vector<ClientInputPacket>& outInputs);

private:
    struct Impl;
    struct PeerAddr {
        std::string ip;
        std::uint16_t port{0};
    };

    std::unique_ptr<Impl> m_impl;
    bool m_isHost{false};
    std::string m_remoteIp{"127.0.0.1"};
    std::uint16_t m_remotePort{27015};
    std::vector<PeerAddr> m_peers;
};

} // namespace forge::net
