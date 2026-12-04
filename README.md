# Petrainer PET619 / PET619A — Sub-GHz reverse engineering

Reverse engineering of the radio protocols used by **Petrainer / iPets PET619-family**
remote training collars, using an **ESP32 + CC1101** module.

> ⚠️ **This is an electronics / RF reverse-engineering project only.**
> It is **not** meant to be used on an animal. In Spain, Law 7/2023 prohibits the use of
> electric collars on dogs; in the EU you may **listen** on 915 MHz but **not transmit** there.
> Only transmit on 433.92 MHz within your local ISM regulations. Never attach a collar to a
> living being while testing. You are responsible for how you use this.

## TL;DR

Two products that look like one family are actually **two incompatible radio systems**:

| FCC ID | Model | Year | Frequency | Modulation |
|---|---|---|---|---|
| 2AATP-PET619  | PET619  | 2016 | **915 MHz**    | 2-FSK |
| 2AATP-PET619S | PET619S | 2017 | **915 MHz**    | 2-FSK |
| 2AATP-PET619A | PET619A | 2019 | **433.92 MHz** | ASK/OOK |

If you bought a **915 MHz PET619 remote** and a **433 MHz PET619A collar**, they will
**never pair** — it is a physical band mismatch, not a pairing problem.

## What's here

- **The 915 MHz PET619 remote protocol, fully decoded** (see `docs/protocol-pet619-915mhz.md`).
  As far as I could find, this protocol was not documented anywhere else.
- A **sub-GHz sniffer** for ESP32 + CC1101 that prints per-pulse timing (works for both OOK
  and FSK envelope capture).
- Two **OOK transmitters** (CaiXianlin 40-bit and Petrainer 42-bit frames) for 433 MHz.
- An honest write-up of **what was tried for the 433 MHz PET619A collar and why it did not
  work** (see `docs/findings.md`).

## Hardware

- 2× ESP32 Dev Module
- 2× CC1101 433 MHz module (e.g. Ebyte E07-M1101D) with antenna

Wiring (ESP32 ↔ CC1101), same for every sketch:

```
CC1101 1 GND  -> GND        CC1101 5 SCK  -> GPIO18
CC1101 2 VCC  -> 3V3        CC1101 6 MOSI -> GPIO23
CC1101 3 GDO0 -> GPIO4      CC1101 7 MISO -> GPIO19
CC1101 4 CSN  -> GPIO5      CC1101 8 GDO2 -> unused
```

Library: [SmartRC-CC1101-Driver-Lib](https://github.com/LSatan/SmartRC-CC1101-Driver-Lib)
(`ELECHOUSE_CC1101_SRC_DRV.h`). Serial monitor at **115200 baud**; type `h` for the command list.

## Firmware

| Sketch | Purpose |
|---|---|
| `firmware/sniffer_915mhz_fsk` | Async sniffer; decodes the 915 MHz PET619 remote (2-FSK, dev 190 kHz). |
| `firmware/sniffer_433mhz_ook` | Same sniffer tuned to 433.92 MHz OOK (used to verify transmissions). |
| `firmware/tx_caixianlin_40bit` | OOK transmitter, CaiXianlin/Petrainer 40-bit frame. Works with CaiXianlin collars. |
| `firmware/tx_petrainer_42bit`  | OOK transmitter, Petrainer 42-bit frame, with a checksum sweep. |

## Status

- ✅ **PET619 (915 MHz) remote protocol decoded** and CRC-verified.
- ✅ Hardware + OOK transmission verified (second ESP32 as receiver).
- ❌ **PET619A (433 MHz) collar not paired.** It does not respond to the documented 40-bit
  (CaiXianlin) or 42-bit (Petrainer) frames with any timing/channel/ID/checksum tried.
  Deducing its exact frame/checksum would require sniffing a **genuine PET619A 433 MHz remote**,
  which I do not have.

Contributions welcome — especially captures from a real PET619A remote.

## License

MIT — see [LICENSE](LICENSE).
