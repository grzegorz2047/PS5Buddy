param(
    [string]$Model = "auto",
    [string]$Device = "auto",
    [string]$ListenHost = "0.0.0.0",
    [int]$Port = 8080,
    [int]$MaxSeconds = 90,
    [string]$SpeechBin = "speech"
)

$ErrorActionPreference = "Stop"

function Resolve-SpeechBinary {
    param([string]$Requested)

    $cmd = Get-Command $Requested -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }

    $candidates = @(
        (Join-Path $env:LOCALAPPDATA "Programs\speech.cpp\current\speech.exe"),
        (Join-Path $PSScriptRoot "..\tools\speech\speech.exe"),
        (Join-Path $PSScriptRoot "speech.exe")
    )
    foreach ($p in $candidates) {
        if (Test-Path $p) { return (Resolve-Path $p).Path }
    }
    return $null
}

function Select-BestDeviceAndModel {
    param(
        [string]$SpeechExe,
        [string]$RequestedDevice,
        [string]$RequestedModel
    )

    $chosenDevice = $RequestedDevice
    $chosenModel = $RequestedModel
    $freeGb = 0.0

    $lines = & $SpeechExe devices 2>$null
    $parsed = @()
    foreach ($line in $lines) {
        # Format: "Vulkan1    gpu   NVIDIA GeForce RTX 3060 Laptop GPU, 6.3 GB, 5.5 GB free"
        if ($line -match '^\s*(\S+)\s+(gpu|igpu|cpu)\s+(.+?),\s*([\d\.]+)\s*GB,\s*([\d\.]+)\s*GB\s*free') {
            $parsed += [PSCustomObject]@{
                Name   = $matches[1]
                Kind   = $matches[2]
                Desc   = $matches[3]
                Total  = [double]$matches[4]
                Free   = [double]$matches[5]
            }
        }
    }

    if ($chosenDevice -eq "auto" -and $parsed.Count -gt 0) {
        # Prefer dedicated discrete GPU ("gpu", e.g. RTX 3060) over integrated GPU ("igpu")
        $dgpu = $parsed | Where-Object { $_.Kind -eq "gpu" } | Sort-Object Free -Descending | Select-Object -First 1
        if ($dgpu) {
            $chosenDevice = $dgpu.Name
            $freeGb = $dgpu.Free
            Write-Host "[PS5Buddy] Wykryto dedykowane GPU: $($dgpu.Name) ($($dgpu.Desc), $($dgpu.Free) GB wolnego VRAM)" -ForegroundColor Cyan
        } else {
            $first = $parsed | Sort-Object Free -Descending | Select-Object -First 1
            $chosenDevice = $first.Name
            $freeGb = $first.Free
        }
    } elseif ($parsed.Count -gt 0) {
        $matched = $parsed | Where-Object { $_.Name -ieq $chosenDevice } | Select-Object -First 1
        if ($matched) { $freeGb = $matched.Free }
    }

    if ($chosenModel -eq "auto") {
        # Haru-4B GGUF sizes + ~0.55 GB runtime/DeltaNet headroom (with MaxSeconds=90):
        #   q4_k = 4.52 GB (may degrade coherence), q5_k = 5.05 GB (fits 6 GB VRAM), q6_k = 5.61 GB, q8_0 = 6.62 GB
        if ($freeGb -ge 7.6) {
            $chosenModel = "haru-4b:q8_0"
        } elseif ($freeGb -ge 6.3) {
            $chosenModel = "haru-4b:q6_k"
        } elseif ($freeGb -ge 5.4) {
            $chosenModel = "haru-4b:q5_k"
        } else {
            $chosenModel = "haru-4b:q4_k"
        }
    }

    return @{
        Device = $chosenDevice
        Model  = $chosenModel
        FreeGb = $freeGb
    }
}

try {
    $resolvedSpeech = Resolve-SpeechBinary -Requested $SpeechBin

    if (-not $resolvedSpeech) {
        Write-Host ""
        Write-Host "[PS5Buddy] Nie znaleziono binarki 'speech.exe' (nyosegawa/speech.cpp)." -ForegroundColor Yellow
        Write-Host "           Bez speech.cpp serwer Haru-4B nie moze wystartowac."
        Write-Host ""
        Write-Host "Wybierz, co chcesz zrobic:"
        Write-Host "  [1] Zainstaluj speech.cpp (Windows Vulkan) i uruchom serwer Haru-4B"
        Write-Host "  [2] Uruchom wbudowany mock-serwer (mock_haru_server.py) do szybkiego testu"
        Write-Host "  [Q] Wyjdz"
        Write-Host ""

        $choice = Read-Host "Twoj wybor (1 / 2 / Q)"
        if ($choice -eq "1") {
            Write-Host "[PS5Buddy] Pobieram i instaluje nyosegawa/speech.cpp..." -ForegroundColor Cyan
            Invoke-RestMethod "https://raw.githubusercontent.com/nyosegawa/speech.cpp/main/install.ps1" | Invoke-Expression
            $resolvedSpeech = Resolve-SpeechBinary -Requested $SpeechBin
            if (-not $resolvedSpeech) {
                throw "Instalacja zakonczona, ale nie znaleziono speech.exe. Otworz nowe okno terminala i sprobuj ponownie."
            }
        } elseif ($choice -eq "2") {
            $mockScript = Join-Path $PSScriptRoot "mock_haru_server.py"
            Write-Host "[PS5Buddy] Uruchamiam mock_haru_server.py na ws://${ListenHost}:${Port}/v1/dialogue ..." -ForegroundColor Cyan
            & python $mockScript --host $ListenHost --port $Port --mode echo
            exit $LASTEXITCODE
        } else {
            exit 0
        }
    }

    $sel = Select-BestDeviceAndModel -SpeechExe $resolvedSpeech -RequestedDevice $Device -RequestedModel $Model

    Write-Host "[PS5Buddy] Uruchamianie serwera Haru-4B przez speech.cpp..." -ForegroundColor Green
    Write-Host "           Binarka:     $resolvedSpeech"
    Write-Host "           Urzadzenie:  $($sel.Device)"
    Write-Host "           Model:       $($sel.Model)"
    Write-Host "           MaxSeconds:  $MaxSeconds"
    Write-Host "           Endpoint:    ws://${ListenHost}:${Port}/v1/dialogue"
    Write-Host ""
    Write-Host "Polacz klienta PS5Buddy poleceniem:"
    Write-Host "  .\build\Release\ps5buddy.exe --mode remote --host 127.0.0.1 --port $Port --lang en --verbose"
    Write-Host ""

    & $resolvedSpeech serve $sel.Model --device $sel.Device --host $ListenHost --port $Port --max-seconds $MaxSeconds
    if ($LASTEXITCODE -ne 0) {
        Write-Host ""
        Write-Host "[PS5Buddy] speech.exe zakonczyl prace z kodem $LASTEXITCODE." -ForegroundColor Red
        Write-Host "           Jesli zabraklo VRAM na GPU, sprobuj mniejszego limitu sesji albo CPU:" -ForegroundColor Yellow
        Write-Host "           .\scripts\run_haru_lan_server.ps1 -Model haru-4b:q4_k -Device $($sel.Device) -MaxSeconds 60" -ForegroundColor Yellow
    }
} catch {
    Write-Host ""
    Write-Host "[PS5Buddy] Blad uruchamiania serwera:" -ForegroundColor Red
    Write-Host $_.Exception.Message -ForegroundColor Red
} finally {
    if ([Environment]::UserInteractive -and -not $env:PS5BUDDY_NO_PAUSE) {
        Write-Host ""
        Read-Host "Nacisnij Enter, aby zamknac okno"
    }
}
