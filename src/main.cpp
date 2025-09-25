#include <SPI.h>
#include <nRF24L01.h>
#include <RF24.h>
#include <printf.h>

#define CE_PIN 9
#define CSN_PIN 10

// ----------------- Joystick Pinleri -----------------
// Dijital butonlar
#define UP_BTN     2   // PIND2
#define DOWN_BTN   4   // PIND4
#define LEFT_BTN   5   // PIND5
#define RIGHT_BTN  3   // PIND3
#define START_BTN  6   // PIND6
#define SELECT_BTN 7   // PIND7
#define ANALOG_BTN 8   // PINB0

// Analog eksenler
#define X_AXIS 0   // A0
#define Y_AXIS 1   // A1

// ---------------------------------------------------
// Komut yapısı
struct Command {
  char direction[10];  
  int leftSpeed;       
  int rightSpeed;      
};

RF24 radio(CE_PIN, CSN_PIN);
const uint64_t pipe = 0xE8E8F0F0E1LL;

// Kalibrasyon offset değerleri
int xOffset = 0;
int yOffset = 0;

// Dönüş hızı joystick'e göre hesaplanacak

// ----------------- ADC ile analog okuma -----------------
int readADC(uint8_t channel) {
  ADMUX = (1 << REFS0) | (channel & 0x07);  // AVcc referans, kanal seç
  ADCSRA |= (1 << ADSC);                    // Dönüştürmeyi başlat
  while (ADCSRA & (1 << ADSC));             // Bitene kadar bekle
  return ADC;                               // 0-1023
}

// ----------------- Joystick Kalibrasyon -----------------
void calibrateJoystick() {
  Serial.println("Joystick kalibrasyonu yapılıyor... Joystick'i bırakın!");
  delay(2000);
  
  // Joystick'in ortalamasını bul (20 örnek al)
  long xSum = 0;
  long ySum = 0;
  
  for(int i = 0; i < 20; i++) {
    xSum += readADC(X_AXIS);
    ySum += readADC(Y_AXIS);
    delay(100);
    Serial.print(".");
  }
  Serial.println();
  
  xOffset = (xSum / 20) - 512;
  yOffset = (ySum / 20) - 512;
  
  Serial.print("Kalibrasyon tamam: xOffset=");
  Serial.print(xOffset);
  Serial.print(", yOffset=");
  Serial.println(yOffset);
}

void setup() {
  Serial.begin(9600);

  // Buton pinlerini input pullup yap
  DDRD &= ~((1 << PIND2) | (1 << PIND3) | (1 << PIND4) | (1 << PIND5) | (1 << PIND6) | (1 << PIND7)); 
  PORTD |=  ((1 << PIND2) | (1 << PIND3) | (1 << PIND4) | (1 << PIND5) | (1 << PIND6) | (1 << PIND7)); 

  DDRB &= ~(1 << PINB0);  // D8 giriş
  PORTB |= (1 << PINB0);  // pullup aktif

  // ADC ayarı (enable + prescaler=64)
  ADCSRA = (1 << ADEN) | (1 << ADPS2) | (1 << ADPS1);

  // Kalibrasyon yap
  calibrateJoystick();

  // RF24
  radio.begin();
  radio.setChannel(76);
  radio.setDataRate(RF24_1MBPS);
  radio.setPALevel(RF24_PA_LOW);
  radio.setAutoAck(false);
  radio.openWritingPipe(pipe);

  printf_begin();
  Serial.println("Joystick Gönderici (register) başlatıldı...");
  radio.printDetails();
}

void loop() {
  Command cmd;
  strcpy(cmd.direction, "stop");
  cmd.leftSpeed = 0;
  cmd.rightSpeed = 0;

  // ---------- Butonları oku ----------
  bool left   = !(PIND & (1 << PIND3));
  bool right  = !(PIND & (1 << PIND5)); 
  bool start  = !(PIND & (1 << PIND6));
  bool analog = !(PINB & (1 << PINB0));

  // ---------- Analog joystick oku (kalibrasyonlu) ----------
  int x = readADC(X_AXIS) - 512 - xOffset;
  int y = readADC(Y_AXIS) - 512 - yOffset;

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
    strcpy(cmd.direction, "left");
    cmd.leftSpeed = -turnSpeed;  // Dönüş hızını kullan
    cmd.rightSpeed = turnSpeed;  // Dönüş hızını kullan
    Serial.print("SOL buton aktif - Hız: ");
    Serial.println(turnSpeed);
  } 
  else if (right) {
    strcpy(cmd.direction, "right");
    cmd.leftSpeed = turnSpeed;   // Dönüş hızını kullan
    cmd.rightSpeed = -turnSpeed; // Dönüş hızını kullan
    Serial.print("SAĞ buton aktif - Hız: ");
    Serial.println(turnSpeed);
  }
  
  // 2. ANALOG BUTON (DUR)
  else if (analog) {
    strcpy(cmd.direction, "stop");
    cmd.leftSpeed = 0;
    cmd.rightSpeed = 0;
    Serial.println("ANALOG buton - DUR");
  }
  
  // 3. JOYSTICK İLE İLERİ/GERİ KONTROLÜ
  else {
    int threshold = 50;
    
    // Sadece Y ekseni (ileri/geri) kontrolü - X ekseni yok sayılıyor
    if (abs(y) > threshold) {
      // İleri/geri için motor hızlarını ayarla
      int speed = map(abs(y), threshold, 512-threshold, 100, 255);
      speed = constrain(speed, 100, 255);
      
      if (y > 0) {
        strcpy(cmd.direction, "up");
        cmd.leftSpeed = speed;
        cmd.rightSpeed = speed;
        Serial.print("Joystick İLERİ - Hız: ");
        Serial.println(speed);
      } else {
        strcpy(cmd.direction, "down");
        cmd.leftSpeed = -speed;
        cmd.rightSpeed = -speed;
        Serial.print("Joystick GERİ - Hız: ");
        Serial.println(speed);
      }
    }
    // 4. HİÇBİR ŞEY YAPILMIYORSA - DUR
    else {
      strcpy(cmd.direction, "stop");
      cmd.leftSpeed = 0;
      cmd.rightSpeed = 0;
      Serial.println("Joystick DUR");
    }
  }

  // START butonu ile kalibrasyon yenile
  if (start) {
    calibrateJoystick();
    delay(500); // Buton debounce
  }

  // ---------- VERİYİ GÖNDER ----------
  if (radio.write(&cmd, sizeof(Command))) {
    Serial.print("Gönderildi: ");
    Serial.print(cmd.direction);
    Serial.print(" L=");
    Serial.print(cmd.leftSpeed);
    Serial.print(" R=");
    Serial.println(cmd.rightSpeed);
  } else {
    Serial.println("Gönderme başarısız!");
  }

  // Küçük bir gecikme
  delay(50);
}