# Copies the Release build of the plugin into the system VST3 folder, where Ableton Live finds it.
# Live keeps a loaded plugin open, so close Live first.
param(
    [string]$Build = "$PSScriptRoot\..\Builds\RobotVocal_artefacts\Release\VST3\Robot Vocal.vst3"
)

$target = Join-Path $env:CommonProgramFiles "VST3"
if (Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -like "Ableton Live*" }) {
    Write-Error "Ableton Live is running. Close it and run this again."
    exit 1
}
if (-not (Test-Path $Build)) {
    Write-Error "No build at $Build. Build the RobotVocal_VST3 target in Release first."
    exit 1
}
Copy-Item -Recurse -Force $Build $target
Write-Output "Installed $(Split-Path $Build -Leaf) in $target"
