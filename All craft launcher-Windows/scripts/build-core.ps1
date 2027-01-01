param(
  [string]$Configuration = "Release",
  [string]$DepsRoot = "$HOME\opt\acl-yilai"
)

$ErrorActionPreference = "Stop"
if (-not $env:OS -or $env:OS -ne "Windows_NT") {
  throw "build-core.ps1 must run on Windows."
}

$root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$env:ACL_DEPS_ROOT = $DepsRoot
$env:Path = "$DepsRoot\mingw64\bin;$DepsRoot\cmake\bin;$DepsRoot\ninja;$DepsRoot\node;$DepsRoot\bin;$env:Path"

$source = Join-Path $root "shared\core"
$build = Join-Path $root "shared\core\build\windows-native"
$manifest = Get-Content -LiteralPath (Join-Path $PSScriptRoot "..\runtime-manifest.json") -Raw -Encoding UTF8 | ConvertFrom-Json

cmake -S $source -B $build -G Ninja -DCMAKE_BUILD_TYPE=$Configuration -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ -DCMAKE_MAKE_PROGRAM=ninja
if ($LASTEXITCODE -ne 0) {
  throw "CMake configure failed."
}
cmake --build $build -j 2
if ($LASTEXITCODE -ne 0) {
  throw "Windows native core build failed."
}
ctest --test-dir $build --output-on-failure
if ($LASTEXITCODE -ne 0) {
  throw "Windows core tests failed."
}
Write-Host "Windows native GDK backend ready: $($manifest.bedrock.runtime.id)"