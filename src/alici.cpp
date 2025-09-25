
/*
#include <SPI.h>
#include <nRF24L01.h>
#include <RF24.h>
#include <printf.h>

#define CE_PIN 9
#define CSN_PIN 10
#define RightMotorF 3
#define RightMotorB 4
#define LeftMotorF 5
#define LeftMotorB 6

struct Command {
  char direction[10];
  int leftSpeed;
  int rightSpeed;
};

RF24 radio(CE_PIN, CSN_PIN);
const uint64_t pipe = 0xE8E8F0F0E1LL;

void setup() {
  pinMode(RightMotorF, OUTPUT);
  pinMode(RightMotorB, OUTPUT);
  pinMode(LeftMotorF, OUTPUT);
  pinMode(LeftMotorB, OUTPUT);

  Serial.begin(9600);
  radio.begin();
  radio.setChannel(76);
  radio.setDataRate(RF24_1MBPS);
  radio.setPALevel(RF24_PA_LOW);
  radio.setAutoAck(false);
  radio.openReadingPipe(1, pipe);
  radio.startListening();

  printf_begin();
  Serial.println("Motor Alıcı başlatıldı...");
  radio.printDetails();
}

void setMotor(int pinF, int pinB, int speed) {
  speed = constrain(speed, -255, 255);
  if(speed > 0) {
    analogWrite(pinF, speed);
    digitalWrite(pinB, LOW);
  } else if(speed < 0) {
    analogWrite(pinB, -speed);
    digitalWrite(pinF, LOW);
  } else {
    digitalWrite(pinF, LOW);
    digitalWrite(pinB, LOW);
  }
}

void loop() {
  if (radio.available()) {
    Command cmd;
    radio.read(&cmd, sizeof(Command));

    Serial.print("Alındı: ");
    Serial.print(cmd.direction);
    Serial.print(" L:");
    Serial.print(cmd.leftSpeed);
    Serial.print(" R:");
    Serial.println(cmd.rightSpeed);

    // Motorları kontrol et
    setMotor(LeftMotorF, LeftMotorB, cmd.leftSpeed);
    setMotor(RightMotorF, RightMotorB, cmd.rightSpeed);
  }
}
*/
































