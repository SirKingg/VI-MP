# Updates and release channels

`vimp.exe` updates itself from this repo's GitHub releases (`cli/src/update.rs`). There are two channels:

| Channel | Built from | GitHub release | Tag | Who gets it |
|---|---|---|---|---|
| Stable (default) | `main` | a normal release ("Set as the latest release") | `v0.2.3` | everyone |
| Beta | `develop` | a **pre-release** ("Set as a pre-release") | `v0.2.3-beta.1`, `-beta.2`... | testers who pick Beta |
| Signed test (opt-in) | `SirKingg/VI-MP` test fork | a published release with a verified `SHA256SUMS.txt.sig` | `v0.3.1-test.2` or newer | only test-channel builds |

- Stable asks for `/releases/latest`, which GitHub never points at a pre-release or a draft.
- Beta asks for the last 30 releases (`/releases`) and takes the newest version of all, pre-releases
  included. When the stable `v0.2.3` comes out it is newer than every `v0.2.3-beta.N`, so testers land
  on it too.
- Versions compare as semver: `0.2.3-beta.1 < 0.2.3-beta.2 < 0.2.3-rc.1 < 0.2.3 < 0.2.4-beta.1`.
- Updates never go backwards: a tester on `0.2.3-beta.2` who goes back to Stable stays there until a stable
  version newer than that comes out (`0.2.3`). Picking a version (below) is what goes back.
- The signed test channel exists only in binaries built with the fork's repository and Ed25519 public key
  configured at build time. Official builds without those settings treat `update_channel=test` as Stable.
  Test releases are first built as drafts; only the separately verified and signed manifest should be attached
  before a maintainer publishes the release.

Testers pick Stable, Beta, or (on a test-channel build) Test in Settings > Updates > Channel, or with
`vimp config update_channel stable|beta|test`. `vimp update --beta` / `--stable` uses a channel for one run.

## Signed test channel (fork only)

The test binary asks only `SirKingg/VI-MP` for test releases. Its updater requires the release's `SHA256SUMS.txt`
and `SHA256SUMS.txt.sig`; it verifies the Ed25519 signature over the exact manifest bytes and tag before it
downloads the archive, then checks the archive SHA-256 before installation. Test archives must have a semver tag
above the official `v0.3.0` base (the port uses `v0.3.1-test.11`). Drafts are not installable. Test builds and
configurations are separate from the official Stable channel. The test release has no Setup installer: verify the
ZIP before extracting it into a separate folder, then use its bootstrap.

For first installation, obtain the public key from the release maintainer through a channel independent of the
downloaded archive, and verify its fingerprint separately. Do not treat the executable, public key, signature, or
hash carried only inside the same zip as a trust root. Before extracting, download the zip, `SHA256SUMS.txt`, and
its signature, then run `tools\test-channel.ps1` from a trusted source checkout. Obtain the expected full
commit SHA independently as well; do not infer it from the tag being verified:

```powershell
.\tools\test-channel.ps1 -Mode Verify -Tag v0.3.1-test.11 `
  -Zip .\VI-MP-v0.3.1-test.11-windows-x64.zip `
  -Sums .\SHA256SUMS.txt -Signature .\SHA256SUMS.txt.sig `
  -PublicKeyHex <independently-confirmed-64-hex-character-key> `
  -ExpectedCommit <independently-confirmed-40-character-commit-sha>
```

The command requires GitHub CLI and OpenSSL. It verifies the archive hash against the manifest, verifies the
GitHub attestation for the exact `SirKingg/VI-MP` release workflow, tag, and independently confirmed commit, and verifies the
Ed25519 signature. If you cannot obtain and independently confirm the key, do not install the test build.

The test release workflow creates drafts and never signs them. A maintainer downloads the draft zip and checksum
file, verifies their provenance and hash, then signs locally with the existing DPAPI CurrentUser-protected
32-byte Ed25519 seed kept outside the repository:

```powershell
.\tools\test-channel.ps1 -Mode Sign -Tag v0.3.1-test.11 `
  -Zip .\VI-MP-v0.3.1-test.11-windows-x64.zip -Sums .\SHA256SUMS.txt `
  -PublicKeyHex <independently-confirmed-public-key> `
  -ExpectedCommit <independently-confirmed-40-character-commit-sha> `
  -PrivateKey "$env:LOCALAPPDATA\VI-MP-TestSigning\SirKingg-VI-MP.dpapi"
```

Signing refuses a mismatched archive, tag, source workflow, commit, public key, or an existing signature; it only
writes `SHA256SUMS.txt.sig` locally. The script decrypts the seed only after verifying provenance into a restricted
temporary directory and removes it afterward; interruption or filesystem failure can leave a plaintext temporary
file, which must be handled securely. A PEM key can instead be selected explicitly with `-KeyFormat Pem`.
Upload that signature to the draft and publish only after reviewing the
verification output. Never put the private key in Git, GitHub variables/secrets, a release, a build runner, or the
test zip. No offline backup has been confirmed yet; create and verify one before any signing. Since the key is
compiled into clients, revocation is limited: retiring it requires a replacement client build, and old clients
cannot be remotely forced to forget the key.

Run `Start-test-channel.ps1` to launch the test copy (run it again for later sessions). On first use it copies the
existing `config.ini` to a separate `config-test.ini`, opts only that copy into Test with automatic updates, and
clears old pins/overrides only during that initialization. Later runs preserve your selected channel, update mode,
and version pin. To return to official Stable, set `update_channel stable`; this does not downgrade a newer test
binary automatically. Use `vimp update --to stable` to choose the currently available Stable version explicitly.
The bootstrap does not change the official config or publish anything.

## Picking a version (Stable, Staging, or one release)

To play on a server that runs another version, or to leave a beta for Stable at once, a player picks the
version to play: Settings > Updates > Version to play (the version in the footer opens it), "Play vX.Y.Z"
in the details of a server that runs another version, or `vimp update --to stable|staging|X.Y.Z`
(`vimp update --list` shows them). The pick is installed like an update (same SHA-256 checks), older than
this one or not, and VI:MP restarts on it.

- **Stable** / **Staging** (beta): the newest release of that channel. `update_channel` becomes `stable`
  or `beta`, so it keeps following that channel.
- **One version**: `update_pin=X.Y.Z` in config.ini, and nothing updates it away (the window says a newer
  one is out, status `pinned`). Because an older vimp.exe knows no pin, `auto_update=auto` becomes
  `notify` meanwhile (the old mode waits in `update_pin_mode`). The footer then reads "Pinned ·
  vX.Y.Z is out · Resume updates": Resume updates (also in Settings > Updates) takes the pin away, gives
  the mode back and checks again, so with auto the newest of the channel installs. Picking Stable or
  Staging again does the same; so does any other way of leaving that version (a pin that is not the
  running version is dropped when the window or `vimp update` starts, and only then: the window that
  installs the pick still runs as the version it was until it restarts, and must not take the new pin
  away).
- Releases older than 0.2.2 (`OLDEST_PICK` in `cli/src/update.rs`) cannot be picked: they have no updater,
  so VI:MP could not come back from them.
- The game's client (vimp.asi, ViceHook.dll in the layer's mods) follows on the next Connect, as after any
  update: a file that differs from the one beside vimp.exe is replaced, older or newer.

## Branches

```
feature branches ──> develop ──(beta pre-release v0.2.3-beta.N)──> testers
                        │
                        └──(merge when it is good)──> main ──(release v0.2.3)──> everyone
```

1. Features go into `develop`.
2. To hand testers a build: set `version` in `cli/Cargo.toml` (and `server`, `bot`) to `0.2.3-beta.1` (the
   next stable number with `-beta.N`; it is what the updater compares) and run `cargo update -w` so
   `Cargo.lock` follows, commit and push `develop`.
3. Fixes for testers: `-beta.2`, `-beta.3`... the same way.
4. When it is good: merge `develop` into `main`, set `version` to `0.2.3`, commit and push `main`.
   Stable and Beta both get it.

A push to `main` or `develop` that changes `version` in `cli/Cargo.toml` to one with no tag yet (or
pushing a tag `v<version>` by hand) runs `.github/workflows/release.yml` on GitHub: it builds everything on Windows
(`vimp.exe`, `vimp-server.exe`, `vimp-bot.exe`, `vimp.asi`, and ViceHook from `ACDevkit/vicehook` at a
pinned commit with `third_party/vicehook-patches` applied), runs the Rust tests, packs the zip with
`tools/package-release.ps1`, makes the tag `v<version>` on that commit and publishes the release with
the zip attached. A tag with a `-` suffix
becomes a pre-release; one without becomes a normal release marked latest. The tag must match
`version` in `cli/Cargo.toml`. Release notes come from `docs/releases/<tag>.md` if that file exists
(write it before tagging), otherwise GitHub writes them from the commits; the SHA-256 list is added
at the end. To change the ViceHook commit, edit `VICEHOOK_COMMIT` in the workflow.

The same zip can be built by hand: `tools\build.cmd <ViceHook folder>`, then
`tools\package-release.ps1 -Version 0.2.3 -ViceHook <ViceHook folder>` (the zip lands in `dist\`).

## What a release needs

- One asset named `*-windows-x64.zip`, with `vimp.exe` at its root or inside one folder (as
  `VI-MP-v0.2.3-windows-x64/`), and `SHA256SUMS.txt` beside it (the workflow uploads both).
- The installer `VI-MP-Setup-v<version>-windows-x64.exe` (docs/INSTALLER.md) is for new players
  (vimp.app/download hands it out). The updater never takes it: it does not end in `.zip`.
- Before installing, `vimp.exe` checks the zip's SHA-256 (worked out in `cli/src/update.rs`, no other program)
  against GitHub's digest of the asset and the zip's line in `SHA256SUMS.txt`. Both must agree when both are
  there; a release with neither is refused, and so is a file that does not match (it is deleted).
- Only HTTPS addresses under `https://github.com/bcortezf/VI-MP/releases/download/` are downloaded (GitHub's
  redirect to its download host must be HTTPS too), except in a test with `VIMP_UPDATE_URL` (below). Since
  0.2.9-beta.5 the repo's homes in the VI-MP organization are trusted too: `github.com/VI-MP/VI-MP/...` and, since
  the release after it, `github.com/VI-MP/vimp/...` (the name it keeps there).
- Updates replace the files beside `vimp.exe`. Never replaced: `config.ini`, `vimp.ini`, and any file
  already in the `server` folder (`server.cfg`, resources).
- A `vimp.exe` built in the repo (`target\release`) does not update itself.

## Testing an update without GitHub

`VIMP_UPDATE_URL` replaces the API address and `VIMP_FAKE_VERSION` the version vimp.exe believes it is:

```
set VIMP_UPDATE_URL=file:///C:/test/fake-api.json
set VIMP_FAKE_VERSION=0.2.0
vimp update
```

`fake-api.json` is one release object, or a list of them for Beta, with `tag_name`, `prerelease`, and an
asset with `name`, `size`, `digest` (`sha256:...`) and a `browser_download_url` (`file:///...` works, and so does
any host: only while `VIMP_UPDATE_URL` is set). It may also list a `SHA256SUMS.txt` asset. Without a SHA-256 the
update is refused, in a test too.
