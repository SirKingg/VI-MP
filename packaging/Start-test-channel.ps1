param(
  [switch]$ConfigureOnly,
  [string]$ConfigPath = (Join-Path $PSScriptRoot 'config-test.ini'),
  [string]$VimpExe = (Join-Path $PSScriptRoot 'vimp.exe')
)
$ErrorActionPreference = 'Stop'

if (-not (Test-Path $VimpExe)) { throw "vimp.exe was not found: $VimpExe" }
$ConfigPath = [IO.Path]::GetFullPath($ConfigPath)
$VimpExe = [IO.Path]::GetFullPath($VimpExe)
$previousConfig = $env:VIMP_CONFIG

function Invoke-Vimp([string[]]$Arguments) {
  $psi = New-Object Diagnostics.ProcessStartInfo
  $psi.FileName = $VimpExe
  $psi.WorkingDirectory = Split-Path -Parent $VimpExe
  $psi.UseShellExecute = $false
  $psi.CreateNoWindow = $true
  $psi.RedirectStandardOutput = $true
  $psi.RedirectStandardError = $true
  if ($env:VIMP_CONFIG) { $psi.EnvironmentVariables['VIMP_CONFIG'] = $env:VIMP_CONFIG }
  $psi.Arguments = (($Arguments | ForEach-Object { '"' + $_.Replace('"', '\"') + '"' }) -join ' ')
  $process = [Diagnostics.Process]::Start($psi)
  $stdout = $process.StandardOutput.ReadToEnd()
  $stderr = $process.StandardError.ReadToEnd()
  $process.WaitForExit()
  if ($process.ExitCode -ne 0) { throw "vimp.exe $($Arguments -join ' ') failed ($($process.ExitCode)): $stderr" }
  return $stdout
}

try {
  $sourceOutput = Invoke-Vimp @('config')
  $sourceConfig = ($sourceOutput -split "`r?`n" | Where-Object { $_.Trim() } | Select-Object -First 1)
  if (-not $sourceConfig) { throw 'Could not determine the current config.ini path.' }
  if (-not [IO.Path]::IsPathRooted($sourceConfig.Trim())) {
    $sourceConfig = Join-Path (Split-Path -Parent $VimpExe) $sourceConfig.Trim()
  }
  $sourceConfig = [IO.Path]::GetFullPath($sourceConfig.Trim())

  if (-not (Test-Path $ConfigPath)) {
    $parent = Split-Path -Parent $ConfigPath
    if (-not (Test-Path $parent)) { New-Item -ItemType Directory -Force $parent | Out-Null }
    if ((Test-Path $sourceConfig) -and $sourceConfig -ne $ConfigPath) {
      Copy-Item -LiteralPath $sourceConfig -Destination $ConfigPath
    } else {
      [IO.File]::WriteAllText($ConfigPath, '')
    }

    $env:VIMP_CONFIG = $ConfigPath
    foreach ($key in @('asi', 'vicehook', 'update_pin', 'update_pin_mode')) {
      [void](Invoke-Vimp @('config', $key, ''))
    }
    [void](Invoke-Vimp @('config', 'update_channel', 'test'))
    [void](Invoke-Vimp @('config', 'auto_update', 'auto'))
    Write-Host "Created $ConfigPath and opted this separate config into the signed test channel."
  } else {
    Write-Host "Using existing $ConfigPath without changing its update channel, mode, or version pin."
  }

  $env:VIMP_CONFIG = $ConfigPath
  if (-not $ConfigureOnly) {
    Start-Process -FilePath $VimpExe -WorkingDirectory (Split-Path -Parent $VimpExe)
  }
} finally {
  if ($null -eq $previousConfig) {
    Remove-Item Env:VIMP_CONFIG -ErrorAction SilentlyContinue
  } else {
    $env:VIMP_CONFIG = $previousConfig
  }
}
