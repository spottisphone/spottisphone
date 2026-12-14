# Remote updates

Once a phone is in someone else's home, in household mode, there are two ways to change its firmware: a visit with a USB cable, or a **signed update through the relay**. This page explains the second: why it's safe, how to set it up, and how to send one.

Most changes never need new firmware. The poll interval, quiet hours, how far back messages are offered, the households on the relay, and the relay program itself all change on the server without touching a phone. Keep firmware updates for bugs and for things only the phone can do.

## Why signed updates

A phone in household mode opens nothing on the household's network, so nobody there can push firmware to it. Instead, the phone fetches an update from the relay it already talks to, over the same HTTPS link, and installs it only if:

- it carries a valid **ECDSA P-256 signature** from your private key, checked against the public key built into the phone's current firmware;
- it's built for **that phone** (its target, `P1` to `P9`, from its phone number);
- its **version is higher** than the one running, so nobody can roll a phone back to an older build with known faults.

The private key never goes on the server. So someone who broke into the relay, or took over your domain, could offer a phone any file they liked, and the phone would refuse it. The worst they could do is withhold updates.

## How it works

```
Your computer                     Relay (relay.example.org)           A phone in a household
-------------                     -------------------------           ----------------------
build one .bin per phone
sign with the private key  ─────► store the .bin and its signed
(the key stays here)              description; offers.json says
                                  which version each target gets
                                                          ◄────────── check-in, every 30 s
                                  reply includes "firmware":
                                  {target, version, size,
                                   sha256, sig}            ─────────►
                                                                      checks: my target? newer?
                                                                      not tried before? signature?
                                                          ◄────────── when idle: fetch the .bin
                                                                      (signed request, HTTPS)
                                                                      hash it while writing the
                                                                      spare slot; restart into it
                                                          ◄────────── first good check-in: confirmed
                                                                      (no good check-in: back to the
                                                                      previous version by itself)
```

Each phone has two 3 MB firmware slots, so the running version stays in place while the new one is written. Messages, Wi-Fi details and settings are stored separately and survive an update.

## The key pair

Make it once, before you build the firmware that goes out. A phone can only learn to accept remote updates from firmware it already has: a phone that leaves without your public key can only ever be updated by USB.

```bash
cd firmware/spottisphone
python3 tools/fw_release.py keygen
```

This writes the private key to `~/.spottisphone/fw-signing-key.pem` (readable by you only; it won't overwrite an existing key) and prints the public key in the form `config.h` wants:

```c
constexpr char FW_SIGNING_PUBKEY[] = R"PEM(
-----BEGIN PUBLIC KEY-----
...
-----END PUBLIC KEY-----
)PEM";
```

Paste that into your `config.h` in place of the empty `FW_SIGNING_PUBKEY`, then build and flash every phone with it. A build with an empty `FW_SIGNING_PUBKEY` refuses every remote update.

The same by hand, if you prefer:

```bash
mkdir -p -m 700 ~/.spottisphone
openssl ecparam -name prime256v1 -genkey -noout -out ~/.spottisphone/fw-signing-key.pem
chmod 600 ~/.spottisphone/fw-signing-key.pem
openssl pkey -in ~/.spottisphone/fw-signing-key.pem -pubout
```

**Keep the private key safe, and keep a copy.**

- **Lost key:** no phone can ever be updated remotely again. Each one needs a visit with a USB cable and a build with a new public key.
- **Leaked key:** someone with it, who could also make the phones fetch from them (by controlling your relay or your domain), could install their own firmware. Make a new pair, build with the new public key, and send that as an update signed with the old key while you still can.
- Keep a backup somewhere offline, such as a password manager. Never put it on the relay, in a repository, or in a chat.

## The release tool

`firmware/spottisphone/tools/fw_release.py` signs builds on your computer and manages them on the relay over SSH. It needs `python3`, `openssl`, `ssh` and `scp`.

**Settings** live in `~/.spottisphone/release.json` (or the file named by `SPOT_RELEASE_CONFIG`):

```json
{
  "ssh_host": "root@relay.example.org",
  "ssh_key": "~/.ssh/id_ed25519",
  "fw_dir": "/opt/spottisphone/data/firmware"
}
```

| Setting | Meaning |
|---|---|
| `ssh_host` | How you reach the relay's server over SSH. The account must be able to write `fw_dir` and give files to the relay's user, which in practice means root |
| `ssh_key` | Optional: the SSH key to use |
| `fw_dir` | The relay's data folder plus `/firmware` (default `/opt/spottisphone/data/firmware`) |
| `service_user` | Optional: the relay's user, if not `spottisphone` |

The signing key is always `~/.spottisphone/fw-signing-key.pem`.

**Commands:**

| Command | Does |
|---|---|
| `fw_release.py keygen` | Makes the key pair (once) and prints the public key for `config.h` |
| `fw_release.py publish BIN [BIN ...] [--offer]` | For each build: reads its target and version from the mark inside the file, signs it, checks the signature against the public key in your `config.h` (as a phone would), and uploads the `.bin` and its signed `.json` to the relay. With `--offer`, also offers each one |
| `fw_release.py offer P2=8 [P3=8 ...]` | Offers version 8 to the phone running target P2. The build must already be on the relay |
| `fw_release.py withdraw P2 [P3 ...]` | Stops offering anything to those targets |
| `fw_release.py show` | Lists the offers and the builds on the relay |

`publish --key PATH` signs with a different key. Use it only to test that phones refuse a wrong signature.

On the relay, the tool keeps each build as `firmware/<target>-<version>.bin` with its signed description `<target>-<version>.json`, and the offers in `firmware/offers.json`, such as `{"P2": 8, "P3": 8}`. The relay offers a version to a phone only while the phone reports a lower one. The status page lists what's on offer.

## Versions and targets

- **`FW_VERSION`**, near the top of `spottisphone.ino`, is a whole number. Raise it for every build you send out. A phone installs only a higher version than its own.
- **The target** is `P` plus the phone number (`-DPHONE=3` gives `P3`). The phone number is compiled in, so there's one build per phone, and a build for one phone can never install on another.
- Every build carries a mark, `SPOTTISPHONE-FW target=P3 version=8;`, which the release tool reads. The boot log shows it, and the relay's status page shows each phone's version (`v8 ...`, with `household` after it in household mode).

## Sending an update

1. **Change the code and raise `FW_VERSION`.**
2. **Build one file per phone,** each into its own folder, as in [the firmware README](../firmware/spottisphone/README.md#3-compile):

   ```bash
   cd firmware/spottisphone
   for n in 1 2 3; do
     arduino-cli compile -b "esp32:esp32:esp32s3:USBMode=hwcdc,CDCOnBoot=cdc,FlashSize=16M,PSRAM=opi,PartitionScheme=app3M_fat9M_16MB" \
       --build-property "compiler.cpp.extra_flags=-DPHONE=$n" --output-dir "build/P$n" .
   done
   ```

3. **Try it on a phone on your bench first,** by USB or the bench `/update` page, and let it confirm (below).
4. **Publish it, and offer it to one household phone first:**

   ```bash
   python3 tools/fw_release.py publish build/P2/spottisphone.ino.bin --offer
   ```

5. **Watch the status page.** At its next idle check-in the phone downloads the build, restarts, and checks in on the new version. Its firmware column changes to the new `vN` once it has confirmed. If it goes back to the old version instead, the debug view and the relay log show what happened (see [debugging.md](debugging.md)).
6. **Then the rest:** `publish` their builds with `--offer`, or `offer P1=8 P3=8` if they're already uploaded.
7. **Withdraw** an offer that's no longer needed with `withdraw`. Phones already on that version ignore it anyway.

## What the phone does with an offer

1. At a check-in, it notes an offer for its own target with a higher version, unless that version has failed on it before.
2. When it's idle (handset down, nothing playing, nothing waiting to send) and not already trying a new version, it checks the signature first. A wrong signature costs no download, and that version is never tried again.
3. It downloads the file with a signed request, writing it to the spare slot and hashing it as it goes. If the size or the hash doesn't match the signed description, or the image isn't valid, it throws the download away.
4. If the download is interrupted, or someone lifts the handset, it tries again 10 minutes later.
5. It restarts into the new version, **on trial**.

### Trial and rollback

A new version is on trial until its **first good check-in** with the relay (or after 2 minutes running, on a phone with no relay set). Until then, the phone goes back to the previous version by itself if:

| What happens | Result |
|---|---|
| It crashes or restarts during the trial (a power cut counts) | The bootloader starts the previous version, which marks the new one bad |
| It's online for 15 minutes without a good check-in | Back to the previous version, new one marked bad |
| It never joins Wi-Fi, though a saved network is in range, for 30 minutes | Back, marked bad (likely the build's fault) |
| It never even sees a saved network, for 3 hours | Back, **not** marked bad (the router may just be off), so the relay's offer installs it again later |

A version marked bad is never installed again on that phone: fix the problem and send a higher version. The phone's log says what happened, and the relay's status page shows it back on the previous version.

**After a bench update over the network** (the `/update` page, or Arduino network upload) the new build is on trial too. A USB serial flash isn't: it writes the app directly, and the log says `state -1, flashed directly`. Let it check in once (`Firmware vN confirmed` in its log) before restarting it or switching it to household mode, or it goes back to the previous version.

### Test switches

Build flags for testing the rollback on the bench. Never use them in a build you send out.

| Flag | Effect |
|---|---|
| `-DFW_TEST_NO_CONFIRM` | Never confirms, and gives up after 1 minute online |
| `-DFW_TEST_RESTART_ON_TRIAL` | Restarts once, 20 s into its trial, as a crash would |
| `-DFW_TEST_NEVER_ONLINE` | Shortens the never-joined rollbacks to 2 and 4 minutes |

Test the whole path once on the bench before any phone leaves: a good update installs and confirms; a build signed with another key (`publish --key`) is refused before any download; a `-DFW_TEST_NO_CONFIRM` build goes back by itself; and a phone switched off for a while picks the offer up when it's back.

## What not to do

- **Don't open a port on a household's router** to reach a phone, and don't leave a phone in bench mode to keep the `/update` page.
- **Don't add remote-access tools** (VPNs, remote desktops, a small computer) to a household's network to reach a phone. Each one is a new way into their network.
- **Don't send one update to every phone at once.** One phone first, then the rest.
- **Don't ask a household to run update tools.** If an update can't be done remotely, swap the phone at the next visit or post a spare.

## A change that will be needed: certificates

The phones trust Let's Encrypt's two root certificates, ISRG Root X1 (valid to 2035) and X2 (to 2040), and nothing else. If Let's Encrypt changes its roots, or once X1 expires, the phones need firmware that trusts the new ones, or your own long-lived certificate authority. That's the kind of change the signed update path is for: send it well before the old root stops being used. See [security.md](security.md).
