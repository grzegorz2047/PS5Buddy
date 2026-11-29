param(
    [string]$Language = "pl",
    [string]$LlmModel = "auto",
    [string]$AsrModel = "qwen3-asr-1.7b:q5_k",
    [string]$AsrDevice = "auto",
    [string]$TtsVoice = "auto",
    [string]$InDevice = "DualSense",
    [string]$OutDevice = "Realtek",
    [int]$AsrPort = 8080,
    [int]$TtsPort = 8081,
    [int]$OllamaPort = 11434
)

$ErrorActionPreference = "Stop"

function Resolve-SpeechBinary {
    $cmd = Get-Command "speech" -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    $local = Join-Path $env:LOCALAPPDATA "Programs\speech.cpp\current\speech.exe"
    if (Test-Path $local) { return $local }
    return $null
}

function Wait-HttpOk {
    param([string]$Url, [int]$TimeoutSec = 180)
    $deadline = (Get-Date).AddSeconds($TimeoutSec)
    while ((Get-Date) -lt $deadline) {
        try {
            $resp = Invoke-WebRequest -Uri $Url -UseBasicParsing -TimeoutSec 2
            if ($resp.StatusCode -eq 200) { return $true }
        } catch {}
        Start-Sleep -Milliseconds 500
    }
    return $false
}

$asrProc = $null
$ttsProc = $null

try {
    $speechExe = Resolve-SpeechBinary
    if (-not $speechExe) {
        throw "Nie znaleziono speech.exe. Zainstaluj najpierw speech.cpp (run_haru_lan_server.bat -> opcja 1)."
    }

    # 1. Verify Ollama is reachable and pick installed LLM model
    Write-Host "[1/4] Sprawdzam serwer Ollama (http://127.0.0.1:${OllamaPort})..." -ForegroundColor Cyan
    $tags = $null
    try {
        $tags = Invoke-RestMethod -Uri "http://127.0.0.1:${OllamaPort}/api/tags" -TimeoutSec 3
    } catch {
        Write-Host "      Uruchamiam Ollama w tle..." -ForegroundColor Yellow
        Start-Process "ollama" -ArgumentList "serve" -WindowStyle Hidden -ErrorAction SilentlyContinue
        Start-Sleep -Seconds 2
        $tags = Invoke-RestMethod -Uri "http://127.0.0.1:${OllamaPort}/api/tags" -TimeoutSec 5
    }

    if ($LlmModel -eq "auto") {
        if ($tags.models -and $tags.models.Count -gt 0) {
            # Priority for Polish quality & intelligence on 6 GB VRAM: Bielik -> Qwen3 -> Gemma3 -> Qwen2.5 -> fallback
            $pref = $tags.models | Where-Object { $_.name -match 'bielik' } | Select-Object -First 1
            if (-not $pref) { $pref = $tags.models | Where-Object { $_.name -match 'qwen3' } | Select-Object -First 1 }
            if (-not $pref) { $pref = $tags.models | Where-Object { $_.name -match 'gemma3|qwen2\.5' } | Select-Object -First 1 }
            if ($pref) { $LlmModel = $pref.name }
            else {
                $LlmModel = $tags.models[0].name
                Write-Host "      [Wskazowka] Dla znacznie lepszego polskiego i inteligencji na 6 GB VRAM pobierz:" -ForegroundColor Yellow
                Write-Host "                  ollama pull SpeakLeash/bielik-4.5b-v3.0-instruct:Q8_0   (albo: ollama pull qwen3:4b)" -ForegroundColor Yellow
            }
        } else {
            throw "Ollama nie ma zadnego pobranego modelu. Uruchom np.: ollama pull SpeakLeash/bielik-4.5b-v3.0-instruct:Q8_0"
        }
    }
    Write-Host "      LLM Ollama: $LlmModel (RTX 3060) — rozgrzewam model w VRAM..." -ForegroundColor Green
    try {
        $warmBody = @{
            model = $LlmModel
            stream = $false
            keep_alive = "10m"
            messages = @(@{ role = "user"; content = "ok" })
            options = @{ num_ctx = 4096; num_predict = 1 }
        } | ConvertTo-Json -Depth 4
        Invoke-RestMethod -Uri "http://127.0.0.1:${OllamaPort}/api/chat" -Method Post -ContentType "application/json" -Body $warmBody -TimeoutSec 90 | Out-Null
        Write-Host "      Model $LlmModel gotowy i zaladowany w VRAM!" -ForegroundColor Green
    } catch {
        Write-Host "      Uwaga: wstepne ladowanie Ollama zajelo za duzo czasu; sprobuje podczas rozmowy." -ForegroundColor Yellow
    }

    if ($TtsVoice -eq "auto") {
        if ($Language -like "pl*") { $TtsVoice = "Paulina" }
        else { $TtsVoice = "Zira" }
    }

    if ($AsrDevice -eq "auto") {
        # If LLM is compact (~<=3.5 GB, e.g. qwen3:4b / gemma3:4b), run 1.4 GB ASR right on dGPU (Vulkan1) for <200ms latency!
        # Otherwise keep ASR on CPU (0 MB VRAM) so an 8B LLM has all 6 GB VRAM.
        $chosenAsrDev = "CPU"
        if ($LlmModel -match ':4b|:3b|:2b|:1\.5b') {
            $devLines = & $speechExe devices 2>$null
            foreach ($dl in $devLines) {
                if ($dl -match '^\s*(\S+)\s+gpu\s+(.+?),\s*([\d\.]+)\s*GB,\s*([\d\.]+)\s*GB\s*free') {
                    $chosenAsrDev = $matches[1]
                    break
                }
            }
        }
        $AsrDevice = $chosenAsrDev
    }

    # 2. Start speech.cpp ASR server (qwen3-asr-1.7b:q5_k = 1.41 GB)
    Write-Host "[2/4] Uruchamiam ASR ($AsrModel na $AsrDevice, port $AsrPort)..." -ForegroundColor Cyan
    $asrProc = Start-Process -FilePath $speechExe `
        -ArgumentList @("serve", $AsrModel, "--device", $AsrDevice, "--host", "0.0.0.0", "--port", "$AsrPort") `
        -PassThru -WindowStyle Minimized

    # 3. Start local Polish/English SAPI TTS HTTP bridge (0 MB VRAM!)
    Write-Host "[3/4] Uruchamiam lokalny serwer TTS (glos: $TtsVoice, port $TtsPort, 0 MB VRAM)..." -ForegroundColor Cyan
    $ttsScript = Join-Path $PSScriptRoot "tts_bridge_server.py"
    $ttsProc = Start-Process -FilePath "python" `
        -ArgumentList @($ttsScript, "--host", "0.0.0.0", "--port", "$TtsPort") `
        -PassThru -WindowStyle Minimized

    Write-Host "      Czekam na gotowosc ASR i TTS..." -ForegroundColor Gray
    if (-not (Wait-HttpOk -Url "http://127.0.0.1:${TtsPort}/health" -TimeoutSec 20)) {
        throw "Serwer TTS nie odpowiedzial na porcie $TtsPort."
    }
    if (-not (Wait-HttpOk -Url "http://127.0.0.1:${AsrPort}/health" -TimeoutSec 240)) {
        throw "Serwer ASR (speech.exe) nie odpowiedzial na porcie $AsrPort."
    }

    # 4. Launch PS5Buddy in cascade mode (auto-relink ps5buddy.exe if core lib was rebuilt while old window was open)
    $repoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
    $clientExe = Join-Path $repoRoot "build\Release\ps5buddy.exe"
    $coreLib   = Join-Path $repoRoot "build\Release\ps5buddy_core.lib"
    $cmakeExe  = "D:\VS\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    if ((Test-Path $coreLib) -and ((-not (Test-Path $clientExe)) -or ((Get-Item $coreLib).LastWriteTime -gt (Get-Item $clientExe).LastWriteTime))) {
        if (Test-Path $cmakeExe) {
            Write-Host "      Linkuje zaktualizowane ps5buddy.exe..." -ForegroundColor Cyan
            & $cmakeExe --build (Join-Path $repoRoot "build") --config Release --target ps5buddy | Out-Null
        }
    }
    if (-not (Test-Path $clientExe)) {
        throw "Nie znaleziono $clientExe. Zbuduj najpierw projekt CMake."
    }

    Write-Host ""
    Write-Host "[4/4] Wszystko gotowe! Uruchamiam PS5Buddy (tryb CASCADE, jezyk=$Language)..." -ForegroundColor Green
    Write-Host "      Mow naturalnie do mikrofonu DualSense (albo przelacz Mute na padzie)."
    Write-Host "      Klawisze: [m] wyciszenie, [s] statystyki RAM, [q] wyjscie."
    Write-Host ""

    & $clientExe `
        --mode cascade `
        --lang $Language `
        --asr-host 127.0.0.1 --asr-port $AsrPort `
        --llm-host 127.0.0.1 --llm-port $OllamaPort --llm-model $LlmModel `
        --tts-host 127.0.0.1 --tts-port $TtsPort --tts-voice $TtsVoice `
        --in-device $InDevice `
        --out-device $OutDevice `
        --verbose
} catch {
    Write-Host ""
    Write-Host "[PS5Buddy] Blad trybu cascade:" -ForegroundColor Red
    Write-Host $_.Exception.Message -ForegroundColor Red
} finally {
    if ($asrProc -and -not $asrProc.HasExited) {
        Stop-Process -Id $asrProc.Id -Force -ErrorAction SilentlyContinue
    }
    if ($ttsProc -and -not $ttsProc.HasExited) {
        Stop-Process -Id $ttsProc.Id -Force -ErrorAction SilentlyContinue
    }
    if ([Environment]::UserInteractive -and -not $env:PS5BUDDY_NO_PAUSE) {
        Write-Host ""
        Read-Host "Nacisnij Enter, aby zamknac okno"
    }
}
