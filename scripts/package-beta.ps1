param([string]$Version = '0.7.0')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$artifacts = Join-Path $root 'build/VoxChord_artefacts/Release'
$exe = Join-Path $artifacts 'Standalone/Stolon.exe'
$bundle = Join-Path $artifacts 'VST3/Stolon.vst3'
$dll = Join-Path $bundle 'Contents/x86_64-win/Stolon.vst3'
foreach ($binary in @($exe, $dll)) {
    $info = (Get-Item -LiteralPath $binary).VersionInfo
    if ($info.FileVersion -ne $Version -or $info.ProductName -ne 'Stolon' -or $info.CompanyName -ne 'Halican DSP') {
        throw "Unexpected binary metadata: $binary ($($info.FileVersion), $($info.ProductName), $($info.CompanyName))"
    }
}
$destination = Join-Path $root "release/v$Version"
if (Test-Path -LiteralPath $destination) { throw "Staging directory already exists: $destination" }
New-Item -ItemType Directory -Path "$destination/standalone", "$destination/vst3" | Out-Null
Copy-Item -LiteralPath $exe -Destination "$destination/standalone/Stolon.exe"
Copy-Item -LiteralPath $bundle -Destination "$destination/vst3/Stolon.vst3" -Recurse
foreach ($format in @('standalone','vst3')) {
    foreach ($doc in @('README.md','RELEASE_NOTES.md','LICENSE','THIRD_PARTY_NOTICES.md')) {
        Copy-Item -LiteralPath (Join-Path $root $doc) -Destination "$destination/$format/$doc"
    }
    $label = if ($format -eq 'standalone') { 'Standalone' } else { 'VST3' }
    Compress-Archive -Path "$destination/$format/*" -DestinationPath "$destination/Stolon-v$Version-beta-Windows-$label.zip"
}
Get-ChildItem -LiteralPath $destination -Filter '*.zip' | Get-FileHash -Algorithm SHA256 |
    ForEach-Object { "$($_.Hash.ToLower())  $([IO.Path]::GetFileName($_.Path))" } |
    Set-Content -LiteralPath "$destination/SHA256SUMS.txt" -Encoding ASCII
Get-ChildItem -LiteralPath $destination -File | Select-Object Name, Length
