// Shows the hovered or focused game in the large screen. Without this script
// the page still works as a plain list of links.
const links = [...document.querySelectorAll("#games a")];
const screenBox = document.getElementById("screen");
const backdrop = document.getElementById("backdrop");

const layers = links.map((link) => {
  const src = link.querySelector("img").getAttribute("src");
  return [screenBox, backdrop].map((box) => {
    const img = document.createElement("img");
    img.src = src;
    img.alt = "";
    box.append(img);
    return img;
  });
});

function select(index) {
  const link = links[index];
  document.body.style.setProperty("--accent", link.style.getPropertyValue("--accent"));
  document.getElementById("name").textContent = link.querySelector("strong").textContent;
  document.getElementById("blurb").textContent = link.querySelector("span").textContent;
  document.getElementById("play").href = link.href;
  links.forEach((l, i) => l.classList.toggle("on", i === index));
  layers.forEach((pair, i) => pair.forEach((img) => img.classList.toggle("on", i === index)));
}

links.forEach((link, i) => {
  link.addEventListener("pointerenter", () => select(i));
  link.addEventListener("focus", () => select(i));
});

document.addEventListener("keydown", (event) => {
  const step = { ArrowRight: 1, ArrowLeft: -1 }[event.key];
  if (!step || event.altKey || event.metaKey || event.ctrlKey) return;
  const now = links.findIndex((l) => l.classList.contains("on"));
  links[(now + step + links.length) % links.length].focus();
  event.preventDefault();
});

select(0);
