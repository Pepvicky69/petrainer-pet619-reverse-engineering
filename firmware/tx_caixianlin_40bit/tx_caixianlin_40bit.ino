/*
  petrainer_plaD.ino  —  Pla D: emetre el protocol OOK-PWM de la família Petrainer/CaiXianlin
  --------------------------------------------------------------------------------------------
  ESP32 Dev Module + CC1101 (E07-M1101D, 433 MHz), en MODE ASÍNCRON (bit-banging del GDO0).

  Base:
   - Informe FCC del PET619A: ASK/OOK, 433,92 MHz, gra ~0,2 ms, pols llarg ~0,87 ms.
   - Protocol documentat de la família Petrainer/CaiXianlin (OpenShock, buttplug/stpihkal, vk2gpu):
       Codificació PWM, període de bit ~1 ms:
          bit 0 = ALT 250us + BAIX 750us
          bit 1 = ALT 750us + BAIX 250us
          sync  = ALT 1500us + BAIX 750us (preàmbul, "fixa el guany del receptor")
       Trama de 40 bits (5 bytes), MSB primer:
          [ID 16 bits][canal 4 bits | ordre 4 bits][intensitat 8 bits][checksum 8 bits]
          ordre: 1 = descàrrega, 2 = vibració, 3 = so
          checksum = (b0 + b1 + b2 + b3) & 0xFF
       La trama es repeteix diverses vegades mentre es "prem el botó".

  Idea: amb el collar en MODE VINCULACIÓ, el collar aprèn l'ID que li enviem.
  No ens cal l'ID original de l'emissor; només la codificació i una trama vàlida.

  Monitor sèrie: 115200 baud. Escriu "h" per veure les ordres.

  Connexions (les de sempre):
    CC1101 1 GND  -> GND        CC1101 5 SCK  -> GPIO18
    CC1101 2 VCC  -> 3V3        CC1101 6 MOSI -> GPIO23
    CC1101 3 GDO0 -> GPIO4      CC1101 7 MISO -> GPIO19
    CC1101 4 CSN  -> GPIO5      CC1101 8 GDO2 -> lliure

  SEGURETAT: experiment electrònic. Mai amb el gos. No toquis els elèctrodes del collar
  durant les proves. La descàrrega només s'envia amb "Z" (majúscula).
*/

#include <ELECHOUSE_CC1101_SRC_DRV.h>

// ---------- Pins ----------
const int PIN_SCK  = 18;
const int PIN_MISO = 19;
const int PIN_MOSI = 23;
const int PIN_CSN  = 5;
const int PIN_GDO0 = 4;

// ---------- Ordres del protocol ----------
const uint8_t CMD_SHOCK = 1;
const uint8_t CMD_VIB   = 2;
const uint8_t CMD_BEEP  = 3;

// ---------- Paràmetres ajustables ----------
float   freqMHz   = 433.92;
uint16_t txID     = 0xACE5;   // ID arbitrari; el collar l'aprèn en vincular
uint8_t channel   = 0;        // 0, 1 o 2
uint8_t intensity = 0;        // 0..100

// Jocs de temps (ALT/BAIX en us): {zeroH, zeroL, oneH, oneL, syncH, syncL}
struct Timing { int z_h, z_l, o_h, o_l, s_h, s_l; const char* nom; };
const Timing TIMINGS[] = {
  {250, 750, 750, 250, 1500, 750, "CaiXianlin classic (1 ms/bit)"},
  {238, 714, 714, 238,  870, 714, "FCC PET619A (gra 238 us)"},
  {225, 795, 740, 280, 1400, 800, "vk2gpu (periode 1020 us)"},
};
const int N_TIM = 3;
int timIdx = 0;

const uint32_t PRESS_MS = 1500;   // "botó premut"
const uint32_t PAIR_MS  = 4000;   // ràfega de vinculació
const uint32_t GAP_MS   = 12;     // pausa entre trames repetides

// ---------- Construcció de la trama (5 bytes) ----------
void buildFrame(uint8_t cmd, uint8_t out[5]) {
  out[0] = txID >> 8;
  out[1] = txID & 0xFF;
  out[2] = (uint8_t)((channel << 4) | (cmd & 0x0F));
  out[3] = intensity;
  out[4] = (uint8_t)(out[0] + out[1] + out[2] + out[3]);
}

// ---------- Emissió d'un bit / sync (OOK: GDO0 alt = portadora encesa) ----------
inline void pulse(int hi, int lo) {
  digitalWrite(PIN_GDO0, HIGH); delayMicroseconds(hi);
  digitalWrite(PIN_GDO0, LOW);  delayMicroseconds(lo);
}

void sendFrameOnce(const uint8_t f[5]) {
  const Timing &T = TIMINGS[timIdx];
  pulse(T.s_h, T.s_l);                      // sync
  for (int byteI = 0; byteI < 5; byteI++)   // 40 bits, MSB primer
    for (int b = 7; b >= 0; b--) {
      if ((f[byteI] >> b) & 1) pulse(T.o_h, T.o_l);
      else                     pulse(T.z_h, T.z_l);
    }
  digitalWrite(PIN_GDO0, LOW);
}

// ---------- Configuració del CC1101 en mode asíncron OOK TX ----------
void radioStart() {
  ELECHOUSE_cc1101.Init();
  ELECHOUSE_cc1101.setGDO0(PIN_GDO0);
  ELECHOUSE_cc1101.setCCMode(0);        // 0 = asíncron (les dades van pel GDO0)
  ELECHOUSE_cc1101.setModulation(2);    // 2 = ASK/OOK
  ELECHOUSE_cc1101.setMHZ(freqMHz);
  ELECHOUSE_cc1101.setPA(12);           // potència màxima
  ELECHOUSE_cc1101.setDRate(4.0);
  ELECHOUSE_cc1101.SetTx();
  pinMode(PIN_GDO0, OUTPUT);
  digitalWrite(PIN_GDO0, LOW);
}
void radioStop() { ELECHOUSE_cc1101.setSidle(); }

// ---------- Ràfega ("mantenir el botó premut") ----------
void burst(uint8_t cmd, uint32_t ms, const char* nom) {
  uint8_t f[5]; buildFrame(cmd, f);
  Serial.printf("\n>>> %s | %.2f MHz OOK | temps: %s\n", nom, freqMHz, TIMINGS[timIdx].nom);
  Serial.printf("    Trama: %02X %02X %02X %02X %02X (ID %04X, canal %u, int %u, cksum %02X)\n",
                f[0], f[1], f[2], f[3], f[4], txID, channel, intensity, f[4]);
  radioStart();
  uint32_t t0 = millis(); int n = 0;
  while (millis() - t0 < ms) { sendFrameOnce(f); delay(GAP_MS); n++; }
  radioStop();
  Serial.printf("    Fet: %d trames. Ha reaccionat el collar?\n", n);
}

void printState() {
  Serial.println(F("\n=========== CONFIGURACIÓ ACTUAL ==========="));
  Serial.printf("  Freqüència : %.2f MHz (OOK asíncron)\n", freqMHz);
  Serial.printf("  Temps      : %s\n", TIMINGS[timIdx].nom);
  Serial.printf("  ID emissor : 0x%04X\n", txID);
  Serial.printf("  Canal      : %u\n", channel);
  Serial.printf("  Intensitat : %u\n", intensity);
  Serial.println(F("==========================================="));
}

void printHelp() {
  Serial.println(F("\n--------------- ORDRES ---------------"));
  Serial.println(F("  p  -> VINCULACIÓ: 4 s de SO (collar en mode vinculació)"));
  Serial.println(F("  b  -> SO 1,5 s      v -> VIBRACIÓ 1,5 s"));
  Serial.println(F("  Z  -> DESCÀRREGA 1,5 s (Z MAJÚSCULA; no toquis els elèctrodes)"));
  Serial.println(F("  0..9 -> intensitat 0,10,20...90"));
  Serial.println(F("  t  -> següent joc de temps (CaiXianlin / FCC / vk2gpu)"));
  Serial.println(F("  c  -> següent canal (0,1,2)"));
  Serial.println(F("  i  -> següent ID de prova"));
  Serial.println(F("  +  -> freq +50 kHz    -  -> freq -50 kHz"));
  Serial.println(F("  s  -> configuració    h -> ajuda"));
  Serial.println(F("--------------------------------------"));
}

const uint16_t IDS[] = {0xACE5, 0x0001, 0x1234, 0xFFFF, 0x55AA};
int idIdx = 0;

void handleSerial() {
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch >= '0' && ch <= '9') { intensity = (ch - '0') * 10; printState(); continue; }
    switch (ch) {
      case 'p': burst(CMD_BEEP, PAIR_MS, "VINCULACIÓ (SO)"); break;
      case 'b': burst(CMD_BEEP, PRESS_MS, "SO"); break;
      case 'v': burst(CMD_VIB,  PRESS_MS, "VIBRACIÓ"); break;
      case 'Z': burst(CMD_SHOCK, PRESS_MS, "DESCÀRREGA"); break;
      case 'z': Serial.println(F("Descàrrega només amb Z majúscula.")); break;
      case 't': timIdx = (timIdx + 1) % N_TIM; printState(); break;
      case 'c': channel = (channel + 1) % 3; printState(); break;
      case 'i': idIdx = (idIdx + 1) % 5; txID = IDS[idIdx]; printState(); break;
      case '+': freqMHz += 0.05; printState(); break;
      case '-': freqMHz -= 0.05; printState(); break;
      case 's': printState(); break;
      case 'h': printHelp(); break;
      default: break;
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println(F("\n\n=== PETRAINER PLA D — OOK-PWM Petrainer/CaiXianlin a 433,92 MHz ==="));
  ELECHOUSE_cc1101.setSpiPin(PIN_SCK, PIN_MISO, PIN_MOSI, PIN_CSN);
  ELECHOUSE_cc1101.setGDO0(PIN_GDO0);
  ELECHOUSE_cc1101.Init();
  uint8_t part = ELECHOUSE_cc1101.SpiReadStatus(0x30);
  uint8_t ver  = ELECHOUSE_cc1101.SpiReadStatus(0x31);
  Serial.printf("CC1101: PARTNUM 0x%02X, VERSION 0x%02X -> %s\n", part, ver,
                (ver == 0x14 || ver == 0x04) ? "CONNEXIÓ OK" : "ERROR: revisa els cables!");
  printHelp();
  printState();
}

void loop() { handleSerial(); delay(5); }
