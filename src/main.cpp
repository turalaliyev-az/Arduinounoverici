// VERICI — joystick + A3 trim potensiometri + nRF24
#include <SPI.h>
#include <RF24.h>
#include <avr/power.h>
#include "protocol.h"

// ----------------- Joystick Pinleri -----------------
// Dijital butonlar
#define UP_BTN     2   // PIND2
#define DOWN_BTN   4   // PIND4
#define LEFT_BTN   5   // PIND5
#define RIGHT_BTN  3   // PIND3
#define START_BTN  6   // PIND6
#define SELECT_BTN 7   // PIND7
#define ANALOG_BTN 8   // PINB0

// Analog girisler
#define X_AXIS   0   // A0
#define Y_AXIS   1   // A1
#define TRIM_POT 3   // A3 - trim potensiometri

#define TRIM_DEADBAND   20   // potun ortasinda olu zona (ADC vahidi), burada trim = 0
#define CAL_MAX_OFFSET  100  // kalibrasiyada joystick merkezden bundan uzaqdirsa -> redd
#define CAL_MAX_SPREAD  40   // kalibrasiya zamani joystick bundan cox terpenibse -> redd

RF24 radio(RF_CE_PIN, RF_CSN_PIN);
CarPacket pkt;

// Kalibrasyon offset değerleri
int xOffset = 0;
int yOffset = 0;

unsigned int sent = 0, acked = 0;   // elaqe keyfiyyeti ucun

bool startRadio() {
  if (!radioConfigure(radio)) return false;
  radio.openWritingPipe(RF_PIPE);
  radio.stopListening();
  return true;
}

// ----------------- ADC ile analog okuma -----------------
int readADC(uint8_t channel) {
  ADMUX = (1 << REFS0) | (channel & 0x07);  // AVcc referans, kanal seç
  ADCSRA |= (1 << ADSC);                    // Dönüştürmeyi başlat
  while (ADCSRA & (1 << ADSC));             // Bitene kadar bekle
#ifdef BOARD_LGT8F328P
  return ADC >> 2;                          // LGT8F328P 12-bitdir: 0-4095 -> 0-1023
#else
  return ADC;                               // 0-1023
#endif
}

// Kanal deyisdikden sonra ilk olcu atilir, sonra n olcunun ortalamasi
int readAvg(uint8_t channel, uint8_t n) {
  readADC(channel);
  long sum = 0;
  for (uint8_t i = 0; i < n; i++) sum += readADC(channel);
  return sum / n;
}

// ----------------- Trim oxuma -----------------
// Pot ortada -> 0, bir terefe -> +TRIM_MAX, o biri terefe -> -TRIM_MAX
int readTrim() {
  int t = readAvg(TRIM_POT, 8) - 512;       // -512..+511
  if (abs(t) <= TRIM_DEADBAND) return 0;

  long mag = (long)(abs(t) - TRIM_DEADBAND) * TRIM_MAX / (511 - TRIM_DEADBAND);
  int trim = (t > 0) ? (int)mag : -(int)mag;
  return constrain(trim, -TRIM_MAX, TRIM_MAX);
}

// ----------------- Paket gonderme -----------------
void sendPacket(uint8_t dir, int left, int right, int trim) {
  pkt.magic      = PACKET_MAGIC;
  pkt.dir        = dir;
  pkt.leftSpeed  = constrain(left, -255, 255);
  pkt.rightSpeed = constrain(right, -255, 255);
  pkt.trim       = constrain(trim, -TRIM_MAX, TRIM_MAX);
  pkt.seq++;
  pkt.crc        = packetCrc(pkt);
  sent++;
  if (radio.write(&pkt, sizeof(pkt))) acked++;
}

// Gozleme zamani masina STOP gonderilir ki, dayanmis qalsin
void sendStopFor(unsigned long ms) {
  for (unsigned long t = 0; t < ms; t += SEND_PERIOD_MS) {
    sendPacket(DIR_STOP, 0, 0, 0);
    delay(SEND_PERIOD_MS);
  }
}

// ----------------- Joystick Kalibrasyon -----------------
// Joystick merkezde deyilse ve ya terpenirse, kalibrasiya redd edilir (kohne saxlanilir),
// yoxsa masin ozbasina hereket ede biler.
bool calibrateJoystick() {
  Serial.println(F("Joystick kalibrasiyasi... Joystick-e TOXUNMAYIN!"));
  sendStopFor(2000);

  long xSum = 0, ySum = 0;
  int xMin = 1023, xMax = 0, yMin = 1023, yMax = 0;
  for (uint8_t i = 0; i < 20; i++) {
    int x = readAvg(X_AXIS, 4);
    int y = readAvg(Y_AXIS, 4);
    xSum += x; ySum += y;
    xMin = min(xMin, x); xMax = max(xMax, x);
    yMin = min(yMin, y); yMax = max(yMax, y);
    sendStopFor(100);
    Serial.print('.');
  }
  Serial.println();

  int xo = (xSum / 20) - 512;
  int yo = (ySum / 20) - 512;

  if (abs(xo) > CAL_MAX_OFFSET || abs(yo) > CAL_MAX_OFFSET ||
      xMax - xMin > CAL_MAX_SPREAD || yMax - yMin > CAL_MAX_SPREAD) {
    Serial.print(F("XETA: joystick merkezde deyil ve ya terpenir (x="));
    Serial.print(xo); Serial.print(F(", y=")); Serial.print(yo);
    Serial.println(F("). Kohne kalibrasiya saxlanildi, START ile yeniden cehd edin."));
    return false;
  }

  xOffset = xo;
  yOffset = yo;
  Serial.print(F("Kalibrasiya tamam: xOffset="));
  Serial.print(xOffset);
  Serial.print(F(", yOffset="));
  Serial.println(yOffset);
  return true;
}

void setup() {
#ifdef BOARD_LGT8F328P
  // LGT8F328P daxili 32 MHz ile /8 = 4 MHz-de acilir. /2 edirik ki, 16 MHz olsun,
  // yoxsa delay(), millis() ve Serial 4 defe yavas isleyir.
  clock_prescale_set(clock_div_2);
#endif
  Serial.begin(9600);

  // Buton pinlerini input pullup yap
  DDRD &= ~((1 << PIND2) | (1 << PIND3) | (1 << PIND4) | (1 << PIND5) | (1 << PIND6) | (1 << PIND7));
  PORTD |=  ((1 << PIND2) | (1 << PIND3) | (1 << PIND4) | (1 << PIND5) | (1 << PIND6) | (1 << PIND7));

  DDRB &= ~(1 << PINB0);  // D8 giriş
  PORTB |= (1 << PINB0);  // pullup aktif

  // ADC ayarı (enable + prescaler=64)
  ADCSRA = (1 << ADEN) | (1 << ADPS2) | (1 << ADPS1);

  while (!startRadio()) {
    Serial.println(F("XETA: nRF24 tapilmadi! Naqilleri yoxlayin."));
    delay(1000);
  }
  Serial.println(F("Verici basladi"));

  // Radio artiq isleyir: kalibrasiya zamani masina STOP gedir
  calibrateJoystick();
}

void loop() {
  static unsigned long lastSend = 0, lastPrint = 0, lastCheck = 0;
  static bool startWasPressed = true;   // acilisda START basili qalibsa, tekrar kalibrasiya etme

  unsigned long now = millis();

  // nRF saglamliq yoxlamasi (saniyede bir)
  if (now - lastCheck >= 1000) {
    lastCheck = now;
    if (!radioHealthy(radio)) {
      Serial.println(F("XETA: nRF cavab vermir ve ya sifirlanib - yeniden qurulur"));
      startRadio();
    }
  }

  if (now - lastSend < SEND_PERIOD_MS) return;   // saniyede 20 paket
  lastSend = now;

  uint8_t dir = DIR_STOP;
  int leftSpeed = 0, rightSpeed = 0;

  // ---------- Butonları oku ----------
  bool left   = !(PIND & (1 << PIND3));
  bool right  = !(PIND & (1 << PIND5));
  bool start  = !(PIND & (1 << PIND6));
  bool analog = !(PINB & (1 << PINB0));

  // START butonu ile kalibrasyon yenile (yalniz basilan anda, saxlayanda tekrarlanmir)
  bool startEdge = start && !startWasPressed;
  startWasPressed = start;
  if (startEdge) {
    calibrateJoystick();
    return;
  }

  // ---------- Analog joystick oku (kalibrasyonlu) ----------
  int x = readAvg(X_AXIS, 4) - 512 - xOffset;
  int y = readAvg(Y_AXIS, 4) - 512 - yOffset;

  // Ölü bölge uygula (küçük değerleri sıfırla)
  int deadZone = 30;
  if (abs(x) < deadZone) x = 0;
  if (abs(y) < deadZone) y = 0;

  // Dönüş hızı joystick'e göre (merkezde 0, uçlarda 255)
  int turnSpeed = map(abs(y), 0, 512, 0, 255);
  turnSpeed = constrain(turnSpeed, 0, 255);

  // ---------- KONTROL MANTIĞI ----------

  // 1. ÖNCELİK: SOL/SAĞ BUTONLAR
  if (left) {
    dir = DIR_LEFT;
    leftSpeed = -turnSpeed;
    rightSpeed = turnSpeed;
  }
  else if (right) {
    dir = DIR_RIGHT;
    leftSpeed = turnSpeed;
    rightSpeed = -turnSpeed;
  }
  // 2. ANALOG BUTON (DUR)
  else if (analog) {
    dir = DIR_STOP;
  }
  // 3. JOYSTICK İLE İLERİ/GERİ KONTROLÜ (X ekseni yok sayılıyor)
  else {
    int threshold = 50;
    if (abs(y) > threshold) {
      int speed = map(abs(y), threshold, 512 - threshold, 100, 255);
      speed = constrain(speed, 100, 255);
      if (y > 0) {
        dir = DIR_UP;
        leftSpeed = speed;
        rightSpeed = speed;
      } else {
        dir = DIR_DOWN;
        leftSpeed = -speed;
        rightSpeed = -speed;
      }
    }
    // 4. HİÇBİR ŞEY YAPILMIYORSA - DUR (dir = DIR_STOP)
  }

  int trim = readTrim();

  // ---------- VERİYİ GÖNDER ----------
  sendPacket(dir, leftSpeed, rightSpeed, trim);

  // Serial 9600-de yavasdir: her paketde yox, 0.5 saniyede bir yaziriq
  if (now - lastPrint >= 500) {
    lastPrint = now;
    Serial.print(DIR_NAMES[dir]);
    Serial.print(F("  L="));      Serial.print(leftSpeed);
    Serial.print(F(" R="));       Serial.print(rightSpeed);
    Serial.print(F("  trim="));
    if (trim > 0) Serial.print('+');
    Serial.print(trim);
    Serial.print(F("%  elaqe="));
    if (sent && acked == 0) Serial.println(F("YOXDUR (alici cavab vermir)"));
    else { Serial.print(sent ? acked * 100 / sent : 0); Serial.println('%'); }
    sent = acked = 0;
  }
}
