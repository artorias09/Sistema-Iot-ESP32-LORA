#include <SPI.h>
#include <LoRa.h>
#include <max6675.h>

// ------
#define MAX_SCK  13
#define MAX_CS   17
#define MAX_SO   32

MAX6675 tc(MAX_SCK, MAX_CS, MAX_SO);

// -------
#define LORA_SS    18
#define LORA_RST   14
#define LORA_DIO0  26
#define LORA_FREQ  915E6

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println();
  Serial.println("=== TX: Heltec Forno (MAX6675 -> LoRa) ===");

  // Inicializa LoRa
  LoRa.setPins(LORA_SS, LORA_RST, LORA_DIO0);
  if (!LoRa.begin(LORA_FREQ)) {
    Serial.println("ERRO: LoRa.begin() falhou no TX!");
    while (1) {
      delay(1000);
    }
  }
  Serial.println("LoRa TX iniciado.");
}

void loop() {
  // Lê t
  float t = tc.readCelsius();

  // Debug Serial
  Serial.print("TX Temp: ");
  Serial.print(t);
  Serial.println(" C");

  // Envia via Lo
  LoRa.beginPacket();
  LoRa.print(t, 2);
  LoRa.endPacket();

  delay(1000); 
}
