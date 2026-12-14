$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $root 'target\debug\vimp.exe'
$bootstrap = Join-Path $root 'packaging\Start-test-channel.ps1'
if (-not (Test-Path $exe)) { throw "Build target\debug\vimp.exe first: $exe" }
$fixture = Join-Path ([IO.Path]::GetTempPath()) ("vimp-bootstrap-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $fixture | Out-Null
$source = Join-Path $fixture 'stable.ini'
$testConfig = Join-Path $fixture 'config-test.ini'
$scriptHost = (Get-Command powershell.exe -ErrorAction SilentlyContinue)
if (-not $scriptHost) { $scriptHost = Get-Command pwsh.exe -ErrorAction Stop }
$previousConfig = $env:VIMP_CONFIG
function Set-FixtureConfig([string]$key, [string]$value) {
  & $exe config $key $value | Out-Null
  if ($LASTEXITCODE) { throw "Could not set fixture config value '$key'." }
}
try {
  $env:VIMP_CONFIG = $source
  Set-FixtureConfig 'name' 'FixturePlayer'
  Set-FixtureConfig 'update_pin' '0.3.0'
  Set-FixtureConfig 'update_pin_mode' 'notify'

  & $scriptHost.Source -NoProfile -ExecutionPolicy Bypass -File $bootstrap -ConfigureOnly -VimpExe $exe -ConfigPath $testConfig
  if ($LASTEXITCODE) { throw 'First bootstrap run failed.' }
  $env:VIMP_CONFIG = $testConfig
  $actual = (& $exe config) -join "`n"
  if ($LASTEXITCODE) { throw 'Could not read the first-run config fixture.' }
  foreach ($expected in @('name=FixturePlayer', 'update_channel=test', 'auto_update=auto')) {
    if ($actual -notmatch [regex]::Escape($expected)) { throw "First run did not preserve/enable '$expected': $actual" }
  }
  foreach ($removed in @('update_pin=0.3.0', 'update_pin_mode=notify', 'asi=', 'vicehook=')) {
    if ($actual -match [regex]::Escape($removed)) { throw "First run retained stale setting '$removed': $actual" }
  }

  Set-FixtureConfig 'update_channel' 'stable'
  Set-FixtureConfig 'auto_update' 'notify'
  Set-FixtureConfig 'update_pin' '0.3.1-test.1'
  Set-FixtureConfig 'update_pin_mode' 'off'
  & $scriptHost.Source -NoProfile -ExecutionPolicy Bypass -File $bootstrap -ConfigureOnly -VimpExe $exe -ConfigPath $testConfig
  if ($LASTEXITCODE) { throw 'Repeated bootstrap run failed.' }
  $actual = (& $exe config) -join "`n"
  if ($LASTEXITCODE) { throw 'Could not read the repeated-run config fixture.' }
  foreach ($expected in @('update_channel=stable', 'auto_update=notify', 'update_pin=0.3.1-test.1', 'update_pin_mode=off')) {
    if ($actual -notmatch [regex]::Escape($expected)) { throw "Repeated run overwrote '$expected': $actual" }
  }
  Write-Host 'Bootstrap fixture passed: first-run opt-in and later channel, mode, and pin choices are preserved.'
} finally {
  if ($null -eq $previousConfig) {
    Remove-Item Env:VIMP_CONFIG -ErrorAction SilentlyContinue
  } else {
    $env:VIMP_CONFIG = $previousConfig
  }
  Remove-Item -LiteralPath $fixture -Recurse -Force
}
