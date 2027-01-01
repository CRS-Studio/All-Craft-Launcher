param(
  [string]$DepsRoot = "$HOME\opt\acl-yilai",
  [switch]$SkipVsCodeExtensions
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

if (-not $env:OS -or $env:OS -ne "Windows_NT") {
  throw "bootstrap-deps.ps1 must run on Windows."
}

$driveRoot = [IO.Path]::GetPathRoot($DepsRoot)
if (-not $driveRoot -or -not (Test-Path $driveRoot)) {
  throw "Drive $driveRoot does not exist. Create it or pass -DepsRoot with a valid drive."
}

function Ensure-Directory([string]$Path) {
  if (-not (Test-Path -LiteralPath $Path)) {
    New-Item -ItemType Directory -Force -Path $Path | Out-Null
  }
}

function Get-File([string]$Uri, [string]$OutFile) {
  Ensure-Directory (Split-Path -Parent $OutFile)
  Write-Host "[download] $Uri"
  Invoke-WebRequest -Uri $Uri -OutFile $OutFile -UseBasicParsing
}

function Test-Sha256([string]$Path, [string]$Expected) {
  $actual = (Get-FileHash -Algorithm SHA256 -LiteralPath $Path).Hash.ToLowerInvariant()
  if ($actual -ne $Expected.ToLowerInvariant()) {
    throw "SHA256 mismatch for $Path. Expected $Expected but got $actual."
  }
}

function Expand-ZipStripOne([string]$ZipPath, [string]$Destination) {
  $temp = Join-Path $env:TEMP ("acl-extract-" + [Guid]::NewGuid().ToString("N"))
  Expand-Archive -LiteralPath $ZipPath -DestinationPath $temp -Force
  $inner = Get-ChildItem -LiteralPath $temp -Directory | Select-Object -First 1
  if (-not $inner) {
    throw "Archive $ZipPath does not contain a top-level directory."
  }
  if (Test-Path -LiteralPath $Destination) {
    Remove-Item -LiteralPath $Destination -Recurse -Force
  }
  Ensure-Directory (Split-Path -Parent $Destination)
  Move-Item -LiteralPath $inner.FullName -Destination $Destination
  Remove-Item -LiteralPath $temp -Recurse -Force
}

function Add-UserPath([string]$Directory) {
  $current = [Environment]::GetEnvironmentVariable("Path", "User")
  $parts = @()
  if ($current) {
    $parts = $current -split ";" | Where-Object { $_ -ne "" }
  }
  if ($parts -notcontains $Directory) {
    [Environment]::SetEnvironmentVariable("Path", (($parts + $Directory) -join ";"), "User")
  }
  if (($env:Path -split ";") -notcontains $Directory) {
    $env:Path = "$Directory;$env:Path"
  }
}

function Set-UserVariable([string]$Name, [string]$Value) {
  [Environment]::SetEnvironmentVariable($Name, $Value, "User")
  Set-Item -Path "Env:$Name" -Value $Value
}

$manifestPath = Join-Path $PSScriptRoot "deps.manifest.json"
$manifest = Get-Content -LiteralPath $manifestPath -Raw -Encoding UTF8 | ConvertFrom-Json
$downloads = Join-Path $DepsRoot "downloads"
$mingwDir = Join-Path $DepsRoot "mingw64"
$cmakeDir = Join-Path $DepsRoot "cmake"
$ninjaDir = Join-Path $DepsRoot "ninja"
$nodeDir = Join-Path $DepsRoot "node"
$pnpmGlobal = Join-Path $DepsRoot "npm-global"
$pnpmStore = Join-Path $DepsRoot "pnpm-store"
$rustBase = Join-Path $DepsRoot "rust"
$rustupHome = Join-Path $rustBase "rustup"
$cargoHome = Join-Path $rustBase "cargo"
$vscodeExtensions = Join-Path $DepsRoot "vscode-extensions"
$vscodeUserData = Join-Path $DepsRoot "vscode-user-data"
$binDir = Join-Path $DepsRoot "bin"

Ensure-Directory $DepsRoot
Ensure-Directory $downloads
Ensure-Directory $binDir

Set-UserVariable "ACL_DEPS_ROOT" $DepsRoot
Set-UserVariable "RUSTUP_HOME" $rustupHome
Set-UserVariable "CARGO_HOME" $cargoHome
Set-UserVariable "PNPM_HOME" $pnpmGlobal
Set-UserVariable "PNPM_STORE_DIR" $pnpmStore
Set-UserVariable "COREPACK_ENABLE_DOWNLOAD_PROMPT" "0"

foreach ($library in $manifest.libraries) {
  $destination = Join-Path $DepsRoot $library.destination
  if ($library.kind -eq "file") {
    $cached = Join-Path $downloads ($library.id + "-" + $library.version + ".bin")
    if (-not (Test-Path -LiteralPath $destination)) {
      Get-File $library.url $cached
      Test-Sha256 $cached $library.sha256
      Ensure-Directory (Split-Path -Parent $destination)
      Copy-Item -LiteralPath $cached -Destination $destination -Force
    }
  } elseif ($library.kind -eq "zip-strip-one") {
    $cached = Join-Path $downloads ($library.id + "-" + $library.version + ".zip")
    if (-not (Test-Path -LiteralPath (Join-Path $destination "CMakeLists.txt"))) {
      Get-File $library.url $cached
      Test-Sha256 $cached $library.sha256
      Expand-ZipStripOne $cached $destination
    }
  }
  Write-Host "[library] $($library.id) $($library.version)"
}

if (-not (Test-Path -LiteralPath (Join-Path $mingwDir "bin\g++.exe"))) {
  $mingwZip = Join-Path $downloads "winlibs-mingw64.zip"
  Get-File $manifest.tools.winlibsUrl $mingwZip
  Expand-ZipStripOne $mingwZip $mingwDir
}
Add-UserPath (Join-Path $mingwDir "bin")
Write-Host "[tool] MinGW-w64 GCC"

if (-not (Test-Path -LiteralPath (Join-Path $cmakeDir "bin\cmake.exe"))) {
  $cmakeZip = Join-Path $downloads "cmake.zip"
  Get-File $manifest.tools.cmakeUrl $cmakeZip
  Expand-ZipStripOne $cmakeZip $cmakeDir
}
Add-UserPath (Join-Path $cmakeDir "bin")
Write-Host "[tool] CMake"

if (-not (Test-Path -LiteralPath (Join-Path $ninjaDir "ninja.exe"))) {
  $ninjaZip = Join-Path $downloads "ninja.zip"
  Get-File $manifest.tools.ninjaUrl $ninjaZip
  Ensure-Directory $ninjaDir
  Expand-Archive -LiteralPath $ninjaZip -DestinationPath $ninjaDir -Force
}
Add-UserPath $ninjaDir
Write-Host "[tool] Ninja"

if (-not (Test-Path -LiteralPath (Join-Path $nodeDir "node.exe"))) {
  $sums = (Invoke-WebRequest -Uri $manifest.tools.nodeIndexUrl -UseBasicParsing).Content
  $line = ($sums -split "`n") | Where-Object { $_ -match "win-x64\.zip" } | Select-Object -First 1
  if (-not $line) {
    throw "Could not resolve the Node.js Windows x64 archive."
  }
  $nodeZipName = ($line -split "\s+")[-1].Trim()
  $nodeZip = Join-Path $downloads $nodeZipName
  Get-File ($manifest.tools.nodeBaseUrl + $nodeZipName) $nodeZip
  Expand-ZipStripOne $nodeZip $nodeDir
}
Add-UserPath $nodeDir
Write-Host "[tool] Node.js"

if (-not (Test-Path -LiteralPath (Join-Path $pnpmGlobal "pnpm.cmd"))) {
  Ensure-Directory $pnpmGlobal
  & (Join-Path $nodeDir "npm.cmd") install -g ("pnpm@" + $manifest.tools.pnpmVersion) --prefix $pnpmGlobal
}
Add-UserPath $pnpmGlobal
Ensure-Directory $pnpmStore
& (Join-Path $pnpmGlobal "pnpm.cmd") config set store-dir $pnpmStore --global | Out-Null
Write-Host "[tool] pnpm"

if (-not (Test-Path -LiteralPath (Join-Path $cargoHome "bin\rustc.exe"))) {
  $rustupInit = Join-Path $downloads "rustup-init.exe"
  Get-File $manifest.tools.rustupUrl $rustupInit
  & $rustupInit -y --no-modify-path --profile minimal --default-toolchain stable
}
Add-UserPath (Join-Path $cargoHome "bin")
& (Join-Path $cargoHome "bin\rustup.exe") target add x86_64-pc-windows-gnu | Out-Null
Write-Host "[tool] Rust stable + x86_64-pc-windows-gnu"

$codeCommand = Get-Command code -ErrorAction SilentlyContinue
if ($codeCommand -and -not $SkipVsCodeExtensions) {
  Ensure-Directory $vscodeExtensions
  Ensure-Directory $vscodeUserData
  foreach ($extension in $manifest.vscodeExtensions) {
    & $codeCommand.Source --extensions-dir $vscodeExtensions --install-extension $extension | Out-Null
  }
  $codeLauncher = Join-Path $binDir "code-d.cmd"
  $codeSource = $codeCommand.Source
  @(
    "@echo off",
    "`"$codeSource`" --user-data-dir `"$vscodeUserData`" --extensions-dir `"$vscodeExtensions`" %*"
  ) | Set-Content -LiteralPath $codeLauncher -Encoding ASCII
  Write-Host "[tool] VS Code extensions installed in the dependency root. Launch with $codeLauncher"
} else {
  Write-Host "[skip] VS Code extensions. Run this script again after installing VS Code."
}

Write-Host ""
Write-Host "ACL dependency root: $DepsRoot"
Write-Host "Open a new terminal, then run: pnpm --dir `"<project>\shared\ui`" install"
Write-Host "Next: build acl_core and run the Windows shell from the project README."