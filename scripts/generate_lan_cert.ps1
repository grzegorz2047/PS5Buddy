param(
    [string]$Ip = "192.168.1.170",
    [string]$OutDir = "$PSScriptRoot\..\dist\ps5-bundle",
    [string]$ExtraIp = ""
)

$ErrorActionPreference = "Stop"

$openssl = $null
foreach ($cand in @(
    "C:\Program Files\Git\mingw64\bin\openssl.exe",
    "C:\Program Files\Git\usr\bin\openssl.exe",
    (Get-Command openssl -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source -ErrorAction SilentlyContinue)
)) {
    if ($cand -and (Test-Path $cand)) {
        $openssl = $cand
        break
    }
}

if (-not $openssl) {
    throw "Nie znaleziono openssl.exe (zainstaluj Git for Windows lub OpenSSL)."
}

New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$certPath = Join-Path $OutDir "server.crt"
$keyPath  = Join-Path $OutDir "server.key"
$cfgPath  = Join-Path $OutDir "openssl-san.cnf"

$sanEntries = @("IP:$Ip", "IP:127.0.0.1", "DNS:localhost", "DNS:ps5buddy.local")
if ($ExtraIp -and $ExtraIp -ne $Ip) {
    $sanEntries += "IP:$ExtraIp"
}
$sanLine = $sanEntries -join ","

$cnf = @"
[req]
default_bits       = 2048
prompt             = no
default_md         = sha256
distinguished_name = dn
x509_extensions    = v3_req

[dn]
CN = PS5Buddy ($Ip)

[v3_req]
basicConstraints = CA:FALSE
keyUsage         = digitalSignature, keyEncipherment
extendedKeyUsage = serverAuth
subjectAltName   = $sanLine
"@

Set-Content -Path $cfgPath -Value $cnf -Encoding Ascii

# ECDSA P-256 self-signed cert valid 365 days (meets iOS Safari <=825d + SAN + serverAuth rules)
& $openssl ecparam -name prime256v1 -genkey -noout -out $keyPath
if ($LASTEXITCODE -ne 0) { throw "openssl ecparam failed" }

& $openssl req -new -x509 -sha256 -days 365 -key $keyPath -out $certPath -config $cfgPath
if ($LASTEXITCODE -ne 0) { throw "openssl req failed" }

Remove-Item -Force $cfgPath -ErrorAction SilentlyContinue
Write-Host "[PS5Buddy] Generated LAN TLS cert ($sanLine):"
Write-Host "  Cert: $certPath"
Write-Host "  Key:  $keyPath"
