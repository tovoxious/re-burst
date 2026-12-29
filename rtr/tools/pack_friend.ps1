# SPDX-License-Identifier: GPL-3.0-or-later
# The friend's zip for the co-op test between two homes: our build, the link, the steps, the licenses and the source.
# Uploads nothing. Everything has to be committed first, so that the source in the zip is the source of the build.
#   .\rtr\tools\pack_friend.ps1 -Out ..\rtr-pc-run\friend.zip
param([Parameter(Mandatory = $true)][string]$Out, [string]$Strip = 'C:\msys64\clang64\bin\llvm-strip.exe',
    [string]$LibcxxLicense = 'C:\msys64\clang64\share\licenses\libc++\LICENSE')
$ErrorActionPreference = 'Stop'
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$sonarlib = Join-Path (Split-Path $repo -Parent) 'rtr-pc-sonarlib'
$build = Join-Path $repo 'build'
$Out = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Out)
if (Test-Path -LiteralPath $Out) { throw "$Out exists: name a new file" }
foreach ($one in $repo, $sonarlib, (Join-Path $repo 'decomp')) {
    if (git -C $one status --porcelain) { throw "$one has changes that are not committed" }
}
$newest = git -C $repo log -1 --format=%ct -- seam override adapter importer rtr/link CMakeLists.txt
$built = [DateTimeOffset](Get-Item (Join-Path $build 'preburst_port.exe')).LastWriteTimeUtc
if ($built.ToUnixTimeSeconds() -lt [long]$newest - 86400) { throw 'the build is older than the source: build first' }

$stage = Join-Path ([IO.Path]::GetTempPath()) ('rtr-friend-' + [Guid]::NewGuid().ToString('N'))
$root = Join-Path $stage 'pso-co-op-test'
$source = Join-Path $root 'source'
$licenses = Join-Path $root 'licenses'
New-Item -ItemType Directory -Force $source, $licenses | Out-Null
try {
    # Without the debug data, which is most of a program's size and full of this PC's folder names. The few names that stay
    # get another of the same length.
    $latin = [Text.Encoding]::GetEncoding(28591)
    $here = (Split-Path $repo -Parent).Replace('\', '/')
    $nowhere = 'C:/' + ('x' * ($here.Length - 3))
    foreach ($file in 'preburst_port.exe', 'preburst-import.exe', 'rtr-link.exe') {
        $copy = Join-Path $root $file
        & $Strip --strip-debug -o $copy (Join-Path $build $file)
        if ($LASTEXITCODE) { throw "stripping $file failed" }
        $text = $latin.GetString([IO.File]::ReadAllBytes($copy)).Replace($here, $nowhere).Replace(
            $here.Replace('/', '\'), $nowhere)
        if ($text.IndexOf("\$env:USERNAME", [StringComparison]::OrdinalIgnoreCase) -ge 0 -or
            $text.IndexOf("/$env:USERNAME", [StringComparison]::OrdinalIgnoreCase) -ge 0 -or
            $text.IndexOf((Split-Path $here -Leaf), [StringComparison]::OrdinalIgnoreCase) -ge 0) { throw "$file still names this PC's folders" }
        [IO.File]::WriteAllBytes($copy, $latin.GetBytes($text))
    }
    Copy-Item -LiteralPath (Join-Path $build 'libc++.dll') $root
    Set-Content (Join-Path $root 'preburst.portable') '# Saves, settings and the imported disc stay in this folder.' -Encoding Ascii
    Set-Content (Join-Path $root '1 Link.cmd') "@echo off`r`ncd /d `"%~dp0`"`r`nrtr-link.exe join`r`npause" -Encoding Ascii
    Set-Content (Join-Path $root '2 Play.cmd') ("@echo off`r`ncd /d `"%~dp0`"`r`nstart `"`" preburst_port.exe " +
        '--set port.online.server=127.0.0.1:9103 --set port.input.free_camera=true') -Encoding Ascii
    Copy-Item (Join-Path $repo 'rtr\FRIEND.md') (Join-Path $root 'READ ME FIRST.txt')
    Copy-Item (Join-Path $repo 'LICENSE') (Join-Path $root 'LICENSE.txt')

    foreach ($one in @($repo, 'rtr-pc'), @((Join-Path $repo 'decomp'), 'rtr-pc-decomp'), @($sonarlib, 'rtr-pc-sonarlib')) {
        git -C $one[0] archive --format=zip -o (Join-Path $source "$($one[1]).zip") HEAD
        if ($LASTEXITCODE) { throw "git archive failed for $($one[0])" }
        Copy-Item (Join-Path $one[0] 'LICENSE') (Join-Path $licenses "$($one[1]).txt")
    }
    Copy-Item -LiteralPath $LibcxxLicense (Join-Path $licenses 'libc++.txt')
    # What the build fetched and linked in.
    $used = Get-ChildItem (Join-Path $build '_deps') -Directory -Filter '*-src' | Where-Object {
        $ninja = $_.FullName.Replace('\', '/').Replace(':', '$:')
        Select-String -LiteralPath (Join-Path $build 'build.ninja') -SimpleMatch $ninja -Quiet
    }
    foreach ($one in $used) {
        $name = $one.Name -replace '-src$', ''
        & "$env:SystemRoot\System32\tar.exe" -a -c -f (Join-Path $source "$name.zip") --exclude .git -C $one.FullName .
        if ($LASTEXITCODE) { throw "packing $name failed" }
        Get-ChildItem $one.FullName -File | Where-Object Name -Match '^(LICENSE|COPYING|NOTICE)' |
            ForEach-Object { Copy-Item $_.FullName (Join-Path $licenses "$name-$($_.Name)") }
    }
    Get-ChildItem (Join-Path $sonarlib 'third_party') -Recurse -File | Where-Object Name -Match '^(LICENSE|COPYING|NOTICE|OFL)' |
        ForEach-Object { Copy-Item $_.FullName (Join-Path $licenses "$($_.Directory.Name)-$($_.Name)") }

    # No disc, package, save or texture may be in it, not in the source zips either.
    $bad = '\.(iso|gcm|rvz|pkg|gci|raw|sav|nj|njm|bml|afs|gsl|prs|rel|xvr|gvr|gvm|dds|dol|xdelta)$'
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $names = Get-ChildItem $root -Recurse -File | ForEach-Object {
        $_.FullName
        if ($_.Extension -eq '.zip') {
            $zip = [IO.Compression.ZipFile]::OpenRead($_.FullName)
            try { $zip.Entries | ForEach-Object { "$($_.FullName)" } } finally { $zip.Dispose() }
        }
    }
    $found = @($names | Where-Object { $_ -match $bad -and $_ -notmatch '/configure\.raw$' }) # FreeType's build script
    if ($found) { throw "game files in the zip? $($found -join ', ')" }

    [IO.Compression.ZipFile]::CreateFromDirectory($stage, $Out, 'Optimal', $false)
    Write-Host ("{0}: {1:N0} MB, {2} files looked at, none of them a game file" -f $Out, ((Get-Item $Out).Length / 1MB), $names.Count)
} finally {
    Remove-Item -LiteralPath $stage -Recurse -Force
}
