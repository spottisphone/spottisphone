# Household setup

Two parts. **Part 1** is for the household: print it, send it, or read it to them over the phone. **Part 2** is your checklist before a phone leaves your bench.

---

## Part 1: for the household

### What's in the box

- The phone, with its card. The card shows the phone's **setup network** (for example `Spottisphone-03`) and its **setup password**.
- A USB-C power plug for the phone's cord.

### 1. Plug it in

Put the phone near a socket, somewhere your mobile gets good Wi-Fi. Plug in the USB-C cable. There's no switch.

### 2. Connect it to your Wi-Fi (once, about 2 minutes)

If your Wi-Fi details were put in before the phone arrived, it joins by itself: skip to step 3.

1. **Wait for the light to pulse blue** (straight away on a phone with no Wi-Fi saved). If it blinks amber instead, it already has Wi-Fi details that don't work here; wait 2 minutes and carry on.
2. On your mobile, open **Settings → Wi-Fi** and join the network named on the card (for example `Spottisphone-03`). Type the setup password from the card.
3. A page opens by itself. If it doesn't, open your web browser and go to **192.168.4.1**.
4. Pick your home Wi-Fi from the list and type its password. If your router shows two names, such as `Smith` and `Smith-5G`, pick the one **without** "5G".
5. Press **Connect**. The phone tries the details and the page says whether they worked. If not, it says why: check the password and try again. Nothing is saved until it works.
6. Once it says it's connected, your mobile goes back to your own Wi-Fi. The phone's setup network closes by itself.

### 3. Check it works

- **The light goes out** (or shows a colour, if there are messages waiting).
- **Lift the handset.** A steady dial tone means the phone is connected. A beeping on-off tone means it isn't yet.
- **Dial 0 and say hello** to everyone, then hang up to send.

### Using it

- **Lift the handset** to hear new messages. Each one says who it's from.
- **Dial 1** for the latest message, **2 to 9** for older ones.
- **Dial 0** to record a message for everyone (up to 2 minutes). **Hang up to send.** Dial 0 again while recording to start over.
- **The bell** rings a short pattern when a message arrives, a different pattern for each sender. It stays quiet at night.
- **The light** shows the colour of whoever left a new message.
- It can't make phone calls, including to 999.

### What the light means

| Light | Meaning |
|---|---|
| Off | All good, nothing new |
| A colour, flashing its own way | A new message. Each sender has their own colour |
| Amber (orange), 1 s on, 1 s off | Not connected. It keeps trying by itself. Messages you record wait on the phone and go once it's back |
| Blue, pulsing | Waiting for Wi-Fi details: do step 2 |
| Red, steady | Something's wrong inside: tell whoever gave you the phone |

### Good to know

- **Nothing to change on your router.** The phone only makes outgoing connections to one server, over an encrypted connection. Nothing on the internet can connect to it, and it opens nothing on your network.
- **A guest network is fine,** if your router has one. The phone needs only the internet, nothing else in your home.
- **After a power cut, or if the router restarts,** do nothing. The phone keeps trying and reconnects by itself, though a slow router can take a few minutes.
- **New router, or a new Wi-Fi password?** A new router with the same name and password needs nothing. Otherwise, after about 10 minutes without a connection the phone opens its setup network again by itself (the light keeps blinking amber): do step 2 again.
- **Amber for a long time, and your internet works?** Unplug the phone for 10 seconds and plug it back in. Nothing is lost.
- **Something not right?** Tell whoever looks after the phones what the light is doing and what you hear when you lift the handset. They can see from their end when the phone last checked in.

---

## Part 2: your checklist before a phone leaves

Household mode turns off the phone's web page and network upload, so everything that needs them comes first. Switch to household mode **last of all**.

1. **The right firmware:** a build with household mode and signed updates, with your own public key in `config.h` (`FW_SIGNING_PUBKEY`) and bench passwords changed from the defaults. See [remote-updates.md](remote-updates.md).
2. **Let the build confirm itself.** After a bench update over the network (`/update` or Arduino network upload), the new build is on trial until its first good check-in with the relay. Wait for `Firmware vN confirmed` in its log (web page or serial) before restarting it or switching modes, or it goes back to the previous version.
3. **On the relay,** with its own key, and checking in on the status page ([adding-a-phone.md](adding-a-phone.md)).
4. **The family list** with the real household names, the phone's own slot (`me`), and the name clips and other prompts recorded ([adding-a-phone.md](adding-a-phone.md), steps 5 to 7).
5. **Quiet hours** set as you want them in the relay's config (`quiet_start`, `quiet_end`). Easy to leave off after testing.
6. **A message each way,** if the network isn't live yet. Once households have phones, a test message rings in every home and stays on the relay: test before the first delivery, or warn the others, or let the household's own hello on the day be the test.
7. **Switch to household mode** (below), and note the setup password it gives you.
8. **Write the card** (below), and keep a copy of the setup password somewhere safe, such as your password manager.
9. **Pack** the phone with its USB-C power plug.

### Household mode

| | Bench mode (how a phone starts) | Household mode |
|---|---|---|
| On the home Wi-Fi | test web page, `/update` page, Arduino network upload, `.local` name (mDNS) | **nothing listening at all** |
| Setup network password | the bench one from `config.h` | **the phone's own**: 12 random characters (`xxxx-xxxx-xxxx`), made once and kept, for its card |
| Setup network offers | the whole test page | **only the Wi-Fi form**, only to devices on the setup network. It closes as soon as the phone is back on its Wi-Fi (a minute later if the details came from its page, so the page can say they worked) |
| Relay | `http://` or `https://` | **`https://` only** (the request signature doesn't cover the audio, so plain HTTP isn't safe) |
| Firmware updates | USB, network upload, `/update` | **USB, or a signed update from the relay** |
| On the relay's status page | firmware version and build | the same, followed by `household` |

The call flow, the relay link, the light, the bell and the handset test mode work the same in both.

**Switching** (bench mode, with the bench login):

```bash
curl -u admin -X POST http://spottisphone-03.local/household
```

The reply gives the setup password for the card, then the phone restarts in household mode. **The only way back to bench mode** is the serial command `B` (capital) over the board's USB port, which means opening the case.

Options:

- **`trial=N`** (1 to 60 minutes) tries household mode: the phone runs in it until its first idle moment after N minutes, then restarts in bench mode by itself. A restart before then also ends the trial. Use it to test a closed phone without opening it to send `B`.
- **`ssid` and `pass`** save the household's Wi-Fi in the same step, in place of every network the phone knows (so your own Wi-Fi doesn't travel with it). Not with `trial`. Get the details from the household privately, and type the password in your own terminal so it isn't shown or kept in your shell history. In zsh:

  ```bash
  read -s "P?Household Wi-Fi password: "; curl -u admin -X POST http://spottisphone-03.local/household \
    --data-urlencode 'ssid=TheirNetwork' --data-urlencode "pass=$P"; unset P
  ```

  In bash, use `read -s -p "Household Wi-Fi password: " P` instead. At your house the phone can't find that network, so it blinks amber, keeps trying, and opens its setup network after 2 minutes. That's expected: unplug it and pack it. At the household it joins by itself. If the details were wrong, the household follows Part 1, step 2.

After switching, check from your computer that nothing answers on the phone's address on your Wi-Fi, and that it still checks in on the relay with `household` after its firmware version.

### The card

Handwrite it, or have it printed:

- the setup network name, `Spottisphone-0N`;
- the setup password the phone gave you;
- the "Using it" lines from Part 1, short enough to fit;
- your name and how to reach you.

### On the day

- Watch the status page for the phone's first check-in and its Wi-Fi signal. Below about −75 dBm, ask them to move the phone nearer the router.
- Ask the household to dial 0 and leave a hello.
- The phone only uses 2.4 GHz Wi-Fi. If their network doesn't appear in the list, check that 2.4 GHz is switched on in the router. Some routers show 2.4 and 5 GHz under one name, which is fine.

When something goes wrong later, start with the light and the handset, then the status page and the debug view: [debugging.md](debugging.md).
