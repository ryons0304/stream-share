# Build on Windows x64 with Visual Studio 2026, v143 (14.44), Windows SDK 26100 and CMake 4.2+.
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$root = Split-Path -Parent $PSScriptRoot
$deps = Join-Path $root '.deps'
$build = Join-Path $root 'build-release-windows-x64'
$obsVersion = '30.0.0'
$browserRevision = '08a0ada1d77b7003735823ff07cf1be1fb427ac1'
$depsVersion = '2023-11-03'
$configuration = 'RelWithDebInfo'

function Invoke-Native([string]$Command, [string[]]$Arguments) {
    & $Command @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Command failed (exit $LASTEXITCODE)" }
}

function Fetch-Source([string]$Url, [string]$Destination) {
    if (Test-Path $Destination) { return }
    $temp = Join-Path $deps ([Guid]::NewGuid().ToString())
    New-Item -ItemType Directory -Path $temp | Out-Null
    try {
        $archive = Join-Path $temp 'source.tar.gz'
        $content = Join-Path $temp 'content'
        New-Item -ItemType Directory -Path $content | Out-Null
        Invoke-WebRequest -Uri $Url -OutFile $archive
        Invoke-Native 'tar' @('-xf', $archive, '--strip-components', '1', '-C', $content)
        Move-Item -LiteralPath $content -Destination $Destination
    } finally {
        Remove-Item -LiteralPath $temp -Recurse -Force
    }
}

if (-not [Environment]::Is64BitOperatingSystem -or $env:PROCESSOR_ARCHITECTURE -ne 'AMD64') {
    throw 'Use a Windows x64 host for this build.'
}
New-Item -ItemType Directory -Force -Path $deps | Out-Null
$obsSource = Join-Path $deps "obs-studio-$obsVersion"
$browserSource = Join-Path $deps "obs-browser-$browserRevision"
Fetch-Source "https://codeload.github.com/obsproject/obs-studio/tar.gz/refs/tags/$obsVersion" $obsSource
Fetch-Source "https://codeload.github.com/obsproject/obs-browser/tar.gz/$browserRevision" $browserSource

# OBS 30 normally defines w32-pthreads in its UI or plugins. The SDK-only
# build disables both, so register this required libobs dependency explicitly.
$obsCmakePath = Join-Path $obsSource 'CMakeLists.txt'
$obsCmake = Get-Content -LiteralPath $obsCmakePath -Raw
$sdkDependency = '  add_subdirectory(deps/w32-pthreads)'
if (-not $obsCmake.Contains($sdkDependency)) {
    $libobsDirectory = '  add_subdirectory(libobs)'
    if (-not $obsCmake.Contains($libobsDirectory)) {
        throw 'OBS SDK build entry point was not found.'
    }
    $obsCmake = $obsCmake.Replace($libobsDirectory, "$sdkDependency`n$libobsDirectory")
    [IO.File]::WriteAllText($obsCmakePath, $obsCmake, [Text.UTF8Encoding]::new($false))
}

# Build only the OBS SDK components. Its pinned preset fetches the matching Qt and other SDKs.
$obsBuild = Join-Path $obsSource 'build-sdk-x64'
$sdk = Join-Path $deps "obs-sdk-$obsVersion-x64"
Push-Location $obsSource
try {
    Invoke-Native 'cmake' @('--preset', 'windows-x64', '-B', $obsBuild,
        '-G', 'Visual Studio 18 2026', '-A', 'x64', '-T', 'v143,version=14.44',
        '-DCMAKE_SYSTEM_VERSION=10.0.26100.0', '-DCMAKE_POLICY_VERSION_MINIMUM=3.5',
        "-DOBS_VERSION_OVERRIDE=$obsVersion", '-DENABLE_UI=OFF',
        '-DENABLE_PLUGINS=OFF', '-DENABLE_BROWSER=OFF', '-DENABLE_SCRIPTING=OFF',
        # OBS configures a Win32 child project even for this SDK-only build.
        # Clear its shared virtual camera GUID to skip the unused capture submodule.
        '-DVIRTUALCAM_GUID=')
    Invoke-Native 'cmake' @('--build', $obsBuild, '--config', $configuration,
        '--target', 'libobs', 'obs-frontend-api', '--parallel')
    Invoke-Native 'cmake' @('--install', $obsBuild, '--config', $configuration,
        '--component', 'Development', '--prefix', $sdk)
} finally {
    Pop-Location
}

$obsDeps = Join-Path $obsSource ".deps/obs-deps-$depsVersion-x64"
$qt = Join-Path $obsSource ".deps/obs-deps-qt6-$depsVersion-x64"
$prefixPath = "$sdk;$obsDeps;$qt"
Invoke-Native 'cmake' @('--fresh', '-S', $root, '-B', $build, '-G', 'Visual Studio 18 2026',
    '-A', 'x64,version=10.0.26100.0', '-T', 'v143,version=14.44',
    "-DCMAKE_PREFIX_PATH=$prefixPath", "-DOBS_BROWSER_SOURCE=$browserSource",
    # OBS 30 exports these packages under <sdk>/cmake/<package>.
    "-Dlibobs_DIR=$(Join-Path $sdk 'cmake/libobs')",
    "-Dobs-frontend-api_DIR=$(Join-Path $sdk 'cmake/obs-frontend-api')",
    "-Dw32-pthreads_DIR=$(Join-Path $sdk 'cmake/w32-pthreads')",
    '-DSTREAM_SHARE_BUILD_PLUGIN=ON', '-DBUILD_TESTING=ON',
    '-DSTREAM_SHARE_OBS_SMOKE=OFF', '-DSTREAM_SHARE_LIVE_DOCK_PROBE=OFF',
    '-DSTREAM_SHARE_PROFILE_PROBE=OFF', '-DSTREAM_SHARE_PANEL_PROBE=OFF')
Invoke-Native 'cmake' @('--build', $build, '--config', $configuration, '--parallel')
$previousPath = $env:PATH
try {
    $env:PATH = "$(Join-Path $qt 'bin');$(Join-Path $obsDeps 'bin');$env:PATH"
    Invoke-Native 'ctest' @('--test-dir', $build, '-C', $configuration, '--output-on-failure')
} finally {
    $env:PATH = $previousPath
}
Invoke-Native 'cpack' @('--config', (Join-Path $build 'CPackConfig.cmake'), '-C', $configuration,
    '-B', (Join-Path $build 'packages'))
Invoke-Native 'python' @((Join-Path $root 'tests/check-package-windows.py'))
