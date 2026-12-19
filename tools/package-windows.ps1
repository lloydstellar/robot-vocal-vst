# Packs the Release build into the zip for the download page: the whole Robot Vocal.vst3 bundle,
# INSTALL.txt, the manual and the licences, in a folder named after the version, as the macOS
# and Linux workflows pack theirs. The ESPEAK NG voices and SPELLER II read their data from inside the bundle,
# so the bundle is checked before it is packed and the zip after it: a zip without that data does not go out.
param(
    [string]$Build = "$PSScriptRoot\..\Builds\RobotVocal_artefacts\Release\VST3\Robot Vocal.vst3",
    [string]$Out = "$PSScriptRoot\..\dist"
)

$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem

$root = (Resolve-Path "$PSScriptRoot\..").Path
$version = (Get-Content -Raw "$root\VERSION").Trim()
$folder = "Robot Vocal $version Windows"

# what the bundle has to hold, as paths inside it, and how many voice variants eSpeak NG comes with
$data = "Contents/Resources/espeak-ng-data"
$required = @("Contents/x86_64-win/Robot Vocal.vst3") + @("phondata", "phontab", "phonindex", "intonations", "en_dict", "lang/gmw/en-US" | ForEach-Object { "$data/$_" }) +
    @("model.int8.onnx", "voices.bin", "tokens.txt", "rv-onnxruntime.dll" | ForEach-Object { "Contents/Resources/kitten/$_" })
$variants = @(Get-ChildItem -File -LiteralPath "$root\resources\espeak-ng-data\voices\!v").Count

function Test-Contents ([string[]]$paths, [string]$where)
{
    foreach ($path in $required) {
        if ($paths -notcontains $path) { throw "$where has no $path" }
    }
    $found = @($paths | Where-Object { $_.StartsWith("$data/voices/!v/") }).Count
    if ($found -ne $variants) { throw "$where has $found of the $variants eSpeak NG voice variants" }
}

if (-not (Test-Path -LiteralPath $Build -PathType Container)) {
    throw "No bundle folder at $Build. Build the RobotVocal_VST3 target in Release first."
}
$bundle = (Get-Item -LiteralPath $Build).FullName.TrimEnd('\')
$files = @(Get-ChildItem -LiteralPath $bundle -Recurse -File -Force)
$relative = @($files | ForEach-Object { $_.FullName.Substring($bundle.Length + 1).Replace('\', '/') })
Test-Contents $relative "The bundle at $bundle"

New-Item -ItemType Directory -Force -Path $Out | Out-Null
$zipPath = Join-Path (Resolve-Path -LiteralPath $Out).Path "RobotVocal-$version-Windows.zip"
if (Test-Path -LiteralPath $zipPath) { Remove-Item -LiteralPath $zipPath }

# entry names with '/', which every unzip tool reads as folders
$zip = [System.IO.Compression.ZipFile]::Open($zipPath, [System.IO.Compression.ZipArchiveMode]::Create)
try {
    $add = {
        param([string]$file, [string]$entry)
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $file, "$folder/$entry", [System.IO.Compression.CompressionLevel]::Optimal) | Out-Null
    }
    for ($i = 0; $i -lt $files.Count; $i++) {
        & $add $files[$i].FullName "Robot Vocal.vst3/$($relative[$i])"
    }
    & $add "$root\packaging\windows\INSTALL.txt" "INSTALL.txt"
    & $add "$root\docs\manual\RobotVocal-Manual.pdf" "RobotVocal-Manual.pdf"
    & $add "$root\LICENSE" "LICENSE.txt"
    foreach ($licence in Get-ChildItem -File -LiteralPath "$root\licenses") {
        & $add $licence.FullName "licenses/$($licence.Name)"
    }
}
finally {
    $zip.Dispose()
}

$zip = [System.IO.Compression.ZipFile]::OpenRead($zipPath)
try {
    $prefix = "$folder/Robot Vocal.vst3/"
    $packed = @($zip.Entries | ForEach-Object { $_.FullName } | Where-Object { $_.StartsWith($prefix) } | ForEach-Object { $_.Substring($prefix.Length) })
    Test-Contents $packed "The zip"
    $count = $zip.Entries.Count
}
finally {
    $zip.Dispose()
}
Write-Output "Packed $count files into $zipPath"
Write-Output "SHA256 $((Get-FileHash -Algorithm SHA256 -LiteralPath $zipPath).Hash)"
