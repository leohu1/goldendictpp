# Builds a self-contained Windows release folder (and optionally a zip).
#
#   pwsh -File scripts/package.ps1                 # install to dist/ and zip it
#   pwsh -File scripts/package.ps1 -SkipZip        # folder only
#   pwsh -File scripts/package.ps1 -SkipInstall    # only re-copy runtime files
#
# The install step uses the CMake install rules (qt_generate_deploy_qml_app_script
# deploys the Qt runtime). The extra engine DLLs (xapian/opencc/eb/…) are copied
# from the build directory because they come from the vcpkg export.
param(
    [string]$BuildDir = "build\msvc",
    [string]$DistRoot = "dist",
    [switch]$SkipZip,
    [switch]$SkipInstall,
    # Keep the installer-style <target>/bin layout instead of flattening.
    [switch]$Nested,
    # Bundle the optional semantic model (MiniLM ONNX + ONNX Runtime, ~130 MB).
    # Uses build/semantic-pkg when present, otherwise downloads it.
    [switch]$WithSemanticModel
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

# Version from CMakeLists.txt (project(... VERSION x.y.z ...)).
$cmakeText = Get-Content (Join-Path $root "CMakeLists.txt") -Raw
if ($cmakeText -notmatch 'project\([^)]*VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)') {
    throw "cannot read project version from CMakeLists.txt"
}
$version = $Matches[1]
$target = Join-Path $root (Join-Path $DistRoot "GoldenDictPP-$version-win64")
$exe = Join-Path $root (Join-Path $BuildDir "goldendictpp.exe")

if (-not (Test-Path $exe)) { throw "executable not found: $exe (build first)" }
if (-not (Test-Path (Join-Path $root $BuildDir))) { throw "build dir not found: $BuildDir" }

if (-not $SkipInstall) {
    if (Test-Path $target) { Remove-Item $target -Recurse -Force }
    New-Item -ItemType Directory -Path $target -Force | Out-Null
    Write-Host "installing to $target"
    & cmake --install (Join-Path $root $BuildDir) --prefix $target
    if ($LASTEXITCODE -ne 0) { throw "cmake --install failed" }
}

# CMake installs the executable into <target>/bin, but a portable build is easier
# to launch when goldendictpp.exe sits at the package root next to plugins/,
# qml/ and resources/. Flatten bin/ into the root (robocopy merges directories
# such as translations/) unless -Nested was requested.
$buildPath = Join-Path $root $BuildDir
$installBin = Join-Path $target "bin"
$exeDir = $target
if (-not $Nested) {
    if (Test-Path $installBin) {
        $null = robocopy $installBin $target /E /MOVE /NFL /NDL /NJH /NJS /NP
        if ($LASTEXITCODE -ge 8) { throw "robocopy failed flattening bin/ ($LASTEXITCODE)" }
        Remove-Item $installBin -Recurse -Force -ErrorAction SilentlyContinue
    }
} elseif (Test-Path $installBin) {
    $exeDir = $installBin
}

# The install tree carries a qt.conf written for the <target>/bin layout
# (Prefix = ..). After flattening, Qt would look for plugins *outside* the
# package and fail to load the platform plugin. Point it at the package root.
if (-not $Nested) {
    $qtConf = Join-Path $exeDir "qt.conf"
    Set-Content -Path $qtConf -Value "[Paths]`nPrefix = ." -Encoding ASCII
}

# Extra runtime payload the install rules do not cover (engine DLLs + OpenCC data).
$runtimeDlls = Get-ChildItem $buildPath -Filter "*.dll" -File -ErrorAction SilentlyContinue
foreach ($dll in $runtimeDlls) {
    Copy-Item $dll.FullName $exeDir -Force
}
if (Test-Path (Join-Path $buildPath "opencc")) {
    Copy-Item (Join-Path $buildPath "opencc") (Join-Path $exeDir "opencc") -Recurse -Force
}
if ($WithSemanticModel) {
    $semanticSrc = Join-Path $root "build\semantic-pkg"
    $semanticDst = Join-Path $exeDir "semantic"
    if (-not (Test-Path (Join-Path $semanticSrc "model_quantized.onnx"))) {
        Write-Host "semantic package not found in build/semantic-pkg; downloading..."
        & (Join-Path $root "scripts\download-semantic-model.ps1") -TargetDir $semanticDst
        if ($LASTEXITCODE -ne 0) { throw "semantic model download failed" }
    } else {
        New-Item -ItemType Directory -Path $semanticDst -Force | Out-Null
        foreach ($file in @("model_quantized.onnx", "tokenizer.json", "config.json",
                            "tokenizer_config.json", "onnxruntime.dll")) {
            Copy-Item (Join-Path $semanticSrc $file) $semanticDst -Force
        }
        $size = (Get-ChildItem $semanticDst -File | Measure-Object Length -Sum).Sum
        Write-Host ("semantic package bundled: {0:N1} MB" -f ($size / 1MB))
    }
}

foreach ($doc in @("README.md", "LICENSE")) {
    $src = Join-Path $root $doc
    if (Test-Path $src) { Copy-Item $src $target -Force }
}
if (Test-Path (Join-Path $root "docs")) {
    New-Item -ItemType Directory -Path (Join-Path $target "docs") -Force | Out-Null
    Copy-Item (Join-Path $root "docs\roadmap.md") (Join-Path $target "docs") -Force -ErrorAction SilentlyContinue
}

# Version manifest.
$buildDate = (Get-Item $exe).LastWriteTime.ToString("yyyy-MM-dd HH:mm:ss")
@"
GoldenDictPP / Aqua
version=$version
built=$buildDate
target=windows-x64
"@ | Set-Content (Join-Path $target "version.txt") -Encoding UTF8

# SHA256SUMS over the top-level payload (exe, DLLs, version.txt).
$hashLines = Get-ChildItem $exeDir -File |
    Where-Object { $_.Extension -in @(".exe", ".dll") } |
    Sort-Object Name |
    ForEach-Object {
        "{0}  {1}" -f (Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLower(), $_.Name
    }
$hashLines | Set-Content (Join-Path $target "SHA256SUMS.txt") -Encoding ASCII

$fileCount = (Get-ChildItem $target -Recurse -File | Measure-Object).Count
$size = (Get-ChildItem $target -Recurse -File | Measure-Object Length -Sum).Sum
Write-Host ("payload: {0} files, {1:N1} MB" -f $fileCount, ($size / 1MB))

if (-not $SkipZip) {
    $zip = Join-Path $root (Join-Path $DistRoot "GoldenDictPP-$version-win64.zip")
    if (Test-Path $zip) { Remove-Item $zip -Force }
    Write-Host "compressing to $zip"
    Compress-Archive -Path (Join-Path $target "*") -DestinationPath $zip -CompressionLevel Optimal
    $zipSize = (Get-Item $zip).Length
    Write-Host ("zip: {0:N1} MB" -f ($zipSize / 1MB))
}

Write-Host "done: $target"
