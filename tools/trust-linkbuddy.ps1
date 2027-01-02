# Adds the gateway's self-signed CA certificate to Bambu Studio's / OrcaSlicer's
# printer.cer trust store on Windows. Run from an elevated PowerShell prompt:
#
#   powershell -ExecutionPolicy Bypass -File .\tools\trust-linkbuddy.ps1 -LinkBuddyIp 192.168.x.x
#
# Restart the slicer afterwards so it reloads printer.cer.
param(
    [Parameter(Mandatory = $true)][string]$LinkBuddyIp,
    [switch]$AllSlicers
)

$ErrorActionPreference = 'Stop'

$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
    [Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $isAdmin) {
    Write-Error 'Administrator rights are required to modify the slicer certificate store.'
    exit 1
}

$url = "http://$LinkBuddyIp/ca.pem"
$resp = Invoke-WebRequest -UseBasicParsing -Uri $url -TimeoutSec 8
$ca = if ($resp.Content -is [byte[]]) { [Text.Encoding]::ASCII.GetString($resp.Content) } else { [string]$resp.Content }
$ca = $ca.Trim()
if ($ca -notmatch '^-----BEGIN CERTIFICATE-----' -or $ca -notmatch '-----END CERTIFICATE-----$') {
    Write-Error "Gateway did not return a valid PEM certificate: $url"
    exit 1
}
$body = (($ca -split "`r?`n") | Where-Object { $_ -and $_ -notmatch '^-----' }) -join ''
$caCrlf = $ca -replace "`r?`n", "`r`n"

$candidates = @()
$bambu = Join-Path $env:ProgramFiles 'Bambu Studio\resources\cert\printer.cer'
if (Test-Path -LiteralPath $bambu) { $candidates += $bambu }
$orca = Join-Path $env:ProgramFiles 'OrcaSlicer\resources\cert\printer.cer'
if ($AllSlicers -and (Test-Path -LiteralPath $orca)) { $candidates += $orca }

if ($candidates.Count -eq 0) {
    Write-Error 'No Bambu Studio printer.cer found (install Bambu Studio or pass -AllSlicers).'
    exit 1
}

foreach ($cer in $candidates) {
    $existing = [IO.File]::ReadAllText($cer)
    $compact = $existing -replace "`r?`n", ''
    if ($compact.Contains($body)) {
        Write-Output "Gateway CA already trusted in: $cer"
        continue
    }
    $bak = "$cer.before-gateway-" + (Get-Date -Format 'yyyyMMdd-HHmmss')
    Copy-Item -LiteralPath $cer -Destination $bak -Force
    $updated = $existing.TrimEnd() + "`r`n" + $caCrlf + "`r`n"
    [IO.File]::WriteAllText($cer, $updated, (New-Object System.Text.ASCIIEncoding))
    Write-Output "Gateway CA added to: $cer"
    Write-Output "Backup: $bak"
}
Write-Output 'Restart Bambu Studio / OrcaSlicer before reconnecting.'
