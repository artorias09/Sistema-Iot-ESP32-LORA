/*
  RECEPTOR (RX) - MONITORAMENTO DO FORNO

  Função deste ESP32:
  1. Receber por LoRa a temperatura enviada pelo TX.
  2. Criar uma rede Wi-Fi local própria.
  3. Hospedar um dashboard acessível pelo navegador.
  4. Entregar a temperatura e as estatísticas para a página.
  5. Permitir acompanhar, marcar, finalizar e exportar uma corrida.

  Fluxo:
  ESP32 TX -> LoRa -> ESP32 RX -> Wi-Fi local -> navegador/dashboard

  Divisão importante:
  - O ESP32 recebe e mantém a leitura mais recente.
  - O navegador monta o histórico da corrida e desenha o gráfico.
*/

#include <SPI.h>
#include <LoRa.h>
#include <WiFi.h>
#include <WebServer.h>


// ==========================================================
// 1. CONFIGURAÇÃO DO LORA
// ==========================================================
// O RX precisa usar a mesma frequência do TX.
#define LORA_SS    18
#define LORA_RST   14
#define LORA_DIO0  26
#define LORA_FREQ  915E6

// Rede Wi-Fi criada pelo próprio ESP32 receptor.
// ==========================================================
// 2. REDE WI-FI LOCAL
// ==========================================================
// O celular/notebook conecta diretamente nesta rede.
// Não é necessário roteador ou internet para abrir o dashboard.
const char* ssid_ap     = "FornoKelvin";
const char* password_ap = "ALTERE-ESTA-SENHA";


// Servidor HTTP que entrega o dashboard ao navegador.
WebServer server(80);

// Última temperatura válida recebida pelo LoRa.
float lastTemp = NAN;

// Estatísticas acumuladas da corrida atual.
// São zeradas quando o usuário inicia uma nova corrida.
float minTemp =  10000.0;
float maxTemp = -10000.0;
float somaTemp = 0.0;
unsigned long contLeituras = 0;

// ==========================================================
// 3. DASHBOARD
// ==========================================================
// Página completa do dashboard armazenada na memória de programa do ESP32.
// O navegador executa o HTML/CSS/JavaScript abaixo.
const char INDEX_HTML[] PROGMEM = R"=====(
<!DOCTYPE html>
<html>
<head>
  <meta charset="utf-8">
  <title>Dashboard do Forno</title>
  <style>
    body {
      background:#111;
      color:#eee;
      font-family:Arial, sans-serif;
      text-align:center;
      margin:0;
      padding:0;
    }
    .wrap {
      max-width: 980px;
      margin: 20px auto 40px auto;
      padding: 0 10px;
    }
    h1 { margin-top:20px; }
    #temp { font-size:48px; margin:20px 0; }
    #info { margin-bottom:10px; color:#aaa; }
    #canvas {
      background:#222;
      display:block;
      margin:0 auto;
      border:1px solid #444;
      max-width:100%;
    }
    .btns { margin-top:15px; }
    button {
      padding:8px 16px;
      margin:4px 5px;
      border-radius:4px;
      border:1px solid #444;
      background:#333;
      color:#eee;
      cursor:pointer;
    }
    button:hover { background:#555; }
    input[type="number"] {
      padding:4px 8px;
      margin:4px 5px;
      border-radius:4px;
      border:1px solid #444;
      background:#222;
      color:#eee;
      width:140px;
    }
    #marcadorInfo, #timerInfo {
      margin-top:8px;
      font-size:13px;
      color:#bbb;
    }
    .box {
      margin-top: 10px;
      padding: 10px;
      border: 1px solid #333;
      background: #1a1a1a;
      border-radius: 6px;
    }
  </style>
</head>
<body>
  <div class="wrap">
    <h1>Monitoramento do Forno</h1>
    <div id="temp">--.- °C</div>
    <div id="info">Aguardando dados...</div>
    <canvas id="canvas" width="900" height="450"></canvas>

    <div class="box">
      <div id="marcadorInfo">Marcador: nenhum</div>
      <div class="btns">
        <input id="tempoAlvo" type="number" step="0.1" placeholder="Tempo alvo (s)">
        <button onclick="marcarTempo()">Marcar tempo</button>
      </div>
    </div>

    <div class="box">
      <div id="timerInfo">Timer automático: desativado</div>
      <div class="btns">
        <input id="tempoTimer" type="number" step="1" min="1" placeholder="Auto-finalizar em (s)">
        <button onclick="definirTimer()">Definir timer</button>
        <button onclick="cancelarTimer()">Cancelar timer</button>
      </div>
    </div>

    <div class="btns">
      <button onclick="finalizar()">Finalizar corrida</button>
      <button onclick="novaCorrida()">Nova corrida</button>
      <button onclick="baixarImagem()">Baixar imagem (PNG)</button>
      <button onclick="baixarCSV()">Baixar CSV</button>
    </div>
  </div>

  <script>
    // Dados que o navegador guarda durante a corrida.
    let dados = [];
    let tempo = [];
    let t0 = Date.now();
    let corridaAtiva = true;
    let marcadorTempo = null;

    // Controle do encerramento automático da corrida.
    let tempoFinalizacao = null; // em segundos desde t0

    // Busca /data no ESP32 uma vez por segundo e adiciona a leitura à corrida.
    async function atualizar() {
      // A página continua atualizando a tela mesmo depois de finalizar a coleta.
      try {
        const r = await fetch('/data');
        if (!r.ok) return;
        const j = await r.json();
        const t = j.temp;

        const ts = (Date.now() - t0) / 1000.0;

        // Verifica quanto falta para o timer terminar.
        atualizarTimer(ts);

        // Só grava novos pontos enquanto a corrida estiver ativa.
        if (corridaAtiva) {
          document.getElementById('temp').innerText = t.toFixed(2) + ' °C';

          let tempoTotal = ts;
          if (tempo.length > 0) tempoTotal = tempo[tempo.length - 1];

          document.getElementById('info').innerText =
            'Min: ' + j.min.toFixed(2) + ' °C | ' +
            'Max: ' + j.max.toFixed(2) + ' °C | ' +
            'Média: ' + j.media.toFixed(2) + ' °C | ' +
            'Tempo total: ' + tempoTotal.toFixed(1) + ' s';

          dados.push(t);
          tempo.push(ts);
        }

        desenharGrafico();
      } catch(e) {
        console.log('Erro ao buscar dados:', e);
      }
    }

    // Controla a contagem regressiva e encerra a coleta quando o tempo acaba.
    function atualizarTimer(ts) {
      const timerInfo = document.getElementById('timerInfo');

      if (tempoFinalizacao === null) {
        timerInfo.innerText = 'Timer automático: desativado';
        return;
      }

      const restante = tempoFinalizacao - ts;

      if (corridaAtiva && restante <= 0) {
        corridaAtiva = false;
        timerInfo.innerText = 'Timer automático: corrida finalizada em ' + tempoFinalizacao.toFixed(1) + ' s';
        alert('Corrida finalizada automaticamente pelo timer.');
        return;
      }

      if (corridaAtiva) {
        timerInfo.innerText =
          'Timer automático: finaliza em ' + tempoFinalizacao.toFixed(1) +
          ' s | restante: ' + Math.max(0, restante).toFixed(1) + ' s';
      } else {
        timerInfo.innerText =
          'Timer automático: corrida finalizada em ' + tempoFinalizacao.toFixed(1) + ' s';
      }
    }

    // Redesenha o gráfico usando os dados guardados no navegador.
    function desenharGrafico() {
      const c = document.getElementById('canvas');
      const ctx = c.getContext('2d');
      const w = c.width;
      const h = c.height;

      ctx.fillStyle = '#222';
      ctx.fillRect(0, 0, w, h);

      if (dados.length < 2) return;

      let min = Math.min(...dados);
      let max = Math.max(...dados);
      if (min === max) { min -= 1; max += 1; }

      const margemEsq = 70;
      const margemDir = 20;
      const margemTop = 15;
      const margemBottom = 50;  // margem visual; os dados continuam sem filtragem

      const grafLarg = w - margemEsq - margemDir;
      const grafAlt  = h - margemTop - margemBottom;

      const n = dados.length;
      const tMin = tempo[0];
      const tMax = tempo[n - 1];
      let span = tMax - tMin;
      if (span <= 0) span = 1;

      // Eixos
      ctx.strokeStyle = '#888';
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.moveTo(margemEsq, margemTop);
      ctx.lineTo(margemEsq, margemTop + grafAlt);
      ctx.lineTo(margemEsq + grafLarg, margemTop + grafAlt);
      ctx.stroke();

      // Marcações do eixo Y (temperatura).
      const numYTicks = 5;
      ctx.fillStyle = '#ccc';
      ctx.font = '12px Arial';
      ctx.textAlign = 'right';
      ctx.textBaseline = 'middle';

      for (let k = 0; k <= numYTicks; k++) {
        const frac = k / numYTicks;
        const yVal = max - frac * (max - min);
        const yPix = margemTop + frac * grafAlt;

        ctx.strokeStyle = '#444';
        ctx.beginPath();
        ctx.moveTo(margemEsq, yPix);
        ctx.lineTo(margemEsq + grafLarg, yPix);
        ctx.stroke();

        ctx.strokeStyle = '#666';
        ctx.beginPath();
        ctx.moveTo(margemEsq - 5, yPix);
        ctx.lineTo(margemEsq, yPix);
        ctx.stroke();

        ctx.fillStyle = '#ccc';
        ctx.fillText(yVal.toFixed(1) + '°C', margemEsq - 8, yPix);
      }

      // Marcações do eixo X (tempo).
      const numXTicks = 5;
      ctx.textAlign = 'center';
      ctx.textBaseline = 'top';
      for (let k = 0; k <= numXTicks; k++) {
        const frac = k / numXTicks;
        const tVal = tMin + frac * span;
        const x = margemEsq + frac * grafLarg;

        ctx.strokeStyle = '#444';
        ctx.beginPath();
        ctx.moveTo(x, margemTop);
        ctx.lineTo(x, margemTop + grafAlt);
        ctx.stroke();

        ctx.strokeStyle = '#666';
        ctx.beginPath();
        ctx.moveTo(x, margemTop + grafAlt);
        ctx.lineTo(x, margemTop + grafAlt + 5);
        ctx.stroke();

        ctx.fillStyle = '#ccc';
        ctx.fillText(tVal.toFixed(0) + 's', x, margemTop + grafAlt + 8);
      }

      // Desenha a curva temperatura x tempo.
      ctx.strokeStyle = '#ff5555';
      ctx.lineWidth = 2;
      ctx.beginPath();

      for (let i = 0; i < n; i++) {
        const normX = (tempo[i] - tMin) / span;
        const x = margemEsq + normX * grafLarg;

        const normY = (dados[i] - min) / (max - min);
        const y = margemTop + grafAlt - normY * grafAlt;

        if (i === 0) ctx.moveTo(x, y);
        else ctx.lineTo(x, y);
      }
      ctx.stroke();

      // Mostra no gráfico o ponto mais próximo do tempo escolhido.
      let marcadorInfo = 'Marcador: nenhum';

      if (marcadorTempo !== null && n > 0) {
        if (marcadorTempo >= tMin && marcadorTempo <= tMax) {
          let idxMaisProx = 0;
          let melhorErro = Math.abs(tempo[0] - marcadorTempo);

          for (let i = 1; i < n; i++) {
            const erro = Math.abs(tempo[i] - marcadorTempo);
            if (erro < melhorErro) {
              melhorErro = erro;
              idxMaisProx = i;
            }
          }

          const tP = tempo[idxMaisProx];
          const tempP = dados[idxMaisProx];

          const normX = (tP - tMin) / span;
          const xP = margemEsq + normX * grafLarg;

          const normY = (tempP - min) / (max - min);
          const yP = margemTop + grafAlt - normY * grafAlt;

          // Linha vertical indicando o instante marcado.
          ctx.strokeStyle = '#00ffaa';
          ctx.lineWidth = 1;
          ctx.beginPath();
          ctx.moveTo(xP, margemTop);
          ctx.lineTo(xP, margemTop + grafAlt);
          ctx.stroke();

          // Ponto exato da leitura selecionada.
          ctx.fillStyle = '#00ffaa';
          ctx.beginPath();
          ctx.arc(xP, yP, 4, 0, 2 * Math.PI);
          ctx.fill();

          // Texto com tempo e temperatura do ponto.
          const label = tP.toFixed(1) + 's, ' + tempP.toFixed(1) + '°C';
          ctx.font = '12px Arial';
          ctx.textAlign = 'left';
          ctx.textBaseline = 'bottom';

          let labelX = xP + 6;
          let labelY = yP - 4;
          if (labelY < margemTop + 14) labelY = yP + 16;

          const labelWidth = ctx.measureText(label).width;
          if (labelX + labelWidth > margemEsq + grafLarg) {
            labelX = xP - labelWidth - 8;
          }

          ctx.fillStyle = 'rgba(0,0,0,0.65)';
          ctx.fillRect(labelX - 3, labelY - 13, labelWidth + 6, 16);

          ctx.fillStyle = '#00ffaa';
          ctx.fillText(label, labelX, labelY);

          marcadorInfo =
            'Marcador: t alvo = ' + marcadorTempo.toFixed(1) + ' s | ' +
            'ponto mais próximo: ' + tP.toFixed(1) + ' s, ' + tempP.toFixed(2) + ' °C';
        } else {
          marcadorInfo =
            'Marcador: ' + marcadorTempo.toFixed(1) + ' s (fora do intervalo da corrida)';
        }
      }

      document.getElementById('marcadorInfo').innerText = marcadorInfo;
    }

    // Lê o tempo digitado pelo usuário e cria um marcador no gráfico.
    function marcarTempo() {
      const val = parseFloat(document.getElementById('tempoAlvo').value);
      if (isNaN(val)) marcadorTempo = null;
      else marcadorTempo = val;
      desenharGrafico();
    }

    // Define em quantos segundos a corrida deve parar automaticamente.
    function definirTimer() {
      const val = parseFloat(document.getElementById('tempoTimer').value);
      if (isNaN(val) || val <= 0) {
        tempoFinalizacao = null;
        document.getElementById('timerInfo').innerText = 'Timer automático: valor inválido';
        return;
      }
      tempoFinalizacao = val;
      document.getElementById('timerInfo').innerText =
        'Timer automático: finaliza em ' + tempoFinalizacao.toFixed(1) + ' s';
    }

    // Desliga o encerramento automático.
    function cancelarTimer() {
      tempoFinalizacao = null;
      document.getElementById('timerInfo').innerText = 'Timer automático: desativado';
    }

    // Para de adicionar novos pontos, mas mantém os dados na tela para exportação.
    function finalizar() {
      corridaAtiva = false;
      alert('Corrida finalizada. Baixe PNG e CSV para registrar.');
    }

    // Limpa os dados do navegador e pede ao ESP32 para zerar as estatísticas.
    async function novaCorrida() {
      corridaAtiva = false;
      dados = [];
      tempo = [];
      t0 = Date.now();
      marcadorTempo = null;
      tempoFinalizacao = null;

      try { await fetch('/reset'); } catch(e) {}

      corridaAtiva = true;
      document.getElementById('info').innerText = 'Nova corrida iniciada. Aguardando dados...';
      document.getElementById('marcadorInfo').innerText = 'Marcador: nenhum';
      document.getElementById('timerInfo').innerText = 'Timer automático: desativado';
      document.getElementById('temp').innerText = '--.- °C';
    }

    // Salva o gráfico atual como arquivo PNG.
    function baixarImagem() {
      const c = document.getElementById('canvas');
      const link = document.createElement('a');
      link.href = c.toDataURL('image/png');
      const now = new Date();
      const ts = now.toISOString().replace(/[:.]/g, '-');
      link.download = 'forno_corrida_' + ts + '.png';
      document.body.appendChild(link);
      link.click();
      document.body.removeChild(link);
    }

    // Salva todas as leituras da corrida em CSV: tempo e temperatura.
    function baixarCSV() {
      if (dados.length === 0) return;
      let csv = "tempo_s,temp_c\n";
      for (let i = 0; i < dados.length; i++) {
        csv += tempo[i].toFixed(2) + "," + dados[i].toFixed(2) + "\n";
      }
      const blob = new Blob([csv], {type: "text/csv"});
      const url = URL.createObjectURL(blob);
      const a = document.createElement('a');
      const now = new Date();
      const ts = now.toISOString().replace(/[:.]/g, '-');
      a.href = url;
      a.download = "forno_corrida_" + ts + ".csv";
      document.body.appendChild(a);
      a.click();
      document.body.removeChild(a);
      URL.revokeObjectURL(url);
    }

    // Chama atualizar() a cada 1 segundo.
    setInterval(atualizar, 1000);
  </script>
</body>
</html>
)=====";

// ==========================================================
// 4. ROTAS DO SERVIDOR WEB
// ==========================================================
// "/" entrega a página do dashboard.
void handleRoot() {
  server.send_P(200, "text/html", INDEX_HTML);
}

// "/data" é chamada pelo JavaScript a cada segundo.
// Ela devolve a leitura atual e as estatísticas em formato JSON.
void handleData() {
  float tempC = isnan(lastTemp) ? 0.0 : lastTemp;

  if (!isnan(lastTemp)) {
    if (tempC < minTemp) minTemp = tempC;
    if (tempC > maxTemp) maxTemp = tempC;
    somaTemp += tempC;
    contLeituras++;
  }

  float media = (contLeituras > 0) ? (somaTemp / contLeituras) : 0.0;

  String json = "{";
  json += "\"temp\":"  + String(isnan(lastTemp) ? 0.0 : tempC, 2) + ",";
  json += "\"min\":"   + String(minTemp, 2) + ",";
  json += "\"max\":"   + String(maxTemp, 2) + ",";
  json += "\"media\":" + String(media, 2);
  json += "}";

  server.send(200, "application/json", json);
}

// "/reset" zera as estatísticas do ESP32 quando uma nova corrida começa.
void handleReset() {
  minTemp =  10000.0;
  maxTemp = -10000.0;
  somaTemp = 0.0;
  contLeituras = 0;
  server.send(200, "text/plain", "OK");
}


// ==========================================================
// 5. INICIALIZAÇÃO DO RECEPTOR
// ==========================================================
void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println();
  Serial.println("=== RX: Heltec Lab (LoRa + AP + Dashboard) ===");

  // --------------------------------------------------------
  // ETAPA 1 - Iniciar o rádio LoRa
  // --------------------------------------------------------
  LoRa.setPins(LORA_SS, LORA_RST, LORA_DIO0);
  if (!LoRa.begin(LORA_FREQ)) {
    Serial.println("ERRO: LoRa.begin() falhou no RX!");
    while (1) { delay(1000); }
  }
  Serial.println("LoRa RX iniciado.");

  
  // --------------------------------------------------------
  // ETAPA 2 - Criar a rede Wi-Fi local
  // --------------------------------------------------------
  // O endereço 192.168.4.1 será o endereço do dashboard.
  IPAddress local_ip(192,168,4,1);
  IPAddress gateway(192,168,4,1);
  IPAddress subnet(255,255,255,0);

  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(local_ip, gateway, subnet);
  WiFi.softAP(ssid_ap, password_ap);

  Serial.print("SSID: "); Serial.println(ssid_ap);
  // Senha não exibida no monitor serial.
  Serial.print("IP AP: "); Serial.println(WiFi.softAPIP());

 
  // --------------------------------------------------------
  // ETAPA 3 - Ligar as rotas do servidor
  // --------------------------------------------------------
  // "/"      -> página do dashboard
  // "/data"  -> temperatura + estatísticas
  // "/reset" -> zera as estatísticas
  server.on("/", handleRoot);
  server.on("/data", handleData);
  server.on("/reset", handleReset);
  server.begin();
  Serial.println("Servidor HTTP com dashboard iniciado.");
}


// ==========================================================
// 6. LOOP PRINCIPAL
// ==========================================================
// O RX faz duas tarefas continuamente:
// A) procura novos pacotes LoRa;
// B) atende as requisições do navegador.
void loop() {
  // --------------------------------------------------------
  // TAREFA A - Ver se chegou uma nova temperatura por LoRa
  // --------------------------------------------------------
  int packetSize = LoRa.parsePacket();
  if (packetSize) {
    // O TX enviou a temperatura como texto.
    // Aqui juntamos os bytes recebidos novamente em uma String.
    String payload = "";
    while (LoRa.available()) {
      payload += (char)LoRa.read();
    }

    // Converte o texto recebido para número e guarda como leitura atual.
    float t = payload.toFloat();
    lastTemp = t;

    Serial.print("RX Temp LoRa: ");
    Serial.println(t, 2);
  }

  // --------------------------------------------------------
  // TAREFA B - Atender quem estiver usando o dashboard
  // --------------------------------------------------------
  server.handleClient();
}
