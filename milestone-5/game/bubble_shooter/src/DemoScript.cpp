#include "DemoScript.hpp"

#include <algorithm>

namespace bubble {

std::vector<std::string> FixtureLayout(const std::string &name, float *descent) {
    if (name == "nearwin") {
        // One straight shot from victory: two reds, and the launcher holds red.
        return {".....RR....."};
    }
    if (name == "danger") {
        // Thirteen rows: the next descent pushes the bottom row over the line.
        if (descent) *descent = 3.0f;
        std::vector<std::string> rows;
        const char *cycle[] = {"RGBYRGBYRGBY", "GBYRGBYRGBY", "BYRGBYRGBYRG", "YRGBYRGBYRG"};
        for (int r = 0; r < 13; ++r) rows.push_back(cycle[r % 4]);
        return rows;
    }
    if (name == "specials") {
        // A straight shot touches the bomb at (3,5); two more bombs chain and
        // the blasts break the armored bubbles around them.
        return {"RRGGBBYYRRGG", "GGBB#YY#RRB", "BBYY#**#GGRR", "YYRR#*#BBGG", "RRGG....BBYY"};
    }
    if (name == "endgame") {
        // Nothing but specials: the launcher gets bomb shots, so it can still be cleared.
        return {"....####....", "....#*#...."};
    }
    return {};
}

const char *FixtureNames() { return "default nearwin danger specials endgame"; }
const char *DemoScript::Names() { return "intro tour victory defeat specials endgame restarts"; }

void DemoScript::Tap(double at, SDL_Scancode key, double length) {
    steps.push_back(Step{at, Step::Down, key, {}});
    steps.push_back(Step{at + length, Step::Up, key, {}});
}

void DemoScript::Hold(double from, double to, SDL_Scancode key) {
    steps.push_back(Step{from, Step::Down, key, {}});
    steps.push_back(Step{to, Step::Up, key, {}});
}

void DemoScript::Chord(double at, double gap, double length) {
    steps.push_back(Step{at, Step::Down, SDL_SCANCODE_LEFT, {}});
    steps.push_back(Step{at + gap, Step::Down, SDL_SCANCODE_RIGHT, {}});
    steps.push_back(Step{at + length, Step::Up, SDL_SCANCODE_LEFT, {}});
    steps.push_back(Step{at + length, Step::Up, SDL_SCANCODE_RIGHT, {}});
}

void DemoScript::Shot(double at, const char *name) { steps.push_back(Step{at, Step::Shot, SDL_SCANCODE_UNKNOWN, name}); }
void DemoScript::Quit(double at) { steps.push_back(Step{at, Step::Quit, SDL_SCANCODE_UNKNOWN, {}}); }

DemoScript::DemoScript(const std::string &name) {
    const SDL_Scancode L = SDL_SCANCODE_LEFT, R = SDL_SCANCODE_RIGHT, FIRE = SDL_SCANCODE_SPACE;
    if (name == "intro") {
        intro = true;
        Shot(0.8, "intro_01_rules_card");
        Tap(1.4, FIRE);                        // SPACE leaves the card; it does not fire
        Shot(1.9, "intro_02_minimal_hud");
        Quit(2.4);
    } else if (name == "tour") {
        Shot(0.8, "tour_01_start");
        Hold(1.0, 1.55, L);                    // aim well left
        Shot(1.7, "tour_02_aim_guide_reflection");
        Tap(1.8, FIRE);
        Shot(2.06, "tour_03_wall_bounce");     // just after the shot reflects
        Shot(2.7, "tour_04_after_first_shot");
        Chord(3.2, 0.05, 0.35);                // LEFT, then RIGHT 50 ms later: precision
        Shot(3.75, "tour_05_precision_guide");
        Tap(3.9, FIRE);
        Shot(4.3, "tour_06_shot_feedback");
        Hold(4.5, 4.95, R);
        Tap(5.05, FIRE);
        Chord(5.7, 0.04, 0.3);                 // rejected: precision is already active
        Shot(5.85, "tour_07_precision_rejected");
        Hold(6.1, 6.45, R);
        Tap(6.55, FIRE);
        Hold(7.0, 7.7, L);
        Tap(7.8, FIRE);
        Tap(8.6, SDL_SCANCODE_P);
        Shot(8.95, "tour_08_paused");
        Tap(9.8, SDL_SCANCODE_P);
        for (int i = 0; i < 10; ++i) {         // keep playing until the board descends
            const double t = 10.2 + i * 1.1;
            Hold(t, t + 0.12 + 0.05 * (i % 3), i % 2 ? L : R);
            Tap(t + 0.45, FIRE);
        }
        Shot(21.8, "tour_09_after_descent");
        Tap(22.2, SDL_SCANCODE_R);
        Shot(22.6, "tour_10_restarted");
        Quit(23.2);
    } else if (name == "victory") {
        Shot(0.7, "victory_01_one_shot_left");
        Tap(1.0, FIRE);
        Shot(1.62, "victory_02_pop");
        Shot(2.4, "victory_03_overlay");
        Quit(3.0);
    } else if (name == "defeat") {
        Shot(1.0, "defeat_01_near_danger");
        Shot(4.4, "defeat_02_overlay");
        Quit(5.0);
    } else if (name == "specials") {
        Shot(0.7, "specials_01_board");
        Tap(1.0, FIRE);
        Shot(1.5, "specials_02_bomb_chain");
        Shot(2.4, "specials_03_after_chain");
        Quit(3.0);
    } else if (name == "endgame") {
        Shot(0.7, "endgame_01_bomb_shot_loaded");
        Tap(1.0, FIRE);
        Shot(1.6, "endgame_02_first_blast");
        Hold(2.0, 2.1, L);
        Tap(2.3, FIRE);
        Hold(3.0, 3.17, R);
        Tap(3.4, FIRE);
        Shot(4.3, "endgame_03_cleared");
        Quit(5.0);
    } else if (name == "restarts") {
        Tap(0.3, SDL_SCANCODE_TAB);                 // the pool readout on: this run is about slot reuse
        for (int i = 0; i < 30; ++i) {
            Tap(0.5 + i * 0.2, FIRE);              // often still in flight at the restart
            Tap(0.6 + i * 0.2, SDL_SCANCODE_R);
        }
        Shot(6.8, "restarts_01_after_30");
        Quit(7.2);
    }
    std::stable_sort(steps.begin(), steps.end(), [](const Step &a, const Step &b) { return a.at < b.at; });
}

std::vector<std::string> DemoScript::Advance(double seconds) {
    std::vector<std::string> shots;
    while (nextStep < steps.size() && steps[nextStep].at <= seconds) {
        const Step &s = steps[nextStep++];
        switch (s.kind) {
        case Step::Down: held.insert(s.key); break;
        case Step::Up: held.erase(s.key); break;
        case Step::Shot: shots.push_back(s.shot); break;
        case Step::Quit: finished = true; break;
        }
    }
    return shots;
}

} // namespace bubble
