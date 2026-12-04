# Build OpenDash:  .\build.ps1 -Platform windows|android [-Debug] [-GL] [-Clean]      (web: build.sh)
param([ValidateSet('windows', 'android')][string]$Platform = 'windows', [switch]$Debug, [switch]$GL, [switch]$Clean)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$game = "$root\game"
$config = if ($Debug) { 'Debug' } else { 'Release' }
$api = if ($GL) { 'gl' } else { 'vk' }
function Check { if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE } }

# engine: upstream axmol at the pinned commit, with engine\overlay copied over it
if (-not $env:AX_ROOT) { $env:AX_ROOT = "$root\axmol-v3" }
$ax = $env:AX_ROOT
if (-not (Test-Path $ax)) {
    git init -q $ax; Check
    git -C $ax remote add origin https://github.com/axmolengine/axmol.git; Check
    git -C $ax fetch -q --depth 1 origin (Get-Content "$root\engine\AXMOL_COMMIT").Trim(); Check
    git -C $ax checkout -q FETCH_HEAD; Check
    git -C $ax submodule update --init --recursive --depth 1; Check
    Copy-Item "$root\engine\overlay\*" $ax -Recurse -Force
}

# shader compiler
$axslcc = "$ax\tools\external\axslcc\axslcc.exe"
if (-not (Test-Path $axslcc)) {
    $zip = "$env:TEMP\axslcc.zip"
    Invoke-WebRequest https://github.com/axmolengine/axslcc/releases/download/v3.6.0/axslcc-3.6.0-win-x64.zip -OutFile $zip
    Expand-Archive $zip (Split-Path $axslcc) -Force
}

if ($Platform -eq 'windows') {
    $build = "$game\build_windows"
    if ($Clean -and (Test-Path $build)) { Remove-Item $build -Recurse -Force }
    cmake -S $game -B $build -G 'Visual Studio 17 2022' -A x64 "-DAX_RENDER_API=$api" "-DAXSLCC_EXE=$axslcc"; Check
    cmake --build $build --config $config --parallel; Check
    Write-Host "built: $build\bin\OpenDash"
}
else {
    if (-not $env:ANDROID_HOME) { $env:ANDROID_HOME = "$env:LOCALAPPDATA\Android\Sdk" }
    $sdk = $env:ANDROID_HOME -replace '\\', '/'
    # axmol's gradle scripts read the SDK location from these two files
    $envFile = "$ax\1k\.env"
    $lines = @(if (Test-Path $envFile) { Get-Content $envFile | Where-Object { $_ -and $_ -notmatch '^android_sdk_root=' } })
    if (-not ($lines -match '^active_mirror=')) { $lines += 'active_mirror=origin' }
    Set-Content $envFile ($lines + "android_sdk_root=$sdk")
    Set-Content "$game\proj.android\local.properties" "sdk.dir=$sdk"
    Push-Location "$game\proj.android"
    try {
        if ($Clean) { .\gradlew.bat clean --console=plain; Check }
        .\gradlew.bat ":OpenDash:assemble$config" --console=plain "-P_1K_AX_RENDER_API=$api"; Check
    }
    finally { Pop-Location }
    Write-Host "built: $(Get-ChildItem "$game\proj.android\app\build\outputs\apk\$($config.ToLower())\*.apk")"
}
