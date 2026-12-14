// Spottisphone phone firmware: messages, announcements, recording, spoken prompts, sender lights and
// ringtones (see "Messages and the call flow" below), talking to the relay server. Also the closed-case
// self-test firmware. Your own settings go in config.h (copy config.example.h); see README.md.
// Lets you test every part, and update this firmware, with no USB cable:
//   - on the phone itself: lift the handset, dial * # * #, then a menu digit (card in README.md);
//   - in a browser: http://spottisphone-01.local/ (or the setup network Spottisphone-01, 192.168.4.1);
//   - over the air: Arduino IDE network port "spottisphone-01" (password BENCH_OTA_PASS) or /update.
// USB serial still works at 115200 baud (send h) for bench use.
// All of that is bench mode. A phone going to a household is switched to household mode first (POST /household,
// 5 Dec): no web page, network upload or mDNS on the home Wi-Fi. See "Household mode" below.
//
// Arduino IDE 2.3.x, esp32 core 3.2.1: Board "ESP32S3 Dev Module", Flash Size 16MB, PSRAM "OPI PSRAM",
// Partition Scheme "16M Flash (3MB APP/9.9MB FATFS)". USB CDC On Boot: Disabled for Phone 01 (rev A, the
// DevKit's USB-serial port), Enabled for the rev B board (the module's own USB is the only port).
//
// Which phone and board: PHONE (a build flag) is the phone's number; REV_B in config.h picks the board.
// REV_B 0 = the rev A prototype carrier (keypad). REV_B 1 = the rev B carrier (rotary dial,
// hardware/board/circuit.md): different pins, the dial always on, a spare button instead of * and #,
// the bell boost and the bell driver's fault line, a 5 V monitor.
//
// Pins, I2S set-up, amp handling, mic reading, key decoding and LED code come from carrier_bringup;
// bell pulses from ringer_test. Libraries: those bundled with the esp32 core, plus ArduinoJson 7.
#include <Arduino.h>
#include <ESP_I2S.h>
#include <freertos/stream_buffer.h>
#include <esp_adc/adc_continuous.h>
#include "esp32-hal-periman.h"
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <Update.h>
#include <Preferences.h>
#include <DNSServer.h>
#include <esp_system.h>
#include <FFat.h>
#include <vector>
#include <algorithm>
#include <time.h>
#include <math.h>
#include <stdarg.h>
#include <esp_wifi.h>
#include <driver/gpio.h>
#include "web_page.h"
#include "adpcm.h"
#include <ArduinoJson.h>
#include <WiFiClientSecure.h>
#include <mbedtls/md.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>
#include <esp_ota_ops.h>
#include <functional>

// ---- Which phone, which board ----
#ifndef PHONE
#define PHONE 1  // the phone's number, 1-9: build with -DPHONE=N. It names the phone (spottisphone-0N) and its
#endif           // update target (PN), so a build can't be installed on another phone by mistake.

// ---- Your own settings (board, time zone, bench logins, update key): config.h, made from config.example.h ----
#if __has_include("config.h")
#include "config.h"
#else
#warning "No config.h: building with config.example.h (example logins, no update key). Copy it to config.h and edit it."
#include "config.example.h"
#endif
#ifndef REV_B
#error "config.h must define REV_B (1 = rev B carrier board, 0 = rev A)"
#endif
#ifndef WIFI_COUNTRY
#define WIFI_COUNTRY "GB"  // older config.h files: the UK, as before
#endif
#ifndef DIAL_TONE_A
#define DIAL_TONE_A 350.0f
#define DIAL_TONE_B 450.0f
#endif
#define STR2(x) #x
#define STR(x) STR2(x)

// ---- Names and passwords ----
constexpr char HOSTNAME[] = "spottisphone-0" STR(PHONE);   // mDNS and Arduino OTA
constexpr char AP_SSID[] = "Spottisphone-0" STR(PHONE);    // setup network
constexpr char AP_PASS[] = BENCH_SETUP_PASS;     // setup network password in bench mode (household mode: apPass)
constexpr char OTA_PASS[] = BENCH_OTA_PASS;      // Arduino IDE network upload password (bench mode only)
constexpr char WEB_USER[] = BENCH_WEB_USER;      // /update page login (bench mode only)
constexpr char WEB_PASS[] = BENCH_WEB_PASS;

// ---- Household mode (5 Dec; docs/security-review-2026-12-04.md) ----
// Bench mode, the default, is this sketch as it has always been: the test page, /update and Arduino network
// upload on the home Wi-Fi, and the setup network's password is BENCH_SETUP_PASS. Household mode is for a phone
// in someone else's home: on their Wi-Fi it runs no web server, no network upload and no mDNS; its setup
// network uses the phone's own random password (apPass, made once and kept, for the phone's card) and offers
// only the Wi-Fi form; and the relay must be https://. Set it with POST /household (bench mode, the /update
// login); trial=N minutes tries it until the first idle moment after N minutes, then restarts in bench mode.
// Back to bench mode only over USB serial (B), which needs the case open.
bool household = false;
uint32_t trialEndAt = 0;  // household-mode trial: restart in bench mode at the first idle moment after this
String apPass;            // the household setup-network password ("apPass" in Preferences); setupPass() below
constexpr char BUILD[] = __DATE__ " " __TIME__;
// ---- Firmware version, for signed remote updates (5 Dec; docs/remote-updates.md) ----
// Raise FW_VERSION for every build that's sent out by the remote update. A phone only installs a signed build for
// its own target (P1-P4, as PHONE) with a higher version. tools/fw_release.py reads FW_MARK out of the .bin.
#ifndef FW_VERSION
#define FW_VERSION 7   // 1 = household mode (5 Dec 00:11); 2-5 and 900-903 = remote-update tests; 6 = delivery, 5 Dec;
                       // 7 = the 1 Dec Wi-Fi rewrite merged in, and the offline rollback (13 Dec, not yet released)
#endif
constexpr char FW_TARGET[] = "P" STR(PHONE);
constexpr char FW_MARK[] = "SPOTTISPHONE-FW target=P" STR(PHONE) " version=" STR(FW_VERSION) ";";
constexpr char TZ_LOCAL[] = TIME_ZONE;  // config.h

#if REV_B
// ---- Rev B carrier pin map (hardware/board/circuit.md, "GPIO map") ----
constexpr uint8_t AMP_BCLK = 15, AMP_LRC = 16, AMP_DIN = 17, AMP_SD = 18;  // SD high = amp on (unchanged)
constexpr uint8_t MIC_PIN = 9;                                              // ADC1 channel 8 (via C19, biased to ~1.49 V)
#define MIC_CH ADC_CHANNEL_8
constexpr uint8_t HOOK_PIN = 4;                                             // LOW = handset lifted
constexpr uint8_t AUX_PIN = 5;                                              // dial pulse contacts (the dial task)
constexpr uint8_t OFFNORMAL_PIN = 6, BUTTON_PIN = 7;                        // LOW = dial off rest / button pressed
constexpr uint8_t BOOT_BTN = 0;   // the board's BOOT button (10k pull-up): a second button input once running (25 Nov).
                                  // Held while the chip starts, it selects download mode instead: just restart.
constexpr uint8_t V5_PIN = 10;                                              // 5 V monitor: 100k/47k divider
constexpr uint8_t LED_R = 40, LED_G = 41, LED_B = 42;                       // AO3400A to a common-anode LED, high = on
constexpr uint8_t BOOST_EN = 11;                                            // MT3608 enable, high = 8.8 V for the bell
constexpr uint8_t BELL_IN1 = 12, BELL_IN2 = 13;                             // DRV8833 AIN1/AIN2
constexpr uint8_t BELL_FAULT = 38;                                          // DRV8833 nFAULT, LOW = fault
#else
// ---- Rev A carrier pin map (carrier_bringup) ----
constexpr uint8_t AMP_BCLK = 15, AMP_LRC = 16, AMP_DIN = 17, AMP_SD = 18;  // SD high = amp on
constexpr uint8_t MIC_PIN = 1;                                              // ADC1 channel 0
#define MIC_CH ADC_CHANNEL_0
constexpr uint8_t KEY_PIN[7] = {14, 13, 12, 11, 10, 9, 8};                  // K1..K7 (COM = GND)
constexpr uint8_t HOOK_PIN = 21, AUX_PIN = 47;                              // LOW = closed
constexpr uint8_t LED_R = 40, LED_G = 41, LED_B = 42;                       // via 74AHCT125, high = on
constexpr uint8_t BELL_IN1 = 4, BELL_IN2 = 5;                               // DRV8833 IN1/IN2
#endif

// K1-K3 = columns, K4-K7 = rows; a key pulls one row and one column low.
constexpr char KEYS[4][3] = {{'1', '2', '3'}, {'4', '5', '6'}, {'7', '8', '9'}, {'*', '0', '#'}};
constexpr char ALL_KEYS[] = "123456789*0#";

// ---- Types (all here, above the first function, so the Arduino IDE's auto-generated prototypes compile) ----
enum Job : uint8_t {
  J_NONE,
  // self-checking tests (menu digits)
  J_KEYS, J_HOOK, J_MIC, J_EAR, J_LED, J_BELL, J_WIFI, J_ECHO, J_FORGET, J_ALL,
  // quick tools (serial / web)
  J_BEEPS, J_STEADY5, J_STEADY20, J_SILENCE, J_METER, J_RECPLAY, J_LEDCYCLE, J_BELL_R, J_BELL_L, J_BELL_RLR,
  J_ENTER,
  // messages (normal use, not test mode)
  J_LIFT, J_PLAYONE, J_RING, J_PULSE, J_SEQ, J_PROMPT,
};
enum NetMode : uint8_t { NET_OFF, NET_CONNECTING, NET_STA, NET_AP };
// Wi-Fi (1 Dec): why the phone is offline, and an access point picked from a scan (see the Wi-Fi section).
enum NetCause : uint8_t { NC_CHANGE, NC_NOT_FOUND, NC_PASSWORD, NC_SECURITY, NC_NO_ANSWER, NC_NO_ADDRESS, NC_DROPPED, NC_SERVER, NC_START };
struct ApPick { int net = -1; int rssi = -127; int ch = 0; uint8_t bssid[6] = {}; };
enum Side : uint8_t { LEFT, RIGHT };
// Phone profile (5 Nov): what this phone's bell can do, measured per phone (hardware/phone-capabilities.md).
enum BellSound : uint8_t { BS_NONE, BS_MUTED, BS_RINGS };
struct BellSide { uint8_t sound; uint16_t strikeMs, crossMs, recoverMs; };  // crossMs: moves the rod across without a sound;
                                                                         // recoverMs: wait after a strike on this side before striking the other
struct PhoneCaps { uint8_t version; BellSide side[2]; uint16_t settleMs, beatMs; uint8_t swapped; };  // side[LEFT], side[RIGHT]
// Family members (5 Nov): each has a ringtone and a light colour + flash pattern, so you can tell who left a message.
// Ringtone letters work on any phone: A = this phone's best bell sound, B = its second sound, . = a beat's rest.
enum LedPattern : uint8_t { P_STEADY, P_PULSE, P_BLINK1, P_BLINK2, P_BLINK3, P_FLICKER, N_PATTERNS };
struct Sender { char name[24]; char ring[16]; uint8_t r, g, b, pattern; };
enum Result : uint8_t { R_NONE, R_PASS, R_FAIL, R_SKIP, R_STOP };
// How a sound ended: played to the end, cut short by a digit (left in the queue), or stopped (hang-up, Stop).
enum PlayEnd : uint8_t { P_DONE, P_KEY, P_STOP };
// Why a message recording stopped.
enum RecEnd : uint8_t { REC_HANGUP, REC_RESTART, REC_SILENCE, REC_LIMIT, REC_STOP, REC_FAIL };
// A stored message: from (sender name), unix time, length; new on this phone; recorded on this phone;
// not yet heard in the web inbox.
struct Msg { uint32_t id; String from; uint32_t at; uint32_t samples; bool isNew, own, webNew; };
void relayQueue(uint32_t id);  // the relay server: send this recording (28 Nov)
// Wi-Fi (1 Dec): defined in the Wi-Fi section further down.
extern int nNets;              // known networks (0 = setup mode)
extern bool apUp;              // the setup network is on
extern bool fwOnTrial;         // a new build not yet confirmed (signed remote updates, below)
bool offlineNow();             // no Wi-Fi, or the server not answering for 2 min
void forgetNets();
String netJson();
String netHeader();
struct SrvReply { int status = 0; int32_t length = -1; uint32_t serverTime = 0; };  // one reply from it
// One connection to it: HTTPS (https://, checked against Let's Encrypt's roots) or plain HTTP (http://, home testing).
struct SrvConn { WiFiClient plain; WiFiClientSecure tls; bool useTls = false; WiFiClient& c() { return useTls ? static_cast<WiFiClient&>(tls) : plain; } };

// ============================================================================================
// Log: every line goes to Serial and to a ring buffer the web page polls (/log).
// ============================================================================================
constexpr int LOG_LINES = 120, LOG_LEN = 140;
char logBuf[LOG_LINES][LOG_LEN];
uint32_t logSeq = 0;  // lines written since boot

void logf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void logf(const char* fmt, ...) {
  char body[LOG_LEN - 12];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(body, sizeof body, fmt, ap);
  va_end(ap);
  char* line = logBuf[logSeq % LOG_LINES];
  const uint32_t ms = millis();
  snprintf(line, LOG_LEN, "[%5lu.%01lu] %s", (unsigned long)(ms / 1000), (unsigned long)(ms / 100 % 10), body);
  Serial.println(line);
  ++logSeq;
}

// ============================================================================================
// Shared state
// ============================================================================================
Preferences prefs;
WebServer server(80);
DNSServer dns;

const char* jobName(Job j) {
  switch (j) {
    case J_KEYS: return REV_B ? "dial test" : "keys test"; case J_HOOK: return "hook test"; case J_MIC: return "mic test";
    case J_EAR: return "earpiece test"; case J_LED: return "LED test"; case J_BELL: return "bell test";
    case J_WIFI: return "Wi-Fi status"; case J_ECHO: return "key echo"; case J_FORGET: return "forget Wi-Fi";
    case J_ALL: return "run all"; case J_BEEPS: return "three beeps"; case J_STEADY5: return "steady tone 5 s";
    case J_STEADY20: return "steady tone 20 s"; case J_SILENCE: return "silence 10 s"; case J_METER: return "mic meter";
    case J_RECPLAY: return "record and play"; case J_LEDCYCLE: return "LED cycle"; case J_BELL_R: return "bell right";
    case J_BELL_L: return "bell left"; case J_BELL_RLR: return "bell R-L-R"; case J_ENTER: return "enter test mode";
    case J_LIFT: return "handset lifted"; case J_PLAYONE: return "play message"; case J_RING: return "ringtone";
    case J_PULSE: return "bell pulse"; case J_SEQ: return "bell sequence"; case J_PROMPT: return "play prompt";
    default: return "";
  }
}

Job pendingJob = J_NONE, runningJob = J_NONE, curStep = J_NONE, lastMenuJob = J_NONE;
volatile bool abortReq = false;
bool testMode = false, benchMode = false;   // benchMode: entered with serial k, ignores the hook
bool wantTestMode = false;                  // enter test mode when the call flow ends (* # * #, or the button held on rev B)
bool awaitingAnswer = false;                // a "was that OK?" prompt is waiting for 1 / 2
uint32_t restartAt = 0;

void service();  // keeps web, OTA, DNS and key/hook polling running inside long tests

// ============================================================================================
// LED: blue = waiting / in progress, green = pass, red = fail, magenta = entered test mode.
// New messages (5 Nov): each sender's own colour and flash pattern; with several senders, they take turns.
// The LED is driven by PWM at 25 kHz (well above hearing and the mic's 3.6 kHz band) so any colour can be mixed.
// ============================================================================================
constexpr uint32_t LED_PWM_HZ = 25000;
bool ledManual = false;      // LED test owns the LED
uint32_t ledHoldUntil = 0;   // a pass/fail colour is showing
uint8_t ledGamma(float v) { v = constrain(v, 0.0f, 255.0f) / 255.0f; return uint8_t(lroundf(255.0f * v * v)); }  // even-looking fades
void ledRGB(float r, float g, float b) { ledcWrite(LED_R, ledGamma(r)); ledcWrite(LED_G, ledGamma(g)); ledcWrite(LED_B, ledGamma(b)); }
void ledSet(bool r, bool g, bool b) { ledRGB(r ? 255 : 0, g ? 255 : 0, b ? 255 : 0); }
void ledFlash(bool r, bool g, bool b, uint32_t ms) { ledSet(r, g, b); ledHoldUntil = millis() + ms; }

// Family members. Placeholders until they're named on the web page (Family card); saved on the phone.
// Default ringtones use only A (the phone's best sound) and rests, so they work even where the second
// gong is muted, as on Phone 01 (decided 6 Nov). B is there for phones where both gongs ring.
constexpr int N_SENDERS = 6;
Sender senders[N_SENDERS] = {
  {"Sender 1", "A", 0, 255, 0, P_PULSE},       // green, slow pulse
  {"Sender 2", "AA", 0, 255, 255, P_BLINK1},   // cyan, 1 blink
  {"Sender 3", "AAA", 255, 0, 255, P_BLINK2},  // magenta, 2 blinks
  {"Sender 4", "A.AA", 255, 255, 255, P_BLINK3},  // white, 3 blinks
  {"Sender 5", "AA.A", 128, 0, 255, P_STEADY},  // violet, steady
  {"Sender 6", "A..A", 160, 255, 0, P_BLINK1},  // lime, 1 blink
};
const Sender UNKNOWN_SENDER = {"Someone else", "A", 255, 144, 32, P_PULSE};  // warm glow (the plan's original light)
const Sender& senderAt(int i) { return i >= 0 && i < N_SENDERS ? senders[i] : UNKNOWN_SENDER; }
int senderIndex(const String& name) {
  for (int i = 0; i < N_SENDERS; ++i) if (name.equalsIgnoreCase(senders[i].name)) return i;
  return -1;
}

constexpr uint32_t PAT_MS = 2400;  // one cycle of every flash pattern
const char* const PATTERN_NAMES[N_PATTERNS] = {"steady", "slow pulse", "1 blink", "2 blinks", "3 blinks", "flicker"};
float patternLevel(uint8_t p, uint32_t t) {
  t %= PAT_MS;
  switch (p) {
    case P_PULSE: return 0.04f + 0.96f * (0.5f - 0.5f * cosf(2.0f * PI * t / PAT_MS));
    case P_BLINK1: return t < 400;
    case P_BLINK2: return t < 200 || (t >= 400 && t < 600);
    case P_BLINK3: return t < 150 || (t >= 300 && t < 450) || (t >= 600 && t < 750);
    case P_FLICKER: return (t / 100) % 2 == 0;
    default: return 1;
  }
}
void ledShowSender(const Sender& s, uint32_t t, float dim = 1.0f) { const float k = patternLevel(s.pattern, t) * dim; ledRGB(s.r * k, s.g * k, s.b * k); }

float ledDim = 1.0f;          // 0.15 in quiet hours
extern bool audioReady, fsReady;  // defined with the audio and message code below
int ringSender = -1;          // J_RING: whose ringtone (-1 = someone not in the list)
uint8_t rawPulseSide = RIGHT;  // J_PULSE
uint16_t rawPulseMs = 0;
String rawSeq;                 // J_SEQ: e.g. "L200 50 R30" = left 200 ms, wait 50 ms, right 30 ms
uint32_t ringStartedAt = 0;

NetMode net = NET_OFF;

// Service colours (plan, "The light"): blue pulse = setup mode (no Wi-Fi saved), amber slow blink =
// can't reach the server (no Wi-Fi, or the server not answering), red = hardware fault. Everything dims in quiet hours (22:00-07:00).
void ledTick() {
  if (ledManual || int32_t(millis() - ledHoldUntil) < 0) return;
  static uint32_t lastQuietCheck = 0;
  if (millis() - lastQuietCheck > 5000) { lastQuietCheck = millis(); ledDim = quietHours() ? 0.15f : 1.0f; }
  const uint32_t now = millis();
  if (runningJob == J_RING) { ledShowSender(senderAt(ringSender), now - ringStartedAt, ledDim); return; }
  const bool msgJob = runningJob == J_LIFT || runningJob == J_PLAYONE || runningJob == J_PROMPT;
  if (testMode || (runningJob != J_NONE && !msgJob)) { ledSet(0, 0, 1); return; }
  if (!audioReady || !fsReady) { ledRGB(255 * ledDim, 0, 0); return; }  // hardware fault
  if (!nNets) { const float k = patternLevel(P_PULSE, now) * ledDim; ledRGB(0, 0, 255 * k); return; }  // setup mode
  const bool offline = offlineNow();  // no Wi-Fi, or the server not answering
  if (newMessageLight(offline)) return;  // the senders of new messages, in turn
  if (offline) { const float k = (now % 2000) < 1000 ? ledDim : 0; ledRGB(255 * k, 100 * k, 0); return; }
  ledSet(0, 0, 0);
}

// ============================================================================================
// Audio (carrier_bringup): quiet, capped levels; amp muted (SD low) whenever no test is running.
// ============================================================================================
constexpr uint32_t SAMPLE_RATE = 16000;
constexpr int16_t PEAKS[] = {64, 128, 256, 512};  // level 1..4; 512 is the cap
I2SClass audio;
bool audioReady = false;
uint8_t level = 0;

// Playback goes through a 0.75 s ring buffer that a high-priority task feeds to I2S. The core's own
// I2S DMA buffer is fixed at 6 x 240 frames (90 ms at 16 kHz), and a slow web request served from
// inside a test used to outlast it, so the earpiece played short gaps (5 Nov). Now a slow request
// only lets the ring run down.
constexpr size_t RING_BYTES = SAMPLE_RATE * 4 * 3 / 4;  // 0.75 s of 16-bit stereo
StreamBufferHandle_t ring = nullptr;
volatile bool discarding = false;
volatile bool audioPaused = false;  // recordMic stops I2S; the task must not touch it meanwhile     // drop whatever is queued (set by stopAudio)
volatile uint32_t audioErrors = 0;    // short I2S writes, counted by the task, logged by writeFrames

void audioTask(void*) {
  static uint8_t buf[1024];
  size_t have = 0;
  for (;;) {
    const size_t n = xStreamBufferReceive(ring, buf + have, sizeof buf - have, pdMS_TO_TICKS(20));
    if (discarding || audioPaused) {
      have = 0;
      if (xStreamBufferIsEmpty(ring)) discarding = false;
      continue;
    }
    have += n;
    const size_t w = have & ~size_t(3);  // whole stereo frames only
    if (!w) continue;
    if (audio.write(buf, w) != w) audioErrors = audioErrors + 1;
    memmove(buf, buf + w, have - w);
    have -= w;
  }
}

bool ampOn() { return digitalRead(AMP_SD); }

// Rev B (15 Nov): the I2S lines at the ESP32-S3's lowest drive strength, so their edges are slow. Their
// clocks put an 821 Hz tone into rev A's mic (issue 23); the 33 R resistors on rev B are at the amp's
// end, where they damp ringing but barely slow the edges on the line (independent review). Re-applied
// after every audio.begin, which sets the pins up afresh.
void slowI2sEdges() {
#if REV_B
  for (uint8_t p : {AMP_BCLK, AMP_LRC, AMP_DIN}) gpio_set_drive_capability(gpio_num_t(p), GPIO_DRIVE_CAP_0);
#endif
}
size_t queuedBytes() { return ring ? xStreamBufferBytesAvailable(ring) : 0; }

// Stop now: mute and throw away anything queued (Stop, x, OTA, restart, errors).
void stopAudio() {
  digitalWrite(AMP_SD, LOW);
  if (ring && !xStreamBufferIsEmpty(ring)) discarding = true;
}

// Cut what's playing but keep the amp on, so the next sound (a key tone) starts at once.
void flushAudio() {
  if (ring && !xStreamBufferIsEmpty(ring)) discarding = true;
  for (const uint32_t t0 = millis(); discarding && millis() - t0 < 100;) delay(1);
}

// Normal mute: let queued sound finish first (at most the ring's 0.75 s), then mute.
void muteAmp() {
  if (ampOn()) {
    const uint32_t t0 = millis();
    while (!abortReq && queuedBytes() && millis() - t0 < 1500) { service(); delay(1); }
  }
  stopAudio();
}

bool queueAudio(const uint8_t* p, size_t bytes) {
  size_t done = 0;
  const uint32_t t0 = millis();
  while (done < bytes) {
    done += xStreamBufferSend(ring, p + done, bytes - done, pdMS_TO_TICKS(20));
    if (done < bytes && (abortReq || millis() - t0 > 2000)) return false;
  }
  return true;
}

// Queue `frames` stereo frames produced by sample(n). Keeps the web/OTA/keys alive, stops on abort.
uint8_t serviceTick = 0;
template <typename F>
bool writeFrames(uint32_t frames, F sample) {
  int16_t buf[128];
  for (uint32_t first = 0; first < frames; first += 64) {
    if ((++serviceTick & 7) == 0) service();
    if (abortReq) { stopAudio(); return false; }
    const uint32_t n = min(uint32_t(64), frames - first);
    for (uint32_t i = 0; i < n; ++i) buf[2 * i] = buf[2 * i + 1] = sample(first + i);
    if (!queueAudio(reinterpret_cast<const uint8_t*>(buf), n * 2 * sizeof(int16_t))) {
      stopAudio();
      if (!abortReq) logf("Audio queue stuck: I2S not taking samples.");
      return false;
    }
  }
  if (audioErrors) { logf("I2S short writes: %lu", (unsigned long)audioErrors); audioErrors = 0; }
  return true;
}

// One or two sine tones (two for DTMF), 10 ms fades. hz1 = 0 is silence.
bool playTones(float hz1, float hz2, uint32_t ms, int16_t peak) {
  const uint32_t count = SAMPLE_RATE * ms / 1000, fade = SAMPLE_RATE / 100;
  return writeFrames(count, [&](uint32_t n) -> int16_t {
    if (hz1 <= 0) return 0;
    float env = 1.0f;
    if (n < fade) env = float(n) / fade;
    if (count - n <= fade) env = min(env, float(count - n - 1) / fade);
    float s = sinf(2.0f * PI * hz1 * n / SAMPLE_RATE);
    if (hz2 > 0) s = 0.5f * (s + sinf(2.0f * PI * hz2 * n / SAMPLE_RATE));
    return int16_t(lroundf(peak * env * s));
  });
}
bool playTone(float hz, uint32_t ms) { return playTones(hz, 0, ms, PEAKS[level]); }
bool silence(uint32_t ms) { return playTone(0, ms); }

// Low buzz: a clipped 180 Hz sine (rich in harmonics, so it is audible on a small earpiece).
bool playBuzz(uint32_t ms) {
  const uint32_t count = SAMPLE_RATE * ms / 1000, fade = SAMPLE_RATE / 100;
  const int16_t peak = PEAKS[level];
  return writeFrames(count, [&](uint32_t n) -> int16_t {
    float env = 1.0f;
    if (n < fade) env = float(n) / fade;
    if (count - n <= fade) env = min(env, float(count - n - 1) / fade);
    const float s = constrain(3.0f * sinf(2.0f * PI * 180.0f * n / SAMPLE_RATE), -1.0f, 1.0f);
    return int16_t(lroundf(peak * 0.8f * env * s));
  });
}

// Zeros first so no stale samples play, then un-mute (carrier_bringup). Waits for any discard to
// finish, queues 200 ms of zeros, and un-mutes once over 100 ms of them has reached I2S
// (more than the 90 ms DMA buffer, so nothing old is left in it).
bool unmute() {
  if (ampOn()) return true;
  if (!audioReady) { logf("I2S failed to start: no sound possible."); return false; }
  for (const uint32_t t0 = millis(); discarding && millis() - t0 < 200;) delay(1);
  if (!silence(200)) return false;
  for (const uint32_t t0 = millis(); queuedBytes() > SAMPLE_RATE * 4 * 80 / 1000;) {
    if (abortReq || millis() - t0 > 1000) return false;
    delay(1);
  }
  digitalWrite(AMP_SD, HIGH);
  delay(20);
  return true;
}

// ---- The feedback vocabulary (each ends with silence so the DMA holds zeros afterwards) ----
bool sndPass() { ledFlash(0, 1, 0, 1500); return unmute() && playTone(660, 160) && playTone(990, 220) && silence(150); }
bool sndFail() { ledFlash(1, 0, 0, 2000); return unmute() && playBuzz(600) && silence(150); }
bool sndNow()  { ledSet(0, 0, 1); return unmute() && playTone(880, 200) && silence(150); }        // "now do something"
bool sndSkip() { return unmute() && playTone(500, 90) && silence(250); }                          // not checked
bool sndReady() { return unmute() && playTone(1200, 45) && silence(70) && playTone(1200, 45) && silence(150); }
bool sndEnter() {
  ledFlash(1, 0, 1, 1500);
  return unmute() && playTone(523, 110) && playTone(659, 110) && playTone(784, 110) && playTone(1047, 260) && silence(150);
}
bool sndExit() { return unmute() && playTone(1047, 110) && playTone(784, 110) && playTone(523, 220) && silence(150); }
bool sndCount(int n) {  // n short beeps, for counts and IP digits
  if (!unmute()) return false;
  for (int i = 0; i < n; ++i) if (!(playTone(1000, 110) && silence(170))) return false;
  return true;
}

const float DTMF_ROW[4] = {697, 770, 852, 941}, DTMF_COL[3] = {1209, 1336, 1477};
bool playDtmf(char c, uint32_t ms) {
  for (int r = 0; r < 4; ++r)
    for (int k = 0; k < 3; ++k)
      if (KEYS[r][k] == c) return unmute() && playTones(DTMF_ROW[r], DTMF_COL[k], ms, PEAKS[level]) && silence(60);
  return true;
}

// Wait, keeping everything serviced. False if stopped.
bool waitMs(uint32_t ms) {
  const uint32_t t0 = millis();
  while (millis() - t0 < ms) {
    service();
    if (abortReq) return false;
    delay(2);
  }
  return true;
}

// ============================================================================================
// Bell (5 Nov rewrite, from listening tests with a laptop mic over Wi-Fi).
// The bell is polarised and latches: the rod stays on the side it was last driven to, and a pulse
// towards that side does nothing. So the firmware tracks the side, and before a strike, unless the
// rod is known to be on the other side, it first moves it there with a pulse too short to strike
// (a "quiet crossing"). If the rod was already there, that pulse does nothing. Every strike sounds.
// What each side can do comes from the phone profile (hardware/phone-capabilities.md).
// ============================================================================================
// Phone 01 (5-6 Nov, 5 V): right rings, strikes from 80 ms, crosses quietly at 45-55 ms (60 ms sometimes
// dings); left is a muted thud, strikes from 120 ms, crosses quietly at 90-110 ms. The clapper takes
// 150-200 ms to reach the left gong; striking back too soon catches it in flight: right then left needs
// 400 ms, left then right 300-500 ms (hardware/ringer-liftoff-test-2026-11-06.md).
constexpr PhoneCaps PHONE01_CAPS = {2, {{BS_MUTED, 200, 100, 500}, {BS_RINGS, 150, 50, 400}}, 250, 450, 0};
PhoneCaps caps = PHONE01_CAPS;
constexpr uint32_t MAX_PULSE_MS = 500;
int8_t rodSide = -1;  // LEFT / RIGHT once known; -1 after power-up or a raw test pulse
int8_t lastStrikeSide = -1;  // the last strike (not crossing) and when its pulse ended
uint32_t lastStrikeEnd = 0;

const char* sideName(int s) { return s == LEFT ? "left" : s == RIGHT ? "right" : "unknown"; }
const char* soundName(uint8_t s) { return s == BS_RINGS ? "rings" : s == BS_MUTED ? "muted" : "none"; }
Side otherSide(Side s) { return s == LEFT ? RIGHT : LEFT; }
bool canStrike(Side s) { return caps.side[s].sound != BS_NONE && caps.side[s].strikeMs > 0; }

void coast() { digitalWrite(BELL_IN1, LOW); digitalWrite(BELL_IN2, LOW); }

#if REV_B
// Rev B (15 Nov): the bell runs from an MT3608 boost (8.8 V), switched on just before a pulse and off
// again once the bell has been quiet for a while (D4, issue 34: no boost noise while you talk). Each
// pulse ends with a short brake (IN1 = IN2 = high: both outputs low, slow decay), so the coil's stored
// energy circulates in the driver instead of being pumped back into the boost's output (independent
// review, 15 Nov). The DRV8833's nFAULT pulls BELL_FAULT low on overcurrent, overheating or low supply.
constexpr uint32_t BOOST_SETTLE_MS = 30, BOOST_IDLE_MS = 2000, BRAKE_MS = 5;
bool boostIsOn = false;
uint32_t bellUsedAt = 0;
void boostOn() {
  if (boostIsOn) return;
  digitalWrite(BOOST_EN, HIGH);
  boostIsOn = true;
  delay(BOOST_SETTLE_MS);  // the output climbs from ~4.7 V to 8.8 V
}
void boostOff() { digitalWrite(BOOST_EN, LOW); boostIsOn = false; }
bool bellFault() { return digitalRead(BELL_FAULT) == LOW; }
void bellTick() {  // from loop(): boost off when the bell has been idle
  if (boostIsOn && millis() - bellUsedAt > BOOST_IDLE_MS) boostOff();
}
#else
void boostOff() {}
void bellTick() {}
#endif

void pulse(Side towards, uint32_t ms) {
  if (ms == 0) return;
  ms = min(ms, MAX_PULSE_MS);
#if REV_B
  boostOn();
#endif
  const bool out1 = (towards == LEFT) != bool(caps.swapped);
  digitalWrite(BELL_IN1, out1 ? HIGH : LOW);
  digitalWrite(BELL_IN2, out1 ? LOW : HIGH);
  delay(ms);
#if REV_B
  digitalWrite(BELL_IN1, HIGH); digitalWrite(BELL_IN2, HIGH);  // brake
  delay(BRAKE_MS);
  bellUsedAt = millis();
#endif
  coast();
}

// One strike on side s that always sounds (if that side can sound at all).
bool bellStrike(Side s) {
  if (!canStrike(s)) { logf("Bell: the %s side can't strike on this phone (profile).", sideName(s)); return true; }
  const Side o = otherSide(s);
  if (rodSide != o) {
    pulse(o, caps.side[o].crossMs);  // crossMs is always > 0 (checked when saved)
    rodSide = o;
    if (!waitMs(caps.settleMs)) return false;
  } else if (lastStrikeSide == o) {  // just struck the other gong: let the clapper come back first
    const uint32_t since = millis() - lastStrikeEnd;
    if (since < caps.side[o].recoverMs && !waitMs(caps.side[o].recoverMs - since)) return false;
  }
  pulse(s, caps.side[s].strikeMs);
  rodSide = s;
  lastStrikeSide = s;
  lastStrikeEnd = millis();
  return true;
}
void bellRight() { logf("Bell: right"); bellStrike(RIGHT); }
void bellLeft() { logf("Bell: left"); bellStrike(LEFT); }

// The side that plays ringtone letter A: the side that rings (right if both do), else one that's muted.
Side mainSide() {
  for (uint8_t want : {BS_RINGS, BS_MUTED})
    for (Side s : {RIGHT, LEFT}) if (caps.side[s].sound == want && canStrike(s)) return s;
  return RIGHT;
}

// Play a ringtone: A = main sound, B = second sound (the other side; A again if it can't sound),
// . = rest. One letter per beat; a beat stretches if the rod first has to be moved across.
bool playRingtone(const char* p) {
  if (!canStrike(LEFT) && !canStrike(RIGHT)) { logf("Ringtone %s: this phone has no bell (profile); light only.", p); return waitMs(PAT_MS); }
  const Side a = mainSide(), b = canStrike(otherSide(a)) ? otherSide(a) : a;
  logf("Ringtone %s: A = %s (%s), B = %s (%s).", p, sideName(a), soundName(caps.side[a].sound), sideName(b), soundName(caps.side[b].sound));
  for (const char* c = p; *c; ++c) {
    const uint32_t t0 = millis();
    if (*c == 'A' && !bellStrike(a)) return false;
    if (*c == 'B' && !bellStrike(b)) return false;
    if (c[1] && millis() - t0 < caps.beatMs && !waitMs(caps.beatMs - (millis() - t0))) return false;
  }
  return true;
}

// Strikes by side, for the bell test: R and L, one per beat.
bool bellPattern(const char* p) {
  logf("Bell pattern %s", p);
  for (const char* c = p; *c; ++c) {
    const uint32_t t0 = millis();
    if (!bellStrike(*c == 'L' ? LEFT : RIGHT)) return false;
    if (c[1] && millis() - t0 < caps.beatMs && !waitMs(caps.beatMs - (millis() - t0))) return false;
  }
  return true;
}

// Bell experiments: "L200 50 R30" = pulse left 200 ms, wait 50 ms, pulse right 30 ms. Timed with
// delay() on the phone (no web serving in between), so gaps are exact to about 1 ms.
template <typename F> bool forEachSeqItem(const String& q, F f) {
  int i = 0, n = 0;
  while (i < int(q.length())) {
    while (i < int(q.length()) && (q[i] == ' ' || q[i] == ',')) ++i;
    if (i >= int(q.length())) break;
    char side = 0;
    if (q[i] == 'L' || q[i] == 'R') side = q[i++];
    int j = i;
    while (j < int(q.length()) && isdigit((unsigned char)q[j])) ++j;
    if (j == i || ++n > 24) return false;
    if (!f(side, uint32_t(q.substring(i, j).toInt()))) return false;
    i = j;
  }
  return n > 0;
}
bool bellSequenceOk(const String& q) {
  uint32_t total = 0;
  return forEachSeqItem(q, [&](char side, uint32_t ms) {
    if (ms > (side ? MAX_PULSE_MS : 3000)) return false;
    total += ms; return total <= 6000;
  });
}
void runBellSequence(const String& q) {
  forEachSeqItem(q, [](char side, uint32_t ms) {
    if (side) pulse(side == 'L' ? LEFT : RIGHT, ms); else delay(ms);
    return true;
  });
}

// Ringtones may only use A, B and '.', 1-15 letters, and must strike at least once.
bool ringtoneOk(const String& r) {
  if (r.isEmpty() || r.length() > 15) return false;
  bool strikes = false;
  for (char c : r) { if (c != 'A' && c != 'B' && c != '.') return false; strikes |= c != '.'; }
  return strikes;
}

// ============================================================================================
// Mic (carrier_bringup): ADC1, 11/12 dB attenuation, ~3100 mV full scale.
// ============================================================================================
constexpr uint32_t MIC_RATE = 16000;  // recordings (was 8000 before 5 Nov)
int lastMicPp = 0;
uint16_t micMv() { return analogReadMilliVolts(MIC_PIN); }
#if REV_B
// 5 V monitor (rev B): 100k/47k divider, so V5 = V(IO10) x 147/47. Shows a weak charger or a long cord
// sagging, e.g. while the bell rings or Wi-Fi transmits.
uint16_t v5Mv() { return uint16_t(analogReadMilliVolts(V5_PIN) * 147UL / 47UL); }
#endif
inline int rawToMv(int raw) { return raw * 3100 / 4095; }
int micPpMv(uint32_t windowUs) {
  int lo = 4095, hi = 0;
  const uint32_t t0 = micros();
  while (micros() - t0 < windowUs) { const int v = analogRead(MIC_PIN); lo = min(lo, v); hi = max(hi, v); }
  return rawToMv(hi - lo);
}

// Recording (5 Nov rewrite). The old code read the mic with analogRead in a busy loop at 8 kHz with
// no anti-alias filter, so ADC noise and hiss above 4 kHz folded into the voice band. Now:
//   ESP-IDF continuous (DMA) ADC at 64 kHz -> 4th-order low-pass at 3.6 kHz -> keep every 4th sample
//   (16 kHz) -> 2nd-order high-pass at 250 Hz. That is the telephone band, and the ESP32's own ADC
//   noise outside it (about 90% of it) is removed. Samples are int16 in units of 1/8 ADC count.
// Arduino's one-shot ADC (analogRead) has to let go of ADC1 first; it re-attaches by itself on the
// next analogRead. The web server isn't served while recording (same as before: a few seconds).
constexpr uint32_t ADC_RATE = MIC_RATE * 4;
constexpr float REC_SCALE = 8.0f;
constexpr uint32_t REC_MAX_MS = 4000;  // 1 s quiet + 3 s speech in the mic test

struct Biquad {
  float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
  float run(float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
  static Biquad make(bool high, float fs, float fc, float q) {  // RBJ cookbook low/high-pass
    const float w = 2.0f * PI * fc / fs, c = cosf(w), al = sinf(w) / (2.0f * q), a0 = 1.0f + al;
    Biquad f;
    f.b0 = (high ? (1 + c) : (1 - c)) / 2 / a0;
    f.b1 = (high ? -(1 + c) : (1 - c)) / a0;
    f.b2 = f.b0;
    f.a1 = -2 * c / a0;
    f.a2 = (1 - al) / a0;
    return f;
  }
  static Biquad norm(float b0, float b1, float b2, float a0, float a1, float a2) {
    Biquad f; f.b0 = b0 / a0; f.b1 = b1 / a0; f.b2 = b2 / a0; f.a1 = a1 / a0; f.a2 = a2 / a0; return f;
  }
  static Biquad peak(float fs, float f0, float gainDb, float q) {  // RBJ peaking EQ
    const float A = powf(10, gainDb / 40), w = 2.0f * PI * f0 / fs, al = sinf(w) / (2 * q), c = cosf(w);
    return norm(1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
  }
  static Biquad highShelf(float fs, float f0, float gainDb) {  // RBJ high shelf, slope 1
    const float A = powf(10, gainDb / 40), w = 2.0f * PI * f0 / fs, c = cosf(w), al = sinf(w) / 2 * sqrtf(2.0f), sA = 2 * sqrtf(A) * al;
    return norm(A * ((A + 1) + (A - 1) * c + sA), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sA),
                (A + 1) - (A - 1) * c + sA, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sA);
  }
};

// Handset mouthpiece correction (6 Nov). With the cap on, the mouthpiece resonates near 900 Hz (about
// +10 dB) and the voice above 1.25 kHz is 14-21 dB down; foam in the cap didn't help. We chose this
// EQ + noise gate by ear from offline versions (hardware/mic-diag-2026-11-05/listen/).
constexpr float EQ_PEAK_HZ = 900, EQ_PEAK_DB = -9, EQ_PEAK_Q = 2.5f, EQ_SHELF_HZ = 1800, EQ_SHELF_DB = 4;

// The last recording, kept for /last.wav (filtered, 16 kHz) and /last-raw.wav (unfiltered, 64 kHz).
int16_t* recBuf = nullptr;   // REC_MAX_MS at MIC_RATE
int16_t* rawBuf = nullptr;   // REC_MAX_MS at ADC_RATE
uint32_t recN = 0, rawN = 0, adcRateMeasured = ADC_RATE;
volatile uint32_t adcOverflows = 0;

bool recBuffers() {
  if (recBuf) return true;
  if (!psramFound()) { logf("Recording needs PSRAM, which wasn't found."); return false; }
  recBuf = static_cast<int16_t*>(ps_malloc(REC_MAX_MS * MIC_RATE / 1000 * 2));
  rawBuf = static_cast<int16_t*>(ps_malloc(REC_MAX_MS * ADC_RATE / 1000 * 2));
  if (!recBuf || !rawBuf) { free(recBuf); free(rawBuf); recBuf = rawBuf = nullptr; logf("Out of PSRAM for recording."); return false; }
  return true;
}

static bool IRAM_ATTR onAdcOverflow(adc_continuous_handle_t, const adc_continuous_evt_data_t*, void*) {
  adcOverflows = adcOverflows + 1;
  return false;
}

// Record up to `ms` into dst (16 kHz, filtered) and, if given, raw (64 kHz, unfiltered), appending at
// dstN / rawN. more() is called after every 4 ms ADC frame; recording stops early when it returns false
// (6 Nov: message recording watches the hook, keys and silence through it).
template <typename F>
bool recordCore(int16_t* dst, uint32_t& dstN, uint32_t dstMax, int16_t* raw, uint32_t& rawN, uint32_t rawMax, uint32_t ms, F more) {
  ms = min<uint32_t>(ms, uint32_t(uint64_t(dstMax - min(dstN, dstMax)) * 1000 / MIC_RATE));
  // Stop I2S while recording: its clocks put an 821 Hz tone into the mic (6 Nov, mic_diag). Let any
  // queued sound finish first, then hold the audio task off I2S.
  for (const uint32_t t0 = millis(); queuedBytes() && millis() - t0 < 1500;) delay(2);
  audioPaused = true;
  delay(30);
  const bool i2sWasOn = audioReady;
  if (i2sWasOn) audio.end();
  perimanClearPinBus(MIC_PIN);  // release Arduino's one-shot ADC1 unit
#if REV_B
  perimanClearPinBus(V5_PIN);   // the 5 V monitor is on ADC1 too
#endif
  adc_continuous_handle_t h = nullptr;
  adc_continuous_handle_cfg_t hc = {};
  hc.max_store_buf_size = 16384;  // 64 ms at 64 kHz
  hc.conv_frame_size = 1024;      // 256 samples, 4 ms
  if (adc_continuous_new_handle(&hc, &h) != ESP_OK) {
    logf("ADC: continuous mode didn't start.");
    if (i2sWasOn) { audio.setPins(AMP_BCLK, AMP_LRC, AMP_DIN, -1, -1); audioReady = audio.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO); slowI2sEdges(); }
    audioPaused = false;
    return false;
  }
  adc_digi_pattern_config_t pat = {};
  pat.atten = ADC_ATTEN_DB_12;
  pat.channel = MIC_CH;  // GPIO1 on rev A, GPIO9 on rev B
  pat.unit = ADC_UNIT_1;
  pat.bit_width = SOC_ADC_DIGI_MAX_BITWIDTH;
  adc_continuous_config_t cc = {};
  cc.pattern_num = 1;
  cc.adc_pattern = &pat;
  cc.sample_freq_hz = ADC_RATE;
  cc.conv_mode = ADC_CONV_SINGLE_UNIT_1;
  cc.format = ADC_DIGI_OUTPUT_FORMAT_TYPE2;
  adc_continuous_evt_cbs_t cbs = {};
  cbs.on_pool_ovf = onAdcOverflow;
  bool ok = adc_continuous_config(h, &cc) == ESP_OK && adc_continuous_register_event_callbacks(h, &cbs, nullptr) == ESP_OK &&
            adc_continuous_start(h) == ESP_OK;
  auto restartI2s = [&]() {
    if (i2sWasOn) {
      audio.setPins(AMP_BCLK, AMP_LRC, AMP_DIN, -1, -1);
      audioReady = audio.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO); slowI2sEdges();
      if (!audioReady) logf("I2S failed to restart after recording.");
    }
    audioPaused = false;
  };
  if (!ok) { adc_continuous_deinit(h); restartI2s(); logf("ADC: continuous mode didn't start."); return false; }

  Biquad lp1 = Biquad::make(false, ADC_RATE, 3600, 0.5412f), lp2 = Biquad::make(false, ADC_RATE, 3600, 1.3066f);
  Biquad hp = Biquad::make(true, MIC_RATE, 250, 0.7071f);
  Biquad eqPeak = Biquad::peak(MIC_RATE, EQ_PEAK_HZ, EQ_PEAK_DB, EQ_PEAK_Q), eqShelf = Biquad::highShelf(MIC_RATE, EQ_SHELF_HZ, EQ_SHELF_DB);
  const uint32_t settle = ADC_RATE / 20;  // first 50 ms: filters settle, nothing stored
  const uint32_t want = settle + ms * (ADC_RATE / 1000);
  uint8_t frame[1024];
  uint32_t got = 0, t0 = 0;
  float dc = -1;
  adcOverflows = 0;
  while (got < want) {
    uint32_t len = 0;
    if (adc_continuous_read(h, frame, sizeof frame, &len, 200) != ESP_OK) { ok = false; logf("ADC: no data."); break; }
    if (!t0) t0 = micros();
    for (uint32_t i = 0; i + SOC_ADC_DIGI_RESULT_BYTES <= len && got < want; i += SOC_ADC_DIGI_RESULT_BYTES) {
      const adc_digi_output_data_t* d = reinterpret_cast<const adc_digi_output_data_t*>(frame + i);
      if (d->type2.channel != MIC_CH) continue;
      const float x = d->type2.data;
      if (dc < 0) dc = x;                       // DC tracker for the raw copy only (~30 ms)
      dc += (x - dc) * 0.0005f;
      const float y = lp2.run(lp1.run(x - 2048.0f));
      if (got >= settle) {
        if (raw && rawN < rawMax) raw[rawN++] = int16_t(constrain(lroundf((x - dc) * REC_SCALE), -32767L, 32767L));
      }
      if ((got & 3) == 3) {
        const float z = eqShelf.run(eqPeak.run(hp.run(y)));
        if (got >= settle && dstN < dstMax) dst[dstN++] = int16_t(constrain(lroundf(z * REC_SCALE), -32767L, 32767L));
      }
      ++got;
    }
    if (got < want && !more()) break;
  }
  const uint32_t us = micros() - t0;
  adc_continuous_stop(h);
  adc_continuous_deinit(h);
  if (us > 100000) adcRateMeasured = uint32_t(uint64_t(got) * 1000000 / us);
  if (adcOverflows) logf("ADC: %lu buffer overflows while recording (samples lost).", (unsigned long)adcOverflows);
  analogReadMilliVolts(MIC_PIN);  // re-attach the one-shot ADC for the meter and status
  restartI2s();
  return ok;
}

// Record `ms` and append to the test recording buffers (start a new recording with recN = rawN = 0).
bool recordMic(uint32_t ms) {
  if (!recBuffers()) return false;
  return recordCore(recBuf, recN, REC_MAX_MS * MIC_RATE / 1000, rawBuf, rawN, REC_MAX_MS * ADC_RATE / 1000, ms, []() { return true; });
}

// Level of a stretch of recording, in mV at the ADC.
inline float recToMv(float v) { return v / REC_SCALE * 3100.0f / 4095.0f; }
float rmsMv(const int16_t* r, uint32_t n) {
  double s = 0;
  for (uint32_t i = 0; i < n; ++i) s += double(r[i]) * r[i];
  return n ? recToMv(sqrtf(float(s / n))) : 0;
}
int ppMv(const int16_t* r, uint32_t n) {
  int lo = 32767, hi = -32767;
  for (uint32_t i = 0; i < n; ++i) { lo = min(lo, int(r[i])); hi = max(hi, int(r[i])); }
  return n ? int(recToMv(hi - lo)) : 0;
}

// Noise floor of a recording: the 10th percentile of its 20 ms frame levels (in recording units).
float noiseFloor(const int16_t* r, uint32_t n) {
  const uint32_t b = MIC_RATE / 50, frames = n / b;
  if (!frames) return 0;
  std::vector<float> lv(frames);
  for (uint32_t k = 0; k < frames; ++k) {
    double s = 0;
    for (uint32_t i = 0; i < b; ++i) s += double(r[k * b + i]) * r[k * b + i];
    lv[k] = sqrtf(float(s / b));
  }
  std::nth_element(lv.begin(), lv.begin() + frames / 10, lv.end());
  return lv[frames / 10];
}

// Noise gate (downward expander) for playback and messages: below 4x the noise floor the level is
// turned down, by at most 15 dB; opens in 5 ms, closes over 150 ms. In place.
void gateRec(int16_t* r, uint32_t n) {
  const float noise = noiseFloor(r, n);
  if (noise <= 0) return;
  const float thr = 4 * noise, floorGain = 0.178f;  // -15 dB
  const float envK = expf(-1.0f / (0.010f * MIC_RATE)), openK = expf(-1.0f / (0.005f * MIC_RATE)), closeK = expf(-1.0f / (0.150f * MIC_RATE));
  float env2 = thr * thr, g = 1;
  for (uint32_t i = 0; i < n; ++i) {
    const float x = r[i];
    env2 = envK * env2 + (1 - envK) * x * x;
    const float target = constrain(sqrtf(env2) / thr, floorGain, 1.0f);
    const float k = target > g ? openK : closeK;
    g = k * g + (1 - k) * target;
    r[i] = int16_t(lroundf(x * g));
  }
}

// Play a 16 kHz recording at a fixed gain (no more normalising to the peak, which turned hiss up
// along with quiet speech). About 1 V p-p of speech plays at 3x the tone level; never more than 5x.
bool playRecording(const int16_t* rec, uint32_t total) {
  int peak = 1;
  for (uint32_t i = 0; i < total; ++i) peak = max(peak, abs(int(rec[i])));
  const float ref = 500.0f * 4095.0f / 3100.0f * REC_SCALE;  // 500 mV peak = 1 V p-p
  const float scale = min(3.0f * PEAKS[level] / ref, 5.0f * PEAKS[level] / peak);
  return unmute() && writeFrames(total, [&](uint32_t n) -> int16_t {
    return int16_t(constrain(lroundf(rec[n] * scale), -32767L, 32767L));
  }) && silence(200);
}

// ============================================================================================
// Keys, hook, aux: debounced (carrier_bringup), events logged as they happen.
// ============================================================================================
constexpr uint32_t DEBOUNCE_MS = 30;
uint16_t candidate = 0, stable = 0;
uint32_t changedAt = 0;
bool haveStable = false;
char heldKey = 0;
uint32_t heldSince = 0, hookChangedAt = 0, hookChanges = 0;
char lastKeys[25] = "";
char keyQ[16]; uint8_t kqHead = 0, kqTail = 0;
bool liftPending = false;
String dialBuf;

// Rotary dial on AUX (13 Nov, for Phone 02's pulse pair, orange-yellow). A small task samples AUX
// every 1 ms, so pulses are timed even while loop() is busy. The level AUX has held for 0.6 s is
// "rest"; each trip away from rest lasting 20-150 ms is one pulse, so it works whether the contacts
// are closed or open at rest. A digit ends after 250 ms back at rest: 1-9 pulses = 1-9, 10 = 0, and
// it goes into the key queue like a keypad key. Longer than 150 ms away from rest is a held contact
// (a button), not a pulse. Off by default, because a quick tap of a button on AUX would read as a 1:
// 'd' on serial or POST /dial?on=1 turns it on (saved).
constexpr uint8_t DIAL_DEBOUNCE_MS = 4;  // a new level must hold this long
constexpr uint32_t DIAL_PULSE_MIN = 20, DIAL_PULSE_MAX = 150, DIAL_GAP = 250, DIAL_REST = 600;
struct DialEvent { uint8_t pulses; uint16_t breakMs, makeMs; bool held; };  // average break and make
QueueHandle_t dialQ = nullptr;
volatile bool dialOn = false;
String dialDigits;  // the last digits dialled, for the status line and the web page

void dialTask(void*) {
  bool level = digitalRead(AUX_PIN), rest = level, restKnown = false, away = false;
  uint8_t cnt = 0, pulses = 0;
  uint32_t since = millis(), pulseStart = 0, lastEnd = 0, breaks = 0, makes = 0;
  for (;;) {
    vTaskDelay(1);
    const uint32_t now = millis();
    const bool raw = digitalRead(AUX_PIN);
    if (raw == level) cnt = 0;
    else if (++cnt >= DIAL_DEBOUNCE_MS) {
      level = raw; cnt = 0; since = now - DIAL_DEBOUNCE_MS;
      if (restKnown && level != rest) { away = true; pulseStart = since; }  // a pulse starts
      else if (restKnown && away) {                                        // back at rest: it ends
        away = false;
        const uint32_t d = since - pulseStart;
        if (d >= DIAL_PULSE_MIN) {
          if (pulses) makes += pulseStart - lastEnd;
          ++pulses; breaks += d; lastEnd = since;
        }
      }
    }
    if (!restKnown) {  // learn which way the contact rests
      if (now - since >= DIAL_REST) { rest = level; restKnown = true; }
      continue;
    }
    if (away && now - pulseStart > DIAL_PULSE_MAX) {  // held, not dialled: relearn the rest level
      if (pulses && dialOn) { DialEvent e{pulses, 0, 0, true}; xQueueSend(dialQ, &e, 0); }
      pulses = 0; breaks = makes = 0; away = false; restKnown = false; since = pulseStart;
      continue;
    }
    if (pulses && !away && now - lastEnd >= DIAL_GAP) {  // the dial has come to rest: one digit
      if (dialOn) {
        DialEvent e{pulses, uint16_t(breaks / pulses), uint16_t(pulses > 1 ? makes / (pulses - 1) : 0), false};
        xQueueSend(dialQ, &e, 0);
      }
      pulses = 0; breaks = makes = 0;
    }
  }
}

void setDial(bool on) {
  dialOn = on; prefs.putBool("dial", on);
  logf(on ? "Rotary dial on AUX: ON. Dial a digit; each one is printed with its pulse timing."
          : "Rotary dial on AUX: off.");
}

void pushKey(char c) { const uint8_t n = (kqHead + 1) % sizeof keyQ; if (n != kqTail) { keyQ[kqHead] = c; kqHead = n; } }
bool popKey(char& c) { if (kqTail == kqHead) return false; c = keyQ[kqTail]; kqTail = (kqTail + 1) % sizeof keyQ; return true; }
void flushKeys() { kqTail = kqHead; }

// Bits: 0-6 keypad lines (rev A), 7 hook, 8 AUX / dial pulse, 9 dial off-normal (rev B), 10 button (rev B).
uint16_t readInputs() {
  uint16_t m = 0;
#if !REV_B
  for (int i = 0; i < 7; ++i) if (digitalRead(KEY_PIN[i]) == LOW) m |= 1u << i;
#endif
  if (digitalRead(HOOK_PIN) == LOW) m |= 1u << 7;
  if (digitalRead(AUX_PIN) == LOW) m |= 1u << 8;
#if REV_B
  if (digitalRead(OFFNORMAL_PIN) == LOW) m |= 1u << 9;
  if (digitalRead(BUTTON_PIN) == LOW || digitalRead(BOOT_BTN) == LOW) m |= 1u << 10;  // the phone's button or BOOT
#endif
  return m;
}
bool simLifted = false;  // virtual handset (/sim), for testing the call flow without touching the phone
bool hookLifted() { return (stable & (1u << 7)) || simLifted; }

char decodeKey(uint16_t m) {
  const uint8_t cols = m & 0x07, rows = (m >> 3) & 0x0f;
  if (__builtin_popcount(cols) == 1 && __builtin_popcount(rows) == 1) return KEYS[__builtin_ctz(rows)][__builtin_ctz(cols)];
  return 0;
}

void describeKeys(uint16_t m) {
  const uint8_t keys = m & 0x7f;
  if (!keys) { logf("KEYS idle"); return; }
  char b[80]; int n = snprintf(b, sizeof b, "KEYS low:");
  for (int i = 0; i < 7; ++i) if (keys & (1u << i)) n += snprintf(b + n, sizeof b - n, " K%d", i + 1);
  const char k = decodeKey(m);
  if (k) snprintf(b + n, sizeof b - n, "  -> key %c", k);
  logf("%s", b);
}

bool keyIsForJob(char c) {  // during these steps # is a normal key, not "stop"
  return curStep == J_KEYS || curStep == J_ECHO || runningJob == J_LIFT || (c != '#' && runningJob != J_NONE);  // in a call, # is just a key
}

void onKeyDown(char c) {
  const size_t len = strlen(lastKeys);
  if (len >= sizeof lastKeys - 1) memmove(lastKeys, lastKeys + 1, len);  // keep the most recent
  strncat(lastKeys, &c, 1);
  if (runningJob != J_NONE && c == '#' && !keyIsForJob(c)) { abortReq = true; logf("# pressed: stopping %s", jobName(curStep)); return; }
  pushKey(c);
}

void onHook(bool lifted) {
  ++hookChanges; hookChangedAt = millis();
  logf(lifted ? "HOOK closed (LOW): handset lifted" : "HOOK open (HIGH): handset resting");
  dialBuf = "";
  if (!lifted && testMode && !benchMode && runningJob != J_NONE && curStep != J_HOOK) abortReq = true;  // hang-up stops
  if (!lifted && (runningJob == J_LIFT || runningJob == J_PLAYONE)) abortReq = true;
  if (lifted && runningJob == J_RING) abortReq = true;  // lifting the handset stops the bell
  liftPending = lifted && !testMode;                     // the call starts as soon as the phone is free
}

// Digits from the dial task: logged and queued here, on the main loop (logf isn't safe from the task).
void dialService() {
  DialEvent e;
  while (dialQ && xQueueReceive(dialQ, &e, 0) == pdTRUE) {
    const unsigned n = e.pulses, br = e.breakMs, mk = e.makeMs;
    if (e.held) { logf("DIAL: AUX held after %u pulse(s): not a digit.", n); continue; }
    if (n > 10) { logf("DIAL ? (%u pulses, more than 10)", n); continue; }
    const char d = char('0' + n % 10);
    if (n > 1)
      logf("DIAL %c (%u pulses, %.1f pulses/s, break %u ms, make %u ms, %u%% break)", d, n,
           double(1000.0f / float(br + mk)), br, mk, 100u * br / (br + mk));
    else logf("DIAL %c (1 pulse, break %u ms)", d, br);
    if (dialDigits.length() >= 24) dialDigits.remove(0, 1);
    dialDigits += d;
    onKeyDown(d);
  }
}

void pollInputs() {
  dialService();
  const uint32_t now = millis();
  const uint16_t s = readInputs();
  if (s != candidate) { candidate = s; changedAt = now; }
  if ((!haveStable || candidate != stable) && now - changedAt >= DEBOUNCE_MS) {
    const uint16_t diff = candidate ^ stable;
    const bool first = !haveStable;
    stable = candidate; haveStable = true;
    if (first) return;
    if (diff & 0x7f) {
      describeKeys(stable);
      const char k = decodeKey(stable);
      if (!(stable & 0x7f)) heldKey = 0;
      else if (k && k != heldKey) { heldKey = k; heldSince = now; onKeyDown(k); }
    }
    if (diff & (1u << 7)) onHook(stable & (1u << 7));
    if ((diff & (1u << 8)) && !dialOn) logf((stable & (1u << 8)) ? "AUX pressed" : "AUX released");  // a dial logs digits instead
#if REV_B
    if (diff & (1u << 9)) logf((stable & (1u << 9)) ? "DIAL off rest (off-normal)" : "DIAL back at rest (off-normal)");
    if (diff & (1u << 10)) onButton(stable & (1u << 10), now);
#endif
  }
#if REV_B
  buttonTick(now);
  static bool faultWas = false;
  const bool fault = bellFault();
  if (fault != faultWas) {
    faultWas = fault;
    logf(fault ? "BELL DRIVER FAULT (nFAULT low): overcurrent, overheating or low supply. Check the bell wiring."
               : "Bell driver fault cleared.");
  }
#endif
}

#if REV_B
// The spare button (rev B, J6 pin 4), standing in for the keypad's * and # (15 Nov): a short press is
// '*' (in test mode: repeat the last test; in the key echo: stop); held for 2 s with the handset
// lifted, it opens test mode (a rotary dial can't send * # * #).
constexpr uint32_t BUTTON_HOLD_MS = 2000;
uint32_t buttonDownAt = 0;
bool buttonDown = false, buttonHeld = false;
void onButton(bool pressed, uint32_t now) {
  logf(pressed ? "BUTTON pressed" : "BUTTON released");
  if (pressed) { buttonDown = true; buttonHeld = false; buttonDownAt = now; return; }
  buttonDown = false;
  if (!buttonHeld) onKeyDown('*');
}
void buttonTick(uint32_t now) {
  if (!buttonDown || buttonHeld || now - buttonDownAt < BUTTON_HOLD_MS) return;
  buttonHeld = true;
  // BOOT (on the board, so the case is open) works with the handset either way: held with the handset down it
  // opens bench test mode, as serial k does, and held again it leaves (25 Nov: Phone 02 has no button of its own).
  const bool viaBoot = digitalRead(BOOT_BTN) == LOW;
  if (testMode) {
    if (viaBoot && benchMode) { logf("BOOT held 2 s: leaving bench test mode."); exitTestMode(true); }
    return;
  }
  const bool bench = !hookLifted();
  if (bench && !viaBoot) return;  // the phone's own button needs the handset lifted
  logf(bench ? "BOOT held 2 s with the handset down: bench test mode." : "Button held 2 s: test mode.");
  if (runningJob == J_LIFT) { wantTestMode = true; abortReq = true; }  // the call ends, then test mode opens
  else if (runningJob == J_NONE && pendingJob == J_NONE) { flushKeys(); enterTestMode(bench); }
}
#endif

// ============================================================================================
// Messages and the call flow (6 Nov): Phone 01 behaves like the finished phone, as in the project
// plan's "How it works for the household". No server yet: the web page stands in for it, pushing
// test messages from any family member and acting as the web inbox (a household with no phone) for messages
// recorded here. Messages and prompts are stored as IMA ADPCM (adpcm.h), about 20 minutes in all.
//
//   Lift: new messages play oldest first, each announced ("From Sam" + "this morning"); then the
//   dial tone, or a different tone when offline; after 20 s with nothing dialled, the spoken hint
//   ("Dial 1 for the latest message, or 0 to record one") and 20 s more tone. Every key plays its
//   DTMF tone while held. 1-9 plays that message (1 = latest, own messages included), then
//   back to the hint. 0 records. 999 / 112 / 911 gets "This phone can't make calls...". Any digit
//   interrupts a prompt or message; hanging up ends anything. * and # do nothing (* # * # opens the
//   hidden test mode).
//   Recording: "Record your message after the tone", a beep, then up to 2 minutes; a warning beep
//   10 s before the end; hang up to send (the hang-up clunk is trimmed); dial 0 to start again; 15 s
//   without speech stops it; less than about half a second of speech and it's quietly discarded; at the time
//   limit an end tone and "Message sent". Your own messages never light up your own phone.
//   Messages expire after 30 days. A message is heard only if it plays to the end.
// Files: /msg/NNNNN.wav + .txt (from, unix time, new, own, new-for-web) and /prompts/<key>.wav.
// ============================================================================================
std::vector<Msg> msgs;  // oldest first
uint32_t nextMsgId = 1;
bool fsReady = false;
uint8_t playPick = 0;          // J_PLAYONE: 1 = most recent
uint32_t playPickId = 0;       // ...or a message id (from the web page)
constexpr size_t MAX_MSGS = 30;
constexpr uint32_t MSG_MAX_SAMPLES = 125 * MIC_RATE;          // uploads: 2 min + a little
constexpr uint32_t REC_LIMIT_MS = 120000, REC_WARN_MS = 110000;  // recording: 2 min, warning 10 s before
constexpr uint32_t EXPIRE_S = 30UL * 24 * 3600;                // messages expire after 30 days
int8_t me = DEFAULT_ME;  // whose phone this is (index into senders; config.h, then the Family card)

String msgPath(uint32_t id, const char* ext) { char b[24]; snprintf(b, sizeof b, "/msg/%05lu.%s", (unsigned long)id, ext); return b; }
int newMsgCount() { int n = 0; for (auto& m : msgs) n += m.isNew; return n; }
int msgIndex(uint32_t id) { for (size_t i = 0; i < msgs.size(); ++i) if (msgs[i].id == id) return int(i); return -1; }
bool isMe(const String& from) { return me >= 0 && me < N_SENDERS && senderIndex(from) == me; }
bool clockSet() { return time(nullptr) > 1700000000; }
bool online() { return net == NET_STA && WiFi.status() == WL_CONNECTED; }

void saveMsgMeta(size_t i) {
  File f = FFat.open(msgPath(msgs[i].id, "txt"), FILE_WRITE);
  if (!f) { logf("Messages: can't write %s", msgPath(msgs[i].id, "txt").c_str()); return; }
  f.printf("%s\n%lu\n%d\n%d\n%d\n", msgs[i].from.c_str(), (unsigned long)msgs[i].at, msgs[i].isNew, msgs[i].own, msgs[i].webNew);
  f.close();
}

void loadMsgs() {
  msgs.clear();
  if (!FFat.exists("/msg")) FFat.mkdir("/msg");
  if (!FFat.exists("/prompts")) FFat.mkdir("/prompts");
  std::vector<String> names;
  File dir = FFat.open("/msg");
  for (File f = dir.openNextFile(); f; f = dir.openNextFile()) names.push_back(String(f.name()));
  dir.close();
  FFat.remove("/msg/incoming.tmp");
  for (auto& n : names) {
    if (!n.endsWith(".txt")) continue;
    Msg m;
    m.id = n.toInt();
    File t = FFat.open(String("/msg/") + n);
    m.from = t.readStringUntil('\n');
    m.at = t.readStringUntil('\n').toInt();
    m.isNew = t.readStringUntil('\n').toInt() == 1;
    m.own = t.readStringUntil('\n').toInt() == 1;     // missing in files from before 6 Nov: 0
    m.webNew = t.readStringUntil('\n').toInt() == 1;
    t.close();
    adpcm::Reader r;
    if (!r.open(FFat, msgPath(m.id, "wav").c_str())) { logf("Messages: %s isn't readable; skipped.", msgPath(m.id, "wav").c_str()); continue; }
    m.samples = r.samples();
    r.close();
    msgs.push_back(m);
    nextMsgId = max(nextMsgId, m.id + 1);
  }
  std::sort(msgs.begin(), msgs.end(), [](const Msg& a, const Msg& b) { return a.id < b.id; });
}

void deleteMsgAt(size_t i) {
  FFat.remove(msgPath(msgs[i].id, "wav"));
  FFat.remove(msgPath(msgs[i].id, "txt"));
  msgs.erase(msgs.begin() + i);
}

// Keep at most MAX_MSGS, dropping the oldest heard ones first.
void pruneMsgs() {
  while (msgs.size() > MAX_MSGS) {
    size_t victim = 0;
    for (size_t i = 0; i < msgs.size(); ++i) if (!msgs[i].isNew) { victim = i; break; }
    logf("Messages: removing old message %lu to make room.", (unsigned long)msgs[victim].id);
    deleteMsgAt(victim);
  }
}

// Messages expire after 30 days (only once the clock is set; never during a call).
void expireMsgs() {
  if (!clockSet()) return;
  const uint32_t now = time(nullptr);
  for (size_t i = 0; i < msgs.size();) {
    if (msgs[i].at > 1700000000 && now > msgs[i].at && now - msgs[i].at > EXPIRE_S) {
      logf("Messages: message %lu from %s has expired (30 days).", (unsigned long)msgs[i].id, msgs[i].from.c_str());
      deleteMsgAt(i);
    } else ++i;
  }
}

bool stillLifted() { return hookLifted() || benchMode; }
bool keyWaiting() { return kqHead != kqTail; }


// Play a stored message or prompt. Prompts and messages are normalised to about 0.7 of full scale
// (the web page and the prompt script do it for uploads; recordings here are normalised on saving).
PlayEnd playFile(const String& path, bool interruptible) {
  adpcm::Reader r;
  if (!r.open(FFat, path.c_str())) { logf("Can't play %s.", path.c_str()); return P_DONE; }
  const float scale = 4.0f * PEAKS[level] / 23000.0f;
  if (!unmute()) { r.close(); return P_STOP; }
  const uint32_t total = r.samples();
  PlayEnd end = P_DONE;
  for (uint32_t done = 0; done < total;) {
    if (runningJob == J_LIFT && !stillLifted()) { end = P_STOP; break; }
    if (interruptible && keyWaiting()) { flushAudio(); end = P_KEY; break; }
    const uint32_t n = min<uint32_t>(256, total - done);
    if (!writeFrames(n, [&](uint32_t) -> int16_t {
          int16_t x = 0;
          r.next(x);
          const long v = lroundf(x * scale);  // once: constrain() is a macro
          return int16_t(constrain(v, -32767L, 32767L));
        })) { end = P_STOP; break; }
    done += n;
  }
  r.close();
  return end;
}

// ---- Spoken prompts (make them with tools/make_prompts.py or record your own; replace any of
// them on the web page). Name clips ("From Sam") follow the family list.
struct PromptDef { const char* key; const char* text; };
const PromptDef PROMPTS[] = {
  {"hint", "Dial 1 for the latest message, or 0 to record one."},
  {"record", "Record your message after the tone, then hang up to send it."},
  {"sent", "Message sent."},
  {"none", "There's no message there."},
  {"emergency", "This phone can't make calls or reach emergency services."},
  {"you", "Your message"},
  {"from_other", "From someone"},
  {"t_now", "just now"}, {"t_morning", "this morning"}, {"t_afternoon", "this afternoon"},
  {"t_evening", "this evening"}, {"t_lastnight", "last night"}, {"t_ymorning", "yesterday morning"},
  {"t_yafternoon", "yesterday afternoon"}, {"t_yevening", "yesterday evening"},
  {"t_sun", "on Sunday"}, {"t_mon", "on Monday"}, {"t_tue", "on Tuesday"}, {"t_wed", "on Wednesday"},
  {"t_thu", "on Thursday"}, {"t_fri", "on Friday"}, {"t_sat", "on Saturday"},
  {"t_lastweek", "last week"}, {"t_older", "a while ago"},
};
constexpr int N_PROMPTS = sizeof PROMPTS / sizeof PROMPTS[0];
String fromKey(int i) { return i >= 0 && i < N_SENDERS ? "from" + String(i) : String("from_other"); }
String promptText(const String& key) {
  for (const PromptDef& p : PROMPTS) if (key == p.key) return p.text;
  if (key.startsWith("from") && key.length() == 5 && isdigit((unsigned char)key[4])) {
    String n = senders[key[4] - '0'].name; n.replace("&", "and");
    return "From " + n;
  }
  return "";
}
bool promptKeyOk(const String& key) { return !promptText(key).isEmpty(); }
String promptPath(const String& key) { return "/prompts/" + key + ".wav"; }
bool havePrompt(const String& key) { return fsReady && FFat.exists(promptPath(key)); }

PlayEnd playPrompt(const String& key, bool interruptible = true) {
  if (!havePrompt(key)) { logf("Prompt \"%s\" isn't recorded yet (%s).", key.c_str(), promptText(key).c_str()); return P_DONE; }
  return playFile(promptPath(key), interruptible);
}

// "this morning", "yesterday evening", "on Tuesday"... in the phone's time zone (UK).
const char* whenKey(uint32_t at) {
  if (!clockSet() || at < 1700000000) return nullptr;
  const time_t now = time(nullptr), t = at;
  if (t >= now || now - t < 15 * 60) return "t_now";
  struct tm a, n;
  localtime_r(&t, &a); localtime_r(&now, &n);
  struct tm a0 = a, n0 = n;
  a0.tm_hour = n0.tm_hour = 12; a0.tm_min = n0.tm_min = a0.tm_sec = n0.tm_sec = 0;
  const long days = lround(difftime(mktime(&n0), mktime(&a0)) / 86400.0);
  const int h = a.tm_hour;
  const bool night = h < 5, morning = h >= 5 && h < 12, afternoon = h >= 12 && h < 17;
  static const char* const DAY[7] = {"t_sun", "t_mon", "t_tue", "t_wed", "t_thu", "t_fri", "t_sat"};
  if (days == 0) return night ? "t_lastnight" : morning ? "t_morning" : afternoon ? "t_afternoon" : "t_evening";
  if (days == 1 && !night) return morning ? "t_ymorning" : afternoon ? "t_yafternoon" : "t_yevening";
  if (days <= 6) return DAY[a.tm_wday];
  if (days <= 13) return "t_lastweek";
  return "t_older";
}

bool sndChime() { return unmute() && playTone(784, 200) && playTone(587, 320) && silence(350); }  // "ding-dong"

// "From Sam, this morning" (or "Your message, ..."); the ding-dong if no name clip is recorded yet.
PlayEnd announce(const Msg& m) {
  const String who = m.own ? String("you") : fromKey(senderIndex(m.from));
  if (!havePrompt(who)) return sndChime() ? P_DONE : P_STOP;
  PlayEnd e = playPrompt(who);
  if (e != P_DONE) return e;
  const char* when = whenKey(m.at);
  if (when && havePrompt(when)) {
    if (!silence(120)) return P_STOP;
    e = playPrompt(when);
    if (e != P_DONE) return e;
  }
  return silence(350) ? P_DONE : P_STOP;
}

// Announce and play message i; marks it heard only if it played to the end.
PlayEnd playMessage(size_t i) {
  const Msg m = msgs[i];  // copy: the list may change while it plays
  char when[24] = "time unknown";
  if (m.at > 1700000000) { time_t t = m.at; struct tm tm; localtime_r(&t, &tm); strftime(when, sizeof when, "%d %b %H:%M", &tm); }
  logf("Playing message %lu from %s (%s, %.1f s)%s.", (unsigned long)m.id, m.from.c_str(), when, m.samples / float(MIC_RATE),
       m.isNew ? ", new" : "");
  PlayEnd e = announce(m);
  if (e == P_DONE) e = playFile(msgPath(m.id, "wav"), true);
  if (e != P_DONE) { logf("  stopped before the end%s.", m.isNew ? ": still new" : ""); return e; }
  const int j = msgIndex(m.id);
  if (j >= 0 && msgs[j].isNew) { msgs[j].isNew = false; saveMsgMeta(j); logf("  heard: no longer new."); }
  return silence(300) ? P_DONE : P_STOP;
}

// Dial tone (DIAL_TONE_A + DIAL_TONE_B in config.h; the UK's is 350 + 450 Hz, continuous) when online; when offline, 400 Hz on and off (375 ms each),
// so the household hears that something is different. Stops on a key (left in the queue) or hang-up.
PlayEnd lineTone(uint32_t maxMs) {
  if (!stillLifted()) return P_STOP;
  if (keyWaiting()) return P_KEY;
  if (!unmute()) return P_STOP;
  const bool off = offlineNow();
  if (off) logf("Offline: playing the offline tone instead of the dial tone.");
  const int16_t peak = PEAKS[level];
  const uint32_t fade = SAMPLE_RATE / 100, maxN = SAMPLE_RATE / 1000 * maxMs;
  uint32_t t = 0;
  for (;;) {
    if (keyWaiting()) { flushAudio(); return P_KEY; }
    if (!stillLifted() || abortReq) { stopAudio(); return P_STOP; }
    const bool last = t + 320 >= maxN;
    const uint32_t n = last ? fade : 320, base = t;
    const bool ok = writeFrames(n, [&](uint32_t i) -> int16_t {
      const uint32_t k = (base + i) % SAMPLE_RATE;
      float env = min(1.0f, float(base + i) / fade);
      if (last) env = min(env, float(n - i - 1) / fade);
      float s;
      if (off) {
        const uint32_t ph = (base + i) % (SAMPLE_RATE * 3 / 4), on = SAMPLE_RATE * 3 / 8;  // 375 ms on, 375 off
        const float g = ph < on ? min(1.0f, min(float(ph), float(on - ph)) / fade) : 0.0f;
        s = g * sinf(2.0f * PI * 400.0f * k / SAMPLE_RATE);
      } else {
        s = DIAL_TONE_B > 0 ? 0.5f * (sinf(2.0f * PI * DIAL_TONE_A * k / SAMPLE_RATE) + sinf(2.0f * PI * DIAL_TONE_B * k / SAMPLE_RATE))
                            : sinf(2.0f * PI * DIAL_TONE_A * k / SAMPLE_RATE);
      }
      return int16_t(lroundf(peak * env * s));
    });
    if (!ok) return P_STOP;
    t += n;
    if (last) return silence(100) ? P_DONE : P_STOP;
  }
}

// Key tone (6 Nov): the standard DTMF pair for the key, for as long as it's held (at least 80 ms, at
// most 1 s), as a push-button phone sounds on a real line. Fed 16 ms at a time with at most ~40 ms
// queued, so it starts within a few ms of the key press (when the amp is already on) and stops when
// the key is let go. Not during recording (the earpiece is off then). False on hang-up.
bool keyTone(char c) {
#if REV_B
  return stillLifted();  // a rotary dial makes its own clicks; its digits arrive after the dial is back at rest
#endif
  float lo = 0, hi = 0;
  for (int r = 0; r < 4; ++r) for (int k = 0; k < 3; ++k) if (KEYS[r][k] == c) { lo = DTMF_ROW[r]; hi = DTMF_COL[k]; }
  if (!lo || !unmute()) return stillLifted();
  const int16_t peak = int16_t(PEAKS[level] * 0.7f);
  const uint32_t t0 = millis(), fade = SAMPLE_RATE / 200, chunk = SAMPLE_RATE / 62;  // 5 ms fades, 16 ms chunks
  uint32_t n = 0;
  bool releasing = false;
  while (!releasing) {
    const uint32_t held = millis() - t0;
    releasing = held >= 1000 || (held >= 80 && heldKey != c);
    if (!stillLifted()) { flushAudio(); return false; }
    if (!releasing && queuedBytes() > SAMPLE_RATE * 4 * 40 / 1000) { service(); delay(1); continue; }
    const uint32_t len = releasing ? fade : chunk, base = n;
    if (!writeFrames(len, [&](uint32_t i) -> int16_t {
          const uint32_t k = base + i;
          float env = min(1.0f, float(k) / fade);
          if (releasing) env = min(env, float(len - i - 1) / fade);
          const float s = 0.5f * (sinf(2.0f * PI * lo * k / SAMPLE_RATE) + sinf(2.0f * PI * hi * k / SAMPLE_RATE));
          return int16_t(lroundf(peak * env * s));
        })) return false;
    n += len;
  }
  return true;
}

// Wait silently for a digit; false on hang-up or Stop.
bool waitDigit(char& c) {
  muteAmp();
  for (;;) {
    if (!stillLifted() || abortReq) return false;
    if (popKey(c)) return true;
    service();
    delay(2);
  }
}

// ---- Recording (dial 0) ----
int16_t* msgRec = nullptr;  // up to 2 min at 16 kHz in PSRAM (3.8 MB)
uint32_t msgRecN = 0;
constexpr uint32_t MSG_REC_MAX = (REC_LIMIT_MS / 1000 + 1) * MIC_RATE;

// Voice detection (plan, "Voice detection"): 20 ms frames; speech = louder than 4x the background
// (the quietest 200 ms so far) and than 5 mV rms at the ADC. Thresholds are first guesses to tune
// on real recordings.
constexpr uint32_t VAD_FRAME = MIC_RATE / 50;
constexpr float VAD_MIN = 5.0f * 4095.0f / 3100.0f * REC_SCALE;  // 5 mV rms in recording units
// Speech = a 20 ms frame above VAD_RATIO times the quietest background; a message needs MIN_SPEECH_FRAMES of
// it. 28 Nov: 3x and 0.5 s (were 4x and 1 s), because Phone 01's noisier mic counted only 0.6-0.8 s of a
// spoken 3-4 s message and discarded it. A lift, 0 and hang-up still sends nothing.
constexpr float VAD_RATIO = 3.0f;
constexpr uint32_t MIN_SPEECH_FRAMES = 25;
uint32_t vadDone = 0, speechFrames = 0, lastSpeechMs = 0;
float vadFloor = 1e9f, vadWin[10], vadLoudest = 0;
double speechEnergy = 0;
uint8_t vadWinN = 0;

void vadReset() { vadDone = 0; speechFrames = 0; speechEnergy = 0; vadFloor = 1e9f; vadWinN = 0; vadLoudest = 0; lastSpeechMs = millis(); }
void vadUpdate() {
  while (vadDone + VAD_FRAME <= msgRecN) {
    double e = 0;
    for (uint32_t i = 0; i < VAD_FRAME; ++i) { const float x = msgRec[vadDone + i]; e += x * x; }
    const float rms = sqrtf(float(e / VAD_FRAME));
    vadLoudest = max(vadLoudest, rms);
    vadWin[vadWinN++ % 10] = rms;
    if (vadWinN >= 10) {
      float avg = 0;
      for (float v : vadWin) avg += v;
      vadFloor = min(vadFloor, avg / 10);
    }
    if (rms > max(VAD_RATIO * (vadFloor < 1e8f ? vadFloor : rms), VAD_MIN) && vadWinN >= 10) {
      ++speechFrames; speechEnergy += e / VAD_FRAME; lastSpeechMs = millis();
    }
    vadDone += VAD_FRAME;
  }
}

// One stretch of recording, appended to msgRec. The I2S output is off meanwhile (6 Nov mic fix), so
// there's no sidetone yet.
RecEnd recordSegment(uint32_t ms) {
  RecEnd why = REC_LIMIT;
  const bool ok = recordCore(msgRec, msgRecN, MSG_REC_MAX, nullptr, rawN, 0, ms, [&]() {
    pollInputs();
    vadUpdate();
    char c;
    while (popKey(c)) if (c == '0') { why = REC_RESTART; return false; }  // other digits are ignored
    if (!stillLifted()) { why = REC_HANGUP; return false; }
    if (abortReq) { why = REC_STOP; return false; }
    if (millis() - lastSpeechMs > 15000) { why = REC_SILENCE; return false; }
    return true;
  });
  return ok ? why : REC_FAIL;
}

// Save the recording as a message from this phone, if it has enough speech (about half a second).
bool saveRecording() {
  vadUpdate();
  const float secs = msgRecN / float(MIC_RATE), speech = speechFrames * 0.02f;
  logf("Recording levels (rms at the ADC): background %.1f mV, loudest 20 ms %.1f mV; speech counts above %.1f mV.",
       recToMv(vadFloor < 1e8f ? vadFloor : 0), recToMv(vadLoudest), recToMv(max(VAD_RATIO * (vadFloor < 1e8f ? vadFloor : 0), VAD_MIN)));
  if (speechFrames < MIN_SPEECH_FRAMES) { logf("Recording: %.1f s with only %.1f s of speech: discarded, not sent.", secs, speech); return false; }
  gateRec(msgRec, msgRecN);  // the 6 Nov noise gate, as for the mic test's playback
  // Loudness: speech at about -18 dBFS, peaks at most 0.7 of full scale, at most +24 dB.
  int peak = 1;
  for (uint32_t i = 0; i < msgRecN; ++i) peak = max(peak, abs(int(msgRec[i])));
  const float speechRms = sqrtf(float(speechEnergy / max<uint32_t>(speechFrames, 1)));
  const float gain = min(min(4100.0f / max(speechRms, 1.0f), 23000.0f / peak), 16.0f);
  Msg m;
  m.id = nextMsgId++;
  m.from = me >= 0 && me < N_SENDERS ? senders[me].name : "This phone";
  m.at = time(nullptr);
  m.isNew = false; m.own = true; m.webNew = true;
  adpcm::Writer w;
  bool ok = w.open(FFat, msgPath(m.id, "wav").c_str());
  for (uint32_t i = 0; ok && i < msgRecN; ++i) { const long v = lroundf(msgRec[i] * gain); w.push(int16_t(constrain(v, -32767L, 32767L))); }
  ok = w.close() && ok;
  if (!ok) { FFat.remove(msgPath(m.id, "wav")); logf("Recording: couldn't save it (storage full?)."); return false; }
  m.samples = w.samples();
  msgs.push_back(m);
  saveMsgMeta(msgs.size() - 1);
  pruneMsgs();
  logf("Recording saved as message %lu: %.1f s (%.1f s of speech), gain %.1fx. Sent to the web inbox.", (unsigned long)m.id, secs, speech, gain);
  relayQueue(m.id);  // up to the relay server, which passes it to the other phones
  return true;
}

bool sndBeep() { return unmute() && playTone(1000, 350) && silence(60); }
bool sndWarn() { return unmute() && playTone(1400, 120) && silence(80) && playTone(1400, 120) && silence(60); }
bool sndEnd() { return unmute() && playTone(800, 200) && playTone(600, 400) && silence(150); }

PlayEnd recordFlow() {
  if (!msgRec) msgRec = static_cast<int16_t*>(ps_malloc(MSG_REC_MAX * 2));
  if (!msgRec) { logf("Recording needs PSRAM, which isn't available."); sndFail(); return P_DONE; }
  for (;;) {  // dialling 0 while recording scraps it and starts again
    logf("RECORD: prompt, beep, then up to 2 minutes. Hang up to send, 0 to start again.");
    if (playPrompt("record", false) == P_STOP) return P_STOP;
    flushKeys();
    if (!sndBeep()) return P_STOP;
    muteAmp();
    msgRecN = 0;
    vadReset();
    RecEnd e = recordSegment(REC_WARN_MS);
    if (e == REC_LIMIT) {  // 10 s left
      if (!sndWarn()) return P_STOP;
      muteAmp();
      e = recordSegment(REC_LIMIT_MS - REC_WARN_MS);
    }
    switch (e) {
      case REC_RESTART: logf("Recording: 0 dialled, starting again."); continue;
      case REC_HANGUP:  // hang up to send; trim the clunk of the handset going down
        msgRecN = msgRecN > MIC_RATE / 2 ? msgRecN - MIC_RATE / 2 : 0;
        saveRecording();
        return P_STOP;
      case REC_SILENCE:
        logf("Recording: 15 s without speech, stopped.");
        if (saveRecording()) { if (!sndEnd()) return P_STOP; if (playPrompt("sent", false) == P_STOP) return P_STOP; }
        return P_DONE;
      case REC_LIMIT:
        logf("Recording: 2-minute limit.");
        if (!sndEnd()) return P_STOP;
        if (saveRecording() && playPrompt("sent", false) == P_STOP) return P_STOP;
        return P_DONE;
      case REC_STOP: logf("Recording stopped from the web page: discarded."); return P_STOP;
      default: logf("Recording failed (see above)."); sndFail(); return P_DONE;
    }
  }
}

// ---- The call: from lifting the handset until it's put down ----
String svcDigits;         // * and # (and digits) for the hidden * # * # test-mode code
char recent[3] = {0, 0, 0};
uint32_t recentAt[3] = {0, 0, 0};

// 999, 112 or 911 dialled within 5 s.
bool emergencyDialled(char c) {
  recent[0] = recent[1]; recent[1] = recent[2]; recent[2] = c;
  recentAt[0] = recentAt[1]; recentAt[1] = recentAt[2]; recentAt[2] = millis();
  if (recentAt[2] - recentAt[0] > 5000 || !recent[0]) return false;
  const char d[4] = {recent[0], recent[1], recent[2], 0};
  if (!strcmp(d, "999") || !strcmp(d, "112") || !strcmp(d, "911")) { recent[0] = recent[1] = recent[2] = 0; return true; }
  return false;
}

constexpr uint32_t LIFT_PAUSE_MS = 700;  // time to bring the handset to the ear (28 Nov)
void liftJob() {
  svcDigits = "";
  // 0. With something new to play: a short pause, then a soft "ding-dong", so the first words of
  //    "From Sam" aren't spoken before the handset reaches the ear (28 Nov). A digit
  //    skips it; with nothing new, the dial tone starts at once, as on a real line.
  if (newMsgCount() > 0 && !keyWaiting()) {
    muteAmp();
    if (!waitMs(LIFT_PAUSE_MS) || !stillLifted()) return;
    if (!keyWaiting() && !sndChime()) return;
  }
  // 1. New messages, oldest first (your own are never new). A digit skips straight to the menu.
  int played = 0;
  for (;;) {
    if (!stillLifted() || abortReq) return;
    if (keyWaiting()) break;
    int next = -1;
    for (size_t i = 0; i < msgs.size(); ++i) if (msgs[i].isNew) { next = int(i); break; }
    if (next < 0) break;
    const PlayEnd e = playMessage(next);
    if (e == P_STOP) return;
    if (e == P_KEY) break;
    ++played;
  }
  if (played) logf("Played %d new message%s.", played, played == 1 ? "" : "s");
  // 2. The menu: dial tone (the hint after 20 s of it), then one digit at a time until hang-up.
  for (;;) {
    char c;
    if (!popKey(c)) {  // dial tone; the spoken hint only if nothing is dialled for 20 s (6 Nov)
      PlayEnd e = lineTone(20000);
      if (e == P_DONE) e = playPrompt("hint");
      if (e == P_DONE) e = lineTone(20000);
      if (e == P_STOP) return;
      if (!popKey(c) && !waitDigit(c)) return;
    }
    if (!keyTone(c)) return;
    svcDigits += c;
    if (svcDigits.length() > 4) svcDigits.remove(0, svcDigits.length() - 4);
    if (svcDigits == "*#*#") { logf("* # * #: test mode."); wantTestMode = true; return; }
    if (emergencyDialled(c)) {
      logf("Emergency number dialled.");
      stopAudio();
      if (playPrompt("emergency") == P_STOP) return;
      continue;
    }
    if (c >= '1' && c <= '9') {
      const int n = c - '0';
      PlayEnd e;
      if (n > int(msgs.size())) { logf("Dialled %d: there are only %u messages.", n, unsigned(msgs.size())); e = playPrompt("none"); }
      else e = playMessage(msgs.size() - n);
      if (e == P_STOP) return;
    } else if (c == '0') {
      if (recordFlow() == P_STOP) return;
    }
    // * and # alone do nothing (rotary and push-button phones behave the same)
  }
}

// Play on the phone from the web page (no handset needed).
void playOneJob() {
  int i = -1;
  if (playPickId) { i = msgIndex(playPickId); playPickId = 0; }
  else if (playPick >= 1 && playPick <= msgs.size()) i = int(msgs.size()) - playPick;
  if (i < 0) { logf("No message %u.", playPick); return; }
  playMessage(i);
}
String promptToPlay;
void promptJob() { logf("Prompt %s: \"%s\"", promptToPlay.c_str(), promptText(promptToPlay).c_str()); playPrompt(promptToPlay, false); }

// ---- The light while anything is new: each sender with a new message shows their colour and
// flash pattern for one cycle (2.4 s), in turn; amber takes a turn when the phone is offline.
// Quiet hours: no bell for new messages, light at 15 %. Set by the relay server's check-in replies
// (settings quiet_start / quiet_end, hours 0-23; equal = none) and kept in Preferences; config.h's
// DEFAULT_QUIET_START/END until a server says otherwise (28 Nov: so test phones can ring at night).
uint8_t quietStart = DEFAULT_QUIET_START, quietEnd = DEFAULT_QUIET_END;
bool quietHours() {
  if (!clockSet() || quietStart == quietEnd) return false;
  const time_t now = time(nullptr); struct tm t; localtime_r(&now, &t);
  const int h = t.tm_hour;
  return quietStart < quietEnd ? (h >= quietStart && h < quietEnd) : (h >= quietStart || h < quietEnd);
}
bool newMessageLight(bool offline) {
  int who[MAX_MSGS + 2], n = 0;
  for (auto& m : msgs) {
    if (!m.isNew) continue;
    const int s = senderIndex(m.from);
    bool seen = false;
    for (int k = 0; k < n; ++k) seen |= who[k] == s;
    if (!seen && n < int(MAX_MSGS)) who[n++] = s;
  }
  if (!n) return false;
  if (offline) who[n++] = -100;
  const uint32_t now = millis();
  const int w = who[(now / PAT_MS) % n];
  if (w == -100) { const float k = (now % 2000) < 1000 ? ledDim : 0; ledRGB(255 * k, 100 * k, 0); }
  else ledShowSender(senderAt(w), now, ledDim);
  return true;
}

// Ring a sender's ringtone with their light (new message, or a preview from the web page).
bool startRing(int who, const char* why) {
  if (who < -1 || who >= N_SENDERS) who = -1;
  ringSender = who;
  return requestJob(J_RING, why);
}
void ringJob() {
  ringStartedAt = millis();
  const Sender& s = senderAt(ringSender);
  logf("Ringtone for %s: %s, light %02X%02X%02X %s.", s.name, s.ring, s.r, s.g, s.b, PATTERN_NAMES[s.pattern % N_PATTERNS]);
  muteAmp();
  if (!playRingtone(s.ring)) return;
  // let the light finish its current cycle, so even a short ringtone shows the whole flash pattern once
  waitMs(PAT_MS - (millis() - ringStartedAt) % PAT_MS);
}

// ---- Receiving audio from the web page (messages and prompts): a 16 kHz mono 16-bit WAV with the
// canonical 44-byte header, converted to ADPCM as it arrives.
struct WavUpload {
  adpcm::Writer w;
  uint8_t hdr[44];
  uint32_t hdrN = 0, samples = 0;
  uint8_t odd = 0; bool haveOdd = false;
  String err, tmp;
} wavUp;
bool upDing = false;
uint32_t upAt = 0;

bool wavHeaderOk(const uint8_t* h) {
  auto u16 = [&](int a) { return uint16_t(h[a] | h[a + 1] << 8); };
  auto u32 = [&](int a) { return uint32_t(h[a] | h[a + 1] << 8 | h[a + 2] << 16 | uint32_t(h[a + 3]) << 24); };
  return !memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVEfmt ", 8) && !memcmp(h + 36, "data", 4) && u16(20) == 1 &&
         u16(22) == 1 && u32(24) == 16000 && u16(34) == 16;
}

// Returns true when a finished, valid upload is waiting in wavUp.tmp.
bool takeUpload(const String& tmp) {
  HTTPUpload& u = server.upload();
  if (u.status == UPLOAD_FILE_START) {
    wavUp.err = ""; wavUp.hdrN = 0; wavUp.samples = 0; wavUp.haveOdd = false; wavUp.tmp = tmp;
    if (!fsReady) { wavUp.err = "storage isn't working"; return false; }
    for (size_t i = 0; i < msgs.size() && FFat.totalBytes() - FFat.usedBytes() < 1200000;)  // room for 2 min
      if (!msgs[i].isNew) deleteMsgAt(i); else ++i;
    if (!wavUp.w.open(FFat, tmp.c_str())) wavUp.err = "can't create the file";
  } else if (u.status == UPLOAD_FILE_WRITE) {
    if (!wavUp.err.isEmpty()) return false;
    const uint8_t* p = u.buf;
    size_t n = u.currentSize;
    while (n && wavUp.hdrN < 44) { wavUp.hdr[wavUp.hdrN++] = *p++; --n; if (wavUp.hdrN == 44 && !wavHeaderOk(wavUp.hdr)) { wavUp.err = "not a 16 kHz mono 16-bit WAV"; return false; } }
    while (n) {
      if (!wavUp.haveOdd) { wavUp.odd = *p++; --n; wavUp.haveOdd = true; continue; }
      wavUp.w.push(int16_t(wavUp.odd | (*p++ << 8))); --n; wavUp.haveOdd = false;
      if (++wavUp.samples > MSG_MAX_SAMPLES) { wavUp.err = "too long (2 minutes at most)"; return false; }
    }
  } else if (u.status == UPLOAD_FILE_END || u.status == UPLOAD_FILE_ABORTED) {
    const bool ok = wavUp.w.close();
    if (u.status == UPLOAD_FILE_ABORTED) wavUp.err = "upload interrupted";
    else if (wavUp.err.isEmpty() && wavUp.hdrN < 44) wavUp.err = "not a WAV file";
    else if (wavUp.err.isEmpty() && !ok) wavUp.err = "storage full";
    if (!wavUp.err.isEmpty()) { FFat.remove(tmp); return false; }
    return true;
  }
  return false;
}

void handleMessageUpload() {
  if (!takeUpload("/msg/incoming.tmp")) return;
  Msg m;
  m.id = nextMsgId++;
  m.from = server.arg("from"); m.from.trim(); m.from.replace("\n", " ");
  if (m.from.isEmpty()) m.from = "Test";
  if (m.from.length() > 24) m.from = m.from.substring(0, 24);
  const uint32_t now = time(nullptr);
  const long ago = server.hasArg("ago") ? server.arg("ago").toInt() : 0;  // testing announcements: "sent" earlier
  m.at = clockSet() && ago > 0 ? now - ago : now;
  m.samples = wavUp.samples;
  m.own = isMe(m.from);  // a test message "from" this phone's own household: never lights it up
  m.isNew = !m.own;
  m.webNew = false;
  FFat.rename("/msg/incoming.tmp", msgPath(m.id, "wav"));
  msgs.push_back(m);
  saveMsgMeta(msgs.size() - 1);
  pruneMsgs();
  upDing = server.arg("ding") == "1" && !m.own;
  logf("New message %lu from %s: %.1f s%s. %d new.", (unsigned long)m.id, m.from.c_str(), m.samples / float(MIC_RATE),
       m.own ? " (this phone's own household: not new here)" : "", newMsgCount());
}

void handleMessageDone() {
  if (!wavUp.err.isEmpty()) { sendText(400, "Not saved: " + wavUp.err); wavUp.err = ""; return; }
  if (msgs.empty()) { sendText(400, "Nothing received"); return; }
  const Msg& m = msgs.back();
  const int who = senderIndex(m.from);
  if (m.own) { sendText(200, "Saved as this phone's own message: it's in the 1-9 list but doesn't light the phone up."); return; }
  sendText(200, "Sent from " + String(senderAt(who).name) + ": the light now shows their colour" +
                (upDing ? " and the bell plays their ringtone (" + String(senderAt(who).ring) + ")." : "."));
  if (upDing) startRing(who, "new message");
  upDing = false;
}

void handleMessageList() {
  String j = "{\"free\":" + String(fsReady ? uint32_t(FFat.totalBytes() - FFat.usedBytes()) : 0) + ",\"msgs\":[";
  for (size_t i = msgs.size(); i-- > 0;) {  // newest first
    const Msg& m = msgs[i];
    j += "{\"id\":" + String(m.id) + ",\"from\":" + jsonEscape(m.from.c_str()) + ",\"at\":" + String(m.at) +
         ",\"secs\":" + String(m.samples / float(MIC_RATE), 1) + ",\"new\":" + (m.isNew ? "true" : "false") +
         ",\"own\":" + (m.own ? "true" : "false") + ",\"webnew\":" + (m.webNew ? "true" : "false") + "}";
    if (i) j += ",";
  }
  server.send(200, "application/json", j + "]}");
}

// Send a stored file to the browser as plain 16-bit PCM WAV (browsers don't play IMA ADPCM).
void sendDecoded(const String& path, const String& name) {
  adpcm::Reader r;
  if (!r.open(FFat, path.c_str())) { server.send(404, "text/plain", "Not found"); return; }
  const uint32_t n = r.samples();
  uint8_t h[44];
  memcpy(h, "RIFF", 4); adpcm::put32(h + 4, 36 + 2 * n); memcpy(h + 8, "WAVEfmt ", 8); adpcm::put32(h + 16, 16);
  adpcm::put16(h + 20, 1); adpcm::put16(h + 22, 1); adpcm::put32(h + 24, MIC_RATE); adpcm::put32(h + 28, MIC_RATE * 2);
  adpcm::put16(h + 32, 2); adpcm::put16(h + 34, 16); memcpy(h + 36, "data", 4); adpcm::put32(h + 40, 2 * n);
  server.setContentLength(44 + 2 * n);
  server.sendHeader("Content-Disposition", "inline; filename=\"" + name + "\"");
  server.send(200, "audio/wav", "");
  server.sendContent(reinterpret_cast<const char*>(h), 44);
  int16_t buf[512];
  uint32_t k = 0;
  int16_t x;
  while (r.next(x)) {
    buf[k++] = x;
    if (k == 512) { server.sendContent(reinterpret_cast<const char*>(buf), sizeof buf); k = 0; }
  }
  if (k) server.sendContent(reinterpret_cast<const char*>(buf), k * 2);
  r.close();
}

void handlePromptUpload() {
  const String key = server.arg("key");
  if (!promptKeyOk(key)) return;
  if (!takeUpload("/prompts/incoming.tmp")) return;
  FFat.remove(promptPath(key));
  FFat.rename("/prompts/incoming.tmp", promptPath(key));
  logf("Prompt %s saved: %.1f s.", key.c_str(), wavUp.samples / float(MIC_RATE));
}

String promptsJson() {
  String j = "{\"prompts\":[";
  auto add = [&](const String& key) {
    float secs = 0;
    adpcm::Reader r;
    const bool have = fsReady && r.open(FFat, promptPath(key).c_str());
    if (have) { secs = r.samples() / float(MIC_RATE); r.close(); }
    if (j.length() > 13) j += ",";
    j += "{\"key\":" + jsonEscape(key.c_str()) + ",\"text\":" + jsonEscape(promptText(key).c_str()) + ",\"have\":" +
         (have ? "true" : "false") + ",\"secs\":" + String(secs, 1) + "}";
  };
  for (const PromptDef& p : PROMPTS) { add(p.key); if (!strcmp(p.key, "you")) for (int i = 0; i < N_SENDERS; ++i) add(fromKey(i)); }
  return j + "]}";
}

// Wait for a key press (from the queue). False on timeout or stop.
bool waitKey(char& c, uint32_t timeoutMs) {
  const uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    service();
    if (abortReq) return false;
    if (popKey(c)) return true;
    delay(2);
  }
  return false;
}

// ============================================================================================
// Results: kept in Preferences so the web page shows them after a restart.
// ============================================================================================
const char* resName(Result r) { return r == R_PASS ? "PASS" : r == R_FAIL ? "FAIL" : r == R_SKIP ? "SKIP" : r == R_STOP ? "STOP" : "-"; }
constexpr Job RESULT_JOBS[] = {J_KEYS, J_HOOK, J_MIC, J_EAR, J_LED, J_BELL, J_WIFI};
constexpr int N_RESULTS = sizeof RESULT_JOBS / sizeof RESULT_JOBS[0];
String resultText[N_RESULTS];  // "PASS|detail|when"
String runAllText;

String nowText() {
  const time_t t = time(nullptr);
  char b[40];
  if (t > 1700000000) { struct tm tm; localtime_r(&t, &tm); strftime(b, sizeof b, "%d %b %Y %H:%M", &tm); }
  else snprintf(b, sizeof b, "%lus after boot, clock not set", (unsigned long)(millis() / 1000));
  return b;
}

void storeResult(Job j, Result r, const String& detail) {
  for (int i = 0; i < N_RESULTS; ++i) {
    if (RESULT_JOBS[i] != j) continue;
    resultText[i] = String(resName(r)) + "|" + detail + "|" + nowText();
    char key[8]; snprintf(key, sizeof key, "res%d", i);
    prefs.putString(key, resultText[i]);
  }
  logf("RESULT %s: %s  %s", jobName(j), resName(r), detail.c_str());
}

// "Was that OK?": single beep, then 1 = good (PASS), 2 = bad (FAIL), nothing for 15 s = SKIP.
Result askOk(const char* what) {
  logf("%s: was that OK? Press 1 = yes, 2 = no (or the web page Good/Bad, or serial y/n).", what);
  flushKeys();
  if (!sndNow()) return R_STOP;
  muteAmp();
  awaitingAnswer = true;
  Result r = R_SKIP;
  const uint32_t t0 = millis();
  char c;
  while (millis() - t0 < 15000) {
    if (!waitKey(c, 15000 - (millis() - t0))) { if (abortReq) r = R_STOP; break; }
    if (c == '1') { r = R_PASS; break; }
    if (c == '2') { r = R_FAIL; break; }
  }
  awaitingAnswer = false;
  return r;
}

// ============================================================================================
// Self-checking tests. Each returns a result and a detail string with the numbers.
// ============================================================================================
#if REV_B
// Rev B: the dial test. Dial every digit once (any order), then press the button, within 60 s.
Result testKeys(String& d) {
  logf("DIAL TEST: dial every digit 1-9 and 0 once, any order, then press the button (60 s). Hang up to abort.");
  flushKeys();
  if (!sndNow()) return R_STOP;
  muteAmp();
  uint16_t seen = 0;
  const uint16_t all = (1u << 11) - 1;  // 0-9 and the button
  const uint32_t t0 = millis();
  char c;
  while (seen != all && millis() - t0 < 60000) {
    if (!waitKey(c, 60000 - (millis() - t0))) { if (abortReq) return R_STOP; break; }
    const int i = c == '*' ? 10 : (c >= '0' && c <= '9') ? c - '0' : -1;
    if (i < 0) continue;
    const bool isNew = !(seen & (1u << i));
    seen |= 1u << i;
    logf("  %s%s, %d of 11", c == '*' ? "button" : (String("digit ") + c).c_str(), isNew ? "" : " (again)", __builtin_popcount(seen));
    if (!unmute() || !playTone(isNew ? 1200 : 600, 80)) return R_STOP;
    muteAmp();
  }
  if (seen == all) { d = "all 10 digits and the button in " + String((millis() - t0) / 1000) + " s"; return R_PASS; }
  String missing;
  for (int i = 0; i < 10; ++i) if (!(seen & (1u << i))) missing += char('0' + i);
  if (!(seen & (1u << 10))) missing += missing.length() ? " and the button" : "the button";
  d = String(__builtin_popcount(seen)) + " of 11 seen, missing " + missing;
  logf("  missing: %s", missing.c_str());
  return R_FAIL;
}
#else
Result testKeys(String& d) {
  logf("KEYS TEST: press every key once, any order (30 s). Hang up to abort.");
  flushKeys();
  if (!sndNow()) return R_STOP;
  uint16_t seen = 0;
  const uint16_t all = (1u << 12) - 1;
  const uint32_t t0 = millis();
  char c;
  while (seen != all && millis() - t0 < 30000) {
    if (!waitKey(c, 30000 - (millis() - t0))) { if (abortReq) return R_STOP; break; }
    const char* p = strchr(ALL_KEYS, c);
    if (!p) continue;
    const int i = p - ALL_KEYS;
    const bool isNew = !(seen & (1u << i));
    seen |= 1u << i;
    logf("  key %c%s, %d of 12", c, isNew ? "" : " (again)", __builtin_popcount(seen));
    if (!playDtmf(c, 120)) return R_STOP;
  }
  const int got = __builtin_popcount(seen);
  if (seen == all) { d = "all 12 keys seen in " + String((millis() - t0) / 1000) + " s"; return R_PASS; }
  String missing;
  for (int i = 0; i < 12; ++i) if (!(seen & (1u << i))) missing += ALL_KEYS[i];
  d = String(got) + " of 12 seen, missing " + missing;
  logf("  missing keys: %s (the phone beeps once per missing key after the fail sound)", missing.c_str());
  return R_FAIL;
}
#endif

Result testHook(String& d) {
  logf("HOOK TEST: hang up, then lift the handset again, within 15 s.");
  const bool startLifted = hookLifted();
  if (!sndNow()) return R_STOP;
  muteAmp();
  const uint32_t start = hookChanges, t0 = millis();
  uint32_t firstAt = 0;
  while (millis() - t0 < 15000) {
    service();
    if (abortReq) return R_STOP;
    if (hookChanges - start >= 1 && !firstAt) { firstAt = millis(); logf("  hook changed after %lu ms", (unsigned long)(firstAt - t0)); }
    if (hookChanges - start >= 2) { waitMs(400); break; }  // then a moment to catch any bounce
    delay(2);
  }
  const uint32_t n = hookChanges - start;
  if (n >= 2 && hookLifted() == startLifted) {
    // more than 2 debounced changes means it bounced or was rattled
    d = String("both ways, ") + (firstAt - t0) + " ms then " + (hookChangedAt - firstAt) + " ms";
    if (n > 2) { d += ", but " + String(n) + " changes (bouncy?)"; return R_FAIL; }
    return R_PASS;
  }
  d = n == 0 ? String("no hook change seen in 15 s")
             : String("only one change seen (") + (hookLifted() ? "lifted" : "resting") + " at the end)";
  return R_FAIL;
}

// Mic: 1 s quiet, "speak now" beep, 3 s recording. PASS if at least 4 of the 50 ms windows are clearly
// louder than quiet. MAX9814 output sits at ~1.25 V and swings up to ~2 V p-p; quiet p-p here is
// ~30-130 mV (ADC + AGC noise), speech near the handset mic should give several hundred mV.
constexpr int MIC_MIN_RISE_MV = 150;  // speech window must be at least this much above the quiet mean
constexpr int MIC_RATIO = 3;          // ...and at least this many times the quiet mean
constexpr int MIC_MIN_WINDOWS = 4;    // ...in at least this many 50 ms windows (200 ms of speech)
Result testMic(String& d) {
  logf("MIC TEST: stay quiet for 1 s, then speak after the beep (count one, two, three).");
  muteAmp();
  const uint16_t dc = micMv();
  if (dc < 300 || dc > 2600) {
    d = "mic output at " + String(dc) + " mV DC, expected ~1200: check the MAX9814 3V3, GND and OUT wires";
    sndFail();
    return R_FAIL;
  }
  if (!waitMs(300)) return R_STOP;
  // Quiet second and speech are recorded the same way, so their numbers compare fairly.
  recN = rawN = 0;
  if (!recordMic(1000)) { d = "recording failed (see log)"; sndFail(); return R_FAIL; }
  const uint32_t qEnd = recN, win = MIC_RATE / 20;
  long qSum = 0; int qMax = 0, qWins = 0;
  for (uint32_t w = 0; w + win <= qEnd; w += win, ++qWins) { const int pp = ppMv(recBuf + w, win); qSum += pp; qMax = max(qMax, pp); }
  const int quiet = qWins ? qSum / qWins : 0;
  const float qRms = rmsMv(recBuf, qEnd);
  logf("  quiet: mean %d mV p-p, max %d mV p-p, %.1f mV rms, DC %u mV", quiet, qMax, qRms, dc);
  if (!sndNow()) return R_STOP;
  muteAmp();
  if (!recordMic(3000)) { d = "recording failed (see log)"; sndFail(); return R_FAIL; }
  const int thr = max(quiet * MIC_RATIO, quiet + MIC_MIN_RISE_MV);
  int loud = 0, sMax = 0;
  double sSq = 0; uint32_t sN = 0;
  for (uint32_t w = qEnd; w + win <= recN; w += win) {
    const int pp = ppMv(recBuf + w, win);
    sMax = max(sMax, pp);
    if (pp >= thr) {
      ++loud;
      for (uint32_t i = 0; i < win; ++i) sSq += double(recBuf[w + i]) * recBuf[w + i];
      sN += win;
    }
  }
  const float sRms = sN ? recToMv(sqrtf(float(sSq / sN))) : 0;
  const float snr = (qRms > 0 && sRms > 0) ? 20.0f * log10f(sRms / qRms) : 0;
  lastMicPp = sMax;
  logf("  speech: max %d mV p-p, %.1f mV rms while talking, %d windows above %d mV (need %d); speech/quiet %.0f dB; ADC %lu Hz",
       sMax, sRms, loud, thr, MIC_MIN_WINDOWS, snr, (unsigned long)adcRateMeasured);
  d = "quiet " + String(quiet) + " mV p-p (" + String(qRms, 1) + " rms), speech max " + String(sMax) + " mV p-p (" +
      String(sRms, 0) + " rms), " + String(snr, 0) + " dB, " + String(loud) + " loud windows (threshold " + String(thr) + ")";
  const bool pass = loud >= MIC_MIN_WINDOWS;
  if (!pass) logf("  No clear speech: mic disconnected, wired backwards (+/- swapped), or not spoken into.");
  // Verdict first; then play back what was heard (only if there was something to hear).
  bool ok = pass ? sndPass() : sndFail();
  if (ok && pass) {
    logf("  Playing back the recording (download it: /last.wav).");
    gateRec(recBuf + qEnd, recN - qEnd);
    ok = waitMs(300) && playRecording(recBuf + qEnd, recN - qEnd);
  }
  if (!ok) return R_STOP;
  return pass ? R_PASS : R_FAIL;
}

// Earpiece: 30 s alternating two pitches every 2 s. Both earpieces are in parallel on one amp output,
// so move between the handset and the second earpiece and wiggle the cord while it plays.
Result testEar(String& d) {
  logf("EARPIECE TEST: 30 s, pitch changes every 2 s. Check both earpieces and wiggle the cords; listen for dropouts or crackle.");
  if (!sndNow()) return R_STOP;
  for (int i = 0; i < 15; ++i) {
    if (!playTone((i & 1) ? 880 : 520, 2000)) return R_STOP;
  }
  if (!silence(150)) return R_STOP;
  const Result r = askOk("Earpiece");
  d = r == R_PASS ? "sounded OK (your answer)" : r == R_FAIL ? "you said it was not OK" : "no answer";
  return r;
}

bool ledCycle() {
  const char* names[] = {"red", "green", "blue", "white (all three)"};
  const bool pat[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1, 1, 1}};
  ledManual = true;
  bool ok = true;
  for (int i = 0; ok && i < 4; ++i) { logf("LED %s", names[i]); ledSet(pat[i][0], pat[i][1], pat[i][2]); ok = waitMs(1500); }
  ledSet(0, 0, 0);
  ledManual = false;
  return ok;
}

Result testLed(String& d) {
  logf("LED TEST: red, green, blue, white, 1.5 s each.");
  muteAmp();
  if (!ledCycle()) return R_STOP;
  const Result r = askOk("LED");
  d = r == R_PASS ? "all colours OK (your answer)" : r == R_FAIL ? "you said a colour was wrong or missing" : "no answer";
  return r;
}

Result testBell(String& d) {
  logf("BELL TEST: right, left, then R-L-R. Take the earpiece away from your ear.");
  if (!sndNow()) return R_STOP;
  muteAmp();
  if (!waitMs(800)) return R_STOP;
  bellRight();
  if (!waitMs(1200)) return R_STOP;
  bellLeft();
  if (!waitMs(1200)) return R_STOP;
  if (!bellPattern("RLR")) return R_STOP;
  if (!waitMs(500)) return R_STOP;
  const Result r = askOk("Bell");
  d = r == R_PASS ? "both gongs OK (your answer)" : r == R_FAIL ? "you said the bell was not OK" : "no answer";
  return r;
}

// Two high beeps = on home Wi-Fi (then the last part of the IP address as digits);
// one low beep = not connected; three = setup network Spottisphone-01 is on.
Result testWifi(String& d) {
  if (!unmute()) return R_STOP;
  if (net == NET_STA && WiFi.status() == WL_CONNECTED) {
    const IPAddress ip = WiFi.localIP();
    const int last = ip[3];
    d = "connected to " + WiFi.SSID() + ", " + ip.toString() + ", " + String(WiFi.RSSI()) + " dBm";
    logf("WI-FI: %s. Reading out the last number, %d, digit by digit (10 beeps = 0).", d.c_str(), last);
    if (!(playTone(1500, 120) && silence(120) && playTone(1500, 120) && silence(900))) return R_STOP;
    const String digits(last);
    for (size_t i = 0; i < digits.length(); ++i) {
      const int n = digits[i] - '0';
      if (!sndCount(n == 0 ? 10 : n)) return R_STOP;
      if (!silence(800)) return R_STOP;
    }
    return R_PASS;
  }
  if (apUp) {
    d = String("setup network ") + AP_SSID + " is on (192.168.4.1)";
    logf("WI-FI: %s; %s", d.c_str(), netText());
    if (!(sndCount(3) && silence(200))) return R_STOP;
    return R_FAIL;
  }
  d = String("not connected: ") + netText();
  logf("WI-FI: %s", d.c_str());
  if (!(playTone(400, 500) && silence(200))) return R_STOP;
  return R_FAIL;
}

void keyEcho() {
  logf("KEY ECHO: every key plays its tone pair. # ends (or 60 s without a key).");
  flushKeys();
  if (!sndNow()) return;
  char c;
  while (waitKey(c, 60000)) {
    if (c == '#' || (REV_B && c == '*')) break;
    logf("  echo %c", c);
    if (!playDtmf(c, 150)) return;
  }
}

void forgetWifi() {
  logf("Forgetting all saved Wi-Fi and restarting into the setup network %s.", AP_SSID);
  forgetNets();
  if (unmute()) { playTone(800, 180); playTone(600, 180); playTone(400, 300); silence(150); }
  muteAmp();
  restartAt = millis() + 500;
}

void forgetConfirm() {
  logf("FORGET WI-FI: press 9 again within 5 s to confirm; anything else cancels.");
  flushKeys();
  if (!sndNow()) return;
  muteAmp();
  char c;
  if (waitKey(c, 5000) && c == '9') { forgetWifi(); return; }
  logf("  cancelled, Wi-Fi kept.");
  sndFail();
}

// Plays the verdict sound (pass / fail / skip) and stores the result.
void verdict(Job j, Result r, const String& d) {
  storeResult(j, r, d);
  if (r == R_PASS && j != J_MIC) sndPass();          // the mic test sounds its own verdict
  else if (r == R_FAIL && j != J_MIC) sndFail();
  else if (r == R_SKIP) sndSkip();
  if (j == J_KEYS && r == R_FAIL) {                  // then one beep per missing key
    const int missing = 12 - d.toInt();
    if (waitMs(600)) sndCount(missing);
  }
}

Result runTest(Job j) {
  curStep = j;
  String d;
  Result r = R_STOP;
  switch (j) {
    case J_KEYS: r = testKeys(d); break;
    case J_HOOK: r = testHook(d); break;
    case J_MIC: r = testMic(d); break;
    case J_EAR: r = testEar(d); break;
    case J_LED: r = testLed(d); break;
    case J_BELL: r = testBell(d); break;
    case J_WIFI: r = testWifi(d); break;
    default: break;
  }
  if (r == R_STOP) { d = "stopped"; storeResult(j, r, d); }
  else if (j == J_WIFI) storeResult(j, r, d);   // Wi-Fi has its own beeps
  else verdict(j, r, d);
  curStep = J_NONE;
  return r;
}

void runAll() {
  const Job order[] = {J_HOOK, J_KEYS, J_MIC, J_EAR, J_LED, J_BELL};
  Result res[6];
  int done = 0;
  logf("RUN ALL: hook, keys, mic, earpiece, LED, bell. Summary at the end: one sound per test.");
  for (; done < 6; ++done) {
    if (!waitMs(800)) break;
    res[done] = runTest(order[done]);
    if (res[done] == R_STOP) break;
    if (testMode && !benchMode && !hookLifted()) { ++done; logf("Handset resting: run-all stops here."); break; }
  }
  String sum;
  for (int i = 0; i < done; ++i) sum += String(i ? ", " : "") + jobName(order[i]) + " " + resName(res[i]);
  if (done < 6) sum += done ? ", then stopped" : "stopped";
  runAllText = sum + " (" + nowText() + ")";
  prefs.putString("runall", runAllText);
  logf("RUN ALL SUMMARY: %s", sum.c_str());
  if (abortReq || (testMode && !benchMode && !hookLifted())) return;
  if (!(waitMs(1200) && unmute() && silence(300))) return;
  for (int i = 0; i < done; ++i) {
    bool ok = res[i] == R_PASS ? sndPass() : res[i] == R_FAIL ? sndFail() : sndSkip();
    if (!ok || !waitMs(500)) return;
  }
}

// ============================================================================================
// Quick tools (carrier_bringup behaviour, made non-blocking for the web/OTA).
// ============================================================================================
void micMeter() {
  logf("MIC METER for 15 s (x / Stop ends). Quiet ~1.2 V with a small p-p; talking makes it grow.");
  muteAmp();
  const uint32_t start = millis();
  while (millis() - start < 15000 && !abortReq) {
    const int pp = micPpMv(50000);
    lastMicPp = pp;
    char bar[41]; const int n = constrain(pp / 25, 0, 40);
    for (int i = 0; i < 40; ++i) bar[i] = i < n ? '#' : ' ';
    bar[40] = 0;
    logf("MIC %4u mV  p-p %4d mV |%s|", micMv(), pp, bar);
    if (!waitMs(150)) break;
  }
}

void recordPlay() {
  logf("RECORDING 3 s after the beep: talk now.");
  if (!sndNow()) return;
  muteAmp();
  recN = rawN = 0;
  if (!recordMic(3000)) return;
  const int pp = ppMv(recBuf, recN);
  logf("Recorded: %d mV p-p, %.1f mV rms, ADC %lu Hz. Download: /last.wav (16 kHz) or /last-raw.wav (64 kHz, unfiltered).",
       pp, rmsMv(recBuf, recN), (unsigned long)adcRateMeasured);
  if (pp < 30) logf("Almost nothing recorded: check the mic wiring. Not playing it back.");
  else { gateRec(recBuf, recN); logf("PLAYING BACK at level %u.", level + 1); playRecording(recBuf, recN); }
}

void runJob(Job j) {
  switch (j) {
    case J_KEYS: case J_HOOK: case J_MIC: case J_EAR: case J_LED: case J_BELL: case J_WIFI: runTest(j); break;
    case J_ECHO: curStep = J_ECHO; keyEcho(); curStep = J_NONE; break;
    case J_FORGET: forgetConfirm(); break;
    case J_ALL: runAll(); break;
    case J_ENTER: sndEnter(); break;
    case J_BEEPS:
      logf("TONES at level %u: 440, 660, 880 Hz.", level + 1);
      (void)(unmute() && playTone(440, 400) && silence(200) && playTone(660, 400) && silence(200) && playTone(880, 400) && silence(200));
      break;
    case J_STEADY5: logf("STEADY 1 kHz tone, 5 s."); (void)(unmute() && playTone(1000, 5000) && silence(200)); break;
    case J_STEADY20: logf("STEADY 1 kHz tone, 20 s (x stops)."); (void)(unmute() && playTone(1000, 20000) && silence(200)); break;
    case J_SILENCE: logf("SILENCE: amp on for 10 s with zero audio; listen for hiss."); (void)(unmute() && silence(10000)); break;
    case J_METER: micMeter(); break;
    case J_RECPLAY: recordPlay(); break;
    case J_LEDCYCLE: ledCycle(); break;
    case J_BELL_R: muteAmp(); bellRight(); break;
    case J_BELL_L: muteAmp(); bellLeft(); break;
    case J_BELL_RLR: muteAmp(); bellPattern("RLR"); break;
    case J_LIFT: liftJob(); break;
    case J_PLAYONE: playOneJob(); break;
    case J_RING: ringJob(); break;
    case J_PROMPT: promptJob(); break;
    case J_SEQ:  // exact pulse sequence for bell experiments; afterwards the rod's side is unknown
      muteAmp();
      logf("Bell: sequence %s", rawSeq.c_str());
      runBellSequence(rawSeq);
      rodSide = lastStrikeSide = -1;
      break;
    case J_PULSE:  // raw pulse for measuring a phone's bell; afterwards the rod's side is unknown
      muteAmp();
      logf("Bell: raw pulse %s %u ms.", sideName(rawPulseSide), rawPulseMs);
      pulse(Side(rawPulseSide), rawPulseMs);
      rodSide = lastStrikeSide = -1;
      break;
    default: break;
  }
}

bool requestJob(Job j, const char* from) {
  if (pendingJob != J_NONE || runningJob != J_NONE) {
    logf("Busy with %s; %s request ignored.", jobName(runningJob != J_NONE ? runningJob : pendingJob), from);
    return false;
  }
  pendingJob = j;
  return true;
}

uint32_t menuPromptAt = 0;
void runPending() {
  if (pendingJob == J_NONE) return;
  const Job j = pendingJob;
  pendingJob = J_NONE;
  runningJob = j;
  abortReq = false;
  logf(">> %s", jobName(j));
  runJob(j);
  muteAmp();
  coast();
  ledManual = false;
  if (abortReq) logf("<< %s stopped, amp muted.", jobName(j));
  else logf("<< %s done.", jobName(j));
  abortReq = false;
  runningJob = J_NONE;
  curStep = J_NONE;
  if (j != J_LIFT) flushKeys();
  if (j == J_LIFT && wantTestMode) { wantTestMode = false; flushKeys(); enterTestMode(false); return; }
  menuPromptAt = millis();
  if (testMode && (hookLifted() || benchMode) && restartAt == 0) {  // back at the menu: "ready" prompt
    waitMs(300);
    sndReady();
    muteAmp();
    menuPromptAt = millis();
  }
}

// ============================================================================================
// Test mode on the phone
// ============================================================================================
void enterTestMode(bool bench) {
  testMode = true; benchMode = bench;
  logf(REV_B ? "TEST MODE on%s. 1 dial, 2 hook, 3 mic, 4 earpiece, 5 LED, 6 bell, 7 Wi-Fi/IP, 8 dial echo, "
              "9 forget Wi-Fi, 0 run all, button repeats, hang up exits."
            : "TEST MODE on%s. 1 keys, 2 hook, 3 mic, 4 earpiece, 5 LED, 6 bell, 7 Wi-Fi/IP, 8 key echo, "
              "9 forget Wi-Fi, 0 run all, * repeat, # or hang up exits.", bench ? " (bench: hook ignored, k exits)" : "");
  requestJob(J_ENTER, "test mode");
}

void exitTestMode(bool tones) {
  if (!testMode) return;
  testMode = false; benchMode = false;
  logf("TEST MODE off.");
  if (tones) { sndExit(); muteAmp(); }
  ledSet(0, 0, 0);
}

void handleMenuKeys() {
  if (runningJob != J_NONE || pendingJob != J_NONE) return;
  if (!testMode && hookLifted() && (liftPending || keyWaiting())) { liftPending = false; requestJob(J_LIFT, "handset"); return; }
  char c;
  while (popKey(c)) {
    if (!testMode) continue;  // keys with the handset up go to the call (liftJob)
    Job j = J_NONE;
    switch (c) {
      case '1': j = J_KEYS; break;  case '2': j = J_HOOK; break;  case '3': j = J_MIC; break;
      case '4': j = J_EAR; break;   case '5': j = J_LED; break;   case '6': j = J_BELL; break;
      case '7': j = J_WIFI; break;  case '8': j = J_ECHO; break;  case '9': j = J_FORGET; break;
      case '0': j = J_ALL; break;
      case '*': j = lastMenuJob; if (j == J_NONE) logf("* : no test to repeat yet."); break;
      case '#': exitTestMode(true); flushKeys(); return;
    }
    if (j != J_NONE) {
      if (j != J_FORGET) lastMenuJob = j;
      requestJob(j, "keypad");
      return;
    }
  }
}

void testModeTick() {
  if (!testMode) return;
  if (!benchMode && !hookLifted() && runningJob == J_NONE && pendingJob == J_NONE) { exitTestMode(false); return; }
  if (runningJob == J_NONE && pendingJob == J_NONE && millis() - menuPromptAt > 10000) {  // still waiting: remind
    sndReady();
    muteAmp();
    menuPromptAt = millis();
  }
}

// ============================================================================================
// Wi-Fi (rewritten 1 Dec 2026, after a router reset left two test phones in setup mode for
// hours). How the phone copes with a household's network, following the project plan ("Wi-Fi
// changes and outages") and what long-lived ESP32 home devices do (ESPHome, WLED, Tasmota and
// Espressif's own Wi-Fi provisioning):
//  - Up to 3 known networks, the last one joined first. A network is never forgotten because it
//    failed; only Forget (web page, keypad test 9, serial !) clears them.
//  - With a known network the phone never drops into setup-only mode. It retries for ever: scan,
//    then join the strongest access point of any known network it can see (mesh systems and
//    extenders), or try each known network blind when none is seen (hidden networks). Waits
//    between tries: 2, 5, 10, 20, 30 s, then every 60 s, with a little jitter. The core's own
//    auto-reconnect is off: it stops for good on "password rejected", which a router that is
//    still starting up can send.
//  - After 10 minutes offline the setup network opens alongside the retries (AP+STA), so a
//    household with a new router or password can enter it without pressing anything (after
//    2 minutes if it hasn't joined since start-up: it may be somewhere new). While
//    someone is on it, tries slow to one every 3 minutes so the page stays usable. It closes a
//    minute after the phone is back on its Wi-Fi.
//  - New details from the setup page are tried before they're saved. The page shows whether the
//    phone joined, or why not; the networks already saved stay either way.
//  - Joined but the server unreachable for 15 minutes: rejoin, at most every 15 minutes (a stuck
//    connection). Weak signal (below -75 dBm): every 10 minutes while idle, look for an access
//    point of the same network at least 10 dB stronger and move to it.
//  - Each outage is remembered (when, how long, why, whether the network was seen, how many
//    tries) and sent to the relay server in the X-Net header, for the server's status page.
// Light: blue pulse = no Wi-Fi saved (setup mode); amber slow blink = offline, whatever the cause.
// ============================================================================================
constexpr int MAX_NETS = 3;
constexpr uint32_t TRY_MS = 20000, AP_AFTER_MS = 600000, AP_AT_BOOT_MS = 120000, AP_CLOSE_MS = 60000, AP_BUSY_TRY_MS = 180000;
constexpr uint32_t BACKOFF_MS[] = {2000, 5000, 10000, 20000, 30000, 60000};
constexpr uint32_t STUCK_MS = 900000, ROAM_MS = 600000;
constexpr int ROAM_BELOW_DBM = -75, ROAM_BETTER_DB = 10;

struct KnownNet { String ssid, pass; };
KnownNet nets[MAX_NETS];
int nNets = 0;
String scanOptions;
uint32_t scanListAt = 0;

const char* const CAUSE_CODE[] = {"change", "notfound", "password", "security", "noanswer", "noaddress", "dropped", "server", "start"};
const char* const CAUSE_TEXT[] = {
  "changing network", "network not found (router off, its 2.4 GHz Wi-Fi off, or out of range)",
  "password rejected (or the router is still starting up)", "the router's security setting doesn't suit the phone (WPA3-only or old WPA?)",
  "the router didn't answer", "joined, but the router gave no address", "connection dropped",
  "Wi-Fi fine, but the server didn't answer", "starting up"};

enum TryStage : uint8_t { T_IDLE, T_SCAN, T_JOIN };
TryStage stage = T_IDLE;
uint32_t stageAt = 0, nextTryAt = 0, lastTryAt = 0, offlineSince = 0, apCloseAt = 0, rejoinAt = 0, roamAt = 0, roamScanAt = 0;
uint32_t drops = 0, srvDownSince = 0;
uint16_t tries = 0;             // in this outage
uint8_t failStreak = 0;
NetCause cause = NC_START;      // why the phone is offline now
int seenRssi = 0;               // the best known access point in the last scan (0 = none seen)
bool apUp = false, servicesUp = false, roamScan = false, tryIsTrial = false, everJoined = false;
bool everSeen = false;          // a saved network seen in a scan since start-up (the update trial's offline rule)
volatile uint8_t lastReason = 0;
volatile uint32_t lastReasonAt = 0;
volatile bool associated = false;
struct Outage { uint32_t startMs = 0, secs = 0, startEpoch = 0; NetCause cause = NC_START; int seen = 0; uint16_t tries = 0; } lastOutage;
// New details from the setup page, tried before they're saved.
enum TrialState : uint8_t { TR_NONE, TR_WAITING, TR_TRYING, TR_OK, TR_FAILED };
TrialState trial = TR_NONE;
String trialSsid, trialPass;
NetCause trialCause = NC_START;

bool srvConfigured();

String htmlEscape(const String& s) {
  String o; o.reserve(s.length() + 8);
  for (char c : s) {
    switch (c) { case '&': o += "&amp;"; break; case '<': o += "&lt;"; break; case '>': o += "&gt;"; break;
      case '"': o += "&quot;"; break; case '\'': o += "&#39;"; break; default: o += c; }
  }
  return o;
}
String jsonEscape(const char* s) {
  String o = "\"";
  for (; *s; ++s) {
    const char c = *s;
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if (uint8_t(c) < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
    else o += c;
  }
  return o + "\"";
}
String urlEnc(const String& s) {  // for the network name in the X-Net header
  String o;
  for (char c : s) {
    if (isalnum(uint8_t(c)) || c == '-' || c == '_' || c == '.') o += c;
    else { char b[4]; snprintf(b, sizeof b, "%%%02X", uint8_t(c)); o += b; }
  }
  return o;
}
String durText(uint32_t s) {
  if (s < 90) return String(s) + " s";
  if (s < 5400) return String((s + 30) / 60) + " min";
  return String(s / 3600) + " h " + String((s % 3600) / 60) + " min";
}

// The Wi-Fi country (WIFI_COUNTRY in config.h) decides which 2.4 GHz channels are allowed: UK and European routers
// may use channels 12 and 13; allow them (and scan them actively).
void ukChannels() {
  const esp_err_t e = esp_wifi_set_country_code(WIFI_COUNTRY, true);
  if (e != ESP_OK) logf("Wi-Fi: could not set country %s (%d)", WIFI_COUNTRY, int(e));
}

// Known networks. The newest stays in "ssid"/"pass", where builds before 1 Dec read it, so going
// back to an older build keeps the phone on its Wi-Fi; the others are in ssid1/pass1, ssid2/pass2.
const char* netKey(int i, bool pass) {
  static const char* const K[MAX_NETS][2] = {{"ssid", "pass"}, {"ssid1", "pass1"}, {"ssid2", "pass2"}};
  return K[i][pass ? 1 : 0];
}
void loadNets() {
  nNets = 0;
  for (int i = 0; i < MAX_NETS; ++i) {
    const String s = prefs.getString(netKey(i, false), "");
    if (i == 0 && s.isEmpty()) break;  // the newest is always in ssid; none there = forgotten (v6's Forget clears only ssid/pass)
    if (s.length()) { nets[nNets].ssid = s; nets[nNets].pass = prefs.getString(netKey(i, true), ""); ++nNets; }
  }
}
void saveNets() {
  for (int i = 0; i < MAX_NETS; ++i) {
    if (i < nNets) { prefs.putString(netKey(i, false), nets[i].ssid); prefs.putString(netKey(i, true), nets[i].pass); }
    else { prefs.remove(netKey(i, false)); prefs.remove(netKey(i, true)); }
  }
}
// Put this network first, adding it or updating its password; a full list drops its oldest.
void rememberNet(const String s, const String p) {  // copies: joined() passes nets[k], which the shift overwrites
  int i = 0;
  while (i < nNets && nets[i].ssid != s) ++i;
  if (i == 0 && nNets > 0 && nets[0].pass == p) return;  // already first and unchanged: no flash write
  if (i == nNets) { if (nNets < MAX_NETS) ++nNets; i = nNets - 1; }
  for (; i > 0; --i) nets[i] = nets[i - 1];
  nets[0].ssid = s; nets[0].pass = p;
  saveNets();
}
void forgetNets() { nNets = 0; saveNets(); }
int knownIndex(const String& s) { for (int i = 0; i < nNets; ++i) if (nets[i].ssid == s) return i; return -1; }

// The setup page's list, from the last scan's results; the whole list goes to the log when asked.
void listNetworks(int n, bool toLog) {
  scanOptions = "";
  String seen = "\n";
  for (int i = 0; i < n; ++i) {
    const String s = WiFi.SSID(uint8_t(i));
    if (s.isEmpty() || seen.indexOf("\n" + s + "\n") >= 0 || seen.length() > 900) continue;
    seen += s + "\n";
    scanOptions += "<option value=\"" + htmlEscape(s) + "\">" + htmlEscape(s) + " (" + WiFi.RSSI(uint8_t(i)) + " dBm)</option>";
  }
  scanListAt = millis() | 1;
  if (toLog) {
    for (int i = 0; i < n; ++i)
      logf("  scan: %-32s ch %2d  %4d dBm  %s", WiFi.SSID(uint8_t(i)).c_str(), int(WiFi.channel(uint8_t(i))), int(WiFi.RSSI(uint8_t(i))),
           WiFi.encryptionType(uint8_t(i)) == WIFI_AUTH_OPEN ? "open" : WiFi.encryptionType(uint8_t(i)) == WIFI_AUTH_WPA3_PSK ? "WPA3 only" : "secured");
    logf("Wi-Fi scan: %d networks found.", n);
  }
}

// A scan for the setup page (blocking, about 2 s), when the list is old and nothing else is scanning.
void scanNow() {
  if (stage != T_IDLE || roamScan) return;
  const int16_t n = WiFi.scanNetworks(false, false, false, 150);
  listNetworks(n > 0 ? n : 0, true);
  WiFi.scanDelete();
}

// The strongest access point in the last scan for a known network (or only for `only`).
ApPick bestAp(int n, const String* only) {
  ApPick p;
  for (int i = 0; i < n; ++i) {
    const String s = WiFi.SSID(uint8_t(i));
    const int k = only ? (s == *only ? 0 : -1) : knownIndex(s);
    const int r = WiFi.RSSI(uint8_t(i));
    const uint8_t* b = WiFi.BSSID(uint8_t(i));
    if (k < 0 || r <= p.rssi || !b) continue;
    p.net = k; p.rssi = r; p.ch = WiFi.channel(uint8_t(i)); memcpy(p.bssid, b, 6);
  }
  return p;
}

void setupRoutes();

bool otaUp = false;  // Arduino network upload and mDNS: bench mode only
const char* setupPass() { return household ? apPass.c_str() : AP_PASS; }

// The household setup-network password: 12 random characters as xxxx-xxxx-xxxx, made once (with the radio on,
// so esp_random is a true random source) and kept, so it can be written on the phone's card.
void ensureApPass() {
  apPass = prefs.getString("apPass", "");
  if (apPass.length() >= 8) return;
  static const char A[] = "abcdefghjkmnpqrstuvwxyz23456789";  // no 0/o or 1/l/i: it's read off a card
  char p[15];
  for (int i = 0; i < 14; ++i) p[i] = (i == 4 || i == 9) ? '-' : A[esp_random() % (sizeof A - 1)];
  p[14] = 0;
  apPass = p;
  prefs.putString("apPass", apPass);
  logf("Household setup-network password made (serial w shows it).");
}

// The web server and routes. Bench mode: on every network, once started. Household mode (5 Dec): only while the
// setup network is open, and only for phones on it (fromSetupNet); it stops when the setup network closes.
bool routesUp = false;
bool fromSetupNet() {  // arrived on the setup network, from a device on it (not routed in from the home Wi-Fi)
  if (!apUp) return false;
  const IPAddress ap = WiFi.softAPIP(), mask = WiFi.softAPSubnetMask(), from = server.client().remoteIP();
  return server.client().localIP() == ap && (uint32_t(from) & uint32_t(mask)) == (uint32_t(ap) & uint32_t(mask));
}
void startServices() {
  if (household && !apUp) return;  // on the household's own Wi-Fi: no open doors at all
  if (servicesUp) return;
  if (!routesUp) { setupRoutes(); routesUp = true; }
  server.begin();
  servicesUp = true;
  if (household || otaUp) return;  // the setup network: the Wi-Fi form only (setupRoutes)
  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASS);
  ArduinoOTA.onStart([]() { stopAudio(); coast(); boostOff(); abortReq = true; logf("OTA upload starting: amp muted, bell off."); });
  ArduinoOTA.onEnd([]() { logf("OTA upload finished, restarting."); });
  ArduinoOTA.onProgress([](unsigned int done, unsigned int total) {
    static unsigned last = 101;
    const unsigned pct = total ? done * 100 / total : 0;
    if (pct / 10 != last / 10) { last = pct; logf("OTA %u%%", pct); }
  });
  ArduinoOTA.onError([](ota_error_t e) { logf("OTA error %u", unsigned(e)); });
  ArduinoOTA.begin();                     // also starts mDNS as spottisphone-0N.local
  MDNS.addService("http", "tcp", 80);
  otaUp = true;
}

// The setup network runs alongside the station (AP+STA), so tries carry on while it's open.
void openSetupNetwork(const char* why) {
  if (apUp) return;
  WiFi.mode(WIFI_AP_STA);
  ukChannels();
  if (household) ensureApPass();  // the radio is on now
  WiFi.softAP(AP_SSID, setupPass());
  delay(100);
  dns.setErrorReplyCode(DNSReplyCode::NoError);
  dns.start(53, "*", WiFi.softAPIP());
  apUp = true; apCloseAt = 0;
  startServices();
  logf("Wi-Fi: setup network %s is on (password %s, page http://192.168.4.1/): %s.", AP_SSID,
       household ? "on the phone's card" : AP_PASS, why);
}
void closeSetupNetwork() {
  if (!apUp) return;
  dns.stop();
  WiFi.softAPdisconnect(true);  // back to station only; the home connection stays
  apUp = false; apCloseAt = 0;
  if (household && servicesUp) { server.stop(); servicesUp = false; }  // nothing listening on the home Wi-Fi
  logf("Wi-Fi: setup network %s closed.", AP_SSID);
}

void netEvents() {
  WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t info) {
    lastReason = info.wifi_sta_disconnected.reason; lastReasonAt = millis() | 1; associated = false;
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t) { associated = true; }, ARDUINO_EVENT_WIFI_STA_CONNECTED);
}

// Why a try failed, as Espressif's provisioning sorts it (8 is our own "leaving", not an answer).
NetCause causeOfFailure() {
  if (associated) return NC_NO_ADDRESS;
  const bool reason = lastReasonAt && int32_t(lastReasonAt - stageAt) >= 0 && lastReason != 8;
  if (reason) switch (lastReason) {
    case 201: return NC_NOT_FOUND;                                                        // NO_AP_FOUND
    case 2: case 14: case 15: case 23: case 202: case 204: return NC_PASSWORD;            // auth/handshake failures
    case 210: case 211: return NC_SECURITY;                                               // no AP with security we accept
    default: return NC_NO_ANSWER;
  }
  return seenRssi ? NC_NO_ANSWER : NC_NOT_FOUND;
}

void join(const String& s, const String& p, const ApPick* at) {
  associated = false; lastReasonAt = 0;
  if (at) WiFi.begin(s.c_str(), p.c_str(), at->ch, at->bssid);
  else WiFi.begin(s.c_str(), p.c_str());
  stage = T_JOIN; stageAt = lastTryAt = millis();
  ++tries;
}

void wentOffline(NetCause c) {
  net = nNets ? NET_CONNECTING : NET_AP;
  offlineSince = millis(); cause = c; tries = 0; failStreak = 0; seenRssi = 0;
  stage = T_IDLE; nextTryAt = millis() + (c == NC_DROPPED ? 2000 : 0);
}

void tryFailed() {
  const NetCause c = causeOfFailure();
  const uint8_t why = lastReasonAt && lastReason != 8 ? lastReason : 0;
  WiFi.disconnect();  // stop this try; nothing is forgotten (persistent is off)
  stage = T_IDLE;
  if (tryIsTrial) {
    tryIsTrial = false; trial = TR_FAILED; trialCause = c;
    logf("Wi-Fi: the new details for \"%s\" didn't work: %s (reason %u). Nothing saved.", trialSsid.c_str(), CAUSE_TEXT[c], unsigned(why));
    nextTryAt = millis() + 2000;
    return;
  }
  cause = c;
  if (failStreak < 255) ++failStreak;
  const uint32_t base = BACKOFF_MS[min<int>(failStreak - 1, int(sizeof BACKOFF_MS / sizeof BACKOFF_MS[0]) - 1)];
  nextTryAt = millis() + base + uint32_t(random(base / 5 + 1));
  if (tries <= 5 || tries % 10 == 0)
    logf("Wi-Fi: try %u failed: %s (reason %u%s). Offline %s; next try in %lu s.", tries, CAUSE_TEXT[c], unsigned(why),
         seenRssi ? (", seen at " + String(seenRssi) + " dBm").c_str() : ", not seen in the scan",
         durText((millis() - offlineSince) / 1000).c_str(), (unsigned long)((nextTryAt - millis()) / 1000));
}

void joined() {
  const uint32_t off = (millis() - offlineSince) / 1000;
  const bool fromPage = tryIsTrial;
  if (tryIsTrial) {
    tryIsTrial = false; trial = TR_OK;
    rememberNet(trialSsid, trialPass);
    logf("Wi-Fi: the new details work; \"%s\" saved (%d network%s known).", trialSsid.c_str(), nNets, nNets == 1 ? "" : "s");
    trialPass = "";
  } else {
    const int k = knownIndex(WiFi.SSID());
    if (k > 0) rememberNet(nets[k].ssid, nets[k].pass);  // the one that works goes first
  }
  net = NET_STA; stage = T_IDLE; everJoined = true;
  logf("Wi-Fi: connected to %s, channel %d, %d dBm, access point %s, IP %s. http://%s.local/", WiFi.SSID().c_str(),
       int(WiFi.channel()), int(WiFi.RSSI()), WiFi.BSSIDstr().c_str(), WiFi.localIP().toString().c_str(), HOSTNAME);
  if (off >= 20 && cause != NC_CHANGE) {
    lastOutage.startMs = offlineSince; lastOutage.secs = off; lastOutage.startEpoch = 0;
    lastOutage.cause = cause; lastOutage.seen = seenRssi; lastOutage.tries = tries;
    logf("Wi-Fi: back after %s offline: %s; %u tries.", durText(off).c_str(), CAUSE_TEXT[cause], tries);
  }
  failStreak = 0; tries = 0; seenRssi = 0;
  if (srvDownSince) srvDownSince = millis() | 1;  // the server gets a fresh 15 min from here
  configTzTime(TZ_LOCAL, "pool.ntp.org", "time.google.com");
  startServices();
  // The setup network closes a minute later, so its page can say it worked. Household mode, back by itself: at once,
  // so nothing answers on the home Wi-Fi (review, 13 Dec).
  if (apUp) { if (household && !fromPage) closeSetupNetwork(); else apCloseAt = millis() + AP_CLOSE_MS; }
  roamAt = millis() + 60000;  // a first look for a stronger access point after a minute, if weak
}

bool idleForNet() { return runningJob == J_NONE && pendingJob == J_NONE && !liftPending && !testMode && !hookLifted(); }

void netTick() {
  const uint32_t now = millis();
  if (net == NET_STA) {
    if (WiFi.status() != WL_CONNECTED) {
      ++drops;
      logf("Wi-Fi: lost the connection (reason %u); trying again.", unsigned(lastReason));
      wentOffline(NC_DROPPED);
      return;
    }
    if (trial == TR_WAITING) { logf("Wi-Fi: leaving %s to try the new details.", WiFi.SSID().c_str()); WiFi.disconnect(); wentOffline(NC_CHANGE); return; }
    if (apUp && apCloseAt && int32_t(now - apCloseAt) >= 0) closeSetupNetwork();
    // Not while a new build is on trial: fwTick() rolls it back after 15 min online without a check-in, and a rejoin
    // here would restart that count every time (review, 13 Dec).
    if (srvDownSince && now - srvDownSince > STUCK_MS && (!rejoinAt || now - rejoinAt > STUCK_MS) && idleForNet() && !fwOnTrial) {
      rejoinAt = now | 1;
      logf("Wi-Fi: joined, but the server hasn't answered for %s; rejoining in case the connection is stuck.",
           durText((now - srvDownSince) / 1000).c_str());
      WiFi.disconnect();
      wentOffline(NC_SERVER);
      return;
    }
    // Weak signal: look for a stronger access point of the same network (mesh systems, extenders).
    if (roamScan) {
      const int16_t n = WiFi.scanComplete();
      if (n == WIFI_SCAN_RUNNING && now - roamScanAt < 10000) return;
      roamScan = false;
      const ApPick p = bestAp(n > 0 ? n : 0, nullptr);
      const int cur = WiFi.RSSI();
      const uint8_t* mine = WiFi.BSSID();
      WiFi.scanDelete();
      if (p.net >= 0 && p.rssi >= cur + ROAM_BETTER_DB && mine && memcmp(p.bssid, mine, 6) != 0) {
        logf("Wi-Fi: moving to a stronger access point of %s (%d dBm, here %d dBm).", WiFi.SSID().c_str(), p.rssi, cur);
        WiFi.disconnect();
        wentOffline(NC_CHANGE);
      }
      return;
    }
    if (int32_t(now - roamAt) >= 0) {  // the signal is read only here, not on every pass
      roamAt = now + ROAM_MS;
      if (WiFi.RSSI() < ROAM_BELOW_DBM && idleForNet() && WiFi.scanNetworks(true, false, false, 150) != WIFI_SCAN_FAILED) {
        roamScan = true; roamScanAt = now;
      }
    }
    return;
  }

  // Offline (NET_CONNECTING), or no network saved yet (NET_AP).
  // The setup network opens alongside the tries: 10 min after losing a network it was on (a router
  // restart rarely takes that long), or 2 min after start-up if it hasn't joined yet (it may be
  // somewhere new, with a router it doesn't know).
  if (!apUp && nNets && now - offlineSince >= (everJoined ? AP_AFTER_MS : AP_AT_BOOT_MS))
    openSetupNetwork(everJoined ? "offline for 10 min; still trying the saved Wi-Fi" : "no saved Wi-Fi joined since start-up; still trying");
  switch (stage) {
    case T_IDLE: {
      if (trial == TR_WAITING) { trial = TR_TRYING; tryIsTrial = true; }
      else if (!nNets || int32_t(now - nextTryAt) < 0) break;
      else if (apUp && WiFi.softAPgetStationNum() > 0 && now - lastTryAt < AP_BUSY_TRY_MS) break;  // someone is on the setup page
      if (WiFi.scanNetworks(true, false, false, 150) == WIFI_SCAN_FAILED) logf("Wi-Fi: scan failed to start; trying blind.");
      stage = T_SCAN; stageAt = now;
      break;
    }
    case T_SCAN: {
      int16_t n = WiFi.scanComplete();
      if (n == WIFI_SCAN_RUNNING && now - stageAt < 10000) break;
      if (n < 0) n = 0;
      listNetworks(n, tries == 0 && !tryIsTrial);  // the whole list in the log once per outage
      if (tryIsTrial) {
        const ApPick p = bestAp(n, &trialSsid);
        WiFi.scanDelete();
        if (p.net >= 0) logf("Wi-Fi: trying the new details for \"%s\" (channel %d, %d dBm).", trialSsid.c_str(), p.ch, p.rssi);
        else logf("Wi-Fi: trying the new details for \"%s\" (not seen in the scan; trying anyway).", trialSsid.c_str());
        join(trialSsid, trialPass, p.net >= 0 ? &p : nullptr);
      } else {
        const ApPick p = bestAp(n, nullptr);
        WiFi.scanDelete();
        if (!nNets) { stage = T_IDLE; break; }  // forgotten during the scan
        seenRssi = p.net >= 0 ? p.rssi : 0;
        if (p.net >= 0) everSeen = true;
        const int k = p.net >= 0 ? p.net : tries % nNets;  // none seen: each known network in turn, blind
        join(nets[k].ssid, nets[k].pass, p.net >= 0 ? &p : nullptr);
      }
      break;
    }
    case T_JOIN:
      if (WiFi.status() == WL_CONNECTED) { joined(); break; }
      if (now - stageAt > TRY_MS || (lastReasonAt && lastReason != 8 && int32_t(lastReasonAt - stageAt) > 500 && !associated)) tryFailed();
      break;
  }
}

const char* netText() {
  if (net == NET_STA) return "home Wi-Fi";
  if (!nNets) return "setup network Spottisphone-0" STR(PHONE) " (no Wi-Fi saved)";
  return apUp ? "offline, trying the saved Wi-Fi; setup network on" : "offline, trying the saved Wi-Fi";
}

// For /status and the web page.
String netJson() {
  const uint32_t now = millis();
  String j = "{\"state\":" + jsonEscape(netText()) + ",\"known\":[";
  for (int i = 0; i < nNets; ++i) { if (i) j += ","; j += jsonEscape(nets[i].ssid.c_str()); }
  j += "],\"setup\":" + String(apUp ? "true" : "false") + ",\"drops\":" + String(drops);
  if (net == NET_STA) j += ",\"ch\":" + String(WiFi.channel()) + ",\"ap\":" + jsonEscape(WiFi.BSSIDstr().c_str());
  else j += ",\"offline\":" + String((now - offlineSince) / 1000) + ",\"why\":" + jsonEscape(CAUSE_TEXT[cause]) +
            ",\"tries\":" + String(tries) + ",\"seen\":" + String(seenRssi);
  if (lastOutage.secs)
    j += ",\"last\":{\"ago\":" + String((now - lastOutage.startMs) / 1000) + ",\"secs\":" + String(lastOutage.secs) +
         ",\"why\":" + jsonEscape(CAUSE_TEXT[lastOutage.cause]) + ",\"tries\":" + String(lastOutage.tries) + ",\"seen\":" + String(lastOutage.seen) + "}";
  if (trial != TR_NONE)
    j += ",\"trial\":{\"ssid\":" + jsonEscape(trialSsid.c_str()) + ",\"state\":\"" +
         String(trial == TR_OK ? "ok" : trial == TR_FAILED ? "failed" : "trying") + "\",\"why\":" +
         jsonEscape(trial == TR_FAILED ? CAUSE_TEXT[trialCause] : "") + "}";
  return j + "}";
}

// X-Net, sent with every request to the relay server: network, channel, access point, drops since
// start-up, networks known, and the last outage (start time, seconds, cause, best signal seen or
// 0, tries). The server keeps each outage once (keyed by its start time).
String netHeader() {
  String h = "ssid=" + urlEnc(WiFi.SSID()) + ";ch=" + String(WiFi.channel()) + ";ap=" + WiFi.BSSIDstr() +
             ";drops=" + String(drops) + ";known=" + String(nNets);
  if (lastOutage.secs) {
    if (!lastOutage.startEpoch && clockSet()) lastOutage.startEpoch = uint32_t(time(nullptr)) - (millis() - lastOutage.startMs) / 1000;
    if (lastOutage.startEpoch)
      h += ";out=" + String(lastOutage.startEpoch) + "," + String(lastOutage.secs) + "," + CAUSE_CODE[lastOutage.cause] + "," +
           String(lastOutage.seen) + "," + String(lastOutage.tries);
  }
  return h;
}

// ============================================================================================
// Web server
// ============================================================================================
bool updateRejected = false;
String updateError;

const char* resetText() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power on"; case ESP_RST_SW: return "software restart (OTA / web / q)";
    case ESP_RST_PANIC: return "crash"; case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: return "watchdog";
    case ESP_RST_BROWNOUT: return "brownout (power dip)"; case ESP_RST_EXT: return "reset pin"; default: return "other";
  }
}

void sendText(int code, const String& s) { server.send(code, "text/plain", s); }

String capsJson() {
  String j = "{";
  for (Side sd : {LEFT, RIGHT}) {
    const BellSide& b = caps.side[sd];
    j += String(sd == LEFT ? "\"left\"" : ",\"right\"") + ":{\"sound\":" + jsonEscape(soundName(b.sound)) +
         ",\"strike\":" + String(b.strikeMs) + ",\"cross\":" + String(b.crossMs) + ",\"recover\":" + String(b.recoverMs) + "}";
  }
  j += ",\"settle\":" + String(caps.settleMs) + ",\"beat\":" + String(caps.beatMs) + ",\"swap\":" + (caps.swapped ? "true" : "false");
  j += ",\"rod\":" + jsonEscape(sideName(rodSide)) + ",\"main\":" + jsonEscape(sideName(mainSide())) + ",\"me\":" + String(me) + "}";
  return j;
}

String senderJson(const Sender& s, int i) {
  char c[8];
  snprintf(c, sizeof c, "#%02x%02x%02x", s.r, s.g, s.b);
  return "{\"i\":" + String(i) + ",\"name\":" + jsonEscape(s.name) + ",\"ring\":" + jsonEscape(s.ring) + ",\"color\":\"" + c +
         "\",\"pattern\":" + String(s.pattern) + "}";
}
String sendersJson() {
  String j = "{\"patterns\":[";
  for (int p = 0; p < N_PATTERNS; ++p) j += String(p ? "," : "") + jsonEscape(PATTERN_NAMES[p]);
  j += "],\"senders\":[";
  for (int i = 0; i < N_SENDERS; ++i) j += String(i ? "," : "") + senderJson(senders[i], i);
  return j + "],\"other\":" + senderJson(UNKNOWN_SENDER, -1) + "}";
}

// ============================================================================================
// The relay server (28 Nov 2026): protocol v1 from the project plan ("Server, protocol and
// retention"); the server is in server/ at the top of the repository. Every message recorded here
// goes into an outbox and up to the server; every 30 s (the server's setting) the phone checks in
// for newer messages, downloads those from other phones, rings with the sender's ringtone and
// shows their light. Requests are signed with this phone's own key (HMAC-SHA256 of method, path,
// time and message ID). Audio travels as 16 kHz mono 16-bit WAV and is stored here as ADPCM, as
// before. Nothing runs during a call, a ring or a test, so playback never stutters. The clock is
// set from the server's replies. Set up with POST /server (url, id, key; web login as /update).
// Plain HTTP for testing at home; HTTPS with your own certificate authority and end-to-end
// encryption are the plan's next steps.
// ============================================================================================
String srvUrl, srvId, srvHost;
uint16_t srvPort = 80;
bool srvTls = false;
// Let's Encrypt's roots (ISRG Root X1, valid to 2035, and X2, to 2040), for https:// servers such as relay.example.org.
// The plan's own 30-year certificate authority replaces these before the phones go out.
const char SRV_CA[] = R"PEM(
-----BEGIN CERTIFICATE-----
MIIFazCCA1OgAwIBAgIRAIIQz7DSQONZRGPgu2OCiwAwDQYJKoZIhvcNAQELBQAw
TzELMAkGA1UEBhMCVVMxKTAnBgNVBAoTIEludGVybmV0IFNlY3VyaXR5IFJlc2Vh
cmNoIEdyb3VwMRUwEwYDVQQDEwxJU1JHIFJvb3QgWDEwHhcNMTUwNjA0MTEwNDM4
WhcNMzUwNjA0MTEwNDM4WjBPMQswCQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJu
ZXQgU2VjdXJpdHkgUmVzZWFyY2ggR3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBY
MTCCAiIwDQYJKoZIhvcNAQEBBQADggIPADCCAgoCggIBAK3oJHP0FDfzm54rVygc
h77ct984kIxuPOZXoHj3dcKi/vVqbvYATyjb3miGbESTtrFj/RQSa78f0uoxmyF+
0TM8ukj13Xnfs7j/EvEhmkvBioZxaUpmZmyPfjxwv60pIgbz5MDmgK7iS4+3mX6U
A5/TR5d8mUgjU+g4rk8Kb4Mu0UlXjIB0ttov0DiNewNwIRt18jA8+o+u3dpjq+sW
T8KOEUt+zwvo/7V3LvSye0rgTBIlDHCNAymg4VMk7BPZ7hm/ELNKjD+Jo2FR3qyH
B5T0Y3HsLuJvW5iB4YlcNHlsdu87kGJ55tukmi8mxdAQ4Q7e2RCOFvu396j3x+UC
B5iPNgiV5+I3lg02dZ77DnKxHZu8A/lJBdiB3QW0KtZB6awBdpUKD9jf1b0SHzUv
KBds0pjBqAlkd25HN7rOrFleaJ1/ctaJxQZBKT5ZPt0m9STJEadao0xAH0ahmbWn
OlFuhjuefXKnEgV4We0+UXgVCwOPjdAvBbI+e0ocS3MFEvzG6uBQE3xDk3SzynTn
jh8BCNAw1FtxNrQHusEwMFxIt4I7mKZ9YIqioymCzLq9gwQbooMDQaHWBfEbwrbw
qHyGO0aoSCqI3Haadr8faqU9GY/rOPNk3sgrDQoo//fb4hVC1CLQJ13hef4Y53CI
rU7m2Ys6xt0nUW7/vGT1M0NPAgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNV
HRMBAf8EBTADAQH/MB0GA1UdDgQWBBR5tFnme7bl5AFzgAiIyBpY9umbbjANBgkq
hkiG9w0BAQsFAAOCAgEAVR9YqbyyqFDQDLHYGmkgJykIrGF1XIpu+ILlaS/V9lZL
ubhzEFnTIZd+50xx+7LSYK05qAvqFyFWhfFQDlnrzuBZ6brJFe+GnY+EgPbk6ZGQ
3BebYhtF8GaV0nxvwuo77x/Py9auJ/GpsMiu/X1+mvoiBOv/2X/qkSsisRcOj/KK
NFtY2PwByVS5uCbMiogziUwthDyC3+6WVwW6LLv3xLfHTjuCvjHIInNzktHCgKQ5
ORAzI4JMPJ+GslWYHb4phowim57iaztXOoJwTdwJx4nLCgdNbOhdjsnvzqvHu7Ur
TkXWStAmzOVyyghqpZXjFaH3pO3JLF+l+/+sKAIuvtd7u+Nxe5AW0wdeRlN8NwdC
jNPElpzVmbUq4JUagEiuTDkHzsxHpFKVK7q4+63SM1N95R1NbdWhscdCb+ZAJzVc
oyi3B43njTOQ5yOf+1CceWxG1bQVs5ZufpsMljq4Ui0/1lvh+wjChP4kqKOJ2qxq
4RgqsahDYVvTH9w7jXbyLeiNdd8XM2w9U/t7y0Ff/9yi0GE44Za4rF2LN9d11TPA
mRGunUHBcnWEvgJBQl9nJEiU0Zsnvgc/ubhPgXRR4Xq37Z0j4r7g1SgEEzwxA57d
emyPxgcYxn/eR44/KJ4EBs+lVDR3veyJm+kXQ99b21/+jh5Xos1AnX5iItreGCc=
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIICGzCCAaGgAwIBAgIQQdKd0XLq7qeAwSxs6S+HUjAKBggqhkjOPQQDAzBPMQsw
CQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJuZXQgU2VjdXJpdHkgUmVzZWFyY2gg
R3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBYMjAeFw0yMDA5MDQwMDAwMDBaFw00
MDA5MTcxNjAwMDBaME8xCzAJBgNVBAYTAlVTMSkwJwYDVQQKEyBJbnRlcm5ldCBT
ZWN1cml0eSBSZXNlYXJjaCBHcm91cDEVMBMGA1UEAxMMSVNSRyBSb290IFgyMHYw
EAYHKoZIzj0CAQYFK4EEACIDYgAEzZvVn4CDCuwJSvMWSj5cz3es3mcFDR0HttwW
+1qLFNvicWDEukWVEYmO6gbf9yoWHKS5xcUy4APgHoIYOIvXRdgKam7mAHf7AlF9
ItgKbppbd9/w+kHsOdx1ymgHDB/qo0IwQDAOBgNVHQ8BAf8EBAMCAQYwDwYDVR0T
AQH/BAUwAwEB/zAdBgNVHQ4EFgQUfEKWrt5LSDv6kviejM9ti6lyN5UwCgYIKoZI
zj0EAwMDaAAwZQIwe3lORlCEwkSHRhtFcP9Ymd70/aTSVaYgLXTWNLxBo1BfASdW
tL4ndQavEi51mI38AjEAi/V3bNTIZargCyzuFJ0nN6T5U6VR5CmD1/iQMVtCnwr1
/q4AaOeMSQ+2b1tbFfLn
-----END CERTIFICATE-----
)PEM";

// The firmware-signing public key (ECDSA P-256) is FW_SIGNING_PUBKEY in config.h. The private key stays on the
// builder's computer (tools/fw_release.py); never on the server.
uint8_t srvKey[32];
bool srvKeyOk = false, srvIpOk = false;
IPAddress srvIp;
uint32_t srvIpAt = 0;
uint32_t srvAfter = 0;          // the newest server message handled here
std::vector<uint32_t> outbox;   // this phone's own messages not yet on the server
uint32_t srvPollMs = 30000, srvLastTry = 0, srvLastOk = 0, srvFailures = 0;
String srvErr = "not set up", srvLoggedErr;

// Household mode only talks to an https:// relay: over plain HTTP the signature doesn't cover the audio.
bool srvConfigured() { return srvUrl.length() && srvId.length() && srvKeyOk && (srvTls || !household); }
// Offline, for the light and the line tone: no Wi-Fi, or the server not answering for 2 minutes.
bool serverDown() { return srvConfigured() && srvDownSince && millis() - srvDownSince > 120000; }
bool offlineNow() { return !online() || serverDown(); }

void saveOutbox() {
  String s;
  for (uint32_t id : outbox) { if (s.length()) s += ','; s += String(id); }
  prefs.putString("outbox", s);
}

void loadServer() {
  srvUrl = prefs.getString("srvUrl", "");
  srvId = prefs.getString("srvId", "");
  srvKeyOk = prefs.getBytesLength("srvKey") == sizeof srvKey && prefs.getBytes("srvKey", srvKey, sizeof srvKey) == sizeof srvKey;
  srvAfter = prefs.getUInt("srvAfter", 0);
  outbox.clear();
  const String s = prefs.getString("outbox", "");
  for (int i = 0; i < int(s.length());) {
    int j = s.indexOf(',', i); if (j < 0) j = s.length();
    const uint32_t id = s.substring(i, j).toInt();
    if (id) outbox.push_back(id);
    i = j + 1;
  }
  String u = srvUrl;
  srvTls = u.startsWith("https://");
  if (u.startsWith("http://")) u.remove(0, 7);
  if (u.startsWith("https://")) u.remove(0, 8);
  const int slash = u.indexOf('/'); if (slash >= 0) u.remove(slash);
  const int colon = u.indexOf(':');
  srvHost = colon >= 0 ? u.substring(0, colon) : u;
  srvPort = colon >= 0 ? u.substring(colon + 1).toInt() : (srvTls ? 443 : 80);
  srvIpOk = false;
  srvErr = srvConfigured() ? "not tried yet" : household && srvUrl.length() && !srvTls ? "household mode needs an https:// server" : "not set up";
  if (srvConfigured()) logf("Server: %s as %s, %u waiting to send, after #%lu.", srvUrl.c_str(), srvId.c_str(), unsigned(outbox.size()), (unsigned long)srvAfter);
}

void relayQueue(uint32_t id) {
  if (!srvConfigured()) return;
  outbox.push_back(id);
  saveOutbox();
  srvLastTry = 0;  // send as soon as the phone is free
}

// The server's address. The last one that worked is kept in Preferences ("srvIp"), and can be set by hand
// (POST /server ip=...), as the plan's fallback when DNS fails, e.g. a router still caching "no such name".
// Over HTTPS the certificate is still checked against the name, so a stale address fails safely.
bool srvResolve() {
  if (srvIpOk && millis() - srvIpAt < 600000) return true;
  IPAddress ip;
  bool ok = ip.fromString(srvHost);
  // .local names need mDNS, which runs in bench mode only
  if (!ok && srvHost.endsWith(".local") && otaUp) { ip = MDNS.queryHost(srvHost.substring(0, srvHost.length() - 6), 2000); ok = ip != IPAddress(); }
  else if (!ok) ok = WiFi.hostByName(srvHost.c_str(), ip) == 1 && ip != IPAddress();
  if (ok) {
    srvIp = ip; srvIpOk = true; srvIpAt = millis();
    if (prefs.getString("srvIp", "") != ip.toString()) prefs.putString("srvIp", ip.toString());
    return true;
  }
  IPAddress cached;
  if (cached.fromString(prefs.getString("srvIp", ""))) {
    if (srvIp != cached) logf("Server: can't look up %s; using its last address %s.", srvHost.c_str(), cached.toString().c_str());
    srvIp = cached; srvIpOk = true; srvIpAt = millis();
    return true;
  }
  srvErr = "can't find " + srvHost;
  return false;
}

String srvSign(const char* method, const String& pq, uint32_t t, const String& msgId) {
  const String m = String(method) + "\n" + pq + "\n" + String(t) + "\n" + msgId;
  uint8_t out[32];
  mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), srvKey, sizeof srvKey,
                  reinterpret_cast<const uint8_t*>(m.c_str()), m.length(), out);
  char hex[65];
  for (int i = 0; i < 32; ++i) snprintf(hex + 2 * i, 3, "%02x", out[i]);
  return String(hex);
}

void pcmWavHeader(uint8_t* h, uint32_t n) {
  memcpy(h, "RIFF", 4); adpcm::put32(h + 4, 36 + 2 * n); memcpy(h + 8, "WAVEfmt ", 8); adpcm::put32(h + 16, 16);
  adpcm::put16(h + 20, 1); adpcm::put16(h + 22, 1); adpcm::put32(h + 24, MIC_RATE); adpcm::put32(h + 28, MIC_RATE * 2);
  adpcm::put16(h + 32, 2); adpcm::put16(h + 34, 16); memcpy(h + 36, "data", 4); adpcm::put32(h + 40, 2 * n);
}

bool readN(WiFiClient& c, uint8_t* buf, size_t n) {
  const uint32_t t0 = millis();
  size_t got = 0;
  while (got < n) {
    const int k = c.read(buf + got, n - got);
    if (k > 0) { got += k; continue; }
    if (!c.connected() && !c.available()) return false;
    if (millis() - t0 > 15000) return false;
    delay(1);
  }
  return true;
}

String readBodyString(WiFiClient& c, int32_t len) {
  String s;
  if (len < 0 || len > 16384) len = 16384;
  s.reserve(len);
  uint8_t b[256];
  while (int32_t(s.length()) < len) {
    const size_t k = min<size_t>(sizeof b, len - s.length());
    if (!readN(c, b, k)) break;
    s.concat(reinterpret_cast<const char*>(b), k);
  }
  return s;
}

// One signed request. `body` writes the request body (or is empty for a GET). On success the
// client is left at the start of the reply's body.
bool srvSend(SrvConn& k, const char* method, const String& pq, const String& msgId, int32_t bodyLen,
             uint32_t recorded, const std::function<bool(WiFiClient&)>& body, SrvReply& r) {
  k.useTls = srvTls;
  WiFiClient& c = k.c();
  bool connected;
  if (srvTls) { k.tls.setHandshakeTimeout(15); connected = k.tls.connect(srvIp, srvPort, srvHost.c_str(), SRV_CA, nullptr, nullptr); }
  else connected = k.plain.connect(srvIp, srvPort, 4000);
  if (!connected) { srvErr = String(srvTls ? "can't make a secure connection to " : "can't connect to ") + srvHost + ":" + String(srvPort); srvIpOk = false; return false; }
  const uint32_t t = time(nullptr);
  String h = String(method) + " " + pq + " HTTP/1.1\r\nHost: " + srvHost + "\r\nConnection: close\r\n";
  h += "X-Phone: " + srvId + "\r\nX-Time: " + String(t) + "\r\nX-Sig: " + srvSign(method, pq, t, msgId) + "\r\n";
  if (msgId.length()) h += "X-Msg-Id: " + msgId + "\r\n";
  if (recorded) h += "X-Recorded: " + String(recorded) + "\r\n";
  h += "X-Fw: v" STR(FW_VERSION) " " + String(BUILD) + (household ? " household" : "") +
       "\r\nX-Fw-Target: " + FW_TARGET + "\r\nX-Fw-Version: " STR(FW_VERSION) "\r\nX-Up: " + String(millis() / 1000) + "\r\nX-Rssi: " + String(WiFi.RSSI()) +
       "\r\nX-Queue: " + String(outbox.size()) + "\r\nX-Net: " + netHeader() + "\r\n";
  if (bodyLen >= 0) h += "Content-Type: audio/wav\r\nContent-Length: " + String(bodyLen) + "\r\n";
  h += "\r\n";
  if (c.print(h) != h.length()) { srvErr = "sending failed"; c.stop(); return false; }
  if (body && !body(c)) { srvErr = "sending the audio failed"; c.stop(); return false; }
  c.setTimeout(10000);
  String line = c.readStringUntil('\n');
  if (!line.startsWith("HTTP/1.")) { srvErr = "no answer from the server"; c.stop(); return false; }
  r.status = line.substring(9, 12).toInt();
  for (;;) {
    line = c.readStringUntil('\n'); line.trim();
    if (!line.length()) break;
    const int colon = line.indexOf(':'); if (colon < 0) continue;
    String k = line.substring(0, colon); k.toLowerCase();
    String v = line.substring(colon + 1); v.trim();
    if (k == "content-length") r.length = v.toInt();
    else if (k == "x-server-time") r.serverTime = strtoul(v.c_str(), nullptr, 10);
  }
  if (r.serverTime > 1700000000) {  // the plan: the clock is set from the server's replies
    const int32_t d = int32_t(r.serverTime - uint32_t(time(nullptr)));
    if (!clockSet() || abs(d) > 60) { timeval tv = {time_t(r.serverTime), 0}; settimeofday(&tv, nullptr); logf("Clock set from the server (was %ld s out).", long(d)); }
  }
  return true;
}

bool srvUpload(uint32_t id) {
  const int i = msgIndex(id);
  if (i < 0) return true;  // deleted or expired here: nothing to send
  adpcm::Reader rd;
  if (!rd.open(FFat, msgPath(id, "wav").c_str())) return true;
  const uint32_t n = rd.samples();
  SrvConn k;
  SrvReply r;
  auto body = [&](WiFiClient& cl) {
    uint8_t h[44]; pcmWavHeader(h, n);
    if (cl.write(h, 44) != 44) return false;
    int16_t buf[512]; uint32_t k = 0; int16_t x;
    while (rd.next(x)) {
      buf[k++] = x;
      if (k == 512) { if (cl.write(reinterpret_cast<uint8_t*>(buf), sizeof buf) != sizeof buf) return false; k = 0; }
    }
    return !k || cl.write(reinterpret_cast<uint8_t*>(buf), k * 2) == k * 2;
  };
  const bool sent = srvSend(k, "POST", "/v1/messages", String(id), 44 + 2 * n, msgs[i].at, body, r);
  rd.close();
  WiFiClient& c = k.c();
  const String reply = sent ? readBodyString(c, r.length) : "";
  c.stop();
  if (!sent) return false;
  if (r.status != 200) { srvErr = "upload refused (" + String(r.status) + " " + reply + ")"; return false; }
  logf("Server: message %lu sent, %.1f s (%s).", (unsigned long)id, n / float(MIC_RATE), reply.c_str());
  return true;
}

bool srvFetch(uint32_t sid, const String& from, uint32_t at) {
  SrvConn k;
  SrvReply r;
  if (!srvSend(k, "GET", "/v1/messages/" + String(sid), "", -1, 0, nullptr, r)) return false;
  WiFiClient& c = k.c();
  if (r.status != 200 || r.length < 44) { srvErr = "message " + String(sid) + ": " + String(r.status); c.stop(); return false; }
  uint8_t h[44];
  if (!readN(c, h, 44) || !wavHeaderOk(h)) { srvErr = "message " + String(sid) + " isn't 16 kHz mono WAV"; c.stop(); return false; }
  const uint32_t n = min<uint32_t>((r.length - 44) / 2, MSG_MAX_SAMPLES);
  const char* tmp = "/msg/server.tmp";
  FFat.remove(tmp);
  adpcm::Writer w;
  if (!w.open(FFat, tmp)) { srvErr = "storage"; c.stop(); return false; }
  int16_t buf[512];
  for (uint32_t left = n; left;) {
    const uint32_t k = min<uint32_t>(left, 512);
    if (!readN(c, reinterpret_cast<uint8_t*>(buf), k * 2)) { w.close(); FFat.remove(tmp); srvErr = "download cut off"; c.stop(); return false; }
    for (uint32_t j = 0; j < k; ++j) w.push(buf[j]);
    left -= k;
  }
  c.stop();
  if (!w.close()) { FFat.remove(tmp); srvErr = "storage full?"; return false; }
  Msg m;
  m.id = nextMsgId++;
  m.from = from.length() ? from.substring(0, 24) : String("Someone");
  m.at = at > 1700000000 ? at : uint32_t(time(nullptr));
  m.samples = w.samples();
  m.own = isMe(m.from);
  m.isNew = !m.own;
  m.webNew = false;
  FFat.rename(tmp, msgPath(m.id, "wav").c_str());
  msgs.push_back(m);
  saveMsgMeta(msgs.size() - 1);
  pruneMsgs();
  logf("Server: new message %lu from %s, %.1f s (server #%lu). %d new.", (unsigned long)m.id, m.from.c_str(),
       m.samples / float(MIC_RATE), (unsigned long)sid, newMsgCount());
  return true;
}

bool srvCheckIn() {
  SrvConn k;
  SrvReply r;
  if (!srvSend(k, "GET", "/v1/messages?after=" + String(srvAfter), "", -1, 0, nullptr, r)) return false;
  WiFiClient& c = k.c();
  const String body = readBodyString(c, r.length);
  c.stop();
  if (r.status != 200) { srvErr = "check-in refused (" + String(r.status) + " " + body + ")"; return false; }
  JsonDocument d;
  if (deserializeJson(d, body)) { srvErr = "unreadable check-in reply"; return false; }
  srvPollMs = constrain(int(d["settings"]["poll"] | 30), 10, 3600) * 1000UL;
  fwNoteOffer(d["firmware"]);
  const int qs = d["settings"]["quiet_start"] | int(quietStart), qe = d["settings"]["quiet_end"] | int(quietEnd);
  if (qs >= 0 && qs < 24 && qe >= 0 && qe < 24 && (qs != quietStart || qe != quietEnd)) {
    quietStart = qs; quietEnd = qe;
    prefs.putUChar("qStart", quietStart); prefs.putUChar("qEnd", quietEnd);
    if (quietStart == quietEnd) logf("Quiet hours: none (set by the server).");
    else logf("Quiet hours: %02u:00-%02u:00 (set by the server).", quietStart, quietEnd);
  }
  int got = 0, who = -1;
  for (JsonObject m : d["messages"].as<JsonArray>()) {
    const uint32_t sid = m["id"] | 0;
    if (!sid) continue;
    const String phone = m["phone"] | "", from = m["from"] | "";
    if (phone != srvId) {
      if (!srvFetch(sid, from, m["at"] | 0)) return false;  // try again at the next check-in
      ++got; who = senderIndex(from);
    }
    srvAfter = sid;
    prefs.putUInt("srvAfter", srvAfter);
    if (liftPending || hookLifted()) break;  // someone picked up: the rest can wait
  }
  if (got && !quietHours()) startRing(who, "new message");
  return true;
}

// ============================================================================================
// Signed remote updates (5 Dec; docs/remote-updates.md). The relay's check-in reply can offer a build:
// "firmware": {target, version, size, sha256, sig}. The phone installs it only if the target is its own,
// the version is higher, and sig is the builder's ECDSA P-256 signature (FW_SIGNING_PUBKEY, config.h) of
// "spottisphone-fw <target> <version> <size> <sha256>". The image is checked against sha256 as it's written
// to the spare slot. The new version starts on trial: the bootloader's rollback is on in this core, so a
// crash or restart before it's confirmed brings the old version back by itself; it's confirmed by its first
// good check-in (or after 2 minutes up if no relay is set, e.g. a bench phone), and it rolls itself back if
// it has been online for 15 minutes without a good check-in. From v7 (13 Dec) it also goes back if it hasn't joined
// any Wi-Fi since it started: a build whose Wi-Fi doesn't work would otherwise stay on a phone in someone's home.
// A saved network seen but not joined in 30 minutes looks like the build's fault: back, and never tried again. No
// saved network seen in 3 hours may be the router switched off: back, but tried again when the relay next offers it.
// ============================================================================================
// fw_rollback.cpp tells the core to leave a new image on trial (verifyRollbackLater), so fwConfirm() decides.

String fwOfferTarget, fwOfferSha, fwOfferSig;
uint32_t fwOfferVer = 0, fwOfferSize = 0;
bool fwOnTrial = false;
#ifdef FW_TEST_NO_CONFIRM  // bench test of the rollback only: never confirms, and gives up after 1 minute online
constexpr uint32_t FW_TRIAL_MS = 60000;
constexpr bool FW_CAN_CONFIRM = false;
#else
constexpr uint32_t FW_TRIAL_MS = 15 * 60000UL;
constexpr bool FW_CAN_CONFIRM = true;
#endif
#ifdef FW_TEST_NEVER_ONLINE  // bench test of the offline rollbacks: 2 and 4 minutes
constexpr uint32_t FW_OFFLINE_MS = 120000, FW_UNSEEN_MS = 240000;
#else
constexpr uint32_t FW_OFFLINE_MS = 30 * 60000UL, FW_UNSEEN_MS = 3 * 3600000UL;
#endif
uint32_t fwOnlineSince = 0, fwNextTry = 0;
bool fwEverOnline = false;

void fwNoteOffer(JsonVariantConst f) {
  fwOfferVer = 0;
  if (f.isNull()) return;
  const uint32_t v = f["version"] | 0;
  const String t = f["target"] | "";
  if (t != FW_TARGET || v <= FW_VERSION) return;
  if (v == prefs.getUInt("fwBad", 0)) return;  // tried and failed: needs a newer version
  fwOfferTarget = t; fwOfferVer = v; fwOfferSize = f["size"] | 0;
  fwOfferSha = f["sha256"] | ""; fwOfferSig = f["sig"] | "";
}

bool fwSigOk(const String& msg, const String& sigHex) {
  if (sigHex.length() < 16 || sigHex.length() > 160 || sigHex.length() % 2) return false;
  uint8_t sig[80];
  const size_t n = sigHex.length() / 2;
  for (size_t i = 0; i < n; ++i) {
    char two[3] = {sigHex[2 * i], sigHex[2 * i + 1], 0}; char* e;
    sig[i] = strtoul(two, &e, 16);
    if (*e) return false;
  }
  uint8_t hash[32];
  if (mbedtls_sha256(reinterpret_cast<const uint8_t*>(msg.c_str()), msg.length(), hash, 0)) return false;
  mbedtls_pk_context pk;
  mbedtls_pk_init(&pk);
  int rc = mbedtls_pk_parse_public_key(&pk, reinterpret_cast<const uint8_t*>(FW_SIGNING_PUBKEY), sizeof FW_SIGNING_PUBKEY);
  if (!rc) rc = mbedtls_pk_verify(&pk, MBEDTLS_MD_SHA256, hash, sizeof hash, sig, n);
  mbedtls_pk_free(&pk);
  return rc == 0;
}

void fwRefuse(uint32_t v, const String& why, bool bad) {
  logf("Update to v%lu refused: %s.", (unsigned long)v, why.c_str());
  srvErr = "update v" + String(v) + ": " + why;
  if (bad) prefs.putUInt("fwBad", v);
  else fwNextTry = (millis() + 600000) | 1;  // a passing problem: try again in 10 minutes
  fwOfferVer = 0;
}

void fwInstall() {
  const uint32_t v = fwOfferVer, size = fwOfferSize;
  const String target = fwOfferTarget, sha = fwOfferSha, sigHex = fwOfferSig;
  fwOfferVer = 0;
  fwNextTry = 0;
  if (fwOnTrial) return;  // confirm this one first
  const String msg = "spottisphone-fw " + target + " " + String(v) + " " + String(size) + " " + sha;
  if (!FW_SIGNING_PUBKEY[0]) return fwRefuse(v, "this build has no update key (FW_SIGNING_PUBKEY in config.h)", true);
  if (!fwSigOk(msg, sigHex)) return fwRefuse(v, "the signature doesn't match this phone's update key", true);
  if (!size || size > ESP.getFreeSketchSpace()) return fwRefuse(v, "it doesn't fit", true);
  logf("Update: downloading v%lu (%lu bytes), signed with this phone's update key, into %s.", (unsigned long)v, (unsigned long)size,
       esp_ota_get_next_update_partition(nullptr) ? esp_ota_get_next_update_partition(nullptr)->label : "?");
  SrvConn k;
  SrvReply r;
  if (!srvSend(k, "GET", "/v1/firmware/" + target + "-" + String(v) + ".bin", "", -1, 0, nullptr, r)) return fwRefuse(v, srvErr, false);
  WiFiClient& c = k.c();
  if (r.status != 200 || r.length != int32_t(size)) { c.stop(); return fwRefuse(v, "download refused (" + String(r.status) + ")", false); }
  if (!Update.begin(size, U_FLASH)) { c.stop(); return fwRefuse(v, String("can't start: ") + Update.errorString(), false); }
  mbedtls_sha256_context h;
  mbedtls_sha256_init(&h);
  mbedtls_sha256_starts(&h, 0);
  static uint8_t buf[4096];
  bool ok = true; String why;
  for (uint32_t left = size; left && ok;) {
    const uint32_t n = min<uint32_t>(left, sizeof buf);
    if (!readN(c, buf, n)) { ok = false; why = "download cut off"; break; }
    mbedtls_sha256_update(&h, buf, n);
    if (Update.write(buf, n) != n) { ok = false; why = String("writing failed: ") + Update.errorString(); break; }
    left -= n;
    pollInputs();
    if (hookLifted() || liftPending) { ok = false; why = "the handset was lifted (tries again later)"; }
  }
  c.stop();
  uint8_t got[32]; mbedtls_sha256_finish(&h, got); mbedtls_sha256_free(&h);
  char hex[65]; for (int i = 0; i < 32; ++i) snprintf(hex + 2 * i, 3, "%02x", got[i]);
  if (ok && sha != hex) { ok = false; why = "the download doesn't match its signature"; }
  if (!ok) { Update.abort(); return fwRefuse(v, why, false); }
  if (!Update.end()) return fwRefuse(v, String("not a valid image: ") + Update.errorString(), true);
  prefs.putUInt("fwTry", v);
  logf("Update: v%lu checked and written. Restarting into it, on trial until it checks in.", (unsigned long)v);
  stopAudio(); coast(); boostOff();
  restartAt = millis() + 500;
}

// At start-up: did the last update take?
// fwTry (the version being installed) stays set until that version is confirmed, so if it doesn't hold, the
// version that comes back sees it and never tries it again.
void fwBootCheck() {
  const uint32_t tried = prefs.getUInt("fwTry", 0);
  const esp_partition_t* run = esp_ota_get_running_partition();
  esp_ota_img_states_t st = ESP_OTA_IMG_UNDEFINED;
  if (run) esp_ota_get_state_partition(run, &st);
  logf("Firmware: running from %s (state %d: 0 new, 1 on trial, 2 good, -1 flashed directly)%s.", run ? run->label : "?",
       int(st), tried ? (" | installing v" + String(tried)).c_str() : "");
  if (tried && tried != FW_VERSION) {
    logf("Update to v%lu didn't hold: back on v%u. It won't be tried again.", (unsigned long)tried, FW_VERSION);
    prefs.putUInt("fwBad", tried);
    prefs.remove("fwTry");
  }
  fwOnTrial = st == ESP_OTA_IMG_PENDING_VERIFY;
  if (fwOnTrial) logf("Firmware v%u is on trial until it checks in with the relay.", FW_VERSION);
  else if (tried == FW_VERSION) prefs.remove("fwTry");
}

void fwConfirm(const char* why) {
  if (!fwOnTrial || !FW_CAN_CONFIRM) return;
  fwOnTrial = false;
  esp_ota_mark_app_valid_cancel_rollback();
  prefs.remove("fwTry");
  logf("Firmware v%u confirmed: %s.", FW_VERSION, why);
}

void fwTick() {
  if (!fwOnTrial) return;
#ifdef FW_TEST_RESTART_ON_TRIAL  // bench test only: one restart 20 s into the trial, as a crash or power cut would do
  if (millis() > 20000 && !prefs.getBool("fwTestRst", false)) {
    prefs.putBool("fwTestRst", true);
    logf("TEST: restarting during the trial.");
    delay(100);
    ESP.restart();
  }
#endif
  if (!srvConfigured()) { if (millis() > 120000) fwConfirm("no relay is set, and it has run for 2 minutes"); return; }
  if (!online()) {
    fwOnlineSince = 0;
    const bool seenNotJoined = everSeen && millis() > FW_OFFLINE_MS, neverSeen = !everSeen && millis() > FW_UNSEEN_MS;
    if (!fwEverOnline && nNets && (seenNotJoined || neverSeen) && runningJob == J_NONE && !hookLifted()) {  // only with Wi-Fi saved
      if (seenNotJoined) {
        logf("Firmware v%u: a saved Wi-Fi network is there but it hasn't joined in %lu min. Going back to the previous version.",
             FW_VERSION, (unsigned long)(FW_OFFLINE_MS / 60000));
        prefs.putUInt("fwBad", FW_VERSION);
      } else {
        logf("Firmware v%u: no saved Wi-Fi network seen in %lu min (router off?). Going back to the previous version; "
             "it can be offered again.", FW_VERSION, (unsigned long)(FW_UNSEEN_MS / 60000));
        prefs.remove("fwTry");  // so the version that comes back doesn't mark this one bad (fwBootCheck)
      }
      stopAudio(); coast(); boostOff(); delay(100);
      esp_ota_mark_app_invalid_rollback_and_reboot();
      logf("Rollback failed: no previous version to go back to.");
      fwEverOnline = true;  // don't try again on every pass
    }
    return;
  }
  fwEverOnline = true;
  if (!fwOnlineSince) fwOnlineSince = millis() | 1;
  else if (millis() - fwOnlineSince > FW_TRIAL_MS && runningJob == J_NONE && !hookLifted()) {
    logf("Firmware v%u: online %lu min without a good check-in. Going back to the previous version.", FW_VERSION, (unsigned long)(FW_TRIAL_MS / 60000));
    prefs.putUInt("fwBad", FW_VERSION);
    stopAudio(); coast(); boostOff(); delay(100);
    esp_ota_mark_app_invalid_rollback_and_reboot();
    logf("Rollback failed: no previous version to go back to.");
  }
}

void relayTick() {
  if (!srvConfigured() || !online() || !fsReady || testMode) return;
  if (runningJob != J_NONE || pendingJob != J_NONE || liftPending || roamScan) return;  // roamScan: a few seconds off-channel
  const uint32_t wait = srvFailures ? min<uint32_t>(srvPollMs, 5000UL << min<uint32_t>(srvFailures, 3)) : srvPollMs;
  if (srvLastTry && millis() - srvLastTry < wait) return;
  srvLastTry = millis() | 1;
  bool ok = srvResolve();
  while (ok && !outbox.empty()) {
    if (srvUpload(outbox.front())) { outbox.erase(outbox.begin()); saveOutbox(); }
    else ok = false;
  }
  if (ok) ok = srvCheckIn();
  if (ok) {
    if (srvFailures || srvLoggedErr.length()) logf("Server: connected again.");
    srvLastOk = millis() | 1; srvFailures = 0; srvErr = ""; srvLoggedErr = ""; srvDownSince = 0;
    fwConfirm("it checked in with the relay");
    if (fwOfferVer && (!fwNextTry || int32_t(millis() - fwNextTry) >= 0)) fwInstall();  // restarts into the new version if it's good
  } else {
    if (!srvFailures) srvDownSince = millis() | 1;
    ++srvFailures;
    if (srvErr != srvLoggedErr) { logf("Server: %s.", srvErr.c_str()); srvLoggedErr = srvErr; }
  }
}

String serverJson() {
  String j = "{\"url\":" + jsonEscape(srvUrl.c_str()) + ",\"id\":" + jsonEscape(srvId.c_str()) +
             ",\"key\":" + String(srvKeyOk ? "true" : "false") +
             ",\"ok\":" + String(srvLastOk ? long((millis() - srvLastOk) / 1000) : -1L) +
             ",\"err\":" + jsonEscape(srvErr.c_str()) + ",\"outbox\":" + String(outbox.size()) +
             ",\"after\":" + String(srvAfter) + ",\"poll\":" + String(srvPollMs / 1000) + "}";
  return j;
}

void handleStatus() {
  if (runningJob == J_NONE) lastMicPp = micPpMv(20000);
  const char held[2] = {heldKey, 0};
  String j = "{";
  j += "\"hook\":" + String(hookLifted() ? "true" : "false");
  j += ",\"aux\":" + String((stable & 0x100) ? "true" : "false");
  j += ",\"dialOn\":" + String(dialOn ? "true" : "false") + ",\"dial\":" + jsonEscape(dialDigits.c_str());
  j += ",\"keys\":" + jsonEscape(lastKeys) + ",\"held\":" + jsonEscape(held);
  j += ",\"mic\":" + String(lastMicPp) + ",\"micdc\":" + String(runningJob == J_NONE ? micMv() : 0);
#if REV_B
  j += ",\"board\":\"rev B\",\"v5\":" + String(runningJob == J_NONE ? v5Mv() : 0);
  j += ",\"offnormal\":" + String((stable & 0x200) ? "true" : "false") + ",\"button\":" + String((stable & 0x400) ? "true" : "false");
  j += ",\"bellFault\":" + String(bellFault() ? "true" : "false") + ",\"boost\":" + String(boostIsOn ? "true" : "false");
#endif
  j += ",\"test\":" + String(testMode ? "true" : "false");
  j += ",\"job\":" + jsonEscape(jobName(runningJob));
  j += ",\"server\":" + serverJson();
  j += ",\"net\":" + jsonEscape(netText()) + ",\"wifi\":" + netJson();
  if (net == NET_STA && WiFi.status() == WL_CONNECTED) {
    j += ",\"ssid\":" + jsonEscape(WiFi.SSID().c_str()) + ",\"ip\":" + jsonEscape(WiFi.localIP().toString().c_str());
    j += ",\"rssi\":" + String(WiFi.RSSI());
  } else if (apUp) {
    j += ",\"ssid\":" + jsonEscape(AP_SSID) + ",\"ip\":\"192.168.4.1\"";
  }
  j += ",\"up\":" + String(millis() / 1000) + ",\"reset\":" + jsonEscape(resetText());
  j += ",\"heap\":" + String(ESP.getFreeHeap()) + ",\"psram\":" + String(ESP.getFreePsram());
  j += ",\"app\":" + String(ESP.getSketchSize()) + ",\"slot\":" + String(ESP.getSketchSize() + ESP.getFreeSketchSpace());
  j += ",\"build\":" + jsonEscape(BUILD) + ",\"time\":" + jsonEscape(nowText().c_str());
  j += ",\"level\":" + String(level + 1);
  j += ",\"msgs\":" + String(msgs.size()) + ",\"newmsgs\":" + String(newMsgCount());
  j += ",\"rod\":" + jsonEscape(sideName(rodSide));
  j += ",\"online\":" + String(online() ? "true" : "false") + ",\"me\":" + jsonEscape(me >= 0 && me < N_SENDERS ? senders[me].name : "");
  j += ",\"webnew\":" + String(std::count_if(msgs.begin(), msgs.end(), [](const Msg& m) { return m.webNew; }));
  j += ",\"results\":[";
  for (int i = 0; i < N_RESULTS; ++i) {
    const String& t = resultText[i];
    const int a = t.indexOf('|'), b = t.lastIndexOf('|');
    const String r = a > 0 ? t.substring(0, a) : "-", d = a > 0 && b > a ? t.substring(a + 1, b) : "", w = b > 0 ? t.substring(b + 1) : "";
    if (i) j += ",";
    j += "{\"name\":" + jsonEscape(jobName(RESULT_JOBS[i])) + ",\"r\":" + jsonEscape(r.c_str()) +
         ",\"detail\":" + jsonEscape(d.c_str()) + ",\"when\":" + jsonEscape(w.c_str()) + "}";
  }
  j += "],\"runall\":" + jsonEscape(runAllText.c_str()) + "}";
  server.send(200, "application/json", j);
}

void handleLog() {
  uint32_t since = server.hasArg("since") ? strtoul(server.arg("since").c_str(), nullptr, 10) : 0;
  if (since > logSeq) since = 0;                       // the phone restarted: send everything kept
  if (logSeq - since > LOG_LINES) since = logSeq - LOG_LINES;
  String j; j.reserve(256 + (logSeq - since) * 80);
  j = "{\"next\":" + String(logSeq) + ",\"lines\":[";
  for (uint32_t i = since; i < logSeq; ++i) { if (i != since) j += ","; j += jsonEscape(logBuf[i % LOG_LINES]); }
  j += "]}";
  server.send(200, "application/json", j);
}

struct WebJob { const char* name; Job job; };
const WebJob WEB_JOBS[] = {
  {"keys", J_KEYS}, {"hook", J_HOOK}, {"mic", J_MIC}, {"ear", J_EAR}, {"led", J_LED}, {"bell", J_BELL}, {"wifi", J_WIFI},
  {"all", J_ALL}, {"beeps", J_BEEPS}, {"tone5", J_STEADY5}, {"silence", J_SILENCE}, {"record", J_RECPLAY},
  {"meter", J_METER}, {"ledcycle", J_LEDCYCLE}, {"bellR", J_BELL_R}, {"bellL", J_BELL_L}, {"bellRLR", J_BELL_RLR},
};

void handleRun() {
  const String t = server.arg("t");
  for (const WebJob& w : WEB_JOBS) {
    if (t != w.name) continue;
    if (requestJob(w.job, "web")) sendText(200, String("Started: ") + jobName(w.job));
    else sendText(409, String("Busy with ") + jobName(runningJob != J_NONE ? runningJob : pendingJob) + " - press Stop first");
    return;
  }
  sendText(400, "Unknown test");
}

// The Wi-Fi page: what the phone is doing and why, the saved networks, and a form whose details
// are tried before they're saved (1 Dec). Plain words, for a household on the setup network.
const char WIFI_HEAD[] PROGMEM = "<!DOCTYPE html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>"
  "<title>Spottisphone 0" STR(PHONE) " Wi-Fi</title><style>body{font-family:system-ui,sans-serif;padding:14px;max-width:520px;line-height:1.45}"
  "input,select,button{font-size:1em;padding:8px;margin:4px 0;width:100%;box-sizing:border-box}.note{color:#666;font-size:.9em}</style></head><body>"
  "<h1>Spottisphone 0" STR(PHONE) " Wi-Fi</h1>";

void handleWifiPage() {
  if (runningJob == J_NONE && (server.hasArg("scan") || !scanListAt || millis() - scanListAt > 30000)) scanNow();
  String h = FPSTR(WIFI_HEAD);
  const uint32_t now = millis();
  h += "<p><b>Now:</b> " + htmlEscape(netText());
  if (net == NET_STA) {
    h += ", " + htmlEscape(WiFi.SSID()) + ", " + String(WiFi.RSSI()) + " dBm";
    if (!household) h += ", " + WiFi.localIP().toString();
  }
  h += "</p>";
  if (net != NET_STA && nNets) {
    h += "<p>Offline for " + durText((now - offlineSince) / 1000) + ": " + htmlEscape(CAUSE_TEXT[cause]) + ". ";
    h += seenRssi ? "The phone can see the network (" + String(seenRssi) + " dBm). " : String("The phone can't see the network at all. ");
    h += "It keeps trying by itself (" + String(tries) + " tries so far); nothing needs doing if the router was only restarted.</p>";
  }
  h += "<p><b>Saved networks:</b> ";
  if (!nNets) h += "none";
  for (int i = 0; i < nNets; ++i) h += (i ? ", " : "") + htmlEscape(nets[i].ssid);
  h += "</p>";
  if (lastOutage.secs)
    h += "<p class='note'>Last time offline: " + durText((now - lastOutage.startMs) / 1000) + " ago, for " + durText(lastOutage.secs) +
         " (" + htmlEscape(CAUSE_TEXT[lastOutage.cause]) + ").</p>";
  if (household)  // the setup network in someone's home: the form and nothing else (5 Dec)
    h += F("<p>If you have a new router or a new Wi-Fi password, pick your home Wi-Fi and type its password. If it's listed "
           "twice, or one name ends in 5G, pick the one without 5G.</p>");
  h += F("<form method='POST' action='/save'><label>Network<select onchange=\"document.getElementById('s').value=this.value\">"
         "<option value=''>pick from the list, or type its name below</option>");
  h += scanOptions;
  h += F("</select></label><input id='s' name='ssid' placeholder='Network name' maxlength='32' required>"
         "<input name='pass' type='password' placeholder='Wi-Fi password (blank if none)' maxlength='63'>"
         "<button>Connect</button></form><p class='note'>The phone tries the new details first and only keeps them if they work. "
         "It remembers up to three networks. Only 2.4 GHz Wi-Fi works.</p>");
  if (household) h += F("<p><a href='/wifi?scan=1'>Look for networks again</a></p></body></html>");
  else
    h += F("<p><a href='/wifi?scan=1'>Look for networks again</a> &middot; <a href='/'>Self-test page</a></p>"
           "<form method='POST' action='/forget' onsubmit=\"return confirm('Forget every saved network and restart into setup mode?')\">"
           "<button>Forget all saved Wi-Fi</button></form></body></html>");
  server.send(200, "text/html", h);
}

void handleSave() {
  const String s = server.arg("ssid"), p = server.arg("pass");
  if (s.isEmpty() || s.length() > 32 || (p.length() && (p.length() < 8 || p.length() > 63))) {
    sendText(400, "The network name must be 1-32 characters, and the password blank or 8-63 characters. Go back and try again.");
    return;
  }
  if (trial == TR_WAITING || trial == TR_TRYING) { sendText(409, "Still trying the last details: wait a few seconds, then go back."); return; }
  trialSsid = s; trialPass = p; trial = TR_WAITING; trialCause = NC_START;
  logf("Wi-Fi: new details for \"%s\" from the web page; trying them before saving.", s.c_str());
  String h = FPSTR(WIFI_HEAD);
  h += "<p id='m'>Trying <b>" + htmlEscape(s) + "</b>&hellip; this takes up to 30 seconds.</p>";
  h += F("<script>const m=document.getElementById('m');let fails=0;"
         "const esc=t=>String(t).replace(/[&<>\"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','\"':'&quot;'}[c]));"
         "async function poll(){try{const r=await fetch('/wifi/try',{cache:'no-store'});const t=await r.json();fails=0;"
         "if(t.state=='ok'){m.innerHTML='Connected to <b>'+esc(t.ssid)+'</b>, and saved. This setup network closes in a minute, "
         "so you can go back to your own Wi-Fi. The light goes off once the phone reaches the server.';return;}"
         "if(t.state=='failed'){m.innerHTML='That didn&#39;t work: '+esc(t.why)+'. Nothing was saved. <a href=\"/wifi\">Try again</a>';return;}"
         "}catch(e){if(++fails>=5){m.innerHTML='Lost contact with the phone. That usually means it has joined the network and moved "
         "its setup network to the same channel. If its light is still amber in a minute, join the setup network again and open "
         "<a href=\"http://192.168.4.1/wifi\">192.168.4.1/wifi</a>.';return;}}setTimeout(poll,2000);}"
         "setTimeout(poll,3000);</script></body></html>");
  server.send(200, "text/html", h);
}

void handleWifiTry() {
  const char* st = trial == TR_OK ? "ok" : trial == TR_FAILED ? "failed" : trial == TR_NONE ? "none" : "trying";
  server.send(200, "application/json", "{\"ssid\":" + jsonEscape(trialSsid.c_str()) + ",\"state\":\"" + st + "\",\"why\":" +
              jsonEscape(trial == TR_FAILED ? CAUSE_TEXT[trialCause] : "") + "}");
}

// The last recording as a WAV file (mono, 16-bit).
void sendWav(const int16_t* d, uint32_t n, uint32_t rate, const char* name) {
  if (!d || !n) { sendText(404, "No recording yet: run the mic test or Record first."); return; }
  uint8_t h[44];
  auto put32 = [&](int at, uint32_t v) { for (int i = 0; i < 4; ++i) h[at + i] = uint8_t(v >> (8 * i)); };
  auto put16 = [&](int at, uint16_t v) { h[at] = uint8_t(v); h[at + 1] = uint8_t(v >> 8); };
  memcpy(h, "RIFF", 4); put32(4, 36 + n * 2); memcpy(h + 8, "WAVEfmt ", 8);
  put32(16, 16); put16(20, 1); put16(22, 1); put32(24, rate); put32(28, rate * 2); put16(32, 2); put16(34, 16);
  memcpy(h + 36, "data", 4); put32(40, n * 2);
  server.sendHeader("Content-Disposition", String("attachment; filename=") + name);
  server.setContentLength(44 + n * 2);
  server.send(200, "audio/wav", "");
  server.sendContent(reinterpret_cast<const char*>(h), 44);
  const char* p = reinterpret_cast<const char*>(d);
  for (uint32_t off = 0, total = n * 2; off < total; off += 4096) server.sendContent(p + off, min<uint32_t>(4096, total - off));
}

void setupRoutes() {
  if (household) {  // only ever on the setup network (startServices): the Wi-Fi form, and nothing else
    // The setup network runs alongside the home Wi-Fi (13 Dec), and stays up a minute after the phone rejoins: answer
    // only phones on the setup network.
    auto apOnly = [](void (*h)()) { return [h]() { if (fromSetupNet()) h(); else sendText(404, "Not found"); }; };
    server.on("/", HTTP_GET, apOnly(handleWifiPage));
    server.on("/wifi", HTTP_GET, apOnly(handleWifiPage));
    server.on("/save", HTTP_POST, apOnly(handleSave));
    server.on("/wifi/try", HTTP_GET, apOnly(handleWifiTry));
    server.onNotFound([]() {
      if (!fromSetupNet()) return sendText(404, "Not found");
      server.sendHeader("Location", "http://192.168.4.1/", true); server.send(302, "text/plain", "");
    });
    return;
  }
  server.on("/", HTTP_GET, []() { server.send(200, "text/html", DASHBOARD_HTML); });
  server.on("/status", HTTP_GET, handleStatus);
  // Household mode (5 Dec): trial=N tries it for N minutes (1-60), then back to bench mode by itself;
  // without trial it stays until serial B. ssid and pass (not with a trial) save the household's Wi-Fi in
  // the same step, as the last thing before packing. Same login as /update.
  server.on("/household", HTTP_POST, []() {
    if (!server.authenticate(WEB_USER, WEB_PASS)) return server.requestAuthentication();
    const long trial = server.arg("trial").toInt();
    if (server.hasArg("trial") && (trial < 1 || trial > 60)) return sendText(400, "trial: 1-60 minutes");
    const String s = server.arg("ssid"), p = server.arg("pass");
    if (s.length() && trial) return sendText(400, "ssid can't be used with a trial: the phone would lose this Wi-Fi");
    if (s.length() > 32 || (p.length() && (p.length() < 8 || p.length() > 63)))
      return sendText(400, "ssid: 1-32 characters; pass: blank or 8-63 characters");
    ensureApPass();
    if (s.length()) {  // the household's network only: the builder's own Wi-Fi isn't carried into their home (review, 13 Dec)
      forgetNets(); rememberNet(s, p);
      logf("Wi-Fi: saved \"%s\" for the household, in place of the saved networks.", s.c_str());
    }
    if (trial) prefs.putUShort("hhTrial", uint16_t(trial));
    else prefs.putBool("household", true);
    logf("Household mode %s: restarting.", trial ? "trial" : "on");
    String t = trial ? "Household mode for " + String(trial) + " min, then back to bench mode by itself. "
                     : String("Household mode from now on. Back to bench mode only with B over USB serial. ");
    t += "On its next start: no web page, network upload or mDNS on this Wi-Fi";
    if (srvUrl.length() && !srvTls) t += ", and no relay (it needs an https:// server)";
    t += ". Setup network Spottisphone-0" STR(PHONE) ", password " + apPass + " (for the phone's card).";
    if (s.length()) t += " Saved Wi-Fi: " + s + " (it won't find it here, so it keeps trying and opens the setup network after 2 min: expected).";
    t += " Restarting.";
    sendText(200, t);
    restartAt = millis() + 1000;
  });
  // The relay server (28 Nov): url (http://host:port), id (p01...), key (64 hex characters; left as
  // it is if not given), or forget=1. Same login as /update.
  server.on("/server", HTTP_POST, []() {
    if (!server.authenticate(WEB_USER, WEB_PASS)) return server.requestAuthentication();
    if (server.arg("forget") == "1") {
      for (const char* k : {"srvUrl", "srvId", "srvKey", "srvAfter", "outbox", "srvIp"}) prefs.remove(k);
      loadServer(); logf("Server settings forgotten."); return sendText(200, "Server settings forgotten");
    }
    if (server.hasArg("key")) {
      const String k = server.arg("key");
      uint8_t b[32];
      if (k.length() != 64) return sendText(400, "key: 64 hex characters");
      for (int i = 0; i < 32; ++i) {
        char two[3] = {k[2 * i], k[2 * i + 1], 0}; char* end;
        b[i] = strtoul(two, &end, 16);
        if (*end) return sendText(400, "key: 64 hex characters");
      }
      prefs.putBytes("srvKey", b, sizeof b);
    }
    if (server.hasArg("url")) prefs.putString("srvUrl", server.arg("url"));
    if (server.hasArg("id")) prefs.putString("srvId", server.arg("id"));
    if (server.hasArg("ip")) { IPAddress a; if (a.fromString(server.arg("ip"))) prefs.putString("srvIp", a.toString()); else prefs.remove("srvIp"); }
    if (server.arg("reset") == "1") { prefs.remove("srvAfter"); prefs.remove("outbox"); }
    loadServer();
    srvLastTry = 0;
    sendText(200, srvConfigured() ? "Server set: " + srvUrl + " as " + srvId : "Server not fully set (needs url, id and key)");
  });
  server.on("/dial", HTTP_POST, []() {  // rotary dial on AUX: on=1 / on=0 (13 Nov)
    setDial(server.arg("on") == "1");
    sendText(200, dialOn ? "Rotary dial on" : "Rotary dial off");
  });
  server.on("/message", HTTP_POST, handleMessageDone, handleMessageUpload);
  server.on("/messages", HTTP_GET, handleMessageList);
  server.on("/msg", HTTP_GET, []() {
    const int i = msgIndex(server.arg("id").toInt());
    if (i < 0) { sendText(404, "No such message"); return; }
    sendDecoded(msgPath(msgs[i].id, "wav"), "message-" + String(msgs[i].id) + ".wav");
  });
  server.on("/msgweb", HTTP_POST, []() {  // the web inbox (a household with no phone) has listened to it
    const int i = msgIndex(server.arg("id").toInt());
    if (i < 0) { sendText(404, "No such message"); return; }
    if (msgs[i].webNew) { msgs[i].webNew = false; saveMsgMeta(i); logf("Web inbox: message %lu heard.", (unsigned long)msgs[i].id); }
    sendText(200, "Heard");
  });
  // Spoken prompts: list, listen, replace, play on the phone.
  server.on("/sim", HTTP_POST, []() {  // virtual handset: hook=1 lift, hook=0 hang up, key=X dial
    if (server.hasArg("hook")) {
      const bool l = server.arg("hook") == "1";
      if (l != simLifted) { simLifted = l; logf("SIM: handset %s (virtual).", l ? "lifted" : "put down"); onHook(l); }
    }
    if (server.hasArg("key")) for (char c : server.arg("key")) if (strchr(ALL_KEYS, c)) { logf("SIM: key %c", c); onKeyDown(c); }
    sendText(200, "OK");
  });
  server.on("/prompts", HTTP_GET, []() { server.send(200, "application/json", promptsJson()); });
  server.on("/prompt", HTTP_GET, []() {
    const String key = server.arg("key");
    if (!promptKeyOk(key)) { sendText(404, "No such prompt"); return; }
    sendDecoded(promptPath(key), key + ".wav");
  });
  server.on("/prompt", HTTP_POST, []() {
    if (!promptKeyOk(server.arg("key"))) { sendText(400, "No such prompt"); return; }
    if (!wavUp.err.isEmpty()) { sendText(400, "Not saved: " + wavUp.err); wavUp.err = ""; return; }
    sendText(200, "Prompt saved");
  }, handlePromptUpload);
  server.on("/promptplay", HTTP_POST, []() {
    const String key = server.arg("key");
    if (!havePrompt(key)) { sendText(404, "That prompt isn't recorded yet"); return; }
    promptToPlay = key;
    if (requestJob(J_PROMPT, "web")) sendText(200, "Playing on the phone");
    else sendText(409, "Busy - press Stop first");
  });
  server.on("/msgplay", HTTP_POST, []() {
    playPickId = server.arg("id").toInt();
    if (requestJob(J_PLAYONE, "web")) sendText(200, "Playing on the phone");
    else sendText(409, "Busy: press Stop first");
  });
  server.on("/msgnew", HTTP_POST, []() {
    const int i = msgIndex(server.arg("id").toInt());
    if (i < 0) { sendText(404, "No such message"); return; }
    msgs[i].isNew = true; saveMsgMeta(i); sendText(200, "Marked as new");
  });
  server.on("/msgdel", HTTP_POST, []() {
    const int i = msgIndex(server.arg("id").toInt());
    if (i < 0) { sendText(404, "No such message"); return; }
    if (runningJob == J_LIFT || runningJob == J_PLAYONE) { sendText(409, "Playing: try again in a moment"); return; }
    deleteMsgAt(i); sendText(200, "Deleted");
  });
  server.on("/last.wav", HTTP_GET, []() { sendWav(recBuf, recN, adcRateMeasured / 4, "spottisphone-last.wav"); });
  server.on("/last-raw.wav", HTTP_GET, []() { sendWav(rawBuf, rawN, adcRateMeasured, "spottisphone-last-raw.wav"); });
  server.on("/log", HTTP_GET, handleLog);
  server.on("/run", HTTP_POST, handleRun);
  server.on("/stop", HTTP_POST, []() { abortReq = true; stopAudio(); coast(); boostOff(); logf("Stop pressed on the web page."); sendText(200, "Stopping"); });
  server.on("/answer", HTTP_POST, []() {
    if (!awaitingAnswer) { sendText(409, "Nothing is waiting for an answer"); return; }
    pushKey(server.arg("v") == "1" ? '1' : '2');
    sendText(200, "Answer sent");
  });
  server.on("/level", HTTP_POST, []() {
    const int l = server.arg("l").toInt();
    if (l < 1 || l > 4) { sendText(400, "Level 1-4"); return; }
    level = l - 1; prefs.putUChar("level", level);
    logf("Level %u (tone peak %d of 32767).", level + 1, PEAKS[level]);
    sendText(200, "Volume " + String(l));
  });
  // Phone profile: what this phone's bell can do (hardware/phone-capabilities.md).
  server.on("/phone", HTTP_GET, []() { server.send(200, "application/json", capsJson()); });
  server.on("/phone", HTTP_POST, []() {
    PhoneCaps c = caps;
    auto num = [](const char* k, uint16_t cur, long lo, long hi) -> uint16_t {
      return server.hasArg(k) ? uint16_t(constrain(server.arg(k).toInt(), lo, hi)) : cur;
    };
    for (Side sd : {LEFT, RIGHT}) {
      const String p = sd == LEFT ? "l" : "r";
      if (server.hasArg(p + "sound")) {
        const String v = server.arg(p + "sound");
        c.side[sd].sound = v == "rings" ? BS_RINGS : v == "muted" ? BS_MUTED : BS_NONE;
      }
      c.side[sd].strikeMs = num((p + "strike").c_str(), c.side[sd].strikeMs, 0, MAX_PULSE_MS);
      c.side[sd].crossMs = num((p + "cross").c_str(), c.side[sd].crossMs, 10, MAX_PULSE_MS);  // never 0: see bellStrike
      c.side[sd].recoverMs = num((p + "recover").c_str(), c.side[sd].recoverMs, 0, 2000);
    }
    c.settleMs = num("settle", c.settleMs, 50, 1000);
    c.beatMs = num("beat", c.beatMs, 150, 2000);
    if (server.hasArg("swap")) c.swapped = server.arg("swap") == "1";
    if (c.swapped != caps.swapped) rodSide = -1;
    if (server.hasArg("me")) {
      me = constrain(server.arg("me").toInt(), -1L, long(N_SENDERS - 1));
      prefs.putChar("me", me);
      logf("This phone belongs to %s.", me >= 0 ? senders[me].name : "nobody in the family list");
    }
    caps = c;
    prefs.putBytes("caps", &caps, sizeof caps);
    logf("Phone profile saved: left %s strike %u cross %u wait %u, right %s strike %u cross %u wait %u, settle %u, beat %u ms%s.",
         soundName(caps.side[LEFT].sound), caps.side[LEFT].strikeMs, caps.side[LEFT].crossMs, caps.side[LEFT].recoverMs,
         soundName(caps.side[RIGHT].sound), caps.side[RIGHT].strikeMs, caps.side[RIGHT].crossMs, caps.side[RIGHT].recoverMs,
         caps.settleMs, caps.beatMs, caps.swapped ? ", sides swapped" : "");
    sendText(200, "Phone profile saved");
  });
  server.on("/phone/reset", HTTP_POST, []() {
    caps = PHONE01_CAPS; rodSide = -1; prefs.remove("caps");
    logf("Phone profile reset to Phone 01's measured values.");
    sendText(200, "Profile reset to Phone 01's measured values");
  });
  // Family members: name, ringtone, colour, flash pattern.
  server.on("/senders", HTTP_GET, []() { server.send(200, "application/json", sendersJson()); });
  server.on("/senders", HTTP_POST, []() {
    Sender t[N_SENDERS];
    memcpy(t, senders, sizeof t);
    for (int i = 0; i < N_SENDERS; ++i) {
      const String k = String(i);
      if (server.hasArg("n" + k)) {
        String n = server.arg("n" + k); n.trim(); n.replace("\n", " ");
        if (n.isEmpty()) { sendText(400, "Sender " + String(i + 1) + " needs a name"); return; }
        strlcpy(t[i].name, n.c_str(), sizeof t[i].name);
      }
      if (server.hasArg("r" + k)) {
        String r = server.arg("r" + k); r.trim(); r.toUpperCase();
        if (!ringtoneOk(r)) { sendText(400, "Ringtone for " + String(t[i].name) + ": use only A, B and . (up to 15), with at least one A or B"); return; }
        strlcpy(t[i].ring, r.c_str(), sizeof t[i].ring);
      }
      if (server.hasArg("c" + k)) {
        String c = server.arg("c" + k); c.replace("#", "");
        const uint32_t v = strtoul(c.c_str(), nullptr, 16);
        t[i].r = v >> 16; t[i].g = v >> 8; t[i].b = v;
      }
      if (server.hasArg("p" + k)) t[i].pattern = constrain(server.arg("p" + k).toInt(), 0L, long(N_PATTERNS - 1));
    }
    for (int i = 0; i < N_SENDERS; ++i)
      for (int j = 0; j < i; ++j)
        if (!strcasecmp(t[i].name, t[j].name)) { sendText(400, String("Two senders are called ") + t[i].name); return; }
    memcpy(senders, t, sizeof t);
    prefs.putBytes("senders", senders, sizeof senders);
    logf("Family list saved.");
    sendText(200, "Family list saved");
  });
  server.on("/ring", HTTP_POST, []() {  // preview a sender's ringtone and light (s = 0-5, or -1 for someone else)
    const int s = server.hasArg("s") ? server.arg("s").toInt() : -1;
    if (startRing(s, "web")) sendText(200, String("Ringing ") + senderAt(s).name + ": " + senderAt(s).ring);
    else sendText(409, "Busy - press Stop first");
  });
  server.on("/seq", HTTP_POST, []() {  // exact bell pulse sequence, timed on the phone
    String q = server.arg("s"); q.toUpperCase();
    if (!bellSequenceOk(q)) { sendText(400, "Sequence: up to 24 items like L200 50 R30 (pulses up to 500 ms, waits up to 3000 ms, 6 s in all)"); return; }
    rawSeq = q;
    if (requestJob(J_SEQ, "web")) sendText(200, "Sequence " + q);
    else sendText(409, "Busy - press Stop first");
  });
  server.on("/pulse", HTTP_POST, []() {  // one raw bell pulse, for measuring a phone's bell
    rawPulseSide = server.arg("side") == "L" ? LEFT : RIGHT;
    rawPulseMs = constrain(server.arg("ms").toInt(), 0L, long(MAX_PULSE_MS));
    if (requestJob(J_PULSE, "web")) sendText(200, String("Pulse ") + sideName(rawPulseSide) + " " + String(rawPulseMs) + " ms");
    else sendText(409, "Busy - press Stop first");
  });
  server.on("/restart", HTTP_POST, []() { logf("Restart requested from the web page."); sendText(200, "Restarting"); restartAt = millis() + 500; });
  server.on("/wifi", HTTP_GET, handleWifiPage);
  server.on("/save", HTTP_POST, handleSave);
  server.on("/wifi/try", HTTP_GET, handleWifiTry);
  server.on("/forget", HTTP_POST, []() {
    sendText(200, String("Forgotten. Restarting into the setup network Spottisphone-0" STR(PHONE) " (password ") + setupPass() + ").");
    forgetNets();
    logf("Wi-Fi forgotten from the web page; restarting.");
    restartAt = millis() + 1000;
  });

  // Firmware upload from a browser (login admin / spottisphone).
  server.on("/update", HTTP_GET, []() {
    if (!server.authenticate(WEB_USER, WEB_PASS)) return server.requestAuthentication();
    server.send(200, "text/html", UPDATE_HTML);
  });
  server.on("/update", HTTP_POST,
    []() {
      if (!server.authenticate(WEB_USER, WEB_PASS)) return server.requestAuthentication();
      const bool ok = !updateRejected && updateError.isEmpty() && !Update.hasError();
      sendText(ok ? 200 : 500, ok ? "Update OK. Restarting; this page reloads in 15 s." : "Update FAILED: " + updateError);
      if (ok) restartAt = millis() + 1000;
    },
    []() {
      HTTPUpload& u = server.upload();
      if (u.status == UPLOAD_FILE_START) {
        updateRejected = false; updateError = "";
        if (!server.authenticate(WEB_USER, WEB_PASS)) { updateRejected = true; updateError = "not logged in"; return; }
        if (runningJob != J_NONE) { updateRejected = true; updateError = "a test is running; stop it first"; return; }
        stopAudio(); coast();
        logf("Web update: receiving %s", u.filename.c_str());
        if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) { updateError = Update.errorString(); updateRejected = true; }
      } else if (u.status == UPLOAD_FILE_WRITE) {
        if (!updateRejected && Update.write(u.buf, u.currentSize) != u.currentSize) { updateError = Update.errorString(); updateRejected = true; Update.abort(); }
      } else if (u.status == UPLOAD_FILE_END) {
        if (updateRejected) return;
        if (Update.end(true)) logf("Web update: %u bytes written OK.", unsigned(u.totalSize));
        else { updateError = Update.errorString(); logf("Web update failed: %s", updateError.c_str()); }
      } else if (u.status == UPLOAD_FILE_ABORTED) {
        Update.abort(); updateRejected = true; updateError = "upload aborted"; logf("Web update aborted.");
      }
    });

  // Setup network: send phones' "captive portal" checks to the Wi-Fi form.
  server.onNotFound([]() {
    if (apUp && server.client().localIP() == WiFi.softAPIP()) { server.sendHeader("Location", "http://192.168.4.1/wifi", true); server.send(302, "text/plain", ""); }
    else sendText(404, "Not found");
  });
}

// ============================================================================================
// Serial commands (carrier_bringup letters kept)
// ============================================================================================
void status() {
  const uint16_t m = readInputs();
  logf("STATUS I2S %s, amp %s, level %u | mic %u mV | hook %s, aux %s, keys %s | %s%s%s | test mode %s",
       audioReady ? "ok" : "FAILED", ampOn() ? "ON" : "muted", level + 1, micMv(), (m & 0x80) ? "lifted" : "resting",
       (m & 0x100) ? "pressed" : "released", (m & 0x7f) ? "pressed" : "idle", netText(),
       net == NET_STA && WiFi.status() == WL_CONNECTED ? ", " : "",
       net == NET_STA && WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString().c_str() : "", testMode ? "on" : "off");
  if (dialOn) logf("  rotary dial: on, last digits %s", dialDigits.length() ? dialDigits.c_str() : "(none yet)");
#if REV_B
  logf("  rev B: 5 V at %u mV | dial off-normal %s | button %s | bell boost %s | bell driver %s", v5Mv(),
       (m & 0x200) ? "off rest" : "at rest", (m & 0x400) ? "pressed" : "released", boostIsOn ? "ON" : "off",
       bellFault() ? "FAULT" : "ok");
#endif
}

void wifiStatus() {
  String known;
  for (int i = 0; i < nNets; ++i) known += (i ? ", " : "") + nets[i].ssid;
  logf("WI-FI %s | saved networks: %s | %lu drops since start-up", netText(), nNets ? known.c_str() : "(none)", (unsigned long)drops);
  if (net == NET_STA && WiFi.status() == WL_CONNECTED)
    logf(household ? "  %s, channel %d, access point %s, IP %s, %d dBm. Household mode: no web page or network upload%s%s"
                   : "  %s, channel %d, access point %s, IP %s, %d dBm, http://%s.local/  (OTA password %s)",
         WiFi.SSID().c_str(), int(WiFi.channel()), WiFi.BSSIDstr().c_str(), WiFi.localIP().toString().c_str(), int(WiFi.RSSI()),
         household ? "" : HOSTNAME, household ? "" : OTA_PASS);
  else if (nNets)
    logf("  offline %s: %s; %u tries; %s", durText((millis() - offlineSince) / 1000).c_str(), CAUSE_TEXT[cause], tries,
         seenRssi ? ("network seen at " + String(seenRssi) + " dBm").c_str() : "network not seen in the last scan");
  if (lastOutage.secs)
    logf("  last outage: %s ago, %s long: %s (%u tries)", durText((millis() - lastOutage.startMs) / 1000).c_str(),
         durText(lastOutage.secs).c_str(), CAUSE_TEXT[lastOutage.cause], lastOutage.tries);
  if (apUp) logf("  setup network %s, password %s, http://192.168.4.1/, %d connected", AP_SSID, setupPass(), WiFi.softAPgetStationNum());
  logf("  mode: %s%s | household setup-network password: %s", household ? "HOUSEHOLD" : "bench",
       trialEndAt ? " (trial)" : "", apPass.length() ? apPass.c_str() : "not made yet");
}

void help() {
  Serial.println();
  Serial.printf("Spottisphone 0%d self-test (%s), built %s, 115200 baud\n", PHONE, REV_B ? "rev B board" : "rev A board", BUILD);
  Serial.println("  h  help                    s  status line          w  Wi-Fi status");
  Serial.println("Earpiece:  t  three beeps    e  30 s earpiece test (two pitches)   c  steady 1 kHz 20 s");
  Serial.println("           z  10 s silence (hiss)   1-4  volume level (start at 1)  m  mute / stop");
  Serial.println("Mic:       v  mic meter 15 s  r  record 3 s, then play back");
  Serial.println("LED:       l  red, green, blue, white");
  Serial.println("Bell:      [  right ding      ]  left ding (wind-up)   p  pattern R-L-R");
  Serial.println("           {L200 50 R30}  exact pulses: left 200 ms, wait 50 ms, right 30 ms");
  Serial.println(REV_B ? "Dial:      d  rotary dial on/off (prints each digit with its pulse timing); button held 2 s = test mode"
                       : "Dial:      d  rotary dial on AUX on/off (prints each digit with its pulse timing)");
  Serial.println("Tests:     a  run all self-tests   k  test mode on/off (bench: hook ignored)");
  Serial.println("           y / n  answer a \"was that OK?\" prompt    x  stop");
  Serial.println("System:    !  forget Wi-Fi and restart into setup mode   q  restart");
  Serial.println("           B  back to bench mode from household mode (restarts)");
  Serial.println("On the phone: lift the handset and dial * # * # for test mode (menu card in README).");
  Serial.println();
}

void serialDuringJob() {
  while (Serial.available()) {
    const char c = Serial.read();
    if (c == 'm' || c == 'M' || c == 'x' || c == 'X') { abortReq = true; stopAudio(); }
    else if (awaitingAnswer && (c == 'y' || c == 'Y')) pushKey('1');
    else if (awaitingAnswer && (c == 'n' || c == 'N')) pushKey('2');
  }
}

void handleSerial() {
  while (Serial.available()) {
    const char c = Serial.read();
    switch (c) {
      case 'h': case 'H': help(); break;
      case 's': case 'S': status(); break;
      case 'w': case 'W': wifiStatus(); break;
      case 't': case 'T': requestJob(J_BEEPS, "serial"); break;
      case 'e': case 'E': requestJob(J_EAR, "serial"); break;
      case 'c': case 'C': requestJob(J_STEADY20, "serial"); break;
      case 'z': case 'Z': requestJob(J_SILENCE, "serial"); break;
      case 'v': case 'V': requestJob(J_METER, "serial"); break;
      case 'r': case 'R': requestJob(J_RECPLAY, "serial"); break;
      case 'l': case 'L': requestJob(J_LEDCYCLE, "serial"); break;
      case '[': requestJob(J_BELL_R, "serial"); break;
      case ']': requestJob(J_BELL_L, "serial"); break;
      case 'p': case 'P': requestJob(J_BELL_RLR, "serial"); break;
      case '{': {  // exact bell pulse sequence, as POST /seq: {L200 50 R30} (13 Nov, for a test rig with no Wi-Fi)
        String q = Serial.readStringUntil('}'); q.trim(); q.toUpperCase();
        if (!bellSequenceOk(q)) logf("Sequence: up to 24 items like {L200 50 R30} (pulses up to 500 ms, waits up to 3000 ms, 6 s in all)");
        else { rawSeq = q; requestJob(J_SEQ, "serial"); }
        break;
      }
      case 'a': case 'A': requestJob(J_ALL, "serial"); break;
      case 'd': case 'D': setDial(!dialOn); break;
      case 'k': case 'K': if (testMode) exitTestMode(true); else enterTestMode(true); break;
      case 'm': case 'M': case 'x': case 'X': stopAudio(); coast(); logf("Amp muted."); break;
      case '!': forgetWifi(); break;
      case 'B':  // household mode back to bench mode (5 Dec): only here, over USB, with the case open
        prefs.remove("household"); prefs.remove("hhTrial");
        logf(household ? "Bench mode from the next start: the web page and network upload come back. Restarting." : "Already in bench mode. Restarting.");
        restartAt = millis() + 300;
        break;
      case 'q': case 'Q': logf("Restarting."); restartAt = millis() + 200; break;
      case '1': case '2': case '3': case '4':
        level = c - '1'; prefs.putUChar("level", level);
        logf("Level %u (tone peak %d of 32767).", level + 1, PEAKS[level]);
        break;
      default: break;
    }
  }
}

// ============================================================================================
// service(): called from loop() and from inside every long test.
// ============================================================================================
bool inService = false;
void service() {
  if (inService) return;  // never re-enter (e.g. from a web handler)
  inService = true;
  pollInputs();
  ledTick();  // flash patterns keep going during jobs (ringtones, calls)
  if (runningJob != J_NONE) serialDuringJob();
  if (servicesUp) server.handleClient();
  if (otaUp) ArduinoOTA.handle();
  if (apUp) dns.processNextRequest();
  inService = false;
}

void setup() {
  // Outputs safe first: bell coasting (never fires at boot), amp muted, LED off.
  digitalWrite(BELL_IN1, LOW); digitalWrite(BELL_IN2, LOW);
  pinMode(BELL_IN1, OUTPUT); pinMode(BELL_IN2, OUTPUT);
#if REV_B
  digitalWrite(BOOST_EN, LOW); pinMode(BOOST_EN, OUTPUT);  // bell boost off (it also has a 100k pull-down)
  pinMode(BELL_FAULT, INPUT_PULLUP);                       // 10k pull-up on the board as well
#endif
  digitalWrite(AMP_SD, LOW); pinMode(AMP_SD, OUTPUT);
  for (uint8_t p : {LED_R, LED_G, LED_B}) { digitalWrite(p, LOW); pinMode(p, OUTPUT); ledcAttach(p, LED_PWM_HZ, 8); ledcWrite(p, 0); }
#if REV_B
  for (uint8_t p : {HOOK_PIN, AUX_PIN, OFFNORMAL_PIN, BUTTON_PIN}) pinMode(p, INPUT_PULLUP);  // 10k pull-ups + RC on the board
  pinMode(BOOT_BTN, INPUT_PULLUP);                                           // BOOT: 10k pull-up on the board, no RC
#else
  for (uint8_t p : KEY_PIN) pinMode(p, INPUT_PULLUP);
  pinMode(HOOK_PIN, INPUT_PULLUP);
  pinMode(AUX_PIN, INPUT_PULLUP);
#endif
  analogReadResolution(12);
  analogSetPinAttenuation(MIC_PIN, ADC_11db);
#if REV_B
  analogSetPinAttenuation(V5_PIN, ADC_11db);
#endif

  Serial.begin(115200);
  delay(300);
  help();
  logf("Booted: %s, reset reason: %s, PSRAM %s", BUILD, resetText(), psramFound() ? "found" : "NOT found");
  logf("Firmware: %s", FW_MARK);

  prefs.begin("spotti", false);
  fwBootCheck();
  fsReady = FFat.begin(false) || (logf("Message storage: formatting the FAT partition (first time only)..."), FFat.begin(true));
  if (fsReady) {
    loadMsgs();
    logf("Messages: %u stored, %d new, %lu KB free.", unsigned(msgs.size()), newMsgCount(),
         (unsigned long)((FFat.totalBytes() - FFat.usedBytes()) / 1024));
  } else logf("Message storage FAILED to mount: messages can't be received.");
  level = min<uint8_t>(prefs.getUChar("level", 0), 3);
  dialOn = prefs.getBool("dial", REV_B);  // rev B phones have a rotary dial and no keypad
  dialQ = xQueueCreate(8, sizeof(DialEvent));
  if (!dialQ || xTaskCreatePinnedToCore(dialTask, "dial", 2048, nullptr, 3, nullptr, 1) != pdPASS) logf("Dial task failed to start.");
  else if (dialOn) logf("Rotary dial: ON ('d' turns it off).");
  // Phone profile and family list (5 Nov). The old "bell" timings key is no longer used.
  if (prefs.getBytesLength("caps") == sizeof caps) {
    PhoneCaps c; prefs.getBytes("caps", &c, sizeof c);
    if (c.version == PHONE01_CAPS.version) caps = c;
  }
  if (prefs.getBytesLength("senders") == sizeof senders) prefs.getBytes("senders", senders, sizeof senders);
  me = prefs.getChar("me", DEFAULT_ME);
  quietStart = min<uint8_t>(prefs.getUChar("qStart", 22), 23); quietEnd = min<uint8_t>(prefs.getUChar("qEnd", 7), 23);
  household = prefs.getBool("household", false);
  apPass = prefs.getString("apPass", "");
  if (const uint16_t trial = prefs.getUShort("hhTrial", 0)) {  // a trial lasts this start only
    prefs.remove("hhTrial");
    household = true;
    trialEndAt = millis() + trial * 60000UL;
    logf("Household mode: trial for %u min, then back to bench mode.", unsigned(trial));
  } else if (household) logf("Household mode: no web page, network upload or mDNS on the home Wi-Fi (serial B for bench mode).");
  loadServer();
  if (prefs.isKey("bell")) prefs.remove("bell");
  for (int i = 0; i < N_RESULTS; ++i) { char key[8]; snprintf(key, sizeof key, "res%d", i); resultText[i] = prefs.getString(key, ""); }
  runAllText = prefs.getString("runall", "");

  audio.setPins(AMP_BCLK, AMP_LRC, AMP_DIN, -1, -1);
  audioReady = audio.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO); slowI2sEdges();
  if (audioReady) {
    ring = xStreamBufferCreate(RING_BYTES, 4);
    audioReady = ring && xTaskCreatePinnedToCore(audioTask, "audio", 4096, nullptr, 5, nullptr, 1) == pdPASS;
  }
  if (!audioReady) logf("I2S failed to start.");

  WiFi.persistent(false);                     // credentials live in our own Preferences only
  WiFi.setAutoReconnect(false);               // netTick retries for ever; the core's own reconnect gives up on some failures
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);  // a blind join picks the strongest access point, not the first found
  WiFi.setHostname(HOSTNAME);                 // the name the router's device list shows
  netEvents();
  loadNets();
  WiFi.mode(WIFI_STA);
  ukChannels();
  offlineSince = millis();
  if (!nNets) { net = NET_AP; openSetupNetwork("no Wi-Fi saved"); }
  else { net = NET_CONNECTING; logf("Wi-Fi: %d saved network%s, newest \"%s\"; joining.", nNets, nNets == 1 ? "" : "s", nets[0].ssid.c_str()); }
  status();
}

void loop() {
  service();
  if (runningJob == J_NONE) handleSerial();
  handleMenuKeys();
  runPending();
  testModeTick();
  netTick();
  ledTick();
  bellTick();
  relayTick();
  fwTick();
  static uint32_t lastExpiry = 0;
  if (fsReady && runningJob == J_NONE && pendingJob == J_NONE && (lastExpiry == 0 || millis() - lastExpiry > 600000) && clockSet()) {
    lastExpiry = millis() | 1;
    expireMsgs();
  }
  if (trialEndAt && !restartAt && int32_t(millis() - trialEndAt) >= 0 && runningJob == J_NONE && pendingJob == J_NONE &&
      !hookLifted() && !testMode && !liftPending) {
    logf("Household-mode trial over: restarting in bench mode.");
    restartAt = millis() + 200;
  }
  if (restartAt && int32_t(millis() - restartAt) >= 0) { stopAudio(); coast(); delay(100); ESP.restart(); }
  delay(2);
}
