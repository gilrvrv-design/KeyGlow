// webpage.h — the KeyGlow Adafruit prototype web app (same as KeyGlow Mic's) (KeyGlow v2 plus Listen mode and the microphone panel)
// Based on the KeyGlow web app, served by the ESP32 at http://192.168.4.1
//
// Everything (HTML, CSS, JavaScript, MIDI reader) is in this one string because
// the ESP32's Wi-Fi network has no internet, so the page can't load anything
// from outside. Edit it like a normal HTML file; just keep the first and last
// lines of the PAGE string below (the C++ "raw string" wrapper) as they are.

#pragma once

const char PAGE[] = R"KG(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>KeyGlow Demo</title>
<style>
  :root {
    color-scheme: dark;
    --bg: #0d0d10; --card: #17171c; --line: #2a2a32; --text: #f3f3f6; --muted: #9b9ba8;
    --accent: #ff3ea5; --accent-soft: #3a1630; --now: #22e07a; --left: #ff8a1f; --next: #4f7dff; --warn: #ffb547; --bad: #ff5d5d;
  }
  * { box-sizing: border-box; }
  body { margin: 0; background: var(--bg); color: var(--text);
         font: 15px/1.45 system-ui, -apple-system, "Segoe UI", Roboto, sans-serif; }
  header { display: flex; align-items: center; justify-content: space-between;
           max-width: 720px; margin: 0 auto; padding: 18px 16px 6px; }
  h1 { margin: 0; font-size: 24px; letter-spacing: .3px; }
  h1 span { color: var(--accent); }
  h2 { margin: 0 0 12px; font-size: 16px; }
  main { max-width: 720px; margin: 0 auto; padding: 8px 16px 40px; display: grid; gap: 14px; }
  .card { background: var(--card); border: 1px solid var(--line); border-radius: 14px; padding: 16px; }
  .pill { font-size: 12px; padding: 4px 10px; border-radius: 99px; background: #26262e; color: var(--muted); }
  .pill.on { background: #10331f; color: var(--now); }
  .pill.off { background: #3a1a1a; color: var(--bad); }
  .label { font-size: 12px; text-transform: uppercase; letter-spacing: .8px; color: var(--muted); }
  #songName { font-size: 22px; font-weight: 650; margin: 2px 0; overflow-wrap: anywhere; }
  #stateLine { color: var(--muted); }
  .progress { height: 6px; background: #26262e; border-radius: 99px; margin: 12px 0 14px; overflow: hidden; }
  #bar { height: 100%; width: 0; background: var(--accent); transition: width .25s; }
  .kbd svg { width: 100%; height: auto; display: block; }
  .kbd .w { fill: #f4f4f6; stroke: #1b1b20; stroke-width: 1; }
  .kbd .b { fill: #1d1d22; stroke: #000; stroke-width: 1; }
  .kbd .now  { fill: var(--now); }
  .kbd .left { fill: var(--now); }
  .kbd .next { fill: var(--next); }
  .kbd text { font-size: 8px; fill: #7b7b88; text-anchor: middle; pointer-events: none; }
  .micbox { margin-top: 14px; padding: 12px; border: 1px solid var(--line); border-radius: 12px; background: #1c1c22; }
  .meter { height: 8px; background: #26262e; border-radius: 99px; margin-top: 8px; overflow: hidden; }
  #micBar { height: 100%; width: 0; background: var(--now); transition: width .12s; }
  .legend { display: flex; gap: 16px; font-size: 13px; color: var(--muted); margin-top: 8px; }
  .dot { display: inline-block; width: 10px; height: 10px; border-radius: 3px; margin-right: 6px; vertical-align: -1px; }
  .controls button { white-space: nowrap; padding: 10px 8px; }
  button { font: inherit; color: var(--text); background: #26262e; border: 1px solid var(--line);
           border-radius: 10px; padding: 10px 14px; cursor: pointer; min-height: 44px; }
  button:hover:not(:disabled) { border-color: #4a4a55; }
  button:disabled { opacity: .45; cursor: default; }
  button.primary { background: var(--accent); border-color: var(--accent); color: #fff; font-weight: 650; }
  .controls { display: grid; grid-template-columns: 1.3fr 1fr 1fr; gap: 8px; margin-top: 14px; }
  .row { display: flex; align-items: center; gap: 10px; flex-wrap: wrap; margin-top: 14px; }
  .seg { display: inline-flex; background: #26262e; border: 1px solid var(--line); border-radius: 10px; padding: 3px; }
  .seg button { border: 0; background: transparent; min-height: 36px; padding: 6px 16px; color: var(--muted); }
  .seg button.active { background: var(--accent-soft); color: var(--accent); font-weight: 650; }
  .hint { color: var(--muted); font-size: 13px; margin: 6px 0 0; }
  .tempo { display: grid; grid-template-columns: auto 1fr auto; align-items: center; gap: 12px; margin-top: 14px; }
  input[type=range] { width: 100%; accent-color: var(--accent); }
  output { font-variant-numeric: tabular-nums; min-width: 44px; text-align: right; }
  .songs { display: grid; gap: 8px; }
  .songs button { text-align: left; display: flex; justify-content: space-between; align-items: center; }
  .songs button.active { border-color: var(--accent); background: var(--accent-soft); }
  .songs small { color: var(--muted); }
  .file { display: block; border: 1.5px dashed #444450; border-radius: 12px; padding: 18px; text-align: center;
          color: var(--muted); cursor: pointer; }
  .file:hover { border-color: var(--accent); color: var(--text); }
  .file input { display: none; }
  select { font: inherit; color: var(--text); background: #26262e; border: 1px solid var(--line);
           border-radius: 10px; padding: 9px 10px; width: 100%; min-height: 44px; }
  canvas { width: 100%; height: 130px; display: block; background: #101014; border-radius: 10px; margin-top: 12px; }
  .msg { margin: 10px 0 0; font-size: 14px; }
  .msg.ok { color: var(--now); } .msg.warn { color: var(--warn); } .msg.bad { color: var(--bad); }
  .stack { display: grid; gap: 6px; }
  .sendrow { display: grid; grid-template-columns: 1fr 2fr; gap: 8px; margin-top: 6px; }
  .check { display: flex; align-items: center; gap: 8px; font-size: 14px; color: var(--muted); min-height: 36px; }
  .check input { width: 18px; height: 18px; accent-color: var(--accent); }
  .banner { border-color: var(--accent); background: var(--accent-soft); }
  input.text { font: inherit; color: var(--text); background: #26262e; border: 1px solid var(--line); border-radius: 10px;
               padding: 9px 10px; width: 100%; min-height: 44px; }
  a { color: var(--accent); }
  [hidden] { display: none !important; }
</style>
</head>
<body>
<header>
  <h1>Key<span>Glow</span> <small style="font-size:14px;color:var(--muted);font-weight:500">Demo · both strips</small></h1>
  <span id="conn" class="pill">Connecting…</span>
</header>

<main>
  <section class="card banner" id="wifiBanner" hidden>
    <b>Want to keep your internet?</b>
    <p class="hint" style="margin:4px 0 10px">While this phone is on the KeyGlow hotspot, other apps can't go online.
      Connect KeyGlow to your home Wi-Fi once, and your phone stays on its normal Wi-Fi.</p>
    <button id="bannerSetup" class="primary">Set up Wi-Fi</button>
  </section>
  <section class="card">
    <div class="label">Now loaded</div>
    <div id="songName">—</div>
    <div id="stateLine">Ready</div>
    <div class="progress"><div id="bar"></div></div>
    <div id="kbd" class="kbd"></div>
    <div class="legend"><span><i class="dot" style="background:var(--now)"></i>Play this</span>
                        <span id="legendNext"><i class="dot" style="background:var(--next)"></i>Next</span></div>
    <div class="controls">
      <button id="playBtn" class="primary">Play</button>
      <button id="nextBtn">Skip</button>
      <button id="stopBtn">Stop</button>
    </div>
    <div class="row">
      <span class="label">Wait for me</span>
      <div class="seg" id="modeSeg">
        <button data-mode="auto">Off</button>
        <button data-mode="listen">On</button>
      </div>
    </div>
    <p class="hint" id="modeHint">Plays at the set tempo.</p>
    <div class="row">
      <span class="label">LED strip</span>
      <div class="seg" id="stripSeg"><button data-strip="0">Amazon</button><button data-strip="1">Adafruit</button><button data-strip="2">Both</button></div>
    </div>
    <div class="row">
      <span class="label">Show next key</span>
      <div class="seg" id="nextSeg"><button data-next="0">Off</button><button data-next="1">On</button></div>
    </div>
    <div class="micbox">
      <div class="row" style="justify-content:space-between;margin-top:0">
        <span class="label">Microphone</span><span class="hint" id="micHeard" style="margin:0">Hearing: –</span>
      </div>
      <div class="meter" aria-hidden="true"><div id="micBar"></div></div>
      <p class="hint" id="micWant" style="margin:6px 0 0"></p>
      <label class="tempo"><span>Sensitivity</span>
        <input type="range" id="micSens" min="1" max="8" step="0.5" value="3">
        <output id="micSensOut">3</output></label>
      <p class="hint">Turn it up if Listen mode misses notes played softly. Turn it down if it moves on by itself in a noisy room.</p>
    </div>
    <label class="tempo"><span>Tempo</span>
      <input type="range" id="tempo" min="30" max="200" step="5" value="100">
      <output id="tempoOut">100%</output></label>
    <div class="row">
      <button id="soundBtn" aria-pressed="false">Sound: off</button>
      <span class="hint" id="soundHint">Plays the piano on this phone, in time with the lights.</span>
    </div>
    <div id="offsetRow" hidden>
      <label class="tempo"><span>Sound timing</span>
        <input type="range" id="offset" min="-300" max="300" step="10" value="0">
        <output id="offsetOut" style="min-width:7.5em">0 ms</output></label>
      <p class="hint">Leave at 0 for the phone's speaker. Bluetooth speakers are late: slide left until the sound matches the lights.
        On an iPhone, turn the silent switch off.</p>
    </div>
  </section>

  <section class="card">
    <h2>Songs</h2>
    <div class="songs" id="songList"></div>
  </section>

  <section class="card">
    <h2>Upload a piano MIDI file</h2>
    <label class="file"><input type="file" id="file" accept=".mid,.midi,audio/midi,audio/x-midi">
      <span id="fileLabel">Choose a .mid file</span></label>
    <div id="midiPanel" class="stack" hidden>
      <canvas id="roll"></canvas>
      <span id="midiInfo" class="hint" style="margin:0"></span>
      <label class="check"><input type="checkbox" id="fold"> Move notes outside the LED strip by octaves</label>
      <div class="sendrow">
        <button id="previewBtn">Preview</button>
        <button id="sendBtn" class="primary">Send to KeyGlow</button>
      </div>
    </div>
    <p id="uploadMsg" class="msg"></p>
    <p class="hint">Piano sound: Salamander Grand Piano by Alexander Holm (CC BY 3.0).</p>
  </section>

  <section class="card" id="wifiCard">
    <h2>Wi-Fi</h2>
    <p id="wifiStatus" class="hint" style="margin-top:0">Checking…</p>
    <div id="wifiForm" class="stack" hidden>
      <label class="stack"><span class="label">Your Wi-Fi network</span><select id="ssidSel"></select></label>
      <input id="ssidOther" class="text" placeholder="Network name" autocomplete="off" autocapitalize="off" hidden>
      <label class="stack"><span class="label">Password</span>
        <input id="wifiPass" class="text" type="password" autocomplete="off" autocapitalize="off"></label>
      <label class="check"><input type="checkbox" id="showPass"> Show password</label>
      <div class="sendrow"><button id="scanBtn">Search again</button><button id="joinBtn" class="primary">Connect KeyGlow</button></div>
    </div>
    <div id="wifiDone" class="stack" hidden>
      <p class="msg ok" style="margin:0"><b>Connected!</b> From now on, open KeyGlow at:</p>
      <p id="doneLinks" class="hint" style="margin:0"></p>
      <p class="hint" style="margin:0">Bookmark it. Then tap Finish: KeyGlow turns its hotspot off and your phone goes back to your normal Wi-Fi.</p>
      <button id="finishBtn" class="primary">Finish</button>
    </div>
    <div class="row"><button id="wifiChange">Set up Wi-Fi</button><button id="wifiForget" hidden>Forget Wi-Fi</button></div>
    <p id="wifiMsg" class="msg"></p>
  </section>

  <section class="card">
    <h2>Setup</h2>
    <button id="calBtn">Calibrate LEDs</button>
    <p class="hint">Lights every C in red and middle C in white. If they're not over the C keys, change
      <code>LED_OFFSET</code> in the code. Press Stop to finish.</p>
  </section>
</main>

<script>
const $ = id => document.getElementById(id);
const NAMES = ['C','C#','D','D#','E','F','F#','G','G#','A','A#','B'];
const noteName = p => NAMES[p % 12] + (Math.floor(p / 12) - 1);
const isBlack = p => [1,3,6,8,10].includes(p % 12);

let info = { low: 48, high: 119, maxSteps: 2500, maxPoly: 8, songs: [] };
let st = null, kbdRange = '', draggingTempo = false;

// ------------------------------------------------------------ talking to the ESP32
async function api(path, opts = {}) {
  const ctl = new AbortController();
  const timer = setTimeout(() => ctl.abort(), 4000);
  try {
    const r = await fetch(path, { ...opts, signal: ctl.signal });
    const text = await r.text();
    if (!r.ok) throw new Error(text || r.statusText);
    setOnline(true);
    return text ? JSON.parse(text) : null;
  } catch (e) {
    if (e.name === 'AbortError' || e instanceof TypeError) setOnline(false);
    throw e;
  } finally { clearTimeout(timer); }
}
function setOnline(on) {
  const c = $('conn');
  c.textContent = on ? 'Connected' : 'Not connected';
  c.className = 'pill ' + (on ? 'on' : 'off');
}
function cmd(c, v) {
  const q = '/cmd?c=' + c + (v === undefined ? '' : '&v=' + encodeURIComponent(v));
  const t0 = performance.now();
  return api(q).then(s => { onTiming(s, performance.now() - t0); showStatus(s); }).catch(() => {});
}
async function poll() {
  const t0 = performance.now();
  try { const s = await api('/status'); onTiming(s, performance.now() - t0); showStatus(s); } catch (e) {}
  const busy = st && (st.state === 'playing' || st.state === 'countin');
  setTimeout(poll, document.hidden ? 2000 : busy ? 150 : 300);   // check more often while playing
}

// ------------------------------------------------------------ microphone panel
// Sensitivity slider: right = more sensitive. The ESP32 wants "how many times louder
// than the room", so slider 3 = 4x, 1 = 12x, 8 = 1.5x.
let draggingSens = false;
function showMic(m) {
  if (!m) return;
  const pct = m.lvl <= 1 ? 0 : Math.min(100, Math.log10(m.lvl) * 40);
  $('micBar').style.width = pct + '%';
  $('micHeard').textContent = 'Hearing: ' + (m.heard >= 0 ? noteName(m.heard) : '–');
  $('micWant').textContent = m.want && m.want.length
    ? 'Waiting for: ' + m.want.map((p, i) => noteName(p) + ((m.got >> i) & 1 ? ' ✓' : '')).join('  ')
    : 'In Listen mode, this shows the note KeyGlow is waiting for.';
  if (!draggingSens) { const v = Math.round(12 / m.sens * 2) / 2; $('micSens').value = v; $('micSensOut').textContent = v; }
}
$('micSens').oninput = e => { draggingSens = true; $('micSensOut').textContent = e.target.value; };
$('micSens').onchange = e => { draggingSens = false; cmd('micsens', (12 / +e.target.value).toFixed(2)); };

// ------------------------------------------------------------ status display
const STATE_TEXT = { idle: 'Ready', countin: 'Get ready…', playing: 'Playing', paused: 'Paused', calibrate: 'Calibrating' };

function showStatus(s) {
  if (!s) return;
  st = s;
  $('songName').textContent = s.name || '—';
  const pos = s.state === 'playing' || s.state === 'paused' ? `step ${s.index + 1} of ${s.count}` : `${s.count} steps`;
  $('stateLine').textContent = `${STATE_TEXT[s.state] || s.state} · ${pos}`;
  $('bar').style.width = (s.count && (s.state === 'playing' || s.state === 'paused') ? (s.index / s.count) * 100 : 0) + '%';

  const pb = $('playBtn');
  pb.textContent = s.state === 'playing' ? 'Pause'
                 : s.state === 'paused' ? 'Resume' : s.state === 'countin' ? 'Starting…' : 'Play';
  pb.disabled = s.state === 'countin';
  $('nextBtn').disabled = !(s.state === 'playing' || s.state === 'paused');

  document.querySelectorAll('#modeSeg button').forEach(b => b.classList.toggle('active', b.dataset.mode === s.mode));
  $('modeHint').textContent = s.mode === 'listen'
    ? 'On: play the lit key on the piano and KeyGlow moves on when it hears it. Skip jumps past a note.'
    : 'Off: plays at the set tempo without waiting for you.';
  showMic(s.mic);

  if (!draggingTempo) { $('tempo').value = s.tempo; $('tempoOut').textContent = s.tempo + '%'; }

  renderSongs();
  drawKeyboard(s.lo, s.hi);
  const right = new Set(), left = new Set(), next = new Set();
  for (const v of s.cur || []) ((v & 256) ? left : right).add(v & 127);
  if (s.shownext) for (const v of s.next || []) next.add(v & 127);
  $('legendNext').hidden = !s.shownext;
  document.querySelectorAll('#stripSeg button').forEach(b => b.classList.toggle('active', +b.dataset.strip === s.strip));
  document.querySelectorAll('#nextSeg button').forEach(b => b.classList.toggle('active', (b.dataset.next === '1') === !!s.shownext));
  document.querySelectorAll('#kbd rect').forEach(r => {
    const p = +r.dataset.p;
    r.classList.toggle('now', right.has(p));
    r.classList.toggle('left', left.has(p) && !right.has(p));
    r.classList.toggle('next', next.has(p) && !right.has(p) && !left.has(p));
  });
}

function renderSongs() {
  const list = $('songList');
  const key = JSON.stringify([info.songs, st && st.song, st && st.name]);
  if (list.dataset.key === key) return;
  list.dataset.key = key;
  list.innerHTML = '';
  info.songs.forEach((name, i) => {
    const b = document.createElement('button');
    b.innerHTML = `<span></span><small>${i === (st && st.song) ? 'Loaded' : ''}</small>`;
    b.firstChild.textContent = name;
    b.classList.toggle('active', st && st.song === i);
    b.onclick = () => cmd('select', i);
    list.appendChild(b);
  });
  if (st && st.song === -1) {
    const b = document.createElement('button');
    b.className = 'active';
    b.innerHTML = '<span></span><small>Uploaded</small>';
    b.firstChild.textContent = st.name;
    list.appendChild(b);
  }
}

// On-screen keyboard covering the current song's range (at least two octaves)
function drawKeyboard(lo, hi) {
  if (!(lo > 0)) { lo = 60; hi = 72; }
  let start = Math.floor(lo / 12) * 12;
  let end = Math.max(Math.ceil((hi + 1) / 12) * 12, start + 24);
  const key = start + '-' + end;
  if (key === kbdRange) return;
  kbdRange = key;
  const W = 22, H = 90, BW = 13, BH = 56;
  let whites = [], blacks = [], x = 0;
  for (let p = start; p <= end; p++) {
    if (isBlack(p)) blacks.push(`<rect class="b" data-p="${p}" x="${x - BW / 2}" y="0" width="${BW}" height="${BH}" rx="2"/>`);
    else {
      whites.push(`<rect class="w" data-p="${p}" x="${x}" y="0" width="${W}" height="${H}" rx="3"/>`);
      if (p % 12 === 0) whites.push(`<text x="${x + W / 2}" y="${H - 6}">${noteName(p)}</text>`);
      x += W;
    }
  }
  $('kbd').innerHTML = `<svg viewBox="-1 -1 ${x + 2} ${H + 2}" role="img" aria-label="Keyboard showing lit keys">${whites.join('')}${blacks.join('')}</svg>`;
}

// ------------------------------------------------------------ controls
$('playBtn').onclick = () => cmd('play');
$('stopBtn').onclick = () => cmd('stop');
$('nextBtn').onclick = () => cmd('next');
$('calBtn').onclick  = () => cmd('calibrate');
document.querySelectorAll('#modeSeg button').forEach(b => b.onclick = () => cmd('mode', b.dataset.mode));
document.querySelectorAll('#nextSeg button').forEach(b => b.onclick = () => cmd('shownext', b.dataset.next));
document.querySelectorAll('#stripSeg button').forEach(b => b.onclick = () => cmd('strip', b.dataset.strip));
$('tempo').oninput  = e => { draggingTempo = true; $('tempoOut').textContent = e.target.value + '%'; };
$('tempo').onchange = e => { draggingTempo = false; cmd('tempo', e.target.value); };

// ===================== KeyGlow piano-file reader =====================
// Reads a MIDI file that is already a piano arrangement and keeps every note.
// Hands: two or more tracks -> highest track is the right hand, lowest the left;
//        one track -> notes below middle C are the left hand.
// Output: "steps" for the ESP32 (a duration plus the keys lit during it; each key
// value = pitch + 128 if still held from an earlier step + 256 if left hand) and
// "sound" notes with loudness and sustain pedal, for playing it back in the browser.
const KG_NAMES = ['C','C#','D','Eb','E','F','F#','G','Ab','A','Bb','B'];
const kgNoteName = p => KG_NAMES[p % 12] + (Math.floor(p / 12) - 1);

function parseMidi(buf) {
  const d = new DataView(buf);
  const str = (at, n) => { let s = ''; for (let i = 0; i < n && at + i < d.byteLength; i++) s += String.fromCharCode(d.getUint8(at + i)); return s; };
  if (d.byteLength < 14 || str(0, 4) !== 'MThd') throw new Error("This doesn't look like a MIDI file.");
  const ntrk = d.getUint16(10), div = d.getUint16(12);
  if (div & 0x8000) throw new Error("This MIDI file uses SMPTE timing, which isn't supported.");
  let p = 8 + d.getUint32(4);
  const tempos = [], tracks = [], pedal = [];          // pedal: {tick, ch, down}
  for (let t = 0; t < ntrk && p + 8 <= d.byteLength; t++) {
    const id = str(p, 4), len = d.getUint32(p + 4);
    p += 8;
    const end = Math.min(p + len, d.byteLength);
    if (id !== 'MTrk') { p = end; continue; }
    const vlq = () => { let v = 0, b; do { b = d.getUint8(p++); v = (v << 7) | (b & 0x7f); } while (b & 0x80 && p < end); return v; };
    let tick = 0, rs = 0, name = '';
    const open = {}, notes = [];
    while (p < end) {
      tick += vlq();
      if (p >= end) break;
      let s = d.getUint8(p);
      if (s & 0x80) { p++; if (s < 0xF0) rs = s; }
      else if (rs) s = rs;                                   // running status
      else throw new Error('The MIDI file seems to be damaged.');
      if (s === 0xFF) {                                      // meta event
        const type = d.getUint8(p++), ml = vlq();
        if (type === 0x51 && ml === 3) tempos.push({ tick, us: (d.getUint8(p) << 16) | (d.getUint8(p + 1) << 8) | d.getUint8(p + 2) });
        if (type === 0x03 && !name) name = str(p, ml).trim();
        p += ml;
        if (type === 0x2F) break;
      } else if (s === 0xF0 || s === 0xF7) {                 // sysex
        p += vlq();
      } else {                                               // channel message
        const type = s & 0xF0, ch = s & 0x0F;
        const a = d.getUint8(p++);
        const b = (type === 0xC0 || type === 0xD0) ? 0 : d.getUint8(p++);
        const k = ch * 128 + a;
        if (type === 0xB0 && a === 64) pedal.push({ tick, ch, down: b >= 64 });
        else if (type === 0x90 && b > 0) (open[k] = open[k] || []).push({ tick, vel: b });
        else if ((type === 0x80 || type === 0x90) && open[k] && open[k].length) {
          const o = open[k].shift();
          notes.push({ ch, pitch: a, vel: o.vel, start: o.tick, end: tick });
        }
      }
    }
    for (const k in open) for (const o of open[k]) notes.push({ ch: Math.floor(k / 128), pitch: k % 128, vel: o.vel, start: o.tick, end: tick });
    tracks.push({ name, notes: notes.filter(n => n.end > n.start && n.ch !== 9) });
    p = end;
  }
  tempos.sort((a, b) => a.tick - b.tick);
  const segs = [{ tick: 0, ms: 0, us: tempos.length && tempos[0].tick === 0 ? tempos[0].us : 500000 }];
  for (const tp of tempos) {
    const last = segs[segs.length - 1];
    if (tp.tick === last.tick) { last.us = tp.us; continue; }
    segs.push({ tick: tp.tick, ms: last.ms + (tp.tick - last.tick) * last.us / div / 1000, us: tp.us });
  }
  const toMs = tick => { let s = segs[0]; for (const x of segs) { if (x.tick <= tick) s = x; else break; } return s.ms + (tick - s.tick) * s.us / div / 1000; };
  pedal.sort((a, b) => a.tick - b.tick);
  return { div, tracks, toMs, pedal, bpm: Math.round(60e6 / segs[0].us) };
}

// range: {low, high} = MIDI notes the LED strip covers. fold: move outside notes by octaves.
function readPiano(midi, range, opts = {}) {
  const maxPoly = opts.maxPoly || 8, fold = !!opts.fold;
  const CHORD_MS = 35;      // notes starting this close together are played as one chord
  const JOIN_MS = 90;       // a key released this soon before the next chord stays lit until it

  // ---- hands
  const parts = [];
  midi.tracks.forEach(tr => {
    for (const ch of new Set(tr.notes.map(n => n.ch))) {
      const notes = tr.notes.filter(n => n.ch === ch);
      parts.push({ notes, avg: notes.reduce((a, n) => a + n.pitch, 0) / notes.length });
    }
  });
  if (!parts.length) throw new Error('No piano notes found in this file.');
  parts.sort((a, b) => b.avg - a.avg);
  const byTrack = parts.length >= 2;
  const mid = byTrack ? (parts[0].avg + parts[parts.length - 1].avg) / 2 : 0;
  let all = [];
  for (const pt of parts) {
    const leftPart = byTrack && pt.avg < mid;
    for (const n of pt.notes) all.push({ ...n, left: byTrack ? leftPart : n.pitch < 60 });
  }

  // ---- times in ms, pedal-extended sound end
  const pedalBy = {};
  for (const e of midi.pedal) (pedalBy[e.ch] = pedalBy[e.ch] || []).push({ ms: midi.toMs(e.tick), down: e.down });
  const pedalUpAfter = (ch, ms) => {            // when the pedal is released, if it is down at `ms`
    const ev = pedalBy[ch] || [];
    let down = false, i = 0;
    for (; i < ev.length && ev[i].ms <= ms; i++) down = ev[i].down;
    if (!down) return ms;
    for (; i < ev.length; i++) if (!ev[i].down) return ev[i].ms;
    return ms + 4000;
  };
  all = all.map(n => {
    const on = midi.toMs(n.start), off = midi.toMs(n.end);
    return { pitch: n.pitch, vel: n.vel, left: n.left, on, off, soundOff: Math.max(off, pedalUpAfter(n.ch, off)) };
  }).sort((a, b) => a.on - b.on || a.pitch - b.pitch);

  // ---- fit to the LED strip
  let outside = 0, moved = 0;
  for (const n of all) {
    if (n.pitch >= range.low && n.pitch <= range.high) continue;
    if (fold) {
      let p = n.pitch;
      while (p < range.low) p += 12;
      while (p > range.high) p -= 12;
      if (p >= range.low && p <= range.high) { n.pitch = p; moved++; continue; }
    }
    outside++;
  }

  // ---- group chords: snap onsets within CHORD_MS to the first one
  const onsets = [];
  for (const n of all) {
    if (onsets.length && n.on - onsets[onsets.length - 1] <= CHORD_MS) n.on = onsets[onsets.length - 1];
    else onsets.push(n.on);
  }
  // the same key struck twice at once (e.g. by both hands) is one press
  const seen = new Map();
  all = all.filter(n => {
    const k = n.on + ':' + n.pitch, o = seen.get(k);
    if (!o) { seen.set(k, n); return true; }
    o.off = Math.max(o.off, n.off); o.soundOff = Math.max(o.soundOff, n.soundOff); o.vel = Math.max(o.vel, n.vel);
    return false;
  });
  // a key struck again ends the earlier press
  const lastBy = {};
  for (const n of all) {
    const prev = lastBy[n.pitch];
    if (prev && prev.off > n.on) prev.off = n.on;
    lastBy[n.pitch] = n;
  }
  // keep a key lit through tiny gaps before the next chord, so there are fewer steps
  let oi = 0;
  for (const n of [...all].sort((a, b) => a.off - b.off)) {
    while (oi < onsets.length && onsets[oi] < n.off) oi++;
    if (oi < onsets.length && onsets[oi] - n.off <= JOIN_MS) n.off = onsets[oi];
    if (n.off <= n.on) n.off = n.on + 30;
  }

  // ---- steps
  const bounds = [...new Set(all.flatMap(n => [n.on, n.off]))].sort((a, b) => a - b);
  const steps = [], sound = [];
  const stepAt = new Map();
  for (let i = 0; i + 1 < bounds.length; i++) {
    const t0 = bounds[i], t1 = bounds[i + 1];
    let keys = all.filter(n => n.on <= t0 && n.off > t0).map(n => n.pitch | (n.on === t0 ? 0 : 128) | (n.left ? 256 : 0));
    keys.sort((a, b) => (a & 128) - (b & 128));
    keys = keys.slice(0, maxPoly);
    let ms = Math.round(t1) - Math.round(t0);
    const prev = steps[steps.length - 1];
    if (prev && !keys.length && !prev.keys.length) { prev.ms += ms; continue; }
    if (ms < 25 && prev && keys.every(k => k & 128)) { prev.ms += ms; continue; }
    stepAt.set(t0, steps.length);
    while (ms > 65535) { steps.push({ ms: 65535, keys }); keys = keys.map(k => k | 128); ms -= 65535; }
    steps.push({ ms: Math.max(1, ms), keys });
  }
  while (steps.length && !steps[steps.length - 1].keys.length) steps.pop();
  for (const n of all) sound.push({ step: stepAt.has(n.on) ? stepAt.get(n.on) : -1, pitch: n.pitch, vel: n.vel,
                                    at: n.on - all[0].on, dur: n.soundOff - n.on, left: n.left });
  const ps = all.map(n => n.pitch);
  return { steps, sound, outside, moved, notes: all.length, byTrack,
           lowest: Math.min(...ps), highest: Math.max(...ps) };
}

function stepsToText(name, bpm, steps) {
  return name + '\n' + bpm + '\n' + steps.map(s => [s.ms, ...s.keys].join(' ')).join('\n');
}

// ===================== Piano sound: Salamander Grand Piano samples =====================
// Samples by Alexander Holm, CC BY 3.0. Recorded every 3 semitones from A0; each
// note plays the nearest recording, re-pitched. Soft notes are quieter and darker.
const SAMPLE_NOTES = [];
for (let p = 21; p <= 108; p += 3) SAMPLE_NOTES.push(p);
const sampleName = p => ({ 0: 'C', 3: 'Ds', 6: 'Fs', 9: 'A' })[p % 12] + (Math.floor(p / 12) - 1);

class PianoSampler {
  constructor(loadSample) { this.loadSample = loadSample; this.buffers = {}; this.ctx = null; this.ready = null; }
  // loadSample(name) must return a Promise<ArrayBuffer> for e.g. "Ds4"
  start() {
    if (this.ready) return this.ready;
    const AC = window.AudioContext || window.webkitAudioContext;
    this.ctx = new AC();
    const comp = this.ctx.createDynamicsCompressor();
    comp.threshold.value = -14; comp.ratio.value = 4;
    this.out = this.ctx.createGain(); this.out.gain.value = 0.9;
    this.out.connect(comp).connect(this.ctx.destination);
    this.ready = Promise.all(SAMPLE_NOTES.map(async p => {
      const data = await this.loadSample(sampleName(p));
      this.buffers[p] = await new Promise((res, rej) => this.ctx.decodeAudioData(data, res, rej));
    }));
    return this.ready;
  }
  resume() { if (this.ctx && this.ctx.state === 'suspended') this.ctx.resume(); }
  // pitch: MIDI note, at: AudioContext time, dur: seconds the key/pedal holds it, vel: 1-127
  play(pitch, at, dur, vel = 90, level = 1) {
    if (!this.ctx) return null;
    const base = SAMPLE_NOTES.reduce((b, s) => Math.abs(s - pitch) < Math.abs(b - pitch) ? s : b, SAMPLE_NOTES[0]);
    const buf = this.buffers[base];
    if (!buf) return null;
    const src = this.ctx.createBufferSource();
    src.buffer = buf;
    src.playbackRate.value = Math.pow(2, (pitch - base) / 12);
    const v = Math.max(1, Math.min(127, vel)) / 127;
    const tone = this.ctx.createBiquadFilter();
    tone.type = 'lowpass'; tone.frequency.value = 1500 + 12000 * v * v;
    const g = this.ctx.createGain();
    const peak = 0.55 * Math.pow(v, 1.5) * level;
    g.gain.setValueAtTime(peak, at);
    const release = at + Math.max(0.05, dur);
    g.gain.setValueAtTime(peak, release);
    g.gain.setTargetAtTime(0, release, 0.09);              // damper falls on the string
    src.connect(tone).connect(g).connect(this.out);
    src.start(at);
    src.stop(release + 0.6);
    const ctx = this.ctx;
    return { start: at, end: release + 0.6, stop() {               // fade out quickly instead of clicking
      try { const t = ctx.currentTime; g.gain.cancelScheduledValues(t); g.gain.setTargetAtTime(0, t, 0.03); src.stop(t + 0.2); } catch (e) {}
    } };
  }
}

// ------------------------------------------------------------ upload a piano MIDI file
let midi = null, piece = null, songTitle = '';
const HELD = 128, LEFT = 256;
const sampler = new PianoSampler(name =>
  fetch('/piano?n=' + name).then(r => { if (!r.ok) throw new Error('Missing piano sample ' + name); return r.arrayBuffer(); }));

function msg(text, kind) { const m = $('uploadMsg'); m.textContent = text; m.className = 'msg ' + (kind || ''); }
const mmss = ms => { const s = Math.round(ms / 1000); return Math.floor(s / 60) + ':' + String(s % 60).padStart(2, '0'); };

$('file').onchange = async e => {
  const f = e.target.files[0];
  if (!f) return;
  stopPreview();
  $('fileLabel').textContent = f.name;
  songTitle = f.name.replace(/\.(mid|midi)$/i, '').replace(/[_-]+/g, ' ').replace(/[^\x20-\x7E]|["\\]/g, '').trim().slice(0, 40) || 'My song';
  try { midi = parseMidi(await f.arrayBuffer()); rebuild(); }
  catch (err) { $('midiPanel').hidden = true; msg(err.message, 'bad'); return; }
  $('midiPanel').hidden = false;
};
$('fold').onchange = () => { stopPreview(); rebuild(); };

function rebuild() {
  piece = readPiano(midi, { low: info.low, high: info.high }, { maxPoly: info.maxPoly || 8, fold: $('fold').checked });
  const total = piece.steps.reduce((a, s) => a + s.ms, 0);
  $('midiInfo').textContent = `${piece.notes} notes · ${mmss(total)} · ${midi.bpm} bpm · ` +
    (piece.byTrack ? 'hands from the file\'s tracks' : 'left hand = notes below middle C') +
    ` · ${kgNoteName(piece.lowest)}–${kgNoteName(piece.highest)}`;
  if (piece.steps.length > info.maxSteps) msg(`This song has ${piece.steps.length} steps; only the first ${info.maxSteps} will be sent.`, 'warn');
  else if (piece.outside) msg(`${piece.outside} notes are outside your LED strip (${kgNoteName(info.low)}–${kgNoteName(info.high)}) and won't light. Tick the box above to move them by octaves.`, 'warn');
  else if (piece.moved) msg(`${piece.moved} notes were moved by octaves to fit your LED strip.`);
  else msg('');
  drawRoll(piece.steps);
}

// Piano roll: right hand pink, left hand orange
function drawRoll(steps) {
  const c = $('roll'), dpr = window.devicePixelRatio || 1;
  const w = c.clientWidth, h = c.clientHeight;
  c.width = w * dpr; c.height = h * dpr;
  const g = c.getContext('2d');
  g.scale(dpr, dpr);
  g.clearRect(0, 0, w, h);
  const total = steps.reduce((a, s) => a + s.ms, 0);
  const ps = steps.flatMap(s => s.keys.map(v => v & 127));
  if (!ps.length || !total) return;
  const lo = Math.min(...ps) - 1, hi = Math.max(...ps) + 1;
  const y = p => h - 8 - (p - lo) / (hi - lo) * (h - 16);
  const rowH = Math.max(2, (h - 16) / (hi - lo) * 0.8);
  if (lo < info.low) { g.fillStyle = 'rgba(255,93,93,0.10)'; g.fillRect(0, y(info.low - 0.5), w, h); }
  let t = 0;
  for (const s of steps) {
    for (const v of s.keys) {
      g.fillStyle = '#ff3ea5';
      const x0 = 8 + t / total * (w - 16), x1 = 8 + (t + s.ms) / total * (w - 16);
      g.fillRect(x0 + (v & HELD ? 0 : 0.5), y(v & 127) - rowH / 2, Math.max(1, x1 - x0 - (v & HELD ? 0.5 : 1)), rowH);
    }
    t += s.ms;
  }
}

// Listen before sending, with real piano samples
let voices = [], previewTimer = null;
function stopPreview() {
  voices.forEach(v => { try { v.stop(); } catch (e) {} });
  voices = [];
  clearTimeout(previewTimer);
  $('previewBtn').textContent = 'Preview';
}
$('previewBtn').onclick = async () => {
  if (voices.length) { stopPreview(); return; }
  if (!piece) return;
  const btn = $('previewBtn');
  btn.textContent = 'Loading piano…';
  try { await sampler.start(); }
  catch (err) { btn.textContent = 'Preview'; msg('Could not load the piano sound from KeyGlow.', 'bad'); return; }
  sampler.resume();
  const t0 = sampler.ctx.currentTime + 0.15;
  voices = piece.sound.map(n => sampler.play(n.pitch, t0 + n.at / 1000, n.dur / 1000, n.vel)).filter(Boolean);
  btn.textContent = 'Stop preview';
  const end = Math.max(...piece.sound.map(n => n.at + n.dur));
  previewTimer = setTimeout(stopPreview, end + 1200);
};

$('sendBtn').onclick = async () => {
  const body = stepsToText(songTitle, midi.bpm, piece.steps.slice(0, info.maxSteps));
  const btn = $('sendBtn');
  btn.disabled = true; btn.textContent = 'Sending…';
  try {
    showStatus(await api('/upload', { method: 'POST', headers: { 'Content-Type': 'text/plain' }, body }));
    msg(`Sent “${songTitle}”. Press Play to start.`, 'ok');
  } catch (err) {
    msg('Upload failed: ' + (err.message || 'no connection to KeyGlow'), 'bad');
  } finally { btn.disabled = false; btn.textContent = 'Send to KeyGlow'; }
};

window.addEventListener('resize', () => { if (piece && !$('midiPanel').hidden) drawRoll(piece.steps); });

// ------------------------------------------------------------ sound in time with the LEDs
// The phone downloads the song once. Every status reply says where the ESP32 is in
// the song; the phone keeps its own audio clock lined up with that (allowing for the
// time the reply took to arrive) and schedules piano notes a moment ahead, so the
// sound lands when the LEDs change instead of after a network delay.
let soundOn = false, songVer = -1, loadingSong = false, events = [], stepStart = [];
let nextEv = 0, live = [], sync = null, syncKey = '', minRtt = Infinity, lastStepPlayed = -1;
let offsetMs = 0;
try { offsetMs = +localStorage.getItem('kgSoundOffset') || 0; } catch (e) {}

const songPosAt = t => sync.P0 + (t - sync.t0) * 1000 * sync.ts;     // ms into the song, at 100% tempo

function posFromStatus(s) {
  const ts = s.tempo / 100;
  if (s.state === 'countin') return s.el * ts - s.beats * 60000 / s.bpm;   // negative until the first note
  return (stepStart[s.index] || 0) + s.el * ts;
}

async function loadSong(s) {
  const r = await fetch('/song');
  if (!r.ok) throw new Error('song');
  const lines = (await r.text()).split('\n');
  const name = lines[0];
  const steps = lines.slice(2).filter(l => l.trim()).map(l => {
    const v = l.trim().split(/\s+/).map(Number);
    return { ms: v[0], keys: v.slice(1) };
  });
  stepStart = [];
  let t = 0;
  for (const st2 of steps) { stepStart.push(t); t += st2.ms; }
  // If this is the file uploaded from this phone, use its loudness and pedal; otherwise use the steps
  if (piece && songTitle === name && piece.steps.length === steps.length) {
    events = piece.sound.filter(n => n.step >= 0).map(n => ({ t: stepStart[n.step], step: n.step, pitch: n.pitch, vel: n.vel, dur: n.dur }));
  } else {
    events = [];
    steps.forEach((st2, i) => {
      for (const k of st2.keys) {
        if (k & HELD) continue;
        let dur = st2.ms;
        for (let j = i + 1; j < steps.length && steps[j].keys.some(x => (x & HELD) && (x & 127) === (k & 127)); j++) dur += steps[j].ms;
        events.push({ t: stepStart[i], step: i, pitch: k & 127, vel: k & LEFT ? 70 : 85, dur });
      }
    });
  }
  const beat = 60000 / s.bpm;                       // count-in clicks
  for (let b = 0; b < s.beats; b++) events.push({ t: -(s.beats - b) * beat, tick: true });
  events.sort((a, b) => a.t - b.t);
  songVer = s.ver;
}

function stopLive(onlyFuture) {
  const now = sampler.ctx ? sampler.ctx.currentTime : 0;
  live = live.filter(v => {
    if (onlyFuture && v.start <= now) return true;
    v.stop();
    return false;
  });
}

function hardSync(P, now, ts) {
  stopLive(true);
  sync = { P0: P, t0: now, ts };
  nextEv = events.findIndex(e => e.t >= P - 20);
  if (nextEv < 0) nextEv = events.length;
}

// Called with every status reply and how long it took (ms)
function onTiming(s, rtt) {
  if (!soundOn || !sampler.ctx || !s) return;
  if (s.mode === 'listen') {                                // the microphone would hear the phone, so stay quiet
    if (sync || live.length) stopLive();
    sync = null; lastStepPlayed = -1; return;
  }
  if (s.ver !== songVer) {
    if (!loadingSong) { loadingSong = true; loadSong(s).catch(() => {}).finally(() => { loadingSong = false; }); }
    stopLive(); sync = null; return;
  }
  // count-in and playing are one continuous timeline, so moving from one to the other isn't a jump
  const key = [s.state === 'countin' ? 'playing' : s.state, s.mode, s.tempo, s.ver].join('|');
  if (s.state === 'playing' && s.mode === 'step') {         // STEP: play each new step as soon as we hear of it
    if (s.index !== lastStepPlayed) { lastStepPlayed = s.index; stopLive(); playStep(s.index); }
    sync = null; syncKey = key; return;
  }
  lastStepPlayed = -1;
  if (s.state !== 'countin' && s.state !== 'playing') { if (sync || live.length) stopLive(); sync = null; syncKey = key; return; }
  minRtt = Math.min(minRtt, rtt);
  const now = sampler.ctx.currentTime, ts = s.tempo / 100;
  const P = posFromStatus(s) + (rtt / 2) * ts;              // the reply was made about half a round trip ago
  if (!sync || key !== syncKey) hardSync(P, now, ts);
  else {
    const err = P - songPosAt(now);
    if (Math.abs(err) > 120) hardSync(P, now, ts);           // big jump: someone skipped or the phone slept
    else if (rtt < minRtt * 2 + 25) {                        // trust only quick replies, and nudge gently
      sync.P0 = songPosAt(now) + err * 0.15; sync.t0 = now;
    }
  }
  syncKey = key;
}

function playStep(i) {
  const now = sampler.ctx.currentTime;
  for (const e of events) if (e.step === i) {
    const v = sampler.play(e.pitch, now, Math.min(e.dur, 1500) / 1000, e.vel);
    if (v) live.push(v);
  }
}

function tickAt(at) {
  const ctx = sampler.ctx, o = ctx.createOscillator(), g = ctx.createGain();
  o.frequency.value = 1500;
  g.gain.setValueAtTime(0.12, at); g.gain.exponentialRampToValueAtTime(0.0005, at + 0.05);
  o.connect(g).connect(sampler.out); o.start(at); o.stop(at + 0.06);
  return { start: at, end: at + 0.06, stop: () => { try { o.stop(); } catch (e) {} } };
}

// Every 25 ms: schedule the notes due in the next quarter second
setInterval(() => {
  if (!soundOn || !sync || !sampler.ctx) return;
  const ctx = sampler.ctx, now = ctx.currentTime;
  const lead = (ctx.outputLatency || 0) + (ctx.baseLatency || 0) - offsetMs / 1000;   // play early by the phone's audio delay
  const until = songPosAt(now + 0.25 + Math.max(0, lead));
  while (nextEv < events.length && events[nextEv].t <= until) {
    const e = events[nextEv++];
    const when = sync.t0 + (e.t - sync.P0) / (1000 * sync.ts) - lead;
    if (when < now - 0.08) continue;                         // already missed
    const at = Math.max(when, now);
    const v = e.tick ? tickAt(at) : sampler.play(e.pitch, at, e.dur / 1000 / sync.ts, e.vel);
    if (v) live.push(v);
  }
  live = live.filter(v => v.end > now);
}, 25);

$('soundBtn').onclick = async () => {
  const btn = $('soundBtn');
  if (soundOn) {
    soundOn = false; stopLive(); sync = null;
    btn.textContent = 'Sound: off'; btn.setAttribute('aria-pressed', 'false');
    $('offsetRow').hidden = true;
    return;
  }
  btn.textContent = 'Loading piano…';
  try { await sampler.start(); }
  catch (err) { btn.textContent = 'Sound: off'; $('soundHint').textContent = 'Could not load the piano sound from KeyGlow.'; return; }
  sampler.resume();
  soundOn = true; songVer = -1; sync = null;
  btn.textContent = 'Sound: on'; btn.setAttribute('aria-pressed', 'true');
  $('offsetRow').hidden = false;
};
const showOffset = () => { $('offsetOut').textContent = offsetMs === 0 ? '0 ms' : `${Math.abs(offsetMs)} ms ${offsetMs < 0 ? 'earlier' : 'later'}`; };
$('offset').value = offsetMs; showOffset();
$('offset').oninput = e => {
  offsetMs = +e.target.value; showOffset();
  try { localStorage.setItem('kgSoundOffset', offsetMs); } catch (err) {}
};

// ------------------------------------------------------------ Wi-Fi setup
let wifi = null, scanTimer = null, forgetArmed = null;
function wmsg(text, kind) { const m = $('wifiMsg'); m.textContent = text; m.className = 'msg ' + (kind || ''); }
const link = a => `<a href="${a}">${a.replace('http://', '')}</a>`;

async function loadWifi() {
  try { wifi = await api('/wifi'); } catch (e) { return; }
  const s = $('wifiStatus');
  if (!wifi.hotspot) {
    s.innerHTML = `KeyGlow is on your Wi-Fi <b></b>. Open it at ${link('http://keyglow.local')} or ${link('http://' + wifi.ip)}. Bookmark one of them.`;
    s.querySelector('b').textContent = '“' + wifi.saved + '”';
  } else if (wifi.connected) {
    s.innerHTML = `KeyGlow is on <b></b> at ${link('http://' + wifi.ip)}. Its own hotspot turns off once you leave it.`;
    s.querySelector('b').textContent = '“' + wifi.saved + '”';
  } else if (wifi.saved) {
    s.innerHTML = `KeyGlow couldn't find <b></b>, so it made its own hotspot.`;
    s.querySelector('b').textContent = '“' + wifi.saved + '”';
  } else {
    s.textContent = 'KeyGlow is using its own hotspot, so this phone has no internet while it\'s connected.';
  }
  $('wifiBanner').hidden = !(wifi.hotspot && !wifi.connected);
  $('wifiForget').hidden = !wifi.saved;
  $('wifiChange').textContent = wifi.saved ? 'Change Wi-Fi' : 'Set up Wi-Fi';
}

function openWifiForm() {
  $('wifiForm').hidden = false; $('wifiDone').hidden = true; wmsg('');
  $('wifiCard').scrollIntoView({ behavior: 'smooth', block: 'start' });
  scan();
}
async function scan() {
  clearTimeout(scanTimer);
  const sel = $('ssidSel');
  sel.innerHTML = '<option>Searching for networks…</option>'; sel.disabled = true;
  let r;
  try { r = await api('/scan'); } catch (e) { sel.innerHTML = '<option>Could not search</option>'; return; }
  if (r.scanning) { scanTimer = setTimeout(scan, 1000); return; }
  sel.innerHTML = ''; sel.disabled = false;
  r.networks.sort((a, b) => b.rssi - a.rssi).forEach(n => {
    const o = document.createElement('option');
    o.value = n.ssid;
    o.textContent = n.ssid + (n.rssi > -60 ? ' · strong' : n.rssi > -75 ? ' · good' : ' · weak') + (n.open ? ' · no password' : '');
    sel.appendChild(o);
  });
  const other = document.createElement('option'); other.value = '\u0000other'; other.textContent = 'Other network…';
  sel.appendChild(other);
  if (wifi && wifi.saved && r.networks.some(n => n.ssid === wifi.saved)) sel.value = wifi.saved;
  pickChanged();
}
function pickChanged() { $('ssidOther').hidden = $('ssidSel').value !== '\u0000other'; }

async function join() {
  const ssid = $('ssidSel').value === '\u0000other' ? $('ssidOther').value.trim() : $('ssidSel').value;
  if (!ssid || ssid === 'Searching for networks…') { wmsg('Pick your Wi-Fi network first.', 'warn'); return; }
  $('joinBtn').disabled = true;
  wmsg(`Connecting to “${ssid}”… this takes up to 20 seconds. If your phone drops off the KeyGlow Wi-Fi, rejoin it.`);
  try { await api('/wifi/join', { method: 'POST', headers: { 'Content-Type': 'text/plain' }, body: ssid + '\n' + $('wifiPass').value }); }
  catch (e) { wmsg('Could not send: ' + e.message, 'bad'); $('joinBtn').disabled = false; return; }
  const t0 = Date.now();
  while (Date.now() - t0 < 45000) {
    await new Promise(r => setTimeout(r, 1000));
    let w; try { w = await api('/wifi'); } catch (e) { continue; }   // the phone may drop off for a moment
    if (w.join === 'ok') {
      wifi = w; $('joinBtn').disabled = false; $('wifiForm').hidden = true; wmsg('');
      $('doneLinks').innerHTML = `${link('http://keyglow.local')} on iPhone, iPad, Mac and Windows<br>${link('http://' + w.ip)} on any device, including Android`;
      $('wifiDone').hidden = false;
      loadWifi();
      return;
    }
    if (w.join === 'failed') break;
  }
  $('joinBtn').disabled = false;
  wmsg(`Couldn't join “${ssid}”. Check the password. KeyGlow needs a 2.4 GHz network: if your router has separate 2.4 and 5 GHz names, pick the 2.4 GHz one. School and work networks that ask for a username won't work.`, 'bad');
}

$('wifiChange').onclick = openWifiForm;
$('bannerSetup').onclick = openWifiForm;
$('scanBtn').onclick = scan;
$('ssidSel').onchange = pickChanged;
$('showPass').onchange = e => { $('wifiPass').type = e.target.checked ? 'text' : 'password'; };
$('joinBtn').onclick = join;
$('finishBtn').onclick = async () => {
  try { await api('/wifi/finish', { method: 'POST' }); } catch (e) {}
  $('finishBtn').disabled = true;
  wmsg('KeyGlow\'s hotspot is turning off. Your phone will go back to your normal Wi-Fi; then open one of the addresses above.', 'ok');
};
$('wifiForget').onclick = async () => {
  const b = $('wifiForget');
  if (!forgetArmed) {                                   // ask once more before forgetting
    b.textContent = 'Tap again to forget';
    forgetArmed = setTimeout(() => { forgetArmed = null; b.textContent = 'Forget Wi-Fi'; }, 4000);
    return;
  }
  clearTimeout(forgetArmed); forgetArmed = null;
  try { await api('/wifi/forget', { method: 'POST' }); } catch (e) {}
  wmsg('KeyGlow forgot the Wi-Fi and is restarting with its own hotspot. Join "KeyGlow" to set it up again.', 'ok');
};

// ------------------------------------------------------------ start
(async function init() {
  drawKeyboard(60, 72);
  for (;;) {
    try { info = await api('/info'); break; } catch (e) { await new Promise(r => setTimeout(r, 2000)); }
  }
  renderSongs();
  poll();
  loadWifi();
})();
</script>
</body>
</html>
)KG";
