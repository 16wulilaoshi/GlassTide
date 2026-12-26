param(
    [string]$BuildDir = (Join-Path $PSScriptRoot 'build'),
    [string]$CMake = 'cmake',
    [switch]$Test
)
$ErrorActionPreference = 'Stop'
if (-not $IsWindows -and $PSVersionTable.PSVersion.Major -ge 6) { throw 'Windows x64 required' }
$BuildDir = [IO.Path]::GetFullPath($BuildDir)
$previousCL = $env:CL
try {
    $env:CL = "$previousCL /EHsc /GR /MP5"
    $config = @('-S', "$PSScriptRoot\native", '-B', $BuildDir, '-G', 'Visual Studio 17 2022',
        '-A', 'x64', '-DATRIUM_DEVELOPMENT=ON', '-DATRIUM_BUILD_TESTS=OFF')
    # Use the VS-generated ZERO_CHECK for incremental builds. Do not
    # reconfigure an existing tree from another checkout or a different mode.
    $cache = Join-Path $BuildDir 'CMakeCache.txt'
    if (Test-Path -LiteralPath $cache) {
        $configLines = [IO.File]::ReadAllLines($cache)
        $sourcePath = [IO.Path]::GetFullPath("$PSScriptRoot\native").Replace('\','/')
        foreach ($line in @("CMAKE_HOME_DIRECTORY:INTERNAL=$sourcePath",
            'CMAKE_GENERATOR:INTERNAL=Visual Studio 17 2022','CMAKE_GENERATOR_PLATFORM:INTERNAL=x64',
            'ATRIUM_DEVELOPMENT:BOOL=ON','ATRIUM_BUILD_TESTS:BOOL=OFF')) {
            if ($configLines -notcontains $line) { throw 'Incompatible cache. Select a new -BuildDir.' }
        }
    } else {
        & $CMake @config
        if ($LASTEXITCODE) { throw "configure failed: $LASTEXITCODE" }
    }
    $targets = @('atrium_core')
    if ($Test) { $targets += @('deck_items_check','quick_button_check','deck_media_check','deck_neck_check') }
    foreach ($target in $targets) {
        & $CMake --build $BuildDir --config Release --parallel 2 --target $target
        if ($LASTEXITCODE) { throw "$target failed: $LASTEXITCODE" }
    }
    if ($Test) {
        $proof = Join-Path $BuildDir 'neck-proof'
        [IO.Directory]::CreateDirectory($proof) | Out-Null
        Push-Location -LiteralPath $proof
        try {
            & "$BuildDir\Release\deck_neck_check.exe" "$PSScriptRoot\native\core\render\shaders\glass.hlsl"
            if ($LASTEXITCODE) { throw 'glass contour regression failed' }
        }
        finally { Pop-Location }
        $dir = "$BuildDir\core\Release"
        & "$dir\deck_items_check.exe" --development --data-dir (Join-Path $BuildDir ("deck-check-" + [guid]::NewGuid().ToString('N')))
        if ($LASTEXITCODE) { throw 'deck regression failed' }
        & "$dir\quick_button_check.exe" --hover-only
        if ($LASTEXITCODE) { throw 'hover regression failed' }
        & "$dir\quick_button_check.exe" --motion-only
        if ($LASTEXITCODE) { throw 'composition regression failed' }
        & "$dir\deck_media_check.exe" --development --palette-only
        if ($LASTEXITCODE) { throw 'palette regression failed' }
    }
    Write-Output "Ready: $BuildDir\Release\Atrium.exe"
}
finally { $env:CL = $previousCL }
