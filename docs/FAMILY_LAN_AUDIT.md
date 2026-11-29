# Family LAN Transport Audit

Verified 2026-11-25 with the standalone Asio 1.30.2 runtime dependency.

## Architecture

- `ITransport` remains the gameplay boundary. `InMemoryTransport` is unchanged and remains the default offline path.
- `SocketServer` listens on a requested address/port and creates one `SocketServerTransport` per accepted actor. `SocketClientTransport` connects by host and port. Both endpoints implement the complete current `ITransport` surface.
- The framed, little-endian TCP protocol has a four-byte bounded payload length and explicit message kinds for input, player state, zone changes, mobs, drops, dialogue prompts, and dialogue replies. Dynamic counts and strings are bounded before allocation.
- A listener defaults to loopback for safe local tests. A family host can explicitly bind a LAN interface or `0.0.0.0`; client connections use the selected host address.
- Standalone Asio supplies the cross-platform socket layer; shared gameplay code contains no platform-specific socket headers.

## Automated evidence

`socket_transport_headless` opens a real loopback listener and verifies:

- two clients join as independent server sessions;
- simultaneous action packets and distinct player snapshots do not cross actors;
- zone, mob, drop, dialogue, and dialogue-reply payloads round-trip without changing values;
- two characters retain different progress records after reopening SQLite;
- disconnect is detected and cleaned up;
- a replacement client reconnects and sends an action while the other actor remains connected.

The host sandbox denies local socket creation, so this test is run with local-network permission. The rest of the suite, including all offline and protected UI tests, does not require sockets.

## Remaining device audit

The protocol and session endpoints are implemented, but the required second physical Windows/Linux/macOS device is not available to this automated workspace. The final human checklist retains the two-device firewall, address selection, disconnect, and reconnect exercise. No claim is made that a second physical device was tested here.
