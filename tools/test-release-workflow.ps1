$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$workflow = [IO.File]::ReadAllText((Join-Path $root '.github\workflows\release.yml'))
$step = [regex]::Match($workflow, '(?ms)^      - name: Publish release\r?\n.*?^        run: \|\r?\n(?<body>(?:^          .*(?:\r?\n|$)|^\s*\r?\n)*)')
if (-not $step.Success) { throw 'Could not find release publishing step.' }
$body = [regex]::Replace($step.Groups['body'].Value, '(?m)^ {10}', '')
$body = $body.Replace('${{ steps.ver.outputs.tag }}', 'v0.3.1-test.1').
  Replace('${{ steps.ver.outputs.version }}', '0.3.1-test.1').
  Replace('${{ steps.ver.outputs.prerelease }}', 'true').
  Replace('${{ github.ref_type }}', 'tag').
  Replace('${{ github.repository }}', 'SirKingg/VI-MP').
  Replace('${{ github.sha }}', ('1' * 40))
$fixture = Join-Path ([IO.Path]::GetTempPath()) ("vimp-release-fixture-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $fixture | Out-Null
$oldPath = $env:PATH
$oldTemp = $env:RUNNER_TEMP
$oldRepo = $env:VIMP_TEST_REPO
$oldLog = $env:VIMP_RELEASE_FIXTURE_LOG
try {
  Add-Type -OutputAssembly (Join-Path $fixture 'gh.exe') -OutputType ConsoleApplication -TypeDefinition @'
using System;
using System.IO;
class Program {
    static int Main(string[] args) {
        File.AppendAllText(Environment.GetEnvironmentVariable("VIMP_RELEASE_FIXTURE_LOG"), String.Join(" ", args) + "\n");
        if (args.Length > 1 && args[0] == "release" && args[1] == "view") return 1;
        if (args.Length > 0 && args[0] == "api") Console.WriteLine("fixture release notes");
        return 0;
    }
}
'@
  $env:PATH = "$fixture;$oldPath"
  $env:RUNNER_TEMP = $fixture
  $env:VIMP_RELEASE_FIXTURE_LOG = Join-Path $fixture 'gh.log'
  New-Item -ItemType Directory -Path (Join-Path $fixture 'dist') | Out-Null
  [IO.File]::WriteAllText((Join-Path $fixture 'dist\SHA256SUMS.txt'), "fixture hash`n")
  Push-Location $fixture
  try {
    foreach ($test in @($true, $false)) {
      $env:VIMP_TEST_REPO = if ($test) { 'SirKingg/VI-MP' } else { '' }
      if (Test-Path $env:VIMP_RELEASE_FIXTURE_LOG) { Remove-Item -LiteralPath $env:VIMP_RELEASE_FIXTURE_LOG }
      & ([scriptblock]::Create($body))
      $calls = Get-Content $env:VIMP_RELEASE_FIXTURE_LOG
      $create = @($calls | Where-Object { $_ -like 'release create *' })
      if ($create.Count -ne 1 -or $create[0] -notmatch 'dist/VI-MP-v0.3.1-test.1-windows-x64.zip' -or
          $create[0] -notmatch 'dist/SHA256SUMS.txt') { throw 'Release assets were not passed to gh create.' }
      $notes = [IO.File]::ReadAllText((Join-Path $fixture 'notes.md'))
      if ($test) {
        if ($create[0] -match 'Setup' -or $create[0] -notmatch '--draft' -or
            $notes -notmatch 'Start-test-channel.ps1' -or $notes -notmatch 'before extracting' -or
            $notes -match 'download ``?VI-MP-Setup') { throw 'Test release is not ZIP-only and opt-in.' }
      } elseif ($create[0] -notmatch 'dist/VI-MP-Setup-v0.3.1-test.1-windows-x64.exe' -or
                $create[0] -match '--draft' -or $notes -notmatch 'VI-MP-Setup') {
        throw 'Official installer publication or notes changed.'
      }
    }
  } finally { Pop-Location }
  Write-Host 'Release publication fixture passed for test and official modes (mocked GitHub).'
} finally {
  $env:PATH = $oldPath
  $env:RUNNER_TEMP = $oldTemp
  $env:VIMP_TEST_REPO = $oldRepo
  $env:VIMP_RELEASE_FIXTURE_LOG = $oldLog
  Remove-Item -LiteralPath $fixture -Recurse -Force
}
