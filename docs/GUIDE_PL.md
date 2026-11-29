# PS5Buddy — Poradnik użytkownika krok po kroku (Polski)

> 🇬🇧 Looking for the English guide? **[Click here: User Guide (English) (`GUIDE_EN.md`)](GUIDE_EN.md)** · **[← Wróć do README](../README.md)**

Cześć! Ten poradnik przeprowadzi Cię krok po kroku przez instalację i codzienne korzystanie z **PS5Buddy (`PPSA83602`)** na PlayStation 5 — prosto, bez żargonu i bez potrzeby korzystania z terminala.

---

## Czego potrzebujesz?

1. **Przerobione PlayStation 5** (z możliwością instalacji aplikacji homebrew przez ProsperoStore lub obraz `.ffpkg`).
2. **Smartfon (iPhone lub Android)** podłączony do **tej samej domowej sieci Wi-Fi**, co PS5.
3. **Ok. 6 GB wolnego miejsca na PS5** (dysk wewnętrzny `/data`, dodatkowy SSD M.2 `/mnt/ext1` lub pendrive USB `/mnt/usb0`) na pliki modeli AI.

> **Prywatność:** Cała rozmowa i rozpoznawanie mowy działają w 100% lokalnie na karcie graficznej Twojego PS5. Żadne nagrania głosu nie opuszczają Twojego domu.

---

## Krok 1: Zainstaluj PS5Buddy na PS5

1. Pobierz najnowszą paczkę **`PS5Buddy-PPSA83602-standalone`** z zakładki [GitHub Actions](https://github.com/grzegorz2047/PS5Buddy/actions/workflows/standalone-ps5-app.yml).
2. W środku znajdziesz dwa formaty — wybierz ten, który wolisz:
   - **`PPSA83602.zip`** — do instalacji bezpośrednio przez **ProsperoStore** (lub rozpakowania folderu aplikacji `PPSA83602`).
   - **`PPSA83602.ffpkg.zip`** — rozpakuj plik `PPSA83602.ffpkg` i zainstaluj jako obraz aplikacji UFS2.
3. Na ekranie głównym PS5 pojawi się nowy kafelek **PS5Buddy**. Nie musisz instalować osobno `prospero-win` — wszystko jest już w środku.

---

## Krok 2: Uruchom PS5Buddy i zeskanuj kod QR

1. Uruchom kafelek **PS5Buddy** na PS5.
   - Pierwsze uruchomienie trwa kilka sekund dłużej, ponieważ aplikacja sama tworzy swój katalog `/data/homebrew/PPSA83602/` oraz generuje prywatny certyfikat HTTPS pod aktualny adres IP Twojej konsoli.
2. Gdy na telewizorze pojawi się ekran PS5Buddy, zobaczysz po prawej stronie **kod QR** (oraz lokalny adres konsoli, np. `http://192.168.1.170:8765/`).
3. Skieruj **aparat w telefonie** na kod QR i otwórz stronę.
   - **Ważne na iPhonie:** otwórz link w przeglądarce **Safari** (nie w Chrome ani wbudowanym podglądzie aparatu) — Apple pozwala pobierać profile certyfikatów wyłącznie z Safari.

---

## Krok 3: Pobierz lub wskaż modele AI (`Haru-4B` i `Qwen3-ASR`)

Sama aplikacja jest lekka, bo nie zawiera wielogigabajtowych modeli AI. Na telefonie przejdź do zakładki **📦 Modele**, gdzie ustawisz oba modele:

- **`Haru-4B` (Wymagany):** główny model głosowy AI działający na żywo na GPU PS5.
- **`Qwen3-ASR-0.6B` (Opcjonalny, ale zalecany):** na bieżąco zamienia *Twój* głos na tekst widoczny na telewizorze i w telefonie (`Ty: ...`).

Dla **obu modeli** masz aż **trzy wygodne sposoby** instalacji:

### Sposób A — Pobieranie prosto z internetu na PS5 (Najprostszy!)
1. W karcie **🧠 Haru-4B** kliknij jeden przycisk:
   - **⬇️ Q8_0 (4.7 GB · Najlepszy)** — zalecany na PS5, działa ~3× szybciej niż w czasie rzeczywistym!
   - lub **⬇️ Q4_K (2.8 GB · Lżejszy)** — szybciej się pobiera i zajmuje mniej miejsca.
2. Opcjonalnie w karcie **🎙️ Qwen3-ASR-0.6B** kliknij **⬇️ Q8_0 (803 MB)** lub **⬇️ Q4_K (480 MB)**.
3. Na telefonie i telewizorze zobaczysz pasek postępu oraz prędkość pobierania w MB/s. Gdy pobieranie dobiegnie końca, PS5Buddy **automatycznie załaduje model** — bez restartu konsoli.

### Sposób B — Pobranie z własnego serwera FTP lub HTTP (`ftp://` / `https://`)
Jeśli trzymasz pliki `.gguf` na domowym serwerze NAS lub serwerze FTP na komputerze:
1. Wklej adres URL w polu tekstowym wybranego modelu, np.:
   - `ftp://192.168.1.10/modele/Haru-4B-Q8_0.gguf`
   - `ftp://login:haslo@192.168.1.10:21/Qwen3-ASR-0.6B-Q8_0.gguf`
   - `https://twoj-serwer.local/Haru-4B-Q8_0.gguf`
2. Kliknij **Ustaw** — konsola pobierze plik bezpośrednio na dysk i od razu go załaduje.

### Sposób C — Wgranie przez FTP z komputera albo użycie dysku USB / M.2
Jeśli wolisz przesłać pliki z komputera przez FTP (np. FileZilla / WinSCP na port `2121`) lub podłączyć pendrive USB:
1. Skopiuj `Haru-4B.gguf` i/lub `Qwen3-ASR-0.6B.gguf` do dowolnego z tych folderów:
   - `/data/ps5buddy/models/` *(zalecany wspólny folder)*
   - `/data/homebrew/PPSA83602/prefix/drive_c/PS5Buddy/`
   - `/mnt/usb0/ps5buddy/models/` *(pendrive USB)*
   - `/mnt/ext1/ps5buddy/models/` *(wewnętrzny dysk M.2 SSD)*
2. Na dole zakładki **📦 Modele** kliknij **🔍 Szukaj plików .gguf na PS5**, a następnie przy znalezionym pliku kliknij **Ustaw jako Haru-4B** lub **Ustaw jako ASR**.
3. Jeśli wrzuciłeś plik w zupełnie inne miejsce na dysku PS5 (np. `/data/moje_pliki/Haru.gguf`), wpisz po prostu jego pełną ścieżkę `/data/...` w pole tekstu i kliknij **Ustaw**.

> **Zapamiętywanie ustawień:** Wybrane ścieżki modeli oraz język zapisują się w `models.cfg` i **nie znikają** przy późniejszych aktualizacjach PS5Buddy.

---

## Krok 4: Ustaw język modelu AI

Na samej górze zakładki **📦 Modele** znajduje się sekcja **🌍 Język modelu (Haru-4B & ASR)**:

1. Rozwiń listę i wybierz dowolny język natywnie obsługiwany przez `Haru-4B`:
   - `Auto` (automatyczne wykrywanie)
   - `English (en)`, `Deutsch (de)`, `Español (es)`, `Français (fr)`, `Japanese (ja)`, `Korean (ko)`, `Português (pt)`, `Russian (ru)`, `Chinese (zh)`
2. Kliknij **Zastosuj**.
3. Język zmienia się **natychmiast na żywo** (aplikacja odświeża sesję rozmowy w ułamku sekundy, bez ponownego wczytywania modelu 4,7 GB) i zostaje zapamiętany po restarcie PS5.

---

## Krok 5: Jednorazowa konfiguracja telefonu (HTTPS dla mikrofonu)

Telefony wymagają szyfrowanego połączenia **HTTPS**, aby strona internetowa mogła korzystać z mikrofonu. PS5Buddy samo tworzy lokalny certyfikat — wystarczy go raz zatwierdzić:

### Na iPhonie / iPadzie (Safari)
1. Wybierz zakładkę **📱 iPhone** (upewnij się, że używasz przeglądarki **Safari**).
2. Kliknij **⬇️ Pobierz certyfikat dla iPhone** → stuknij **Pozwól** → **Zamknij**.
3. Otwórz aplikację **Ustawienia** w iPhonie i zrób 2 szybkie kroki:
   - **Krok 2a:** Na samej górze wejdź w **Pobrano profil** → **Zainstaluj** → wpisz kod ekranu → **Zainstaluj** → **Gotowe**.
   - **Krok 2b:** Wejdź w **Ogólne → To urządzenie → Zaufane certyfikaty** → włącz przełącznik przy **PS5Buddy Local CA** → **Dalej**.
4. Wróć do Safari! Na górze strony automatycznie pojawi się zielona ramka (**✅ Certyfikat działa!**) — kliknij **📞 Otwórz telefon i zadzwoń**.
   - *Wskazówka:* W Safari możesz kliknąć przycisk **Udostępnij → Do ekranu początkowego**, żeby mieć ikonę PS5Buddy jak zwykłą aplikację!

### Na Androidzie (Chrome)
1. Wybierz zakładkę **🤖 Android** i kliknij **📞 Otwórz telefon (HTTPS)**.
2. Gdy Chrome pokaże ekran ostrzeżenia o lokalnym certyfikacie PS5, kliknij **Zaawansowane** → **Przejdź do `<IP PS5>`**.
3. Zezwól przeglądarce na dostęp do mikrofonu — gotowe!

---

## Krok 6: Rozmowa jak przez telefon

Na ekranie telefonu (`https://<IP-PS5>:8443/`):
- **Zielona słuchawka:** Rozpoczyna rozmowę. Haru-4B otwiera świeżą sesję i od razu się wita.
- **Czerwona słuchawka:** Kończy połączenie.
- **Wycisz (Mikrofon):** Wycisza Twój mikrofon w trakcie rozmowy.
- **Dźwięk z TV:** Pozwala wybrać, czy głos Haru-4B słychać tylko w telefonie (prywatna rozmowa), czy **także** z głośników telewizora PS5.
- **Transkrypcja na żywo:** Tekst Twoich słów (`Ty:`) i odpowiedzi AI (`Haru-4B:`) pojawia się jednocześnie w telefonie i na ekranie telewizora!
- **Przyciski `🎛️ Strojenie`, `Modele` i `QR` w prawym górnym rogu:** Szybki powrót do dostrajania modelu, pobierania plików, zmiany języka lub kodów QR.
- **Przycisk `Reset` (obok napisów):** Jednym kliknięciem czyści pamięć bieżącej rozmowy i zaczyna ją od nowa bez przeładowywania modelu.

---

## Krok 7: Dostrajanie modelu (zakładka 🎛️ Strój / `/setup#tuning`)

Możesz w dowolnym momencie dostroić zachowanie Haru-4B na żywo z telefonu (ustawienia zapisują się trwale w `models.cfg`):

- **⚡ Szybkie profile (1 kliknięcie):** `🎯 Stabilny (Zalecany)`, `💬 Kumpel do gry`, `🤫 Cichy słuchacz` (nie przerywa) oraz `⚡ Żywiołowy`.
- **🛡️ Dłuższy kontekst i brak „mówienia do siebie”:**
  - **Długość pamięci rozmowy (`max_seconds`):** domyślnie **10 minut** (`600 s`, regulacja `1–30 min`), auto-reset po ciszy domyślnie **wyłączony**.
  - **Chęć zabierania głosu (`eop_bias`):** domyślnie `0.00` (oficjalne Haru-4B). Obniż (np. `-0.35`), jeśli model zbyt wcześnie się wtrąca; podnieś, jeśli chcesz szybszych odpowiedzi.
  - **Bramka ciszy i anty-echo (`Noise Gate` + `VAD` + `Barge-in` + `AGC`):** odcina szum pokoju i echo głośnika telefonu, dzięki czemu model nie odpowiada własnemu echu.
- **🎤 Blokada głosu (przeciw zmianie barwy głosu):**
  - Nagraj **6-sekundową próbkę głosu** prosto z telefonu (przez HTTPS), wgraj plik `.wav` albo wskaż `.wav` / `.voice.gguf` na PS5, a także ustaw **stały `Seed`** i wyższe **`Guidance CFG` (`1.70–1.90`)** — Haru-4B zakotwiczy się w jednej stabilnej barwie głosu.
- **🎭 Karta postaci i próbkowanie:** zmiana języka, imienia AI, płci głosu, Twojego imienia, relacji, sytuacji, opisu osobowości oraz temperatury / Top-K / Top-P.
- **🌐 Język interfejsu aplikacji:** PS5Buddy automatycznie wykrywa język systemowy Twojej konsoli PS5 (`EN`, `PL`, `DE`, `ES`, `FR`, `IT`, `PT`, `RU`, `JA`, `KO`, `ZH`) dla ekranu TV HUD oraz interfejsu telefonu (możesz go też ręcznie zmienić selektorem `🌐 Auto (PS5)` na górze strony).

> **Alternatywa bez telefonu:** Możesz też mówić bezpośrednio do mikrofonu w padzie DualSense na PS5 (wysyłając na konsolę `ps5_mic_bridge.elf` na port `9021`) albo przekazać mikrofon z PC komendą `ps5buddy.exe --mode forward --host <IP-PS5> --port 24001`.

---

## Rozwiązywanie problemów (FAQ)

- **Na iPhonie kliknięcie certyfikatu nic nie robi lub pojawia się błąd:** Otwórz stronę w **Safari** (nie w Chrome ani skanerze QR). Możesz użyć przycisku **Skopiuj adres strony** i wkleić go do Safari.
- **Zainstalowałem profil na iPhonie, ale zielony komunikat „Certyfikat działa!” się nie pojawia:** Sprawdź **Krok 2b** (*Ustawienia → Ogólne → To urządzenie → Zaufane certyfikaty → włącz PS5Buddy Local CA*). iOS wymaga włączenia obu przełączników.
- **Na górze widać ostrzeżenie o braku modelu `Haru-4B`:** Otwórz zakładkę **📦 Modele** i pobierz `Haru-4B` bezpośrednio na konsolę (**⬇️ Q8_0**) albo kliknij **🔍 Szukaj plików .gguf na PS5**, jeśli masz go już na dysku.
- **Router zmienił adres IP mojego PS5:** Zeskanuj nowy kod QR z telewizora. PS5Buddy zachowuje Twój dotychczasowy certyfikat główny (`PS5Buddy Local CA`) i samo podpisuje certyfikat pod nowe IP — **nie musisz ponownie instalować profilu na iPhonie**.
- **Czy aktualizacja aplikacji PS5Buddy skasuje moje modele?** Nie! Aktualizacja podmienia wyłącznie pliki programu (`ps5buddy.exe`, `speech.dll`, biblioteki OpenSSL) i nie rusza pobranych modeli `.gguf`, pliku `models.cfg` ani certyfikatów.
