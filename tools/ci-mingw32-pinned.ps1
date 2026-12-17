# CI-only: install the pinned mingw-builds-binaries i686 toolchain (方案 A).
#
# Why: msys2 ships movable package contents under a fixed package version
# string (measured 2026-12-17: gcc 16.2.0-7 unchanged while
# mingw-w64-i686-crt jumped r598 -> r777 and the CRT started importing
# Win7+ kernel32!Get{Process,Thread}GroupAffinity). ReactOS 0.4.16 has no
# processor groups, so a "fresh" runner can silently produce an IME that
# fails to load before our code runs. A release-numbered upstream archive
# with a SHA256 gate is the only stable anchor.
param(
    [string] $Tag = '14.2.0-rt_v12-rev0',
    [string] $Asset = 'i686-14.2.0-release-posix-dwarf-msvcrt-rt_v12-rev0.7z',
    [string] $ExpectedSha256 = 'e5a4e3b11900bdd7bd1c3b6050e7ae0c6c9d5c12b19cd8e1cd444a99eb49359e'
)

$ErrorActionPreference = 'Stop'
$url = "https://github.com/niXman/mingw-builds-binaries/releases/download/$Tag/$Asset"
$dest = Join-Path $env:RUNNER_TEMP 'mingw32-pinned'
$archive = Join-Path $dest $Asset
New-Item -ItemType Directory -Force -Path $dest | Out-Null

Write-Host "Downloading pinned toolchain: $url"
& curl.exe -fsSL --retry 3 -o $archive $url
if ($LASTEXITCODE -ne 0) { throw "curl failed with exit code $LASTEXITCODE" }

$actual = (Get-FileHash -Algorithm SHA256 -Path $archive).Hash.ToLowerInvariant()
if ($actual -ne $ExpectedSha256) {
    throw "SHA256 mismatch: got $actual, expected $ExpectedSha256 (refusing to build)"
}

$sevenZip = Join-Path $env:ProgramFiles '7-Zip\7z.exe'
if (-not (Test-Path $sevenZip)) { $sevenZip = '7z.exe' }
& $sevenZip x $archive "-o$dest" -y | Out-Null
if ($LASTEXITCODE -ne 0) { throw "7z extraction failed with exit code $LASTEXITCODE" }

$root = Join-Path $dest 'mingw32'
$bin = Join-Path $root 'bin'
$gcc = Join-Path $bin 'gcc.exe'
if (-not (Test-Path $gcc)) { throw "pinned gcc missing at $gcc" }
$version = (& $gcc --version | Select-Object -First 1)
if ($version -notmatch '14\.2\.0') { throw "unexpected toolchain version: $version" }

# GITHUB_ENV keeps these forward-slash paths for the following msys2 steps;
# tools/ci-mingw32-env.sh converts them with cygpath and prepends to PATH.
"ROSPINYIN_PINNED_MINGW32_BIN=$($bin.Replace('\','/'))" | Out-File -FilePath $env:GITHUB_ENV -Append -Encoding utf8
"ROSPINYIN_PINNED_MINGW32_ROOT=$($root.Replace('\','/'))" | Out-File -FilePath $env:GITHUB_ENV -Append -Encoding utf8
Write-Host "Pinned toolchain ready: $version @ $bin"
