# Spottisphone documentation

How a Spottisphone network works, and how to build and run your own: the phones, the relay server and the households.

## Start here

- [How it works](how-it-works.md): the phones, the relay, lifting, recording and ringing, the lights, quiet hours, store-and-forward, and what the relay can see.
- [Build your own network](build-your-own-network.md): the step-by-step guide from nothing to working phones in several homes, with what you need and rough effort.

## Setting up

- [Relay server setup](relay-server-setup.md): the relay on a small Ubuntu server, with its own Node, systemd, nginx, a Let's Encrypt certificate, a firewall and backups.
- [Adding a phone](adding-a-phone.md): giving a phone its key, registering it on the relay, and setting its family list, owner and name clips.
- [Household setup](household-setup.md): what a household does with a new phone, and your checklist before one leaves, including household mode and the card.

## Running it

- [Remote updates](remote-updates.md): signed firmware updates through the relay, the release tool, versions, trial and rollback.
- [Debugging](debugging.md): finding out why a phone is quiet, amber or misbehaving, with the status page and the debug view.
- [Security](security.md): the threat model, what's protected, what isn't yet, and advice for running a network.

## Reference

- [Relay protocol](protocol.md): the relay API v1 precisely: signing, headers, endpoints, errors, clock rules and the audio format.
- [Architecture diagram](diagrams/architecture.svg): phones, relay, status page, your computer and backups on one page.

## Elsewhere in this repository

- [The carrier board](../hardware/board/README.md): design files, parts and ordering.
- [Converting phones](../hardware/phones/README.md): adapting each telephone.
- [The firmware](../firmware/spottisphone/README.md): building, flashing, the web page and API, test mode.
- [The relay program](../server/README.md): `server.mjs`, its config and tools.
