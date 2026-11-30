# Regenerates translations/aqua_en_US.ts from source, fills English text from
# translations/en_US_map.json and compiles the .qm used by the app.
#
# Usage:
#   pwsh -File scripts/update-translations.ps1            # lupdate + fill + lrelease
#   pwsh -File scripts/update-translations.ps1 -NoUpdate  # only fill + lrelease
param(
    [switch]$NoUpdate,
    [string]$QtBin = "D:\env\Qt6\6.9.3\msvc2022_64\bin",
    [string]$OutDir = "build\translations"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

$lupdate = Join-Path $QtBin "lupdate.exe"
$lrelease = Join-Path $QtBin "lrelease.exe"
$ts = Join-Path $root "translations\aqua_en_US.ts"
$map = Get-Content (Join-Path $root "translations\en_US_map.json") -Raw -Encoding UTF8 | ConvertFrom-Json

if (-not $NoUpdate) {
    if (-not (Test-Path $lupdate)) { throw "lupdate not found: $lupdate" }
    & $lupdate src -ts $ts -no-obsolete | Out-Null
}

$xml = [xml](Get-Content $ts -Raw -Encoding UTF8)
$translated = 0
foreach ($context in $xml.TS.context) {
    foreach ($message in $context.message) {
        $source = $message.source
        $value = $map.PSObject.Properties[$source]
        if ($null -eq $value) {
            # Leave unfinished so missing entries are obvious in Linguist.
            continue
        }
        $translation = $message.translation
        if ($null -eq $translation) {
            $translation = $xml.CreateElement("translation")
            $message.AppendChild($translation) | Out-Null
        }
        if ($translation -is [string]) {
            $message.translation = $value.Value
        } else {
            $translation.InnerText = $value.Value
            if ($translation.HasAttribute("type")) {
                $translation.RemoveAttribute("type")
            }
        }
        $translated++
    }
}
$utf8 = New-Object System.Text.UTF8Encoding($false)
$writer = New-Object System.IO.StreamWriter($ts, $false, $utf8)
$xml.Save($writer)
$writer.Close()
Write-Host "filled $translated translations in $ts"

New-Item -ItemType Directory -Path (Join-Path $root $OutDir) -Force | Out-Null
if (-not (Test-Path $lrelease)) { throw "lrelease not found: $lrelease" }
$qm = Join-Path $root (Join-Path $OutDir "aqua_en_US.qm")
& $lrelease $ts -qm $qm | Select-Object -Last 2
Get-Item $qm | Select-Object FullName, Length
