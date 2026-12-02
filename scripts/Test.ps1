[CmdletBinding()]
param(
    [switch]$NoHelper,          # leave out the helper's test, the only one that uses the graphics card (about a minute)
    [string[]]$ClientImages     # FFXiMain.dll as unpacked images (not distributed): the tests that search the game's code need them
)
# Builds (scripts\Build.ps1 -Tests) and runs every offline test. The exit code is the number that failed or could not run.
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot -Parent
& (Join-Path $PSScriptRoot 'Build.ps1') -Tests
$bin = Join-Path $repo 'build\renderer-tests\RelWithDebInfo'
$luajit = (Get-Command luajit.exe -ErrorAction SilentlyContinue).Source
if (-not $luajit) { $luajit = Join-Path $env:LOCALAPPDATA 'Programs\LuaJIT\bin\luajit.exe' }
$tests = @(
    @{ Name = 'look settings'; Run = "$bin\look-settings-tests.exe" },
    @{ Name = 'VR settings'; Run = "$bin\vr-settings-tests.exe" },
    @{ Name = 'VR camera'; Run = "$bin\vr-camera-tests.exe" },
    @{ Name = 'body fade'; Run = "$bin\body-fade-tests.exe" },
    @{ Name = 'frame times'; Run = "$bin\native-frame-times-tests.exe" },
    @{ Name = 'crash record'; Run = "$bin\crash-record-tests.exe" },
    @{ Name = 'driver keys'; Run = "$bin\driver-keys-tests.exe" },
    @{ Name = 'sun and moon clock'; Run = "$bin\celestial-time-tests.exe" },
    @{ Name = 'game clock'; Run = "$bin\game-time-tests.exe" },
    @{ Name = 'sun casters'; Run = "$bin\sun-casters-tests.exe" },
    @{ Name = 'sun bodies'; Run = "$bin\sun-bodies-tests.exe" },
    @{ Name = 'model pack'; Run = "$bin\rt-pack-tests.exe" },
@{ Name = 'material maps'; Run = "$bin\material-maps-tests.exe" },
    @{ Name = 'settings panel'; Run = $luajit; With = , (Join-Path $repo 'tests\xiris-addon-test.lua') },
    @{ Name = 'Windower settings panel'; Run = $luajit; With = , (Join-Path $repo 'tests\xiris-windower-addon-test.lua') }
)
if ($ClientImages) {
    $tests += @{ Name = 'scene registry'; Run = "$bin\m1-scene-registry-tests.exe"; With = $ClientImages },
        @{ Name = 'scene registry, data only'; Run = "$bin\m1-scene-registry-tests.exe"; With = @('--data-only') + $ClientImages }
    foreach ($image in $ClientImages) { $tests += @{ Name = "client discovery, $image"; Run = "$bin\native-processor-tests.exe"; With = , $image } }
} else { Write-Host 'Without -ClientImages: the scene registry and client discovery tests are left out.' }
if (-not $NoHelper) {
    $tests += @{ Name = 'helper'; Run = "$bin\look-helper-tests.exe"; With = "$bin\xiris-helper.exe", '--debug' }
}
$failed = @()
Push-Location $repo   # (the add-ons' tests read addons\ from here)
try {
    foreach ($t in $tests) {
        $with = @($t.With | Where-Object { $_ })
        $missing = @(@($t.Run) + $with | Where-Object { $_ -match '\\' -and -not (Test-Path -LiteralPath $_) })
        if ($missing) { $failed += $t.Name; Write-Host ('COULD NOT RUN {0}: missing {1}' -f $t.Name, ($missing -join ', ')) -ForegroundColor Red; continue }
        $ErrorActionPreference = 'Continue'   # a test's own error output is its report, not ours
        $out = & $t.Run @with 2>&1 | ForEach-Object { "$_" }
        $code = $LASTEXITCODE
        $ErrorActionPreference = 'Stop'
        if ($code) {
            $failed += $t.Name
            Write-Host ('FAILED {0} (exit {1})' -f $t.Name, $code) -ForegroundColor Red
            $out | Select-Object -Last 15 | ForEach-Object { "    $_" }
        } else { Write-Host ('passed {0}: {1}' -f $t.Name, ($out | Select-Object -Last 1)) }
    }
} finally { Pop-Location }
if ($failed) { Write-Host ('{0} of {1} failed: {2}' -f $failed.Count, $tests.Count, ($failed -join '; ')) -ForegroundColor Red }
else { Write-Host ('All {0} passed.' -f $tests.Count) -ForegroundColor Green }
exit $failed.Count
