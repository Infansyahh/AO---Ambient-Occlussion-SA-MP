param(
    [switch]$Deploy
)

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$cxx = "D:\App\llvm-mingw\bin\i686-w64-mingw32-g++.exe"
if (-not (Test-Path $cxx)) {
    throw "32-bit compiler not found at $cxx"
}

$buildDir = Join-Path $root "build"
if (-not (Test-Path $buildDir)) {
    New-Item -ItemType Directory -Path $buildDir | Out-Null
}

$commonFlags = @(
    "-std=c++17",
    "-O2",
    "-Wall",
    "-Wextra",
    "-Wno-unused-parameter",
    "-DWIN32_LEAN_AND_MEAN",
    "-DNOMINMAX"
)

$coreSources = @(
    "$root\src\logger.cpp",
    "$root\src\config.cpp",
    "$root\src\policy.cpp",
    "$root\src\shaders.cpp",
    "$root\src\d3d9_pipeline.cpp"
)

$asiSources = $coreSources + @(
    "$root\src\gtasa_hooks.cpp",
    "$root\src\dllmain.cpp"
)

Write-Host "[1/2] Building LightAO.asi (32-bit x86)..."
$asiOut = Join-Path $buildDir "LightAO.asi"
& $cxx @commonFlags -s -shared -static -static-libgcc -static-libstdc++ `
    @asiSources -o $asiOut -ld3d9 -luser32 -lkernel32 -lgdi32
if ($LASTEXITCODE -ne 0) { throw "Failed to build LightAO.asi" }

Write-Host "[2/2] Building test_lightao.exe (Headless D3D9 + Core Harness)..."
$testOut = Join-Path $buildDir "test_lightao.exe"
& $cxx @commonFlags -static -static-libgcc -static-libstdc++ `
    @coreSources "$root\tests\test_lightao.cpp" -o $testOut -ld3d9 -luser32 -lkernel32 -lgdi32
if ($LASTEXITCODE -ne 0) { throw "Failed to build test_lightao.exe" }

Write-Host "Build succeeded:"
Get-Item $asiOut, $testOut | Select-Object Name, Length

if ($Deploy) {
    $gtaRoot = Split-Path -Parent $root
    Copy-Item $asiOut (Join-Path $gtaRoot "LightAO.asi") -Force
    Write-Host "Deployed LightAO.asi to $gtaRoot\LightAO.asi"
}
