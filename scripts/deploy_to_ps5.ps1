<#
.SYNOPSIS
    Stages and deploys PS5Buddy + speech.dll + Haru-4B GGUF directly to a PS5 running
    prospero-win / TrinityXSX (reusing D:\TrinityXSX\tools\ftp_put_tree.py).
.EXAMPLE
    # Stage only (no FTP upload yet):
    .\scripts\deploy_to_ps5.ps1 -Action Stage -Quant q8_0

    # Stage + upload bundle & profiles to PS5 over FTP (port 2121):
    .\scripts\deploy_to_ps5.ps1 -Action Deploy -Ps5Host 192.168.1.100 -Quant q8_0

    # Fetch PS5Buddy log from PS5 after launching the tile:
    .\scripts\deploy_to_ps5.ps1 -Action FetchLog -Ps5Host 192.168.1.100
#>
param(
    [ValidateSet("Stage", "Deploy", "DeployExeOnly", "FetchLog")]
    [string]$Action = "Stage",
    [string]$Ps5Host = $env:PS5_HOST,
    [int]$FtpPort = 2121,
    [ValidateSet("q8_0", "q6_k", "q5_k", "q4_k")]
    [string]$Quant = "q8_0",
    [string]$RemotePrefixRoot = "/data/prospero-win",
    [string]$TrinityRoot = "D:\TrinityXSX"
)

$ErrorActionPreference = "Stop"
$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$stageDir = Join-Path $repoRoot "dist\ps5-bundle"

function Find-HaruGguf([string]$q) {
    $modelsDir = Join-Path $env:LOCALAPPDATA "speech.cpp\models"
    $pattern = "*Haru-4B*$($q.ToUpper())*.gguf"
    if (Test-Path $modelsDir) {
        $hit = Get-ChildItem $modelsDir -Recurse -Filter $pattern -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($hit) { return $hit.FullName }
    }
    return $null
}

if ($Action -eq "FetchLog") {
    if (-not $Ps5Host) { throw "Podaj -Ps5Host <IP_PS5> lub ustaw zmienna PS5_HOST." }
    $logOut = Join-Path $repoRoot "dist\ps5buddy-console.log"
    New-Item -ItemType Directory -Force -Path (Split-Path $logOut -Parent) | Out-Null
    foreach ($name in @("ps5buddy.log", "ps5buddy-bench.log")) {
        $url = "ftp://${Ps5Host}:${FtpPort}${RemotePrefixRoot}/prefix/drive_c/PS5Buddy/$name"
        Write-Host "[PS5Buddy] Pobieram $url ..."
        & curl.exe -s --disable-epsv --connect-timeout 6 $url -o $logOut
        if ($LASTEXITCODE -eq 0 -and (Test-Path $logOut) -and (Get-Item $logOut).Length -gt 0) {
            Write-Host "=== $name ===" -ForegroundColor Green
            Get-Content $logOut
        }
    }
    # Also fetch latest prospero-win session log (captures Wine DLL loader + stdout/stderr)
    $nextStr = (& curl.exe -s --disable-epsv --connect-timeout 6 "ftp://${Ps5Host}:${FtpPort}${RemotePrefixRoot}/logs/next.txt").Trim()
    if ($nextStr -match '^\d+$') {
        $cur = ([int]$nextStr + 7) % 8
        $sessOut = Join-Path $repoRoot "dist\prospero-session-$cur.log"
        & curl.exe -s --disable-epsv --connect-timeout 6 "ftp://${Ps5Host}:${FtpPort}${RemotePrefixRoot}/logs/session-$cur.log" -o $sessOut
        if ($LASTEXITCODE -eq 0 -and (Test-Path $sessOut) -and (Get-Item $sessOut).Length -gt 0) {
            Write-Host "=== prospero-win session-$cur.log (last 60 lines) ===" -ForegroundColor Cyan
            Get-Content $sessOut | Select-Object -Last 60
        }
    }
    exit 0
}

$exePath = Join-Path $repoRoot "build\Release\ps5buddy.exe"
$dllPath = Join-Path $env:LOCALAPPDATA "Programs\speech.cpp\current\speech.dll"
if (-not (Test-Path $exePath)) { throw "Brak $exePath — zbuduj projekt CMake Release." }
if (-not (Test-Path $dllPath)) { throw "Brak $dllPath — zainstaluj speech.cpp 0.11.2+." }

$ggufPath = $null
if ($Action -ne "DeployExeOnly") {
    $ggufPath = Find-HaruGguf $Quant
    if (-not $ggufPath) {
        Write-Host "[PS5Buddy] Nie znaleziono Haru-4B ($Quant) w cache speech.cpp — pobieram przez speech pull haru-4b:$Quant ..." -ForegroundColor Yellow
        $speechExe = Join-Path $env:LOCALAPPDATA "Programs\speech.cpp\current\speech.exe"
        & $speechExe pull "haru-4b:$Quant"
        $ggufPath = Find-HaruGguf $Quant
        if (-not $ggufPath) { throw "Nie udalo sie znalezc pliku GGUF dla haru-4b:$Quant." }
    }
}

New-Item -ItemType Directory -Force -Path $stageDir | Out-Null
Copy-Item -Force $exePath (Join-Path $stageDir "ps5buddy.exe")
Copy-Item -Force $dllPath (Join-Path $stageDir "speech.dll")
$argsSrc = Join-Path $repoRoot "ps5\ps5buddy.args"
if (Test-Path $argsSrc) {
    Copy-Item -Force $argsSrc (Join-Path $stageDir "ps5buddy.args")
}

# Optional OpenSSL 3 runtime (Git MinGW builds have zero vcruntime140 deps) + LAN TLS cert for Browser Phone Call HTTPS/WSS
foreach ($sslDll in @("libssl-3-x64.dll", "libcrypto-3-x64.dll")) {
    $srcSsl = Join-Path "C:\Program Files\Git\mingw64\bin" $sslDll
    if (Test-Path $srcSsl) {
        Copy-Item -Force $srcSsl (Join-Path $stageDir $sslDll)
    }
}
$certScript = Join-Path $PSScriptRoot "generate_lan_cert.ps1"
if ((Test-Path $certScript) -and $Ps5Host -and (-not (Test-Path (Join-Path $stageDir "server.crt")))) {
    & $certScript -Ip $Ps5Host -OutDir $stageDir
}

if ($ggufPath) {
    $dstGguf = Join-Path $stageDir "Haru-4B.gguf"
    if (-not (Test-Path $dstGguf) -or (Get-Item $dstGguf).Length -ne (Get-Item $ggufPath).Length) {
        if (Test-Path $dstGguf) { Remove-Item -Force $dstGguf }
        try {
            New-Item -ItemType HardLink -Path $dstGguf -Target $ggufPath | Out-Null
            Write-Host "[PS5Buddy] Podlinkowano (NTFS HardLink, 0 MB extra) $(Split-Path $ggufPath -Leaf) -> dist\ps5-bundle\Haru-4B.gguf" -ForegroundColor Cyan
        } catch {
            Write-Host "[PS5Buddy] Kopiuje $(Split-Path $ggufPath -Leaf) -> dist\ps5-bundle\Haru-4B.gguf ..." -ForegroundColor Cyan
            Copy-Item -Force $ggufPath $dstGguf
        }
    } else {
        Write-Host "[PS5Buddy] dist\ps5-bundle\Haru-4B.gguf juz aktualny ($Quant)." -ForegroundColor Green
    }
}

Write-Host "[PS5Buddy] Paczka gotowa w: $stageDir" -ForegroundColor Green
Get-ChildItem $stageDir | Select-Object Name, @{n='Size_MB';e={[math]::Round($_.Length/1MB,2)}} | Format-Table -AutoSize

if ($Action -eq "Stage") {
    Write-Host "Aby wyslac na PS5 po FTP:"
    Write-Host "  .\scripts\deploy_to_ps5.ps1 -Action Deploy -Ps5Host <IP_PS5> -Quant $Quant"
    exit 0
}

if (-not $Ps5Host) { throw "Podaj -Ps5Host <IP_PS5> lub ustaw zmienna PS5_HOST." }
$ftpTool = Join-Path $TrinityRoot "tools\ftp_put_tree.py"
if (-not (Test-Path $ftpTool)) { throw "Brak $ftpTool." }

$remoteAppDir = "${RemotePrefixRoot}/prefix/drive_c/PS5Buddy"
Write-Host "[PS5Buddy] Wysylam paczke do ftp://${Ps5Host}:${FtpPort}${remoteAppDir} ..." -ForegroundColor Cyan
& python -I $ftpTool $Ps5Host $FtpPort $stageDir $remoteAppDir
if ($LASTEXITCODE -ne 0) { throw "ftp_put_tree.py zakonczyl sie bledem $LASTEXITCODE" }

# Upload prospero-win profiles
foreach ($prof in @("ps5buddy-haru.profile", "ps5buddy-haru-bench.profile")) {
    $srcProf = Join-Path $repoRoot "ps5\$prof"
    $dstUrl  = "ftp://${Ps5Host}:${FtpPort}${RemotePrefixRoot}/profiles/$prof"
    Write-Host "[PS5Buddy] Wysylam profil $prof ..."
    & curl.exe -s --show-error --disable-epsv -T $srcProf $dstUrl
    if ($LASTEXITCODE -ne 0) { throw "Nie udalo sie wyslac profilu $prof" }
}

Write-Host ""
Write-Host "[PS5Buddy] Wdrozenie zakonczone!" -ForegroundColor Green
Write-Host "1. Dopisz 'ps5buddy-haru.profile' (lub 'ps5buddy-haru-bench.profile') do ${RemotePrefixRoot}/profiles/profiles.lst na PS5."
Write-Host "2. Uruchom profil na PS5 i pobierz log komenda:"
Write-Host "   .\scripts\deploy_to_ps5.ps1 -Action FetchLog -Ps5Host $Ps5Host"
