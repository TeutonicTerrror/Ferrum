// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
use crate::download;
use crate::paths;
use base64::Engine;
use base64::engine::general_purpose::STANDARD;
use p256::ecdsa::signature::Signer;
use p256::ecdsa::{Signature, SigningKey};
use p256::pkcs8::{DecodePrivateKey, EncodePrivateKey, LineEnding};
use serde_json::{Map, Value, json};
use std::fs;
use std::io::Read;
use std::path::PathBuf;
use std::thread::sleep;
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};
const CLIENT: &str = "0000000048183522";
const SCOPE: &str = "service::user.auth.xboxlive.com::MBI_SSL";
const CONNECT: &str = "https://login.live.com/oauth20_connect.srf";
const TOKEN: &str = "https://login.live.com/oauth20_token.srf";
const LIVE: &str = "http://xboxlive.com";
const SERVICES: [(&str, &str, bool); 4] = [
    ("sisu", "https://b980a380.minecraft.playfabapi.com/", true),
    ("mp", "https://multiplayer.minecraft.net/", true),
    ("realms", "https://pocket.realms.minecraft.net/", true),
    ("lic", "http://licensing.xboxlive.com", false),
];
const EXPIRING: [&str; 6] = ["device_token", "user_token", "xbl_token", "sisu", "mp", "realms"];
const EPOCHS: [&str; 7] = ["user_token", "xbl_token", "achievements", "sisu", "mp", "realms", "lic"];
pub struct Code {
    pub user: String,
    pub address: String,
    secret: String,
    interval: Duration,
    lifetime: Duration,
}
pub struct Session {
    pub file: PathBuf,
    pub refresh: String,
}
struct Identity {
    key: SigningKey,
    id: String,
}
fn token_file() -> PathBuf {
    paths::account("token.json")
}
fn session_file() -> PathBuf {
    paths::account("device.json")
}
fn read(path: PathBuf) -> Value {
    fs::read_to_string(path).ok().and_then(|text| serde_json::from_str(&text).ok()).unwrap_or_default()
}
fn string(value: &Value) -> Option<String> {
    value.as_str().filter(|text| !text.is_empty()).map(String::from)
}
pub fn signed_in() -> bool {
    string(&read(token_file())["refresh_token"]).is_some()
}
pub fn name() -> Option<String> {
    string(&read(session_file())["xbl_gamertag"])
}
pub fn sign_out() {
    let _ = fs::remove_file(token_file());
    let _ = fs::remove_file(session_file());
}
fn form(url: &str, fields: &[(&str, &str)]) -> Result<Value, String> {
    let mut response = download::agent(Duration::from_secs(20)).post(url).send_form(fields.iter().copied()).map_err(|_| "Could not reach Microsoft. Check your connection")?;
    response.body_mut().read_json::<Value>().map_err(|_| "Microsoft sent an unexpected answer".into())
}
fn save_token(token: &str) -> Result<(), String> {
    paths::write_private(&token_file(), json!({ "refresh_token": token }).to_string().as_bytes(), 0o600)
}
pub fn begin() -> Result<Code, String> {
    let answer = form(CONNECT, &[("client_id", CLIENT), ("scope", SCOPE), ("response_type", "device_code")])?;
    let seconds = |name: &str, fallback: u64| Duration::from_secs(answer[name].as_u64().unwrap_or(fallback).max(1));
    Ok(Code {
        user: string(&answer["user_code"]).ok_or("Microsoft did not send a sign-in code")?,
        address: string(&answer["verification_uri"]).filter(|address| address.starts_with("https://")).unwrap_or_else(|| "https://www.microsoft.com/link".into()),
        secret: string(&answer["device_code"]).ok_or("Microsoft did not send a sign-in code")?,
        interval: seconds("interval", 5),
        lifetime: seconds("expires_in", 900),
    })
}
pub fn finish(code: &Code, cancelled: &dyn Fn() -> bool) -> Result<(), String> {
    let started = Instant::now();
    let mut interval = code.interval;
    while started.elapsed() < code.lifetime {
        let pause = Instant::now();
        while pause.elapsed() < interval {
            if cancelled() {
                return Err("Sign-in cancelled".into());
            }
            sleep(Duration::from_millis(100));
        }
        let Ok(answer) = form(TOKEN, &[("client_id", CLIENT), ("grant_type", "device_code"), ("device_code", &code.secret)]) else { continue };
        match answer["error"].as_str() {
            Some("authorization_pending") => {}
            Some("slow_down") => interval += Duration::from_secs(5),
            Some(_) => return Err("Microsoft declined the sign-in. Try again".into()),
            None => {
                if let Some(token) = string(&answer["refresh_token"]) {
                    let _ = fs::remove_file(session_file());
                    return save_token(&token);
                }
            }
        }
    }
    Err("The sign-in code expired. Try again".into())
}
fn random(count: usize) -> Result<Vec<u8>, String> {
    let mut bytes = vec![0u8; count];
    fs::File::open("/dev/urandom").and_then(|mut file| file.read_exact(&mut bytes)).map_err(|error| error.to_string())?;
    Ok(bytes)
}
fn new_id() -> Result<String, String> {
    let mut bytes = random(16)?;
    bytes[6] = bytes[6] & 0x0F | 0x40;
    bytes[8] = bytes[8] & 0x3F | 0x80;
    let text = download::hex(&bytes).to_uppercase();
    Ok(format!("{{{}-{}-{}-{}-{}}}", &text[..8], &text[8..12], &text[12..16], &text[16..20], &text[20..]))
}
fn identity() -> Result<Identity, String> {
    let key_file = paths::account("device-key.pem");
    let id_file = paths::account("device-id");
    let saved = fs::read_to_string(&key_file).ok().and_then(|text| SigningKey::from_pkcs8_pem(&text).ok());
    if let (Some(key), Ok(id)) = (saved, fs::read_to_string(&id_file)) {
        return Ok(Identity { key, id: id.trim().into() });
    }
    let key = SigningKey::from_slice(&random(32)?).map_err(|error| error.to_string())?;
    let text = key.to_pkcs8_pem(LineEnding::LF).map_err(|error| error.to_string())?;
    let id = new_id()?;
    paths::write_private(&key_file, text.as_bytes(), 0o600)?;
    paths::write_private(&id_file, id.as_bytes(), 0o600)?;
    Ok(Identity { key, id })
}
impl Identity {
    fn point(&self) -> (Vec<u8>, Vec<u8>) {
        let encoded = self.key.verifying_key().to_sec1_point(false);
        let bytes = encoded.as_bytes();
        (bytes[1..33].to_vec(), bytes[33..65].to_vec())
    }
    fn proof(&self) -> Value {
        let (x, y) = self.point();
        json!({ "alg": "ES256", "crv": "P-256", "kty": "EC", "use": "sig", "x": STANDARD.encode(x), "y": STANDARD.encode(y) })
    }
    fn blob(&self) -> String {
        let (x, y) = self.point();
        STANDARD.encode([b"ECS2".as_slice(), &32u32.to_le_bytes(), &x, &y, &self.key.to_bytes()].concat())
    }
    fn signature(&self, path: &str, body: &[u8], time: u64) -> String {
        let version = 1u32.to_be_bytes();
        let stamp = time.to_be_bytes();
        let mut message = Vec::new();
        for part in [version.as_slice(), &stamp, b"POST", path.as_bytes(), b"", body] {
            message.extend_from_slice(part);
            message.push(0);
        }
        let signature: Signature = self.key.sign(&message);
        STANDARD.encode([version.as_slice(), &stamp, &signature.to_bytes()].concat())
    }
    fn post(&self, url: &str, body: &Value, tries: u32) -> Result<Value, String> {
        let host = url.split('/').nth(2).unwrap_or_default();
        let path = &url[url.find(host).unwrap_or(0) + host.len()..];
        let text = body.to_string();
        let mut failure = String::new();
        for _ in 0..tries {
            let now = SystemTime::now().duration_since(UNIX_EPOCH).unwrap_or_default();
            let time = (now.as_millis() as u64 + 11_644_473_600_000) * 10_000;
            let request = download::agent(Duration::from_secs(if tries > 1 { 8 } else { 15 })).post(url).header("Content-Type", "application/json").header("User-Agent", "XAL Xbox Live Game (Windows; SDK; 1.0.0.0)");
            let answer = request.header("x-xbl-contract-version", "1").header("Signature", self.signature(path, text.as_bytes(), time)).send(text.as_bytes());
            let Ok(mut response) = answer else {
                failure = "Xbox Live is not responding. Try again in a few minutes".into();
                continue;
            };
            let accepted = response.status().is_success();
            let content = response.body_mut().read_json::<Value>().unwrap_or_default();
            if accepted {
                return Ok(content);
            }
            return Err(explain(content["XErr"].as_u64(), response.status().as_u16()));
        }
        Err(failure)
    }
}
fn explain(code: Option<u64>, status: u16) -> String {
    match code {
        Some(2148916233) => "This Microsoft account has no Xbox profile yet. Sign in once at xbox.com to create one".into(),
        Some(2148916235) => "Xbox Live is not available in this account's region".into(),
        Some(2148916236 | 2148916237) => "This account must confirm its age at account.xbox.com first".into(),
        Some(2148916238) => "This is a child account. An adult must add it to a family at account.microsoft.com/family".into(),
        _ => format!("Xbox Live refused the sign-in ({status}). Check your computer's clock, then sign in again"),
    }
}
fn epoch(text: &str) -> Option<i64> {
    let number = |range: std::ops::Range<usize>| text.get(range)?.parse::<i64>().ok();
    let (year, month, day) = (number(0..4)?, number(5..7)?, number(8..10)?);
    let shifted = if month > 2 { year } else { year - 1 };
    let days = 365 * shifted + shifted / 4 - shifted / 100 + shifted / 400 + (153 * ((month + 9) % 12) + 2) / 5 + day - 719469;
    Some(days * 86400 + number(11..13)? * 3600 + number(14..16)? * 60 + number(17..19)?)
}
fn lasting(session: &Value, margin: i64) -> bool {
    let now = SystemTime::now().duration_since(UNIX_EPOCH).unwrap_or_default().as_secs() as i64;
    EXPIRING.iter().all(|name| session[format!("{name}_expiry")].as_str().and_then(epoch).is_some_and(|time| time > now + margin)) && string(&session["xbl_xuid"]).is_some()
}
fn user_hash(answer: &Value) -> Value {
    answer["DisplayClaims"]["xui"][0]["uhs"].clone()
}
fn privileges(value: &Value) -> Option<String> {
    let text = value.as_str().map(String::from).or_else(|| Some(value.as_array()?.iter().map(|entry| entry.to_string()).collect::<Vec<_>>().join(" ")))?;
    let mut numbers: Vec<u32> = text.split([' ', ',', '\t', '\n', '"']).filter_map(|part| part.parse().ok()).collect();
    numbers.sort_unstable();
    numbers.dedup();
    Some(numbers.iter().map(u32::to_string).collect::<Vec<_>>().join(" "))
}
fn build(access: &str, previous: &Value) -> Result<Value, String> {
    let identity = identity()?;
    let ticket = format!("t={access}");
    let blob = identity.blob();
    let now = SystemTime::now().duration_since(UNIX_EPOCH).unwrap_or_default().as_secs() as i64;
    let reusable = previous["device_id"] == identity.id.as_str() && previous["ecc_private_blob_b64"] == blob.as_str() && previous["device_token_expiry"].as_str().and_then(epoch).is_some_and(|time| time > now + 86400);
    let device = if reusable {
        json!({ "Token": previous["device_token"], "NotAfter": previous["device_token_expiry"] })
    } else {
        let properties = json!({ "AuthMethod": "ProofOfPossession", "Id": identity.id, "DeviceType": "Win32", "Version": "10.0.22631", "ProofKey": identity.proof() });
        identity.post("https://device.auth.xboxlive.com/device/authenticate", &json!({ "RelyingParty": "http://auth.xboxlive.com", "TokenType": "JWT", "Properties": properties }), 5)?
    };
    let properties = json!({ "AuthMethod": "RPS", "SiteName": "user.auth.xboxlive.com", "RpsTicket": ticket });
    let user = identity.post("https://user.auth.xboxlive.com/user/authenticate", &json!({ "RelyingParty": "http://auth.xboxlive.com", "TokenType": "JWT", "Properties": properties }), 1)?;
    let direct = |party: &str, bound: bool| {
        let mut properties = json!({ "SandboxId": "RETAIL", "UserTokens": [user["Token"]] });
        if bound {
            properties["DeviceToken"] = device["Token"].clone();
            properties["ProofKey"] = identity.proof();
        }
        identity.post("https://xsts.auth.xboxlive.com/xsts/authorize", &json!({ "RelyingParty": party, "TokenType": "JWT", "Properties": properties }), 1)
    };
    let authorize = |party: &str| -> Result<Value, String> {
        let request = json!({ "AccessToken": ticket, "AppId": CLIENT, "deviceToken": device["Token"], "Sandbox": "RETAIL", "UseModernGamertag": true, "SiteName": "user.auth.xboxlive.com", "RelyingParty": party, "OfferTermsAcceptance": true, "AcceptOffers": true, "ProofKey": identity.proof() });
        if let Ok(answer) = identity.post("https://sisu.xboxlive.com/authorize", &request, 1) {
            if answer["AuthorizationToken"]["Token"].is_string() {
                return Ok(answer["AuthorizationToken"].clone());
            }
        }
        direct(party, true).or_else(|_| direct(party, false))
    };
    let live = authorize(LIVE)?;
    let claims = &live["DisplayClaims"]["xui"][0];
    let mut session = Map::new();
    let mut set = |name: &str, value: Value| {
        if !value.is_null() {
            session.insert(name.into(), value);
        }
    };
    set("_account_epoch", json!("legacy"));
    set("device_id", json!(identity.id));
    set("ecc_private_blob_b64", json!(blob));
    set("device_token", device["Token"].clone());
    set("device_token_expiry", device["NotAfter"].clone());
    set("user_token", user["Token"].clone());
    set("user_token_expiry", user["NotAfter"].clone());
    set("xbl_token", live["Token"].clone());
    set("xbl_token_expiry", live["NotAfter"].clone());
    for (claim, field) in [("xid", "xbl_xuid"), ("gtg", "xbl_gamertag"), ("agg", "xbl_age_group"), ("uhs", "xbl_uhs"), ("mgt", "xbl_modern_gamertag"), ("mgs", "xbl_modern_gamertag_suffix"), ("umg", "xbl_unique_modern_gamertag")] {
        set(field, claims[claim].clone());
    }
    set("xbl_privileges", json!(privileges(&claims["prv"])));
    for (name, party, required) in SERVICES {
        let answer = match authorize(party) {
            Ok(answer) => answer,
            Err(error) if required => return Err(error),
            Err(_) => continue,
        };
        set(&format!("{name}_rp"), json!(party));
        set(&format!("{name}_token"), answer["Token"].clone());
        set(&format!("{name}_uhs"), user_hash(&answer));
        set(&format!("{name}_expiry"), answer["NotAfter"].clone());
    }
    if let Ok(answer) = direct(LIVE, false) {
        set("achievements_token", answer["Token"].clone());
        set("achievements_uhs", user_hash(&answer));
        set("achievements_expiry", answer["NotAfter"].clone());
    }
    set("obtained", json!(now));
    for name in EPOCHS {
        if let Some(time) = session.get(&format!("{name}_expiry")).and_then(Value::as_str).and_then(epoch) {
            session.insert(format!("{name}_expiry_epoch"), json!(time.to_string()));
        }
    }
    Ok(Value::Object(session))
}
pub fn refresh() -> Result<Session, String> {
    let token = string(&read(token_file())["refresh_token"]).ok_or("Not signed in to Xbox Live")?;
    let cached = read(session_file());
    let session = |refresh: String| Session { file: session_file(), refresh };
    let answer = match form(TOKEN, &[("client_id", CLIENT), ("scope", SCOPE), ("grant_type", "refresh_token"), ("refresh_token", &token)]) {
        Ok(answer) => answer,
        Err(_) if lasting(&cached, 60) => return Ok(session(token)),
        Err(error) => return Err(error),
    };
    let (Some(fresh), Some(access)) = (string(&answer["refresh_token"]), string(&answer["access_token"])) else {
        if answer["error"] == "invalid_grant" {
            sign_out();
        }
        return Err("Your Xbox Live sign-in has expired. Sign in again".into());
    };
    save_token(&fresh)?;
    if lasting(&cached, 1800) {
        return Ok(session(fresh));
    }
    match build(&access, &cached) {
        Ok(value) if lasting(&value, 60) => {
            paths::write_private(&session_file(), value.to_string().as_bytes(), 0o600)?;
            Ok(session(fresh))
        }
        _ if lasting(&cached, 60) => Ok(session(fresh)),
        Ok(_) => Err("Xbox Live sent an incomplete sign-in. Try again".into()),
        Err(error) => Err(error),
    }
}
#[cfg(test)]
mod tests {
    use super::*;
    use p256::ecdsa::signature::Verifier;
    #[test]
    fn reads_expiry_times() {
        assert_eq!(epoch("1970-01-01T00:00:00Z"), Some(0));
        assert_eq!(epoch("2026-12-29T21:50:00.1234567Z"), Some(1798581000));
        assert_eq!(epoch("2024-02-29T00:00:00Z"), Some(1709164800));
        assert_eq!(epoch("soon"), None);
    }
    #[test]
    fn signs_requests_the_way_xbox_checks_them() {
        let identity = Identity { key: SigningKey::from_slice(&[7u8; 32]).unwrap(), id: String::new() };
        let header = STANDARD.decode(identity.signature("/a", b"{}", 5)).unwrap();
        let expected = [&[0, 0, 0, 1, 0][..], &[0, 0, 0, 0, 0, 0, 0, 5, 0], b"POST\0/a\0\0{}\0"].concat();
        let signature = Signature::from_slice(&header[12..]).unwrap();
        assert_eq!(header.len(), 76);
        assert!(identity.key.verifying_key().verify(&expected, &signature).is_ok());
        assert_eq!(STANDARD.decode(identity.blob()).unwrap().len(), 104);
    }
    #[test]
    fn sorts_privileges() {
        assert_eq!(privileges(&json!("9 3 3 20")).as_deref(), Some("3 9 20"));
        assert_eq!(privileges(&json!([9, "3"])).as_deref(), Some("3 9"));
        assert_eq!(privileges(&Value::Null), None);
    }
}
