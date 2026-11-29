#pragma once

#include <cstdint>
#include <string>

namespace ps5buddy {
namespace web_ui {

// Split into <= 8 KB chunks to stay safely below MSVC's 16,380-byte literal limit (C2026).

inline const char* kSetupPart1 = R"PS5SETUP(<!DOCTYPE html>
<html lang="pl">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#070b14">
<title>PS5Buddy — Konfiguracja i Modele</title>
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
    <div class="logo">🎮 PS5Buddy · __PS5BUDDY_BOT_NAME__</div>
    <h1>Podłącz swój telefon</h1>
    <p class="sub">Jednorazowa konfiguracja połączenia HTTPS oraz zarządzanie modelami <strong>Haru-4B</strong> i <strong>Qwen3-ASR</strong> na PS5.</p>
  </div>

  <div class="warn-box" id="missingModelsBanner">
    <strong>⚠️ Brak modelu głosowego Haru-4B na PS5.</strong><br>
    Pobierz go bezpośrednio z internetu na konsolę, z serwera <code>ftp://</code> albo wskaż istniejący plik <code>.gguf</code> na dysku PS5.
    <button class="btn btn-amber btn-sm" id="btnGoModels" type="button" style="margin-top:8px">📦 Otwórz menedżer modeli</button>
  </div>

  <div class="ready-card" id="readyCard">
    <div class="ready-title">✅ Certyfikat działa! Możesz już dzwonić</div>
    <div class="ready-sub">Twoje urządzenie ufa połączeniu HTTPS z PS5.</div>
    <a class="btn btn-green" id="readyCallBtn" href="#">📞 Otwórz telefon i zadzwoń</a>
  </div>

  <div class="warn-box" id="iosNotSafari">
    <strong>Uwaga na iPhonie:</strong> otwórz tę stronę w <strong>Safari</strong> (nie w Chrome ani w skanerze), inaczej iPhone nie pozwoli pobrać profilu certyfikatu.
    <button class="btn btn-ghost" id="btnCopyUrl" type="button">📋 Skopiuj adres strony</button>
  </div>

  <div class="tabs" role="tablist">
    <button class="tab active" data-tab="ios" type="button">📱 iOS</button>
    <button class="tab" data-tab="android" type="button">🤖 Andr</button>
    <button class="tab" data-tab="models" type="button">📦 Modele<span class="tab-dot" id="modelsDot"></span></button>
    <button class="tab" data-tab="tuning" type="button">🎛️ Strój</button>
    <button class="tab" data-tab="qr" type="button">📷 QR</button>
  </div>

  <div class="card">
    <div class="panel active" id="panel-ios">
      <div class="step">
        <div class="num">1</div>
        <div class="step-body">
          <div class="step-title">Pobierz certyfikat PS5 (tylko raz)</div>
          <p class="step-desc">Kliknij przycisk poniżej w <strong>Safari</strong>, następnie wybierz <strong>Pozwól</strong> i <strong>Zamknij</strong>.</p>
          <a class="btn btn-blue" href="/ca.cer">⬇️ Pobierz certyfikat dla iPhone</a>
        </div>
      </div>

      <div class="step">
        <div class="num">2</div>
        <div class="step-body">
          <div class="step-title">Zatwierdź w Ustawieniach iPhone'a</div>
          <p class="step-desc">Wykonaj te 2 kliknięcia w aplikacji <strong>Ustawienia</strong>:</p>
          <div class="path">
            <strong>2a.</strong> Ustawienia → <strong>Pobrano profil</strong> → <strong>Zainstaluj</strong> (wpisz kod ekranu)
          </div>
          <div class="path">
            <strong>2b.</strong> Ustawienia → Ogólne → To urządzenie → <strong>Zaufane certyfikaty</strong> → włącz <strong>PS5Buddy Local CA</strong>
          </div>
        </div>
      </div>

      <div class="step">
        <div class="num ok">3</div>
        <div class="step-body">
          <div class="step-title">Zadzwoń do __PS5BUDDY_BOT_NAME__</div>
          <p class="step-desc">Wróć do Safari i kliknij przycisk poniżej — możesz potem dodać stronę do ekranu głównego jak zwykłą aplikację!</p>
          <a class="btn btn-green" id="iosCallBtn" href="#">📞 Otwórz telefon i zadzwoń</a>
        </div>
      </div>
    </div>

    <div class="panel" id="panel-android">
      <div class="step">
        <div class="num">1</div>
        <div class="step-body">
          <div class="step-title">Otwórz bezpieczny ekran telefonu</div>
          <p class="step-desc">Na Androidzie (Chrome) nie musisz instalować żadnego profilu. Po prostu kliknij zielony przycisk poniżej:</p>
          <a class="btn btn-green" id="andCallBtn" href="#">📞 Otwórz telefon (HTTPS)</a>
        </div>
      </div>

      <div class="step">
        <div class="num">2</div>
        <div class="step-body">
          <div class="step-title">Zaakceptuj lokalny ekran Chrome</div>
          <p class="step-desc">Gdy Chrome wyświetli informację o certyfikacie lokalnym PS5, kliknij:</p>
          <div class="path"><strong>Zaawansowane</strong> → <strong>Przejdź do __PS5BUDDY_LAN_IP__</strong></div>
        </div>
      </div>

      <div class="step">
        <div class="num ok">3</div>
        <div class="step-body">
          <div class="step-title">Kliknij zieloną słuchawkę i mów!</div>
          <p class="step-desc">Zezwól przeglądarce na mikrofon — możesz rozmawiać normalnie trzymając telefon przy uchu lub na głośniku.</p>
          <a class="btn btn-ghost" href="/ca.cer">Opcjonalnie: pobierz certyfikat CA (.cer)</a>
        </div>
      </div>
    </div>
)PS5SETUP";

inline const char* kSetupPart3 = R"PS5SETUP(
    <div class="panel" id="panel-models">
      <div class="m-card" id="card-lang">
        <div class="m-head">
          <div>
            <div class="m-title">🌍 Język modelu (Haru-4B &amp; ASR)</div>
            <div class="m-sub">Wybierz język rozmowy z dostępnych natywnych języków Haru-4B — zmiana działa od razu bez restartu PS5</div>
          </div>
          <span class="badge ok" id="langBadge">EN</span>
        </div>
        <div class="m-input-row">
          <select class="m-in" id="langSelect" style="font-family:inherit;font-size:13px"></select>
          <button class="btn btn-blue btn-sm" id="btnSaveLang" type="button" style="width:auto;padding:0 14px">Zastosuj</button>
        </div>
        <div class="m-err" id="langErr"></div>
        <div class="m-msg" id="langMsg"></div>
      </div>

      <div class="m-card" id="card-haru">
        <div class="m-head">
          <div>
            <div class="m-title">🧠 Haru-4B</div>
            <div class="m-sub">Główny model głosowy AI (wymagany, PS5 Vulkan GPU)</div>
          </div>
          <span class="badge miss" id="haruBadge">Sprawdzanie...</span>
        </div>
        <div class="url-box" id="haruPathLbl">Ścieżka: --</div>
        <div class="prog-wrap" id="haruProgWrap">
          <div class="prog-bar"><div class="prog-fill" id="haruProgFill"></div></div>
          <div class="prog-meta"><span id="haruProgTxt">0%</span><span id="haruProgSpd">0 MB/s</span></div>
          <button class="btn btn-red btn-sm" id="btnHaruCancel" type="button">✖ Anuluj pobieranie</button>
        </div>
        <div class="m-err" id="haruErr"></div>
        <div class="m-msg" id="haruMsg"></div>
        <div class="step-desc"><strong>1. Pobierz z internetu prosto na PS5 (HuggingFace):</strong></div>
        <div class="btn-row">
          <button class="btn btn-blue btn-sm" id="btnHaruQ8" type="button">⬇️ Q8_0 (4.7 GB · Najlepszy)</button>
          <button class="btn btn-ghost btn-sm" id="btnHaruQ4" type="button">⬇️ Q4_K (2.8 GB · Lżejszy)</button>
        </div>
        <div class="step-desc"><strong>2. Wskaż ścieżkę na PS5/FTP lub pobierz z <code>ftp://</code> / <code>https://</code>:</strong></div>
        <div class="m-input-row">
          <input class="m-in" id="haruPathIn" type="text" placeholder="/data/ps5buddy/models/Haru-4B.gguf lub ftp://...">
          <button class="btn btn-green btn-sm" id="btnHaruPath" type="button" style="width:auto;padding:0 14px">Ustaw</button>
        </div>
      </div>

      <div class="m-card" id="card-asr">
        <div class="m-head">
          <div>
            <div class="m-title">🎙️ Qwen3-ASR-0.6B</div>
            <div class="m-sub">Transkrypcja Twojego głosu „Ty:” na żywo (opcjonalny)</div>
          </div>
          <span class="badge miss" id="asrBadge">Sprawdzanie...</span>
        </div>
        <div class="url-box" id="asrPathLbl">Ścieżka: --</div>
        <div class="prog-wrap" id="asrProgWrap">
          <div class="prog-bar"><div class="prog-fill" id="asrProgFill"></div></div>
          <div class="prog-meta"><span id="asrProgTxt">0%</span><span id="asrProgSpd">0 MB/s</span></div>
          <button class="btn btn-red btn-sm" id="btnAsrCancel" type="button">✖ Anuluj pobieranie</button>
        </div>
        <div class="m-err" id="asrErr"></div>
        <div class="m-msg" id="asrMsg"></div>
        <div class="step-desc"><strong>1. Pobierz z internetu prosto na PS5 (HuggingFace):</strong></div>
        <div class="btn-row">
          <button class="btn btn-blue btn-sm" id="btnAsrQ8" type="button">⬇️ Q8_0 (803 MB · Zalecany)</button>
          <button class="btn btn-ghost btn-sm" id="btnAsrQ4" type="button">⬇️ Q4_K (480 MB · Lżejszy)</button>
        </div>
        <div class="step-desc"><strong>2. Wskaż ścieżkę na PS5/FTP lub pobierz z <code>ftp://</code> / <code>https://</code>:</strong></div>
        <div class="m-input-row">
          <input class="m-in" id="asrPathIn" type="text" placeholder="/data/ps5buddy/models/Qwen3-ASR-0.6B.gguf lub ftp://...">
          <button class="btn btn-green btn-sm" id="btnAsrPath" type="button" style="width:auto;padding:0 14px">Ustaw</button>
        </div>
      </div>

      <div class="m-card">
        <div class="m-head">
          <div class="m-title">📂 Wgrywasz przez FTP lub dysk USB?</div>
        </div>
        <p class="step-desc">
          Możesz wgrać pliki <code>.gguf</code> z komputera przez FTP (port <code>2121</code>) do folderu aplikacji lub wspólnego folderu modeli:
        </p>
        <div class="url-box" id="ftpStorageHint">ftp://__PS5BUDDY_LAN_IP__:2121/data/ps5buddy/models/</div>
        <p class="step-desc">
          Obsługiwane lokalizacje: <code>/data/ps5buddy/models/</code>, <code>/data/homebrew/PPSA83602/prefix/drive_c/PS5Buddy/</code>, <code>/mnt/ext1/</code>, <code>/mnt/usb0/</code>.
        </p>
        <button class="btn btn-ghost btn-sm" id="btnScanGguf" type="button">🔍 Szukaj plików .gguf na PS5</button>
        <div class="scan-list" id="scanList"></div>
      </div>
    </div>
)PS5SETUP";

inline const char* kSetupPart3b = R"PS5SETUP(
    <div class="panel" id="panel-tuning">
      <div class="m-card">
        <div class="m-head">
          <div>
            <div class="m-title">⚡ Szybkie profile strojenia</div>
            <div class="m-sub">Jedno kliknięcie ustawia optymalny balans głosu, kontekstu i anty-echa</div>
          </div>
        </div>
        <div class="preset-grid">
          <button class="btn btn-green btn-sm" data-preset="stable" type="button">🎯 Stabilny (Zalecany)</button>
          <button class="btn btn-blue btn-sm" data-preset="buddy" type="button">💬 Kumpel do gry</button>
          <button class="btn btn-ghost btn-sm" data-preset="listener" type="button">🤫 Cichy słuchacz</button>
          <button class="btn btn-ghost btn-sm" data-preset="lively" type="button">⚡ Żywiołowy</button>
        </div>
        <button class="btn btn-amber btn-sm" id="btnResetSession" type="button">🔄 Wyczyść kontekst (zacznij nową rozmowę)</button>
        <div class="m-err" id="tuneErr"></div>
        <div class="m-msg" id="tuneMsg"></div>
      </div>

      <div class="m-card">
        <div class="m-head">
          <div>
            <div class="m-title">🛡️ Kontekst i ochrona przed „mówieniem do siebie”</div>
            <div class="m-sub">Kontroluje pamięć rozmowy, wtrącenia AI oraz bramkę szumu / echa</div>
          </div>
        </div>

        <div class="f-grp">
          <div class="f-row"><span>Chęć zabierania głosu (EOP bias)</span><span class="f-val" id="valEop">0.00</span></div>
          <input class="rng" id="inEop" type="range" min="-2.0" max="2.0" step="0.05" value="0.0">
          <div class="f-hint">Niżej (-0.5..0.0) = AI nie gada samo do siebie i czeka aż skończysz; wyżej (+0.3..+0.9) = odpowiada szybciej.</div>
        </div>

        <div class="f-grp">
          <div class="f-row"><span>Wtrącenia „uh-huh / mhm” (Backchannel)</span></div>
          <select class="m-in" id="inBackchannel" style="font-family:inherit;font-size:13px">
            <option value="low">Rzadko (low — zalecane, mniej samogadania)</option>
            <option value="mid">Średnio (mid)</option>
            <option value="high">Często (high)</option>
          </select>
        </div>

        <div class="f-grp">
          <div class="f-row"><span>Długość pamięci rozmowy</span><span class="f-val" id="valMaxSec">10 min (600 s)</span></div>
          <input class="rng" id="inMaxSec" type="range" min="60" max="1800" step="60" value="600">
          <div class="f-hint">Ile czasu model trzyma pełny kontekst w VRAM (10 min ≈ 0.3 GB, 20 min ≈ 0.6 GB z 12 GB PS5).</div>
        </div>

        <div class="f-grp">
          <div class="f-row"><span>Auto-reset po długiej ciszy</span></div>
          <select class="m-in" id="inIdleReset" style="font-family:inherit;font-size:13px">
            <option value="0">Wyłączony — nie kasuj kontekstu (Zalecane)</option>
            <option value="60">Po 60 s ciszy</option>
            <option value="120">Po 2 min ciszy</option>
            <option value="300">Po 5 min ciszy</option>
            <option value="600">Po 10 min ciszy</option>
          </select>
        </div>

        <label class="chk-row">
          <div>
            <div style="font-size:13px;font-weight:700">Bramka ciszy i anty-echo (Noise Gate)</div>
            <div class="f-hint">Gdy nie mówisz, wysyła czystą ciszę zamiast szumu tła lub echa z głośnika telefonu.</div>
          </div>
          <input id="inGate" type="checkbox" checked>
        </label>

        <div class="f-grp">
          <div class="f-row"><span>Próg mikrofonu (VAD)</span><span class="f-val" id="valVad">0.015</span></div>
          <input class="rng" id="inVad" type="range" min="0.004" max="0.050" step="0.001" value="0.015">
          <div class="f-hint">Podnieś, jeśli AI reaguje na dźwięk z TV, wentylator albo szum pokoju.</div>
        </div>

        <div class="f-grp">
          <div class="f-row"><span>Blokada echa gdy AI mówi (Barge-in)</span><span class="f-val" id="valBarge">2.5×</span></div>
          <input class="rng" id="inBarge" type="range" min="1.0" max="4.0" step="0.1" value="2.5">
          <div class="f-hint">Wyżej (2.5–3.5×) = AI nie słyszy własnego głosu z głośnika telefonu i nie odpowiada samo sobie.</div>
        </div>

        <div class="f-grp">
          <div class="f-row"><span>Maks. wzmocnienie mikrofonu (AGC)</span><span class="f-val" id="valAgc">2.5×</span></div>
          <input class="rng" id="inAgc" type="range" min="1.0" max="6.5" step="0.25" value="2.5">
          <div class="f-hint">Niżej (1.5–2.5×) zapobiega podbijaniu cichych szumów tła do poziomu mowy.</div>
        </div>
      </div>

      <div class="m-card">
        <div class="m-head">
          <div>
            <div class="m-title">🎤 Blokada głosu (przeciw zmianie barwy)</div>
            <div class="m-sub">Próbka głosu + stały seed kotwiczą barwę Haru-4B, żeby głos nie przeskakiwał</div>
          </div>
          <span class="badge miss" id="voiceBadge">Domyślny</span>
        </div>
        <div class="url-box" id="voicePathLbl">Głos referencyjny: brak (domyślny głos modelu)</div>
        <div class="btn-row">
          <button class="btn btn-blue btn-sm" id="btnRecVoice" type="button">🎙️ Nagraj 6 s próbkę</button>
          <button class="btn btn-ghost btn-sm" id="btnUploadWav" type="button">📁 Wgraj .wav</button>
          <input id="wavFileIn" type="file" accept=".wav,audio/wav" style="display:none">
        </div>
        <div class="m-input-row">
          <input class="m-in" id="inVoicePath" type="text" placeholder="/data/ps5buddy/models/voice.wav lub .voice.gguf">
          <button class="btn btn-green btn-sm" id="btnSetVoicePath" type="button" style="width:auto;padding:0 12px">Ustaw</button>
          <button class="btn btn-red btn-sm" id="btnClearVoice" type="button" style="width:auto;padding:0 10px" title="Usuń blokadę głosu">✖</button>
        </div>
        <div class="f-grp">
          <div class="f-row"><span>Stały Seed głosu (-1 = losowy)</span></div>
          <div class="m-input-row">
            <input class="m-in" id="inSeed" type="number" step="1" min="-1" max="9007199254740991" value="42">
            <button class="btn btn-ghost btn-sm" id="btnRandSeed" type="button" style="width:auto;padding:0 12px">🎲 Losuj</button>
          </div>
        </div>
        <div class="f-grp">
          <div class="f-row"><span>Trzymanie barwy głosu (Guidance CFG)</span><span class="f-val" id="valGuid">1.70</span></div>
          <input class="rng" id="inGuid" type="range" min="1.0" max="2.0" step="0.05" value="1.70">
          <div class="f-hint">Wyżej (1.70–1.95) = głos dużo stabilniej trzyma jedną barwę i mniej dryfuje.</div>
        </div>
      </div>

      <div class="m-card">
        <div class="m-head">
          <div>
            <div class="m-title">🎭 Osobowość i karta postaci</div>
            <div class="m-sub">Określa język, imię, płeć i styl rozmowy (działa przy wybranym języku ≠ auto)</div>
          </div>
        </div>
        <div class="f-grp">
          <div class="f-row"><span>Język rozmowy</span></div>
          <select class="m-in" id="inTuneLang" style="font-family:inherit;font-size:13px"></select>
          <div class="f-hint" id="autoCardWarn" style="color:#fde68a;display:none">⚠️ W trybie „auto” Haru-4B pomija kartę postaci (imię, płeć, osobowość). Wybierz konkretny język (np. English), aby karta działała.</div>
        </div>
        <div class="grid2">
          <div class="f-grp">
            <div class="f-row"><span>Imię AI</span></div>
            <input class="m-in" id="inBotName" type="text" maxlength="64" placeholder="Alex">
          </div>
          <div class="f-grp">
            <div class="f-row"><span>Płeć głosu</span></div>
            <select class="m-in" id="inGender" style="font-family:inherit;font-size:13px">
              <option value="male">Męski (male)</option>
              <option value="female">Żeński (female)</option>
            </select>
          </div>
        </div>
        <div class="grid2">
          <div class="f-grp">
            <div class="f-row"><span>Twoje imię (opcj.)</span></div>
            <input class="m-in" id="inOtherName" type="text" maxlength="64" placeholder="np. Grzegorz">
          </div>
          <div class="f-grp">
            <div class="f-row"><span>Relacja (opcj.)</span></div>
            <input class="m-in" id="inRelation" type="text" maxlength="128" placeholder="np. Gaming friends">
          </div>
        </div>
        <div class="f-grp">
          <div class="f-row"><span>Sytuacja / kontekst</span></div>
          <input class="m-in" id="inSituation" type="text" maxlength="256">
        </div>
        <div class="f-grp">
          <div class="f-row"><span>Opis osobowości (Persona)</span></div>
          <textarea class="f-ta" id="inPersona" maxlength="360"></textarea>
        </div>
        <label class="chk-row">
          <div>
            <div style="font-size:13px;font-weight:700">AI zaczyna rozmowę jako pierwsze</div>
            <div class="f-hint">Gdy włączone, model przywita się sam po połączeniu.</div>
          </div>
          <input id="inSpeakFirst" type="checkbox">
        </label>
      </div>

      <div class="m-card">
        <div class="m-head">
          <div>
            <div class="m-title">🧪 Parametry próbkowania (Zaawansowane)</div>
            <div class="m-sub">Kontrolują kreatywność i spójność wypowiedzi</div>
          </div>
        </div>
        <div class="f-grp">
          <div class="f-row"><span>Temperatura</span><span class="f-val" id="valTemp">0.60</span></div>
          <input class="rng" id="inTemp" type="range" min="0.0" max="1.5" step="0.05" value="0.60">
          <div class="f-hint">Niżej (0.45–0.60) = bardziej logiczne, spójne odpowiedzi; wyżej (0.8+) = większa losowość.</div>
        </div>
        <div class="f-grp">
          <div class="f-row"><span>Top-K (0 = wszystkie tokeny)</span><span class="f-val" id="valTopK">25</span></div>
          <input class="rng" id="inTopK" type="range" min="0" max="100" step="1" value="25">
        </div>
        <div class="f-grp">
          <div class="f-row"><span>Top-P (Nucleus)</span><span class="f-val" id="valTopP">0.92</span></div>
          <input class="rng" id="inTopP" type="range" min="0.10" max="1.00" step="0.02" value="0.92">
        </div>
      </div>

      <button class="btn btn-green" id="btnSaveTuning" type="button" style="margin-top:0">💾 Zapisz i zastosuj na PS5</button>
      <div class="btn-row">
        <button class="btn btn-ghost btn-sm" id="btnDefaultTuning" type="button">↩️ Przywróć domyślne</button>
        <a class="btn btn-blue btn-sm" id="tuneCallBtn" href="#" style="text-align:center">📞 Wróć do rozmowy</a>
      </div>
    </div>
)PS5SETUP";

inline const char* kSetupPart3c = R"PS5SETUP(
    <div class="panel" id="panel-qr">
      <div class="qr-wrap">
        <div class="qr-frame" id="qrSetupBox">__PS5BUDDY_QR_SETUP_SVG__</div>
        <div class="qr-frame" id="qrCallBox" style="display:none">__PS5BUDDY_QR_CALL_SVG__</div>
        <div class="url-box" id="qrUrlLabel">__PS5BUDDY_SETUP_URL__</div>
        <p class="step-desc" id="qrCaption">Skieruj aparat w telefonie (w tej samej sieci Wi-Fi) na ten kod QR, aby otworzyć instrukcję krok po kroku.</p>
        <div class="qr-switch">
          <button class="btn btn-blue" id="btnQrSetup" type="button">QR: Pierwszy start</button>
          <button class="btn btn-ghost" id="btnQrCall" type="button">QR: Od razu telefon</button>
        </div>
        <a class="btn btn-green" id="qrDirectBtn" href="#">📞 Otwórz telefon na tym urządzeniu</a>
      </div>
    </div>
  </div>

  <div class="foot">
    PS5Buddy działa w 100% lokalnie w Twojej sieci Wi-Fi (PS5: <strong>__PS5BUDDY_LAN_IP__</strong>).<br>
    Żadne nagrania głosu nie opuszczają Twojego domu.
  </div>
</div>
)PS5SETUP";

inline const char* kSetupPart4 = R"PS5SETUP(<script>
(() => {
  const TLS_PORT = __PS5BUDDY_TLS_PORT__;
  const LAN_IP = "__PS5BUDDY_LAN_IP__";
  const SETUP_URL = "__PS5BUDDY_SETUP_URL__";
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
        copyBtn.textContent = '✅ Skopiowano! Wklej w Safari';
      } catch (_) {
        prompt('Skopiuj adres i wklej w Safari:', location.href);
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
    qrCaption.textContent = 'Skieruj aparat w telefonie (w tej samej sieci Wi-Fi) na ten kod QR, aby otworzyć instrukcję krok po kroku.';
    btnQrSetup.className = 'btn btn-blue'; btnQrCall.className = 'btn btn-ghost';
  });
  btnQrCall.addEventListener('click', () => {
    qrSetupBox.style.display = 'none'; qrCallBox.style.display = 'flex';
    qrUrlLabel.textContent = CALL_URL;
    qrCaption.textContent = 'Dla telefonu, który ma już zainstalowany certyfikat — otwiera od razu ekran dzwonienia HTTPS.';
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
        setMsg(slot, data.message || 'Błąd operacji', true);
      } else {
        setMsg(slot, data.message || 'Gotowe', false);
      }
      pollModels();
    } catch (e) {
      setMsg(slot, 'Błąd połączenia z PS5: ' + e.message, true);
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
      badge.textContent = '⏳ Pobieranie ' + Math.round(s.dl_pct || 0) + '%';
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
        badge.textContent = '✅ Załadowany (' + (s.size_mb || 0).toFixed(0) + ' MB)';
      } else if (s.installed) {
        badge.className = 'badge dl';
        badge.textContent = '📦 Na dysku (' + (s.size_mb || 0).toFixed(0) + ' MB)';
      } else {
        badge.className = 'badge miss';
        badge.textContent = '⚠️ Brak modelu';
      }
    }

    pathLbl.textContent = s.path ? ('Ścieżka: ' + s.path) : 'Ścieżka: nie znaleziono pliku .gguf';
    if (s.error && !s.downloading) {
      errEl.textContent = s.error;
      errEl.classList.add('show');
    }
    const dis = !!s.downloading;
    const pfx = slot === 'haru' ? 'btnHaru' : 'btnAsr';
    const b1 = document.getElementById(pfx + 'Q8');
    const b2 = document.getElementById(pfx + 'Q4');
    if (b1) b1.disabled = dis;
    if (b2) b2.disabled = dis;
  }

  async function pollModels() {
    try {
      const r = await fetch('/api/models', { cache: 'no-store' });
      if (!r.ok) return;
      const d = await r.json();
      renderSlot('haru', d.haru);
      renderSlot('asr', d.asr);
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
      const needHaru = d.haru && !d.haru.installed && !d.haru.downloading;
      document.getElementById('missingModelsBanner').classList.toggle('show', !!needHaru);
      document.getElementById('modelsDot').classList.toggle('show', !!(needHaru || (d.asr && !d.asr.installed)));
      if (d.storage_dir) {
        const ftpPath = d.storage_dir.startsWith('/') ? d.storage_dir : '/data/ps5buddy/models';
        document.getElementById('ftpStorageHint').textContent = 'ftp://' + LAN_IP + ':2121' + ftpPath;
      }
    } catch (_) {}
  }

  document.getElementById('btnSaveLang').addEventListener('click', () => {
    const sel = document.getElementById('langSelect');
    if (sel && sel.value) apiPost('/api/models/language', { language: sel.value }, 'lang');
  });

  document.getElementById('btnHaruQ8').addEventListener('click', () => apiPost('/api/models/download', { slot: 'haru', quant: 'q8_0' }, 'haru'));
  document.getElementById('btnHaruQ4').addEventListener('click', () => apiPost('/api/models/download', { slot: 'haru', quant: 'q4_k' }, 'haru'));
  document.getElementById('btnHaruCancel').addEventListener('click', () => apiPost('/api/models/cancel', { slot: 'haru' }, 'haru'));
  document.getElementById('btnHaruPath').addEventListener('click', () => {
    const v = document.getElementById('haruPathIn').value.trim();
    apiPost('/api/models/path', { slot: 'haru', path: v }, 'haru');
  });

  document.getElementById('btnAsrQ8').addEventListener('click', () => apiPost('/api/models/download', { slot: 'asr', quant: 'q8_0' }, 'asr'));
  document.getElementById('btnAsrQ4').addEventListener('click', () => apiPost('/api/models/download', { slot: 'asr', quant: 'q4_k' }, 'asr'));
  document.getElementById('btnAsrCancel').addEventListener('click', () => apiPost('/api/models/cancel', { slot: 'asr' }, 'asr'));
  document.getElementById('btnAsrPath').addEventListener('click', () => {
    const v = document.getElementById('asrPathIn').value.trim();
    apiPost('/api/models/path', { slot: 'asr', path: v }, 'asr');
  });

  document.getElementById('btnScanGguf').addEventListener('click', async () => {
    const list = document.getElementById('scanList');
    list.innerHTML = '<div class="step-desc">Skanowanie dysków PS5 (/data, /mnt/ext1, /mnt/usb0)...</div>';
    try {
      const r = await fetch('/api/models/scan', { cache: 'no-store' });
      const d = await r.json();
      list.innerHTML = '';
      if (!d.files || !d.files.length) {
        list.innerHTML = '<div class="step-desc">Nie znaleziono żadnych plików .gguf w domyślnych katalogach. Wpisz pełną ścieżkę powyżej lub pobierz model z internetu.</div>';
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
        row.className = 'btn-row';
        const bh = document.createElement('button');
        bh.type = 'button'; bh.className = 'btn btn-blue btn-sm';
        bh.textContent = 'Ustaw jako Haru-4B';
        bh.addEventListener('click', () => apiPost('/api/models/path', { slot: 'haru', path: f.path }, 'haru'));
        const ba = document.createElement('button');
        ba.type = 'button'; ba.className = 'btn btn-ghost btn-sm';
        ba.textContent = 'Ustaw jako ASR';
        ba.addEventListener('click', () => apiPost('/api/models/path', { slot: 'asr', path: f.path }, 'asr'));
        row.appendChild(bh); row.appendChild(ba);
        item.appendChild(nm); item.appendChild(pt); item.appendChild(row);
        list.appendChild(item);
      });
    } catch (e) {
      list.innerHTML = '<div class="step-desc">Błąd skanowania: ' + e.message + '</div>';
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
    const lw = $('autoCardWarn');
    if (lw) lw.style.display = ($('inTuneLang').value === 'auto') ? 'block' : 'none';
  }

  ['inEop','inMaxSec','inVad','inBarge','inAgc','inGuid','inTemp','inTopK','inTopP','inTuneLang']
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

    const vb = $('voiceBadge'), vl = $('voicePathLbl');
    if (t.voice_active && t.voice_path) {
      vb.className = 'badge ok';
      vb.textContent = '🔒 Zablokowany (' + (t.voice_kb || 0) + ' KB)';
      vl.textContent = 'Głos referencyjny: ' + t.voice_path;
      $('inVoicePath').value = t.voice_path;
    } else {
      vb.className = 'badge miss';
      vb.textContent = 'Domyślny';
      vl.textContent = 'Głos referencyjny: brak (domyślny głos Haru-4B)';
    }
    updateLabels();
  }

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
      setTuneMsg(d.message || (d.ok ? 'Zapisano!' : 'Błąd zapisu'), !d.ok);
      if (d.tuning) applyTuningToForm(d.tuning);
    } catch (e) {
      setTuneMsg('Błąd połączenia z PS5: ' + e.message, true);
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
      top_p: parseFloat($('inTopP').value)
    });
  });

  document.querySelectorAll('[data-preset]').forEach(btn => {
    btn.addEventListener('click', () => postTuning({ preset: btn.dataset.preset }));
  });
  $('btnDefaultTuning').addEventListener('click', () => postTuning({ preset: 'default' }));
  $('btnRandSeed').addEventListener('click', () => {
    $('inSeed').value = String(Math.floor(Math.random() * 999999) + 1);
  });
  $('btnResetSession').addEventListener('click', async () => {
    try {
      const r = await fetch('/api/tuning/reset', { method: 'POST' });
      const d = await r.json().catch(() => ({ ok: r.ok }));
      setTuneMsg(d.message || 'Zresetowano rozmowę.', !d.ok);
    } catch (e) { setTuneMsg('Błąd połączenia: ' + e.message, true); }
  });

  async function uploadVoiceBlob(blob) {
    try {
      setTuneMsg('Wysyłanie próbki głosu na PS5...', false);
      const r = await fetch('/api/tuning/voice', {
        method: 'POST',
        headers: { 'Content-Type': 'audio/wav' },
        body: blob
      });
      const d = await r.json().catch(() => ({ ok: r.ok, message: r.statusText }));
      setTuneMsg(d.message || (d.ok ? 'Zablokowano głos!' : 'Błąd próbki'), !d.ok);
      if (d.tuning) applyTuningToForm(d.tuning);
    } catch (e) { setTuneMsg('Błąd wysyłania WAV: ' + e.message, true); }
  }

  $('btnSetVoicePath').addEventListener('click', async () => {
    try {
      const r = await fetch('/api/tuning/voice', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ path: $('inVoicePath').value.trim() })
      });
      const d = await r.json().catch(() => ({ ok: r.ok, message: r.statusText }));
      setTuneMsg(d.message || 'Gotowe', !d.ok);
      if (d.tuning) applyTuningToForm(d.tuning);
    } catch (e) { setTuneMsg('Błąd: ' + e.message, true); }
  });
  $('btnClearVoice').addEventListener('click', async () => {
    try {
      const r = await fetch('/api/tuning/voice', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ clear: true })
      });
      const d = await r.json().catch(() => ({ ok: r.ok, message: r.statusText }));
      setTuneMsg(d.message || 'Usunięto blokadę głosu.', !d.ok);
      if (d.tuning) applyTuningToForm(d.tuning);
      $('inVoicePath').value = '';
    } catch (e) { setTuneMsg('Błąd: ' + e.message, true); }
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
      const httpsHint = TLS_PORT > 0 ? (' Otwórz stronę przez HTTPS (:' + TLS_PORT + '/setup#tuning) albo wgraj plik .wav.') : '';
      setTuneMsg('Nagrywanie z mikrofonu wymaga HTTPS.' + httpsHint, true);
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
      btn.textContent = '⏹ Nagrywanie (' + secLeft + ' s)...';
      setTuneMsg('Mów wyraźnie przez 4–6 s (próbka zablokuje barwę głosu Haru-4B)...', false);

      const finish = () => {
        if (!recState) return;
        const st = recState; recState = null;
        clearInterval(st.iv); clearTimeout(st.to);
        try { proc.disconnect(); src.disconnect(); silent.disconnect(); } catch (_) {}
        stream.getTracks().forEach(t => t.stop());
        const sr = ctx.sampleRate;
        try { ctx.close(); } catch (_) {}
        btn.className = 'btn btn-blue btn-sm';
        btn.textContent = '🎙️ Nagraj 6 s próbkę';
        uploadVoiceBlob(encodeWav24k(chunks, sr));
      };
      const iv = setInterval(() => {
        secLeft = Math.max(0, secLeft - 1);
        btn.textContent = '⏹ Nagrywanie (' + secLeft + ' s)...';
      }, 1000);
      const to = setTimeout(finish, 6200);
      recState = { stopNow: finish, iv, to };
    } catch (e) {
      setTuneMsg('Brak dostępu do mikrofonu: ' + e.message, true);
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
                                        const std::string& qr_call_svg) {
    std::string html;
    html.reserve(48000);
    html += kSetupPart1;
    html += kSetupPart2;
    html += kSetupPart3;
    html += kSetupPart3b;
    html += kSetupPart3c;
    html += kSetupPart4;
    html += kSetupPart5;

    std::string safe_bot;
    for (char c : bot_name) {
        if (c == '\\' || c == '"' || c == '<' || c == '>') continue;
        if (static_cast<unsigned char>(c) >= 0x20) safe_bot.push_back(c);
    }
    if (safe_bot.empty()) safe_bot = "Haru-4B";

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
    return html;
}

} // namespace web_ui
} // namespace ps5buddy
