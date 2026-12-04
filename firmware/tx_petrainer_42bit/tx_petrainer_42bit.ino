/*
  petrainer_plaE.ino  —  Pla E: trama Petrainer "clàssica" de 42 bits (OOK a 433,92 MHz)
  --------------------------------------------------------------------------------------
  ESP32 Dev Module + CC1101 (E07-M1101D 433 MHz) en MODE ASÍNCRON (bit-banging del GDO0).

  Diferència amb el pla D: allà fèiem la variant CaiXianlin de 40 bits (va fallar).
  Aquí fem la variant Petrainer de 42 bits, basada en captures reals (tkuester/caquino):

     Estructura (42 bits): [0][byte_ordre][ID_hi][ID_lo][intensitat][checksum][0]
        byte_ordre = 0x80 | codi   (codi: vibració=0x01, so/beep=0x02, llum=0x04, descàrrega=0x08)
        ID (16 bits): el collar l'aprèn en vincular
        intensitat: 0..100
        checksum: INCÒGNITA -> es pot escombrar amb l'ordre 'k'

  Com que no coneixem el checksum exacte del PET619A, provem:
     - si el collar NO el verifica en vincular, qualsevol checksum servirà,
     - si el verifica, cal encertar-lo (escombrem hipòtesis amb 'k').

  Monitor sèrie: 115200 baud.  "h" per veure les ordres.

  Connexions (les de sempre):
    1 GND->GND  2 VCC->3V3  3 GDO0->GPIO4  4 CSN->GPIO5  5 SCK->GPIO18  6 MOSI->GPIO23  7 MISO->GPIO19

  SEGURETAT: experiment electrònic. Mai amb el gos. No toquis els elèctrodes.
  La descàrrega només amb "Z" (majúscula).
*/

#include <ELECHOUSE_CC1101_SRC_DRV.h>

const int PIN_SCK=18, PIN_MISO=19, PIN_MOSI=23, PIN_CSN=5, PIN_GDO0=4;

// Codis d'ordre (nibble baix del 1r byte, segons captures reals)
const uint8_t CMD_VIB=0x01, CMD_BEEP=0x02, CMD_LIGHT=0x04, CMD_SHOCK=0x08;

// Paràmetres ajustables
float    freqMHz   = 433.92;
uint16_t txID      = 0x6A80;   // ID de prova (el collar l'aprèn)
uint8_t  intensity = 0;
bool     useSync   = true;     // pols de sync inicial (per fixar el guany del receptor)

// Jocs de temps {zeroH, zeroL, oneH, oneL, syncH, syncL}
struct Timing { int z_h,z_l,o_h,o_l,s_h,s_l; const char* nom; };
const Timing TIMINGS[] = {
  {250,750,750,250,1500,750,"CaiXianlin (1 ms/bit)"},
  {238,714,714,238, 870,714,"FCC PET619A (238 us)"},
  {225,795,740,280,1400,800,"vk2gpu (1020 us)"},
};
const int N_TIM=3; int timIdx=0;

// Hipòtesis de checksum sobre els bytes [ordre,IDhi,IDlo,intensitat]
const char* CK_NOMS[] = {"suma","NOT(suma)","XOR","zero (0x00)","0xFF"};
const int N_CK=5; int ckIdx=0;

const uint32_t PRESS_MS=1500, PAIR_MS=4000, GAP_MS=12;

uint8_t calcCksum(const uint8_t b[4]) {
  switch (ckIdx) {
    case 0: return (uint8_t)(b[0]+b[1]+b[2]+b[3]);
    case 1: return (uint8_t)~(b[0]+b[1]+b[2]+b[3]);
    case 2: return (uint8_t)(b[0]^b[1]^b[2]^b[3]);
    case 3: return 0x00;
    default:return 0xFF;
  }
}

// f[5] = ordre, IDhi, IDlo, intensitat, checksum
void buildFrame(uint8_t cmd, uint8_t f[5]) {
  f[0]=(uint8_t)(0x80|cmd); f[1]=txID>>8; f[2]=txID&0xFF; f[3]=intensity;
  uint8_t in[4]={f[0],f[1],f[2],f[3]}; f[4]=calcCksum(in);
}

inline void pulse(int hi,int lo){ digitalWrite(PIN_GDO0,HIGH); delayMicroseconds(hi);
                                  digitalWrite(PIN_GDO0,LOW);  delayMicroseconds(lo); }

void sendBit(int b){ const Timing&T=TIMINGS[timIdx]; if(b) pulse(T.o_h,T.o_l); else pulse(T.z_h,T.z_l); }

void sendFrameOnce(const uint8_t f[5]) {
  const Timing&T=TIMINGS[timIdx];
  if(useSync) pulse(T.s_h,T.s_l);
  sendBit(0);                                   // bit inicial
  for(int by=0;by<5;by++) for(int b=7;b>=0;b--) sendBit((f[by]>>b)&1);  // 40 bits
  sendBit(0);                                   // bit final
  digitalWrite(PIN_GDO0,LOW);
}

void radioStart(){ ELECHOUSE_cc1101.Init(); ELECHOUSE_cc1101.setGDO0(PIN_GDO0);
  ELECHOUSE_cc1101.setCCMode(0); ELECHOUSE_cc1101.setModulation(2); ELECHOUSE_cc1101.setMHZ(freqMHz);
  ELECHOUSE_cc1101.setPA(12); ELECHOUSE_cc1101.setDRate(4.0); ELECHOUSE_cc1101.SetTx();
  pinMode(PIN_GDO0,OUTPUT); digitalWrite(PIN_GDO0,LOW); }
void radioStop(){ ELECHOUSE_cc1101.setSidle(); }

void burst(uint8_t cmd,uint32_t ms,const char* nom){
  uint8_t f[5]; buildFrame(cmd,f);
  Serial.printf("\n>>> %s | %.2f MHz | temps:%s | sync:%s | cksum:%s\n",nom,freqMHz,
                TIMINGS[timIdx].nom, useSync?"si":"no", CK_NOMS[ckIdx]);
  Serial.printf("    42 bits: 0 | %02X %02X %02X %02X %02X | 0  (ID %04X int %u)\n",
                f[0],f[1],f[2],f[3],f[4],txID,intensity);
  radioStart(); uint32_t t0=millis(); int n=0;
  while(millis()-t0<ms){ sendFrameOnce(f); delay(GAP_MS); n++; }
  radioStop(); Serial.printf("    Fet: %d trames. Ha reaccionat el collar?\n",n);
}

void printState(){
  Serial.println(F("\n=========== CONFIGURACIÓ ACTUAL ==========="));
  Serial.printf("  Freqüència : %.2f MHz (OOK asíncron, 42 bits)\n",freqMHz);
  Serial.printf("  Temps      : %s\n",TIMINGS[timIdx].nom);
  Serial.printf("  Sync       : %s\n",useSync?"si":"no");
  Serial.printf("  Checksum   : %s\n",CK_NOMS[ckIdx]);
  Serial.printf("  ID / int   : 0x%04X / %u\n",txID,intensity);
  Serial.println(F("==========================================="));
}

void printHelp(){
  Serial.println(F("\n--------------- ORDRES ---------------"));
  Serial.println(F("  p -> VINCULACIÓ 4 s (SO)   b -> SO   v -> VIBRACIÓ   Z -> DESCÀRREGA"));
  Serial.println(F("  0..9 -> intensitat 0..90"));
  Serial.println(F("  t -> joc de temps   k -> hipòtesi de checksum   y -> sync si/no"));
  Serial.println(F("  c -> següent ID     +/- -> freq ±50 kHz   s -> config   h -> ajuda"));
  Serial.println(F("--------------------------------------"));
}

const uint16_t IDS[]={0x6A80,0xACE5,0x0001,0x1234,0x55AA}; int idIdx=0;

void handleSerial(){
  while(Serial.available()){ char ch=Serial.read();
    if(ch>='0'&&ch<='9'){ intensity=(ch-'0')*10; printState(); continue; }
    switch(ch){
      case 'p': burst(CMD_BEEP,PAIR_MS,"VINCULACIÓ (SO)"); break;
      case 'b': burst(CMD_BEEP,PRESS_MS,"SO"); break;
      case 'v': burst(CMD_VIB,PRESS_MS,"VIBRACIÓ"); break;
      case 'Z': burst(CMD_SHOCK,PRESS_MS,"DESCÀRREGA"); break;
      case 'z': Serial.println(F("Descàrrega només amb Z majúscula.")); break;
      case 't': timIdx=(timIdx+1)%N_TIM; printState(); break;
      case 'k': ckIdx=(ckIdx+1)%N_CK; printState(); break;
      case 'y': useSync=!useSync; printState(); break;
      case 'c': idIdx=(idIdx+1)%5; txID=IDS[idIdx]; printState(); break;
      case '+': freqMHz+=0.05; printState(); break;
      case '-': freqMHz-=0.05; printState(); break;
      case 's': printState(); break;
      case 'h': printHelp(); break;
      default: break;
    }
  }
}

void setup(){
  Serial.begin(115200); delay(500);
  Serial.println(F("\n\n=== PETRAINER PLA E — trama Petrainer 42 bits a 433,92 MHz ==="));
  ELECHOUSE_cc1101.setSpiPin(PIN_SCK,PIN_MISO,PIN_MOSI,PIN_CSN);
  ELECHOUSE_cc1101.setGDO0(PIN_GDO0); ELECHOUSE_cc1101.Init();
  uint8_t part=ELECHOUSE_cc1101.SpiReadStatus(0x30), ver=ELECHOUSE_cc1101.SpiReadStatus(0x31);
  Serial.printf("CC1101: PARTNUM 0x%02X, VERSION 0x%02X -> %s\n",part,ver,
                (ver==0x14||ver==0x04)?"CONNEXIÓ OK":"ERROR: revisa els cables!");
  printHelp(); printState();
}

void loop(){ handleSerial(); delay(5); }
