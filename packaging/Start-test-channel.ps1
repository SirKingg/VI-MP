param([switch]$UpdateOnly)
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'vimp.exe'
$config = Join-Path $PSScriptRoot 'config-test.ini'
if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'vimp.exe is missing beside this script' }
$previous = $env:VIMP_CONFIG
try {
  if (-not (Test-Path -LiteralPath $config)) {
    $output = @(& $exe config)
    if ($LASTEXITCODE) { throw 'cannot find the existing configuration' }
    if (-not $output.Count) { throw 'launcher returned no configuration path' }
    $source = $output[0]
    if ($source -and (Test-Path -LiteralPath $source -PathType Leaf)) {
      Copy-Item -LiteralPath $source -Destination $config
    } else {
      [IO.File]::WriteAllText($config, "[vimp]`r`n")
    }
  }
  $env:VIMP_CONFIG = $config
  # ProcessStartInfo preserves an empty value on Windows PowerShell 5.1, so config removes the old override.
  foreach ($key in @('asi', 'vicehook', 'update_pin', 'update_pin_mode')) {
    $info = New-Object Diagnostics.ProcessStartInfo
    $info.FileName = $exe
    $info.Arguments = "config $key `"`""
    $info.UseShellExecute = $false
    $process = [Diagnostics.Process]::Start($info)
    try {
      $process.WaitForExit()
      if ($process.ExitCode) { throw "cannot clear $key in the private test configuration" }
    } finally { $process.Dispose() }
  }
  & $exe config update_channel test
  if ($LASTEXITCODE) { throw 'cannot select the test channel' }
  & $exe config auto_update auto
  if ($LASTEXITCODE) { throw 'cannot enable automatic updates' }
  if ($UpdateOnly) {
    & $exe update
    if ($LASTEXITCODE) { throw 'test-channel update failed' }
  } else {
    Start-Process -FilePath $exe -WorkingDirectory $PSScriptRoot | Out-Null
  }
} finally {
  if ($null -eq $previous) { Remove-Item Env:\VIMP_CONFIG -ErrorAction SilentlyContinue }
  else { $env:VIMP_CONFIG = $previous }
}
