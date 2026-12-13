//! The test channel's offline signing side (docs/UPDATES.md "Test channel"); run through tools/test-channel.ps1.
//!
//!   test_channel pubkey <key file>                         the public key to build into vimp.exe (VIMP_TEST_PUBKEY)
//!   test_channel sign <key file> <tag> <SHA256SUMS.txt>    writes SHA256SUMS.txt.sig beside it, then checks it
//!
//! The key file holds the 32-byte Ed25519 seed as 64 hex digits (tools/test-channel.ps1 keygen). It is read from
//! a file, never from the command line, and this tool writes it nowhere.

use ed25519_dalek::{Signer, SigningKey};
use std::path::Path;

#[path = "../src/testsig.rs"]
#[allow(dead_code)]
mod testsig;

fn key(path: &str) -> Result<SigningKey, String> {
    let text = std::fs::read_to_string(path).map_err(|e| format!("cannot read the key file: {e}"))?;
    let Some(mut seed) = testsig::hex_bytes::<32>(text.trim()) else {
        return Err("the key file is not 64 hex digits".into());
    };
    let k = SigningKey::from_bytes(&seed);
    seed.fill(0);
    Ok(k)
}

fn run(args: &[String]) -> Result<(), String> {
    match args {
        [cmd, k] if cmd == "pubkey" => {
            println!("{}", testsig::to_hex(key(k)?.verifying_key().as_bytes()));
            Ok(())
        }
        [cmd, k, tag, sums] if cmd == "sign" => {
            let k = key(k)?;
            let tag = tag.trim();
            if !tag.starts_with('v') || tag.len() > 40 || !tag.chars().all(|c| c.is_ascii_alphanumeric() || ".-+".contains(c)) {
                return Err(format!("{tag} is not a release tag such as v0.2.9-test.1"));
            }
            let body = std::fs::read(sums).map_err(|e| format!("cannot read {sums}: {e}"))?;
            if !String::from_utf8_lossy(&body).lines().any(|l| l.trim_end().ends_with("-windows-x64.zip")) {
                return Err(format!("{sums} lists no *-windows-x64.zip"));
            }
            let pubkey = *k.verifying_key().as_bytes();
            let sig = testsig::to_hex(&k.sign(&testsig::signed_message(tag, &body)).to_bytes());
            testsig::verify_signature(&pubkey, tag, &body, &sig)?;
            let out = Path::new(sums).with_file_name(testsig::SIG);
            std::fs::write(&out, format!("{sig}\n")).map_err(|e| format!("cannot write {}: {e}", out.display()))?;
            println!("{} for {tag} (public key {})", out.display(), testsig::to_hex(&pubkey));
            Ok(())
        }
        _ => Err("usage: test_channel pubkey <key file> | sign <key file> <tag> <SHA256SUMS.txt>".into()),
    }
}

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    if let Err(e) = run(&args) {
        eprintln!("test_channel: {e}");
        std::process::exit(1);
    }
}
