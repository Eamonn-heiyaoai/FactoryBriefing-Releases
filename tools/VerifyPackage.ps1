# SPDX-License-Identifier: MPL-2.0
#requires -Version 7.0
[CmdletBinding()]
param([Parameter(Mandatory)][string]$Package)
$ErrorActionPreference='Stop'
$path=(Resolve-Path -LiteralPath $Package).Path
$sum=(Get-Content -LiteralPath "$path.sha256" -Raw).Trim()
$hash=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
if ($sum -cne "$hash  $([IO.Path]::GetFileName($path))") { throw 'SHA256 or package filename mismatch' }
$source=Get-Content -LiteralPath "$PSScriptRoot/../FactoryBriefing/FactoryBriefing.uplugin" -Raw | ConvertFrom-Json
$plugin='FactoryBriefing.uplugin'
$dll='FactoryGameSteam-FactoryBriefing-Win64-Shipping.dll'
$manifest='Binaries/Win64/FactoryGameSteam-Win64-Shipping.modules'
$expected=@($plugin, $manifest, "Binaries/Win64/$dll")
. "$PSScriptRoot/PackageFiles.ps1"
$expected += $noticeFiles + @($sourceZipName)
function Test-SourceEntry($entry,[string]$relative) {
    $stream=$entry.Open()
    try { $actual=(Get-FileHash -InputStream $stream -Algorithm SHA256).Hash }
    finally { $stream.Dispose() }
    if ($actual -cne (Get-FileHash -LiteralPath "$PSScriptRoot/../$relative" -Algorithm SHA256).Hash) {
        throw "Content mismatch for $relative"
    }
}
function Read-PackageJson($entry) {
    $reader=[IO.StreamReader]::new($entry.Open())
    try { $reader.ReadToEnd() | ConvertFrom-Json } finally { $reader.Dispose() }
}
$archive=[IO.Compression.ZipFile]::OpenRead($path)
try {
    if ($archive.Entries.Count -ne $expected.Count -or (Compare-Object $expected $archive.Entries.FullName -CaseSensitive)) { throw 'Unexpected package layout' }
    foreach ($rel in $noticeFiles) { Test-SourceEntry $archive.GetEntry($rel) $rel }
    $inner=[IO.Compression.ZipArchive]::new($archive.GetEntry($sourceZipName).Open(),[IO.Compression.ZipArchiveMode]::Read)
    try {
        if ($inner.Entries.Count -ne $sourceFiles.Count -or (Compare-Object $sourceFiles $inner.Entries.FullName -CaseSensitive)) {
            throw 'Unexpected source archive layout'
        }
        foreach ($rel in $sourceFiles) { Test-SourceEntry $inner.GetEntry($rel) $rel }
    } finally { $inner.Dispose() }
    $meta=Read-PackageJson $archive.GetEntry($plugin)
    $module=Read-PackageJson $archive.GetEntry($manifest)
    foreach($key in 'Version','VersionName','SemVersion','GameVersion','RequiredOnRemote','RemoteVersionRange','IsBetaVersion') {
        if ($null -eq $source.$key -or $source.$key -cne $meta.$key) { throw "Metadata mismatch for $key" }
    }
    $sml=$meta.Plugins | Where-Object Name -eq 'SML'
    if (!$sml.Enabled -or $sml.SemVersion -ne ($source.Plugins | Where-Object Name -eq 'SML').SemVersion) { throw 'SML dependency mismatch' }
    if ($meta.Modules[0].Name -cne 'FactoryBriefing' -or $module.BuildId -cne 'SML' -or $module.Modules.FactoryBriefing -cne $dll) { throw 'Module mismatch' }
    $stream=$archive.GetEntry("Binaries/Win64/$dll").Open()
    try { if ($stream.ReadByte() -ne 77 -or $stream.ReadByte() -ne 90) { throw 'Missing DLL signature' } } finally { $stream.Dispose() }
    Write-Host "PASS FactoryBriefing $($meta.SemVersion) / Steam Win64 / SHA256 $hash"
} finally { $archive.Dispose() }
