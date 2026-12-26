# Starts our build with its own settings and saves, never the ones of another copy of the game.
#   .\rtr\run.ps1 -Profile vanilla
#   .\rtr\run.ps1 -Profile rtr -Package C:\...\rtr-pc-run\rtr.pkg --fps
param(
    [Parameter(Mandatory = $true)][ValidatePattern('^[A-Za-z0-9_-]+$')][string]$Profile,
    [string]$Package,
    [Parameter(ValueFromRemainingArguments = $true)][string[]]$Extra
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot -Parent
$run = Join-Path (Split-Path $repo -Parent) 'rtr-pc-run'
if (-not $Package) { $Package = Join-Path $run "$Profile.pkg" }
$game = Join-Path $repo 'build\preburst_port.exe'
foreach ($file in $game, $Package) {
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing: $file" }
}
$user = Join-Path $run $Profile
New-Item -ItemType Directory -Force $user | Out-Null
$options = @('--package', $Package, '--user-dir', $user)
if ($Extra) { $options += $Extra }
$ErrorActionPreference = 'Continue'  # the game logs to stderr, which is not an error
& $game @options
exit $LASTEXITCODE
