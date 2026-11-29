# Otono v95 Server Compatibility Audit

Status: server trace, deterministic Java oracle, production-codec comparison, migration-ticket tests, independent C++20 codec, live Java/C++ interoperability, live login-to-SetField migration, server roster UI, and initial field preview complete, 2026-11-25. Otono production code was not changed.

## Scope and evidence

This document describes the client-facing connection path in the local Otono v95/Kinoko Java server. It is a behavioral specification for a future independent C++20 adapter, not permission to copy the Java implementation.

Primary evidence inspected:

- `server/node/Node.java`, `LoginServerNode.java`, and `ChannelServerNode.java`
- `server/netty/PacketChannelInitializer.java`, `PacketEncoder.java`, `PacketDecoder.java`, and `PacketHandler.java`
- `util/crypto/MapleCrypto.java`, `ShandaCrypto.java`, and `IGCipher.java`
- `packet/stage/LoginPacket.java`
- `handler/stage/LoginHandler.java` and `MigrationHandler.java`
- central-server migration handlers and `MigrationStorage.java`
- the bundled native client's packet wrapper and login-packet hook

The imported baseline identifies the server source as `iw2d/kinoko` revision `dea78001549e06623fa9fdfdba736c110ec7c488` and the native client as `iw2d/kinoko_client` revision `7c2d6020daeda041efd8151221785af4f1bdba37`. No top-level server license file was found in this first pass, so reuse and redistribution terms must be resolved before copying any implementation into another project.

## Process topology

The external game client does not connect directly to one durable world socket.

```text
native or compatible client
  | TCP 8484
  v
LoginServerNode ---- internal plain central protocol ----> CentralServerNode :8282
  |                                                        |
  | SelectCharacterResult supplies channel IPv4 + port     | stores a 5-second migration ticket
  v                                                        |
client closes/replaces login connection                    |
  | TCP 8585 + channelId                                   |
  v                                                        v
ChannelServerNode <--- internal plain central protocol -----
  |
  v
authoritative field, NPC, quest, combat, inventory, and persistence handlers
```

Defaults are game version 95, patch string `"1"`, locale 8, login port 8484, central port 8282, and channel base port 8585. The launcher can override advertised hosts and server settings.

## Connection acceptance and handshake

1. `Node.startServer` creates a Netty NIO server with `TCP_NODELAY` and `SO_KEEPALIVE`.
2. Login and Channel nodes install the same `PacketChannelInitializer`, differing only in their opcode handler map.
3. The initializer generates two independent random four-byte IVs:
   - `recvIv`: state used by the server to decode client-to-server packets.
   - `sendIv`: state used by the server to encode server-to-client packets.
4. It installs either the encrypted codec pair or the diagnostic `PLAIN_TRAFFIC` pair.
5. It refuses the connection if the accepting node has not finished initialization.
6. It creates a `Client`, generates an eight-byte `clientKey`, writes the plaintext connect packet, and stores the client in the channel attribute used by subsequent codec and handler calls.
7. The connect payload is length-prefixed and contains, in little-endian order:
   - `uint16 gameVersion` = 95
   - `uint16 patchLength`, followed by ASCII patch bytes (`"1"`)
   - four-byte client send IV (the server's `recvIv`)
   - four-byte client receive IV (the server's `sendIv`)
   - `uint8 locale` = 8

The initial handshake is not protected by the stateful game cipher. The exact Netty timing of setting the client attribute immediately after `writeAndFlush` should be captured in a deterministic harness rather than assumed from source ordering.

## Encrypted packet framing

Every post-handshake packet is a four-byte header followed by the encrypted payload. Integers and packet fields are little-endian.

### Client to server

The decoder expects:

```text
rawSeq  = little_endian_u16(header[0..1])
version = rawSeq XOR little_endian_u16(iv[2..3])
length  = header[0..1] XOR header[2..3], interpreted as little-endian u16
```

`version` must equal 95. A mismatch schedules the client for closure. Once `length` bytes are buffered, the server performs:

1. AES-derived XOR stream (`MapleCrypto.crypt`) using the current receive IV.
2. Shanda decryption, three forward/reverse rounds.
3. IV update with the four-byte `IGCipher.innoHash` transformation.
4. Dispatch of the resulting plaintext packet.

### Server to client

The encoder computes:

```text
sendVersion = 0xFFFF - 95 = 0xFFA0
rawSeq      = little_endian_u16(iv[2..3]) XOR sendVersion
dataLen     = plaintext_length XOR rawSeq
header      = little_endian_u16(rawSeq) || little_endian_u16(dataLen)
```

It then performs:

1. Shanda encryption, three forward/reverse rounds.
2. The same AES-derived XOR stream with the current send IV.
3. IV update with `IGCipher.innoHash`.
4. Write encrypted payload after the header.

Send and receive IVs advance independently once per complete packet. A fixture is incomplete unless it records direction, pre-packet IV, plaintext, header, encrypted bytes, and expected post-packet IV.

## AES-derived stream details

- AES key material is the server's 32-byte `AES_USER_KEY`; Java initializes `AES/ECB/NoPadding` with it.
- A 16-byte block is filled by repeating the current four-byte IV four times.
- The block is repeatedly AES-encrypted and XORed with payload bytes.
- The first payload segment is at most `0x5B0` bytes; subsequent segments are at most `0x5B4` bytes.
- The IV is not updated inside `MapleCrypto.crypt`; it advances once after the entire packet.

The C++ adapter must reproduce Java byte overflow, unsigned masking, and rotate behavior exactly in the Shanda and IV-update steps.

## Plaintext packet dispatch

The first two plaintext bytes are a little-endian opcode. `PacketHandler` maps the opcode through `InHeader`, then invokes a registered static handler on the server's per-client executor. Unknown and known-but-unhandled opcodes are logged and ignored rather than passed through.

Login accepts the login/client handlers. Channel accepts migration, field, NPC, mob, movement, attack, skill, inventory, cash-shop, and other world handlers. This division is important: the C++ client must switch opcode expectations when it replaces the Login connection with the Channel connection.

Core incoming opcodes observed in this path:

| Value | Name | Connection |
|---:|---|---|
| 1 | `CheckPassword` | Login |
| 4/11 | `WorldInfoRequest` / `WorldRequest` | Login |
| 5 | `SelectWorld` | Login |
| 19 | `SelectCharacter` | Login |
| 20 | `MigrateIn` | Channel |
| 25 | `AliveAck` | Both/shared client handler |

The corresponding outgoing values begin with `CheckPasswordResult=0`, `WorldInformation=10`, `SelectWorldResult=11`, and `SelectCharacterResult=12`. A complete generated opcode table should be a later audit artifact rather than a hand-maintained partial list.

## Login-to-channel workflow

1. Connect to Login port and parse the plaintext handshake.
2. Initialize independent send and receive cipher states.
3. Send encrypted `CheckPassword` containing two length-prefixed ASCII strings, a 16-byte machine ID, game-room integer, game-start mode, world and channel bytes, and a four-byte partner code.
4. On successful authentication, retain the eight-byte `clientKey` returned by `CheckPasswordResult`.
5. Request world information. The Login node obtains current channel records from Central.
6. Send `SelectWorld`; the server validates world/channel, account ownership, and connected state, then returns the character list.
7. Send the applicable character/PIC request. Login creates a five-second `MigrationInfo` containing channel, account, character, machine ID, and client key and submits it to Central.
8. Central stores the one-use migration record and returns the selected Channel node's advertised IPv4 address and port.
9. Login returns that endpoint in `SelectCharacterResult`.
10. The client opens a new TCP connection to Channel and receives a fresh handshake with fresh IVs. Cipher state is not carried across sockets.
11. The client sends encrypted `MigrateIn`: character ID, the same 16-byte machine ID, two fixed status bytes, and the same eight-byte client key.
12. Channel asks Central to atomically consume the migration record. Central verifies channel, account, character, machine ID, client key, and expiry.
13. Channel loads the account and character, rejects duplicates or ownership mismatches, creates the authoritative `User`, registers it, then begins field initialization.

The migration ticket is indexed by account, expires after five seconds, and is removed only after a successful exact match. Reconnect testing must therefore control time and distinguish a fresh retry from replaying an already consumed ticket.

## Existing test coverage and gaps

The inherited Java coverage only proved that Shanda encrypt followed by decrypt restores one 16-byte buffer. The new test-only `kinoko.protocol` oracle now covers:

- exact plaintext handshake bytes;
- fixed client-to-server and server-to-client encrypted golden vectors;
- expected post-packet IVs;
- zero, one-byte, AES-block-edge, `0x5B0`/`0x5B4` segment-edge, and multi-segment payloads;
- fragmented headers, fragmented payloads, and coalesced packets;
- invalid sequence and truncated-length rejection;
- fresh reconnect state;
- byte-for-byte agreement between the oracle and the production Netty encoder;
- production Netty decoding of oracle-generated, fragmented/coalesced frames across consecutive IV states.
- exact migration-ticket matching for channel, account, character, 16-byte machine ID, and eight-byte client key;
- migration expiry and replacement, account isolation, rejection of a second live ticket, and single-use replay rejection.
- an actual loopback TCP exchange that validates plaintext handshake delivery, deliberately fragmented client frames, encrypted responses, disconnect, and a second connection with fresh IV state.

The remaining gaps are:

- decoding remote users and live field object updates beyond the initial NPC/controller packet set;
- authoritative portal, combat, NPC, inventory, quest, and persistence integration.

The handshake bytes themselves are locked down, but an actual socket-level handshake lifecycle is not yet tested.

`PlainPacketDecoder` also returns immediately after reading a header, even when the payload is already buffered. This may be intentional Netty re-entry behavior, but it deserves a regression test and must not be copied as an assumed protocol rule.

## Clean-room implementation boundary

The future Standalone adapter should be written from this specification and verified against external fixtures. Production C++ should not include Java source, Java bytecode, or server classes. The reference harness can remain in the Otono server repository or a clearly separated test-only location.

Do not record or commit usernames, passwords, PICs, machine identifiers, client keys from real accounts, SQLite rows, or reusable session material. Generate synthetic values for fixtures. If a live trace becomes necessary, capture at the decrypted packet boundary using a disposable account, redact it immediately, and retain only the sanitized deterministic fixture.

## Recommended next analysis milestone

1. Decode remote-user entry and movement plus live mob, reactor, and drop packets.
2. Replace locally predicted field objects with their server-owned counterparts.
3. Add portal and combat requests one vertical slice at a time with sanitized wire fixtures.

## Verification record

- Focused protocol suite: 12 tests passed (`V95WireReferenceTest`, `ProductionCodecCompatibilityTest`, `MigrationStorageCompatibilityTest`, and `V95LoopbackCompatibilityTest`).
- The loopback test requires permission to open a local socket; its restricted-sandbox failure was `Permission denied: connect`, and the identical test passed when loopback access was allowed.
- Standalone `v95_codec_headless`: Java handshake and bidirectional frame vectors, post-packet state, AES segment boundaries, consecutive packets, invalid sequence, truncated frames, split headers/payloads, and coalesced TCP frames pass in independent C++20 code.
- Complete Standalone Debug build and CTest verification: 57/57 tests passed, including protected menu replay/captures and the existing loopback LAN transport.
- Separate-process interoperability: the Java oracle accepted a C++-encrypted request and the C++ `v95::Session` decoded a deliberately fragmented Java response; both ended at client IV `9374B162` and server IV `E124AE28`.
- Live local Otono probe: handshake v95/patch 1/locale 8, `CheckPassword` success, world 0 `Otono`, and five channels with IDs 0–4 decoded successfully. The probe used the disposable account supplied by the user, emitted no credentials or session keys, made no character changes, and stopped the server process it started.
- Live `SelectWorldResult` decoded two saved characters and the account's three-slot limit without retaining account or character identifiers.
- Live selection of the disposable character verified secondary-password acceptance, a fresh channel handshake at the advertised endpoint, `MigrateIn` with matching synthetic machine ID/client key state, and receipt of authoritative `SetField` opcode 141. The probe sent no movement or gameplay input and stopped the server afterward.
- Live Standalone UI verification confirmed that the unchanged character-selection layout renders the server roster (`NelBot` and `dispoisable`) and their decoded avatar appearances. Server mode is selected by `v95_host`/`v95_port` in `config.lua`. Creation and deletion now use the server packet workflows documented below; destructive live verification remains limited to disposable characters.
- Standalone now decodes the leading `SetField` migration data—character identity, map, portal, field key, level/job, HP/MP, and experience—and uses the installed WZ entry to render that authoritative map at the selected portal.
- The channel socket is polled without blocking the render loop and answers `AliveReq`. The first observed post-entry packet set was opcodes 65, 140, 175, 311, 313, 398, 399, and 400 (friend state, macro data, quickslots, NPC entry/controller, key mappings, and pet-consume settings).
- Live Windows verification entered NelBot in map 910340700 with authoritative level 30 and HP/MP values, rendered the installed field and HUD, and retained the channel session.
- Local foothold prediction now emits opcode 44 `UserMove` paths carrying the exact SetField field key, start/end position, velocity, foothold, native stance, and elapsed time. The server treats its field CRC comparison as diagnostic-only; Standalone sends zero rather than embedding a server-specific map checksum.
- Server-backed movement now keeps a `ServerMovementState` authority snapshot separate from the locally predicted `WorldServer` snapshot. Render, interaction requests, and `UserMove` paths consume prediction; server vitals update both view snapshots, while an explicit field reset is the only current position authority boundary. The state boundary is covered by `server_movement_headless` and leaves correction/reconciliation policy for the next protocol slice.
- Server-owned NPC snapshots now follow entry (311), leave (312), controller change (313), and movement (314) packets by object ID. Standalone renders that live set with the installed NPC archive instead of duplicating the static map-life list in server mode.
- Drop entry (322) and leave (324) packets are decoded into object-ID keyed snapshots. Visual drop integration remains pending a live drop fixture.
- Unbuffed remote characters now follow enter (179), leave (180), and movement (210) packets and render from their transmitted avatar look. Remote characters with a non-empty 128-bit temporary-stat mask are intentionally ignored until every variable stat payload has fixture coverage.
- Server mobs now follow entry (284), leave (285), controller change (286), and movement (287) packets. Empty-temporary-stat mobs render from `Mob.wz` at server positions; unfamiliar templates and non-empty temporary-stat payloads are skipped safely until sanitized fixtures cover them.
- Non-meso server drops now render through the existing `Item.wz` drop renderer. Meso artwork and pickup requests remain pending.

### Verified client requests (current slice)

- `UserPortalScriptRequest` (112): field key byte, portal name string, player X/Y shorts.
- `UserMove` (44): the plaintext builder is covered by the sanitized
  `v95_movement_server_boundary.txt` fixture. The fixture parses the exact
  channel-handler boundary: reserved fields, SetField field key, diagnostic
  CRC slots, and a normal `MovePath` element with signed start/destination
  coordinates, velocity, foothold, native action, and elapsed time. No live
  account or session material is retained.
- `UserPortalTeleportRequest` (113): the same fields plus portal X/Y shorts. The Kinoko handler validates the request but leaves final position to subsequent `UserMove` packets.
- `DropPickUpRequest` (246): field key byte, update-time int, player X/Y shorts, drop object id int, client CRC int. Standalone now emits this packet for the nearest decoded non-meso or meso drop within 80 pixels when the default Pick Up binding (`C`) is pressed. Timestamp and CRC are deliberately zero because the local server handler does not use them.
- Standalone now emits a one-target, one-damage basic melee probe on `Z` using the complete fixed v95 header and hit-record shape. This is intentionally a low-impact protocol probe; authoritative damage, HP, defeat, EXP, and server response decoding remain pending validation.
- `SetField` decoding now accepts the non-migration form used by portal/script warps, death, and revive (map, portal, HP, and server timestamp) while retaining the migration character-data form.
- Unknown channel opcodes are retained as bounded diagnostics `(opcode, decrypted packet size)`; payload plaintext is not logged.
- `StatChanged` (30) is decoded for HP/MP, EXP, level, and job and merged into the active server field entry; unsupported inventory/temporary-stat fields remain safely bounded for later slices.
- `StatChanged` meso updates are also retained in the server-backed field entry.
- `UserSelectNpc` (63) is emitted from the nearest in-range decoded NPC when the remote field `E` binding is pressed: object id followed by player X/Y shorts. Script-message response decoding remains pending.
- `ScriptMessage` (363) decoding now accepts SAY, YES/NO, ACCEPT, MENU, TEXT, and NUMBER forms into a bounded server-dialog state; unsupported variants are rejected without mutating channel state.
- Server-backed HP/MP, level, and EXP updates are applied to the active simulation before HUD rendering; local prediction no longer retains stale vitals after a decoded `StatChanged` packet.
- Mob controller acknowledgements (288) are now bounded-decoded, including controller sequence, next-attack flag, MP, and skill command/level. Controller movement response emission remains pending.
- Server attack broadcasts (211–214) now decode character id, mob ids, action, critical flag, and damage records into a bounded attack-hit state; knockback/death/respawn result handling remains pending.
- Same-map non-migration `SetField` packets now reset the active simulation to the authoritative portal/spawn position, covering scripted warps, death, and revive without requiring a map reload.
- Local temporary-stat set/reset packets (31/32) now decode the reversed 128-bit wire mask, ordered option records, Dice/Blessing/Swallow tails, and supported two-state records.
- Migration `SetField` now decodes the flagged `CharacterData` snapshot through mesos, inventory capacities, equipped/cash/dragon/mechanic equipment, all five bag categories, skills, cooldowns, active quests, and completed quests. Item bodies cover equip, bundle, rechargeable, cash, and pet layouts without retaining item serial numbers.
- Incremental inventory operations (28) decode new equip/bundle/pet bodies, quantity changes, moves, removals, and equipment growth records and merge them into the in-memory server snapshot. No server item state is written to SQLite.
- Skill changes (35), cooldown changes (276), macro initialization (140), quickslots (175), and all 89 function-key records (398) are bounded-decoded and retained as channel-session state.
- Quest-record messages (38, subtypes 1 and 11) merge started/progress/completed/deleted records into the active snapshot. Quest results (242, result types 6–18) are bounded-decoded, consumed once, and surfaced through the Quest Helper; the Quest Helper and Quest Log consume the active server quest records.
- NPC quest interaction preserves the authoritative server sequence. Standalone emits `UserQuestRequest` action 4/5 to open the server quest script, advances ordinary pages with `ScriptAnswer`, and emits action 1/2 only after the server supplies confirmation message type 13. Cancellation never mutates local quest state; inventory, meso, EXP, and level rewards remain authoritative through their normal server update packets.
- The existing Equipment, Inventory, Stats, Skills, and Quest Log windows now have a server-only refresh path. The server field loop also feeds authoritative vitals to the HUD and active quest records to the Quest Helper. The pre-existing offline refresh path continues to read SQLite and is not used in server mode.
- Local teleports (234) retain their bounded decoder and authoritative-position reset behavior.
- Script answers require a matching active message type and consume the dialog state after one response, rejecting stale, duplicate, or invalid actions before transmission.
- Server-backed character selection now enables the already-audited Delete control. After the existing six-character client validation and destructive warning, it sends `DeleteCharacter` (24): PIC string followed by selected character ID. `DeleteCharacterResult` (15) must return the same ID plus result code; only code 0 removes the corresponding roster entry. Incorrect PIC and cancellation preserve the roster.
- Server-backed Create now uses the existing audited family, appearance, gender, and name screens. Final Accept sends `CreateNewCharacter` (22): name, race, sub-job, eight validated `MakeCharInfo` appearance/item IDs, and gender. The family mapping is Explorer `(1,0)`, Resistance `(0,0)`, Dual Blade `(1,1)`, Cygnus `(2,0)`, Aran `(3,0)`, and Evan `(4,0)`. A successful `CreateNewCharacterResult` (14) decodes the returned avatar into the live roster; failures leave the creation screen intact.
- `CreateNewCharacterResult` contains only `AvatarData`; unlike each `SelectWorldResult` roster row, it has no family/rank trailer. The two forms use an explicit decoder boundary so a successful creation cannot be mistaken for a truncated packet after the server has already committed it.
- Phase 3 verification: the complete graphics-enabled Standalone suite passed 65/65. Fresh `equipment`, `inventory`, `stats`, `skills`, and `quest_log` exports rendered their required archive textures at 800x600. A dedicated `server_popups_live_800` capture staged server inventory, vitals, mesos, job, skills/cooldown, macro, and active quest data through the production refresh path; its archive-backed output was inspected. A live inventory/quest mutation followed by relog remains a human audit item because no disposable-server mutation was performed during this implementation pass.

Sanitized state transcript (values that could identify or resume a session are intentionally omitted):

```text
Login TCP connected -> v95 handshake -> CheckPassword success
WorldInfoRequest -> world 0 and channels 0..4 -> SelectWorld(channel 0)
SelectWorldResult -> 2 characters / 3 slots -> CheckSPWRequest(disposable character)
SelectCharacterResult -> close Login socket
Channel TCP connected -> fresh v95 handshake -> MigrateIn
SetGender -> ResetTownPortal -> SetField -> close Channel socket
```
- Complete Java server suite with the installed WZ directory and local-loopback permission: 119 tests run, 117 passed, 2 existing soak/room tests skipped, 0 failures and 0 errors.
- The first unrestricted full-suite attempt failed only because the execution sandbox denied the existing Netty selector's internal loopback connection; rerunning with local-loopback permission passed.

## Open questions

- Confirm repository licensing before any source reuse; provenance alone is not a license grant.
- Confirm whether the future C++ client should reproduce the native client's machine-ID semantics or use a new stable, non-hardware identifier accepted by this private server.
- Decide whether secondary-password flows remain mandatory (`REQUIRE_SECONDARY_PASSWORD` currently defaults true).
- Capture a second-client observation to prove Standalone movement is broadcast with the expected final position and stance; the server deliberately does not echo a user's own movement packet back to that user.
- Determine whether server-specific opcode/value tables should be generated from a versioned protocol schema or implemented directly in the adapter.
- A real second process/socket test is needed before claiming interoperability; source inspection alone cannot establish it.
