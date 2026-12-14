$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$script = Join-Path $PSScriptRoot 'test-channel.ps1'
$fixture = Join-Path ([IO.Path]::GetTempPath()) ("vimp-signing-fixture-" + [guid]::NewGuid().ToString('N'))
$sid = [Security.Principal.WindowsIdentity]::GetCurrent().User
$acl = New-Object Security.AccessControl.DirectorySecurity
$acl.SetOwner($sid)
$acl.SetAccessRuleProtection($true, $false)
$inherit = [Security.AccessControl.InheritanceFlags]'ContainerInherit, ObjectInherit'
$acl.AddAccessRule((New-Object Security.AccessControl.FileSystemAccessRule($sid, 'FullControl', $inherit, 'None', 'Allow')))
[IO.Directory]::CreateDirectory($fixture, $acl) | Out-Null
$oldPath = $env:PATH
$oldTemp = $env:TEMP
$oldGhLog = $env:VIMP_FIXTURE_GH_LOG
$oldGhCommit = $env:VIMP_FIXTURE_GH_COMMIT
$oldGhFail = $env:VIMP_FIXTURE_GH_FAIL
try {
  Add-Type -AssemblyName System.Security
  $fakeGh = Join-Path $fixture 'gh.exe'
  Add-Type -OutputAssembly $fakeGh -OutputType ConsoleApplication -TypeDefinition @'
using System;
using System.IO;
class Program {
    static int Main(string[] args) {
        File.AppendAllText(Environment.GetEnvironmentVariable("VIMP_FIXTURE_GH_LOG"), String.Join(" ", args) + "\n");
        if (args.Length > 0 && args[0] == "api") {
            Console.WriteLine(Environment.GetEnvironmentVariable("VIMP_FIXTURE_GH_COMMIT"));
            return 0;
        }
        return Environment.GetEnvironmentVariable("VIMP_FIXTURE_GH_FAIL") == "1" ? 1 : 0;
    }
}
'@
  $openssl = (Get-Command openssl.exe -ErrorAction Stop).Source
  $seed = [byte[]](1..32)
  $protected = [Security.Cryptography.ProtectedData]::Protect($seed, $null, [Security.Cryptography.DataProtectionScope]::CurrentUser)
  $key = Join-Path $fixture 'fixture.dpapi'
  [IO.File]::WriteAllBytes($key, $protected)
  $prefix = [byte[]](0x30, 0x2e, 0x02, 0x01, 0x00, 0x30, 0x05, 0x06, 0x03, 0x2b, 0x65, 0x70, 0x04, 0x22, 0x04, 0x20)
  $der = New-Object 'System.Byte[]' ($prefix.Length + $seed.Length)
  [Array]::Copy($prefix, $der, $prefix.Length)
  [Array]::Copy($seed, 0, $der, $prefix.Length, $seed.Length)
  [Array]::Clear($seed, 0, $seed.Length)
  $derPath = Join-Path $fixture 'fixture.der'
  [IO.File]::WriteAllBytes($derPath, $der)
  [Array]::Clear($der, 0, $der.Length)
  $publicPath = Join-Path $fixture 'public.der'
  & $openssl pkey -inform DER -in $derPath -pubout -outform DER -out $publicPath
  if ($LASTEXITCODE) { throw 'Fixture public key derivation failed.' }
  $pem = Join-Path $fixture 'fixture.pem'
  & $openssl pkey -inform DER -in $derPath -out $pem
  if ($LASTEXITCODE) { throw 'Fixture PEM conversion failed.' }
  Remove-Item -LiteralPath $derPath -Force
  $public = [IO.File]::ReadAllBytes($publicPath)
  $publicHex = -join ($public[($public.Length - 32)..($public.Length - 1)] | ForEach-Object { $_.ToString('x2') })
  $zip = Join-Path $fixture 'VI-MP-v0.3.1-test.1-windows-x64.zip'
  $sums = Join-Path $fixture 'SHA256SUMS.txt'
  $signature = "$sums.sig"
  [IO.File]::WriteAllText($zip, 'fixture archive')
  [IO.File]::WriteAllText($sums, "$((Get-FileHash $zip -Algorithm SHA256).Hash.ToLowerInvariant())  $([IO.Path]::GetFileName($zip))`n")
  $env:VIMP_FIXTURE_GH_LOG = Join-Path $fixture 'gh.log'
  $env:VIMP_FIXTURE_GH_COMMIT = '1111111111111111111111111111111111111111'
  $env:VIMP_FIXTURE_GH_FAIL = '0'
  $env:PATH = "$fixture;$oldPath"
  $env:TEMP = $fixture
  $arguments = @{
    Tag = 'v0.3.1-test.1'; Zip = $zip; Sums = $sums; Signature = $signature
    PublicKeyHex = $publicHex; ExpectedCommit = $env:VIMP_FIXTURE_GH_COMMIT
  }
  function Expect-Failure([scriptblock]$action, [string]$case, [string]$expected) {
    $failed = $false
    try { & $action } catch {
      if ($_.Exception.Message -notmatch $expected) { throw "Unexpected error in ${case}: $($_.Exception.Message)" }
      $failed = $true
    }
    if (-not $failed) { throw "Expected failure: $case" }
  }

  $wrong = '2222222222222222222222222222222222222222'
  $wrongCommit = $arguments.Clone()
  $wrongCommit.ExpectedCommit = $wrong
  Expect-Failure { & $script @wrongCommit -Mode Sign -PrivateKey $key } 'unexpected tag commit' 'not the independently expected commit'
  if ((Get-Content $env:VIMP_FIXTURE_GH_LOG) -match '^attestation ') { throw 'Attestation ran before rejecting the moved tag.' }
  $env:VIMP_FIXTURE_GH_FAIL = '1'
  Expect-Failure { & $script @arguments -Mode Sign -PrivateKey $key } 'failed provenance' 'provenance verification failed'
  $env:VIMP_FIXTURE_GH_FAIL = '0'
  if (Test-Path $signature) { throw 'A signature was created after a failed check.' }
  $wrongKey = $arguments.Clone()
  $wrongKey.PublicKeyHex = '00' * 32
  Expect-Failure { & $script @wrongKey -Mode Sign -PrivateKey $key } 'wrong key' 'does not match'
  & $script @arguments -Mode Sign -PrivateKey $key
  & $script @arguments -Mode Verify
  $pemArgs = $arguments.Clone()
  $pemArgs.Signature = Join-Path $fixture 'pem.sig'
  & $script @pemArgs -Mode Sign -PrivateKey $pem -KeyFormat Pem
  & $script @pemArgs -Mode Verify
  $shortKey = Join-Path $fixture 'short.dpapi'
  [IO.File]::WriteAllBytes($shortKey, [Security.Cryptography.ProtectedData]::Protect([byte[]](1..31), $null, [Security.Cryptography.DataProtectionScope]::CurrentUser))
  $shortArgs = $arguments.Clone()
  $shortArgs.Signature = Join-Path $fixture 'short.sig'
  Expect-Failure { & $script @shortArgs -Mode Sign -PrivateKey $shortKey } 'invalid DPAPI seed length' '32-byte'
  $calls = Get-Content $env:VIMP_FIXTURE_GH_LOG
  if (-not ($calls -match ('--source-digest ' + $env:VIMP_FIXTURE_GH_COMMIT + ' --source-ref refs/tags/v0.3.1-test.1 --deny-self-hosted-runners'))) {
    throw 'Attestation did not use the expected commit and tag.'
  }
  Expect-Failure { & $script @arguments -Mode Sign -PrivateKey $key } 'signature overwrite' 'overwrite'
  [IO.File]::WriteAllText($zip, 'modified archive')
  Expect-Failure { & $script @arguments -Mode Verify } 'modified archive' 'hash mismatch'
  [IO.File]::WriteAllText($zip, 'fixture archive')
  [IO.File]::WriteAllText($signature, ('00' * 64))
  Expect-Failure { & $script @arguments -Mode Verify } 'modified signature' 'signature verification failed'
  if (Get-ChildItem -LiteralPath $fixture -Directory -Filter 'vimp-test-channel-*') { throw 'Temporary signing directory was not removed.' }
  Write-Host 'DPAPI signing fixture passed (mocked GitHub; no actual provenance checked).'
} finally {
  $env:PATH = $oldPath
  $env:TEMP = $oldTemp
  $env:VIMP_FIXTURE_GH_LOG = $oldGhLog
  $env:VIMP_FIXTURE_GH_COMMIT = $oldGhCommit
  $env:VIMP_FIXTURE_GH_FAIL = $oldGhFail
  Remove-Item -LiteralPath $fixture -Recurse -Force
}
