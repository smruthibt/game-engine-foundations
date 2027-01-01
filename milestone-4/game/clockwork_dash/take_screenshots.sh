#!/bin/sh
# Retakes the write-up's single-window figures (Figures 2, 4, 5, 7, 10 and 15) into
# game/clockwork_dash/screenshots/. take_grid_figures.py takes the four-window ones. Every figure
# comes from a client-server race: a headless server and two windowed clients on this
# machine. Client 1 (owner 0) joins first; client 2 (owner 1) joins half a second later,
# beside it, so both runners are on screen.
#
# Key presses are scripted with --keys, which holds keys between two times (seconds
# since that window opened). Scripted keys go through the engine's InputEvents exactly
# like real ones, so these are ordinary games. --shot-at picks the moment of a window's
# screenshot and --seconds when it leaves. Timings drift by a few milliseconds from run
# to run, so check each picture.
#
# Run from the milestone-4 folder after building:   sh game/clockwork_dash/take_screenshots.sh
set -e
GAME=./build/clockwork_dash
OUT=game/clockwork_dash/screenshots
LOGS=$(mktemp -d)
mkdir -p "$OUT"

# race PORT "CLIENT 1 FLAGS" "CLIENT 2 FLAGS": one race, every process logging its events.
# The flags hold no spaces inside a value, so the shell's word splitting is enough.
race() {
    port=$1
    "$GAME" server --port-base "$port" --seconds 20 --event-log > "$LOGS/server-$port.log" 2>&1 &
    server=$!
    sleep 1
    "$GAME" client --port-base "$port" --x 0 --y 40 --event-log $2 > "$LOGS/c1-$port.log" 2>&1 &
    c1=$!
    sleep 0.5
    "$GAME" client --port-base "$port" --x 700 --y 40 --event-log $3 > "$LOGS/c2-$port.log" 2>&1 &
    c2=$!
    wait $c1 $c2
    kill $server 2>/dev/null || true
    wait $server 2>/dev/null || true
}

# Client 1 shows both runners in the countdown; client 2 dashes with S+D.
race 8810 "--seconds 5 --shot-at 1.6 --screenshot $OUT/fig01_overview.png" \
          "--keys D@3.3-4,S@3.3-3.5 --seconds 4 --shot-at 3.44 --screenshot $OUT/fig02_dash_chord.png"
# Client 2 runs right and jumps into the first ledge from below. The server applies its
# input a little later than practice would, so the jump comes later than in a solo run.
race 8820 "--seconds 5" \
          "--keys D@3.1-3.9,Space@3.72-3.9 --seconds 4.5 --shot-at 3.85 --screenshot $OUT/fig03_collision_bump.png"
# Client 2 runs into the saw (its own view, write-up Figure 5); client 1 watches it respawn.
race 8830 "--seconds 7 --shot-at 6.3 --screenshot $OUT/fig06_spawn.png" \
          "--keys D@3.1-5.0 --seconds 8 --shot-at 4.94 --screenshot $OUT/fig04_death.png"
# Client 2 records a clip by hand (L twice), bumps the ledge, plays the clip (P) at 0.5x (1).
race 8850 "--seconds 7" \
          "--keys L@3.3-3.35,L@3.4-3.45,D@3.1-3.62,Space@3.55-3.75,P@4.5-4.55,1@4.6-4.65 --seconds 6 --shot-at 5.7 --screenshot $OUT/fig07_replay_half_speed.png"
# Client 1 presses R; client 2 runs into the saw and its kill cam starts from the server's notice.
# A downed runner blinks, so if fig05_killcam.png (write-up Figure 7) catches it unseen,
# move --shot-at by 0.05 s.
race 8840 "--keys R@4.3-4.4 --seconds 5.6 --screenshot $OUT/fig08_network_restart.png" \
          "--keys D@3.1-8 --seconds 10.9 --shot-at 10.54 --screenshot $OUT/fig05_killcam.png"
# Fallen cogs. Client 2 runs into the saw, and its death drops a cog there; a tap of D skips
# its kill cam so its window shows the cog by the saw (fig10). Client 1 then runs to the
# cog while the saw is at the far end of its 4 s sweep, takes it, and backs off (write-up Figure 15).
race 8860 "--keys D@7.2-8.8,A@8.8-9.15 --seconds 9.7 --shot-at 9.2 --screenshot $OUT/fig11_cog_taken.png" \
          "--keys D@3.1-5.0,D@5.7-5.72 --seconds 9.6 --shot-at 6.4 --screenshot $OUT/fig10_cog_dropped.png"

L="$OUT/fig09_network_event_log.txt"
S="$LOGS/server-8840.log"; C1="$LOGS/c1-8840.log"; C2="$LOGS/c2-8840.log"
{
echo "Clockwork Dash: one server and two clients, each run with --event-log (the run behind fig05 and fig08)."
echo "Client 1 (owner 0) presses R at 4.3 s; client 2 (owner 1) runs right into the first saw."
echo "Lines are grouped by process and picked out with grep: this is not one chronological trace."
echo "t   = the event's due time on that process's Timeline, in microseconds: when it became eligible, not when its handler ran (each process has its own clock)"
echo "p   = priority (0 high, 1 normal)"
echo "a   = age: 0 if raised outside a handler, else the age of the event being handled + 1"
echo "src = a client's owner id, or 'server': raised in this process, or, when marked remote, received from the server"
echo
echo "== Client 1: R becomes a request routed to the server; the server's answer comes back"
grep -E 'routed race_restart_request|handle race_notice.*kind=restart' "$C1" | head -2
echo
echo "== Server: checks the request against the sending connection, restarts the run, broadcasts"
grep -E 'handle (race_restart_request|race_notice.*kind=restart)' "$S" | head -2
echo
echo "== Server: client 2's runner meets the saw: collision, death, and the spawn 0.75 s later"
grep -E 'handle (collision|death|spawn) .*@39' "$S" | grep -v 'side=floor' | head -3
grep -E 'handle race_notice.*kind=(collision|death|spawn)' "$S" | head -3
echo
echo "== Client 2: the notices arrive as remote events; the death notice starts the kill cam"
grep -E 'handle (race_notice|replay_play|replay_finished)' "$C2" | head -5
} > "$L"
rm -rf "$LOGS"
echo "Figures written to $OUT"
