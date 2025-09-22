#include <SPI.h>
#include <nRF24L01.h>
#include <RF24.h>
#include <printf.h>

#define CE_PIN 9
#define CSN_PIN 10

// Joystick pin tanımları
int up_button     = 2; // Boton Amarillo - A
int down_button   = 4; // Boton Amarillo - C
int left_button   = 5; // Boton Azul     - D
int right_button  = 3; // Boton Azul     - B
int start_button  = 6; // Boton F
int select_button = 7; // Boton E
int analog_button = 8; //
int x_axis = A0;
int y_axis = A1;
int buttons[] = {up_button, down_button, left_button,
                 right_button, start_button, select_button, analog_button};

RF24 radio(CE_PIN, CSN_PIN);
const uint64_t pipe = 0xE8E8F0F0E1LL;

void setup() {
  // Joystick pinlerini ayarla
  for(int i = 0; i < 7; i++) {
    pinMode(buttons[i], INPUT_PULLUP);
  }
  pinMode(x_axis, INPUT);
  pinMode(y_axis, INPUT);

  Serial.begin(9600);
  radio.begin();
  radio.setChannel(76);
  radio.setDataRate(RF24_1MBPS);
  radio.setPALevel(RF24_PA_LOW);
  radio.setAutoAck(false);
  radio.openWritingPipe(pipe);
  printf_begin();
  Serial.println("Joystick Gönderici başlatıldı...");
  radio.printDetails();
}

void loop() {
  int x = analogRead(x_axis);
  int y = analogRead(y_axis);
  char command[20] = "analgobut"; // Varsayılan stop

  // Buton kontrolü
  if(digitalRead(up_button) == LOW) {
    strcpy(command, "up");
  } else if(digitalRead(down_button) == LOW) {
    strcpy(command, "down");
  } else if(digitalRead(left_button) == LOW) {
    strcpy(command, "left");
  } else if(digitalRead(right_button) == LOW) {
    strcpy(command, "right");
  } else if(digitalRead(analog_button) == LOW) {
    strcpy(command, "analgobut");
  }
  // Eksen kontrolü (buton yoksa)
  else if(y < 400) {
    strcpy(command, "up");
  } else if(y > 600) {
    strcpy(command, "down");
  } else if(x < 400) {
    strcpy(command, "left");
  } else if(x > 600) {
    strcpy(command, "right");
  }

  // Gönder
  if (radio.write(&command, sizeof(command))) {
    Serial.print("Gönderildi: ");
    Serial.println(command);
  } else {
    Serial.println("Gönderme başarısız!");
  }

  // Debug
  Serial.print("X: ");
  Serial.print(x);
  Serial.print(" Y: ");
  Serial.println(y);

  delay(100);
}