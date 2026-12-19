# Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.
#
# Checks that nothing private is published. Rules are in CLAUDE.md.
#   pwsh scripts/prepush-check.ps1             # repository: files, full history, commit emails
#   pwsh scripts/prepush-check.ps1 -Path dir   # a folder, such as an unpacked Fab zip
#   pwsh scripts/prepush-check.ps1 -Install    # run on every git push in this clone
[CmdletBinding()]
param([string]$Path, [switch]$Install)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path

if ($Install) {
	$hook = git -C $repo rev-parse --path-format=absolute --git-path hooks/pre-push
	if ((Test-Path $hook) -and (Get-Content $hook -Raw) -notmatch 'prepush-check') { throw "A different pre-push hook already exists: $hook" }
	[IO.File]::WriteAllText($hook, "#!/bin/sh`nexec pwsh -NoProfile -File `"`$(git rev-parse --show-toplevel)/scripts/prepush-check.ps1`"`n")
	Write-Host "Installed $hook"
	exit 0
}

$script:bad = 0
function Write-Result([string]$Name, [string[]]$Hits) {
	if ($Hits) { $script:bad++; Write-Host "FAIL  $Name"; $Hits | Select-Object -First 20 | ForEach-Object { Write-Host "      $_" } }
	else { Write-Host "ok    $Name" }
}
function Find-Text([string]$Name, [string]$Pattern, [string[]]$Exclude, [switch]$CaseSensitive) {
	$a = @('-C', $root, 'grep', '-nIP')
	if (-not $CaseSensitive) { $a += '-i' }
	if ($Path) { $a += '--no-index' }
	$a += @('-e', $Pattern, '--', '.') + @($Exclude | Where-Object { $_ } | ForEach-Object { ":!$_" })
	$out = @(git @a 2>&1 | ForEach-Object { "$_" })
	if ($LASTEXITCODE -gt 1) { throw "git grep failed for '$Name': $out" } # 1 means no match
	Write-Result $Name $out
}
function Invoke-Gitleaks([string]$Name, [string[]]$Arguments) {
	$out = @(gitleaks @Arguments --no-banner --redact 2>&1 | ForEach-Object { "$_" })
	Write-Result $Name $(if ($LASTEXITCODE -ne 0) { $out } else { @() })
}

if (-not (Get-Command gitleaks -ErrorAction SilentlyContinue)) { Write-Host 'FAIL  gitleaks is not installed (scoop install gitleaks)'; exit 1 }
$root = if ($Path) { (Resolve-Path $Path).Path } else { $repo }

# These files state the rules, so they contain the patterns.
$rules = if ($Path) { @() } else { @('CLAUDE.md', '.github', 'scripts/prepush-check.ps1') }

# (a) secrets
if ($Path) { Invoke-Gitleaks 'secrets' @('dir', $root) }
else {
	Invoke-Gitleaks 'secrets: history' @('detect', '--source', $root, '--log-opts=--all')
	# Tracked files only: build output and engine caches are not published.
	$export = Join-Path ([IO.Path]::GetTempPath()) "reprolog-check-$PID"
	New-Item -ItemType Directory $export | Out-Null
	try {
		git -C $root checkout-index -a "--prefix=$($export -replace '\\', '/')/"
		if ($LASTEXITCODE) { throw 'git checkout-index failed' }
		Invoke-Gitleaks 'secrets: files' @('dir', $export)
	} finally { Remove-Item $export -Recurse -Force }
}

# (b) internal information
Find-Text 'server hosts' '[a-z0-9-]+\.reprolog\.app|workers\.dev' $rules
Find-Text 'service names' '\b(cloudflare|paddle|resend|wrangler)\b' $rules
Find-Text 'internal documents' 'project-docs|handoff|/mnt/' $rules
Find-Text 'personal paths' '[a-z]:[\\/]+Users[\\/]|/c/Users/' $rules
Find-Text 'email addresses' '[a-z0-9._%+-]+@[a-z0-9-]+(\.[a-z0-9-]+)*\.[a-z]{2,}' $rules
Find-Text 'Korean text' '[\x{1100}-\x{11FF}\x{3130}-\x{318F}\x{AC00}-\x{D7A3}]' $(if ($Path) { @() } else { @('CLAUDE.md') })
$names = if ($Path) { @(Get-ChildItem $root -Recurse -Force -File | ForEach-Object Name) } else { @(git -C $root -c core.quotepath=off ls-files) }
Write-Result 'env files' @($names | Where-Object { $_ -match '(^|/)\.env[^/]*$|\.env$|\.dev\.vars' })

# (c) engine source
Find-Text 'engine source' 'Copyright Epic Games|Engine[\\/]Source' $rules

# (f) Fab technical review: every code module needs Public/ and Private/ directly in its folder, each with files.
# Git does not track empty folders, so an empty Public/ is missing from the repository and the zip.
$sources = if ($Path) { @(Join-Path $root 'Source') } else { @(Get-ChildItem (Join-Path $root 'ReprologHost/Plugins') -Directory | ForEach-Object { Join-Path $_.FullName 'Source' }) }
$modules = @($sources | Where-Object { Test-Path $_ } | ForEach-Object { Get-ChildItem $_ -Directory } | Where-Object { Get-ChildItem $_.FullName -Filter *.Build.cs -File })
$missing = @($modules | ForEach-Object {
		$m = $_
		'Public', 'Private' | Where-Object { -not (Get-ChildItem (Join-Path $m.FullName $_) -Recurse -File -ErrorAction SilentlyContinue) } | ForEach-Object { "$($m.Name): $_/ missing or empty" }
	})
if (-not $modules) { $missing = @('no code modules found') }
Write-Result 'module folders' $missing

# (d) commit emails
if (-not $Path) {
	# Published before the rule existed; kept as they are.
	$known = '7e64f8c9a6dcb0664561ec45338542d803f10f89', '629ff3c07def3adcfec9fb2726604d90d6ec2964', 'cb1abe3bfb258d4246afdd38117cd603c2941201'
	$personal = @(git -C $root log --branches --remotes HEAD '--format=%H %ae %ce' | Where-Object {
			$h, $ae, $ce = $_ -split ' '
			-not ($known | Where-Object { $h.StartsWith($_) }) -and (@($ae, $ce) -notmatch '^noreply@(github|anthropic)\.com$|@users\.noreply\.github\.com$')
		} | ForEach-Object { "$(($_ -split ' ')[0].Substring(0, 7)) has an author or committer email that is not noreply" })
	Write-Result 'commit emails' $personal
}

if ($script:bad) { Write-Host "$($script:bad) check(s) failed. Nothing should be published."; exit 1 }
Write-Host 'All checks passed.'
exit 0
