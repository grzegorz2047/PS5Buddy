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
<title>PS5Buddy — Konfiguracja telefonu</title>
<style>
:root{
  --bg:#070b14;--card:rgba(18,26,44,.86);--border:rgba(148,163,184,.18);
  --text:#f1f5f9;--muted:#94a3b8;--blue:#38bdf8;--indigo:#6366f1;
  --green:#22c55e;--amber:#f59e0b;
}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html,body{
  margin:0;padding:0;min-height:100%;
  background:radial-gradient(circle at 50% 0%,#172554 0%,#0b1120 45%,#050811 100%);
  color:var(--text);font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,Helvetica,Arial,sans-serif;
}
.wrap{
  max-width:520px;margin:0 auto;
  padding:calc(18px + env(safe-area-inset-top)) 16px calc(32px + env(safe-area-inset-bottom));
  display:flex;flex-direction:column;gap:14px;
}
.head{text-align:center;padding:4px 4px 2px}
.logo{
  display:inline-flex;align-items:center;gap:8px;padding:6px 14px;border-radius:999px;
  background:rgba(99,102,241,.16);border:1px solid rgba(129,140,248,.35);
  color:#c7d2fe;font-size:12px;font-weight:700;letter-spacing:.04em;margin-bottom:10px;
}
h1{margin:0;font-size:25px;font-weight:800;letter-spacing:-.02em}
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
  display:grid;grid-template-columns:1fr 1fr 1fr;gap:6px;padding:5px;border-radius:16px;
  background:rgba(15,23,42,.82);border:1px solid var(--border);
}
.tab{
  border:none;border-radius:12px;padding:10px 6px;font-size:13px;font-weight:700;
  background:transparent;color:var(--muted);cursor:pointer;transition:.18s;
}
.tab.active{background:linear-gradient(145deg,#4f46e5,#3b82f6);color:#fff;box-shadow:0 4px 14px rgba(59,130,246,.35)}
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
  font-size:12px;color:#e2e8f0;line-height:1.5;
}
.path strong{color:#7dd3fc}
.btn{
  display:flex;align-items:center;justify-content:center;gap:8px;width:100%;
  padding:14px 16px;border-radius:14px;border:none;font-size:15px;font-weight:800;
  text-decoration:none;cursor:pointer;transition:transform .12s,box-shadow .2s;
  margin-top:10px;
}
.btn:active{transform:scale(.97)}
.btn-blue{background:linear-gradient(145deg,#38bdf8,#2563eb);color:#fff;box-shadow:0 8px 22px rgba(37,99,235,.38)}
.btn-green{background:linear-gradient(145deg,#22c55e,#16a34a);color:#fff;box-shadow:0 8px 24px rgba(34,197,94,.38)}
.btn-ghost{background:rgba(30,41,59,.85);color:#e2e8f0;border:1px solid var(--border);margin-top:8px;font-size:13px;padding:10px 14px}
.warn-box{
  display:none;padding:12px 14px;border-radius:14px;font-size:13px;line-height:1.45;
  background:rgba(245,158,11,.15);border:1px solid rgba(245,158,11,.45);color:#fde68a;
}
.warn-box.show{display:block}
.qr-wrap{
  display:flex;flex-direction:column;align-items:center;text-align:center;gap:10px;
}
.qr-frame{
  width:236px;height:236px;padding:10px;border-radius:18px;background:#fff;
  box-shadow:0 14px 36px rgba(0,0,0,.45);display:flex;align-items:center;justify-content:center;
}
.qr-frame svg{width:100%;height:100%;display:block}
.url-box{
  font-family:ui-monospace,SFMono-Regular,Consolas,monospace;font-size:13px;
  padding:7px 12px;border-radius:10px;background:rgba(15,23,42,.9);
  border:1px solid var(--border);color:#93c5fd;word-break:break-all;
}
.qr-switch{display:flex;gap:8px;width:100%}
.qr-switch button{flex:1;margin-top:0;font-size:12px;padding:9px 8px}
.foot{text-align:center;font-size:12px;color:#64748b;line-height:1.5;padding-top:4px}
</style>
</head>
)PS5SETUP";

inline const char* kSetupPart2 = R"PS5SETUP(<body>
<div class="wrap">
  <div class="head">
    <div class="logo">🎮 PS5Buddy · __PS5BUDDY_BOT_NAME__</div>
    <h1>Podłącz swój telefon</h1>
    <p class="sub">Krótka jednorazowa konfiguracja, żeby dzwonić do <strong>__PS5BUDDY_BOT_NAME__</strong> prosto z przeglądarki w telefonie.</p>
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
    <button class="tab active" data-tab="ios" type="button">📱 iPhone</button>
    <button class="tab" data-tab="android" type="button">🤖 Android</button>
    <button class="tab" data-tab="qr" type="button">📷 Kod QR</button>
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

<script>
(() => {
  const TLS_PORT = __PS5BUDDY_TLS_PORT__;
  const SETUP_URL = "__PS5BUDDY_SETUP_URL__";
  const CALL_URL = TLS_PORT > 0
    ? ("https://" + location.hostname + ":" + TLS_PORT + "/")
    : (location.protocol + "//" + location.host + "/call");

  ['readyCallBtn', 'iosCallBtn', 'andCallBtn', 'qrDirectBtn'].forEach(id => {
    const el = document.getElementById(id);
    if (el) el.href = CALL_URL;
  });

  const tabs = document.querySelectorAll('.tab');
  const panels = {
    ios: document.getElementById('panel-ios'),
    android: document.getElementById('panel-android'),
    qr: document.getElementById('panel-qr')
  };
  function selectTab(name) {
    tabs.forEach(t => t.classList.toggle('active', t.dataset.tab === name));
    Object.keys(panels).forEach(k => panels[k].classList.toggle('active', k === name));
  }
  tabs.forEach(t => t.addEventListener('click', () => selectTab(t.dataset.tab)));

  const ua = navigator.userAgent || '';
  const isIOS = /iPhone|iPad|iPod/i.test(ua) || (navigator.platform === 'MacIntel' && navigator.maxTouchPoints > 1);
  const isAndroid = /Android/i.test(ua);
  if (isIOS) {
    selectTab('ios');
    const isAltIosBrowser = /CriOS|FxiOS|EdgiOS|OPiOS|DuckDuckGo/i.test(ua);
    if (isAltIosBrowser) {
      document.getElementById('iosNotSafari').classList.add('show');
    }
  } else if (isAndroid) {
    selectTab('android');
  } else {
    selectTab('qr');
  }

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
    html.reserve(24000);
    html += kSetupPart1;
    html += kSetupPart2;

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
