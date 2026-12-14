#!/usr/bin/env python3
"""Make the phone's spoken prompts and upload them to the phone (bench mode, on your Wi-Fi).

The prompts are not included in the repository (voice licences): make your own. This script reads the
prompt list (with your family's names) from the phone, then for each prompt either speaks the text with
macOS `say`, or takes your own recording of it from a folder (--from DIR, a file named <key>.wav, .m4a,
.mp3 or .aiff). It converts each to 16 kHz mono in the telephone band (250-3600 Hz), trims silence,
normalises the peak to 0.7, saves a copy in prompts/<voice or folder name>/ (git-ignored) and uploads it.
Any prompt can also be replaced on the phone's web page. Needs curl and ffmpeg; `say` only without --from.

usage: make_prompts.py PHONE [--voice Daniel] [--from DIR] [--only key,key] [--missing] [--list]
  PHONE      the phone's address, e.g. spottisphone-01.local
  --list     print each prompt's key and text (a script to record from), and upload nothing
"""
import json, os, subprocess, sys, tempfile, urllib.parse

phone, voice, src, only, missing, listing = None, "Daniel", None, None, False, False
args = sys.argv[1:]
while args:
    a = args.pop(0)
    if a == "--voice": voice = args.pop(0)
    elif a == "--from": src = os.path.abspath(os.path.expanduser(args.pop(0)))
    elif a == "--only": only = set(args.pop(0).split(","))
    elif a == "--missing": missing = True
    elif a == "--list": listing = True
    elif a in ("-h", "--help"): raise SystemExit(__doc__)
    else: phone = a if a.startswith("http") else "http://" + a
if not phone: raise SystemExit(__doc__)

here = os.path.dirname(os.path.abspath(__file__))
out = os.path.join(here, "..", "prompts", os.path.basename(src) if src else "say-" + voice.lower())

def curl(*a):
    r = subprocess.run(["curl", "-s", "-m", "30", *a], capture_output=True, text=True)
    if r.returncode: raise SystemExit(f"curl failed ({r.returncode}): {' '.join(a)}")
    return r.stdout

prompts = json.loads(curl(phone + "/prompts"))["prompts"]
if listing:
    for p in prompts: print(f"{p['key']:14s} {p['text']}")
    raise SystemExit(0)
os.makedirs(out, exist_ok=True)

def recording(key):
    for ext in (".wav", ".m4a", ".mp3", ".aiff", ".caf"):
        f = os.path.join(src, key + ext)
        if os.path.exists(f): return f
    return None

with tempfile.TemporaryDirectory() as tmp:
    for p in prompts:
        key, text = p["key"], p["text"]
        if only and key not in only: continue
        if missing and p["have"]: continue
        aiff, wav = os.path.join(tmp, key + ".aiff"), os.path.join(out, key + ".wav")
        if src:
            aiff = recording(key)
            if not aiff: print(f"{key:14s} no recording in {src}: skipped"); continue
        else:
            subprocess.run(["say", "-v", voice, "-r", "165", "-o", aiff, text], check=True)
        # telephone band, trim silence at both ends, 16 kHz mono, peak 0.7 (-3.1 dBFS)
        flt = ("highpass=f=250,lowpass=f=3600,"
               "silenceremove=start_periods=1:start_threshold=-50dB,areverse,"
               "silenceremove=start_periods=1:start_threshold=-50dB,areverse,"
               "apad=pad_dur=0.05")
        subprocess.run(["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-i", aiff, "-af", flt,
                        "-ac", "1", "-ar", "16000", "-c:a", "pcm_s16le", os.path.join(tmp, "a.wav")], check=True)
        vol = subprocess.run(["ffmpeg", "-hide_banner", "-i", os.path.join(tmp, "a.wav"), "-af", "volumedetect", "-f", "null", "-"],
                             capture_output=True, text=True).stderr
        peak = float(vol.split("max_volume:")[1].split("dB")[0])
        subprocess.run(["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-i", os.path.join(tmp, "a.wav"),
                        "-af", f"volume={-3.1 - peak:.2f}dB", "-ac", "1", "-ar", "16000", "-c:a", "pcm_s16le",
                        "-map_metadata", "-1", "-fflags", "+bitexact", "-flags:a", "+bitexact", wav], check=True)
        res = curl("-X", "POST", "-F", f"audio=@{wav};type=audio/wav", phone + "/prompt?key=" + urllib.parse.quote(key))
        print(f"{key:14s} {text!r:62s} {res}")
