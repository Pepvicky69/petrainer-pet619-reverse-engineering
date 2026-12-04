# Findings: the PET619 vs PET619A mismatch, and the 433 MHz attempts

## The core problem

The PET619 **remote** and the PET619A **collar** are two different radio systems. FCC filings
(grantee code 2AATP, Shenzhen eCare Electronics) make this explicit:

| FCC ID | Model | Year | Frequency | Modulation |
|---|---|---|---|---|
| 2AATP-PET619  | PET619  | 2016 | 915 MHz    | 2-FSK |
| 2AATP-PET619S | PET619S | 2017 | 915 MHz    | 2-FSK |
| 2AATP-PET619A | PET619A | 2019 | 433.92 MHz | ASK/OOK |

The PET619A FCC test report (BCTC-LH190300126E) confirms ASK/OOK at 433.92 MHz, a ~69.96 ms
repeat cycle, and a pulse grain of ~238 µs. The PET619A collar IC is a **CMOSTEK CMT2210LB**
(OOK receiver, 300–480 MHz only), so it physically cannot hear the 915 MHz remote.

**Conclusion:** a 915 MHz PET619 remote and a 433 MHz PET619A collar can never pair. This is a
band mismatch, not a pairing/sync issue.

## 915 MHz side: solved

The PET619 remote protocol was fully decoded — see `protocol-pet619-915mhz.md`.

## 433 MHz side: attempts to drive the PET619A collar (all failed)

Goal: with the collar in pairing mode (power on, hold ON/OFF ~3 s until beep + fast green LED),
emit a valid frame so the collar learns our ID. The collar learns the ID from the first valid
frame, so the exact ID doesn't matter — but the **frame structure and checksum must be right**.

Verification: a second ESP32 + CC1101 running the 433 MHz sniffer confirmed every transmission
was clean and strong (−20 to −41 dBm), and decoding the captured bits matched exactly what we
intended to send (e.g. `AC E5 13 00 A4`, checksum correct). **So the hardware and our encoding
are correct — the issue is the protocol content.**

### Tried, no response from the collar

1. **PET998DR generic protocol** (channels 1/2, normal/inverted polarity, bit 800/1000/1200 µs).
2. **Re-emitting the 915 MHz FSK packet as 433 MHz OOK.**
3. **CaiXianlin 40-bit frame** `[ID16][channel4|command4][intensity8][checksum8]`,
   checksum = byte sum. Timings: CaiXianlin (sync 1500/750, 1=750/250, 0=250/750), FCC-derived
   (238 µs grain), vk2gpu (1020 µs period). Channels 0/1/2, five IDs.
4. **Petrainer 42-bit frame** `[0][command][ID16][intensity][checksum][0]`, with checksum
   hypotheses: byte sum, NOT(sum), XOR, 0x00, 0xFF, with and without the leading sync pulse,
   across the three timing sets.

### Why it likely fails

The collar uses a frame layout and/or checksum that doesn't match either documented Petrainer
variant. Real captures of the 42-bit Petrainer frame (tkuester/caquino) show a **non-trivial
checksum** that can't be reconstructed confidently from a handful of samples.

**The real blocker:** without capturing a *genuine* PET619A 433 MHz remote, the exact frame and
checksum can't be derived, and brute-forcing the combined space of field layouts × checksum
algorithms is not practical.

## Practical resolution

- Obtain the **PET619A 433 MHz remote** ("blue transmitter") and the collar pairs directly. It
  can then be sniffed with the 433 MHz sniffer here to produce a clean ESP32 clone.
- If the goal is just a working ESP32-controlled OOK collar, a cheap **CaiXianlin** collar pairs
  directly with `tx_caixianlin_40bit`.
