/*
  TRANSMISSOR (TX) - MONITORAMENTO DO FORNO

  Função deste ESP32:
  1. Ler a temperatura pelo termopar tipo K usando o MAX6675.
  2. Mostrar a leitura no Serial Monitor para conferência.
  3. Enviar a temperatura por LoRa para o ESP32 receptor.

  Fluxo:
  Termopar -> MAX6675 -> ESP32 TX -> LoRa -> ESP32 RX
*/

#include <SPI.h>
#include <LoRa.h>
#include <max6675.h>


// ==========================================================
// 1. TERMOPAR / MAX6675
// ==========================================================
// Pinos usados para comunicação entre o ESP32 e o MAX6675.
#define MAX_SCK  13
#define MAX_CS   17
#define MAX_SO   32

// Objeto que faz a leitura do termopar.
MAX6675 tc(MAX_SCK, MAX_CS, MAX_SO);


// ==========================================================
// 2. RÁDIO LORA
// ==========================================================
// Pinos do módulo LoRa da placa Heltec.
#define LORA_SS    18
#define LORA_RST   14
#define LORA_DIO0  26

// Frequência usada na comunicação entre TX e RX.
#define LORA_FREQ  915E6


void setup() {
  // Serial serve só para acompanhar o funcionamento pelo computador.
  Serial.begin(115200);
  delay(500);

  Serial.println();
  Serial.println("=== TX: Forno | MAX6675 -> LoRa ===");

  // Informa à biblioteca quais pinos pertencem ao LoRa.
  LoRa.setPins(LORA_SS, LORA_RST, LORA_DIO0);

  // Tenta iniciar o rádio.
  // Se falhar, o programa para aqui para não fingir que está transmitindo.
  if (!LoRa.begin(LORA_FREQ)) {
    Serial.println("ERRO: LoRa nao iniciou no TX.");

    while (1) {
      delay(1000);
    }
  }

  Serial.println("LoRa TX iniciado.");
}


void loop() {
  // --------------------------------------------------------
  // ETAPA 1 - Ler a temperatura
  // --------------------------------------------------------
  // O MAX6675 converte o sinal do termopar e devolve a temperatura em °C.
  float t = tc.readCelsius();


  // --------------------------------------------------------
  // ETAPA 2 - Conferir a leitura no Serial Monitor
  // --------------------------------------------------------
  // Isso não interfere na transmissão. É apenas diagnóstico.
  Serial.print("Temperatura TX: ");
  Serial.print(t);
  Serial.println(" C");


  // --------------------------------------------------------
  // ETAPA 3 - Enviar a leitura por LoRa
  // --------------------------------------------------------
  // Cada pacote leva somente o valor da temperatura com 2 casas decimais.
  LoRa.beginPacket();
  LoRa.print(t, 2);
  LoRa.endPacket();


  // Uma leitura/transmissão por segundo.
  delay(1000);
}
