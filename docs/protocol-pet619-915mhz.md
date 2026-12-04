# PET619 remote protocol (915 MHz)

Fully decoded from captures taken with the ESP32 + CC1101 sniffer
(`firmware/sniffer_915mhz_fsk`). The transmitter IC is a **Texas Instruments CC115L**
(programmable OOK/FSK transmitter, 300–348 / 387–464 / 779–928 MHz) with a 26 MHz crystal;
the frequency is set by firmware.

## Radio parameters

- **Carrier:** ~915 MHz. Scan peak is broad from 914.80 to 915.10 MHz; working centre 914.95 MHz.
- **Modulation:** 2-FSK. Clean capture only at **deviation ≈ 190 kHz** (47/95 kHz give nothing;
  OOK gives nothing because the envelope is constant).
- **Bit rate:** ~2.4 kbps (bit ≈ 417 µs), NRZ, high tone = 1.
- **Frame repeats** every ~61 ms while a button is held.

## Packet format (standard TI CC1101/CC115L packet engine)

```
preamble (0xAA...) | sync 0xD391 0xD391 | length(0x05) | 5 data bytes | CRC-16
```

- Sync word `0xD391 0xD391` is the TI default.
- Variable length; first byte = `0x05` (5 data bytes follow).
- **CRC-16**, polynomial `0x8005`, init `0xFFFF`, no reflection, no final XOR. No whitening.

### Data bytes

| Byte | Meaning |
|---|---|
| 1 | Command: `0x50` shock, `0x51` vibrate, `0x52` beep |
| 2–3 | Transmitter ID (constant `0x42 0x80` on this unit) |
| 4 | Intensity, `0x00`..`0x64` (0..100) |
| 5 | `0x20` — constant; probably the Dog 1 / Dog 2 selector |

### Verified example packets (5 data bytes + CRC)

| Button | Level | Data | CRC |
|---|---|---|---|
| Vibrate | 1 | `05 51 42 80 00 20` | `A3 F8` |
| Shock | 1 | `05 50 42 80 00 20` | `23 83` |
| Beep | – | `05 52 42 80 00 20` | `A3 70` |
| Shock | max | `05 50 42 80 64 20` | `7B 85` |
| Vibrate | max | `05 51 42 80 64 20` | `FB FE` |

All CRCs were reproduced in software and match every capture.

## CRC-16 reference implementation (Python)

```python
def crc16(data):          # poly 0x8005, init 0xFFFF, MSB-first
    c = 0xFFFF
    for b in data:
        for i in range(8):
            bit = ((c >> 15) ^ (b >> (7 - i))) & 1
            c = ((c << 1) ^ 0x8005) & 0xFFFF if bit else (c << 1) & 0xFFFF
    return c

# CRC is computed over the length byte + data bytes, e.g. [0x05,0x51,0x42,0x80,0x00,0x20]
```

## Notes

- EU regulations: you may **receive** on 915 MHz but **must not transmit** there. This protocol
  is documented for interoperability/repair research; transmitting it is only legal where 915 MHz
  ISM use is permitted.
- The 433 MHz **PET619A collar does not use this protocol** — it is a separate ASK/OOK system.
