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
$caKeyPath  = Join-Path $OutDir "ps5buddy-ca.key"
$caCertPath = Join-Path $OutDir "ps5buddy-ca.crt"
$caDerPath  = Join-Path $OutDir "ca.cer"
$caCfgPath  = Join-Path $OutDir "openssl-ca.cnf"
$certPath   = Join-Path $OutDir "server.crt"
$keyPath    = Join-Path $OutDir "server.key"
$csrPath    = Join-Path $OutDir "server.csr"
$extPath    = Join-Path $OutDir "openssl-ext.cnf"

$sanEntries = @("IP:$Ip", "IP:127.0.0.1", "DNS:localhost", "DNS:ps5buddy.local")
if ($ExtraIp -and $ExtraIp -ne $Ip) {
    $sanEntries += "IP:$ExtraIp"
}
$sanLine = $sanEntries -join ","

# 1. Local Root CA (Apple iOS HT210176 compliant so iPhone Certificate Trust Settings enables full HTTPS + WSS trust)
$caCnf = @"
[req]
prompt             = no
default_md         = sha256
distinguished_name = dn
x509_extensions    = v3_ca

[dn]
CN = PS5Buddy Local CA

[v3_ca]
subjectKeyIdentifier   = hash
authorityKeyIdentifier = keyid:always,issuer
basicConstraints       = critical, CA:TRUE
keyUsage               = critical, digitalSignature, cRLSign, keyCertSign
"@
Set-Content -Path $caCfgPath -Value $caCnf -Encoding Ascii

if (-not (Test-Path $caKeyPath) -or -not (Test-Path $caCertPath)) {
    & $openssl ecparam -name prime256v1 -genkey -noout -out $caKeyPath
    if ($LASTEXITCODE -ne 0) { throw "openssl CA key failed" }

    & $openssl req -new -x509 -sha256 -days 3650 -key $caKeyPath -out $caCertPath -config $caCfgPath
    if ($LASTEXITCODE -ne 0) { throw "openssl CA cert failed" }
}

# Export DER-encoded ca.cer for 1-tap iPhone Safari Configuration Profile download
& $openssl x509 -in $caCertPath -outform DER -out $caDerPath
if ($LASTEXITCODE -ne 0) { throw "openssl DER export failed" }

# 2. Leaf server certificate signed by PS5Buddy Local CA (365 days <= Apple 825-day cap, SAN + serverAuth)
$extCnf = @"
authorityKeyIdentifier = keyid,issuer
basicConstraints       = critical, CA:FALSE
keyUsage               = critical, digitalSignature
extendedKeyUsage       = serverAuth
subjectAltName         = $sanLine
"@
Set-Content -Path $extPath -Value $extCnf -Encoding Ascii

& $openssl ecparam -name prime256v1 -genkey -noout -out $keyPath
if ($LASTEXITCODE -ne 0) { throw "openssl server key failed" }

& $openssl req -new -sha256 -key $keyPath -subj "/CN=PS5Buddy ($Ip)" -out $csrPath
if ($LASTEXITCODE -ne 0) { throw "openssl server csr failed" }

& $openssl x509 -req -sha256 -days 365 -in $csrPath -CA $caCertPath -CAkey $caKeyPath -CAcreateserial -out $certPath -extfile $extPath
if ($LASTEXITCODE -ne 0) { throw "openssl sign server cert failed" }

Remove-Item -Force $caCfgPath, $csrPath, $extPath, (Join-Path $OutDir "ps5buddy-ca.srl") -ErrorAction SilentlyContinue
Write-Host "[PS5Buddy] Generated Apple-iOS-ready Local CA + LAN TLS cert ($sanLine):"
Write-Host "  iPhone CA: $caDerPath"
Write-Host "  Cert:      $certPath"
Write-Host "  Key:       $keyPath"
