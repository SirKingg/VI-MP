//! Ed25519 signatures for the opt-in test update channel.

pub const SIG: &str = "SHA256SUMS.txt.sig";
const DOMAIN: &str = "VI-MP test channel v1\n";

fn hex_bytes<const N: usize>(s: &str) -> Option<[u8; N]> {
    if s.len() != N * 2 || !s.bytes().all(|b| b.is_ascii_hexdigit()) {
        return None;
    }
    let mut out = [0u8; N];
    for (i, b) in out.iter_mut().enumerate() {
        *b = u8::from_str_radix(&s[i * 2..i * 2 + 2], 16).ok()?;
    }
    Some(out)
}

pub fn public_key(hex: &str) -> Option<[u8; 32]> {
    let key = hex_bytes::<32>(hex.trim())?;
    ed25519_dalek::VerifyingKey::from_bytes(&key).ok()?;
    Some(key)
}

pub fn signed_message(tag: &str, sums: &[u8]) -> Vec<u8> {
    let mut message = Vec::with_capacity(DOMAIN.len() + tag.len() + sums.len() + 1);
    message.extend_from_slice(DOMAIN.as_bytes());
    message.extend_from_slice(tag.as_bytes());
    message.push(b'\n');
    message.extend_from_slice(sums);
    message
}

pub fn verify_signature(
    key: &[u8; 32],
    tag: &str,
    sums: &[u8],
    signature: &str,
) -> Result<(), String> {
    let signature = hex_bytes::<64>(signature.trim())
        .ok_or_else(|| format!("{SIG} is not 128 hex digits: not installed"))?;
    let key = ed25519_dalek::VerifyingKey::from_bytes(key)
        .map_err(|_| format!("{SIG} public key is invalid: not installed"))?;
    let signature = ed25519_dalek::Signature::from_bytes(&signature);
    key.verify_strict(&signed_message(tag, sums), &signature)
        .map_err(|_| format!("{SIG} is not the test channel signature for {tag}: not installed"))
}

#[cfg(test)]
mod tests {
    use super::*;
    use ed25519_dalek::{Signer, SigningKey};

    #[test]
    fn signatures_bind_key_tag_and_exact_manifest_bytes() {
        let signing = SigningKey::from_bytes(&[7; 32]);
        let key = *signing.verifying_key().as_bytes();
        let sums = b"abc  VI-MP-v0.3.1-test.1-windows-x64.zip\n";
        let sig = signing
            .sign(&signed_message("v0.3.1-test.1", sums))
            .to_bytes();
        let sig = sig.iter().map(|b| format!("{b:02x}")).collect::<String>();

        assert!(verify_signature(&key, "v0.3.1-test.1", sums, &sig).is_ok());
        assert!(verify_signature(&key, "v0.3.1-test.2", sums, &sig).is_err());
        assert!(verify_signature(&key, "v0.3.1-test.1", b"changed", &sig).is_err());
        assert!(verify_signature(&[0; 32], "v0.3.1-test.1", sums, &sig).is_err());
        assert!(verify_signature(&key, "v0.3.1-test.1", sums, "bad").is_err());
    }
}
