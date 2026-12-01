# Downloads the optional semantic-search model package:
#   * quantized multilingual MiniLM (ONNX, 384-d embeddings, MIT)
#   * tokenizer/config JSON
#   * ONNX Runtime for win-x64 (MIT)
#
# Usage:
#   pwsh -File scripts/download-semantic-model.ps1 -TargetDir build/semantic-pkg
#   pwsh -File scripts/download-semantic-model.ps1 -TargetDir dist/GoldenDictPP-0.3.0-win64/semantic
#
# The folder layout expected by the app:
#   <semantic dir>/model_quantized.onnx
#   <semantic dir>/tokenizer.json
#   <semantic dir>/config.json
#   <semantic dir>/tokenizer_config.json
#   <semantic dir>/onnxruntime.dll
#
# Configure the app with settings key [semantic] modelDir=<that folder> (or place
# it next to the executable as ./semantic/), then run the index build from
# 设置 → 语义, or `sem:` queries after building.
param(
    [string]$TargetDir = "build/semantic-pkg",
    [switch]$Force,
    [string]$OrtVersion = "1.20.1"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$dir = Join-Path $root $TargetDir
New-Item -ItemType Directory -Path $dir -Force | Out-Null

function Get-File([string]$url, [string]$out) {
    if ((Test-Path $out) -and -not $Force -and (Get-Item $out).Length -gt 1000) {
        Write-Host "skip (exists): $out"
        return
    }
    Write-Host "downloading $url"
    & curl.exe -L --fail -s -o $out $url
    if ($LASTEXITCODE -ne 0) { throw "download failed: $url" }
}

$hf = "https://huggingface.co/Xenova/paraphrase-multilingual-MiniLM-L12-v2/resolve/main"
Get-File "$hf/onnx/model_quantized.onnx" (Join-Path $dir "model_quantized.onnx")
Get-File "$hf/tokenizer.json"          (Join-Path $dir "tokenizer.json")
Get-File "$hf/config.json"             (Join-Path $dir "config.json")
Get-File "$hf/tokenizer_config.json"   (Join-Path $dir "tokenizer_config.json")

# ONNX Runtime (win-x64) from the official NuGet package.
$nupkg = Join-Path $dir "onnxruntime.nupkg"
Get-File "https://www.nuget.org/api/v2/package/Microsoft.ML.OnnxRuntime/$OrtVersion" $nupkg
$extract = Join-Path $dir "_ort"
if (Test-Path $extract) { Remove-Item $extract -Recurse -Force }
Add-Type -AssemblyName System.IO.Compression.FileSystem
[System.IO.Compression.ZipFile]::ExtractToDirectory($nupkg, $extract)
$dll = Join-Path $extract "runtimes/win-x64/native/onnxruntime.dll"
if (-not (Test-Path $dll)) { throw "onnxruntime.dll not found in the NuGet package" }
Copy-Item $dll (Join-Path $dir "onnxruntime.dll") -Force
Remove-Item $extract -Recurse -Force
Remove-Item $nupkg -Force

$model = Get-Item (Join-Path $dir "model_quantized.onnx")
$dllInfo = Get-Item (Join-Path $dir "onnxruntime.dll")
Write-Host ("package ready: {0}" -f $dir)
Write-Host ("  model_quantized.onnx : {0:N1} MB" -f ($model.Length / 1MB))
Write-Host ("  onnxruntime.dll      : {0:N1} MB" -f ($dllInfo.Length / 1MB))
Write-Host "  licenses: MiniLM model MIT (huggingface.co/Xenova/paraphrase-multilingual-MiniLM-L12-v2), ONNX Runtime MIT"
Write-Host ""
Write-Host "Next: set [semantic] modelDir=$dir in settings.ini, then build the index from 设置 → 语义 (or AQUA_SEMANTIC_BUILD=1)."
