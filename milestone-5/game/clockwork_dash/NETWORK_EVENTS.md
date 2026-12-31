# Milestone 4 — 1.2: Networked event management

Clockwork Dash uses a server-centric event model in `server` / `client` mode.

- Pressing R raises `race_restart_request` in the client EventManager. SceneClient
  serializes it in the selected text or binary encoding and sends it over ZeroMQ.
- The server queues and handles that event, uses the connection-assigned source ID
  to check ownership, rejects requests for another player or a downed runner, and
  restarts the authoritative runner. It broadcasts a `race_notice` with kind `restart`.
- Each side shares only what it sends: clients share `race_restart_request`, the
  server shares `race_notice`. `AllowClientEvents` permits only restart requests,
  with exactly one object reference owned by the connection's player and no delay.
  Forged death/spawn events and malformed fields are rejected before dispatch.
- Server death and spawn handlers also raise `race_notice` events with the affected
  object and cause/spawn data, as do collisions that change the race (`meeting` is
  `hazard`, `stomp` or `bump`). Landings and wall bumps stay on the server. Clients
  handle notices through their EventManager; a death notice triggers the affected
  player's screen flash. Notifications do not rerun physics or respawns on clients.
- Movement continues to use input snapshots. The CS client removes the R bit from
  those snapshots so a restart is performed only through its network event.
- The dash is an input chord (Down with a direction). The engine's `ChordEvents` finds
  it in the client's own input events; its handler holds a `DASH` button, which reaches
  the server in the input snapshots like running and jumping. The server starts one
  dash per press, and clients see it in the runner's replicated `Dash` component.
- The replay's kill cam (Part 1.3) is set off by the network in this mode. A client
  does not simulate its runner, so it never raises a `death` of its own. Its
  `RaceReplay` waits instead for a `race_notice` of kind `death` that is `remote` and
  came from the server (`source == SOURCE_LOCAL`), and then schedules `replay_play`
  locally. The race is not paused for a client, and recording goes on during playback.
  `screenshots/fig05_killcam.png` and `fig09_network_event_log.txt` show one run.
- Fallen cogs (`FallenCogs.hpp`) are the server's too. A death drops a networked `cog`
  object, which reaches clients in the world snapshots. The server's `cog_drop`,
  `cog_taken` and `cog_rust` events become `race_notice`s of those kinds, naming the
  cog, the runner (`other`), who dropped it (`from`) and who took it (`by`). A client's
  `cog_taken` notice shows a banner. Clients never create, take or rust a cog.

Build from the repository root:

```sh
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build -j 4
```

Run these in separate terminals, then press R or fall into a pit:

```sh
./build/clockwork_dash server --event-log
./build/clockwork_dash client --event-log
./build/clockwork_dash client --event-log
```

The logs show routed requests and handled remote notifications. The other client
sees the runner restart/respawn. `clockwork_network_tests` exercises four real
clients with text/binary encoding and full/delta snapshots, verifies event delivery,
restart effects and ownership rejection. The supplied engine package omits its
standalone tests, so validation uses the game's integration suites.

For another computer, run `./build/clockwork_dash client --host SERVER_ADDRESS`.
The server listens on the configured base port, base+1, and base+100+player ID.
Hostname/IPv4 connections are supported; the multi-machine setup has not been
physically tested.

## Delivery and timing

Client/server events use `EVENT_SEND` / `EVENT_ACK` and `EVENT_POLL` / `EVENTS`
messages over the existing request/reply connection, in text or binary encoding.
A timed-out request socket reconnects. Retries retain their IDs; the server skips
already accepted or rejected IDs. Each client acknowledges notifications only after
retaining them locally. Duplicates are suppressed, and missed polls recover retained
notifications independently of dropped world snapshots.

Receipt polls run at most 30 Hz on wall time and do not take the server world lock.
Already-received events are checked on every tick. Requests remain synchronous, so a
polling tick still pays network round-trip latency; other ticks skip the poll.

A poll includes the server game time, tic size and effective rate. Clients estimate
the current server time with half the measured round-trip delay and compare it with
each event's server-assigned due timestamp. Late delivery does not restart the full
delay. Polls refresh pause/speed state. Accuracy remains limited by polling latency
and asymmetric network delay; this is not lockstep simulation.

Retention is bounded to 8,192 notifications per client, and wire batches to 256
events. If a client falls beyond retention it receives an explicit gap error; the
game stops with an explanation and must reconnect. Pending local notifications apply
backpressure to receipt acknowledgements. Retention is in memory for the current
connection, not durable storage across crashes or reconnects. A late joiner gets the
current world, not historical events.

## Event-manager controls

`SetLimits(maxQueued, maxPerHandle)` defaults to 65,536 queued events and 1,024
handlers' events per Handle call. Zero disables the corresponding limit. Overflow
rejects the new event (`Raise` returns 0 and `RejectedCount` increments), without
evicting existing work or forwarding it to the network router. Successfully routed
events return their sequence number. The budget counts events, not individual handler callbacks;
it does not preempt an expensive callback.

`Cancel(sequence)` removes a pending local event, including a selected but not yet
dispatched event. It does not recall events already sent to other machines.
`RespawnEvents::CancelRespawn(object)` cancels a queued spawn before a manual reset;
destroying that system also cancels its pending spawns. Game restarts continue to
reject downed runners, preserving existing gameplay.

Rejected spawns are retried by `RespawnEvents::Update()` once queue capacity is
available, without adding another death. Their delay begins when the retry is queued.

The game always prints handler failures to stderr, even without `--event-log`.
Throwing handlers are counted in `HandlerFailureCount`; other handlers and queued
events continue. `SetErrorHandler` optionally reports the exception. The handling
context is restored even if the reporter throws.

The game tests cover event-driven input, collision/death/spawn chains, replay
controls, practice pause/resume, cog-rust cancellation, forged messages, ownership
checks, disconnects and four multiplayer configurations. They do not replace the
engine's omitted transport and queue stress tests. A socket-prohibited environment
skips the multiplayer suite with exit code 77, which is not a passing network run.
