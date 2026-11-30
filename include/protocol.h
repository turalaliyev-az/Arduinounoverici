// VERICI ve ALICI ucun ortaq ayarlar. Bir sey deyissen, HER IKI plataya yeniden yukle.
#pragma once
#include <stdint.h>
#include <RF24.h>

// ---------------- Radio ----------------
#define RF_CE_PIN    9
#define RF_CSN_PIN   10
#define RF_CHANNEL   76               // ServoNRF layihesi 80-dedir, qarismir
#define RF_DATARATE  RF24_1MBPS
#define RF_PA_LEVEL  RF24_PA_LOW
const uint64_t RF_PIPE = 0xE8E8F0F0E1LL;

// ---------------- Idareetme ----------------
#define SEND_PERIOD_MS  50            // verici saniyede 20 paket gonderir
#define TRIM_MAX        30            // maksimum trim (%): bir motor en cox 30% yavaslayir
#define PACKET_MAGIC    0xC7          // basqa layihenin paketi motoru herekete getirmesin

enum Direction : uint8_t { DIR_STOP, DIR_UP, DIR_DOWN, DIR_LEFT, DIR_RIGHT, DIR_COUNT };
static const char* const DIR_NAMES[DIR_COUNT] = {"stop", "up", "down", "left", "right"};

// Radio ile gonderilen paket (9 bayt)
struct __attribute__((packed)) CarPacket {
  uint8_t magic;        // PACKET_MAGIC
  uint8_t dir;          // Direction
  int16_t leftSpeed;    // -255..255
  int16_t rightSpeed;   // -255..255
  int8_t  trim;         // -TRIM_MAX..+TRIM_MAX (%): + saga ceker, - sola ceker
  uint8_t seq;          // paket nomresi
  uint8_t crc;          // yuxaridaki 8 baytin CRC-8-i
};

inline uint8_t packetCrc(const CarPacket& p) {
  const uint8_t* d = (const uint8_t*)&p;
  uint8_t c = 0xA5;                   // sifir olmayan baslangic: tam 00/FF zibili kecmesin
  for (uint8_t n = 0; n < sizeof(CarPacket) - 1; n++) {
    c ^= d[n];
    for (uint8_t i = 0; i < 8; i++) c = (c & 0x80) ? (uint8_t)((c << 1) ^ 0x07) : (uint8_t)(c << 1);
  }
  return c;
}

// CRC duzgundur ve butun deyerler icazeli araliqdadir?
inline bool packetValid(const CarPacket& p) {
  return p.magic == PACKET_MAGIC && p.crc == packetCrc(p) && p.dir < DIR_COUNT &&
         p.leftSpeed  >= -255 && p.leftSpeed  <= 255 &&
         p.rightSpeed >= -255 && p.rightSpeed <= 255 &&
         p.trim >= -TRIM_MAX && p.trim <= TRIM_MAX;
}

// Ortaq radio ayarlari. false: nRF cavab vermir.
inline bool radioConfigure(RF24& r) {
  if (!r.begin()) return false;
  r.setChannel(RF_CHANNEL);
  r.setDataRate(RF_DATARATE);
  r.setPALevel(RF_PA_LEVEL);
  r.setPayloadSize(sizeof(CarPacket));
  r.setAutoAck(true);                 // verici paketin catib-catmadigini bilir
  r.setRetries(4, 5);                 // 1.25 ms araliqla 5 tekrar
  return true;
}

// Motorlarin cereyani nRF-in qidasini endirib onu sifirlaya biler: o zaman kanal ve
// suret zavod deyerine qayidir. Registrleri oxuyub ayarlarimizin yerinde oldugunu yoxlayiriq.
inline bool radioHealthy(RF24& r) {
  return r.isChipConnected() && r.getChannel() == RF_CHANNEL && r.getDataRate() == RF_DATARATE;
}
