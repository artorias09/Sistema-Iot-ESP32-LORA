# Sistema IoT ESP32–LoRa para monitoramento térmico de forno tubular

**Kelvin Thiago de Oliveira — Engenharia Física, EEL-USP**

Sistema de instrumentação experimental para aquisição remota de temperatura durante tratamentos térmicos. Desenvolvido no contexto de pesquisa em materiais para baterias de íons de sódio.

## Arquitetura

Termopar K → MAX6675 → ESP32 TX → LoRa 915 MHz → ESP32 RX → Wi-Fi local → navegador.

O transmissor envia a temperatura em graus Celsius como texto decimal com duas casas, com intervalo nominal de 1 s (mais o tempo de processamento e transmissão). O receptor mantém a última leitura e hospeda um dashboard HTML/CSS/JavaScript, sem necessidade de internet.

## Firmware

- [Transmissor comentado](firmware/transmitter/transmitter.ino)
- [Receptor comentado com dashboard](firmware/receiver/receiver.ino)
- Os dois arquivos históricos na raiz foram preservados.

### Hardware e pinagem dos firmwares comentados

| Interface | Sinal | GPIO |
|---|---|---:|
| MAX6675 (TX) | SCK | 13 |
| MAX6675 (TX) | CS | 17 |
| MAX6675 (TX) | SO | 32 |
| LoRa (TX/RX) | SS | 18 |
| LoRa (TX/RX) | RST | 14 |
| LoRa (TX/RX) | DIO0 | 26 |

Placas Heltec WiFi LoRa 32 V2 (ESP32). Verifique a configuração SPI da variante selecionada e a compatibilidade elétrica do módulo antes de conectar. Use antena adequada e observe os requisitos locais de radiofrequência.

## Instalação

1. Instale o Arduino IDE, suporte ESP32 e bibliotecas LoRa (Sandeep Mistry) e MAX6675 (compatível com max6675.h).
2. Abra cada sketch em sua própria pasta e selecione a placa correspondente.
3. Configure uma senha Wi-Fi local própria no receptor antes da gravação.
4. Grave TX e RX separadamente, conecte o sensor e as antenas, ligue os módulos.
5. Conecte-se à rede FornoKelvin e abra http://192.168.4.1 no navegador.

## Dashboard

- Curva temperatura × tempo, leitura atual, mínima, máxima e média.
- Marcador temporal, timer e gerenciamento de corridas.
- Exportação CSV (tempo_s,temp_c) e PNG.
- HTTP: / (interface), /data (JSON), /reset (reinicialização de estatísticas).

## Histórico experimental

Registros do projeto documentam comunicação entre ambientes separados por aproximadamente 62 m, corrida de cerca de 17 h e operação contínua superior a uma semana. Esses registros são históricos; os dados brutos não estão incluídos nesta publicação e não foram repetidos nesta revisão.

## Limitações

O firmware recuperado preserva a lógica histórica. O histórico fica na memória do navegador; recarregar ou fechar a página pode perder a corrida. A consulta HTTP pode repetir a última leitura quando não houver pacote novo, e as estatísticas dependem das consultas. O código não implementa validação robusta de payload, indicação de perda de comunicação ou persistência de dados. A taxa não constitui garantia de amostragem determinística. A senha do AP foi substituída por um valor de configuração e sua impressão serial removida na versão comentada publicada. Os arquivos históricos podem conter configurações de demonstração antigas.

O sistema é destinado ao monitoramento experimental, não ao controle do aquecimento nem à proteção de segurança do forno. Não substitui sensores, controladores ou intertravamentos independentes.

A variante posterior com Flask não foi recuperada integralmente e não faz parte desta versão. Não houve nova compilação ou validação em hardware nesta publicação.
