# Updates and release channels

`vimp.exe` updates itself from this repo's GitHub releases (`cli/src/update.rs`). There are two channels:

| Channel | Built from | GitHub release | Tag | Who gets it |
|---|---|---|---|---|
| Stable (default) | `main` | a normal release ("Set as the latest release") | `v0.2.3` | everyone |
| Beta | `develop` | a **pre-release** ("Set as a pre-release") | `v0.2.3-beta.1`, `-beta.2`... | testers who pick Beta |

- Stable asks for `/releases/latest`, which GitHub never points at a pre-release or a draft.
- Beta asks for the last 30 releases (`/releases`) and takes the newest version of all, pre-releases
  included. When the stable `v0.2.3` comes out it is newer than every `v0.2.3-beta.N`, so testers land
  on it too.
- Versions compare as semver: `0.2.3-beta.1 < 0.2.3-beta.2 < 0.2.3-rc.1 < 0.2.3 < 0.2.4-beta.1`.
- Updates never go backwards: a tester on `0.2.3-beta.2` who goes back to Stable stays there until a stable
  version newer than that comes out (`0.2.3`). Picking a version (below) is what goes back.

Testers pick the channel in Settings > Updates > Channel, or with `vimp config update_channel beta`
(`stable` to go back). `vimp update --beta` / `--stable` uses a channel for one run.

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
  `notify` meanwhile (the old mode waits in `update_pin_mode`). Picking Stable or Staging again takes the
  pin away and gives the mode back; so does any other way of leaving that version (a pin that is not the
  running version is dropped when the window or `vimp update` starts).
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

A test-channel release (below) needs its signature in a test too: `VIMP_UPDATE_URL` only lifts the address check.

## Test channel (a fork's signed builds, opt-in)

A fork can hand its own builds to the players who ask for them, without touching Stable or Beta. Its
`vimp.exe` is built with two repository variables (Settings > Secrets and variables > Actions > Variables):

| Variable | Value |
|---|---|
| `VIMP_TEST_REPO` | the fork, `owner/repo` (public, so its releases can be downloaded) |
| `VIMP_TEST_PUBKEY` | the Ed25519 public key, 64 hex digits (`tools\test-channel.ps1 pubkey`) |

Both are compiled in (`option_env!`, `cli/src/update.rs`); if either is missing or invalid there is no test
channel, as in official builds. With them:

- `update_channel=test` (`vimp config update_channel test`, or Settings > Updates > Channel once it is set) asks
  that fork's last 30 releases, pre-releases included, and takes the newest version. Nothing else changes for a
  player who does not opt in: the official channels and their trusted addresses are the same.
- Its files are only downloaded from `https://github.com/<VIMP_TEST_REPO>/releases/download/`, and a release is
  installed only with `SHA256SUMS.txt` and `SHA256SUMS.txt.sig` beside the zip: the signature (128 hex digits) is
  checked (`verify_strict`) over `"VI-MP test channel v1\n" + tag + "\n" + SHA256SUMS.txt`, then the zip's
  SHA-256 must be the one in that list (and GitHub's digest must agree). No signature, a bad one, another tag's,
  or a changed list: nothing is installed.
- Versions for the SirKingg fork: `0.2.10-test.1`, `-test.2`... They exceed `0.2.9`, so a server whose minimum
  client version is `0.2.9` accepts them without changing that policy. Protocol 2 is unchanged. A stable
  `0.2.10` is newer than all of them; returning to official `0.2.9` uses the explicit Stable pick.

### Keys

On the owner's own machine, never in CI (the private key must not be a GitHub secret):

```
tools\test-channel.ps1 keygen -Key D:\keys\vimp-test-channel.dpapi
tools\test-channel.ps1 pubkey -Key D:\keys\vimp-test-channel.dpapi   # -> VIMP_TEST_PUBKEY
```

The `.dpapi` key is encrypted by Windows DPAPI for the current Windows user and has no inherited file access
(`icacls`). Signing decrypts it into a restricted temporary file beside the key, removed in a `finally` block.
If the signing process is killed, inspect that directory for leftover `vimp-signing-*.key` files before sharing
or backing it up. Other extensions retain the original plaintext seed format, with the same restricted ACL.
DPAPI does not protect against a process running as the same Windows user. A `.dpapi` copy alone is not a
portable recovery backup: losing the Windows profile can make it unreadable. Arrange an encrypted offline
backup and its recovery procedure before relying on this channel long-term; never put the private key in CI,
GitHub secrets, the fork or a release.

### Releasing

1. In the fork, set `version` in `cli/Cargo.toml` to `0.2.9-test.N` (`cargo update -w`), push `main` or `develop`.
   With `VIMP_TEST_REPO` set, `release.yml` creates the release as a **draft**, which no updater sees.
2. Download its `SHA256SUMS.txt`, check it lists the zip you expect, then sign it and add the signature:
   ```
   gh release download v0.2.9-test.N -R owner/repo -p SHA256SUMS.txt -D sign
   tools\test-channel.ps1 sign -Key D:\keys\vimp-test-channel.key -Tag v0.2.9-test.N -Sums sign\SHA256SUMS.txt
   gh release upload v0.2.9-test.N sign\SHA256SUMS.txt.sig -R owner/repo
   gh release edit v0.2.9-test.N --draft=false --prerelease -R owner/repo
   ```

### Joining, leaving, revoking

- **First install** is by hand: the auto-update of an official `vimp.exe` never fetches the fork. Verify the
  fork's zip against the signed `SHA256SUMS.txt` and an independently obtained public key, then extract it into
  a separate folder, not over the official installation. Run `Start-test-channel.ps1` from that folder only
  when you opt in. It copies your existing launcher configuration into `config-test.ini` on first use, then
  sets `update_channel=test` and `auto_update=auto` there, clears version pins and old client-binary overrides,
  and starts the launcher with that private configuration. Other settings and the original configuration stay
  intact. Use this script each time; launching the executable directly may use the official configuration.
  `-UpdateOnly` performs the normal signed update without opening the window.
- **Back to official**: `vimp update --to stable` installs the latest official release (older or not) and removes
  `update_channel` (Stable); its `vimp.exe` has no test channel. The game client follows on the next Connect.
- **Revoking**: a `vimp.exe` cannot revoke its own key. If the key leaks, stop publishing on the fork, tell the
  testers to run `vimp update --to stable`, and hand out a build with a new key by hand. Deleting or drafting
  releases on the fork stops new installs, since only published releases are seen.
- Network compatibility depends on the protocol version, not on the package version: a test build can play on
  a 0.2.9 server only if it keeps its protocol.
