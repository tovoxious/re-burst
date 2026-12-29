# The host's side of the co-op test between two homes: a server on this PC, the link to the friend, and one window.
#   .\rtr\host.ps1                    asks two public address services how this home looks from outside, and shows a line
#   .\rtr\host.ps1 -Key 'some words'  asks nobody: for Tailscale, where the friend runs rtr-link join --key --peer
param([string]$Key, [string]$Package, [string]$Newserv, [string]$UserDir, [string[]]$GameOptions = @())
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot -Parent
$projects = Split-Path $repo -Parent
$run = Join-Path $projects 'rtr-pc-run'
if (-not $Package) { $Package = Join-Path $run 'link.pkg' }
if (-not $Newserv) { $Newserv = Join-Path $run 'newserv\newserv-windows.exe' }
if (-not $UserDir) { $UserDir = Join-Path $run 'two-host' } # the characters of rtr\two.ps1
$game = Join-Path $repo 'build\preburst_port.exe'
$link = Join-Path $repo 'build\rtr-link.exe'
foreach ($file in $Package, $Newserv, $game, $link) {
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing: $file" }
}
$logs = Join-Path $run 'home'
New-Item -ItemType Directory -Force $logs | Out-Null
$parts = @()
try {
    Write-Host 'Starting the server (about 20 seconds)...'
    $log = Join-Path $logs 'server.log'
    $server = Start-Process py -PassThru -WindowStyle Hidden -RedirectStandardOutput $log `
        -RedirectStandardError (Join-Path $logs 'server.err.log') `
        -ArgumentList ('-3 "{0}" --newserv "{1}" --work "{2}" --port 9103' -f (Join-Path $PSScriptRoot 'tools\local_server.py'),
            $Newserv, (Join-Path $run 'server'))
    $null = $server.Handle
    $parts += $server
    for ($i = 0; -not ((Test-Path $log) -and (Select-String -LiteralPath $log -SimpleMatch 'The server is ready' -Quiet)); $i++) {
        if ($server.HasExited -or $i -gt 480) { throw "the server did not start: see $log" }
        Start-Sleep -Milliseconds 250
    }
    $options = 'host --server 127.0.0.1:9103'
    if ($Key) { $options += ' --key "{0}"' -f $Key }
    $parts += Start-Process $link -PassThru -ArgumentList $options
    Write-Host 'The link has its own window: send your friend its line, and paste theirs there.'
    Read-Host 'Press Enter here once it says "linked with"'
    $out = Join-Path $logs 'game.log'
    $window = Start-Process $game -PassThru -RedirectStandardOutput $out -RedirectStandardError (Join-Path $logs 'game.err.log') `
        -ArgumentList (('--package "{0}" --user-dir "{1}" --set port.online.server=127.0.0.1:9103 ' +
            '--set port.input.free_camera=true {2}') -f $Package, $UserDir, ($GameOptions -join ' '))
    $parts += $window
    Write-Host 'Make the room first, so that you are its leader. Close the game when you are done.'
    $window | Wait-Process
    $times = @(Select-String -LiteralPath $out -Pattern '^rtr_pickup: \S+ ([\d.]+)' |
            ForEach-Object { [int][double]$_.Matches[0].Groups[1].Value })
    Write-Host ('{0} pickups, in milliseconds: {1}' -f $times.Count, ($times -join ' '))
} finally {
    foreach ($part in $parts) {
        if (-not $part.HasExited) { taskkill /PID $part.Id /T /F | Out-Null }
    }
}
