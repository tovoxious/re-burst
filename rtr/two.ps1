# Two copies of the game on this PC, linked: a server, both ends of rtr-link, and a window for the host and the friend.
# For playtests with new test characters. The controller plays the window you clicked last.
#   .\rtr\two.ps1                 both windows, a link without delay
#   .\rtr\two.ps1 -DelayMs 40     the friend is 80 ms away (40 each way), about another part of the country
param(
    [ValidateRange(0, 1000)][int]$DelayMs = 0,
    [ValidateRange(0, 50)][double]$Loss = 0,
    [string]$Package,
    [string]$Newserv,
    [string[]]$GameOptions = @()
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot -Parent
$projects = Split-Path $repo -Parent
$run = Join-Path $projects 'rtr-pc-run'
if (-not $Package) { $Package = Join-Path $run 'link.pkg' }
if (-not $Newserv) { $Newserv = Join-Path $run 'newserv\newserv-windows.exe' }
$game = Join-Path $repo 'build\preburst_port.exe'
$link = Join-Path $repo 'build\rtr-link.exe'
foreach ($file in $Package, $Newserv, $game, $link) {
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing: $file" }
}
$logs = Join-Path $run 'two'
New-Item -ItemType Directory -Force $logs | Out-Null

function Start-Part([string]$Name, [string]$Program, [string[]]$Options, [string]$Style = 'Hidden') {
    $quoted = $Options | ForEach-Object { if ($_ -match '\s') { '"' + $_ + '"' } else { $_ } }
    $part = Start-Process -FilePath $Program -ArgumentList $quoted -PassThru -WindowStyle $Style `
        -RedirectStandardOutput (Join-Path $logs "$Name.log") -RedirectStandardError (Join-Path $logs "$Name.err.log")
    $null = $part.Handle  # without it the exit code is lost
    $part
}
function Wait-Line([string]$Name, [string]$Text, $Part, [int]$Seconds = 120) {
    $file = Join-Path $logs "$Name.log"
    for ($i = 0; $i -lt $Seconds * 4; $i++) {
        if ((Test-Path $file) -and (Select-String -LiteralPath $file -SimpleMatch $Text -Quiet)) { return }
        if ($Part.HasExited) { break }
        Start-Sleep -Milliseconds 250
    }
    throw "$Name did not start: see $file"
}

$parts = @()
try {
    Write-Host 'Starting the server (about 20 seconds)...'
    $server = Start-Part 'server' 'py' @('-3', (Join-Path $PSScriptRoot 'tools\local_server.py'), '--newserv', $Newserv,
        '--work', (Join-Path $run 'server'), '--port', '9103')
    $parts += $server
    Wait-Line 'server' 'The server is ready' $server
    $both = @('--key', 'two copies', '--delay-ms', "$DelayMs", '--loss', "$Loss")
    $parts += Start-Part 'link-host' $link (@('host', '--server', '127.0.0.1:9103', '--udp', '127.0.0.1:9104') + $both)
    $join = Start-Part 'link-join' $link (@('join', '--listen', '127.0.0.1:9105', '--udp', '127.0.0.1:0',
            '--peer', '127.0.0.1:9104') + $both)
    $parts += $join
    Wait-Line 'link-join' 'linked with' $join 20
    $games = @()
    foreach ($one in @('host', 9103), @('friend', 9105)) {
        $user = Join-Path $run "two-$($one[0])"
        New-Item -ItemType Directory -Force $user | Out-Null
        $games += Start-Part $one[0] $game (@('--package', $Package, '--user-dir', $user,
            '--set', "port.online.server=127.0.0.1:$($one[1])", '--set', 'port.input.free_camera=true') + $GameOptions) 'Normal'
        Start-Sleep -Seconds 3
    }
    $parts += $games
    Write-Host 'Both windows are open. The FIRST one is the host, the second the friend.'
    Write-Host 'Close both windows when you are done. This window then shows the pickup times.'
    $games | Wait-Process
    foreach ($name in 'host', 'friend') {
        $times = @(Select-String -LiteralPath (Join-Path $logs "$name.log") -Pattern '^rtr_pickup: \S+ ([\d.]+)' |
                ForEach-Object { [int][double]$_.Matches[0].Groups[1].Value })
        Write-Host ("{0}: {1} pickups, in milliseconds: {2}" -f $name, $times.Count, ($times -join ' '))
    }
} finally {
    foreach ($part in $parts) {
        if (-not $part.HasExited) { taskkill /PID $part.Id /T /F | Out-Null }
    }
}
