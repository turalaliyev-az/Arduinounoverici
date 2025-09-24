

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

// ----------------- ADC ile analog okuma -----------------
int readADC(uint8_t channel) {
  ADMUX = (1 << REFS0) | (channel & 0x07);  // AVcc referans, kanal seç
  ADCSRA |= (1 << ADSC);                    // Dönüştürmeyi başlat
  while (ADCSRA & (1 << ADSC));             // Bitene kadar bekle
  return ADC;                               // 0-1023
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
  bool up     = !(PIND & (1 << PIND2));
  bool down   = !(PIND & (1 << PIND4));
  bool left   = !(PIND & (1 << PIND5));
  bool right  = !(PIND & (1 << PIND3));
  bool analog = !(PINB & (1 << PINB0));

  // ---------- Analog joystick oku ----------
  int x = readADC(X_AXIS) - 512; // -512..+512
  int y = readADC(Y_AXIS) - 512; // -512..+512

  // Öncelik butonlarda
  if (up) {
    strcpy(cmd.direction, "up");
    cmd.leftSpeed = 0;
    cmd.rightSpeed = 0;
  } 
  else if (down) {
    strcpy(cmd.direction, "down");
    cmd.leftSpeed = 0;
    cmd.rightSpeed = 0;
  } 
  else if (left) {
    strcpy(cmd.direction, "left");
    cmd.leftSpeed = -y;
    cmd.rightSpeed = y;
  } 
  else if (right) {
    strcpy(cmd.direction, "right");
    cmd.leftSpeed = y;
    cmd.rightSpeed = -y;
  } 
  else if (analog) {
    strcpy(cmd.direction, "stop");
    cmd.leftSpeed = 0;
    cmd.rightSpeed = 0;
  }
  // Eğer butona basılı değilse joystick kullan
  else {
    int threshold = 50;
    if (abs(x) > threshold || abs(y) > threshold) {
      int leftVal = y + x;
      int rightVal = y - x;
      leftVal = map(leftVal, -512, 512, -255, 255);
      rightVal = map(rightVal, -512, 512, -255, 255);

      cmd.leftSpeed = leftVal;
      cmd.rightSpeed = rightVal;

      if (y > threshold) strcpy(cmd.direction, "up");
      else if (y < -threshold) strcpy(cmd.direction, "down");
      else if (x > threshold) strcpy(cmd.direction, "right");
      else if (x < -threshold) strcpy(cmd.direction, "left");
      else strcpy(cmd.direction, "stop");
    }
  }

  // ---------- Gönder ----------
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

}











































