<#
.SYNOPSIS
  The signed test channel's key and signatures (docs/UPDATES.md "Test channel"). Run it on the maintainer's own
  machine, never in CI: the private key must not leave it.

.EXAMPLE
  tools\test-channel.ps1 keygen -Key "$env:USERPROFILE\vimp-test-channel.key"
  tools\test-channel.ps1 pubkey -Key "$env:USERPROFILE\vimp-test-channel.key"
  tools\test-channel.ps1 sign -Key "$env:USERPROFILE\vimp-test-channel.key" -Tag v0.2.9-test.1 -Sums .\SHA256SUMS.txt
#>
param(
  [Parameter(Mandatory, Position = 0)][ValidateSet('keygen', 'pubkey', 'sign')][string]$Action,
  [Parameter(Mandatory)][string]$Key,
  [string]$Tag,
  [string]$Sums
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$keyPath = [IO.Path]::GetFullPath($Key)

# The key never goes inside the repo (or a worktree of it), where `git add` could pick it up.
$keyDir = Split-Path -Parent $keyPath
if (-not (Test-Path -LiteralPath $keyDir -PathType Container)) { throw "$keyDir does not exist" }
$ErrorActionPreference = 'Continue'
$top = (& git -C $keyDir rev-parse --show-toplevel 2>$null)
$inRepo = ($LASTEXITCODE -eq 0 -and $top)
$ErrorActionPreference = 'Stop'
if ($inRepo) { throw "$keyPath is inside a git repository ($top): keep the key outside any repository" }
$global:LASTEXITCODE = 0

function Example([string[]]$argv) {
  & cargo run -q --release -p vimp --example test_channel -- @argv
  if ($LASTEXITCODE) { throw "test_channel failed ($LASTEXITCODE)" }
}

function Restrict-Key([string]$path) {
  $sid = [Security.Principal.WindowsIdentity]::GetCurrent().User.Value
  & icacls $path /inheritance:r /grant:r "*${sid}:(R,W)" | Out-Null
  if ($LASTEXITCODE) { throw 'cannot restrict the key file to this user' }
}

function With-Key([scriptblock]$run) {
  if (-not $keyPath.EndsWith('.dpapi', [StringComparison]::OrdinalIgnoreCase)) {
    & $run $keyPath
    return
  }
  Add-Type -AssemblyName System.Security
  $seed = [Security.Cryptography.ProtectedData]::Unprotect(
    [IO.File]::ReadAllBytes($keyPath), $null, [Security.Cryptography.DataProtectionScope]::CurrentUser)
  $temp = Join-Path $keyDir ("vimp-signing-" + [Guid]::NewGuid().ToString('N') + '.key')
  try {
    if ($seed.Length -ne 32) { throw 'invalid protected signing key' }
    New-Item -ItemType File -Path $temp | Out-Null
    Restrict-Key $temp
    $hex = -join ($seed | ForEach-Object { $_.ToString('x2') })
    [IO.File]::WriteAllText($temp, $hex)
    Remove-Variable hex
    & $run $temp
  } finally {
    [Array]::Clear($seed, 0, $seed.Length)
    if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Force }
  }
}

switch ($Action) {
  'keygen' {
    if (Test-Path -LiteralPath $keyPath) { throw "$keyPath exists already: a new key would lock its players out (see docs/UPDATES.md)" }
    $seed = New-Object byte[] 32
    $rng = [Security.Cryptography.RandomNumberGenerator]::Create()
    try { $rng.GetBytes($seed) } finally { $rng.Dispose() }
    try {
      New-Item -ItemType File -Path $keyPath | Out-Null
      Restrict-Key $keyPath
      if ($keyPath.EndsWith('.dpapi', [StringComparison]::OrdinalIgnoreCase)) {
        Add-Type -AssemblyName System.Security
        $sealed = [Security.Cryptography.ProtectedData]::Protect(
          $seed, $null, [Security.Cryptography.DataProtectionScope]::CurrentUser)
        [IO.File]::WriteAllBytes($keyPath, $sealed)
      } else {
        $hex = -join ($seed | ForEach-Object { $_.ToString('x2') })
        [IO.File]::WriteAllText($keyPath, $hex)
        Remove-Variable hex
      }
    } catch {
      if (Test-Path -LiteralPath $keyPath) { Remove-Item -LiteralPath $keyPath -Force }
      throw
    } finally { [Array]::Clear($seed, 0, $seed.Length) }
    Write-Host "Private key: $keyPath (this user only). Back it up offline; never commit or upload it."
    Write-Host 'Public key (repository variable VIMP_TEST_PUBKEY):'
    Push-Location $repo; try { With-Key { param($plain) Example -argv @('pubkey', $plain) } } finally { Pop-Location }
  }
  'pubkey' { Push-Location $repo; try { With-Key { param($plain) Example -argv @('pubkey', $plain) } } finally { Pop-Location } }
  'sign' {
    if (-not $Tag -or -not $Sums) { throw 'sign needs -Tag and -Sums' }
    $sumsPath = [IO.Path]::GetFullPath($Sums)
    Push-Location $repo; try { With-Key { param($plain) Example -argv @('sign', $plain, $Tag, $sumsPath) } } finally { Pop-Location }
  }
}
