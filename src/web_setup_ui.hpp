#pragma once

#include <cstdint>
#include <string>

namespace ps5buddy {
namespace web_ui {

// Split into <= 8 KB chunks to stay safely below MSVC's 16,380-byte literal limit (C2026).

inline const char* kSetupPart1 = R"PS5SETUP(<!DOCTYPE html>
<html lang="__PS5BUDDY_UI_LANG_ATTR__">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#070b14">
<title>PS5Buddy — Setup &amp; Models</title>
<style>
:root{
  --bg:#070b14;--card:rgba(18,26,44,.86);--border:rgba(148,163,184,.18);
  --text:#f1f5f9;--muted:#94a3b8;--blue:#38bdf8;--indigo:#6366f1;
  --green:#22c55e;--amber:#f59e0b;--red:#ef4444;
}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html,body{
  margin:0;padding:0;min-height:100%;
  background:radial-gradient(circle at 50% 0%,#172554 0%,#0b1120 45%,#050811 100%);
  color:var(--text);font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,Helvetica,Arial,sans-serif;
}
.wrap{
  max-width:540px;margin:0 auto;
  padding:calc(18px + env(safe-area-inset-top)) 14px calc(32px + env(safe-area-inset-bottom));
  display:flex;flex-direction:column;gap:14px;
}
.head{text-align:center;padding:4px 4px 2px}
.logo{
  display:inline-flex;align-items:center;gap:8px;padding:6px 14px;border-radius:999px;
  background:rgba(99,102,241,.16);border:1px solid rgba(129,140,248,.35);
  color:#c7d2fe;font-size:12px;font-weight:700;letter-spacing:.04em;margin-bottom:10px;
}
h1{margin:0;font-size:24px;font-weight:800;letter-spacing:-.02em}
.sub{margin:6px 0 0;font-size:14px;color:var(--muted);line-height:1.45}
.ready-card{
  display:none;padding:16px;border-radius:20px;text-align:center;
  background:linear-gradient(145deg,rgba(22,163,74,.24),rgba(16,185,129,.12));
  border:1.5px solid rgba(74,222,128,.55);box-shadow:0 12px 32px rgba(34,197,94,.2);
}
.ready-card.show{display:block;animation:pop .3s ease-out}
@keyframes pop{from{opacity:0;transform:translateY(-6px) scale(.98)}to{opacity:1;transform:none}}
.ready-title{font-size:17px;font-weight:800;color:#bbf7d0;margin-bottom:6px}
.ready-sub{font-size:13px;color:#dcfce7;margin-bottom:12px;opacity:.92}
.tabs{
  display:grid;grid-template-columns:repeat(5,1fr);gap:4px;padding:4px;border-radius:16px;
  background:rgba(15,23,42,.82);border:1px solid var(--border);
}
.tab{
  position:relative;border:none;border-radius:12px;padding:9px 2px;font-size:11px;font-weight:700;
  background:transparent;color:var(--muted);cursor:pointer;transition:.18s;white-space:nowrap;
}
.tab.active{background:linear-gradient(145deg,#4f46e5,#3b82f6);color:#fff;box-shadow:0 4px 14px rgba(59,130,246,.35)}
.tab-dot{
  display:none;position:absolute;top:5px;right:5px;width:8px;height:8px;border-radius:50%;
  background:var(--amber);box-shadow:0 0 8px rgba(245,158,11,.85);
}
.tab-dot.show{display:block}
.card{
  background:var(--card);border:1px solid var(--border);border-radius:20px;padding:16px;
  backdrop-filter:blur(14px);-webkit-backdrop-filter:blur(14px);
  display:flex;flex-direction:column;gap:14px;
}
.panel{display:none;flex-direction:column;gap:14px}
.panel.active{display:flex}
.step{
  display:flex;gap:12px;align-items:flex-start;padding:12px;border-radius:15px;
  background:rgba(15,23,42,.66);border:1px solid rgba(148,163,184,.12);
}
.num{
  width:30px;height:30px;border-radius:50%;flex-shrink:0;display:flex;align-items:center;
  justify-content:center;font-weight:800;font-size:14px;color:#fff;
  background:linear-gradient(145deg,#6366f1,#3b82f6);
}
.num.ok{background:linear-gradient(145deg,#22c55e,#16a34a)}
.step-body{flex:1;min-width:0}
.step-title{font-size:15px;font-weight:700;margin:0 0 4px;color:#f8fafc}
.step-desc{font-size:13px;color:#cbd5e1;line-height:1.48;margin:0}
.path{
  display:inline-block;margin-top:6px;padding:6px 10px;border-radius:10px;
  background:rgba(30,41,59,.92);border:1px solid rgba(148,163,184,.2);
  font-size:12px;color:#e2e8f0;line-height:1.5;word-break:break-word;
}
.path strong{color:#7dd3fc}
.btn{
  display:flex;align-items:center;justify-content:center;gap:8px;width:100%;
  padding:13px 14px;border-radius:14px;border:none;font-size:14px;font-weight:800;
  text-decoration:none;cursor:pointer;transition:transform .12s,box-shadow .2s,opacity .15s;
  margin-top:10px;
}
.btn:active{transform:scale(.97)}
.btn:disabled{opacity:.5;cursor:not-allowed;transform:none}
.btn-blue{background:linear-gradient(145deg,#38bdf8,#2563eb);color:#fff;box-shadow:0 8px 22px rgba(37,99,235,.38)}
.btn-green{background:linear-gradient(145deg,#22c55e,#16a34a);color:#fff;box-shadow:0 8px 24px rgba(34,197,94,.38)}
.btn-amber{background:linear-gradient(145deg,#f59e0b,#d97706);color:#0f172a;box-shadow:0 8px 20px rgba(245,158,11,.32)}
.btn-red{background:rgba(239,68,68,.2);color:#fca5a5;border:1px solid rgba(239,68,68,.45)}
.btn-ghost{background:rgba(30,41,59,.85);color:#e2e8f0;border:1px solid var(--border);margin-top:8px;font-size:13px;padding:10px 12px}
.btn-sm{padding:9px 10px;font-size:12px;margin-top:0;border-radius:11px}
.warn-box{
  display:none;padding:12px 14px;border-radius:14px;font-size:13px;line-height:1.45;
  background:rgba(245,158,11,.15);border:1px solid rgba(245,158,11,.45);color:#fde68a;
}
.warn-box.show{display:block}
.qr-wrap{display:flex;flex-direction:column;align-items:center;text-align:center;gap:10px}
.qr-frame{
  width:236px;height:236px;padding:10px;border-radius:18px;background:#fff;
  box-shadow:0 14px 36px rgba(0,0,0,.45);display:flex;align-items:center;justify-content:center;
}
.qr-frame svg{width:100%;height:100%;display:block}
.url-box{
  font-family:ui-monospace,SFMono-Regular,Consolas,monospace;font-size:12px;
  padding:7px 12px;border-radius:10px;background:rgba(15,23,42,.9);
  border:1px solid var(--border);color:#93c5fd;word-break:break-all;
}
.qr-switch,.btn-row{display:flex;gap:8px;width:100%}
.qr-switch button,.btn-row button{flex:1;margin-top:0}
.m-card{
  padding:14px;border-radius:16px;background:rgba(15,23,42,.72);
  border:1px solid rgba(148,163,184,.16);display:flex;flex-direction:column;gap:10px;
}
.m-head{display:flex;align-items:center;justify-content:space-between;gap:8px;flex-wrap:wrap}
.m-title{font-size:16px;font-weight:800;color:#f8fafc}
.m-sub{font-size:12px;color:var(--muted)}
.badge{
  display:inline-flex;align-items:center;gap:5px;padding:4px 10px;border-radius:999px;
  font-size:11px;font-weight:800;letter-spacing:.02em;
}
.badge.ok{background:rgba(34,197,94,.18);border:1px solid rgba(74,222,128,.45);color:#86efac}
.badge.dl{background:rgba(56,189,248,.18);border:1px solid rgba(56,189,248,.45);color:#7dd3fc}
.badge.miss{background:rgba(245,158,11,.18);border:1px solid rgba(245,158,11,.45);color:#fde68a}
.prog-wrap{display:none;flex-direction:column;gap:6px}
.prog-wrap.show{display:flex}
.prog-bar{height:10px;border-radius:999px;background:rgba(30,41,59,.95);overflow:hidden;border:1px solid rgba(148,163,184,.2)}
.prog-fill{height:100%;width:0%;background:linear-gradient(90deg,#38bdf8,#6366f1,#22c55e);transition:width .25s ease}
.prog-meta{display:flex;justify-content:space-between;font-size:12px;color:#cbd5e1;font-variant-numeric:tabular-nums}
.m-input-row{display:flex;gap:6px}
.m-in{
  flex:1;min-width:0;padding:10px 11px;border-radius:11px;border:1px solid rgba(148,163,184,.25);
  background:rgba(2,6,23,.8);color:#f8fafc;font-size:12px;font-family:ui-monospace,SFMono-Regular,Consolas,monospace;
}
.m-in::placeholder{color:#64748b}
.m-err{display:none;font-size:12px;color:#fca5a5;padding:7px 10px;border-radius:10px;background:rgba(239,68,68,.14);border:1px solid rgba(239,68,68,.35)}
.m-err.show{display:block}
.m-msg{display:none;font-size:12px;color:#bbf7d0;padding:7px 10px;border-radius:10px;background:rgba(34,197,94,.14);border:1px solid rgba(34,197,94,.35)}
.m-msg.show{display:block}
.scan-list{display:flex;flex-direction:column;gap:8px}
.scan-item{
  padding:10px;border-radius:12px;background:rgba(2,6,23,.65);border:1px solid rgba(148,163,184,.16);
  display:flex;flex-direction:column;gap:6px;
}
.scan-name{font-size:13px;font-weight:700;color:#e2e8f0;word-break:break-all}
.scan-path{font-size:11px;color:#94a3b8;font-family:ui-monospace,SFMono-Regular,Consolas,monospace;word-break:break-all}
.preset-grid{display:grid;grid-template-columns:1fr 1fr;gap:7px}
.preset-btn{
  display:flex;flex-direction:column;align-items:flex-start;justify-content:center;gap:2px;
  text-align:left;min-height:54px;padding:8px 10px;line-height:1.2;
}
.preset-btn .pt{font-size:12.5px;font-weight:700;color:#f8fafc}
.preset-btn .ps{font-size:10.5px;font-weight:500;color:rgba(226,232,240,.78);line-height:1.25}
.preset-btn.picked{box-shadow:0 0 0 2px #38bdf8,0 0 12px rgba(56,189,248,.35)}
.f-grp{display:flex;flex-direction:column;gap:5px}
.f-row{display:flex;align-items:center;justify-content:space-between;gap:8px;font-size:13px;font-weight:700;color:#e2e8f0}
.f-val{font-family:ui-monospace,SFMono-Regular,Consolas,monospace;font-size:12px;color:#7dd3fc;background:rgba(30,41,59,.9);padding:2px 8px;border-radius:8px}
.f-hint{font-size:11.5px;color:#94a3b8;line-height:1.38}
.rng{width:100%;accent-color:#38bdf8;cursor:pointer;height:6px}
.f-ta{
  width:100%;min-height:66px;resize:vertical;padding:9px 11px;border-radius:11px;
  border:1px solid rgba(148,163,184,.25);background:rgba(2,6,23,.8);color:#f8fafc;
  font-size:12.5px;font-family:inherit;line-height:1.4;
}
.chk-row{
  display:flex;align-items:center;justify-content:space-between;gap:10px;
  padding:9px 11px;border-radius:12px;background:rgba(2,6,23,.55);border:1px solid rgba(148,163,184,.15);
  cursor:pointer;
}
.chk-row input{width:20px;height:20px;accent-color:#22c55e;flex-shrink:0}
.grid2{display:grid;grid-template-columns:1fr 1fr;gap:8px}
.foot{text-align:center;font-size:12px;color:#64748b;line-height:1.5;padding-top:4px}
</style>
</head>
)PS5SETUP";

inline const char* kSetupPart2 = R"PS5SETUP(<body>
<div class="wrap">
  <div class="head">
    <div style="display:flex;align-items:center;justify-content:center;gap:8px;flex-wrap:wrap;margin-bottom:8px">
      <div class="logo" style="margin-bottom:0">🎮 PS5Buddy · __PS5BUDDY_BOT_NAME__</div>
      <select id="uiLangSel" aria-label="UI Language" style="padding:5px 10px;border-radius:999px;border:1px solid rgba(148,163,184,.3);background:rgba(15,23,42,.85);color:#e2e8f0;font-size:12px;font-weight:700"></select>
    </div>
    <h1 data-i18n="setup_h1">Connect your phone</h1>
    <p class="sub" data-i18n="setup_sub">One-time HTTPS setup, live tuning, and model management for Haru-4B &amp; Qwen3-ASR on PS5.</p>
  </div>

  <div class="warn-box" id="missingModelsBanner">
    <strong data-i18n="miss_title">⚠️ Haru-4B voice model missing on PS5.</strong><br>
    <span data-i18n="miss_desc">Download it directly onto the console, pull via ftp://, or point to an existing .gguf file.</span>
    <button class="btn btn-amber btn-sm" id="btnGoModels" type="button" style="margin-top:8px" data-i18n="miss_btn">📦 Open Model Manager</button>
  </div>

  <div class="ready-card" id="readyCard">
    <div class="ready-title" data-i18n="ready_title">✅ Certificate trusted! Ready to call</div>
    <div class="ready-sub" data-i18n="ready_sub">Your device trusts the HTTPS connection to PS5.</div>
    <a class="btn btn-green" id="readyCallBtn" href="#" data-i18n="ready_btn">📞 Open Phone &amp; Call</a>
  </div>

  <div class="warn-box" id="iosNotSafari">
    <span data-i18n="ios_safari_warn">On iPhone: open this page in Safari (not Chrome or QR scanner), otherwise iOS cannot download the profile.</span>
    <button class="btn btn-ghost" id="btnCopyUrl" type="button" data-i18n="copy_url">📋 Copy page URL</button>
  </div>

  <div class="tabs" role="tablist">
    <button class="tab active" data-tab="ios" type="button" data-i18n="tab_ios">📱 iOS</button>
    <button class="tab" data-tab="android" type="button" data-i18n="tab_android">🤖 Andr</button>
    <button class="tab" data-tab="models" type="button"><span data-i18n="tab_models">📦 Models</span><span class="tab-dot" id="modelsDot"></span></button>
    <button class="tab" data-tab="tuning" type="button" data-i18n="tab_tuning">🎛️ Tune</button>
    <button class="tab" data-tab="qr" type="button" data-i18n="tab_qr">📷 QR</button>
  </div>

  <div class="card">
    <div class="panel active" id="panel-ios">
      <div class="step">
        <div class="num">1</div>
        <div class="step-body">
          <div class="step-title" data-i18n="ios_s1_t">Download PS5 certificate (once)</div>
          <p class="step-desc" data-i18n="ios_s1_d">Tap the button below in Safari, then choose Allow and Close.</p>
          <a class="btn btn-blue" href="/ca.cer" data-i18n="ios_s1_btn">⬇️ Download certificate for iPhone</a>
        </div>
      </div>

      <div class="step">
        <div class="num">2</div>
        <div class="step-body">
          <div class="step-title" data-i18n="ios_s2_t">Trust in iPhone Settings</div>
          <p class="step-desc" data-i18n="ios_s2_d">Complete these 2 quick taps in Settings:</p>
          <div class="path" data-i18n="ios_s2a">2a. Settings → Profile Downloaded → Install (enter passcode)</div>
          <div class="path" data-i18n="ios_s2b">2b. Settings → General → About → Certificate Trust Settings → enable PS5Buddy Local CA</div>
        </div>
      </div>

      <div class="step">
        <div class="num ok">3</div>
        <div class="step-body">
          <div class="step-title" data-i18n="ios_s3_t">Call __PS5BUDDY_BOT_NAME__</div>
          <p class="step-desc" data-i18n="ios_s3_d">Return to Safari and tap below — you can also Add to Home Screen like a native app!</p>
          <a class="btn btn-green" id="iosCallBtn" href="#" data-i18n="ready_btn">📞 Open Phone &amp; Call</a>
        </div>
      </div>
    </div>

    <div class="panel" id="panel-android">
      <div class="step">
        <div class="num">1</div>
        <div class="step-body">
          <div class="step-title" data-i18n="and_s1_t">Open secure phone dialer</div>
          <p class="step-desc" data-i18n="and_s1_d">On Android (Chrome) no profile install is needed. Simply tap the green button below:</p>
          <a class="btn btn-green" id="andCallBtn" href="#" data-i18n="and_s1_btn">📞 Open Phone (HTTPS)</a>
        </div>
      </div>

      <div class="step">
        <div class="num">2</div>
        <div class="step-body">
          <div class="step-title" data-i18n="and_s2_t">Accept local Chrome warning</div>
          <p class="step-desc" data-i18n="and_s2_d">When Chrome shows the local PS5 cert notice, tap:</p>
          <div class="path" data-i18n="and_s2_p">Advanced → Proceed to __PS5BUDDY_LAN_IP__</div>
        </div>
      </div>

      <div class="step">
        <div class="num ok">3</div>
        <div class="step-body">
          <div class="step-title" data-i18n="and_s3_t">Tap the green call button &amp; talk!</div>
          <p class="step-desc" data-i18n="and_s3_d">Allow microphone access — hold your phone like a real call or use speakerphone.</p>
          <a class="btn btn-ghost" href="/ca.cer" data-i18n="and_s3_btn">Optional: download CA certificate (.cer)</a>
        </div>
      </div>
    </div>
)PS5SETUP";

inline const char* kSetupPart3 = R"PS5SETUP(
    <div class="panel" id="panel-models">
      <div class="m-card" id="card-mode">
        <div class="m-head">
          <div>
            <div class="m-title" data-i18n="mode_card_t">⚡ Voice Engine Mode</div>
            <div class="m-sub" data-i18n="mode_card_s">Switch live between Haru-4B full-duplex and Cascade (Polish/EN LLM + TTS)</div>
          </div>
          <span class="badge ok" id="modeBadge">HARU-4B</span>
        </div>
        <div class="preset-grid">
          <button class="btn btn-green btn-sm preset-btn" id="btnModeHaru" type="button"><span class="pt" data-i18n="mode_haru">🧠 Haru-4B</span><span class="ps" data-i18n="mode_haru_s">Full-duplex · ultra low latency</span></button>
          <button class="btn btn-ghost btn-sm preset-btn" id="btnModeCascade" type="button"><span class="pt" data-i18n="mode_casc">🔗 Cascade (PL/EN)</span><span class="ps" data-i18n="mode_casc_s">ASR → LLM → TTS · deep memory</span></button>
        </div>
        <div class="m-err" id="modeErr"></div>
        <div class="m-msg" id="modeMsg"></div>
      </div>

      <div class="m-card" id="card-lang">
        <div class="m-head">
          <div>
            <div class="m-title" data-i18n="lang_card_t">🌍 Model Language (Haru-4B / Cascade)</div>
            <div class="m-sub" data-i18n="lang_card_s">Pick conversation language (Polski works in Cascade mode!) — switches instantly</div>
          </div>
          <span class="badge ok" id="langBadge">EN</span>
        </div>
        <div class="m-input-row">
          <select class="m-in" id="langSelect" style="font-family:inherit;font-size:13px"></select>
          <button class="btn btn-blue btn-sm" id="btnSaveLang" type="button" style="width:auto;padding:0 14px" data-i18n="btn_apply">Apply</button>
        </div>
        <div class="m-err" id="langErr"></div>
        <div class="m-msg" id="langMsg"></div>
      </div>

      <div class="m-card" id="card-haru">
        <div class="m-head">
          <div>
            <div class="m-title">🧠 Haru-4B</div>
            <div class="m-sub" data-i18n="haru_sub">Full-duplex voice AI model (PS5 Vulkan GPU)</div>
          </div>
          <span class="badge miss" id="haruBadge" data-i18n="badge_check">Checking...</span>
        </div>
        <div class="url-box" id="haruPathLbl">--</div>
        <div class="prog-wrap" id="haruProgWrap">
          <div class="prog-bar"><div class="prog-fill" id="haruProgFill"></div></div>
          <div class="prog-meta"><span id="haruProgTxt">0%</span><span id="haruProgSpd">0 MB/s</span></div>
          <button class="btn btn-red btn-sm" id="btnHaruCancel" type="button" data-i18n="btn_cancel_dl">✖ Cancel download</button>
        </div>
        <div class="m-err" id="haruErr"></div>
        <div class="m-msg" id="haruMsg"></div>
        <div class="step-desc"><strong data-i18n="dl_from_hf">1. Download directly onto PS5 (HuggingFace):</strong></div>
        <div class="preset-grid">
          <button class="btn btn-blue btn-sm" id="btnHaruQ8" data-dl-slot="haru" data-dl-quant="q8_0" type="button" data-i18n="haru_q8">⬇️ Q8_0 (4.7 GB · Best)</button>
          <button class="btn btn-ghost btn-sm" id="btnHaruQ6" data-dl-slot="haru" data-dl-quant="q6_k" type="button">⬇️ Q6_K (3.7 GB)</button>
          <button class="btn btn-ghost btn-sm" id="btnHaruQ4" data-dl-slot="haru" data-dl-quant="q4_k" type="button" data-i18n="haru_q4">⬇️ Q4_K (2.8 GB · Lighter)</button>
        </div>
        <div class="step-desc"><strong data-i18n="path_or_url">2. Point to a PS5/FTP path or pull from ftp:// / https://:</strong></div>
        <div class="m-input-row">
          <input class="m-in" id="haruPathIn" type="text" placeholder="/data/ps5buddy/models/Haru-4B.gguf or ftp://...">
          <button class="btn btn-green btn-sm" id="btnHaruPath" type="button" style="width:auto;padding:0 14px" data-i18n="btn_set">Set</button>
        </div>
      </div>

      <div class="m-card" id="card-asr">
        <div class="m-head">
          <div>
            <div class="m-title" data-i18n="asr_title">🎙️ ASR · Speech Recognition</div>
            <div class="m-sub" data-i18n="asr_sub">Required for Cascade mode &amp; live 'You:' captions (30 langs incl. Polish, CPU)</div>
          </div>
          <span class="badge miss" id="asrBadge" data-i18n="badge_check">Checking...</span>
        </div>
        <div class="url-box" id="asrPathLbl">--</div>
        <div class="prog-wrap" id="asrProgWrap">
          <div class="prog-bar"><div class="prog-fill" id="asrProgFill"></div></div>
          <div class="prog-meta"><span id="asrProgTxt">0%</span><span id="asrProgSpd">0 MB/s</span></div>
          <button class="btn btn-red btn-sm" id="btnAsrCancel" type="button" data-i18n="btn_cancel_dl">✖ Cancel download</button>
        </div>
        <div class="m-err" id="asrErr"></div>
        <div class="m-msg" id="asrMsg"></div>
        <div class="step-desc"><strong data-i18n="dl_from_hf">1. Download directly onto PS5 (HuggingFace):</strong></div>
        <div class="preset-grid">
          <button class="btn btn-blue btn-sm" id="btnAsrQ8" data-dl-slot="asr" data-dl-quant="q8_0" type="button" data-i18n="asr_q8">⬇️ Qwen3 0.6B Q8 (803 MB)</button>
          <button class="btn btn-ghost btn-sm" id="btnAsrQ4" data-dl-slot="asr" data-dl-quant="q4_k" type="button" data-i18n="asr_q4">⬇️ Qwen3 0.6B Q4 (480 MB)</button>
          <button class="btn btn-blue btn-sm" data-dl-slot="asr" data-dl-quant="parakeet_q8" type="button">⬇️ Parakeet v3 Q8 (637 MB · PL)</button>
          <button class="btn btn-ghost btn-sm" data-dl-slot="asr" data-dl-quant="qwen17_q4" type="button">⬇️ Qwen3 1.7B Q4 (1.1 GB)</button>
        </div>
        <div class="step-desc"><strong data-i18n="path_or_url">2. Point to a PS5/FTP path or pull from ftp:// / https://:</strong></div>
        <div class="m-input-row">
          <input class="m-in" id="asrPathIn" type="text" placeholder="/data/ps5buddy/models/Qwen3-ASR-0.6B.gguf or ftp://...">
          <button class="btn btn-green btn-sm" id="btnAsrPath" type="button" style="width:auto;padding:0 14px" data-i18n="btn_set">Set</button>
        </div>
      </div>
)PS5SETUP";

inline const char* kSetupPart3a2 = R"PS5SETUP(
      <div class="m-card" id="card-llm">
        <div class="m-head">
          <div>
            <div class="m-title" data-i18n="llm_title">🤖 Cascade LLM (llama.cpp Vulkan)</div>
            <div class="m-sub" data-i18n="llm_sub">Local conversational brain on PS5 GPU — zero context loss, native Polish &amp; EN</div>
          </div>
          <span class="badge miss" id="llmBadge" data-i18n="badge_check">Checking...</span>
        </div>
        <div class="url-box" id="llmPathLbl">--</div>
        <div class="prog-wrap" id="llmProgWrap">
          <div class="prog-bar"><div class="prog-fill" id="llmProgFill"></div></div>
          <div class="prog-meta"><span id="llmProgTxt">0%</span><span id="llmProgSpd">0 MB/s</span></div>
          <button class="btn btn-red btn-sm" id="btnLlmCancel" type="button" data-i18n="btn_cancel_dl">✖ Cancel download</button>
        </div>
        <div class="m-err" id="llmErr"></div>
        <div class="m-msg" id="llmMsg"></div>
        <div class="step-desc"><strong data-i18n="dl_from_hf">1. Download directly onto PS5 (HuggingFace):</strong></div>
        <div class="preset-grid">
          <button class="btn btn-blue btn-sm preset-btn" data-dl-slot="llm" data-dl-quant="bielik_4_5b" type="button"><span class="pt">🇵🇱 Bielik-4.5B v3 Q8</span><span class="ps">4.8 GB · Best Polish</span></button>
          <button class="btn btn-ghost btn-sm preset-btn" data-dl-slot="llm" data-dl-quant="bielik_1_5b" type="button"><span class="pt">🇵🇱 Bielik-1.5B v3 Q8</span><span class="ps">1.6 GB · Ultra fast PL</span></button>
          <button class="btn btn-ghost btn-sm preset-btn" data-dl-slot="llm" data-dl-quant="bielik_11b" type="button"><span class="pt">🇵🇱 Bielik-11B v3.2 Q4</span><span class="ps">6.4 GB · Flagship PL</span></button>
          <button class="btn btn-blue btn-sm preset-btn" data-dl-slot="llm" data-dl-quant="qwen3_4b" type="button"><span class="pt">🌍 Qwen3-4B Q4_K_M</span><span class="ps">2.4 GB · Top PL / EN</span></button>
          <button class="btn btn-ghost btn-sm preset-btn" data-dl-slot="llm" data-dl-quant="gemma3_4b" type="button"><span class="pt">🌍 Gemma-3-4B Q4</span><span class="ps">2.4 GB · Natural chat</span></button>
        </div>
        <div class="step-desc"><strong data-i18n="path_or_url">2. Point to a PS5/FTP path or pull from ftp:// / https://:</strong></div>
        <div class="m-input-row">
          <input class="m-in" id="llmPathIn" type="text" placeholder="/data/ps5buddy/models/Bielik-4.5B-v3.0-Instruct.Q8_0.gguf">
          <button class="btn btn-green btn-sm" id="btnLlmPath" type="button" style="width:auto;padding:0 14px" data-i18n="btn_set">Set</button>
        </div>
      </div>

      <div class="m-card" id="card-tts">
        <div class="m-head">
          <div>
            <div class="m-title" data-i18n="tts_title">🔊 Cascade TTS (Voice Output)</div>
            <div class="m-sub" data-i18n="tts_sub">Piper .onnx (60 MB · Polish/EN CPU) or Qwen3-TTS .gguf (10 languages, 9 voices)</div>
          </div>
          <span class="badge miss" id="ttsBadge" data-i18n="badge_check">Checking...</span>
        </div>
        <div class="url-box" id="ttsPathLbl">--</div>
        <div class="prog-wrap" id="ttsProgWrap">
          <div class="prog-bar"><div class="prog-fill" id="ttsProgFill"></div></div>
          <div class="prog-meta"><span id="ttsProgTxt">0%</span><span id="ttsProgSpd">0 MB/s</span></div>
          <button class="btn btn-red btn-sm" id="btnTtsCancel" type="button" data-i18n="btn_cancel_dl">✖ Cancel download</button>
        </div>
        <div class="m-err" id="ttsErr"></div>
        <div class="m-msg" id="ttsMsg"></div>
        <div class="step-desc"><strong data-i18n="dl_from_hf">1. Download directly onto PS5 (HuggingFace):</strong></div>
        <div class="preset-grid">
          <button class="btn btn-blue btn-sm preset-btn" data-dl-slot="tts" data-dl-quant="piper_pl_gosia" type="button"><span class="pt">🇵🇱 Piper · Gosia (♀)</span><span class="ps">60 MB · Native Polish</span></button>
          <button class="btn btn-ghost btn-sm preset-btn" data-dl-slot="tts" data-dl-quant="piper_pl_darkman" type="button"><span class="pt">🇵🇱 Piper · Darkman (♂)</span><span class="ps">60 MB · Polish male</span></button>
          <button class="btn btn-ghost btn-sm preset-btn" data-dl-slot="tts" data-dl-quant="piper_en_lessac" type="button"><span class="pt">🇺🇸 Piper · Lessac (♀)</span><span class="ps">60 MB · Fast English</span></button>
          <button class="btn btn-blue btn-sm preset-btn" data-dl-slot="tts" data-dl-quant="qwen3_tts_q8" type="button"><span class="pt">🌍 Qwen3-TTS 0.6B Q8</span><span class="ps">1.2 GB · 10 langs · 9 voices</span></button>
          <button class="btn btn-ghost btn-sm preset-btn" data-dl-slot="tts" data-dl-quant="qwen3_tts_q4" type="button"><span class="pt">🌍 Qwen3-TTS 0.6B Q4</span><span class="ps">725 MB · Lighter</span></button>
        </div>
        <div class="step-desc"><strong data-i18n="path_or_url">2. Point to a PS5/FTP path or pull from ftp:// / https://:</strong></div>
        <div class="m-input-row">
          <input class="m-in" id="ttsPathIn" type="text" placeholder="/data/ps5buddy/models/pl_PL-gosia-medium.onnx or .gguf">
          <button class="btn btn-green btn-sm" id="btnTtsPath" type="button" style="width:auto;padding:0 14px" data-i18n="btn_set">Set</button>
        </div>
      </div>

      <div class="m-card">
        <div class="m-head">
          <div class="m-title" data-i18n="ftp_title">📂 Uploading via FTP or USB?</div>
        </div>
        <p class="step-desc" data-i18n="ftp_desc1">Upload .gguf / .onnx files from PC via FTP (port 2121) into the app folder or shared models folder:</p>
        <div class="url-box" id="ftpStorageHint">ftp://__PS5BUDDY_LAN_IP__:2121/data/ps5buddy/models/</div>
        <p class="step-desc" data-i18n="ftp_desc2">Supported locations: /data/ps5buddy/models/, /data/homebrew/PPSA83602/prefix/drive_c/PS5Buddy/, /mnt/ext1/, /mnt/usb0/.</p>
        <button class="btn btn-ghost btn-sm" id="btnScanGguf" type="button" data-i18n="btn_scan">🔍 Scan PS5 for .gguf / .onnx files</button>
        <div class="scan-list" id="scanList"></div>
      </div>
    </div>
)PS5SETUP";

inline const char* kSetupPart3b = R"PS5SETUP(
    <div class="panel" id="panel-tuning">
      <div class="m-card">
        <div class="m-head">
          <div>
            <div class="m-title" data-i18n="t_presets_t">⚡ Quick Tuning Presets</div>
            <div class="m-sub" data-i18n="t_presets_s">1-tap acoustics &amp; sampling — keeps your character &amp; voice lock</div>
          </div>
        </div>
        <div class="preset-grid">
          <button class="btn btn-green btn-sm preset-btn" data-preset="stable" type="button"><span class="pt" data-i18n="pre_stable">🎯 Stable</span><span class="ps" data-i18n="pre_stable_s">Balanced · 10m · anti-echo</span></button>
          <button class="btn btn-blue btn-sm preset-btn" data-preset="loud_tv" type="button"><span class="pt" data-i18n="pre_loud_tv">📺 Loud TV</span><span class="ps" data-i18n="pre_loud_tv_s">Strong echo &amp; TV noise block</span></button>
          <button class="btn btn-ghost btn-sm preset-btn" data-preset="headset" type="button"><span class="pt" data-i18n="pre_headset">🎧 Headset</span><span class="ps" data-i18n="pre_headset_s">Fast replies · easy barge-in</span></button>
          <button class="btn btn-ghost btn-sm preset-btn" data-preset="marathon" type="button"><span class="pt" data-i18n="pre_marathon">🧠 Long Memory</span><span class="ps" data-i18n="pre_marathon_s">20 min context · steady voice</span></button>
          <button class="btn btn-ghost btn-sm preset-btn" data-preset="concise" type="button"><span class="pt" data-i18n="pre_concise">📌 Crisp Q&amp;A</span><span class="ps" data-i18n="pre_concise_s">Low temp · focused answers</span></button>
          <button class="btn btn-ghost btn-sm preset-btn" data-preset="buddy" type="button"><span class="pt" data-i18n="pre_buddy">💬 Gaming Buddy</span><span class="ps" data-i18n="pre_buddy_s">Casual banter · natural tone</span></button>
          <button class="btn btn-ghost btn-sm preset-btn" data-preset="listener" type="button"><span class="pt" data-i18n="pre_listener">🤫 Quiet Listener</span><span class="ps" data-i18n="pre_listener_s">Patient · zero interruptions</span></button>
          <button class="btn btn-ghost btn-sm preset-btn" data-preset="lively" type="button"><span class="pt" data-i18n="pre_lively">⚡ Lively</span><span class="ps" data-i18n="pre_lively_s">Expressive · speaks first</span></button>
        </div>
        <button class="btn btn-amber btn-sm" id="btnResetSession" type="button" data-i18n="btn_reset_ctx">🔄 Clear context (start fresh conversation)</button>
        <div class="m-err" id="tuneErr"></div>
        <div class="m-msg" id="tuneMsg"></div>
      </div>

      <div class="m-card">
        <div class="m-head">
          <div>
            <div class="m-title" data-i18n="t_chars_t">🎭 Character Presets</div>
            <div class="m-sub" data-i18n="t_chars_s">1-tap companion personality, voice seed &amp; tuned defaults</div>
          </div>
        </div>
        <div class="preset-grid">
          <button class="btn btn-ghost btn-sm preset-btn" data-preset="char_gamer" type="button"><span class="pt" data-i18n="ch_gamer">🎮 Alex · Wingman</span><span class="ps" data-i18n="ch_gamer_s">Co-op PS5 buddy &amp; tips</span></button>
          <button class="btn btn-ghost btn-sm preset-btn" data-preset="char_guide" type="button"><span class="pt" data-i18n="ch_guide">🧭 Maya · Guide</span><span class="ps" data-i18n="ch_guide_s">Calm walkthrough &amp; bosses</span></button>
          <button class="btn btn-ghost btn-sm preset-btn" data-preset="char_chill" type="button"><span class="pt" data-i18n="ch_chill">🌙 Sora · Chill</span><span class="ps" data-i18n="ch_chill_s">Warm late-night conversation</span></button>
          <button class="btn btn-ghost btn-sm preset-btn" data-preset="char_coach" type="button"><span class="pt" data-i18n="ch_coach">🗣️ Liam · Coach</span><span class="ps" data-i18n="ch_coach_s">Spoken English tutor</span></button>
          <button class="btn btn-ghost btn-sm preset-btn" data-preset="char_trivia" type="button"><span class="pt" data-i18n="ch_trivia">🎲 Max · Trivia</span><span class="ps" data-i18n="ch_trivia_s">Voice quiz &amp; gaming trivia</span></button>
          <button class="btn btn-ghost btn-sm preset-btn" data-preset="char_lore" type="button"><span class="pt" data-i18n="ch_lore">📜 Elena · RPG</span><span class="ps" data-i18n="ch_lore_s">Interactive voice adventure</span></button>
        </div>
      </div>

      <div class="m-card">
        <div class="m-head">
          <div>
            <div class="m-title" data-i18n="t_ctx_t">🛡️ Context &amp; Anti-Self-Talk</div>
            <div class="m-sub" data-i18n="t_ctx_s">Controls conversation memory, turn-taking, and noise/echo gating</div>
          </div>
        </div>

        <div class="f-grp">
          <div class="f-row"><span data-i18n="lbl_eop">Speaking eagerness (EOP bias)</span><span class="f-val" id="valEop">0.00</span></div>
          <input class="rng" id="inEop" type="range" min="-2.0" max="2.0" step="0.05" value="0.0">
          <div class="f-hint" data-i18n="hint_eop">Lower (-0.5..0.0) = stops self-talk &amp; interruptions; higher (+0.3..+0.9) = faster replies.</div>
        </div>

        <div class="f-grp">
          <div class="f-row"><span data-i18n="lbl_bc">Backchannels ('uh-huh / mhm')</span></div>
          <select class="m-in" id="inBackchannel" style="font-family:inherit;font-size:13px">
            <option value="low" data-i18n="bc_low">Low (recommended, less chatter)</option>
            <option value="mid" data-i18n="bc_mid">Medium</option>
            <option value="high" data-i18n="bc_high">High</option>
          </select>
        </div>

        <div class="f-grp">
          <div class="f-row"><span data-i18n="lbl_maxsec">Conversation memory</span><span class="f-val" id="valMaxSec">10 min (600 s)</span></div>
          <input class="rng" id="inMaxSec" type="range" min="60" max="1800" step="60" value="600">
          <div class="f-hint" data-i18n="hint_maxsec">How long full context stays in VRAM (10 min ≈ 0.3 GB of 12 GB PS5).</div>
        </div>

        <div class="f-grp">
          <div class="f-row"><span data-i18n="lbl_idle">Auto-reset after silence</span></div>
          <select class="m-in" id="inIdleReset" style="font-family:inherit;font-size:13px">
            <option value="0" data-i18n="idle_off">Disabled — keep context (Recommended)</option>
            <option value="60" data-i18n="idle_60">After 60 s silence</option>
            <option value="120" data-i18n="idle_120">After 2 min silence</option>
            <option value="300" data-i18n="idle_300">After 5 min silence</option>
            <option value="600" data-i18n="idle_600">After 10 min silence</option>
          </select>
        </div>

        <label class="chk-row">
          <div>
            <div style="font-size:13px;font-weight:700" data-i18n="lbl_gate">Silence &amp; Anti-Echo Gate (Noise Gate)</div>
            <div class="f-hint" data-i18n="hint_gate">Replaces idle room noise / speakerphone echo with clean silence.</div>
          </div>
          <input id="inGate" type="checkbox" checked>
        </label>

        <div class="f-grp">
          <div class="f-row"><span data-i18n="lbl_vad">Mic threshold (VAD)</span><span class="f-val" id="valVad">0.015</span></div>
          <input class="rng" id="inVad" type="range" min="0.004" max="0.050" step="0.001" value="0.015">
          <div class="f-hint" data-i18n="hint_vad">Raise if AI reacts to TV audio, fan, or background noise.</div>
        </div>

        <div class="f-grp">
          <div class="f-row"><span data-i18n="lbl_barge">AI echo guard (Barge-in)</span><span class="f-val" id="valBarge">2.5×</span></div>
          <input class="rng" id="inBarge" type="range" min="1.0" max="4.0" step="0.1" value="2.5">
          <div class="f-hint" data-i18n="hint_barge">Higher (2.5–3.5×) prevents AI from answering its own speakerphone echo.</div>
        </div>

        <div class="f-grp">
          <div class="f-row"><span data-i18n="lbl_agc">Max mic boost (AGC)</span><span class="f-val" id="valAgc">2.5×</span></div>
          <input class="rng" id="inAgc" type="range" min="1.0" max="6.5" step="0.25" value="2.5">
          <div class="f-hint" data-i18n="hint_agc">Lower (1.5–2.5×) prevents amplifying quiet room hiss into fake speech.</div>
        </div>
      </div>

      <div class="m-card">
        <div class="m-head">
          <div>
            <div class="m-title" data-i18n="t_voice_t">🎤 Voice Lock (Stop Voice Drift)</div>
            <div class="m-sub" data-i18n="t_voice_s">Reference sample + fixed seed anchor Haru-4B's timbre</div>
          </div>
          <span class="badge miss" id="voiceBadge" data-i18n="v_default">Default</span>
        </div>
        <div class="url-box" id="voicePathLbl" data-i18n="v_none">Reference voice: none (default Haru-4B voice)</div>
        <div class="btn-row">
          <button class="btn btn-blue btn-sm" id="btnRecVoice" type="button" data-i18n="btn_rec">🎙️ Record 6s sample</button>
          <button class="btn btn-ghost btn-sm" id="btnUploadWav" type="button" data-i18n="btn_up_wav">📁 Upload .wav</button>
          <input id="wavFileIn" type="file" accept=".wav,audio/wav" style="display:none">
        </div>
        <div class="m-input-row">
          <input class="m-in" id="inVoicePath" type="text" placeholder="/data/ps5buddy/models/voice.wav or .voice.gguf">
          <button class="btn btn-green btn-sm" id="btnSetVoicePath" type="button" style="width:auto;padding:0 12px" data-i18n="btn_set">Set</button>
          <button class="btn btn-red btn-sm" id="btnClearVoice" type="button" style="width:auto;padding:0 10px">✖</button>
        </div>
        <div class="f-grp">
          <div class="f-row"><span data-i18n="lbl_seed">Fixed Voice Seed (-1 = random)</span></div>
          <div class="m-input-row">
            <input class="m-in" id="inSeed" type="number" step="1" min="-1" max="9007199254740991" value="42">
            <button class="btn btn-ghost btn-sm" id="btnRandSeed" type="button" style="width:auto;padding:0 12px" data-i18n="btn_rand">🎲 Random</button>
          </div>
        </div>
        <div class="f-grp">
          <div class="f-row"><span data-i18n="lbl_guid">Voice adherence (Guidance CFG)</span><span class="f-val" id="valGuid">1.70</span></div>
          <input class="rng" id="inGuid" type="range" min="1.0" max="2.0" step="0.05" value="1.70">
          <div class="f-hint" data-i18n="hint_guid">Higher (1.70–1.95) keeps voice timbre much steadier.</div>
        </div>
      </div>

      <div class="m-card">
        <div class="m-head">
          <div>
            <div class="m-title" data-i18n="t_card_t">🎭 Personality &amp; Character Card</div>
            <div class="m-sub" data-i18n="t_card_s">Sets language, name, gender, and style (requires language ≠ auto)</div>
          </div>
        </div>
        <div class="f-grp">
          <div class="f-row"><span data-i18n="lbl_lang">Conversation language</span></div>
          <select class="m-in" id="inTuneLang" style="font-family:inherit;font-size:13px"></select>
          <div class="f-hint" id="autoCardWarn" style="color:#fde68a;display:none" data-i18n="warn_auto_card">⚠️ In 'auto' mode Haru-4B skips the character card.</div>
        </div>
        <div class="grid2">
          <div class="f-grp">
            <div class="f-row"><span data-i18n="lbl_botname">AI Name</span></div>
            <input class="m-in" id="inBotName" type="text" maxlength="64" placeholder="Alex">
          </div>
          <div class="f-grp">
            <div class="f-row"><span data-i18n="lbl_gender">Voice Gender</span></div>
            <select class="m-in" id="inGender" style="font-family:inherit;font-size:13px">
              <option value="male" data-i18n="g_male">Male</option>
              <option value="female" data-i18n="g_female">Female</option>
            </select>
          </div>
        </div>
        <div class="grid2">
          <div class="f-grp">
            <div class="f-row"><span data-i18n="lbl_other">Your name (opt.)</span></div>
            <input class="m-in" id="inOtherName" type="text" maxlength="64">
          </div>
          <div class="f-grp">
            <div class="f-row"><span data-i18n="lbl_rel">Relationship (opt.)</span></div>
            <input class="m-in" id="inRelation" type="text" maxlength="128">
          </div>
        </div>
        <div class="f-grp">
          <div class="f-row"><span data-i18n="lbl_sit">Situation / context</span></div>
          <input class="m-in" id="inSituation" type="text" maxlength="256">
        </div>
        <div class="f-grp">
          <div class="f-row"><span data-i18n="lbl_persona">Persona description</span></div>
          <textarea class="f-ta" id="inPersona" maxlength="360"></textarea>
        </div>
        <label class="chk-row">
          <div>
            <div style="font-size:13px;font-weight:700" data-i18n="lbl_speakfirst">AI speaks first on connect</div>
            <div class="f-hint" data-i18n="hint_speakfirst">When enabled, AI greets automatically on call start.</div>
          </div>
          <input id="inSpeakFirst" type="checkbox">
        </label>
      </div>

      <div class="m-card">
        <div class="m-head">
          <div>
            <div class="m-title" data-i18n="t_samp_t">🧪 Sampling (Advanced)</div>
            <div class="m-sub" data-i18n="t_samp_s">Controls creativity and response consistency</div>
          </div>
        </div>
        <div class="f-grp">
          <div class="f-row"><span data-i18n="lbl_temp">Temperature</span><span class="f-val" id="valTemp">0.60</span></div>
          <input class="rng" id="inTemp" type="range" min="0.0" max="1.5" step="0.05" value="0.60">
          <div class="f-hint" data-i18n="hint_temp">Lower (0.45–0.60) = more coherent; higher (0.8+) = more varied.</div>
        </div>
        <div class="f-grp">
          <div class="f-row"><span data-i18n="lbl_topk">Top-K (0 = all tokens)</span><span class="f-val" id="valTopK">25</span></div>
          <input class="rng" id="inTopK" type="range" min="0" max="100" step="1" value="25">
        </div>
        <div class="f-grp">
          <div class="f-row"><span data-i18n="lbl_topp">Top-P (Nucleus)</span><span class="f-val" id="valTopP">0.92</span></div>
          <input class="rng" id="inTopP" type="range" min="0.10" max="1.00" step="0.02" value="0.92">
        </div>
      </div>
)PS5SETUP";

inline const char* kSetupPart3b2 = R"PS5SETUP(
      <div class="m-card">
        <div class="m-head">
          <div>
            <div class="m-title" data-i18n="t_casc_t">🔗 Cascade LLM &amp; TTS Controls</div>
            <div class="m-sub" data-i18n="t_casc_s">Voice speaker, speech speed, and reply length for Cascade mode</div>
          </div>
        </div>
        <div class="grid2">
          <div class="f-grp">
            <div class="f-row"><span data-i18n="lbl_ttsvoice">Qwen3-TTS Speaker</span></div>
            <select class="m-in" id="inTtsVoice" style="font-family:inherit;font-size:13px">
              <option value="ryan">Ryan (♂ EN)</option>
              <option value="aiden">Aiden (♂ EN)</option>
              <option value="serena">Serena (♀)</option>
              <option value="vivian">Vivian (♀)</option>
              <option value="dylan">Dylan (♂)</option>
              <option value="eric">Eric (♂)</option>
              <option value="sohee">Sohee (♀ KO)</option>
              <option value="ono_anna">Ono Anna (♀ JA)</option>
              <option value="uncle_fu">Uncle Fu (♂)</option>
            </select>
          </div>
          <div class="f-grp">
            <div class="f-row"><span data-i18n="lbl_llmctx">LLM Context</span></div>
            <select class="m-in" id="inLlmCtx" style="font-family:inherit;font-size:13px">
              <option value="2048">2048 tok</option>
              <option value="4096" selected>4096 tok</option>
              <option value="8192">8192 tok</option>
            </select>
          </div>
        </div>
        <div class="f-grp">
          <div class="f-row"><span data-i18n="lbl_ttsspd">TTS Speech Speed</span><span class="f-val" id="valTtsSpd">1.00×</span></div>
          <input class="rng" id="inTtsSpd" type="range" min="0.70" max="1.40" step="0.05" value="1.00">
        </div>
        <div class="f-grp">
          <div class="f-row"><span data-i18n="lbl_llmtok">Max Reply Length (tokens)</span><span class="f-val" id="valLlmTok">160</span></div>
          <input class="rng" id="inLlmTok" type="range" min="40" max="400" step="20" value="160">
        </div>
      </div>

      <button class="btn btn-green" id="btnSaveTuning" type="button" style="margin-top:0" data-i18n="btn_save_tune">💾 Save &amp; Apply on PS5</button>
      <div class="btn-row">
        <button class="btn btn-ghost btn-sm" id="btnDefaultTuning" type="button" data-i18n="btn_def_tune">↩️ Defaults</button>
        <a class="btn btn-blue btn-sm" id="tuneCallBtn" href="#" style="text-align:center" data-i18n="btn_back_call">📞 Back to Call</a>
      </div>
    </div>
)PS5SETUP";

inline const char* kSetupPart3c = R"PS5SETUP(
    <div class="panel" id="panel-qr">
      <div class="qr-wrap">
        <div class="qr-frame" id="qrSetupBox">__PS5BUDDY_QR_SETUP_SVG__</div>
        <div class="qr-frame" id="qrCallBox" style="display:none">__PS5BUDDY_QR_CALL_SVG__</div>
        <div class="url-box" id="qrUrlLabel">__PS5BUDDY_SETUP_URL__</div>
        <p class="step-desc" id="qrCaption" data-i18n="qr_cap_setup">Point your phone camera (on the same Wi-Fi) at this QR code for step-by-step setup.</p>
        <div class="qr-switch">
          <button class="btn btn-blue" id="btnQrSetup" type="button" data-i18n="qr_btn_setup">QR: First setup</button>
          <button class="btn btn-ghost" id="btnQrCall" type="button" data-i18n="qr_btn_call">QR: Direct call</button>
        </div>
        <a class="btn btn-green" id="qrDirectBtn" href="#" data-i18n="qr_open_here">📞 Open Phone on this device</a>
      </div>
    </div>
  </div>

  <div class="foot">
    <span data-i18n="foot_local">PS5Buddy runs 100% locally on your Wi-Fi (PS5: __PS5BUDDY_LAN_IP__).</span><br>
    <span data-i18n="foot_priv">No voice recordings ever leave your home.</span>
  </div>
</div>
<script>window.__PS5_CONSOLE_LANG__="__PS5BUDDY_UI_LANG__";</script>
<script src="/i18n.js"></script>
)PS5SETUP";

inline const char* kSetupPart4 = R"PS5SETUP(<script>
(() => {
  const TLS_PORT = __PS5BUDDY_TLS_PORT__;
  const LAN_IP = "__PS5BUDDY_LAN_IP__";
  const BOT_NAME = "__PS5BUDDY_BOT_NAME__";
  const SETUP_URL = "__PS5BUDDY_SETUP_URL__";
  const I18N = window.PS5_I18N || { t: k => k, applyDom: () => {}, setLang: () => {}, labels: [], getStored: () => 'auto', onChange: () => {} };
  const T = (k, v) => I18N.t(k, v);
  const VARS = { bot: BOT_NAME, ip: LAN_IP };

  const uiSel = document.getElementById('uiLangSel');
  if (uiSel && I18N.labels) {
    I18N.labels.forEach(opt => {
      const o = document.createElement('option');
      o.value = opt.code; o.textContent = '🌐 ' + opt.label;
      uiSel.appendChild(o);
    });
    uiSel.value = I18N.getStored();
    uiSel.addEventListener('change', () => {
      I18N.setLang(uiSel.value);
      I18N.applyDom(VARS);
      document.title = T('setup_title');
    });
  }
  I18N.applyDom(VARS);
  document.title = T('setup_title');

  const CALL_URL = TLS_PORT > 0
    ? ("https://" + location.hostname + ":" + TLS_PORT + "/")
    : (location.protocol + "//" + location.host + "/call");

  ['readyCallBtn', 'iosCallBtn', 'andCallBtn', 'qrDirectBtn', 'tuneCallBtn'].forEach(id => {
    const el = document.getElementById(id);
    if (el) el.href = CALL_URL;
  });

  const tabs = document.querySelectorAll('.tab');
  const panels = {
    ios: document.getElementById('panel-ios'),
    android: document.getElementById('panel-android'),
    models: document.getElementById('panel-models'),
    tuning: document.getElementById('panel-tuning'),
    qr: document.getElementById('panel-qr')
  };
  function selectTab(name) {
    if (!panels[name]) return;
    tabs.forEach(t => t.classList.toggle('active', t.dataset.tab === name));
    Object.keys(panels).forEach(k => panels[k].classList.toggle('active', k === name));
  }
  tabs.forEach(t => t.addEventListener('click', () => selectTab(t.dataset.tab)));

  const ua = navigator.userAgent || '';
  const isIOS = /iPhone|iPad|iPod/i.test(ua) || (navigator.platform === 'MacIntel' && navigator.maxTouchPoints > 1);
  const isAndroid = /Android/i.test(ua);
  if (location.hash === '#models') {
    selectTab('models');
  } else if (location.hash === '#tuning') {
    selectTab('tuning');
  } else if (isIOS) {
    selectTab('ios');
    if (/CriOS|FxiOS|EdgiOS|OPiOS|DuckDuckGo/i.test(ua)) {
      document.getElementById('iosNotSafari').classList.add('show');
    }
  } else if (isAndroid) {
    selectTab('android');
  } else {
    selectTab('qr');
  }

  const btnGoModels = document.getElementById('btnGoModels');
  if (btnGoModels) btnGoModels.addEventListener('click', () => selectTab('models'));

  const copyBtn = document.getElementById('btnCopyUrl');
  if (copyBtn) {
    copyBtn.addEventListener('click', async () => {
      try {
        await navigator.clipboard.writeText(location.href);
        copyBtn.textContent = T('copied_url');
      } catch (_) {
        prompt(T('copy_url'), location.href);
      }
    });
  }

  const qrSetupBox = document.getElementById('qrSetupBox');
  const qrCallBox = document.getElementById('qrCallBox');
  const qrUrlLabel = document.getElementById('qrUrlLabel');
  const qrCaption = document.getElementById('qrCaption');
  const btnQrSetup = document.getElementById('btnQrSetup');
  const btnQrCall = document.getElementById('btnQrCall');
  btnQrSetup.addEventListener('click', () => {
    qrSetupBox.style.display = 'flex'; qrCallBox.style.display = 'none';
    qrUrlLabel.textContent = SETUP_URL;
    qrCaption.textContent = T('qr_cap_setup');
    btnQrSetup.className = 'btn btn-blue'; btnQrCall.className = 'btn btn-ghost';
  });
  btnQrCall.addEventListener('click', () => {
    qrSetupBox.style.display = 'none'; qrCallBox.style.display = 'flex';
    qrUrlLabel.textContent = CALL_URL;
    qrCaption.textContent = T('qr_cap_call');
    btnQrCall.className = 'btn btn-green'; btnQrSetup.className = 'btn btn-ghost';
  });

  // --- Model Manager (Haru-4B & Qwen3-ASR-0.6B) ---
  function setMsg(slot, text, isErr) {
    const errEl = document.getElementById(slot + 'Err');
    const msgEl = document.getElementById(slot + 'Msg');
    if (isErr) {
      errEl.textContent = text; errEl.classList.toggle('show', !!text);
      msgEl.classList.remove('show');
    } else {
      msgEl.textContent = text; msgEl.classList.toggle('show', !!text);
      if (text) errEl.classList.remove('show');
    }
  }

  async function apiPost(url, payload, slot) {
    try {
      const r = await fetch(url, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(payload)
      });
      const data = await r.json().catch(() => ({ ok: r.ok, message: r.statusText }));
      if (!data.ok) {
        setMsg(slot, data.message || 'Error', true);
      } else {
        setMsg(slot, data.message || T('msg_saved'), false);
      }
      pollModels();
    } catch (e) {
      setMsg(slot, T('msg_conn_err') + e.message, true);
    }
  }

  function renderSlot(slot, s) {
    if (!s) return;
    const badge = document.getElementById(slot + 'Badge');
    const pathLbl = document.getElementById(slot + 'PathLbl');
    const progWrap = document.getElementById(slot + 'ProgWrap');
    const progFill = document.getElementById(slot + 'ProgFill');
    const progTxt = document.getElementById(slot + 'ProgTxt');
    const progSpd = document.getElementById(slot + 'ProgSpd');
    const errEl = document.getElementById(slot + 'Err');

    if (s.downloading) {
      badge.className = 'badge dl';
      badge.textContent = T('badge_dl', { pct: Math.round(s.dl_pct || 0) });
      progWrap.classList.add('show');
      const pct = Math.max(0, Math.min(100, s.dl_pct || 0));
      progFill.style.width = pct.toFixed(1) + '%';
      const mbDone = ((s.dl_bytes || 0) / 1048576).toFixed(1);
      const mbTot = s.dl_total > 0 ? (' / ' + (s.dl_total / 1048576).toFixed(1) + ' MB') : ' MB';
      progTxt.textContent = mbDone + mbTot + (s.dl_total > 0 ? (' (' + pct.toFixed(0) + '%)') : '');
      progSpd.textContent = (s.speed_mbps || 0).toFixed(2) + ' MB/s';
    } else {
      progWrap.classList.remove('show');
      if (s.loaded) {
        badge.className = 'badge ok';
        badge.textContent = T('badge_loaded', { mb: (s.size_mb || 0).toFixed(0) });
      } else if (s.installed) {
        badge.className = 'badge dl';
        badge.textContent = T('badge_disk', { mb: (s.size_mb || 0).toFixed(0) });
      } else {
        badge.className = 'badge miss';
        badge.textContent = T('badge_miss');
      }
    }

    pathLbl.textContent = s.path ? (T('path_pfx') + s.path) : T('path_none');
    if (s.error && !s.downloading) {
      errEl.textContent = s.error;
      errEl.classList.add('show');
    }
    const dis = !!s.downloading;
    document.querySelectorAll('[data-dl-slot="' + slot + '"]').forEach(b => { b.disabled = dis; });
  }

  function updateModeButtons(mode) {
    const isCasc = (mode === 'cascade');
    const mb = document.getElementById('modeBadge');
    const bh = document.getElementById('btnModeHaru');
    const bc = document.getElementById('btnModeCascade');
    if (mb) mb.textContent = isCasc ? 'CASCADE' : 'HARU-4B';
    if (bh) { bh.className = 'btn btn-sm preset-btn ' + (isCasc ? 'btn-ghost' : 'btn-green picked'); }
    if (bc) { bc.className = 'btn btn-sm preset-btn ' + (isCasc ? 'btn-green picked' : 'btn-ghost'); }
  }

  async function pollModels() {
    try {
      const r = await fetch('/api/models', { cache: 'no-store' });
      if (!r.ok) return;
      const d = await r.json();
      renderSlot('haru', d.haru);
      renderSlot('asr', d.asr);
      renderSlot('llm', d.llm);
      renderSlot('tts', d.tts);
      if (d.engine_mode) updateModeButtons(d.engine_mode);
      if (d.supported_languages && d.supported_languages.length) {
        const sel = document.getElementById('langSelect');
        const lbadge = document.getElementById('langBadge');
        if (sel && sel.options.length === 0) {
          d.supported_languages.forEach(opt => {
            const o = document.createElement('option');
            o.value = opt.code;
            o.textContent = opt.label;
            sel.appendChild(o);
          });
        }
        if (sel && d.language && document.activeElement !== sel) {
          sel.value = d.language;
        }
        if (lbadge && d.language) {
          lbadge.textContent = d.language.toUpperCase();
        }
      }
      const isCasc = (d.engine_mode === 'cascade');
      const needMain = isCasc
        ? (d.llm && !d.llm.installed && !d.llm.downloading)
        : (d.haru && !d.haru.installed && !d.haru.downloading);
      document.getElementById('missingModelsBanner').classList.toggle('show', !!needMain);
      document.getElementById('modelsDot').classList.toggle('show', !!(needMain || (d.asr && !d.asr.installed)));
      if (d.storage_dir) {
        const ftpPath = d.storage_dir.startsWith('/') ? d.storage_dir : '/data/ps5buddy/models';
        document.getElementById('ftpStorageHint').textContent = 'ftp://' + LAN_IP + ':2121' + ftpPath;
      }
    } catch (_) {}
  }

  async function setEngineMode(mode) {
    try {
      const r = await fetch('/api/tuning', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ engine_mode: mode })
      });
      const d = await r.json().catch(() => ({ ok: r.ok, message: r.statusText }));
      setMsg('mode', d.message || (d.ok ? T('msg_saved') : 'Error'), !d.ok);
      if (d.ok) updateModeButtons(mode);
      pollModels();
    } catch (e) {
      setMsg('mode', T('msg_conn_err') + e.message, true);
    }
  }
  document.getElementById('btnModeHaru').addEventListener('click', () => setEngineMode('haru'));
  document.getElementById('btnModeCascade').addEventListener('click', () => setEngineMode('cascade'));

  document.getElementById('btnSaveLang').addEventListener('click', () => {
    const sel = document.getElementById('langSelect');
    if (sel && sel.value) apiPost('/api/models/language', { language: sel.value }, 'lang');
  });

  document.querySelectorAll('[data-dl-slot]').forEach(btn => {
    btn.addEventListener('click', () => {
      const slot = btn.dataset.dlSlot;
      const quant = btn.dataset.dlQuant || 'q8_0';
      apiPost('/api/models/download', { slot, quant }, slot);
    });
  });

  ['haru','asr','llm','tts'].forEach(slot => {
    const cap = slot.charAt(0).toUpperCase() + slot.slice(1);
    const bc = document.getElementById('btn' + cap + 'Cancel');
    if (bc) bc.addEventListener('click', () => apiPost('/api/models/cancel', { slot }, slot));
    const bp = document.getElementById('btn' + cap + 'Path');
    if (bp) bp.addEventListener('click', () => {
      const v = document.getElementById(slot + 'PathIn').value.trim();
      apiPost('/api/models/path', { slot, path: v }, slot);
    });
  });

  document.getElementById('btnScanGguf').addEventListener('click', async () => {
    const list = document.getElementById('scanList');
    list.innerHTML = '<div class="step-desc"></div>';
    list.firstChild.textContent = T('scanning');
    try {
      const r = await fetch('/api/models/scan', { cache: 'no-store' });
      const d = await r.json();
      list.innerHTML = '';
      if (!d.files || !d.files.length) {
        list.innerHTML = '<div class="step-desc"></div>';
        list.firstChild.textContent = T('scan_none');
        return;
      }
      d.files.forEach(f => {
        const item = document.createElement('div');
        item.className = 'scan-item';
        const nm = document.createElement('div');
        nm.className = 'scan-name';
        nm.textContent = f.name + ' (' + (f.size_mb || 0).toFixed(0) + ' MB)';
        const pt = document.createElement('div');
        pt.className = 'scan-path';
        pt.textContent = f.ps5_path || f.path;
        const row = document.createElement('div');
        row.className = 'preset-grid';
        const mkBtn = (slot, lbl, cls) => {
          const b = document.createElement('button');
          b.type = 'button'; b.className = 'btn btn-sm ' + cls;
          b.textContent = lbl;
          b.addEventListener('click', () => apiPost('/api/models/path', { slot, path: f.path }, slot));
          return b;
        };
        if (f.name && f.name.toLowerCase().endsWith('.onnx')) {
          row.appendChild(mkBtn('tts', T('set_as_tts'), 'btn-blue'));
        } else {
          row.appendChild(mkBtn('haru', T('set_as_haru'), f.slot === 'haru' ? 'btn-blue' : 'btn-ghost'));
          row.appendChild(mkBtn('asr', T('set_as_asr'), f.slot === 'asr' ? 'btn-blue' : 'btn-ghost'));
          row.appendChild(mkBtn('llm', T('set_as_llm'), f.slot === 'llm' ? 'btn-blue' : 'btn-ghost'));
          row.appendChild(mkBtn('tts', T('set_as_tts'), f.slot === 'tts' ? 'btn-blue' : 'btn-ghost'));
        }
        item.appendChild(nm); item.appendChild(pt); item.appendChild(row);
        list.appendChild(item);
      });
    } catch (e) {
      list.innerHTML = '<div class="step-desc"></div>';
      list.firstChild.textContent = T('msg_conn_err') + e.message;
    }
  });

  pollModels();
  setInterval(pollModels, 1500);

  // Live probe: detects automatically the moment iPhone/Android trusts the PS5 HTTPS cert!
  const readyCard = document.getElementById('readyCard');
  async function checkHttpsReady() {
    if (TLS_PORT <= 0) return;
    try {
      const r = await fetch("https://" + location.hostname + ":" + TLS_PORT + "/api/status", {
        mode: 'cors',
        cache: 'no-store'
      });
      if (r.ok) {
        readyCard.classList.add('show');
      }
    } catch (_) {}
  }
  checkHttpsReady();
  setInterval(checkHttpsReady, 2200);
})();
</script>
)PS5SETUP";

inline const char* kSetupPart5 = R"PS5SETUP(<script>
(() => {
  const $ = id => document.getElementById(id);
  const TLS_PORT = __PS5BUDDY_TLS_PORT__;
  const I18N = window.PS5_I18N || { t: k => k, onChange: () => {} };
  const T = (k, v) => I18N.t(k, v);
  let lastTuning = null;

  function setTuneMsg(text, isErr) {
    const errEl = $('tuneErr'), msgEl = $('tuneMsg');
    if (isErr) {
      errEl.textContent = text; errEl.classList.toggle('show', !!text);
      msgEl.classList.remove('show');
    } else {
      msgEl.textContent = text; msgEl.classList.toggle('show', !!text);
      if (text) errEl.classList.remove('show');
    }
  }

  function updateLabels() {
    $('valEop').textContent = Number($('inEop').value).toFixed(2);
    const ms = parseInt($('inMaxSec').value, 10) || 600;
    const vramMb = Math.round((ms / 60) * 29);
    $('valMaxSec').textContent = Math.round(ms / 60) + ' min (' + ms + ' s · ~' + vramMb + ' MB)';
    $('valVad').textContent = Number($('inVad').value).toFixed(3);
    $('valBarge').textContent = Number($('inBarge').value).toFixed(1) + '×';
    $('valAgc').textContent = Number($('inAgc').value).toFixed(2) + '×';
    $('valGuid').textContent = Number($('inGuid').value).toFixed(2);
    $('valTemp').textContent = Number($('inTemp').value).toFixed(2);
    $('valTopK').textContent = $('inTopK').value;
    $('valTopP').textContent = Number($('inTopP').value).toFixed(2);
    if ($('inTtsSpd')) $('valTtsSpd').textContent = Number($('inTtsSpd').value).toFixed(2) + '×';
    if ($('inLlmTok')) $('valLlmTok').textContent = $('inLlmTok').value;
    const lw = $('autoCardWarn');
    if (lw) lw.style.display = ($('inTuneLang').value === 'auto') ? 'block' : 'none';
  }

  ['inEop','inMaxSec','inVad','inBarge','inAgc','inGuid','inTemp','inTopK','inTopP','inTuneLang','inTtsSpd','inLlmTok']
    .forEach(id => { const el = $(id); if (el) el.addEventListener('input', updateLabels); });

  function applyTuningToForm(t) {
    if (!t) return;
    const sel = $('inTuneLang');
    if (sel && t.supported_languages && sel.options.length === 0) {
      t.supported_languages.forEach(opt => {
        const o = document.createElement('option');
        o.value = opt.code; o.textContent = opt.label;
        sel.appendChild(o);
      });
    }
    if (sel && t.language) sel.value = t.language;
    $('inBotName').value = t.bot_name || 'Alex';
    $('inGender').value = t.bot_gender === 'female' ? 'female' : 'male';
    $('inOtherName').value = t.other_name || '';
    $('inRelation').value = t.relationship || '';
    $('inSituation').value = t.situation || '';
    $('inPersona').value = t.persona_prompt || '';
    $('inBackchannel').value = t.backchannel || 'low';
    $('inSpeakFirst').checked = !!t.speak_first;
    $('inEop').value = (typeof t.eop_bias === 'number') ? t.eop_bias : 0.0;
    $('inMaxSec').value = t.max_seconds || 600;
    $('inIdleReset').value = String(t.idle_reset_seconds || 0);
    $('inGate').checked = (t.gate_silence_when_idle !== false);
    $('inVad').value = t.vad_energy_threshold || 0.015;
    $('inBarge').value = t.vad_barge_in_multiplier || 2.5;
    $('inAgc').value = t.mic_agc_max_gain || 2.5;
    $('inSeed').value = (typeof t.seed === 'number') ? t.seed : 42;
    $('inGuid').value = t.guidance_scale || 1.70;
    $('inTemp').value = (typeof t.temperature === 'number') ? t.temperature : 0.60;
    $('inTopK').value = (typeof t.top_k === 'number') ? t.top_k : 25;
    $('inTopP').value = t.top_p || 0.92;
    if ($('inTtsVoice') && t.tts_voice) $('inTtsVoice').value = t.tts_voice;
    if ($('inTtsSpd')) $('inTtsSpd').value = t.tts_speed || 1.0;
    if ($('inLlmTok')) $('inLlmTok').value = t.llm_max_tokens || 160;
    if ($('inLlmCtx') && t.llm_ctx_size) $('inLlmCtx').value = String(t.llm_ctx_size);

    lastTuning = t;
    const vb = $('voiceBadge'), vl = $('voicePathLbl');
    if (t.voice_active && t.voice_path) {
      vb.className = 'badge ok';
      vb.textContent = T('v_locked', { kb: t.voice_kb || 0 });
      vl.textContent = T('v_pfx') + t.voice_path;
      $('inVoicePath').value = t.voice_path;
    } else {
      vb.className = 'badge miss';
      vb.textContent = T('v_default');
      vl.textContent = T('v_none');
    }
    updateLabels();
  }
  I18N.onChange(() => { if (lastTuning) applyTuningToForm(lastTuning); });

  async function loadTuning() {
    try {
      const r = await fetch('/api/tuning', { cache: 'no-store' });
      if (r.ok) applyTuningToForm(await r.json());
    } catch (_) {}
  }

  async function postTuning(payload) {
    try {
      const r = await fetch('/api/tuning', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(payload)
      });
      const d = await r.json().catch(() => ({ ok: r.ok, message: r.statusText }));
      setTuneMsg(d.message || (d.ok ? T('msg_saved') : 'Error'), !d.ok);
      if (d.tuning) applyTuningToForm(d.tuning);
    } catch (e) {
      setTuneMsg(T('msg_conn_err') + e.message, true);
    }
  }

  $('btnSaveTuning').addEventListener('click', () => {
    postTuning({
      language: $('inTuneLang').value,
      bot_name: $('inBotName').value.trim() || 'Alex',
      bot_gender: $('inGender').value,
      other_name: $('inOtherName').value.trim(),
      relationship: $('inRelation').value.trim(),
      situation: $('inSituation').value.trim(),
      persona_prompt: $('inPersona').value.trim(),
      backchannel: $('inBackchannel').value,
      speak_first: $('inSpeakFirst').checked,
      eop_bias: parseFloat($('inEop').value),
      max_seconds: parseInt($('inMaxSec').value, 10),
      idle_reset_seconds: parseInt($('inIdleReset').value, 10),
      gate_silence_when_idle: $('inGate').checked,
      vad_energy_threshold: parseFloat($('inVad').value),
      vad_barge_in_multiplier: parseFloat($('inBarge').value),
      mic_agc_max_gain: parseFloat($('inAgc').value),
      seed: parseInt($('inSeed').value, 10),
      guidance_scale: parseFloat($('inGuid').value),
      temperature: parseFloat($('inTemp').value),
      top_k: parseInt($('inTopK').value, 10),
      top_p: parseFloat($('inTopP').value),
      tts_voice: $('inTtsVoice') ? $('inTtsVoice').value : 'ryan',
      tts_speed: $('inTtsSpd') ? parseFloat($('inTtsSpd').value) : 1.0,
      llm_max_tokens: $('inLlmTok') ? parseInt($('inLlmTok').value, 10) : 160,
      llm_ctx_size: $('inLlmCtx') ? parseInt($('inLlmCtx').value, 10) : 4096
    });
  });

  const presetBtns = document.querySelectorAll('[data-preset]');
  presetBtns.forEach(btn => {
    btn.addEventListener('click', () => {
      presetBtns.forEach(b => b.classList.remove('picked'));
      btn.classList.add('picked');
      postTuning({ preset: btn.dataset.preset });
    });
  });
  $('btnDefaultTuning').addEventListener('click', () => {
    presetBtns.forEach(b => b.classList.remove('picked'));
    postTuning({ preset: 'default' });
  });
  $('btnRandSeed').addEventListener('click', () => {
    $('inSeed').value = String(Math.floor(Math.random() * 999999) + 1);
  });
  $('btnResetSession').addEventListener('click', async () => {
    try {
      const r = await fetch('/api/tuning/reset', { method: 'POST' });
      const d = await r.json().catch(() => ({ ok: r.ok }));
      setTuneMsg(d.message || T('msg_reset_ok'), !d.ok);
    } catch (e) { setTuneMsg(T('msg_conn_err') + e.message, true); }
  });

  async function uploadVoiceBlob(blob) {
    try {
      setTuneMsg(T('msg_wav_up'), false);
      const r = await fetch('/api/tuning/voice', {
        method: 'POST',
        headers: { 'Content-Type': 'audio/wav' },
        body: blob
      });
      const d = await r.json().catch(() => ({ ok: r.ok, message: r.statusText }));
      setTuneMsg(d.message || (d.ok ? T('msg_saved') : 'Error'), !d.ok);
      if (d.tuning) applyTuningToForm(d.tuning);
    } catch (e) { setTuneMsg(T('msg_conn_err') + e.message, true); }
  }

  $('btnSetVoicePath').addEventListener('click', async () => {
    try {
      const r = await fetch('/api/tuning/voice', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ path: $('inVoicePath').value.trim() })
      });
      const d = await r.json().catch(() => ({ ok: r.ok, message: r.statusText }));
      setTuneMsg(d.message || T('msg_saved'), !d.ok);
      if (d.tuning) applyTuningToForm(d.tuning);
    } catch (e) { setTuneMsg(T('msg_conn_err') + e.message, true); }
  });
  $('btnClearVoice').addEventListener('click', async () => {
    try {
      const r = await fetch('/api/tuning/voice', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ clear: true })
      });
      const d = await r.json().catch(() => ({ ok: r.ok, message: r.statusText }));
      setTuneMsg(d.message || T('msg_saved'), !d.ok);
      if (d.tuning) applyTuningToForm(d.tuning);
      $('inVoicePath').value = '';
    } catch (e) { setTuneMsg(T('msg_conn_err') + e.message, true); }
  });
  $('btnUploadWav').addEventListener('click', () => $('wavFileIn').click());
  $('wavFileIn').addEventListener('change', ev => {
    const f = ev.target.files && ev.target.files[0];
    if (f) uploadVoiceBlob(f);
    ev.target.value = '';
  });

  // In-browser 6-second 24 kHz mono PCM16 WAV voice sample recorder
  function encodeWav24k(chunks, srcRate) {
    let total = 0; chunks.forEach(c => total += c.length);
    const merged = new Float32Array(total);
    let off = 0; chunks.forEach(c => { merged.set(c, off); off += c.length; });
    const ratio = srcRate / 24000;
    const outLen = Math.max(1, Math.floor(total / ratio));
    const buf = new ArrayBuffer(44 + outLen * 2);
    const v = new DataView(buf);
    const ws = (o, s) => { for (let i = 0; i < s.length; i++) v.setUint8(o + i, s.charCodeAt(i)); };
    ws(0,'RIFF'); v.setUint32(4, 36 + outLen * 2, true); ws(8,'WAVE'); ws(12,'fmt ');
    v.setUint32(16, 16, true); v.setUint16(20, 1, true); v.setUint16(22, 1, true);
    v.setUint32(24, 24000, true); v.setUint32(28, 48000, true); v.setUint16(32, 2, true); v.setUint16(34, 16, true);
    ws(36,'data'); v.setUint32(40, outLen * 2, true);
    for (let i = 0; i < outLen; i++) {
      const s = Math.max(-1, Math.min(1, merged[Math.min(total - 1, Math.floor(i * ratio))]));
      v.setInt16(44 + i * 2, s < 0 ? s * 32768 : s * 32767, true);
    }
    return new Blob([buf], { type: 'audio/wav' });
  }

  let recState = null;
  $('btnRecVoice').addEventListener('click', async () => {
    const btn = $('btnRecVoice');
    if (recState) { recState.stopNow(); return; }
    if (!navigator.mediaDevices || !navigator.mediaDevices.getUserMedia) {
      setTuneMsg(T('msg_rec_https', { port: TLS_PORT || 8443 }), true);
      return;
    }
    try {
      const stream = await navigator.mediaDevices.getUserMedia({ audio: { channelCount: 1, noiseSuppression: true } });
      const AC = window.AudioContext || window.webkitAudioContext;
      const ctx = new AC();
      const src = ctx.createMediaStreamSource(stream);
      const proc = ctx.createScriptProcessor(4096, 1, 1);
      const silent = ctx.createGain(); silent.gain.value = 0;
      const chunks = [];
      proc.onaudioprocess = e => { chunks.push(new Float32Array(e.inputBuffer.getChannelData(0))); };
      src.connect(proc); proc.connect(silent); silent.connect(ctx.destination);

      let secLeft = 6;
      btn.className = 'btn btn-red btn-sm';
      btn.textContent = T('btn_rec_stop', { s: secLeft });
      setTuneMsg(T('msg_rec_talk'), false);

      const finish = () => {
        if (!recState) return;
        const st = recState; recState = null;
        clearInterval(st.iv); clearTimeout(st.to);
        try { proc.disconnect(); src.disconnect(); silent.disconnect(); } catch (_) {}
        stream.getTracks().forEach(t => t.stop());
        const sr = ctx.sampleRate;
        try { ctx.close(); } catch (_) {}
        btn.className = 'btn btn-blue btn-sm';
        btn.textContent = T('btn_rec');
        uploadVoiceBlob(encodeWav24k(chunks, sr));
      };
      const iv = setInterval(() => {
        secLeft = Math.max(0, secLeft - 1);
        btn.textContent = T('btn_rec_stop', { s: secLeft });
      }, 1000);
      const to = setTimeout(finish, 6200);
      recState = { stopNow: finish, iv, to };
    } catch (e) {
      setTuneMsg(T('err_denied') + ' (' + e.message + ')', true);
    }
  });

  loadTuning();
})();
</script>
</body>
</html>
)PS5SETUP";

inline std::string build_web_setup_html(const std::string& bot_name,
                                        const std::string& lan_ip,
                                        uint16_t tls_port,
                                        const std::string& setup_url,
                                        const std::string& qr_setup_svg,
                                        const std::string& qr_call_svg,
                                        const std::string& ui_lang = {}) {
    std::string html;
    html.reserve(60000);
    html += kSetupPart1;
    html += kSetupPart2;
    html += kSetupPart3;
    html += kSetupPart3a2;
    html += kSetupPart3b;
    html += kSetupPart3b2;
    html += kSetupPart3c;
    html += kSetupPart4;
    html += kSetupPart5;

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

    auto replace_all = [&](const std::string& tok, const std::string& val) {
        size_t pos = 0;
        while ((pos = html.find(tok, pos)) != std::string::npos) {
            html.replace(pos, tok.size(), val);
            pos += val.size();
        }
    };

    replace_all("__PS5BUDDY_BOT_NAME__", safe_bot);
    replace_all("__PS5BUDDY_LAN_IP__", lan_ip);
    replace_all("__PS5BUDDY_TLS_PORT__", std::to_string(tls_port));
    replace_all("__PS5BUDDY_SETUP_URL__", setup_url);
    replace_all("__PS5BUDDY_QR_SETUP_SVG__", qr_setup_svg);
    replace_all("__PS5BUDDY_QR_CALL_SVG__", qr_call_svg);
    replace_all("__PS5BUDDY_UI_LANG__", safe_lang);
    replace_all("__PS5BUDDY_UI_LANG_ATTR__", safe_lang.empty() ? "en" : safe_lang);
    return html;
}

} // namespace web_ui
} // namespace ps5buddy
