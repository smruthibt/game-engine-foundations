#include "View.hpp"

#include "BodyFont.hpp"
#include "Palette.hpp"

#include "engine/Components.hpp"
#include "engine/GameKit.hpp"
#include "engine/Memory.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace si {

using engine::GameObject;
using engine::Transform;

namespace {

constexpr float HUD_H = FIELD_TOP;
constexpr float CHAR = 8.0f;   // SDL's debug font: 8x8 pixels per character, before zoom

SDL_Color Alpha(SDL_Color c, float a) { return palette::WithAlpha(c, static_cast<Uint8>(std::clamp(a, 0.0f, 255.0f))); }

std::string Format(const char *fmt, double v) {
    char line[64];
    std::snprintf(line, sizeof line, fmt, v);
    return line;
}

std::string FormatInt(const char *fmt, long long v) {
    char line[64];
    std::snprintf(line, sizeof line, fmt, v);
    return line;
}

float Pulse(double t, double hz) { return 0.5f + 0.5f * static_cast<float>(std::sin(t * hz * 6.283185307)); }

// Body text sizes, in world units per font pixel. Multiples of 4/3 land on
// whole screen pixels in the default 1440x810 window (scale 0.75).
constexpr float BODY = 8.0f / 3.0f;   // running text: 2 screen pixels per font pixel
constexpr float LEAD = 4.0f;          // the objective's first line: 3
constexpr float SMALL = 4.0f / 3.0f;  // the footer: 1
constexpr float HEADING = 8.0f / 3.0f;   // section headings, in the engine's pixel font
constexpr float LABEL = 2.0f;            // names and point values, in the engine's pixel font

// The rules card's colours.
constexpr SDL_Color INK = {240, 244, 252, 255};        // body text
constexpr SDL_Color INK_SOFT = {196, 206, 226, 255};   // caveats and secondary lines
constexpr SDL_Color CARD = {16, 23, 44, 225};

// The card's frame, in world units.
constexpr float CARD_TOP = 230.0f;
constexpr float CARD_BOTTOM = 850.0f;
constexpr float CARD_W = 790.0f;
constexpr float LEFT_X = 150.0f;    // left panel: enemies and pickups
constexpr float RIGHT_X = 980.0f;   // right panel: controls and special moves
constexpr float PAD = 35.0f;
constexpr float KEY_H = 34.0f;      // a key cap's height


} // namespace

View::View() {
    // A fixed starfield (a small LCG, so every run draws the same sky).
    uint32_t seed = 0x5a17u;
    auto next = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>((seed >> 8) & 0xFFFF) / 65535.0f;
    };
    stars.reserve(170);
    for (int i = 0; i < 170; ++i) {
        stars.push_back(Star{next() * WORLD_W, HUD_H + next() * (FIELD_BOTTOM - HUD_H), 1.0f + next() * 2.2f,
                             next() * 6.28f, static_cast<Uint8>(70 + next() * 120)});
    }
}

// --- primitives in world units ------------------------------------------------

void View::Fill(float x, float y, float w, float h, SDL_Color c) {
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    const SDL_FRect rect = {x * s, y * s, w * s, h * s};
    SDL_RenderFillRect(r, &rect);
}

void View::Outline(float x, float y, float w, float h, SDL_Color c) {
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    const SDL_FRect rect = {x * s, y * s, w * s, h * s};
    SDL_RenderRect(r, &rect);
}

void View::Line(float x1, float y1, float x2, float y2, SDL_Color c) {
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    SDL_RenderLine(r, x1 * s, y1 * s, x2 * s, y2 * s);
}

void View::Text(float x, float y, const std::string &text, SDL_Color c, float zoom) {
    engine::kit::Text(r, x * s, y * s, text, c, std::max(0.5f, zoom * s));
}

void View::TextCentered(float cx, float y, const std::string &text, SDL_Color c, float zoom) {
    Text(cx - static_cast<float>(text.size()) * CHAR * zoom * 0.5f, y, text, c, zoom);
}

void View::Body(float x, float y, const std::string &text, SDL_Color c, float unit) {
    bodyfont::Draw(r, x * s, y * s, text, c, unit * s);
}

void View::BodyCentered(float cx, float y, const std::string &text, SDL_Color c, float unit) {
    Body(cx - static_cast<float>(bodyfont::Columns(text)) * unit * 0.5f, y, text, c, unit);
}

float View::Spans(float x, float y, const std::vector<Span> &spans, float unit) {
    float pen = x;
    for (const Span &span : spans) {
        if (span.text.empty()) continue;
        Body(pen, y, span.text, span.color, unit);
        pen += static_cast<float>(bodyfont::Columns(span.text) + bodyfont::GAP) * unit;
    }
    return pen;
}

void View::SpansCentered(float cx, float y, const std::vector<Span> &spans, float unit) {
    std::string whole;
    for (const Span &span : spans) whole += span.text;
    Spans(cx - static_cast<float>(bodyfont::Columns(whole)) * unit * 0.5f, y, spans, unit);
}

float View::Keys(float x, float top, const std::vector<Key> &keys) {
    const float textY = top + (KEY_H - bodyfont::CAP_ROWS * BODY) * 0.5f;
    float pen = x;
    for (size_t i = 0; i < keys.size(); ++i) {
        const Key &k = keys[i];
        const float w = static_cast<float>(bodyfont::Columns(k.label)) * BODY;
        if (k.cap) {
            const float capW = std::max(KEY_H, w + 22.0f);
            Fill(pen, top, capW, KEY_H, {30, 42, 70, 255});
            Fill(pen, top + KEY_H - 4.0f, capW, 4.0f, {20, 28, 48, 255});   // the key's lower lip
            Outline(pen, top, capW, KEY_H, {112, 134, 180, 255});
            Body(pen + (capW - w) * 0.5f, textY, k.label, INK, BODY);
            pen += capW;
        } else {
            Body(pen + 10.0f, textY, k.label, INK_SOFT, BODY);
            pen += w + 20.0f;
        }
        if (i + 1 < keys.size() && k.cap && keys[i + 1].cap) pen += 6.0f;
    }
    return pen;
}

void View::Icon(SDL_Texture *texture, float x, float y, float w, float h, SDL_Color tint, int frame, int frames) {
    if (!texture) {
        Fill(x, y, w, h, tint);
        return;
    }
    float tw = 0.0f, th = 0.0f;
    SDL_GetTextureSize(texture, &tw, &th);
    const float fw = tw / static_cast<float>(std::max(1, frames));
    const SDL_FRect src = {fw * static_cast<float>(frame), 0.0f, fw, th};
    const SDL_FRect dst = {x * s, y * s, w * s, h * s};
    SDL_SetTextureColorMod(texture, tint.r, tint.g, tint.b);
    SDL_SetTextureAlphaMod(texture, tint.a);
    SDL_RenderTexture(r, texture, &src, &dst);
}

void View::Triangle(Vec2 a, Vec2 b, Vec2 c, SDL_Color color) {
    const SDL_FColor fc = {color.r / 255.0f, color.g / 255.0f, color.b / 255.0f, color.a / 255.0f};
    const SDL_Vertex v[3] = {
        {{a.x * s, a.y * s}, fc, {0.0f, 0.0f}},
        {{b.x * s, b.y * s}, fc, {0.0f, 0.0f}},
        {{c.x * s, c.y * s}, fc, {0.0f, 0.0f}},
    };
    SDL_RenderGeometry(r, nullptr, v, 3, nullptr, 0);
}

// --- the frame -------------------------------------------------------------------

void View::Draw(SDL_Renderer *renderer, const Game &game, engine::TextureCache &textures, const SpriteBank &sprites,
                float scale, double gameSeconds, double realSeconds, const ViewOptions &options) {
    r = renderer;
    s = scale;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);

    Background(game, gameSeconds);
    if (game.State() == GameState::Title) {
        TitleScreen(game, sprites, realSeconds);
    } else {
        FieldLines(game, realSeconds);
        Telegraphs(game, realSeconds);
        // Every game object, by the engine: lowest layer first, sprites
        // animated on the game clock (so they hold still while paused).
        engine::Camera camera;
        camera.view = {WORLD_W, WORLD_H};
        engine::systems::Render(game.GetWorld(), r, camera, s, gameSeconds, &textures);
        Hud(game, sprites, options);
        Legend(sprites);
        Banner(game, realSeconds);
        if (game.State() == GameState::Victory || game.State() == GameState::Defeat) EndScreen(game, realSeconds);
        if (game.Paused()) PauseScreen(game, sprites, realSeconds);
    }
}

void View::Background(const Game &game, double gameSeconds) {
    SDL_SetRenderDrawColor(r, 7, 9, 20, 255);
    SDL_RenderClear(r);
    const bool held = game.Paused();
    for (const Star &st : stars) {
        const float tw = held ? 0.6f : 0.55f + 0.45f * static_cast<float>(std::sin(gameSeconds * 1.7 + st.phase));
        const Uint8 v = static_cast<Uint8>(static_cast<float>(st.base) * tw);
        Fill(st.x, st.y, st.size, st.size, {v, v, static_cast<Uint8>(std::min(255, v + 30)), 255});
    }
}

void View::FieldLines(const Game &game, double realSeconds) {
    const SDL_Color wall = {60, 70, 120, 255};
    Line(FIELD_LEFT, FIELD_TOP, FIELD_LEFT, FIELD_BOTTOM, wall);
    Line(FIELD_RIGHT, FIELD_TOP, FIELD_RIGHT, FIELD_BOTTOM, wall);

    // The defensive line: dashed, brighter as the formation nears it.
    float closeness = 0.0f;
    if (!game.BossWave()) {
        const FormationBounds b = game.CurrentBounds();
        if (b.alive > 0) closeness = std::clamp(1.0f - (DEFENSE_LINE_Y - b.bottom) / 220.0f, 0.0f, 1.0f);
    }
    const float glow = closeness > 0.0f ? closeness * (0.6f + 0.4f * Pulse(realSeconds, 3.0)) : 0.0f;
    const SDL_Color dash = Alpha(palette::Mix({150, 50, 60, 255}, palette::DANGER, glow), 110.0f + 145.0f * glow);
    for (float x = FIELD_LEFT; x < FIELD_RIGHT; x += 28.0f) Fill(x, DEFENSE_LINE_Y, 16.0f, 2.0f, dash);
    Text(FIELD_LEFT + 6.0f, DEFENSE_LINE_Y - 14.0f, "DEFENSE LINE", Alpha(dash, 200.0f), 1.25f);

    // A charging invader is about to fire: a short warning streak below it.
    if (const GameObject *o = game.GetWorld().Find(game.ChargingInvader())) {
        const Transform &t = *o->Get<Transform>();
        const SDL_Color warn = Alpha({255, 230, 150, 255}, 90.0f + 120.0f * Pulse(realSeconds, 6.0));
        for (float y = t.Bottom() + 6.0f; y < t.Bottom() + 90.0f; y += 14.0f) Fill(t.Center().x - 1.5f, y, 3.0f, 7.0f, warn);
    }
}

void View::Telegraphs(const Game &game, double realSeconds) {
    const BossBrain &boss = game.Boss();
    // Only while the fight runs: on the end screens the brain is frozen mid-attack.
    if (!game.BossWave() || game.State() != GameState::Playing || boss.Phase() != BossPhase::Shielded) return;
    const BossTuning &tune = boss.Tuning();
    const bool warning = boss.Stage() == AttackStage::Telegraph;
    const bool firing = boss.Stage() == AttackStage::Firing;
    if (!warning && !firing) return;
    const float progress = boss.StageProgress();
    const float blink = Pulse(realSeconds, 4.0 + 6.0 * progress);

    if (boss.Attack() == BossAttack::Rain) {
        const float laneW = BossBrain::LaneWidth(tune.rainLanes, FIELD_LEFT, FIELD_RIGHT);
        for (int lane = 0; lane < tune.rainLanes; ++lane) {
            const float x = FIELD_LEFT + static_cast<float>(lane) * laneW;
            if (boss.LaneDangerous(lane)) {
                const float a = warning ? 30.0f + 60.0f * blink * (0.4f + 0.6f * progress) : 22.0f;
                Fill(x + 2.0f, FIELD_TOP, laneW - 4.0f, FIELD_BOTTOM - FIELD_TOP, Alpha(palette::DANGER, a));
                if (warning) {
                    TextCentered(x + laneW * 0.5f, FIELD_TOP + 30.0f, "!", Alpha(palette::DANGER, 140.0f + 115.0f * blink), 5.0f);
                }
            } else {
                Fill(x + 2.0f, FIELD_TOP, laneW - 4.0f, FIELD_BOTTOM - FIELD_TOP, Alpha(palette::SAFE, 26.0f));
                Outline(x + 2.0f, FIELD_TOP, laneW - 4.0f, FIELD_BOTTOM - FIELD_TOP, Alpha(palette::SAFE, 150.0f));
            }
        }
        // Label the safe window once, centred over both lanes.
        const float safeX = FIELD_LEFT + (static_cast<float>(boss.RainSafeStart()) + tune.rainSafeLanes * 0.5f) * laneW;
        TextCentered(safeX, PLAYER_Y - 70.0f, "SAFE", Alpha(palette::SAFE, 200.0f + 55.0f * blink), 3.0f);
        return;
    }

    if (boss.Attack() == BossAttack::Fan && warning) {
        const GameObject *b = game.GetWorld().Find(game.BossId());
        if (!b) return;
        const Transform &t = *b->Get<Transform>();
        const Vec2 cannon = {t.Center().x, t.Bottom() - 10.0f};
        const float reach = FIELD_BOTTOM - cannon.y;
        auto along = [&](float a) { return Vec2{cannon.x + std::tan(a) * reach, cannon.y + reach}; };
        // The volley's lanes, brightening as the warning runs out.
        for (float a : boss.TelegraphFan()) {
            const Vec2 end = along(a);
            Line(cannon.x, cannon.y, end.x, end.y, Alpha(palette::BOSS_ORB, 60.0f + 150.0f * progress));
        }
        // The escape route: the gap, narrowed to what is clear of BOTH the
        // volley and the half-step-shifted one after it.
        std::vector<float> full;
        BossBrain::FanAngles(tune.fanBullets, tune.fanSpreadDeg, 0.0f, tune.fanBullets, 0, full);
        const int g = boss.FanGapStart();
        if (g >= 1 && g + tune.fanGap < static_cast<int>(full.size())) {
            const float step = full[1] - full[0];
            const float lo = full[static_cast<size_t>(g - 1)] + 0.5f * step;
            const float hi = full[static_cast<size_t>(g + tune.fanGap)];
            Triangle(cannon, along(lo), along(hi), Alpha(palette::SAFE, 40.0f + 30.0f * blink));
            const Vec2 l = along(lo), h = along(hi);
            Line(cannon.x, cannon.y, l.x, l.y, Alpha(palette::SAFE, 200.0f));
            Line(cannon.x, cannon.y, h.x, h.y, Alpha(palette::SAFE, 200.0f));
            const float mid = (lo + hi) * 0.5f;
            const float atY = PLAYER_Y - 60.0f;
            TextCentered(cannon.x + std::tan(mid) * (atY - cannon.y), atY, "GAP", Alpha(palette::SAFE, 230.0f), 2.5f);
        }
    }
}

void View::Hud(const Game &game, const SpriteBank &sprites, const ViewOptions &options) {
    Fill(0.0f, 0.0f, WORLD_W, HUD_H, {12, 14, 30, 235});
    Line(0.0f, HUD_H, WORLD_W, HUD_H, {60, 70, 120, 255});

    // Score.
    Text(30.0f, 14.0f, "SCORE", palette::HUD_DIM, 2.0f);
    Text(30.0f, 40.0f, FormatInt("%07lld", game.Score()), palette::HUD, 4.0f);

    // Lives.
    Text(320.0f, 14.0f, "LIVES", palette::HUD_DIM, 2.0f);
    for (int i = 0; i < game.Lives(); ++i) {
        Icon(sprites.Get(sprite::PLAYER), 320.0f + static_cast<float>(i) * 58.0f, 46.0f, 48.0f, 26.0f, palette::PLAYER);
    }
    const bool over = game.State() == GameState::Victory || game.State() == GameState::Defeat;
    if (game.Protection() > 0.0f && !game.PlayerDown() && !over) {
        Text(320.0f, 80.0f, Format("PROTECTED %.1fs", game.Protection()), palette::SHIELD, 1.5f);
    } else if (game.PlayerDown() && !over) {
        Text(320.0f, 80.0f, "TURRET DOWN", palette::DANGER, 1.5f);
    }

    // Wave, enemies or the boss's health.
    const WaveSpec &spec = Wave(game.WaveIndex());
    Text(540.0f, 14.0f, FormatInt("WAVE %lld/4", game.WaveIndex() + 1), palette::HUD_DIM, 2.0f);
    Text(540.0f, 40.0f, spec.name, palette::HUD, 2.0f);
    if (spec.boss) {
        const BossBrain &boss = game.Boss();
        const float frac = boss.MaxHp() > 0 ? static_cast<float>(boss.Hp()) / static_cast<float>(boss.MaxHp()) : 0.0f;
        Fill(540.0f, 64.0f, 300.0f, 12.0f, {50, 30, 40, 255});
        Fill(540.0f, 64.0f, 300.0f * frac, 12.0f, boss.Enraged() ? palette::BOSS_EXPOSED : palette::BOSS_ORB);
        Outline(540.0f, 64.0f, 300.0f, 12.0f, {200, 200, 220, 255});
        const char *phase = boss.Vulnerable() ? "CORE EXPOSED - FIRE!" : (boss.Defeated() ? "DESTROYED" : "SHIELDED");
        const SDL_Color pc = boss.Vulnerable() ? palette::BOSS_EXPOSED : (boss.Defeated() ? palette::SAFE : palette::SHIELD);
        Text(540.0f, 84.0f, phase, pc, 1.25f);
        if (boss.Enraged() && !boss.Defeated()) Text(852.0f, 64.0f, "ENRAGED", palette::BOSS_EXPOSED, 1.25f);
    } else {
        Text(540.0f, 72.0f, FormatInt("ENEMIES %lld", game.FormationAlive()) + FormatInt("/%lld", game.FormationTotal()) +
                                Format("   SPEED %.0f", game.FormationSpeedNow()),
             palette::HUD_DIM, 1.5f);
    }

    // Upgrades: icon, time left as a bar and seconds; shield as pips.
    const Upgrades &up = game.GetUpgrades();
    const UpgradeRules &rules = game.GetConfig().upgrades;
    Text(1030.0f, 14.0f, "UPGRADES", palette::HUD_DIM, 2.0f);
    struct Slot {
        const char *sprite;
        SDL_Color color;
        float left;
        const char *name;
    };
    const Slot timed[2] = {{sprite::PICKUP_RAPID, palette::RAPID, up.rapid, "RAPID"},
                           {sprite::PICKUP_SPREAD, palette::SPREAD, up.spread, "SPREAD"}};
    for (int i = 0; i < 2; ++i) {
        const float x = 1030.0f + static_cast<float>(i) * 124.0f;
        const bool on = timed[i].left > 0.0f;
        Icon(sprites.Get(timed[i].sprite), x, 40.0f, 26.0f, 26.0f, on ? timed[i].color : Alpha(palette::HUD_DIM, 90.0f));
        Text(x + 32.0f, 44.0f, on ? Format("%.1fs", timed[i].left) : "--", on ? timed[i].color : palette::HUD_DIM, 1.5f);
        Fill(x, 74.0f, 108.0f, 6.0f, {40, 44, 60, 255});
        if (on) Fill(x, 74.0f, 108.0f * std::min(1.0f, timed[i].left / rules.maxTimed), 6.0f, timed[i].color);
        Text(x, 86.0f, timed[i].name, on ? timed[i].color : palette::HUD_DIM, 1.0f);
    }
    {
        const float x = 1030.0f + 2.0f * 124.0f;
        Icon(sprites.Get(sprite::PICKUP_SHIELD), x, 40.0f, 26.0f, 26.0f, up.shield > 0 ? palette::SHIELD : Alpha(palette::HUD_DIM, 90.0f));
        for (int i = 0; i < rules.maxShield; ++i) {
            const SDL_Color c = i < up.shield ? palette::SHIELD : SDL_Color{40, 44, 60, 255};
            Fill(x + 34.0f + static_cast<float>(i) * 22.0f, 46.0f, 16.0f, 16.0f, c);
        }
        Text(x, 86.0f, "SHIELD", up.shield > 0 ? palette::SHIELD : palette::HUD_DIM, 1.0f);
    }

    // Dash (double tap) and strafe (chord): ready, or the cooldown filling back up.
    {
        const float x = 1410.0f;
        auto meter = [&](float y, const char *label, const char *keys, float used, bool ready, float left, SDL_Color c) {
            Text(x, y, label, palette::HUD_DIM, 1.5f);
            Text(x + 80.0f, y + 2.0f, keys, palette::HUD_DIM, 1.0f);
            Fill(x, y + 18.0f, 130.0f, 10.0f, {40, 44, 60, 255});
            Fill(x, y + 18.0f, 130.0f * (1.0f - used), 10.0f, ready ? c : Alpha(c, 120.0f));
            Outline(x, y + 18.0f, 130.0f, 10.0f, ready ? c : palette::HUD_DIM);
            Text(x + 136.0f, y + 19.0f, ready ? "OK" : Format("%.1f", left), ready ? c : palette::HUD_DIM, 1.0f);
        };
        meter(10.0f, "DASH", "<< or >>", game.DashCooldownFraction(), game.DashCooldownFraction() <= 0.0f && !game.Dashing(),
              game.DashCooldown(), palette::PLAYER);
        meter(56.0f, "STRAFE", "< + SPC", game.StrafeCooldownFraction(), game.StrafeCooldown() <= 0.0f, game.StrafeCooldown(),
              palette::STRAFE_SHOT);
    }

    // Pools: the World's GameObject pool and two component pools, through the
    // engine's own reporting (World::Objects().Stats(), PoolReportOf, PoolBar).
    // Off by default so the play screen stays clean; TAB shows it.
    if (options.showStats) {
        const float x = 1590.0f;
        const engine::PoolStats objects = game.GetWorld().Objects().Stats();
        engine::kit::PoolBar(r, x * s, 12.0f * s, 96.0f * s, "OBJ", objects);
        const engine::PoolReport shots = engine::PoolReportOf<Projectile>();
        engine::kit::PoolBar(r, x * s, 32.0f * s, 96.0f * s, "SHOT", shots.stats);
        const engine::PoolReport fx = engine::PoolReportOf<Effect>();
        engine::kit::PoolBar(r, x * s, 52.0f * s, 96.0f * s, "FX", fx.stats);
        size_t heapLive = game.GetWorld().Objects().HeapLive();
        for (const engine::PoolReport &rep : engine::PoolReports()) heapLive += rep.heapLive;
        Text(x, 72.0f, FormatInt("peak %lld", static_cast<long long>(objects.peak)) +
                           FormatInt("  heap %lld", static_cast<long long>(heapLive)),
             heapLive ? palette::DANGER : palette::HUD_DIM, 1.25f);
        Text(x, 88.0f, FormatInt("fx skipped %lld", game.Stats().effectsSkipped), palette::HUD_DIM, 1.0f);
        if (options.fps > 0.0) Text(x + 170.0f, 88.0f, Format("%.0f fps", options.fps), palette::HUD_DIM, 1.0f);
    }
}

// The bottom bar. Left: every control, as aligned columns - the key in the
// player's cyan (as on the rules card) over its action. Right, past a divider:
// the enemy legend, two columns of two.
void View::Legend(const SpriteBank &sprites) {
    Fill(0.0f, FIELD_BOTTOM, WORLD_W, WORLD_H - FIELD_BOTTOM, {12, 14, 30, 235});
    Line(0.0f, FIELD_BOTTOM, WORLD_W, FIELD_BOTTOM, {60, 70, 120, 255});
    constexpr float zoom = 1.5f, gap = 40.0f, keyY = FIELD_BOTTOM + 14.0f, actionY = FIELD_BOTTOM + 40.0f;
    struct Control {
        const char *key, *action;
    };
    const Control controls[] = {{"LEFT/RIGHT", "move"},  {"SPACE", "fire (hold)"}, {"LEFT/RIGHT x2", "dash"},
                                {"LEFT/RIGHT+SPACE", "strafe"}, {"P", "pause"}, {"R", "restart"}, {"ESC", "quit"}};
    float x = 30.0f;
    for (const Control &c : controls) {
        Text(x, keyY, c.key, palette::PLAYER, zoom);
        Text(x, actionY, c.action, INK_SOFT, zoom);
        const size_t chars = std::max(std::char_traits<char>::length(c.key), std::char_traits<char>::length(c.action));
        x += static_cast<float>(chars) * CHAR * zoom + gap;
    }
    constexpr float legendX = WORLD_W - 30.0f - 760.0f;   // the enemy legend's two columns are 760 wide
    const float divider = (x - gap + legendX) * 0.5f;
    Line(divider, FIELD_BOTTOM + 12.0f, divider, WORLD_H - 12.0f, {60, 70, 120, 255});
    EnemyLegend(sprites, legendX, keyY - 4.0f, zoom);
}

// Two aligned columns of two (y is the top row's icon): an icon, then the
// name and points in that enemy's colour.
void View::EnemyLegend(const SpriteBank &sprites, float x, float y, float zoom) {
    struct Entry {
        const char *sprite;
        SDL_Color color;
        const char *text;
        float iconH;   // invaders are 3:2; the Warden is wider
    };
    const float k = zoom / 1.5f, iconW = 30.0f * k, textX = 36.0f * k, row = 26.0f;
    const Entry columns[2][2] = {
        {{sprite::DRONE, palette::DRONE, "DRONE 10 pts", 20.0f}, {sprite::BULWARK, palette::BULWARK, "BULWARK 30 pts, 3 hits", 20.0f}},
        {{sprite::LANCER, palette::LANCER, "LANCER 20 pts, fires aimed shots", 20.0f}, {sprite::BOSS, palette::BOSS_ORB, "BOSS 1000 pts", 13.0f}},
    };
    float cx = x;
    for (const auto &column : columns) {
        size_t widest = 0;
        for (int i = 0; i < 2; ++i) {
            const Entry &e = column[i];
            const float ry = y + row * static_cast<float>(i);
            Icon(sprites.Get(e.sprite), cx, ry + (20.0f - e.iconH) * 0.5f * k, iconW, e.iconH * k, e.color, 0, 2);
            Text(cx + textX, ry + 4.0f, e.text, e.color, zoom);
            widest = std::max(widest, std::char_traits<char>::length(e.text));
        }
        cx += textX + static_cast<float>(widest) * CHAR * zoom + 40.0f;
    }
}

void View::Banner(const Game &game, double realSeconds) {
    const GameState st = game.State();
    if (st != GameState::WaveIntro && st != GameState::WaveClear) return;
    Fill(0.0f, 410.0f, WORLD_W, 190.0f, {8, 10, 26, 200});
    if (st == GameState::WaveIntro && game.BossWave()) {
        TextCentered(WORLD_W * 0.5f, 370.0f, "!! WARNING !!", Alpha(palette::DANGER, 120.0f + 135.0f * Pulse(realSeconds, 2.5)), 4.0f);
    }
    const SDL_Color c = st == GameState::WaveClear ? palette::SAFE : palette::HUD;
    TextCentered(WORLD_W * 0.5f, 440.0f, game.Banner(), c, 5.0f);
    TextCentered(WORLD_W * 0.5f, 500.0f, game.BannerSub(), palette::HUD_DIM, 2.0f);
    if (st == GameState::WaveIntro) {
        const float left = std::max(0.0f, game.GetConfig().introTime - game.StateTime());
        TextCentered(WORLD_W * 0.5f, 545.0f, Format("GET READY  %.1f", left), palette::PLAYER, 2.5f);
    } else {
        TextCentered(WORLD_W * 0.5f, 545.0f, "barriers rebuilt, stray shots cleared", palette::HUD_DIM, 1.75f);
    }
}

// --- the rules card: title and pause -------------------------------------------

void View::RulesCard(const Game &game, const SpriteBank &sprites, double realSeconds) {
    const Config &cfg = game.GetConfig();
    const int march = static_cast<int>(realSeconds * 2.0) % 2;   // the invaders' two-frame walk
    // Two soft backings, no frames or rules: a game's instruction card, not a form.
    for (float x : {LEFT_X, RIGHT_X}) Fill(x, CARD_TOP, CARD_W, CARD_BOTTOM - CARD_TOP, CARD);

    // Left: what you fight, and what it drops. A name and its points on one
    // line, in the pixel font; a few plain words underneath, in the body font.
    {
        const float left = LEFT_X + PAD, right = LEFT_X + CARD_W - PAD, words = left + 92.0f;
        auto points = [&](float y, long long pts, SDL_Color c) {
            const std::string text = FormatInt("%lld pts", pts);
            Text(right - static_cast<float>(text.size()) * CHAR * LABEL, y, text, c, LABEL);
        };
        Text(left, 258.0f, "ENEMIES", palette::PLAYER, HEADING);
        struct Enemy {
            EnemyType type;
            const char *name;
            std::string what;
        };
        const Enemy enemies[] = {
            {EnemyType::Drone, "DRONE", "Goes down in one hit"},
            {EnemyType::Lancer, "LANCER", "Shoots often, and aims at you"},
            {EnemyType::Bulwark, "BULWARK", FormatInt("Armored, takes %lld hits", StatsOf(EnemyType::Bulwark).hp)},
        };
        float y = 304.0f;
        for (const Enemy &e : enemies) {
            const SDL_Color c = palette::TypeColor(e.type);
            Icon(sprites.Get(palette::TypeSprite(e.type)), left, y + 4.0f, INVADER_W, INVADER_H, c, march, 2);
            Text(words, y, e.name, c, LABEL);
            points(y, StatsOf(e.type).points, c);
            Body(words, y + 28.0f, e.what, INK, BODY);
            y += 64.0f;
        }
        Icon(sprites.Get(sprite::BOSS), left - 15.0f, y + 4.0f, 90.0f, 40.0f, palette::BOSS,
             static_cast<int>(realSeconds * 3.0) % 2, 2);
        Text(words, y, "THE WARDEN", palette::BOSS_ORB, LABEL);
        points(y, cfg.bossPoints, palette::BOSS_ORB);
        Body(words, y + 28.0f, "Hit its core when the shield drops", INK, BODY);

        Text(left, 590.0f, "PICKUPS", palette::PLAYER, HEADING);
        struct Pickup {
            const char *sprite;
            SDL_Color color;
            const char *name;
            std::string what;
        };
        const Pickup pickups[] = {
            {sprite::PICKUP_SHIELD, palette::SHIELD, "SHIELD",
             FormatInt("Blocks one hit. Carry up to %lld charges", cfg.upgrades.maxShield)},
            {sprite::PICKUP_RAPID, palette::RAPID, "RAPID", "Faster shooting for a short time"},
            {sprite::PICKUP_SPREAD, palette::SPREAD, "SPREAD", "Three shots at once for a short time"},
        };
        y = 636.0f;
        for (const Pickup &p : pickups) {
            Icon(sprites.Get(p.sprite), left + 12.0f, y + 6.0f, 36.0f, 36.0f, p.color);
            Text(words, y, p.name, p.color, LABEL);
            Body(words, y + 28.0f, p.what, INK, BODY);
            y += 64.0f;
        }
    }

    // Right: the two basic controls, then the special moves - the keys, and
    // one plain line on what each is for. No timings or jargon.
    {
        const float left = RIGHT_X + PAD, words = left + 200.0f;
        const float keyText = (KEY_H - bodyfont::CAP_ROWS * BODY) * 0.5f;   // body text centred on a key cap
        const float keyLabel = (KEY_H - 7.0f * LABEL) * 0.5f;              // a pixel-font label, likewise
        Text(left, 258.0f, "CONTROLS", palette::PLAYER, HEADING);
        Keys(left, 302.0f, {{bodyfont::LEFT, true}, {bodyfont::RIGHT, true}});
        Body(words, 302.0f + keyText, "Move", INK, BODY);
        Keys(left, 354.0f, {{"SPACE", true}});
        Body(words, 354.0f + keyText, "Shoot, hold to keep firing", INK, BODY);

        Text(left, 458.0f, "SPECIAL MOVES", palette::PLAYER, HEADING);
        auto special = [&](float top, const char *name, SDL_Color accent, const std::vector<Key> &keys, const char *what) {
            Text(left, top + keyLabel, name, accent, LABEL);
            Keys(words, top, keys);
            Body(left, top + 50.0f, what, INK, BODY);
        };
        special(508.0f, "DASH", palette::PLAYER,
                {{bodyfont::LEFT, true}, {bodyfont::LEFT, true}, {"or", false}, {bodyfont::RIGHT, true}, {bodyfont::RIGHT, true}},
                "Double-tap to dart out of the way");
        special(634.0f, "STRAFE SHOT", palette::STRAFE_SHOT,
                {{bodyfont::LEFT, true}, {"or", false}, {bodyfont::RIGHT, true}, {"+", false}, {"SPACE", true}},
                "Press together to fire three shots that way");
        Body(left, 768.0f, "Both need a moment to recharge after use", INK_SOFT, BODY);
    }
}

void View::CardButton(const std::string &label, double realSeconds) {
    const float w = 560.0f, h = 58.0f, x = WORLD_W * 0.5f - w * 0.5f, top = 888.0f;
    Fill(x, top, w, h, {18, 58, 72, 255});
    Outline(x, top, w, h, Alpha(palette::PLAYER, 205.0f + 50.0f * Pulse(realSeconds, 0.8)));
    TextCentered(WORLD_W * 0.5f, top + (h - 7.0f * 3.0f) * 0.5f, label, palette::PLAYER, 3.0f);
}

void View::TitleScreen(const Game &game, const SpriteBank &sprites, double realSeconds) {
    const Config &cfg = game.GetConfig();
    const float center = WORLD_W * 0.5f;
    const std::string dot = std::string("   ") + bodyfont::DOT + "   ";

    TextCentered(center, 34.0f, "INVADERS", palette::PLAYER, 9.0f);
    // The objective, right under the title, where it cannot be missed.
    BodyCentered(center, 132.0f, FormatInt("Clear %lld waves, then defeat the Warden.", WAVE_COUNT - 1), INK, LEAD);
    SpansCentered(center, 180.0f,
                  {{FormatInt("Lose all %lld lives", cfg.startLives) + bodyfont::DASH + "or let invaders reach the ", INK},
                   {"defense line", palette::Mix(palette::DANGER, INK, 0.3f)},
                   {std::string(bodyfont::DASH) + "and the game ends.", INK}},
                  BODY);

    RulesCard(game, sprites, realSeconds);

    CardButton("SPACE - START GAME", realSeconds);
    SpansCentered(center, 966.0f,
                  {{"P", palette::PLAYER}, {" Pause" + dot, INK_SOFT}, {"R", palette::PLAYER}, {" Restart" + dot, INK_SOFT},
                   {"ESC", palette::PLAYER}, {" Quit" + dot, INK_SOFT}, {"TAB", palette::PLAYER}, {" Pool stats", INK_SOFT}},
                  BODY);
    // The credit, out of the way.
    BodyCentered(center, 1046.0f, std::string("CSC 581 ") + bodyfont::DOT + " Space Invaders assignment " + bodyfont::DOT +
                                      " built on the Team 16 engine",
                 {128, 140, 168, 255}, SMALL);
}

void View::PauseScreen(const Game &game, const SpriteBank &sprites, double realSeconds) {
    Fill(0.0f, 0.0f, WORLD_W, WORLD_H, {0, 0, 10, 240});   // the frozen game shows through, faintly
    const float center = WORLD_W * 0.5f;
    const std::string dot = std::string("   ") + bodyfont::DOT + "   ";

    TextCentered(center, 34.0f, "PAUSED", palette::HUD, 9.0f);
    const bool focus = game.GetPauseReason() == PauseReason::Focus;
    BodyCentered(center, 146.0f, focus ? "The game paused while you were away." : "Take a breather. Everything waits for you.",
                 INK, LEAD);

    RulesCard(game, sprites, realSeconds);

    CardButton("P - RESUME", realSeconds);
    SpansCentered(center, 966.0f,
                  {{"R", palette::PLAYER}, {" Restart" + dot, INK_SOFT}, {"ESC", palette::PLAYER}, {" Quit" + dot, INK_SOFT},
                   {"TAB", palette::PLAYER}, {" Pool stats", INK_SOFT}},
                  BODY);
}

void View::EndScreen(const Game &game, double realSeconds) {
    const bool won = game.State() == GameState::Victory;
    Fill(0.0f, 0.0f, WORLD_W, WORLD_H, {0, 0, 10, static_cast<Uint8>(std::min(190.0f, game.StateTime() * 300.0f))});
    const SDL_Color c = won ? palette::SAFE : palette::DANGER;
    TextCentered(WORLD_W * 0.5f, 230.0f, game.Banner(), Alpha(c, 200.0f + 55.0f * Pulse(realSeconds, 1.0)), 11.0f);
    TextCentered(WORLD_W * 0.5f, 345.0f, game.BannerSub(), palette::HUD, 2.5f);
    TextCentered(WORLD_W * 0.5f, 420.0f, FormatInt("FINAL SCORE  %07lld", game.Score()), palette::HUD, 4.0f);
    const GameStats &st = game.Stats();
    const std::string lines[] = {
        FormatInt("waves cleared        %lld", st.wavesCleared),
        FormatInt("enemies destroyed    %lld", st.enemiesKilled),
        FormatInt("shots fired          %lld", st.shotsFired),
        FormatInt("dashes               %lld", st.dashes),
        FormatInt("pickups collected    %lld", st.pickupsCollected),
        FormatInt("lives lost           %lld", st.livesLost),
    };
    for (int i = 0; i < 6; ++i) Text(700.0f, 510.0f + static_cast<float>(i) * 34.0f, lines[i], palette::HUD_DIM, 2.25f);
    TextCentered(WORLD_W * 0.5f, 760.0f, "R  play again        ESC  quit", palette::PLAYER, 3.5f);
}

} // namespace si
