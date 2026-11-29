#pragma once

#include <cstdint>
#include <string>

namespace ps5buddy {
namespace web_ui {

// Split into <= 8 KB chunks to stay safely below MSVC's 16,380-byte string literal limit (C2026).

inline const char* kHtmlPart1 = R"PS5HTML(<!DOCTYPE html>
<html lang="__PS5BUDDY_UI_LANG_ATTR__">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no,viewport-fit=cover">
<meta name="apple-mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-status-bar-style" content="black-translucent">
<meta name="theme-color" content="#070b14">
<title>PS5Buddy — Voice Call</title>
<style>
:root{
  --bg:#070b14;--panel:rgba(20,28,46,.76);--border:rgba(148,163,184,.16);
  --text:#f1f5f9;--muted:#94a3b8;--green:#22c55e;--green-glow:rgba(34,197,94,.38);
  --red:#ef4444;--red-glow:rgba(239,68,68,.42);--violet:#818cf8;--violet-glow:rgba(129,140,248,.4);
  --amber:#f59e0b;
}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent;user-select:none}
html,body{margin:0;padding:0;height:100%;background:radial-gradient(circle at 50% 18%,#16213e 0%,#0b1120 48%,#050811 100%);color:var(--text);font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,Helvetica,Arial,sans-serif;overflow:hidden}
.app{
  height:100dvh;max-width:480px;margin:0 auto;display:flex;flex-direction:column;justify-content:space-between;
  padding:calc(16px + env(safe-area-inset-top)) 18px calc(22px + env(safe-area-inset-bottom));
  gap:12px;position:relative;
}
.topbar{display:flex;align-items:center;justify-content:space-between;gap:6px;min-height:32px;flex-wrap:wrap}
.pill{
  display:inline-flex;align-items:center;gap:6px;padding:5px 10px;border-radius:999px;
  background:rgba(15,23,42,.72);border:1px solid var(--border);font-size:11.5px;color:#cbd5e1;
  backdrop-filter:blur(12px);-webkit-backdrop-filter:blur(12px);
}
.dot{width:8px;height:8px;border-radius:50%;background:#64748b;box-shadow:0 0 8px rgba(100,116,139,.6);transition:.25s}
.dot.ok{background:var(--green);box-shadow:0 0 10px var(--green-glow)}
.dot.warn{background:var(--amber);box-shadow:0 0 10px rgba(245,158,11,.5)}
.dot.err{background:var(--red);box-shadow:0 0 10px var(--red-glow)}
.banner{
  display:none;padding:12px 14px;border-radius:16px;background:rgba(245,158,11,.13);
  border:1px solid rgba(245,158,11,.42);font-size:13px;line-height:1.42;color:#fde68a;
}
.banner.show{display:block}
.banner a{
  display:inline-block;margin-top:8px;padding:8px 14px;border-radius:10px;background:#f59e0b;
  color:#0b1120;font-weight:700;text-decoration:none;font-size:13px;
}
.hero{
  display:flex;flex-direction:column;align-items:center;text-align:center;
  padding:6px 0 2px;flex-shrink:0;transition:all .25s ease;
}
.avatar-wrap{
  position:relative;width:128px;height:128px;display:flex;align-items:center;justify-content:center;
  margin-bottom:12px;transition:width .25s,height .25s;
}
.app.transcript-expanded .avatar-wrap{width:82px;height:82px;margin-bottom:6px}
.ring{
  position:absolute;inset:0;border-radius:50%;border:2px solid rgba(129,140,248,.35);
  transform:scale(1);opacity:.35;transition:transform .1s linear,border-color .2s,opacity .2s;
  pointer-events:none;
}
.ring.r2{inset:-12px;border-width:1.5px;opacity:.16}
.ring.dialing{animation:radar 1.5s infinite ease-out}
.ring.r2.dialing{animation:radar 1.5s .45s infinite ease-out}
@keyframes radar{0%{transform:scale(.92);opacity:.72}100%{transform:scale(1.48);opacity:0}}
.avatar{
  width:100%;height:100%;border-radius:50%;position:relative;z-index:2;
  background:radial-gradient(circle at 32% 28%,#4f46e5 0%,#1e1b4b 64%,#0f172a 100%);
  border:2px solid rgba(165,180,252,.45);display:flex;align-items:center;justify-content:center;
  box-shadow:0 16px 40px rgba(30,27,75,.65),inset 0 2px 14px rgba(255,255,255,.18);
  transition:box-shadow .2s,border-color .2s;
}
.avatar.ai-talk{border-color:#a5b4fc;box-shadow:0 0 38px var(--violet-glow),inset 0 2px 16px rgba(255,255,255,.25)}
.avatar.you-talk{border-color:#4ade80;box-shadow:0 0 38px var(--green-glow),inset 0 2px 16px rgba(255,255,255,.25)}
.avatar.muted{border-color:#f87171;box-shadow:0 0 24px rgba(239,68,68,.28)}
.avatar svg{width:52%;height:52%;fill:none;stroke:#e0e7ff;stroke-width:1.7}
.contact{font-size:26px;font-weight:700;letter-spacing:-.02em;margin:0}
.app.transcript-expanded .contact{font-size:20px}
.call-sub{font-size:14px;color:var(--muted);margin-top:4px;min-height:20px;font-variant-numeric:tabular-nums}
.call-sub.live{color:#86efac;font-weight:600}
.call-sub.dial{color:#fcd34d}
.bars{display:flex;align-items:center;justify-content:center;gap:4px;height:26px;margin-top:8px}
.bar{width:4px;height:6px;border-radius:4px;background:#475569;transition:height .08s linear,background .18s}
.transcript-card{
  flex:1;min-height:92px;display:flex;flex-direction:column;overflow:hidden;
  background:var(--panel);border:1px solid var(--border);border-radius:20px;
  backdrop-filter:blur(16px);-webkit-backdrop-filter:blur(16px);
}
.transcript-card.hidden{display:none}
.t-head{
  display:flex;align-items:center;justify-content:space-between;padding:10px 14px 8px;
  border-bottom:1px solid rgba(148,163,184,.12);font-size:11px;font-weight:700;
  letter-spacing:.08em;text-transform:uppercase;color:#93c5fd;
}
.t-log{
  flex:1;overflow-y:auto;padding:12px 14px;display:flex;flex-direction:column;gap:9px;
  -webkit-overflow-scrolling:touch;user-select:text;
}
.t-empty{margin:auto;text-align:center;color:var(--muted);font-size:13px;line-height:1.5;max-width:290px}
.msg{max-width:88%;padding:9px 12px;border-radius:15px;font-size:14px;line-height:1.4;word-wrap:break-word}
.msg.ai{align-self:flex-start;background:rgba(51,65,85,.72);border:1px solid rgba(148,163,184,.18);color:#f8fafc;border-bottom-left-radius:5px}
.msg.you{align-self:flex-end;background:rgba(16,185,129,.22);border:1px solid rgba(52,211,153,.38);color:#d1fae5;border-bottom-right-radius:5px}
.msg .who{display:block;font-size:10px;font-weight:700;letter-spacing:.05em;text-transform:uppercase;opacity:.75;margin-bottom:2px}
.controls{flex-shrink:0;display:flex;flex-direction:column;align-items:center;gap:14px;padding-top:4px}
.row-btns{display:flex;align-items:center;justify-content:center;gap:16px;width:100%}
.ctrl-wrap{display:flex;flex-direction:column;align-items:center;gap:6px}
.ctrl-lbl{font-size:11px;color:var(--muted);font-weight:500}
.circle-btn{
  width:58px;height:58px;border-radius:50%;border:1px solid var(--border);
  background:rgba(30,41,59,.78);color:var(--text);display:flex;align-items:center;justify-content:center;
  cursor:pointer;transition:transform .12s,background .2s,border-color .2s,color .2s;
  backdrop-filter:blur(12px);-webkit-backdrop-filter:blur(12px);
}
.circle-btn:active{transform:scale(.92)}
.circle-btn svg{width:24px;height:24px;fill:none;stroke:currentColor;stroke-width:2;stroke-linecap:round;stroke-linejoin:round}
.circle-btn.active{background:#f8fafc;color:#0f172a;border-color:#f8fafc}
.circle-btn.danger-on{background:rgba(239,68,68,.92);color:#fff;border-color:#fca5a5}
.call-btn{
  width:76px;height:76px;border-radius:50%;border:none;cursor:pointer;color:#fff;
  display:flex;align-items:center;justify-content:center;transition:transform .14s,box-shadow .2s,background .2s;
}
.call-btn:active{transform:scale(.92)}
.call-btn.green{background:linear-gradient(145deg,#22c55e,#16a34a);box-shadow:0 12px 32px var(--green-glow)}
.call-btn.red{background:linear-gradient(145deg,#ef4444,#dc2626);box-shadow:0 12px 32px var(--red-glow)}
.call-btn svg{width:34px;height:34px;fill:currentColor}
.hidden{display:none!important}
.err-toast{
  font-size:12px;color:#fca5a5;text-align:center;min-height:16px;padding:0 8px;
}
</style>
</head>
)PS5HTML";

inline const char* kHtmlPart2 = R"PS5HTML(<body>
<div class="app" id="app">
  <div class="topbar">
    <div class="pill"><span class="dot" id="srvDot"></span><span id="srvLabel">PS5Buddy</span></div>
    <div style="display:flex;gap:5px;align-items:center;flex-wrap:wrap">
      <div class="pill" id="perfPill">-- ms</div>
      <a class="pill" href="/setup#tuning" style="text-decoration:none;color:#86efac" data-i18n="pill_tuning">🎛️ Tuning</a>
      <a class="pill" href="/setup#models" style="text-decoration:none;color:#c7d2fe" data-i18n="pill_models">Models</a>
      <a class="pill" href="/setup" style="text-decoration:none;color:#93c5fd" data-i18n="pill_qr">QR</a>
    </div>
  </div>

  <div class="banner" id="httpsBanner">
    <div><strong data-i18n="https_req">HTTPS is required for smartphone microphone.</strong><br>
    <span data-i18n="https_ios_hint">On iPhone download the PS5 cert once (Safari → Settings → Trust), then open HTTPS:</span></div>
    <a href="/ca.cer" style="background:#38bdf8;margin-right:8px" data-i18n="https_btn_cert">1. Download cert (iPhone)</a>
    <a id="httpsLink" href="#" data-i18n="https_btn_open">2. Open HTTPS</a>
  </div>

  <div class="hero">
    <div class="avatar-wrap">
      <div class="ring" id="ring1"></div>
      <div class="ring r2" id="ring2"></div>
      <div class="avatar" id="avatar">
        <svg viewBox="0 0 24 24"><path d="M12 2a4 4 0 0 1 4 4v5a4 4 0 0 1-8 0V6a4 4 0 0 1 4-4Z"/><path d="M19 10v1a7 7 0 0 1-14 0v-1"/><path d="M12 18v4"/><path d="M8 22h8"/></svg>
      </div>
    </div>
    <h1 class="contact" id="botName">Haru-4B</h1>
    <div class="call-sub" id="callSub" data-i18n="ready_to_call">PS5Buddy · Ready to call</div>
    <div class="bars" id="bars">
      <div class="bar"></div><div class="bar"></div><div class="bar"></div><div class="bar"></div>
      <div class="bar"></div><div class="bar"></div><div class="bar"></div><div class="bar"></div><div class="bar"></div>
    </div>
  </div>

  <div class="transcript-card" id="transcriptCard">
    <div class="t-head">
      <span data-i18n="live_transcript">Live Transcript</span>
      <span id="audioHint" data-i18n="audio_hint">Phone · 24 kHz Full-Duplex</span>
    </div>
    <div class="t-log" id="tLog">
      <div class="t-empty" id="tEmpty" data-i18n="t_empty">Tap the green call button below to call Haru-4B on your PS5.</div>
    </div>
  </div>

  <div class="controls">
    <div class="err-toast" id="errToast"></div>

    <div class="row-btns" id="inCallActions">
      <div class="ctrl-wrap">
        <button class="circle-btn" id="btnMute" aria-label="Mute">
          <svg id="icoMic" viewBox="0 0 24 24"><path d="M12 2a3 3 0 0 0-3 3v7a3 3 0 0 0 6 0V5a3 3 0 0 0-3-3Z"/><path d="M19 10v2a7 7 0 0 1-14 0v-2"/><line x1="12" y1="19" x2="12" y2="22"/></svg>
        </button>
        <span class="ctrl-lbl" id="lblMute" data-i18n="btn_mute">Mute</span>
      </div>
      <div class="ctrl-wrap">
        <button class="circle-btn" id="btnTv" aria-label="TV Audio">
          <svg viewBox="0 0 24 24"><rect x="2" y="4" width="20" height="14" rx="2"/><line x1="8" y1="21" x2="16" y2="21"/><line x1="12" y1="18" x2="12" y2="21"/></svg>
        </button>
        <span class="ctrl-lbl" id="lblTv" data-i18n="tv_off">TV: OFF</span>
      </div>
      <div class="ctrl-wrap">
        <button class="circle-btn active" id="btnSubs" aria-label="Subtitles">
          <svg viewBox="0 0 24 24"><path d="M21 15a2 2 0 0 1-2 2H7l-4 4V5a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2z"/></svg>
        </button>
        <span class="ctrl-lbl" id="lblSubs" data-i18n="subs_on">Subtitles</span>
      </div>
      <div class="ctrl-wrap">
        <button class="circle-btn" id="btnReset" aria-label="Reset">
          <svg viewBox="0 0 24 24"><path d="M3 12a9 9 0 1 0 3-6.7L3 8"/><path d="M3 3v5h5"/></svg>
        </button>
        <span class="ctrl-lbl" id="lblReset" data-i18n="btn_reset">Reset</span>
      </div>
    </div>

    <div class="ctrl-wrap">
      <button class="call-btn green" id="btnCall" aria-label="Call">
        <svg id="icoCall" viewBox="0 0 24 24"><path d="M6.62 10.79a15.05 15.05 0 0 0 6.59 6.59l2.2-2.2a1 1 0 0 1 1.02-.24c1.12.37 2.33.57 3.57.57a1 1 0 0 1 1 1V20a1 1 0 0 1-1 1C10.61 21 3 13.39 3 4a1 1 0 0 1 1-1h3.5a1 1 0 0 1 1 1c0 1.24.2 2.45.57 3.57a1 1 0 0 1-.25 1.02l-2.2 2.2Z"/></svg>
      </button>
      <span class="ctrl-lbl" id="lblCall" data-i18n="btn_call">Call</span>
    </div>
  </div>
</div>
<script>window.__PS5_CONSOLE_LANG__="__PS5BUDDY_UI_LANG__";</script>
<script src="/i18n.js"></script>
)PS5HTML";

inline const char* kHtmlPart3 = R"PS5HTML(<script>
(() => {
  const CFG = { tlsPort: __PS5BUDDY_TLS_PORT__, botName: "__PS5BUDDY_BOT_NAME__" };
  const I18N = window.PS5_I18N || { t: k => k, applyDom: () => {} };
  const T = (k, v) => I18N.t(k, v);
  I18N.applyDom();
  document.title = T('call_title');
  const $ = id => document.getElementById(id);
  const appEl = $('app'), srvDot = $('srvDot'), srvLabel = $('srvLabel'), perfPill = $('perfPill');
  const httpsBanner = $('httpsBanner'), httpsLink = $('httpsLink');
  const ring1 = $('ring1'), ring2 = $('ring2'), avatar = $('avatar');
  const botNameEl = $('botName'), callSub = $('callSub'), bars = [...$('bars').children];
  const tCard = $('transcriptCard'), tLog = $('tLog'), tEmpty = $('tEmpty');
  const btnMute = $('btnMute'), lblMute = $('lblMute'), btnTv = $('btnTv'), lblTv = $('lblTv');
  const btnSubs = $('btnSubs'), lblSubs = $('lblSubs'), btnReset = $('btnReset'), btnCall = $('btnCall'), lblCall = $('lblCall');
  const icoCall = $('icoCall'), errToast = $('errToast');

  botNameEl.textContent = CFG.botName || 'Haru-4B';
  fetch('/api/tuning', { cache: 'no-store' }).then(r => r.ok ? r.json() : null).then(t => {
    if (t && t.bot_name) {
      CFG.botName = t.bot_name;
      botNameEl.textContent = t.bot_name;
    }
  }).catch(() => {});

  if (!window.isSecureContext && CFG.tlsPort > 0) {
    httpsLink.href = 'https://' + location.hostname + ':' + CFG.tlsPort + '/';
    httpsLink.textContent = T('https_go', { port: CFG.tlsPort });
    httpsBanner.classList.add('show');
  }

  let state = 'idle'; // idle | dialing | active
  let ws = null, audioCtx = null, mediaStream = null, micNode = null, workletUrl = null;
  let wakeLock = null, timerId = null, ringOsc = null, ringGain = null;
  let callStartMs = 0, muted = false, tvAudio = false, subsMode = 1; // 1=normal, 2=expanded, 0=hidden
  let nextPlayTime = 0, localMicRms = 0, remoteAiRms = 0, aiDecayTimer = 0;
  let activeAiEl = null, activeAiText = '', lastAiTokenMs = 0;

  const setErr = msg => { errToast.textContent = msg || ''; };
  const fmtTime = sec => String(Math.floor(sec/60)).padStart(2,'0') + ':' + String(sec%60).padStart(2,'0');

  function updateCallButton() {
    if (state === 'idle') {
      btnCall.className = 'call-btn green';
      icoCall.style.transform = 'rotate(0deg)';
      lblCall.textContent = T('btn_call');
      ring1.classList.remove('dialing'); ring2.classList.remove('dialing');
    } else if (state === 'dialing') {
      btnCall.className = 'call-btn red';
      icoCall.style.transform = 'rotate(135deg)';
      lblCall.textContent = T('btn_cancel');
      ring1.classList.add('dialing'); ring2.classList.add('dialing');
    } else {
      btnCall.className = 'call-btn red';
      icoCall.style.transform = 'rotate(135deg)';
      lblCall.textContent = T('btn_hangup');
      ring1.classList.remove('dialing'); ring2.classList.remove('dialing');
    }
  }

  function playTone(freqs, durSec, vol) {
    if (!audioCtx) return;
    try {
      const now = audioCtx.currentTime;
      freqs.forEach((f, idx) => {
        const o = audioCtx.createOscillator();
        const g = audioCtx.createGain();
        o.type = 'sine';
        o.frequency.setValueAtTime(f, now + idx * (durSec * 0.55));
        g.gain.setValueAtTime(0.0001, now + idx * (durSec * 0.55));
        g.gain.exponentialRampToValueAtTime(vol, now + idx * (durSec * 0.55) + 0.015);
        g.gain.exponentialRampToValueAtTime(0.0001, now + idx * (durSec * 0.55) + durSec);
        o.connect(g); g.connect(audioCtx.destination);
        o.start(now + idx * (durSec * 0.55));
        o.stop(now + idx * (durSec * 0.55) + durSec + 0.02);
      });
    } catch (_) {}
  }

  function startRingTone() {
    stopRingTone();
    if (!audioCtx) return;
    try {
      ringOsc = audioCtx.createOscillator();
      ringGain = audioCtx.createGain();
      ringOsc.type = 'sine';
      ringOsc.frequency.value = 425;
      ringGain.gain.value = 0.045;
      ringOsc.connect(ringGain);
      ringGain.connect(audioCtx.destination);
      ringOsc.start();
    } catch (_) {}
  }

  function stopRingTone() {
    try { if (ringOsc) { ringOsc.stop(); ringOsc.disconnect(); } } catch (_) {}
    try { if (ringGain) ringGain.disconnect(); } catch (_) {}
    ringOsc = null; ringGain = null;
  }

  function appendTranscript(speaker, text) {
    if (!text || text === ' ' || text === '.') return;
    if (tEmpty) tEmpty.style.display = 'none';
    const isYou = speaker === 'You';
    const now = Date.now();
    if (isYou) {
      activeAiEl = null; activeAiText = '';
      const d = document.createElement('div');
      d.className = 'msg you';
      d.innerHTML = '<span class="who"></span>';
      d.firstChild.textContent = T('you');
      d.appendChild(document.createTextNode(text.trim()));
      tLog.appendChild(d);
    } else {
      if (!activeAiEl || (now - lastAiTokenMs) > 2200 || activeAiText.length > 260) {
        activeAiEl = document.createElement('div');
        activeAiEl.className = 'msg ai';
        activeAiEl.innerHTML = '<span class="who">' + (CFG.botName || 'Haru-4B') + '</span><span class="body"></span>';
        tLog.appendChild(activeAiEl);
        activeAiText = text.replace(/^\s+/, '');
      } else {
        activeAiText += text;
      }
      activeAiEl.querySelector('.body').textContent = activeAiText;
      lastAiTokenMs = now;
    }
    while (tLog.children.length > 50) tLog.removeChild(tLog.firstChild);
    tLog.scrollTop = tLog.scrollHeight;
  }

  function scheduleAiPcm(arrayBuf) {
    if (!audioCtx || state !== 'active') return;
    if (audioCtx.state === 'suspended') {
      audioCtx.resume().catch(() => {});
    }
    const i16 = new Int16Array(arrayBuf);
    if (i16.length === 0) return;
    const f32 = new Float32Array(i16.length);
    let sumSq = 0;
    for (let i = 0; i < i16.length; i++) {
      const s = i16[i] / 32768.0;
      f32[i] = s;
      sumSq += s * s;
    }
    remoteAiRms = Math.sqrt(sumSq / i16.length);
    aiDecayTimer = Date.now();

    const buf = audioCtx.createBuffer(1, f32.length, 24000);
    buf.getChannelData(0).set(f32);
    const src = audioCtx.createBufferSource();
    src.buffer = buf;

    const now = audioCtx.currentTime;
    let resynced = false;
    if (nextPlayTime < now + 0.015) {
      nextPlayTime = now + 0.085;
      resynced = true;
    } else if (nextPlayTime > now + 0.60) {
      nextPlayTime = now + 0.12;
      resynced = true;
    }
    if (resynced) {
      const g = audioCtx.createGain();
      g.gain.setValueAtTime(0.001, nextPlayTime);
      g.gain.linearRampToValueAtTime(1.0, nextPlayTime + 0.008);
      src.connect(g); g.connect(audioCtx.destination);
    } else {
      src.connect(audioCtx.destination);
    }
    src.start(nextPlayTime);
    nextPlayTime += buf.duration;
  }
)PS5HTML";

inline const char* kHtmlPart4 = R"PS5HTML(
  const WORKLET_SRC = `
class Ps5MicProc extends AudioWorkletProcessor {
  constructor() {
    super();
    this.ratio = sampleRate / 24000;
    this.phase = 0;
    this.prev = 0;
    this.out = new Int16Array(960);
    this.pos = 0;
  }
  process(inputs) {
    const ch = inputs[0] && inputs[0][0];
    if (!ch || ch.length === 0) return true;
    let rmsSum = 0;
    for (let i = 0; i < ch.length; i++) rmsSum += ch[i] * ch[i];
    const rms = Math.sqrt(rmsSum / ch.length);
    if (Math.abs(this.ratio - 1.0) < 0.001) {
      for (let i = 0; i < ch.length; i++) {
        const c = Math.max(-1, Math.min(1, ch[i]));
        this.out[this.pos++] = c < 0 ? c * 32768 : c * 32767;
        if (this.pos >= 960) {
          const copy = this.out.slice(0);
          this.port.postMessage({ pcm: copy.buffer, rms }, [copy.buffer]);
          this.pos = 0;
        }
      }
    } else {
      let idx = this.phase;
      while (idx < ch.length) {
        const i0 = Math.floor(idx);
        const frac = idx - i0;
        const s0 = i0 === 0 ? this.prev : ch[i0 - 1];
        const s1 = ch[i0];
        const s = Math.max(-1, Math.min(1, s0 + (s1 - s0) * frac));
        this.out[this.pos++] = s < 0 ? s * 32768 : s * 32767;
        if (this.pos >= 960) {
          const copy = this.out.slice(0);
          this.port.postMessage({ pcm: copy.buffer, rms }, [copy.buffer]);
          this.pos = 0;
        }
        idx += this.ratio;
      }
      this.phase = idx - ch.length;
      this.prev = ch[ch.length - 1];
    }
    return true;
  }
}
registerProcessor('ps5-mic-proc', Ps5MicProc);
`;

  function sendJson(obj) {
    if (ws && ws.readyState === WebSocket.OPEN) {
      ws.send(JSON.stringify(obj));
    }
  }

  async function setupMicPipeline(stream) {
    const src = audioCtx.createMediaStreamSource(stream);
    const silentGain = audioCtx.createGain();
    silentGain.gain.value = 0;
    silentGain.connect(audioCtx.destination);

    const onChunk = (buf, rms) => {
      localMicRms = muted ? 0 : rms;
      if (state !== 'active' || !ws || ws.readyState !== WebSocket.OPEN) return;
      if (muted) {
        ws.send(new Int16Array(960).buffer);
      } else {
        ws.send(buf);
      }
    };

    if (audioCtx.audioWorklet && typeof AudioWorkletNode !== 'undefined') {
      workletUrl = URL.createObjectURL(new Blob([WORKLET_SRC], { type: 'application/javascript' }));
      await audioCtx.audioWorklet.addModule(workletUrl);
      const node = new AudioWorkletNode(audioCtx, 'ps5-mic-proc');
      node.port.onmessage = e => onChunk(e.data.pcm, e.data.rms);
      src.connect(node);
      node.connect(silentGain);
      micNode = { src, node, silentGain };
    } else {
      const ratio = audioCtx.sampleRate / 24000;
      let phase = 0, acc = [];
      const proc = audioCtx.createScriptProcessor(2048, 1, 1);
      proc.onaudioprocess = ev => {
        const ch = ev.inputBuffer.getChannelData(0);
        let sum = 0;
        for (let i = 0; i < ch.length; i++) sum += ch[i] * ch[i];
        const rms = Math.sqrt(sum / ch.length);
        let idx = phase;
        while (idx < ch.length) {
          const i0 = Math.floor(idx);
          const s = Math.max(-1, Math.min(1, ch[i0]));
          acc.push(s < 0 ? s * 32768 : s * 32767);
          idx += ratio;
        }
        phase = idx - ch.length;
        while (acc.length >= 960) {
          const chunk = new Int16Array(acc.splice(0, 960));
          onChunk(chunk.buffer, rms);
        }
      };
      src.connect(proc);
      proc.connect(silentGain);
      micNode = { src, node: proc, silentGain };
    }
  }

  async function startCall() {
    if (state !== 'idle') return;
    setErr('');
    if (!navigator.mediaDevices || !navigator.mediaDevices.getUserMedia) {
      setErr(window.isSecureContext ? T('err_no_mic') : T('err_https_mic'));
      return;
    }

    if (navigator.vibrate) navigator.vibrate(30);
    state = 'dialing';
    updateCallButton();
    callSub.className = 'call-sub dial';
    callSub.textContent = T('dialing');

    try {
      const AC = window.AudioContext || window.webkitAudioContext;
      audioCtx = new AC({ latencyHint: 'interactive' });
      if (audioCtx.state === 'suspended') await audioCtx.resume();
      startRingTone();

      mediaStream = await navigator.mediaDevices.getUserMedia({
        audio: { echoCancellation: true, noiseSuppression: true, autoGainControl: true, channelCount: 1 },
        video: false
      });
      if (state !== 'dialing') { endCall(false); return; }

      const wsProto = location.protocol === 'https:' ? 'wss:' : 'ws:';
      ws = new WebSocket(wsProto + '//' + location.host + '/ws/call');
      ws.binaryType = 'arraybuffer';

      ws.onopen = async () => {
        try {
          if (audioCtx && audioCtx.state === 'suspended') {
            await audioCtx.resume();
          }
          await setupMicPipeline(mediaStream);
          if (state !== 'dialing') { endCall(false); return; }
          await new Promise(r => setTimeout(r, 420));
          if (state !== 'dialing') { endCall(false); return; }
          stopRingTone();
          playTone([523, 659], 0.11, 0.08);
          if (navigator.vibrate) navigator.vibrate([18, 35, 18]);

          state = 'active';
          callStartMs = Date.now();
          nextPlayTime = audioCtx.currentTime + 0.09;
          updateCallButton();
          sendJson({ type: 'tv_audio', enabled: tvAudio });
          sendJson({ type: 'mute', muted });
          if (navigator.wakeLock) {
            try { wakeLock = await navigator.wakeLock.request('screen'); } catch (_) {}
          }
          callSub.className = 'call-sub live';
          callSub.textContent = '00:00 · ' + T('connected');
          timerId = setInterval(() => {
            if (state === 'active') {
              const sec = Math.floor((Date.now() - callStartMs) / 1000);
              const tag = muted ? T('btn_muted') : (remoteAiRms > 0.008 ? T('speaking', { name: CFG.botName }) : (localMicRms > 0.015 ? T('hearing') : T('connected')));
              callSub.textContent = fmtTime(sec) + ' · ' + tag;
            }
          }, 500);
        } catch (err) {
          setErr(T('err_audio') + err.message);
          endCall(false);
        }
      };

      ws.onmessage = ev => {
        if (ev.data instanceof ArrayBuffer) {
          scheduleAiPcm(ev.data);
        } else if (typeof ev.data === 'string') {
          try {
            const m = JSON.parse(ev.data);
            if (m.type === 'transcript') {
              appendTranscript(m.speaker, m.text);
            } else if (m.type === 'metrics') {
              if (typeof m.avg_ms === 'number' && m.avg_ms > 0) {
                perfPill.textContent = 'PS5 GPU · ' + m.avg_ms.toFixed(1) + ' ms';
              }
              applySrvState(m.state);
            }
          } catch (_) {}
        }
      };

      ws.onerror = () => { setErr(T('err_ws')); };
      ws.onclose = () => { if (state !== 'idle') endCall(false); };
    } catch (err) {
      stopRingTone();
      setErr(err.name === 'NotAllowedError' ? T('err_denied') : (T('err_conn') + err.message));
      endCall(false);
    }
  }

  function endCall(playBeep) {
    const wasActive = state === 'active';
    const dur = wasActive ? fmtTime(Math.floor((Date.now() - callStartMs) / 1000)) : null;
    state = 'idle';
    stopRingTone();
    if (playBeep && audioCtx) playTone([480, 350], 0.12, 0.07);
    if (timerId) { clearInterval(timerId); timerId = null; }
    if (ws) { try { ws.onclose = null; ws.close(); } catch (_) {} ws = null; }
    if (micNode) {
      try { micNode.src.disconnect(); micNode.node.disconnect(); micNode.silentGain.disconnect(); } catch (_) {}
      micNode = null;
    }
    if (mediaStream) { mediaStream.getTracks().forEach(t => t.stop()); mediaStream = null; }
    if (workletUrl) { URL.revokeObjectURL(workletUrl); workletUrl = null; }
    if (wakeLock) { try { wakeLock.release(); } catch (_) {} wakeLock = null; }
    const ctxToClose = audioCtx;
    audioCtx = null;
    if (ctxToClose) setTimeout(() => { try { ctxToClose.close(); } catch (_) {} }, 320);

    localMicRms = 0; remoteAiRms = 0;
    avatar.className = 'avatar';
    updateCallButton();
    callSub.className = 'call-sub';
    callSub.textContent = dur ? T('call_ended', { dur }) : T('ready_to_call');
  }

  function applySrvState(st) {
    if (st === 'READY') {
      srvDot.className = 'dot ok'; srvLabel.textContent = T('srv_ready');
    } else if (st === 'CONNECTING') {
      srvDot.className = 'dot warn'; srvLabel.textContent = T('srv_loading');
    } else {
      srvDot.className = 'dot err'; srvLabel.textContent = T('srv_off');
    }
  }

  async function pollStatus() {
    if (state === 'active') return;
    try {
      const r = await fetch('/api/status', { cache: 'no-store' });
      if (!r.ok) return;
      const d = await r.json();
      applySrvState(d.state);
      if (d.avg_ms > 0) perfPill.textContent = 'PS5 GPU · ' + d.avg_ms.toFixed(1) + ' ms';
    } catch (_) {
      srvDot.className = 'dot err'; srvLabel.textContent = T('srv_noconn');
    }
  }
  pollStatus();
  setInterval(pollStatus, 3000);

  function animateViz() {
    if (Date.now() - aiDecayTimer > 280) remoteAiRms *= 0.82;
    const aiTalk = state === 'active' && remoteAiRms > 0.007;
    const youTalk = state === 'active' && !muted && localMicRms > 0.014;
    if (state === 'active') {
      avatar.className = 'avatar' + (muted ? ' muted' : (aiTalk ? ' ai-talk' : (youTalk ? ' you-talk' : '')));
      const lvl = Math.min(1, Math.max(remoteAiRms * 7.5, localMicRms * 6.5));
      ring1.style.transform = 'scale(' + (1 + lvl * 0.28).toFixed(3) + ')';
      ring1.style.opacity = (0.25 + lvl * 0.65).toFixed(2);
      ring1.style.borderColor = aiTalk ? 'rgba(165,180,252,.85)' : (youTalk ? 'rgba(74,222,128,.85)' : 'rgba(148,163,184,.3)');
      const col = aiTalk ? '#818cf8' : (youTalk ? '#4ade80' : '#475569');
      const t = performance.now() * 0.012;
      bars.forEach((b, i) => {
        const wave = 0.45 + 0.55 * Math.abs(Math.sin(t + i * 0.72));
        b.style.height = Math.round(5 + lvl * wave * 20) + 'px';
        b.style.background = col;
      });
    } else {
      bars.forEach(b => { b.style.height = '5px'; b.style.background = '#334155'; });
    }
    requestAnimationFrame(animateViz);
  }
  requestAnimationFrame(animateViz);

  btnCall.addEventListener('click', () => {
    if (state === 'idle') startCall(); else endCall(true);
  });
  btnMute.addEventListener('click', () => {
    muted = !muted;
    btnMute.classList.toggle('danger-on', muted);
    lblMute.textContent = muted ? T('btn_muted') : T('btn_mute');
    sendJson({ type: 'mute', muted });
  });
  btnTv.addEventListener('click', () => {
    tvAudio = !tvAudio;
    btnTv.classList.toggle('active', tvAudio);
    lblTv.textContent = tvAudio ? T('tv_on') : T('tv_off');
    sendJson({ type: 'tv_audio', enabled: tvAudio });
  });
  btnSubs.addEventListener('click', () => {
    subsMode = (subsMode + 1) % 3;
    tCard.classList.toggle('hidden', subsMode === 0);
    appEl.classList.toggle('transcript-expanded', subsMode === 2);
    btnSubs.classList.toggle('active', subsMode !== 0);
    lblSubs.textContent = subsMode === 2 ? T('subs_big') : (subsMode === 1 ? T('subs_on') : T('subs_off'));
  });
  btnReset.addEventListener('click', async () => {
    if (ws && ws.readyState === WebSocket.OPEN) {
      sendJson({ type: 'reset_session' });
    } else {
      try { await fetch('/api/tuning/reset', { method: 'POST' }); } catch (_) {}
    }
    activeAiEl = null; activeAiText = '';
    tLog.innerHTML = '<div class="t-empty"></div>';
    tLog.firstChild.textContent = T('t_reset');
    setErr('');
  });
})();
</script>
</body>
</html>
)PS5HTML";

inline std::string build_web_call_html(const std::string& bot_name, uint16_t tls_port, const std::string& ui_lang = {}) {
    std::string html;
    html.reserve(22000);
    html += kHtmlPart1;
    html += kHtmlPart2;
    html += kHtmlPart3;
    html += kHtmlPart4;

    auto replace_all = [&](const std::string& tok, const std::string& val) {
        size_t pos = 0;
        while ((pos = html.find(tok, pos)) != std::string::npos) {
            html.replace(pos, tok.size(), val);
            pos += val.size();
        }
    };

    std::string safe_bot;
    for (char c : bot_name) {
        if (c == '\\' || c == '"' || c == '<' || c == '>') continue;
        if (static_cast<unsigned char>(c) >= 0x20) safe_bot.push_back(c);
    }
    if (safe_bot.empty()) safe_bot = "Haru-4B";

    std::string safe_lang;
    for (char c : ui_lang) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-') safe_lang.push_back(c);
    }

    replace_all("__PS5BUDDY_TLS_PORT__", std::to_string(tls_port));
    replace_all("__PS5BUDDY_BOT_NAME__", safe_bot);
    replace_all("__PS5BUDDY_UI_LANG__", safe_lang);
    replace_all("__PS5BUDDY_UI_LANG_ATTR__", safe_lang.empty() ? "en" : safe_lang);
    return html;
}

} // namespace web_ui
} // namespace ps5buddy
