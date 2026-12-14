"use strict";

const byId = (id) => document.getElementById(id);
const volume = byId("volume");
const equalizer = ["bass", "mid", "treble"].map(byId);
const stationList = byId("station-list");
const reset = byId("reset-eq");
const cover = byId("cover");
const meter = byId("volume-meter");
const statusNames = {
  starting: "Starting", wifi: "Wi-Fi", wifi_setup: "USB setup",
  connecting: "Connecting", buffering: "Buffering", playing: "Live",
  retry: "Retrying", credentials: "Wi-Fi setup", error: "Playback error",
};

let state;
let online = false;
let triedConnection = false;
let currentStationButton;
let pendingStationButton;
let stationTabStop;
let hoveredStation;
let focusedStation;
let coverStation;
let notice = "";
let pollTimer;
let volumeTimer;
let syncing = false;
let activeWrite;
const pending = new Map();
const drafts = new Set();
const stationButtons = new Map();
const segments = Array.from({length: 25}, () => meter.appendChild(document.createElement("span")));

function showStations(catalog) {
  stationList.replaceChildren(...catalog.map((station) => {
    const {id, name} = station;
    const item = document.createElement("li");
    const button = document.createElement("button");
    button.type = "button";
    button.className = "station-row";
    button.tabIndex = -1;
    const image = new Image(36, 36);
    image.alt = "";
    image.loading = "lazy";
    image.decoding = "async";
    image.src = `/covers/${encodeURIComponent(id)}`;
    const label = document.createElement("span");
    label.textContent = name;
    button.append(image, label);
    button.addEventListener("pointerenter", (event) => {
      if (event.pointerType === "touch") return;
      hoveredStation = station;
      renderListening();
    });
    button.addEventListener("focus", () => {
      focusedStation = button.matches(":focus-visible") ? station : undefined;
      if (focusedStation) hoveredStation = undefined;
      renderListening();
    });
    button.addEventListener("click", () => {
      const requested = pending.get("station")?.station ?? activeWrite?.station ?? state.station;
      if (id !== requested) queue("station", {station: id});
    });
    item.append(button);
    stationButtons.set(id, button);
    return item;
  }));
  byId("station-loading").hidden = true;
}

function setStationTabStop(button) {
  if (stationTabStop === button) return;
  if (stationTabStop) stationTabStop.tabIndex = -1;
  button.tabIndex = 0;
  stationTabStop = button;
}

function renderStations(requested) {
  const current = stationButtons.get(state.station);
  if (currentStationButton !== current) {
    if (!currentStationButton && current && current.offsetTop + current.offsetHeight > stationList.clientHeight) {
      stationList.scrollTop = current.offsetTop - current.offsetHeight;
    }
    currentStationButton?.removeAttribute("aria-current");
    current?.setAttribute("aria-current", "true");
    if (current && !stationList.contains(document.activeElement)) setStationTabStop(current);
    currentStationButton = current;
  }
  const tuning = requested === state.station ? undefined : stationButtons.get(requested);
  if (pendingStationButton !== tuning) {
    pendingStationButton?.removeAttribute("aria-busy");
    tuning?.setAttribute("aria-busy", "true");
    pendingStationButton = tuning;
  }
}

function renderVolume() {
  const value = volume.valueAsNumber;
  const text = `${value}%`;
  byId("volume-value").textContent = text;
  byId("header-volume").textContent = `VOL ${text}`;
  volume.setAttribute("aria-valuetext", text);
  segments.forEach((segment, index) => {
    const fill = Math.max(0, Math.min(100, (value - index * 4) * 25));
    segment.style.setProperty("--fill", `${fill}%`);
  });
}

function renderBand(input) {
  const value = input.valueAsNumber;
  const text = `${value > 0 ? "+" : ""}${value} dB`;
  input.parentElement.querySelector("output").textContent = text;
  input.setAttribute("aria-valuetext", text);
}

function renderListening() {
  if (!state) return;
  const candidate = hoveredStation ?? focusedStation;
  const preview = candidate && candidate.id !== state.station ? candidate : null;
  const station = preview ?? state;
  byId("listening-title").textContent = preview ? "Station preview" : "Listening";
  byId("station-name").textContent = station.name;
  const description = byId("station-description");
  description.textContent = station.description ?? "";
  description.hidden = !description.textContent;
  byId("track-details").hidden = Boolean(preview);
  const playing = byId("preview-playing");
  playing.hidden = !preview;
  if (preview) playing.textContent = `Tuned to ${state.name}`;
  byId("track-title").textContent = state.title || (state.metadata === "loading" ? "Waiting for track information" : "Track information unavailable");
  byId("track-artist").textContent = state.artist;
  byId("track-stale").hidden = state.metadata !== "stale";

  const stationId = preview?.id ?? state.station;
  if (coverStation !== stationId) {
    coverStation = stationId;
    cover.hidden = true;
    cover.src = `/covers/${encodeURIComponent(stationId)}`;
  }
}

function render() {
  const enabled = online && stationButtons.size > 0;
  for (const id of ["station-controls", "volume-controls", "eq-controls"]) byId(id).disabled = !enabled;
  const message = byId("notice");
  const connectionMessage = state ? "Connection lost. Reconnecting to the player." :
    "Could not reach the player. Retrying…";
  message.textContent = online ? notice : triedConnection ? connectionMessage : "";
  message.hidden = !message.textContent;
  byId("status").textContent = online ? statusNames[state.status] || "Connecting" : state ? "Offline" : "Connecting";
  if (!state) return;

  const signal = byId("signal");
  signal.dataset.bars = online ? state.signal : 0;
  signal.setAttribute("aria-label", online ? `Wi-Fi signal ${state.signal} of 4 bars` : "Wi-Fi signal unknown");
  renderListening();

  let requested = state.station;
  let gain = state.volume;
  let bands = state.eq.slice();
  for (const update of [activeWrite, ...pending.values()]) {
    if (!update) continue;
    if ("station" in update) requested = update.station;
    if ("volume" in update) gain = update.volume;
    if ("eq" in update) bands = update.eq.slice();
    if ("band" in update) bands[update.band] = update.db;
  }
  if (!drafts.has(volume)) volume.value = gain;
  renderVolume();
  renderStations(requested);

  equalizer.forEach((input, band) => {
    if (!drafts.has(input)) input.value = bands[band];
    renderBand(input);
  });
  byId("eq-active").hidden = state.eq.every((db) => db === 0);
  reset.disabled = !enabled || bands.every((db) => db === 0);
}

async function request(path, update) {
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), 4000);
  try {
    const options = {cache: "no-store", signal: controller.signal};
    if (update) {
      options.method = "POST";
      options.headers = {"Content-Type": "application/json"};
      options.body = JSON.stringify(update);
    }
    const response = await fetch(path, options);
    const result = await response.json();
    if (!response.ok) throw new Error(result.error || "Player request failed.");
    return result;
  } finally {
    clearTimeout(timeout);
  }
}

// Keep reads and writes in order so an older poll cannot overwrite a change.
async function sync() {
  if (syncing) return;
  syncing = true;
  clearTimeout(pollTimer);
  if (!pending.size) {
    try {
      if (!stationButtons.size) showStations(await request("/api/stations"));
      state = await request("/api/state");
      online = true;
    } catch {
      online = false;
      clearTimeout(volumeTimer);
      drafts.clear();
    }
    triedConnection = true;
    render();
  }
  while (pending.size) {
    const [key, update] = pending.entries().next().value;
    pending.delete(key);
    activeWrite = update;
    try {
      state = await request("/api/state", update);
      online = true;
    } catch (error) {
      notice = error instanceof TypeError || error.name === "AbortError" ?
        "Could not confirm the change. Check the current setting before trying again." : error.message;
    }
    activeWrite = undefined;
    render();
  }
  syncing = false;
  pollTimer = setTimeout(sync, 1000);
}

function queue(key, update) {
  notice = "";
  pending.delete(key);
  pending.set(key, update);
  render();
  sync();
}

cover.addEventListener("load", () => { cover.hidden = false; });
cover.addEventListener("error", () => { cover.hidden = true; });
stationList.addEventListener("pointerleave", () => {
  hoveredStation = undefined;
  renderListening();
});
stationList.addEventListener("focusin", (event) => {
  setStationTabStop(event.target);
});
stationList.addEventListener("focusout", (event) => {
  if (stationList.contains(event.relatedTarget)) return;
  focusedStation = undefined;
  renderListening();
});
stationList.addEventListener("keydown", (event) => {
  const row = event.target.parentElement;
  let next;
  switch (event.key) {
    case "ArrowUp": next = row.previousElementSibling; break;
    case "ArrowDown": next = row.nextElementSibling; break;
    case "Home": next = stationList.firstElementChild; break;
    case "End": next = stationList.lastElementChild; break;
    default: return;
  }
  event.preventDefault();
  next?.firstElementChild.focus();
});

volume.addEventListener("input", () => {
  drafts.add(volume);
  renderVolume();
  clearTimeout(volumeTimer);
  volumeTimer = setTimeout(() => queue("volume", {volume: volume.valueAsNumber}), 80);
});
volume.addEventListener("change", () => {
  clearTimeout(volumeTimer);
  drafts.delete(volume);
  queue("volume", {volume: volume.valueAsNumber});
});
equalizer.forEach((input, band) => {
  input.addEventListener("input", () => {
    drafts.add(input);
    renderBand(input);
  });
  input.addEventListener("change", () => {
    drafts.delete(input);
    queue(input.id, {band, db: input.valueAsNumber});
  });
});
for (const input of [volume, ...equalizer]) {
  input.addEventListener("pointercancel", () => {
    if (input === volume) clearTimeout(volumeTimer);
    drafts.delete(input);
    render();
  });
}
reset.addEventListener("click", () => {
  for (const input of equalizer) {
    drafts.delete(input);
    pending.delete(input.id);
  }
  queue("eq", {eq: [0, 0, 0]});
});

sync();
