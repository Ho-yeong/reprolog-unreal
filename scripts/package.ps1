# Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.
#
# Builds one source zip per engine version from a single plugin source tree.
#   pwsh scripts/package.ps1                          # zips for 5.5 to 5.9
#   pwsh scripts/package.ps1 -Versions 5.5,5.7 -Build # also runs RunUAT BuildPlugin on each unpacked zip
#   pwsh scripts/package.ps1 -FabId <id>              # writes FabURL; the id is at the end of the listing's Publisher Portal URL
#
# The repository .uplugin never lists ReprologMCP. It is added here for 5.8 and later only,
# and only when Source/ReprologMCP exists.
[CmdletBinding()]
param(
	[string[]]$Versions = @('5.5', '5.6', '5.7', '5.8', '5.9'),
	[string]$PluginDir = (Join-Path $PSScriptRoot '../ReprologHost/Plugins/Reprolog'),
	[string]$OutDir = (Join-Path $PSScriptRoot '../dist'),
	[string]$McpModule = 'ReprologMCP',
	[ValidatePattern('^[0-9a-fA-F-]{32,36}$')][string]$FabId,
	[switch]$Build
)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

$PluginDir = (Resolve-Path $PluginDir).Path
$OutDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutDir)
$descriptor = @(Get-ChildItem $PluginDir -Filter *.uplugin)
if ($descriptor.Count -ne 1) { throw "Expected exactly one .uplugin in $PluginDir, found $($descriptor.Count)." }
$name = $descriptor[0].BaseName

# Only these folders ship. Binaries, Intermediate, LICENSE and NOTICE are left out by not being listed.
$shipFolders = 'Source', 'Config', 'Content', 'Resources', 'Shaders'
$failed = @()
# 'pwsh -File' passes 5.5,5.6 as one string.
$Versions = @($Versions -split ',' | ForEach-Object Trim | Where-Object { $_ })

if (-not $FabId) { Write-Warning 'No -FabId: the zips have no FabURL, which Fab requires. Fine for testing and for creating the draft listing.' }

foreach ($v in $Versions) {
	if ($v -notmatch '^5\.\d+$') { throw "Bad version '$v'. Use the form 5.5." }
	$withMcp = [version]$v -ge [version]'5.8' -and (Test-Path (Join-Path $PluginDir "Source/$McpModule"))

	$work = Join-Path $OutDir "stage/$v"
	if (Test-Path $work) { Remove-Item $work -Recurse -Force }
	$root = New-Item -ItemType Directory -Force (Join-Path $work $name)

	$json = Get-Content $descriptor[0].FullName -Raw | ConvertFrom-Json -AsHashtable
	$json['EngineVersion'] = "$v.0"
	$json['Installed'] = $false
	if ($FabId) { $json['FabURL'] = "com.epicgames.launcher://ue/Fab/product/$FabId" }
	if (@($json['Modules'] | Where-Object { $_['Name'] -eq $McpModule }).Count) { throw "$McpModule must not be listed in the repository .uplugin." }
	if ($withMcp) {
		# PostEngineInit: in an earlier phase the registry subsystem does not exist and registration fails.
		$json['Modules'] = @($json['Modules']) + [ordered]@{ Name = $McpModule; Type = 'Editor'; LoadingPhase = 'PostEngineInit'; PlatformAllowList = @('Win64') }
		$json['Plugins'] = @($json['Plugins'] | Where-Object { $_ }) + [ordered]@{ Name = 'ToolsetRegistry'; Enabled = $true }
	}

	foreach ($f in $shipFolders) {
		$src = Join-Path $PluginDir $f
		if ((Test-Path $src) -and (Get-ChildItem $src -Recurse -File)) { Copy-Item $src $root -Recurse }
	}
	if (-not $withMcp) {
		$mcp = Join-Path $root "Source/$McpModule"
		if (Test-Path $mcp) { Remove-Item $mcp -Recurse -Force }
	}
	$json | ConvertTo-Json -Depth 10 | Set-Content (Join-Path $root "$name.uplugin") -Encoding utf8NoBOM

	$banned = Get-ChildItem $root -Recurse -Force | Where-Object { $_.Name -match '^(Binaries|Intermediate|Saved)$|^(LICENSE|NOTICE|COPYING)(\..*)?$' }
	if ($banned) { throw "${v}: not allowed in the zip: $($banned.FullName -join ', ')" }

	& (Join-Path $PSScriptRoot 'prepush-check.ps1') -Path $root
	if ($LASTEXITCODE) { throw "${v}: publish check failed, zip not created." }

	$zip = Join-Path $OutDir "$name-UE$v.zip"
	if (Test-Path $zip) { Remove-Item $zip -Force }
	Compress-Archive -Path $root -DestinationPath $zip
	Write-Host "[$v] $zip"

	if ($Build) {
		# The launcher writes HKLM for machine-wide installs and HKCU for per-user ones.
		$engine = (Get-ItemProperty "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$v" -ErrorAction SilentlyContinue).InstalledDirectory
		if (-not $engine) { $engine = (Get-ItemProperty "HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds" -ErrorAction SilentlyContinue).$v }
		if (-not $engine -or -not (Test-Path "$engine\Engine\Build\BatchFiles\RunUAT.bat")) { Write-Warning "[$v] engine not installed; BuildPlugin NOT run."; $failed += $v; continue }
		# Build what was zipped, not the stage folder.
		$unzipped = Join-Path $OutDir "unzipped/$v"
		$built = Join-Path $OutDir "built/$v"
		foreach ($d in $unzipped, $built) { if (Test-Path $d) { Remove-Item $d -Recurse -Force } }
		Expand-Archive $zip $unzipped
		$log = Join-Path $OutDir "build-$v.log"
		& "$engine\Engine\Build\BatchFiles\RunUAT.bat" BuildPlugin "-Plugin=$unzipped\$name\$name.uplugin" "-Package=$built\$name" -TargetPlatforms=Win64 *> $log
		if ($LASTEXITCODE -eq 0) { Write-Host "[$v] BuildPlugin succeeded" } else { Write-Warning "[$v] BuildPlugin failed ($LASTEXITCODE), see $log"; $failed += $v }
	}
}
if ($failed) { Write-Warning "Not completed: $($failed -join ', ')"; exit 1 }
exit 0
