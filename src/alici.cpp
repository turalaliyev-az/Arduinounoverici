// ALICI — nRF24 + 2 motor (sag: D3/D4, sol: D5/D6)
//
// Tehlukesizlik:
//   - Acilisda motorlar dayanir, verici joystick-i ortada gostermeyince motorlar islemir
//   - Siqnal SIGNAL_TIMEOUT_MS itse, motorlar dayanir (yeniden joystick ortaya qoyulmalidir)
//   - CRC/magic yanlis olan paketler (zibil, basqa layihe) motora catmir
//   - nRF sifirlanarsa/donarsa ozu yeniden qurulur
//   - Motor birbasa ireli<->geri kecmir: evvelce REVERSE_PAUSE_MS dayanir (cereyan sicrayisi)
#include <SPI.h>
#include <RF24.h>
#include "protocol.h"

#define RightMotorF 3
#define RightMotorB 4    // PWM deyil! Geri ucun D4=HIGH, D3-e ters PWM verilir
#define LeftMotorF  5
#define LeftMotorB  6

#define SIGNAL_TIMEOUT_MS 300   // bu qeder duzgun paket gelmese -> motorlar dayanir
#define REVERSE_PAUSE_MS  150   // istiqamet deyisende motorun dayanma muddeti

RF24 radio(RF_CE_PIN, RF_CSN_PIN);

struct Motor {
  uint8_t pinF, pinB;
  int8_t lastDir;              // son hereket istiqameti: 1 ireli, -1 geri
  unsigned long lastDriven;    // bu istiqametde son defe ne vaxt firlanib
};
Motor leftMotor  = {LeftMotorF,  LeftMotorB,  0, 0};
Motor rightMotor = {RightMotorF, RightMotorB, 0, 0};

bool startRadio() {
  if (!radioConfigure(radio)) return false;
  radio.openReadingPipe(1, RF_PIPE);
  radio.startListening();
  return true;
}

void setMotorPins(uint8_t pinF, uint8_t pinB, int speed) {
  speed = constrain(speed, -255, 255);
  if (speed > 0) {
    digitalWrite(pinB, LOW);
    analogWrite(pinF, speed);
  } else if (speed < 0) {
    if (digitalPinToTimer(pinB) != NOT_ON_TIMER) {   // pinB PWM-dir (D6)
      digitalWrite(pinF, LOW);
      analogWrite(pinB, -speed);
    } else {                                          // pinB PWM deyil (D4)
      // pinB=HIGH, pinF LOW olanda motor geri firlanir, HIGH olanda eylec verir.
      // Ona gore pinF-e ters PWM: 255 - |speed|
      digitalWrite(pinB, HIGH);
      analogWrite(pinF, 255 + speed);
    }
  } else {
    digitalWrite(pinF, LOW);
    digitalWrite(pinB, LOW);
  }
}

void driveMotor(Motor& m, int speed) {
  int8_t d = (speed > 0) - (speed < 0);
  unsigned long now = millis();
  if (d != 0 && d == -m.lastDir && now - m.lastDriven < REVERSE_PAUSE_MS) {
    speed = 0;                 // istiqamet deyisir: motor evvelce dayansin
  } else if (d != 0) {
    m.lastDir = d;
    m.lastDriven = now;
  }
  setMotorPins(m.pinF, m.pinB, speed);
}

void stopMotors() {
  setMotorPins(LeftMotorF, LeftMotorB, 0);
  setMotorPins(RightMotorF, RightMotorB, 0);
}

// Trim: yalniz guclu terefdeki motor yavaslanir, ona gore 255 suretde de isleyir.
void applyTrim(int &left, int &right, int trim) {
  trim = constrain(trim, -TRIM_MAX, TRIM_MAX);
  if (trim > 0)      right = (long)right * (100 - trim) / 100;  // saga cek
  else if (trim < 0) left  = (long)left  * (100 + trim) / 100;  // sola cek
}

void setup() {
  // Hec neden evvel motorlar dayansin
  pinMode(RightMotorF, OUTPUT);
  pinMode(RightMotorB, OUTPUT);
  pinMode(LeftMotorF, OUTPUT);
  pinMode(LeftMotorB, OUTPUT);
  stopMotors();

  Serial.begin(9600);
  while (!startRadio()) {
    Serial.println(F("XETA: nRF24 tapilmadi! Naqilleri yoxlayin. Motorlar dayanib."));
    delay(1000);
  }
  Serial.println(F("Motor alicisi basladi, verici gozlenilir..."));
}

void loop() {
  static CarPacket last;                 // son DUZGUN paket
  static bool lost = true, armed = false;
  static int targetL = 0, targetR = 0;   // trim tetbiq edilmis suretler
  static unsigned received = 0, bad = 0, badShown = 0;
  static unsigned long lastPacket = 0, lastPrint = 0, lastCheck = 0;

  // Bir dovrede en cox 4 paket: nRF zibil verse bele proqram ilisib qalmasin
  for (uint8_t n = 0; n < 4 && radio.available(); n++) {
    CarPacket in;
    radio.read(&in, sizeof(in));
    if (!packetValid(in)) { bad++; badShown++; continue; }   // zibil motora catmir

    last = in;
    received++;
    lastPacket = millis();
    if (lost) { lost = false; Serial.println(F("Verici ile elaqe quruldu")); }

    // Silahlanma: yalniz joystick ortada (STOP) gorulenden sonra motorlar isleyir
    if (!armed && in.leftSpeed == 0 && in.rightSpeed == 0) {
      armed = true;
      Serial.println(F("Hazir: motorlar aktivdir"));
    }

    targetL = in.leftSpeed;
    targetR = in.rightSpeed;
    applyTrim(targetL, targetR, in.trim);
  }

  unsigned long now = millis();

  // nRF saglamliq yoxlamasi: saniyede bir, ve ya cox pis paket gelende derhal
  if (now - lastCheck >= 1000 || bad > 10) {
    lastCheck = now;
    if (!radioHealthy(radio) || bad > 10) {
      stopMotors();
      lost = true; armed = false;
      Serial.print(F("XETA: nRF ile elaqe pozuldu (pis paket="));
      Serial.print(bad);
      Serial.println(F(") - motorlar dayandi, nRF yeniden qurulur. Naqilleri/qidani yoxlayin!"));
      startRadio();
    }
    bad = 0;
  }

  // FAILSAFE: siqnal itdi -> dur
  if (!lost && now - lastPacket > SIGNAL_TIMEOUT_MS) {
    lost = true; armed = false;
    Serial.println(F("DIQQET: siqnal itdi! Motorlar dayandirildi."));
  }

  if (lost || !armed) targetL = targetR = 0;

  driveMotor(leftMotor, targetL);
  driveMotor(rightMotor, targetR);

  // Serial 9600-de yavasdir: her paketde yox, 0.5 saniyede bir yaziriq
  if (!lost && now - lastPrint >= 500) {
    lastPrint = now;
    if (!armed) {
      Serial.println(F("GOZLEYIR: joystick-i ortaya buraxin, sonra motorlar isleyecek"));
    } else {
      Serial.print(DIR_NAMES[last.dir]);
      Serial.print(F("  L="));     Serial.print(targetL);
      Serial.print(F(" R="));      Serial.print(targetR);
      Serial.print(F("  trim="));
      if (last.trim > 0) Serial.print('+');
      Serial.print(last.trim);
      Serial.print(F("%  paket/0.5s=")); Serial.print(received);
      Serial.print(F("  pis="));         Serial.println(badShown);
    }
    received = badShown = 0;
  }
}
