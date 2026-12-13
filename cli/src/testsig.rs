//! The test channel's Ed25519 signature of a release's SHA256SUMS.txt (docs/UPDATES.md "Test channel").
//!
//! Used by vimp.exe to check (`update.rs`) and by the offline signing tool (`cli/examples/test_channel.rs`), so
//! both sign and check exactly the same bytes. No other module of the crate is used here.

/// The checksum list's signature beside it in a test release: the Ed25519 signature as 128 hex digits.
pub const SIG: &str = "SHA256SUMS.txt.sig";

/// What is signed: this line, the release's tag and a newline, then the exact bytes of SHA256SUMS.txt (so a
/// signature cannot be moved onto another tag or used for anything else).
pub const SIG_DOMAIN: &str = "VI-MP test channel v1\n";

pub fn hex_bytes<const N: usize>(s: &str) -> Option<[u8; N]> {
    if s.len() != N * 2 || !s.bytes().all(|b| b.is_ascii_hexdigit()) {
        return None;
    }
    let mut out = [0u8; N];
    for (i, b) in out.iter_mut().enumerate() {
        *b = u8::from_str_radix(&s[i * 2..i * 2 + 2], 16).ok()?;
    }
    Some(out)
}

pub fn to_hex(b: &[u8]) -> String {
    b.iter().map(|x| format!("{x:02x}")).collect()
}

/// A public key given as 64 hex digits, if it is a valid Ed25519 point.
pub fn public_key(hex: &str) -> Option<[u8; 32]> {
    let key = hex_bytes::<32>(hex.trim())?;
    ed25519_dalek::VerifyingKey::from_bytes(&key).ok()?;
    Some(key)
}

/// The bytes the test channel's key signs for one release.
pub fn signed_message(tag: &str, sums: &[u8]) -> Vec<u8> {
    let mut m = Vec::with_capacity(SIG_DOMAIN.len() + tag.len() + 1 + sums.len());
    m.extend_from_slice(SIG_DOMAIN.as_bytes());
    m.extend_from_slice(tag.as_bytes());
    m.push(b'\n');
    m.extend_from_slice(sums);
    m
}

/// Whether `sig` (the text of SHA256SUMS.txt.sig) is the key's signature of `sums` for `tag`.
pub fn verify_signature(key: &[u8; 32], tag: &str, sums: &[u8], sig: &str) -> Result<(), String> {
    let bad = |why: &str| Err(format!("{SIG} {why}: not installed"));
    let Some(sig) = hex_bytes::<64>(sig.trim()) else { return bad("is not 128 hex digits") };
    let Ok(key) = ed25519_dalek::VerifyingKey::from_bytes(key) else { return bad("cannot be checked (bad key)") };
    let sig = ed25519_dalek::Signature::from_bytes(&sig);
    match key.verify_strict(&signed_message(tag, sums), &sig) {
        Ok(()) => Ok(()),
        Err(_) => bad(&format!("is not the test channel's signature of SHA256SUMS.txt for {tag}")),
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use ed25519_dalek::{Signer, SigningKey};

    #[test]
    fn signatures_bind_key_tag_and_list() {
        let k = SigningKey::from_bytes(&[7u8; 32]);
        let pubkey = *k.verifying_key().as_bytes();
        let sums = b"abc  VI-MP-v0.2.9-test.1-windows-x64.zip\n";
        let sig = to_hex(&k.sign(&signed_message("v0.2.9-test.1", sums)).to_bytes());
        assert!(verify_signature(&pubkey, "v0.2.9-test.1", sums, &sig).is_ok());
        assert!(verify_signature(&pubkey, "v0.2.9-test.1", sums, &format!("{}\r\n", sig.to_uppercase())).is_ok());
        assert!(verify_signature(&pubkey, "v0.2.9-test.2", sums, &sig).is_err(), "another tag");
        assert!(verify_signature(&pubkey, "v0.2.9-test.1", b"abd  VI-MP-v0.2.9-test.1-windows-x64.zip\n", &sig).is_err());
        let other = *SigningKey::from_bytes(&[8u8; 32]).verifying_key().as_bytes();
        assert!(verify_signature(&other, "v0.2.9-test.1", sums, &sig).is_err(), "another key");
        assert!(verify_signature(&pubkey, "v0.2.9-test.1", sums, "").is_err());
        assert!(verify_signature(&pubkey, "v0.2.9-test.1", sums, &sig[..126]).is_err());
        assert_eq!(public_key(&to_hex(&pubkey)), Some(pubkey));
        assert_eq!(public_key("zz"), None);
    }
}
