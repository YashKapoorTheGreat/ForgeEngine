# ADR-0005: Networking Layer via ENet

- **Status**: Accepted
- **Date**: 2026-12-07

## Context
Game 4 (3D Battle-Royale Shooter) requires a client/server UDP replication layer with reliable and unreliable channels and snapshot interpolation.

## Decision
Use **ENet** (MIT license) as the UDP transport inside `forge_net`, building our own replication protocol (snapshots, delta compression, interpolation buffer, client prediction) on top of ENet's reliable/unreliable channels.

## Consequences
- **Pros**: Lightweight, portable (Windows/Linux/macOS/Android), battle-tested reliable-UDP framing, zero heavy dependencies (unlike GameNetworkingSockets' protobuf/OpenSSL chain).
- **Cons**: No built-in DTLS encryption (acceptable for LAN/MVP; can be layered later if needed).
