param(
  [string]$Configuration = "Release",
  [string]$DepsRoot = "$HOME\opt\acl-yilai"
)

$ErrorActionPreference = "Stop"
if (-not $env:OS -or $env:OS -ne "Windows_NT") {
  throw "package-release.ps1 must run on Windows."
}

$root = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
$dist = Join-Path $root "All craft launcher-Windows\dist"
$coreBuild = Join-Path $root "shared\core\build\windows-native"
$ui = Join-Path $root "shared\ui"
$shell = Join-Path $root "shared\shell"
$gnuTarget = "x86_64-pc-windows-gnu"
$mingwBin = Join-Path $DepsRoot "mingw64\bin"
$env:RUSTUP_HOME = Join-Path $DepsRoot "rust\rustup"
$env:CARGO_HOME = Join-Path $DepsRoot "rust\cargo"
$rustBin = Join-Path $DepsRoot "rust\cargo\bin"
$env:Path = "$rustBin;$mingwBin;$DepsRoot\cmake\bin;$DepsRoot\ninja;$DepsRoot\node;$DepsRoot\npm-global;$DepsRoot\bin;$env:Path"
$env:ACL_DEPS_ROOT = $DepsRoot

foreach ($tool in @("gcc.exe", "g++.exe", "windres.exe")) {
  if (-not (Test-Path -LiteralPath (Join-Path $mingwBin $tool))) {
    throw "MinGW tool is missing: $(Join-Path $mingwBin $tool). Run bootstrap-deps.ps1 first."
  }
}

& (Join-Path $PSScriptRoot "build-core.ps1") -Configuration $Configuration -DepsRoot $DepsRoot
if ($LASTEXITCODE -ne 0) {
  throw "Core build failed."
}
if (-not (Test-Path -LiteralPath (Join-Path $coreBuild "libacl_core.a"))) {
  throw "Static core library is missing."
}

Push-Location $ui
try {
  pnpm install --frozen-lockfile
  if ($LASTEXITCODE -ne 0) {
    throw "UI dependency install failed."
  }
  pnpm build
  if ($LASTEXITCODE -ne 0) {
    throw "UI build failed."
  }
} finally {
  Pop-Location
}

$stdcxxDir = (& (Join-Path $mingwBin "g++.exe") "-print-file-name=libstdc++.a").Trim()
if (-not [IO.Path]::IsPathRooted($stdcxxDir) -or -not (Test-Path -LiteralPath $stdcxxDir)) {
  throw "Unable to locate static libstdc++ in MinGW. Check the winlibs toolchain."
}
$stdcxxDir = Split-Path -Parent $stdcxxDir

$env:ACL_CORE_LIB_DIR = $coreBuild
$env:ACL_STDCXX_LIB_DIR = $stdcxxDir
$env:CC_x86_64_pc_windows_gnu = Join-Path $mingwBin "gcc.exe"
$env:CXX_x86_64_pc_windows_gnu = Join-Path $mingwBin "g++.exe"
$env:AR_x86_64_pc_windows_gnu = Join-Path $mingwBin "ar.exe"
$env:CARGO_TARGET_X86_64_PC_WINDOWS_GNU_LINKER = Join-Path $mingwBin "gcc.exe"
Remove-Item Env:RUSTFLAGS -ErrorAction SilentlyContinue

Push-Location $shell
try {
  pnpm install --frozen-lockfile
  if ($LASTEXITCODE -ne 0) {
    throw "Shell dependency install failed."
  }
  pnpm tauri build --no-binary-patching --target $gnuTarget --bundles "nsis,msi" --config '{"build":{"devUrl":null},"app":{"security":{"devCsp":null}}}'
  if ($LASTEXITCODE -ne 0) {
    throw "Tauri Windows packaging failed."
  }
} finally {
  Pop-Location
}

$releaseDir = Join-Path $shell "src-tauri\target\$gnuTarget\release"
$exe = Join-Path $releaseDir "all-craft-launcher.exe"
$webviewLoader = Join-Path $releaseDir "WebView2Loader.dll"
if (-not (Test-Path -LiteralPath $exe) -or -not (Test-Path -LiteralPath $webviewLoader)) {
  throw "Release payload or WebView2 loader is missing under $releaseDir."
}

if (Test-Path -LiteralPath $dist) {
  Get-ChildItem -LiteralPath $dist -File | Remove-Item -Force
} else {
  New-Item -ItemType Directory -Force -Path $dist | Out-Null
}

$sfxDir = Join-Path $root "All craft launcher-Windows\sfx"
$stage = Join-Path $env:TEMP ("acl-sfx-" + [guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Force -Path $stage | Out-Null
$distExe = Join-Path $dist "all-craft-launcher.exe"
try {
  Copy-Item -LiteralPath (Join-Path $sfxDir "main.c") -Destination $stage -Force
  Copy-Item -LiteralPath (Join-Path $sfxDir "acl-sfx.rc") -Destination $stage -Force
  Copy-Item -LiteralPath (Join-Path $sfxDir "acl-sfx.manifest") -Destination $stage -Force
  Copy-Item -LiteralPath (Join-Path $shell "src-tauri\icons\icon.ico") -Destination (Join-Path $stage "icon.ico") -Force
  Push-Location $stage
  try {
    & (Join-Path $mingwBin "windres.exe") -O coff -i acl-sfx.rc -o acl-sfx.res.o
    if ($LASTEXITCODE -ne 0) { throw "SFX resource compilation failed." }
    & (Join-Path $mingwBin "gcc.exe") -finput-charset=UTF-8 -Os -s -mwindows -static -o acl-sfx-stub.exe main.c acl-sfx.res.o -lshell32 -luser32 -ladvapi32
    if ($LASTEXITCODE -ne 0) { throw "SFX stub compilation failed." }
    & node (Join-Path $root "scripts\pack-windows-sfx.mjs") (Join-Path $stage "acl-sfx-stub.exe") $exe $webviewLoader $distExe
    if ($LASTEXITCODE -ne 0) { throw "SFX packaging failed." }
  } finally {
    Pop-Location
  }
} finally {
  Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
}

$objdump = Join-Path $mingwBin "objdump.exe"
if (Test-Path -LiteralPath $objdump) {
  $imports = & $objdump -p $distExe | Select-String "DLL Name:"
  $runtimeImports = $imports | Where-Object { $_.Line -match "WebView2Loader|libstdc\+\+|libgcc|winpthread" }
  if ($runtimeImports) {
    throw "Single-file executable still depends on external runtime DLLs: $($runtimeImports.Lines -join ', ')"
  }
}

$hash = (Get-FileHash -LiteralPath $distExe -Algorithm SHA256).Hash.ToLowerInvariant()
Set-Content -LiteralPath (Join-Path $dist "SHA256SUMS.txt") -Value "$hash  all-craft-launcher.exe" -Encoding ASCII
Write-Host "Release file written to $distExe"
