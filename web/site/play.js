const GAMES = {
  neon_grave_escape: {
    title: "Neon Grave Escape",
    accent: "#5ef2df",
    args: [],
    controls: [["A/D or ←/→", "Move"], ["Space", "Jump"], ["R", "Restart"]],
  },
  towerfall: {
    title: "Towerfall",
    accent: "#f5bd4f",
    args: ["--mode", "solo"],
    controls: [["←/→", "Move"], ["Space", "Jump"], ["↑/↓", "Tilt the bow"], ["Enter", "Shoot"], ["P", "Pause"], ["H", "Guide"], ["R", "Restart"]],
  },
  clockwork_dash: {
    title: "Clockwork Dash",
    accent: "#ff8a66",
    args: ["practice", "--width", "1920", "--height", "1080"],
    controls: [["A/D or ←/→", "Run"], ["Space", "Jump"], ["S + A/D", "Dash"], ["P", "Replay"], ["R", "Restart"]],
  },
  bubble_shooter: {
    title: "Bubble Shooter",
    accent: "#7db0ff",
    args: ["--w", "1920", "--h", "1080"],
    controls: [["←/→", "Aim"], ["Space", "Start, fire"], ["← + →", "Precision mode"], ["P", "Pause"], ["R", "Restart"]],
  },
  space_invaders: {
    title: "Invaders",
    accent: "#74e68c",
    args: ["--w", "1920", "--h", "1080"],
    controls: [["←/→", "Move"], ["Space", "Start, fire"], ["Double tap ←/→", "Dash"], ["←/→ + Space", "Side shot"], ["P", "Pause"], ["R", "Restart"]],
  },
};

const $ = (id) => document.getElementById(id);
const name = new URLSearchParams(location.search).get("game");
const game = Object.hasOwn(GAMES, name) ? GAMES[name] : null;
const canvas = $("canvas");
const stage = $("stage");

// The games draw at a fixed size, so scale the finished picture to the page.
function fit() {
  const w = canvas.offsetWidth, h = canvas.offsetHeight;
  // SDL measures the canvas while creating its window, so leave it alone until then.
  if (canvas.width < 640) return;
  const scale = Math.min(stage.clientWidth / w, stage.clientHeight / h);
  const x = (stage.clientWidth - w * scale) / 2, y = (stage.clientHeight - h * scale) / 2;
  $("scaler").style.transform = `translate(${x}px, ${y}px) scale(${scale})`;
}

function cover(message, buttonText) {
  $("cover").hidden = false;
  $("status").textContent = message;
  $("start").hidden = !buttonText;
  $("start").textContent = buttonText || "";
}

function start() {
  cover("Loading…");
  window.Module = {
    canvas,
    arguments: game.args,
    locateFile: (file) => "games/" + file,
    onRuntimeInitialized: () => { $("cover").hidden = true; canvas.focus(); },
    onExit: () => cover("You left the game.", "Play again"),
    onAbort: () => cover("The game stopped working.", "Try again"),
  };
  const script = document.createElement("script");
  script.src = `games/${name}.js`;
  script.onerror = () => cover("The game could not be loaded.", "Try again");
  document.body.append(script);
}

if (game) {
  document.title = $("title").textContent = game.title;
  document.body.style.setProperty("--accent", game.accent);
  $("cover").style.setProperty("--shot", `url("img/${name}.png")`);
  for (const [key, action] of game.controls) {
    const row = document.createElement("div");
    const dt = document.createElement("dt"), dd = document.createElement("dd");
    dt.textContent = key;
    dd.textContent = action;
    row.append(dt, dd);
    $("controls").append(row);
  }
  new ResizeObserver(fit).observe(canvas);
  new ResizeObserver(fit).observe(stage);
  $("start").onclick = () => (window.Module ? location.reload() : start());
  $("fullscreen").onclick = () => { stage.requestFullscreen(); canvas.focus(); };
} else {
  $("fullscreen").hidden = true;
  cover("There is no game with that name.");
}
