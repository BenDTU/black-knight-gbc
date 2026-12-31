// Runs ravenkeep.gbc in the browser on the Boytacean emulator.
import init, { GameBoy, GameBoyMode, PadKey } from "./vendor/boytacean/boytacean.js";

const FRAME_MS = 70224 / 4194304 * 1000;   // one Game Boy frame
const SAVE_KEY = "ravenkeep.sav";
const VOLUME = 1 / 40;

const canvas = document.getElementById("screen");
const context = canvas.getContext("2d");
const image = context.createImageData(160, 144);
const statusLine = document.getElementById("status");
const soundButton = document.getElementById("sound");

let gameboy = null;

// ------------------------------------------------------------------ input
const KEYS = {
  ArrowLeft: "Left", KeyZ: "Left", ShiftLeft: "Left",
  ArrowRight: "A", Slash: "A", ShiftRight: "A",
  ArrowDown: "Down", Space: "Down",
  ArrowUp: "Up", KeyA: "Up",
  KeyL: "B",
  KeyN: "Select",
  Enter: "Start", KeyP: "Start",
};

// A pad button stays down while any key or finger is holding it.
const holders = new Map();

function press(key, source) {
  let set = holders.get(key);
  if (!set) holders.set(key, set = new Set());
  if (!set.size) gameboy?.key_press(PadKey[key]);
  set.add(source);
}

function release(key, source) {
  const set = holders.get(key);
  if (set?.delete(source) && !set.size) gameboy?.key_lift(PadKey[key]);
}

function releaseAll() {
  for (const [key, set] of holders) {
    if (set.size) gameboy?.key_lift(PadKey[key]);
    set.clear();
  }
  for (const button of document.querySelectorAll("button.down")) button.classList.remove("down");
}

addEventListener("keydown", (event) => {
  const key = KEYS[event.code];
  if (!key || event.ctrlKey || event.metaKey || event.altKey) return;
  // let Enter and Space still operate a focused page button
  if (event.target === soundButton && (event.code === "Enter" || event.code === "Space")) return;
  event.preventDefault();
  unlockAudio();
  if (!event.repeat) press(key, event.code);
});
addEventListener("keyup", (event) => {
  const key = KEYS[event.code];
  if (key) release(key, event.code);
});
addEventListener("blur", releaseAll);

for (const button of document.querySelectorAll("button[data-key]")) {
  const key = button.dataset.key;
  const up = (event) => {
    release(key, `pointer${event.pointerId}`);
    button.classList.remove("down");
  };
  button.addEventListener("pointerdown", (event) => {
    event.preventDefault();
    unlockAudio();
    button.setPointerCapture(event.pointerId);
    button.classList.add("down");
    press(key, `pointer${event.pointerId}`);
  });
  button.addEventListener("pointerup", up);
  button.addEventListener("pointercancel", up);
  button.addEventListener("lostpointercapture", up);
  button.addEventListener("contextmenu", (event) => event.preventDefault());
}

// ------------------------------------------------------------------ sound
// Browsers only allow audio to start from a click, tap or key press.
let audio = null;
let audioTime = 0;
let soundOn = true;

function unlockAudio() {
  if (!soundOn) return;
  audio ??= new (window.AudioContext || window.webkitAudioContext)();
  if (audio.state !== "running") audio.resume();
}
addEventListener("pointerup", unlockAudio);

soundButton.addEventListener("click", () => {
  soundOn = !soundOn;
  soundButton.textContent = soundOn ? "Sound on" : "Sound off";
  soundButton.setAttribute("aria-pressed", String(soundOn));
  if (soundOn) unlockAudio();
  else audio?.suspend();
});

function playSound(samples) {
  if (!soundOn || audio?.state !== "running") return;
  const channels = gameboy.audio_channels();
  const length = samples.length / channels;
  if (!length) return;
  const now = audio.currentTime;
  if (audioTime < now) audioTime = now + 0.04;     // ran dry: rebuild a cushion
  if (audioTime > now + 0.2) return;               // too far ahead: drop
  const buffer = audio.createBuffer(channels, length, gameboy.audio_sampling_rate());
  for (let c = 0; c < channels; c++) {
    const data = buffer.getChannelData(c);
    for (let i = 0; i < length; i++) data[i] = samples[i * channels + c] * VOLUME;
  }
  const node = audio.createBufferSource();
  node.buffer = buffer;
  node.connect(audio.destination);
  node.start(audioTime);
  audioTime += buffer.duration;
}

// ------------------------------------------------------------------ high score
let savedText = null;

function loadSave() {
  try {
    savedText = localStorage.getItem(SAVE_KEY);
    if (savedText) gameboy.set_ram_data(Uint8Array.from(atob(savedText), (c) => c.charCodeAt(0)));
  } catch {
    savedText = null;              // storage blocked: play without saving
  }
}

function storeSave() {
  if (!gameboy) return;
  const ram = gameboy.ram_data_eager();
  if (ram[0] !== 0x52 || ram[1] !== 0x4b) return;  // nothing written yet
  const text = btoa(String.fromCharCode(...ram.subarray(0, 8192)));
  if (text === savedText) return;
  try {
    localStorage.setItem(SAVE_KEY, text);
    savedText = text;
  } catch { /* storage blocked */ }
}
setInterval(storeSave, 1000);
addEventListener("pagehide", storeSave);

// ------------------------------------------------------------------ picture
function draw() {
  const rgb = gameboy.frame_buffer_eager();
  const out = image.data;
  for (let i = 0, o = 0; i < rgb.length; i += 3, o += 4) {
    out[o] = rgb[i];
    out[o + 1] = rgb[i + 1];
    out[o + 2] = rgb[i + 2];
    out[o + 3] = 255;
  }
  context.putImageData(image, 0, 0);
}

// Whole device pixels per Game Boy pixel keeps the art crisp.
function resize() {
  const dpr = window.devicePixelRatio || 1;
  const sideways = matchMedia("(orientation: landscape) and (min-width: 560px)").matches;
  const touch = !matchMedia("(hover: hover) and (pointer: fine)").matches;
  const width = innerWidth - 28 - (sideways && touch ? 2 * 100 : 0);
  const height = sideways ? innerHeight - 100 : innerHeight * (touch ? 0.55 : 0.8);
  const scale = Math.max(1, Math.floor(Math.min(width * dpr / 160, height * dpr / 144)));
  canvas.style.width = `${160 * scale / dpr}px`;
  canvas.style.height = `${144 * scale / dpr}px`;
}
addEventListener("resize", resize);
resize();

// ------------------------------------------------------------------ main loop
let last = null;
let owed = 0;

function loop(time) {
  owed += last === null ? FRAME_MS : Math.min(time - last, 4 * FRAME_MS);
  last = time;
  let ran = false;
  while (owed >= FRAME_MS) {
    owed -= FRAME_MS;
    gameboy.next_frame();
    playSound(gameboy.audio_buffer_eager(true));
    ran = true;
  }
  if (ran) draw();
  requestAnimationFrame(loop);
}
document.addEventListener("visibilitychange", () => {
  if (document.hidden) { releaseAll(); storeSave(); }
  last = null;
});

async function main() {
  const [rom] = await Promise.all([
    fetch("ravenkeep.gbc").then((response) => {
      if (!response.ok) throw new Error(`ROM download failed (${response.status})`);
      return response.arrayBuffer();
    }),
    init(),
  ]);
  const machine = new GameBoy(GameBoyMode.Cgb);
  machine.load_unsafe(true);
  machine.load_rom_wa(new Uint8Array(rom));
  gameboy = machine;
  loadSave();
  statusLine.textContent = "";
  requestAnimationFrame(loop);
}

main().catch((error) => {
  console.error(error);
  statusLine.textContent = `Could not start: ${error.message}`;
});
