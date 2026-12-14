#!/usr/bin/env python3
"""Sign Spottisphone firmware builds and offer them to the phones through the relay.

See docs/remote-updates.md. Usage:

  fw_release.py keygen                  make your signing key pair (once) and print the public key for config.h
  fw_release.py publish BIN [BIN ...] [--offer] [--key PATH]
      For each build (the spottisphone.ino.bin that arduino-cli makes), read its target and version from
      the SPOTTISPHONE-FW mark inside the file, sign it with your private key, check the signature against
      the public key in config.h (as a phone would), and upload the .bin and its signed .json to the relay's
      firmware folder. With --offer, also offer each one to its phone. --key signs with another key (only for
      testing that the phones refuse it).
  fw_release.py offer P2=3 [P3=3 ...]   offer version 3 to the phone running target P2
  fw_release.py withdraw P2 [P3 ...]    stop offering anything to those phones
  fw_release.py show                    the offers, and the builds on the server

Settings: ~/.spottisphone/release.json (or the file named by SPOT_RELEASE_CONFIG), for example
  {"ssh_host": "root@203.0.113.10", "ssh_key": "~/.ssh/id_ed25519", "fw_dir": "/opt/spottisphone/data/firmware"}
ssh_host is how you reach the relay's server over SSH (it needs to write fw_dir as the relay's user);
fw_dir is the relay's data folder plus /firmware.

The private key stays on this computer (~/.spottisphone/fw-signing-key.pem: keep a copy somewhere safe, such
as a password manager; never put it on the server). A phone installs a build only if the signature checks
against the public key in its firmware (FW_SIGNING_PUBKEY in config.h), the target is its own and the version
is higher than its own.
"""
import hashlib, json, os, re, subprocess, sys, tempfile

KEY = os.path.expanduser("~/.spottisphone/fw-signing-key.pem")
HERE = os.path.dirname(os.path.abspath(__file__))
CONFIG_H = os.path.join(HERE, "..", "config.h")
SETTINGS = os.path.expanduser(os.environ.get("SPOT_RELEASE_CONFIG", "~/.spottisphone/release.json"))
CFG = {}
SSH, HOST, FWDIR, USER = [], "", "", "spottisphone"


def load_settings():
    global CFG, SSH, HOST, FWDIR, USER
    try:
        CFG = json.load(open(SETTINGS))
    except FileNotFoundError:
        raise SystemExit(f"no settings: make {SETTINGS} (see --help)")
    HOST, FWDIR = CFG["ssh_host"], CFG.get("fw_dir", "/opt/spottisphone/data/firmware")
    USER = CFG.get("service_user", "spottisphone")
    SSH = ["-o", "ConnectTimeout=10"] + (["-i", os.path.expanduser(CFG["ssh_key"]), "-o", "IdentitiesOnly=yes"] if CFG.get("ssh_key") else [])


def public_key_pem():
    """The public key the phones check against: FW_SIGNING_PUBKEY in config.h, else the one made from KEY."""
    try:
        m = re.search(r"FW_SIGNING_PUBKEY\[\]\s*=\s*R\"PEM\((.*?)\)PEM\"", open(CONFIG_H).read(), re.S)
        if m and "BEGIN PUBLIC KEY" in m.group(1):
            return m.group(1).strip() + "\n", "config.h"
    except FileNotFoundError:
        pass
    return run(["openssl", "pkey", "-in", KEY, "-pubout"]).decode(), "your private key (no config.h with a key here)"


def keygen():
    if os.path.exists(KEY):
        raise SystemExit(f"{KEY} already exists: not replacing it (phones only accept builds signed with it)")
    os.makedirs(os.path.dirname(KEY), mode=0o700, exist_ok=True)
    run(["openssl", "ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", KEY])
    os.chmod(KEY, 0o600)
    pub = run(["openssl", "pkey", "-in", KEY, "-pubout"]).decode().strip()
    print(f"Made {KEY}. Keep a copy somewhere safe: without it you can't update your phones remotely.")
    print("Put this in config.h:\n")
    print(f'constexpr char FW_SIGNING_PUBKEY[] = R"PEM(\n{pub}\n)PEM";')
MARK = re.compile(rb"SPOTTISPHONE-FW target=(P[1-9]) version=(\d+);")


def run(cmd, data=None):
    r = subprocess.run(cmd, input=data, capture_output=True)
    if r.returncode:
        raise SystemExit(f"failed: {' '.join(cmd[:3])}...: {r.stderr.decode(errors='replace').strip()}")
    return r.stdout


def ssh(script, data=None):
    return run(["ssh", *SSH, HOST, script], data)


def read_offers():
    return json.loads(ssh(f"cat {FWDIR}/offers.json 2>/dev/null || echo '{{}}'") or b"{}")


def write_offers(offers):
    body = (json.dumps(offers, indent=1, sort_keys=True) + "\n").encode()
    ssh(f"mkdir -p {FWDIR} && cat > {FWDIR}/offers.tmp && install -o {USER} -g {USER} -m 644 "
        f"{FWDIR}/offers.tmp {FWDIR}/offers.json && rm {FWDIR}/offers.tmp", body)
    print("offers now:", offers or "none")


def describe(path, key):
    data = open(path, "rb").read()
    marks = set(MARK.findall(data))
    if len(marks) != 1:
        raise SystemExit(f"{path}: expected one SPOTTISPHONE-FW mark, found {len(marks)}")
    target, version = (m.decode() for m in marks.pop())
    sha = hashlib.sha256(data).hexdigest()
    msg = f"spottisphone-fw {target} {version} {len(data)} {sha}".encode()
    with tempfile.TemporaryDirectory() as tmp:
        sig_path = os.path.join(tmp, "sig")
        run(["openssl", "dgst", "-sha256", "-sign", key, "-out", sig_path], msg)
        if key == KEY:  # check it as a phone would
            pem, where = public_key_pem()
            pub_path = os.path.join(tmp, "pub.pem")
            open(pub_path, "w").write(pem)
            r = subprocess.run(["openssl", "dgst", "-sha256", "-verify", pub_path, "-signature", sig_path], input=msg, capture_output=True)
            if r.returncode:
                raise SystemExit(f"the signature doesn't check against the public key in {where}: the phones would refuse it")
        sig = open(sig_path, "rb").read().hex()
    return data, {"target": target, "version": int(version), "size": len(data), "sha256": sha, "sig": sig}


def publish(paths, offer, key):
    offers = read_offers() if offer else None
    for path in paths:
        data, d = describe(path, key)
        name = f"{d['target']}-{d['version']}"
        with tempfile.TemporaryDirectory() as tmp:
            b, j = os.path.join(tmp, name + ".bin"), os.path.join(tmp, name + ".json")
            open(b, "wb").write(data)
            open(j, "w").write(json.dumps(d) + "\n")
            ssh(f"mkdir -p {FWDIR} && chown {USER}:{USER} {FWDIR} && chmod 755 {FWDIR}")
            run(["scp", "-q", *SSH, b, j, f"{HOST}:{FWDIR}/"])
            ssh(f"cd {FWDIR} && chown {USER}:{USER} {name}.bin {name}.json && chmod 644 {name}.bin {name}.json")
        print(f"uploaded {name}: {d['size']} bytes, sha256 {d['sha256'][:16]}..., signed{'' if key == KEY else ' with a TEST key'}")
        if offer:
            offers[d["target"]] = d["version"]
    if offer:
        write_offers(offers)


def main(a):
    if not a or a[0] in ("-h", "--help"):
        print(__doc__)
        return
    cmd, rest = a[0], a[1:]
    if cmd == "keygen":
        return keygen()
    load_settings()
    if cmd == "publish":
        key = KEY
        if "--key" in rest:
            i = rest.index("--key"); key = os.path.expanduser(rest[i + 1]); del rest[i:i + 2]
        offer = "--offer" in rest
        paths = [p for p in rest if p != "--offer"]
        if not paths:
            raise SystemExit("publish: which .bin files?")
        publish(paths, offer, key)
    elif cmd == "offer":
        offers = read_offers()
        for x in rest:
            t, v = x.split("=")
            if not re.fullmatch(r"P[1-9]", t) or not v.isdigit():
                raise SystemExit(f"offer: expected like P2=3, got {x}")
            have = ssh(f"test -f {FWDIR}/{t}-{v}.json && echo yes || echo no").strip()
            if have != b"yes":
                raise SystemExit(f"offer: {t}-{v} isn't on the server; publish it first")
            offers[t] = int(v)
        write_offers(offers)
    elif cmd == "withdraw":
        offers = read_offers()
        for t in rest:
            offers.pop(t, None)
        write_offers(offers)
    elif cmd == "show":
        print("offers:", read_offers() or "none")
        print(ssh(f"ls -l {FWDIR} 2>/dev/null || echo '(no firmware folder yet)'").decode())
    else:
        raise SystemExit(f"unknown command {cmd}; see --help")


if __name__ == "__main__":
    main(sys.argv[1:])
