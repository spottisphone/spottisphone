// Spottisphone firmware: your own settings.
//
// Copy this file to config.h in the same folder and change it there. config.h is git-ignored, so your
// settings stay out of the repository. Without a config.h the firmware builds with this file and warns.
//
// The phone's number is not set here: build with -DPHONE=N (1-9). It gives the phone its name on the
// network (spottisphone-0N), its setup network (Spottisphone-0N) and its update target (PN).
#pragma once

// ---- Which board ----
// 1 = the rev B carrier board (rotary dial, bell boost, 5 V monitor). 0 = the rev A prototype (keypad).
// It can depend on PHONE, e.g. (PHONE >= 2) if your first phone is on a rev A board.
#define REV_B 1

// ---- Time ----
// Your time zone as a POSIX TZ string. The phone sets its clock from the relay and from NTP, and uses local
// time for quiet hours and for "this morning" in the announcements.
//   UK: "GMT0BST,M3.5.0/1,M10.5.0"   Central Europe: "CET-1CEST,M3.5.0,M10.5.0/3"   US Eastern: "EST5EDT,M3.2.0,M11.1.0"
#define TIME_ZONE "GMT0BST,M3.5.0/1,M10.5.0"

// ---- Country ----
// Two-letter Wi-Fi country code: it decides which 2.4 GHz channels the phone may use (GB and most of Europe
// allow 1-13; US 1-11).
#define WIFI_COUNTRY "GB"
// The dial tone you hear on lifting the handset with nothing new (Hz; set DIAL_TONE_B to 0 for a single tone).
// UK 350 + 450; North America 350 + 440; most of Europe 425 and 0.
#define DIAL_TONE_A 350.0f
#define DIAL_TONE_B 450.0f

// Quiet hours until the relay says otherwise (hours 0-23; equal = none): no bell for new messages, light dimmed.
// The relay's settings (quiet_start, quiet_end) replace these at the first check-in.
#define DEFAULT_QUIET_START 22
#define DEFAULT_QUIET_END 7

// ---- Bench mode logins ----
// Bench mode is how a phone starts: the test web page, /update and Arduino network upload on your Wi-Fi.
// Change these. Household mode (for a phone in someone else's home) turns all of that off and gives the setup
// network the phone's own random password instead; see the firmware README.
#define BENCH_SETUP_PASS "spottisphone"  // the setup network's password (8 characters or more)
#define BENCH_OTA_PASS "spottisphone"    // Arduino IDE network upload
#define BENCH_WEB_USER "admin"           // the /update page and the web API's login
#define BENCH_WEB_PASS "spottisphone"

// ---- Whose phone this is, until it's set on the web page (Family card): an index into the family list ----
#define DEFAULT_ME 0

// ---- Signed remote updates ----
// Your firmware-signing public key (ECDSA P-256, PEM). Make the key pair with
//   python3 tools/fw_release.py keygen
// and paste the public key here. A phone installs an update from the relay only if it is signed with the
// matching private key, which never leaves your computer. Empty: the phone refuses every remote update
// (USB and bench-mode uploads still work).
constexpr char FW_SIGNING_PUBKEY[] = "";
// constexpr char FW_SIGNING_PUBKEY[] = R"PEM(
// -----BEGIN PUBLIC KEY-----
// ...
// -----END PUBLIC KEY-----
// )PEM";
