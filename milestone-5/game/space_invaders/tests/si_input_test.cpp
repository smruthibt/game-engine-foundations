// The turret's input through the engine: movement and fire from InputEvents,
// the dash from SequenceEvents double taps - its bounds, cooldown and
// rejections - and pause/resume/restart input hygiene.
#include "TestHarness.hpp"

using namespace si;
using sitest::Check;
using sitest::Harness;
using sitest::Near;

namespace {
constexpr SDL_Scancode LEFT = SDL_SCANCODE_LEFT;
constexpr SDL_Scancode RIGHT = SDL_SCANCODE_RIGHT;
constexpr SDL_Scancode FIRE = SDL_SCANCODE_SPACE;

// Left, Left: down one frame, up one frame, down one frame.
void DoubleTap(Harness &h, SDL_Scancode key) {
    h.Tap(key);
    h.Press(key);
    h.Step();
    h.Release(key);
}
} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("Input, dash and pause verification\n");
    const float center = (FIELD_LEFT + FIELD_RIGHT) * 0.5f - PLAYER_W * 0.5f;

    sitest::Section("Movement is frame-rate independent");
    {
        auto moved = [&](float dt) {
            Harness h;
            h.ToPlaying(dt);
            const float x0 = h.PlayerX();
            h.Press(RIGHT);
            h.Run(0.5, dt);
            return h.PlayerX() - x0;
        };
        const float a = moved(1.0f / 30.0f), b = moved(1.0f / 144.0f);
        Check(Near(a, 240.0f, 0.5) && Near(b, 240.0f, 0.5), "holding Right for 0.5 s moves 240 px at 30 and at 144 fps", a, b);
        Harness h;
        h.ToPlaying();
        h.Press(RIGHT);
        h.Run(5.0);
        Check(Near(h.G().PlayerBox().Right(), FIELD_RIGHT), "and the turret stops at the wall", h.G().PlayerBox().Right());
    }

    sitest::Section("A double tap dashes, through the engine's sequence events");
    {
        Harness h;
        h.ToPlaying();
        const float x0 = h.PlayerX();
        DoubleTap(h, LEFT);
        Check(h.G().Stats().dashes == 1 && h.G().Dashing(), "Left, Left: one dash, starting on the second press");
        h.Run(0.5);
        const float moved = x0 - h.PlayerX();
        Check(moved >= 280.0f && moved <= 280.0f + 3.0f * 8.0f + 0.5f,
              "it covers the dash distance (280 px) plus the few px the presses walked", moved);
        Check(h.G().DashCooldown() > 0.0f, "and starts the cooldown");
    }

    sitest::Section("A held key, slow taps, or two different keys are not a double tap");
    {
        Harness h;
        h.ToPlaying();
        h.Press(LEFT);
        h.Run(0.6);   // OS key repeat does not change the keyboard state: it is a held key
        h.Release(LEFT);
        h.Step();
        Check(h.G().Stats().dashes == 0 && h.G().Stats().dashRejectedCooldown == 0, "holding Left 0.6 s: no dash");
        h.Run(0.5);
        h.Tap(LEFT);
        h.Run(0.4);
        h.Tap(LEFT);
        Check(h.G().Stats().dashes == 0, "two taps 0.4 s apart (the gap is 0.25 s): no dash");
        h.Run(0.5);
        h.Tap(LEFT);
        h.Tap(RIGHT);
        Check(h.G().Stats().dashes == 0, "Left then Right: no dash");
        h.Run(0.5);
        h.Press(LEFT);
        h.Run(0.4);   // held for 0.4 s...
        h.Release(LEFT);
        h.Step();
        h.Press(LEFT);
        h.Step();
        h.Release(LEFT);
        Check(h.G().Stats().dashes == 0, "a long hold then a quick re-press: the gap is measured from press to press, so no dash");
    }

    sitest::Section("A triple tap is one dash");
    {
        Harness h;
        h.ToPlaying();
        h.Tap(RIGHT);
        h.Tap(RIGHT);
        h.Tap(RIGHT);
        Check(h.G().Stats().dashes == 1 && h.G().Stats().dashRejectedCooldown == 0,
              "the engine starts its history again after a match: one dash, no second attempt");
    }

    sitest::Section("The cooldown rejects a dash without being consumed");
    {
        Harness h;
        h.ToPlaying();
        DoubleTap(h, LEFT);
        h.Run(0.3);
        const float before = h.G().DashCooldown();
        DoubleTap(h, RIGHT);
        const float after = h.G().DashCooldown();
        Check(h.G().Stats().dashes == 1 && h.G().Stats().dashRejectedCooldown == 1, "a second dash inside the cooldown is rejected");
        Check(Near(after, before - 3.0f / 60.0f, 1e-4), "and the cooldown only ran down by the 3 frames that passed - not reset", before, after);
        h.Run(h.G().DashCooldown() + 0.05);
        DoubleTap(h, RIGHT);
        Check(h.G().Stats().dashes == 2, "once it is ready, the next double tap dashes");
    }

    sitest::Section("The dash stays inside the field");
    {
        Harness h;
        h.ToPlaying();
        h.G().DebugSetPlayerX(FIELD_LEFT);
        h.Step();
        DoubleTap(h, LEFT);
        Check(h.G().Stats().dashRejectedBlocked == 1 && h.G().Stats().dashes == 0 && h.G().DashCooldown() == 0.0f,
              "against the left wall: rejected, and the cooldown is untouched");
        DoubleTap(h, RIGHT);
        Check(h.G().Stats().dashes == 1, "so a dash the other way works at once");
        h.Run(2.0);
        h.G().DebugSetPlayerX(FIELD_LEFT + 100.0f);
        h.Step();
        Check(h.G().RequestDash(-1) == DashResult::Started, "100 px from the wall, a dash left starts");
        h.Run(0.5);
        Check(Near(h.PlayerX(), FIELD_LEFT, 0.01), "and ends exactly at the wall, not 280 px past it", h.PlayerX());
        h.Run(2.0);
        h.G().DebugSetPlayerX(FIELD_RIGHT - PLAYER_W - 50.0f);
        h.Step();
        h.G().RequestDash(1);
        h.Run(0.5);
        Check(Near(h.G().PlayerBox().Right(), FIELD_RIGHT), "the same at the right wall", h.G().PlayerBox().Right());
    }

    sitest::Section("The dash covers the same distance at any frame rate");
    {
        auto dashed = [&](float dt) {
            Harness h;
            h.ToPlaying(dt);
            const float x0 = h.PlayerX();
            h.G().RequestDash(1);
            h.Run(0.5, dt);
            return h.PlayerX() - x0;
        };
        const float a = dashed(1.0f / 30.0f), b = dashed(1.0f / 144.0f), c = dashed(0.05f);
        Check(Near(a, 280.0f, 0.05) && Near(b, 280.0f, 0.05) && Near(c, 280.0f, 0.05), "280 px at 30, 144 and 20 fps", a, b);
    }

    sitest::Section("No dash when the turret cannot move");
    {
        Harness h;
        Check(h.G().RequestDash(1) == DashResult::RejectedState, "on the title screen: rejected");
        h.ToPlaying();
        h.G().DebugSpawnProjectile(Team::Enemy, h.G().PlayerBox().Center(), {0.0f, 300.0f});
        h.Step();
        Check(h.G().PlayerDown(), "hit: the turret is down");
        DoubleTap(h, LEFT);
        Check(h.G().Stats().dashRejectedState == 1 && h.G().DashCooldown() == 0.0f, "a double tap while down is rejected, cooldown untouched");
    }

    sitest::Section("Fire: a controlled rate, the same at any frame rate");
    {
        auto shots = [&](float dt) {
            Harness h;
            h.ToPlaying(dt);
            h.Press(FIRE);
            // The press arrives one chord window (0.12 s) after the key goes
            // down; 3.25 s sits between the 11th shot (~3.13 s) and the 12th (~3.43 s).
            h.Run(3.25, dt);
            return h.G().Stats().shotsFired;
        };
        const int a = shots(1.0f / 30.0f), b = shots(1.0f / 144.0f);
        Check(a == b && a == 11, "holding Space 3.25 s: 11 shots, one per 0.30 s from the press, at 30 and at 144 fps", a, b);
        Harness h;
        h.ToPlaying();
        h.Press(FIRE);
        double waited = 0.0;
        while (h.G().Stats().shotsFired == 0 && waited < 1.0) {
            h.Step();
            waited += sitest::DT60;
        }
        Check(waited >= 0.12 - 1e-6 && waited <= 0.12 + 2.0 / 60.0,
              "the first shot waits one chord window (Space is in the strafe chords, so its press is delayed)", waited);
    }

    sitest::Section("Starting from the title with Space does not fire");
    {
        Harness h;
        h.Press(FIRE);
        h.Step();
        Check(h.G().State() == GameState::WaveIntro, "Space on the title starts wave 1 (through an input event)");
        h.RunUntil([&] { return h.G().State() == GameState::Playing; }, 10.0);
        h.Run(1.0);
        Check(h.G().Stats().shotsFired == 0, "still holding it in combat: no shot until it is pressed again");
        h.Release(FIRE);
        h.Step();
        h.Press(FIRE);
        h.Run(0.15);
        Check(h.G().Stats().shotsFired == 1, "a fresh press fires (one chord window later)");
    }

    sitest::Section("Pause stops everything and keeps menu control");
    {
        Harness h;
        h.ToPlaying();
        DoubleTap(h, LEFT);
        h.Run(0.3);
        const float x = h.PlayerX(), cd = h.G().DashCooldown();
        const int shots = h.G().Stats().shotsFired;
        const uint64_t raised = h.G().Events().RaisedCount();
        Check(h.G().TogglePause() && h.G().Paused() && h.clock.IsPaused(), "P pauses the game timeline");
        h.Press(RIGHT);
        h.Press(FIRE);
        h.Run(2.0);
        Check(h.PlayerX() == x && h.G().DashCooldown() == cd && h.G().Stats().shotsFired == shots,
              "2 s paused with keys held: no movement, no shot, the dash cooldown frozen");
        Check(h.G().Events().RaisedCount() == raised, "and no input events at all were raised while paused");
        h.Release(RIGHT);
        h.Tap(LEFT);   // half a double tap, during the pause
        h.G().TogglePause();
        Check(!h.G().Paused() && !h.clock.IsPaused(), "P again resumes");
        h.Run(0.5);
        Check(h.G().Stats().shotsFired == shots, "Space held through the pause does not fire on resume");
        h.Run(1.0);
        h.Tap(LEFT);
        Check(h.G().Stats().dashes == 1, "a tap during the pause plus one after it is not a double tap");
        h.Release(FIRE);
        h.Step();
        h.Press(FIRE);
        h.Run(0.15);
        Check(h.G().Stats().shotsFired == shots + 1, "a fresh press after resuming fires");
    }

    sitest::Section("A movement key held through resume keeps moving at once");
    {
        Harness h;
        h.ToPlaying();
        h.G().TogglePause();
        h.Press(RIGHT);
        h.Step();
        h.G().TogglePause();
        const float x = h.PlayerX();
        h.Step();
        Check(Near(h.PlayerX() - x, 8.0f, 0.01), "the first frame after resuming moves the turret", h.PlayerX() - x);
    }

    // --- the strafe-shot chord ---------------------------------------------------
    auto census = [](Harness &h, int &leftward, int &straight, int &rightward) {
        leftward = straight = rightward = 0;
        h.G().GetWorld().Each<engine::RigidBody, Projectile>([&](const engine::GameObject &, const engine::RigidBody &b, const Projectile &p) {
            if (p.team != Team::Player) return;
            if (b.velocity.x < -1.0f) ++leftward;
            else if (b.velocity.x > 1.0f) ++rightward;
            else ++straight;
        });
    };
    int lw = 0, st = 0, rw = 0;

    sitest::Section("A chord: Left+Space fires a strafe volley instead of a shot");
    {
        Harness h;
        h.ToPlaying();
        h.Press(LEFT);
        h.Press(FIRE);
        h.Step();
        census(h, lw, st, rw);
        Check(h.G().Stats().strafes == 1 && lw == 3 && st == 0 && rw == 0,
              "both pressed on one frame: three shots leaning left, on that frame", lw, st);
        Check(h.G().ChordPressesCancelled() == 1, "the engine cancelled the waiting press the chord replaced");
        Check(sitest::Near(h.G().StrafeCooldown(), h.Cfg().strafeCooldown - 1.0f / 60.0f, 1e-4), "and the strafe cooldown started");
        h.Run(1.0);
        Check(h.G().Stats().shotsFired == 3 && h.G().Stats().strafeShots == 3,
              "holding both keys a second longer: no ordinary shot - the chord took fire's press", h.G().Stats().shotsFired);
        Check(h.PlayerX() < (FIELD_LEFT + FIELD_RIGHT) * 0.5f - PLAYER_W * 0.5f - 400.0f, "and Left still moved the turret (movement never waits)");
    }

    sitest::Section("Either order, within the window; not when the presses are far apart");
    {
        Harness h;
        h.ToPlaying();
        h.Press(FIRE);
        h.Run(0.05);
        h.Press(RIGHT);
        h.Step();
        census(h, lw, st, rw);
        Check(h.G().Stats().strafes == 1 && rw == 3 && st == 0, "Space, then Right 0.05 s later: strafe right, no ordinary shot", rw, st);
        h.Release(FIRE);
        h.Release(RIGHT);
        h.Run(1.0);
        Check(h.G().Stats().shotsFired == 3, "nothing else fired");

        Harness slow;
        slow.ToPlaying();
        slow.Press(FIRE);
        slow.Run(0.2);
        slow.Press(LEFT);
        slow.Run(0.1);
        census(slow, lw, st, rw);
        Check(slow.G().Stats().strafes == 0 && st >= 1 && lw == 0, "Space, then Left 0.2 s later: no chord, ordinary shots", st);

        Harness moving;
        moving.ToPlaying();
        moving.Press(LEFT);
        moving.Run(0.5);
        moving.Press(FIRE);
        moving.Run(0.2);
        census(moving, lw, st, rw);
        Check(moving.G().Stats().strafes == 0 && st == 1, "moving, then firing: an ordinary shot (the chord needs both pressed together)");
    }

    sitest::Section("A quick tap of Space still fires exactly once");
    {
        Harness h;
        h.ToPlaying();
        h.Tap(FIRE);   // down and up again before its press arrives
        Check(h.G().Stats().shotsFired == 0, "released before the chord window ends: nothing yet");
        h.Run(0.15);
        Check(h.G().Stats().shotsFired == 1, "then its press arrives and fires once");
        h.Run(1.0);
        Check(h.G().Stats().shotsFired == 1, "and, not being held, it does not repeat");
    }

    sitest::Section("Rejected strafes consume nothing and give the press back");
    {
        Harness h;
        h.ToPlaying();
        h.Press(LEFT);
        h.Press(FIRE);
        h.Step();
        h.Release(LEFT);
        h.Release(FIRE);
        h.Step();
        const float before = h.G().StrafeCooldown();
        h.Press(RIGHT);
        h.Press(FIRE);
        h.Step();
        Check(h.G().Stats().strafes == 1 && h.G().Stats().strafeRejectedCooldown == 1, "a second chord inside the cooldown is rejected");
        Check(sitest::Near(h.G().StrafeCooldown(), before - 1.0f / 60.0f, 1e-4), "the cooldown only ran down by the frame that passed");
        h.Release(RIGHT);
        h.Release(FIRE);
        h.Run(0.5);
        census(h, lw, st, rw);
        Check(h.G().Stats().shotsFired == 4 && st == 1, "and the press it took fires as an ordinary shot instead", h.G().Stats().shotsFired);

        Config tight = sitest::Quiet();
        tight.capacities[Category::PlayerShot] = 2;
        Harness full(tight);
        full.ToPlaying();
        full.Press(LEFT);
        full.Press(FIRE);
        full.Step();
        full.Release(LEFT);
        full.Release(FIRE);
        full.Run(0.3);
        census(full, lw, st, rw);
        Check(full.G().Stats().strafeRejectedRoom == 1 && full.G().StrafeCooldown() == 0.0f && lw == 0,
              "no room for a 3-shot volley: rejected whole, cooldown untouched");
        Check(st == 1, "and the press fires an ordinary shot instead");

        Harness intro;
        intro.G().Start();
        intro.Step();
        intro.Press(LEFT);
        intro.Press(FIRE);
        intro.Step();
        intro.Release(LEFT);
        intro.Release(FIRE);
        intro.RunUntil([&] { return intro.G().State() == GameState::Playing; }, 5.0);
        intro.Run(0.5);
        Check(intro.G().Stats().strafeRejectedState == 1 && intro.G().Stats().shotsFired == 0,
              "during the wave banner: rejected, and nothing fires later");
    }

    sitest::Section("A chord cannot be completed across a pause");
    {
        Harness h;
        h.ToPlaying();
        h.G().TogglePause();
        h.Press(LEFT);
        h.Step();
        h.G().TogglePause();
        h.Press(FIRE);
        h.Run(0.2);
        census(h, lw, st, rw);
        Check(h.G().Stats().strafes == 0 && st == 1, "Left pressed while paused, Space after resuming: an ordinary shot, no chord");
    }

    sitest::Section("The chord is the same at any frame rate");
    {
        auto volley = [&](float dt) {
            Harness h;
            h.ToPlaying(dt);
            h.Press(RIGHT);
            h.Press(FIRE);
            h.Step(dt);
            census(h, lw, st, rw);
            return h.G().Stats().strafes * 100 + rw * 10 + st;
        };
        Check(volley(1.0f / 30.0f) == 130 && volley(1.0f / 144.0f) == 130 && volley(0.05f) == 130,
              "one strafe, three rightward shots, no ordinary shot - at 30, 144 and 20 fps");
    }

    sitest::Section("Restart resets input history and never leaks handlers");
    {
        Harness h;
        h.ToPlaying();
        const size_t inputHandlers = h.G().Events().HandlerCount(engine::events::INPUT);
        const size_t sequenceHandlers = h.G().Events().HandlerCount(engine::events::SEQUENCE);
        const size_t pressHandlers = h.G().Events().HandlerCount(engine::events::PRESS);
        const size_t chordHandlers = h.G().Events().HandlerCount(engine::events::CHORD);
        Check(inputHandlers == 3 && sequenceHandlers == 1 && pressHandlers == 1 && chordHandlers == 1,
              "input: the Game, SequenceEvents and ChordEvents; sequence, press and chord: the Game's", inputHandlers, sequenceHandlers);
        h.Tap(LEFT);
        h.G().Restart();
        h.Tap(LEFT);
        Check(h.G().Stats().dashes == 0, "a tap before a restart and one after it is not a double tap");
        for (int i = 0; i < 10; ++i) h.G().Restart();
        Check(h.G().Events().HandlerCount(engine::events::INPUT) == inputHandlers &&
                  h.G().Events().HandlerCount(engine::events::SEQUENCE) == sequenceHandlers &&
                  h.G().Events().HandlerCount(engine::events::PRESS) == pressHandlers &&
                  h.G().Events().HandlerCount(engine::events::CHORD) == chordHandlers,
              "ten restarts later, the same number of handlers");
        Check(h.G().Events().Pending() == 0, "and nothing left waiting in the event queue");
        Check(Near(h.PlayerX(), center), "the turret is back in the middle");
    }

    return sitest::Finish("si_input_test");
}
