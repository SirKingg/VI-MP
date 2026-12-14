param(
  [ValidateSet('Verify', 'Sign')][string]$Mode = 'Verify',
  [Parameter(Mandatory)][string]$Tag,
  [Parameter(Mandatory)][string]$Zip,
  [Parameter(Mandatory)][string]$Sums,
  [Parameter(Mandatory)][string]$PublicKeyHex,
  [Parameter(Mandatory)][string]$ExpectedCommit,
  [string]$Signature,
  [string]$Repo = 'SirKingg/VI-MP',
  [string]$PrivateKey,
  [ValidateSet('DpapiSeed', 'Pem')][string]$KeyFormat = 'DpapiSeed'
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

if ($Tag -notmatch '^v(\d+\.\d+\.\d+)-test\.\d+$' -or [version]$Matches[1] -le [version]'0.3.0') {
  throw "Refusing non-test or non-increasing tag '$Tag'; expected vX.Y.Z-test.N above v0.3.0."
}
if ($Repo -ne 'SirKingg/VI-MP') { throw "This tool is restricted to the authorized test fork SirKingg/VI-MP, not $Repo." }
$Zip = (Resolve-Path -LiteralPath $Zip).Path
$Sums = (Resolve-Path -LiteralPath $Sums).Path
if (-not $Signature) { $Signature = "$Sums.sig" }
if ($Mode -eq 'Verify') { $Signature = (Resolve-Path -LiteralPath $Signature).Path }
if ($Mode -eq 'Sign' -and -not $PrivateKey) { throw 'Sign mode requires a local private key path.' }
if ($Mode -eq 'Sign' -and -not (Test-Path -LiteralPath $PrivateKey -PathType Leaf)) { throw "Private key not found: $PrivateKey" }
if ($Mode -eq 'Sign') {
  if (Test-Path -LiteralPath $Signature) { throw "Refusing to overwrite an existing signature: $Signature" }
  $keyPath = [IO.Path]::GetFullPath($PrivateKey)
  $rootPath = [IO.Path]::GetFullPath($root).TrimEnd('\') + '\'
  if ($keyPath.StartsWith($rootPath, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'The signing key must be stored outside the repository/worktree.'
  }
}

$gh = (Get-Command gh.exe -ErrorAction Stop).Source
$openssl = (Get-Command openssl.exe -ErrorAction Stop).Source
if ($PublicKeyHex -notmatch '^[0-9a-fA-F]{64}$') { throw 'PublicKeyHex must be the independently confirmed 32-byte Ed25519 key in hex.' }
if ($ExpectedCommit -notmatch '^[0-9a-fA-F]{40}$') { throw 'ExpectedCommit must be an independently confirmed full 40-digit Git commit SHA.' }
$ExpectedCommit = $ExpectedCommit.ToLowerInvariant()

$zipName = [IO.Path]::GetFileName($Zip)
$sumText = [IO.File]::ReadAllText($Sums)
$sumMatches = [regex]::Matches($sumText, "(?im)^([0-9a-f]{64})[ `t]+\*?" + [regex]::Escape($zipName) + '[ `t]*\r?$')
if ($sumMatches.Count -ne 1) { throw "Expected exactly one SHA-256 line for $zipName in $Sums." }
$expectedHash = $sumMatches[0].Groups[1].Value.ToLowerInvariant()
$actualHash = (Get-FileHash -LiteralPath $Zip -Algorithm SHA256).Hash.ToLowerInvariant()
if ($expectedHash -ne $actualHash) { throw "Archive hash mismatch: manifest=$expectedHash, file=$actualHash." }

$commit = & $gh api "repos/$Repo/commits/$Tag" --jq .sha
if ($LASTEXITCODE -ne 0 -or $commit -notmatch '^[0-9a-fA-F]{40}$') { throw "Could not resolve $Repo tag $Tag to a commit." }
$commit = $commit.Trim().ToLowerInvariant()
if ($commit -ne $ExpectedCommit) { throw "Tag $Tag resolves to $commit, not the independently expected commit $ExpectedCommit." }
& $gh attestation verify $Zip --repo $Repo --signer-workflow "$Repo/.github/workflows/release.yml" `
  --source-digest $ExpectedCommit --source-ref "refs/tags/$Tag" --deny-self-hosted-runners
if ($LASTEXITCODE -ne 0) { throw 'GitHub build provenance verification failed; refusing to sign or accept this archive.' }

$temp = Join-Path ([IO.Path]::GetTempPath()) ("vimp-test-channel-" + [guid]::NewGuid().ToString('N'))
$sid = [Security.Principal.WindowsIdentity]::GetCurrent().User
$security = New-Object Security.AccessControl.DirectorySecurity
$security.SetOwner($sid)
$security.SetAccessRuleProtection($true, $false)
$inherit = [Security.AccessControl.InheritanceFlags]'ContainerInherit, ObjectInherit'
$rule = New-Object Security.AccessControl.FileSystemAccessRule($sid, 'FullControl', $inherit, 'None', 'Allow')
$security.AddAccessRule($rule)
if (Test-Path -LiteralPath $temp) { throw 'Refusing to use an existing temporary directory.' }
[IO.Directory]::CreateDirectory($temp, $security) | Out-Null
try {
  $actualAcl = Get-Acl -LiteralPath $temp
  $access = $actualAcl.GetAccessRules($true, $true, [Security.Principal.SecurityIdentifier])
  if (-not $actualAcl.AreAccessRulesProtected -or $actualAcl.GetOwner([Security.Principal.SecurityIdentifier]) -ne $sid -or
      @($access | Where-Object { $_.AccessControlType -eq 'Allow' -and $_.IdentityReference -ne $sid }).Count -ne 0) {
    throw 'Could not verify the restricted temporary directory ACL; no key was decrypted.'
  }
  $messagePath = Join-Path $temp 'signed-message.bin'
  $signaturePath = Join-Path $temp 'signature.bin'
  $publicDerPath = Join-Path $temp 'public.der'
  $publicPemPath = Join-Path $temp 'public.pem'
  $prefix = [Text.Encoding]::UTF8.GetBytes("VI-MP test channel v1`n$Tag`n")
  $sumsBytes = [IO.File]::ReadAllBytes($Sums)
  $message = New-Object 'System.Byte[]' ($prefix.Length + $sumsBytes.Length)
  [Array]::Copy($prefix, 0, $message, 0, $prefix.Length)
  [Array]::Copy($sumsBytes, 0, $message, $prefix.Length, $sumsBytes.Length)
  [IO.File]::WriteAllBytes($messagePath, $message)

  if ($Mode -eq 'Sign') {
    $privateKeyPath = [IO.Path]::GetFullPath($PrivateKey)
    if ($KeyFormat -eq 'DpapiSeed') {
      Add-Type -AssemblyName System.Security
      $seed = $null
      $der = $null
      try {
        $protected = [IO.File]::ReadAllBytes($privateKeyPath)
        $seed = [Security.Cryptography.ProtectedData]::Unprotect($protected, $null, [Security.Cryptography.DataProtectionScope]::CurrentUser)
        if ($seed.Length -ne 32) { throw 'DPAPI key must contain a 32-byte Ed25519 seed.' }
        $prefix = [byte[]](0x30, 0x2e, 0x02, 0x01, 0x00, 0x30, 0x05, 0x06, 0x03, 0x2b, 0x65, 0x70, 0x04, 0x22, 0x04, 0x20)
        $der = New-Object 'System.Byte[]' ($prefix.Length + $seed.Length)
        [Array]::Copy($prefix, 0, $der, 0, $prefix.Length)
        [Array]::Copy($seed, 0, $der, $prefix.Length, $seed.Length)
        $privateKeyPath = Join-Path $temp 'private.der'
        [IO.File]::WriteAllBytes($privateKeyPath, $der)
      } finally {
        if ($null -ne $seed) { [Array]::Clear($seed, 0, $seed.Length) }
        if ($null -ne $der) { [Array]::Clear($der, 0, $der.Length) }
      }
    }
    $actualPublicPath = Join-Path $temp 'actual-public.der'
    $keyArgs = if ($KeyFormat -eq 'DpapiSeed') { @('-inform', 'DER') } else { @() }
    & $openssl pkey -in $privateKeyPath @keyArgs -pubout -outform DER -out $actualPublicPath
    if ($LASTEXITCODE -ne 0) { throw 'OpenSSL could not read the supplied signing key.' }
    $actualPublic = [IO.File]::ReadAllBytes($actualPublicPath)
    if ($actualPublic.Length -lt 32) { throw 'The signing key did not yield an Ed25519 public key.' }
    $actualPublicHex = -join ($actualPublic[($actualPublic.Length - 32)..($actualPublic.Length - 1)] | ForEach-Object { $_.ToString('x2') })
    if ($actualPublicHex -ne $PublicKeyHex.ToLowerInvariant()) { throw 'The signing key does not match the independently configured test-channel public key.' }
    $signKeyArgs = if ($KeyFormat -eq 'DpapiSeed') { @('-keyform', 'DER') } else { @() }
    & $openssl pkeyutl -sign -rawin -inkey $privateKeyPath @signKeyArgs -in $messagePath -out $signaturePath
    if ($LASTEXITCODE -ne 0) { throw 'OpenSSL signing failed.' }
    $sigBytes = [IO.File]::ReadAllBytes($signaturePath)
    if ($sigBytes.Length -ne 64) { throw "Expected a 64-byte Ed25519 signature, got $($sigBytes.Length)." }
    $sigHex = -join ($sigBytes | ForEach-Object { $_.ToString('x2') })
  } else {
    $sigHex = ([IO.File]::ReadAllText($Signature)).Trim()
    if ($sigHex -notmatch '^[0-9a-fA-F]{128}$') { throw 'The signature must contain exactly 128 hexadecimal digits.' }
    $sigBytes = New-Object 'System.Byte[]' 64
    for ($i = 0; $i -lt 64; $i++) { $sigBytes[$i] = [Convert]::ToByte($sigHex.Substring($i * 2, 2), 16) }
    [IO.File]::WriteAllBytes($signaturePath, $sigBytes)

    $rawKey = New-Object 'System.Byte[]' 32
    for ($i = 0; $i -lt 32; $i++) { $rawKey[$i] = [Convert]::ToByte($PublicKeyHex.Substring($i * 2, 2), 16) }
    $spkiPrefix = [byte[]](0x30, 0x2a, 0x30, 0x05, 0x06, 0x03, 0x2b, 0x65, 0x70, 0x03, 0x21, 0x00)
    $publicDer = New-Object 'System.Byte[]' ($spkiPrefix.Length + $rawKey.Length)
    [Array]::Copy($spkiPrefix, 0, $publicDer, 0, $spkiPrefix.Length)
    [Array]::Copy($rawKey, 0, $publicDer, $spkiPrefix.Length, $rawKey.Length)
    [IO.File]::WriteAllBytes($publicDerPath, $publicDer)
    & $openssl pkey -pubin -inform DER -in $publicDerPath -out $publicPemPath
    if ($LASTEXITCODE -ne 0) { throw 'OpenSSL could not parse the independently supplied public key.' }
  }

  if ($Mode -eq 'Sign') {
    & $openssl pkey -in $privateKeyPath @keyArgs -pubout -out $publicPemPath
    if ($LASTEXITCODE -ne 0) { throw 'OpenSSL could not derive the signing public key.' }
  }
  & $openssl pkeyutl -verify -pubin -inkey $publicPemPath -rawin -in $messagePath -sigfile $signaturePath
  if ($LASTEXITCODE -ne 0) { throw 'Ed25519 signature verification failed.' }

  if ($Mode -eq 'Sign') {
    if (Test-Path -LiteralPath $Signature) { throw "Refusing to overwrite an existing signature: $Signature" }
    $sigHex = -join ([IO.File]::ReadAllBytes($signaturePath) | ForEach-Object { $_.ToString('x2') })
    [IO.File]::WriteAllText($Signature, "$sigHex`n", (New-Object Text.UTF8Encoding $false))
    Write-Host "Verified provenance, archive SHA-256, and local Ed25519 signature. Signature written to $Signature; nothing was uploaded or published."
  } else {
    Write-Host "Verified provenance, archive SHA-256, and Ed25519 signature for $Tag."
  }
} finally {
  Remove-Item -LiteralPath $temp -Recurse -Force
}
