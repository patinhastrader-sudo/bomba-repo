/*
  BOMBA V51.27-R2 - RA-02 (TIMER SEM CORTE POR AUSENCIA LORA) (NVS + OTA ASSINADA) SX1278 + PYTHON/TELEGRAM + GITHUB OTA
  Base revisada: V51.09 (controle e seguranca) + V51.07 (LoRa).

  Versao operacional: MOTOR PODE LIGAR apos comando autorizado; exige boias fisicas independentes.
  No grupo: sete botoes /ligar, /desligar, /status, /manual,
  /automatico, -5, +5; somente dono altera modo, timer ou liga.
  No privado: /diagnostico inclui informacoes de radio, falhas e OTA.

  Compatibilidade caixa V26.76: 433 MHz, SF12, BW125k, CR4/5,
  sync word 0x12, CRC desabilitado, strings VAZIO/MEIO/CHEIO.

  O LoRa monitora e CHEIO desliga no AUTO. Partida automatica por VAZIO requer
  autorizar /auto APOS CADA REBOOT (e depois de qualquer parada/trava),
  2 pacotes VAZIO separados por pelo menos 8s e LoRa recente.
  O Python tambem pode enviar /nivel ... e /ligar pelo Telegram.
  A bomba so pode ligar com nivel RECENTE (LoRa ou Python). CHEIO bloqueia
  salvo no MANUAL temporario para uso fora da caixa, com saida de agua segura.
  Durante o bombeamento, falha de nivel por 90s gera AVISO, sem desligar.
  Nova partida continua exigindo nivel recente.

  Atualizacao GitHub: clientes HTTPS separados; nenhum envio ao Telegram
  enquanto o arquivo BIN esta aberto. Suporta nova tentativa controlada
  apos falha, mantendo a bomba desligada/travada.

  V51.11: fila de Telegram com limite de reenvios e descarte de erro
  permanente; status OTA protegido entre nucleos por buffer fixo;
  lastTG permanece em RAM para comandos comuns, com persistencia NVS
  apenas na sincronizacao inicial e antes de comandos operacionais criticos.

  V51.12: voltou o aviso SISTEMA ONLINE (boot real), o primeiro sinal
  LoRa valido e o /status em grupos. O aviso so e montado apos obter IP.
  Falhas SPI detalhadas e motivo do reset ficam apenas no privado. O grupo
  recebe uma mensagem ONLINE limpa e pode solicitar /status.

  V51.13: IP comparado diretamente como IPAddress; estado da rede so
  e consultado para avisos enquanto houver notificacoes pendentes.
  Teclado rapido privado: nao alterado nesta revisao.

  V51.14: contador de pacotes LoRa VALIDOS nos relatorios operacionais
  (grupo, privado e boot). O contador reinicia a cada boot.

  V51.15: relatorio LoRa em uma so linha, como na V50.97:
  "LoRa: OK (25 pct | -105 dBm)" somente com pacote valido recente.
  Pacotes = recebidos na bomba desde o boot; RSSI = do ULTIMO pacote
  valido. Quando nao ha recepcao recente, nao exibir OK.
  V51.16: firmware operacional unico. Partida automatica LoRa disponivel,
  mas nunca rearmada automaticamente apos reinicio/desligamento/trava.
  Check de WiFi recente para partida e protecao contra duplicatas VAZIO.
  Mantidos relatorios HTML do grupo e OTA com conexoes HTTPS separadas.

  ATENCAO: boia fisica independente de nivel maximo e protecoes contra
  funcionamento a seco / sobretensao sao indispensaveis. O software e
  os 35 minutos NAO substituem essas protecoes. Validar com carga isolada.
*/

// V51.24-R1: Removida APENAS a parada automatica por 90s sem nivel durante
// bombeamento. Mantidos bloqueio de nova partida sem nivel recente, parada
// ao receber CHEIO, timer de 5 a 35 min, watchdog, Wi-Fi, comando manual,
// LoRa, OTA assinada e credenciais via NVS.
// O timer NAO substitui boia maxima e protecao contra funcionamento a seco.

// V51.25-R1: motivo da recusa de /ligar, manual temporario (15 min),
// retorno desarmado ao AUTO e politica unica de nivel nas duas verificacoes.
// Na V51.25-R1, a sobreposicao de CHEIO em manual veio desabilitada.
// Nunca substituir corte fisico independente por timer ou software.
// V51.26-R1: usuario esclareceu uso manual da mangueira desviada da caixa
// (ex.: lavar carro). /manual + /ligar permite CHEIO durante a janela
// de 15 min. AUTO continua bloqueando CHEIO; LoRa/Python registram CHEIO real.
// Exige saida de agua segura, supervisao presencial e protecoes fisicas
// independentes apropriadas; jamais contornar protecao fisica do quadro.
// Revisao estatica; firmware completo nao compilado nem validado em hardware.

// V51.27-R2 CANDIDATA: R005 + diagnostico observacional R013 + auditoria R015.
// RX_SINGLE, pinagem, RF e recuperacao do radio preservados.
// Nao instalar antes de auditoria, compilacao e bancada com potencia isolada.
#include <Arduino.h>
#include <time.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <SPI.h>
#include <LoRa.h>
#include <ArduinoOTA.h>
#include <Update.h>
#include <Preferences.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <string.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>
#include <esp_arduino_version.h>
#if !defined(ESP_ARDUINO_VERSION_MAJOR) || ESP_ARDUINO_VERSION_MAJOR < 3
#error "BOMBA OTA assinada exige Arduino-ESP32 Core 3.x (workflow: 3.3.8)"
#endif

// ====== CONFIGURACAO (herdada da V51.07) ======
static const char* WIFI_SSID = nullptr;
static const char* WIFI_SENHA = nullptr;
static const char* TG_TOKEN = nullptr;
static const char* TG_GRUPO = "-1003732320316";
static const char* TG_PRIVADO = "361084988";
static const char* BIN_GITHUB =
  "https://raw.githubusercontent.com/patinhastrader-sudo/bomba-repo/main/Bomba.ino.bin";

// RADIO RA-02: nova ligacao informada em 28/11/2026.
// ATENCAO: GPIO5 e pino de strapping no ESP32; verificar boot com o
// modulo conectado. Nunca ligar o RA-02 em 5V.
static const uint8_t PIN_NSS = 22, PIN_RST = 32, PIN_DIO0 = 23;
static const uint8_t PIN_SCK = 5, PIN_MISO = 18, PIN_MOSI = 19;
static const uint32_t REINICIAR_RADIO_SEM_PACOTES_MS = 120000UL;
static const uint32_t INTERVALO_RECUPERACAO_RADIO_MS = 120000UL;
static const uint8_t MAX_RECUPERACOES_RADIO = 3;
// 90 s valem para VALIDAR novas partidas e mostrar nivel/sinal antigo.
// Uma bomba JA LIGADA nao desliga apenas por falta de atualizacao LoRa/Python.
// O timer e as protecoes fisicas independentes continuam indispensaveis.
static const uint32_t MAX_IDADE_NIVEL_MS = 90000UL;

// Partida autonoma exige /auto autenticado, 2 NOVOS VAZIO separados por 8 s,
// nivel/Wi-Fi recentes, timer e segurancas livres. NUNCA parte no boot.
// Se nao houver boia de corte independente, DESATIVE o acionamento fisico.
static const bool PARTIDA_AUTOMATICA_LORA = true;

// Somente para instalacao COM boia de corte maximo e protecao contra seco.
static const bool PERMITIR_ACIONAMENTO_FISICO = true; // APENAS COM PROTECAO FISICA INDEPENDENTE

static const uint8_t PIN_LIGAR = 26; // Rele ativo em LOW; desligado HIGH
static const uint8_t PIN_FREIO = 27; // HIGH ao ligar; LOW desligado
// O timer configuravel nunca ultrapassa o teto de seguranca historico: 35 min.
static const uint32_t TIMER_MAXIMO_PERMITIDO_MS = 35UL * 60000UL;
static const uint32_t TIMER_MINIMO_PERMITIDO_MS = 5UL * 60000UL;
static const uint32_t PASSO_TIMER_MS = 5UL * 60000UL;
static const uint32_t LIMITE_LOOP_PARADO_MS = 5000UL;
static const uint32_t LIMITE_SEM_WIFI_MS = 90000UL; // sem canal de /desligar
static const uint32_t PRAZO_CONFIRMA_OTA_MS = 60000UL;
static const uint8_t MAX_TENTATIVAS_TELEGRAM = 5;
static const uint32_t INTERVALO_REENVIO_TELEGRAM_MS = 3000UL;
static const uint32_t INTERVALO_REENVIO_429_MS = 30000UL;

// O Telegram guarda o ultimo teclado recebido por chat.
// Privado: teclado completo; grupo: exatamente 7 botoes operacionais.
// /ligar, /manual, /automatico, -5 e +5 somente pelo dono autorizado.
// /status e /desligar podem ser enviados por membros do grupo autorizado.
// /confirmar_ota permanece fora do teclado, exigindo digitacao no privado.
static const char* TECLADO_PRIVADO = R"KBD({"keyboard":[
 ["/ligar","/desligar"],
 ["/status","/diagnostico"],
 ["/auto","/manual"],
 ["-5 min","+5 min"],
 ["/rearmar","/lora"],
 ["/atualizar"],
 ["/cancelar_ota"]
 ],"resize_keyboard":true,"is_persistent":true})KBD";
// Teclado visivel a TODOS os participantes do grupo; autorizacao e validada
// no servidor do ESP32 pelo ID do remetente, nao pela visibilidade do botao.
static const char* TECLADO_GRUPO = R"KBD({"keyboard":[
 ["/ligar","/desligar"],
 ["/status","/manual"],
 ["/automatico"],
 ["-5","+5"]
 ],"resize_keyboard":true,"is_persistent":true})KBD";

struct MsgRede { char chat[24]; char texto[1024]; };
struct ComandoRede { char chat[24]; char texto[80]; uint32_t recebidoMs; uint32_t dataTelegram; };
static QueueHandle_t filaSaida = nullptr;
static QueueHandle_t filaComandos = nullptr;
static Preferences prefs;
static Preferences prefsTimer;
static bool prefsTimerPronta = false;
static portMUX_TYPE motorMux = portMUX_INITIALIZER_UNLOCKED;
static portMUX_TYPE otaTextoMux = portMUX_INITIALIZER_UNLOCKED;

static volatile bool motorLigado = false;
// Intertravamento durante sequencia normal de parada (50 ms fora do lock).
static volatile bool sequenciaDesligamento = false;
static volatile bool travaSeguranca = false;
static bool falhaFatalSetup = false; // nao rearmavel por Telegram
static volatile bool bloqueioOTA = false;
static volatile bool tripAssincrono = false;
static volatile uint8_t motivoTrip = 0; // 1 timer; 2 loop; 3 OTA; 4 WiFi; 5 manual
static volatile uint32_t inicioMotorMs = 0;
static volatile uint32_t ultimoLoopMs = 0;
static volatile uint32_t ultimoWifiOkMs = 0;
static volatile uint32_t ultimoNivelAtualizadoMs = 0;
static volatile uint32_t timerEscolhidoMs = TIMER_MAXIMO_PERMITIDO_MS;
static volatile bool otaGithubSolicitada = false;
static volatile bool otaEmCurso = false;
static bool otaArduinoEmCurso = false; // callbacks ArduinoOTA, somente loop

// Exclusivamente o loop principal acessa o SPI e a biblioteca LoRa.
static bool radioPronto = false;
static bool radioJaIniciado = false;
static uint32_t ultimoInicioRadioMs = 0;
static uint32_t ultimoPacoteLoRaMs = 0;
static uint32_t recuperacoesRadio = 0;
static uint32_t tentativasRadio = 0;
static uint32_t falhasRadio = 0;
static uint32_t pacotesLoRaValidos = 0;
static uint32_t pacotesLoRaInvalidos = 0;
static uint32_t totalVaziosConsecutivos = 0;
static uint32_t ultimoVazioAutoMs = 0;
static volatile bool autoLoRaArmado = false; // Sempre falso apos reinicio.
static int ultimoRSSI = 0;
static float ultimoSNR = 0.0f;
// Exclusivos do loop (incluindo setup). IRQ amostrada, NAO contagem integral.
struct AmostraRadio {
  uint32_t consultas, positivos, zeros, amostras, versaoRuim, modoRuim, configRuim;
  uint32_t irqTimeout, irqRxDone, irqCrc, irqHeader, amostrasRSSI;
  uint32_t instanteMs, instanteRSSIMs;
  uint8_t versao, modo, frf[3], modem[3], sync, irq;
  int16_t rssiUlt, rssiMin, rssiMax;
};
static AmostraRadio diagRadio[2] = {}; // 0 parado, 1 ligado (comando)
static uint32_t ultimaAmostraRadioMs = 0;
static bool amostraRadioFeita = false;
static uint32_t tentativaAutoMs[3] = {}; // mesma cota original; uptime ms
static uint32_t tentativaManualRadioMs = 0;
static bool tentativaManualRadioFeita = false;
static bool baselineRadioValida = false;
static uint8_t baselineRadio[7] = {}; // FRF, modem, sync

// Escrito na tarefa de rede (Core 0), lido no loop (Core 1).
// Copias atomicas curtas sob portMUX, sem String/heap dentro do trecho critico.
static char ultimoErroOTA[160] = "NENHUM";

void definirUltimoErroOTA(const String &texto) {
  char copia[sizeof(ultimoErroOTA)] = {};
  texto.toCharArray(copia, sizeof(copia));
  portENTER_CRITICAL(&otaTextoMux);
  memcpy(ultimoErroOTA, copia, sizeof(ultimoErroOTA));
  portEXIT_CRITICAL(&otaTextoMux);
}
String lerUltimoErroOTA() {
  char copia[sizeof(ultimoErroOTA)] = {};
  portENTER_CRITICAL(&otaTextoMux);
  memcpy(copia, ultimoErroOTA, sizeof(ultimoErroOTA));
  portEXIT_CRITICAL(&otaTextoMux);
  copia[sizeof(copia)-1] = '\0';
  return String(copia);
}

// Escritos pelo loop, lidos tambem pela tarefa de seguranca sob motorMux.
static volatile bool modoManual = false;
static volatile uint32_t inicioModoManualMs = 0;
static const uint32_t DURACAO_MANUAL_MS = 15UL * 60000UL;
// Excecao APENAS para /manual autorizado, com mangueira desviada da caixa
// e supervisao. Nao desativa boia fisica, termico, protecao contra seco
// ou demais cortes. O firmware nao confirma fisicamente o destino da agua.
static const bool SOBREPOR_CHEIO_MANUAL = true;

bool manualDentroPrazo() {
  return modoManual &&
    (uint32_t)(millis() - inicioModoManualMs) < DURACAO_MANUAL_MS;
}
bool ignorarCheioManual() {
  return SOBREPOR_CHEIO_MANUAL && manualDentroPrazo();
}
uint32_t manualRestanteSeg() {
  if (!modoManual) return 0;
  uint32_t decorrido = (uint32_t)(millis() - inicioModoManualMs);
  return decorrido >= DURACAO_MANUAL_MS ? 0 :
      (DURACAO_MANUAL_MS - decorrido + 999UL) / 1000UL;
}
static bool otaArduinoPronto = false;
static bool confirmacaoOTA = false;
static uint32_t confirmacaoOTAInicio = 0;
static long telegramId = 0;
static String ultimaRazao = "INICIALIZACAO";
static String motivoBoot = "DESCONHECIDO";
static bool bootPrivadoEnfileirado = false;
static bool bootGrupoEnfileirado = false;
static bool primeiroPacoteAvisoPendente = false;
static bool primeiroPacoteCapturado = false;
static String primeiroPacoteTexto = "";
static volatile uint32_t statusGrupoProcessados = 0;
static volatile bool telegramSincronizado = false;
// Alerta sem desligamento: apenas uma notificacao por episodio de sinal antigo.
// Controlado no loop principal, sem uso de rede na tarefa de seguranca.
static bool avisoNivelAntigoEnviado = false;

const char* descreverMotivoBoot() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "Energia Religada (Power-On)";
    case ESP_RST_EXT: return "Botao Reset Externo";
    case ESP_RST_SW: return "Software/OTA";
    case ESP_RST_PANIC: return "Excecao / Crash";
    case ESP_RST_INT_WDT: return "Watchdog de Interrupcao";
    case ESP_RST_TASK_WDT: return "Watchdog de Tarefa Travada";
    case ESP_RST_WDT: return "Watchdog";
    case ESP_RST_BROWNOUT: return "Queda de Tensao (Brownout)";
    default: return "Outro motivo";
  }
}

enum NivelCaixa : uint8_t { NIVEL_INDEFINIDO, NIVEL_VAZIO, NIVEL_MEIO, NIVEL_CHEIO };
static NivelCaixa nivelCaixa = NIVEL_INDEFINIDO; // Python ou LoRa confirmam o nivel.
static uint32_t ultimaConfirmacaoNivelMs = 0;

bool nivelRecente() {
  const uint32_t ultimo = ultimoNivelAtualizadoMs;
  return ultimo != 0 &&
         (uint32_t)(millis() - ultimo) <= MAX_IDADE_NIVEL_MS;
}



bool nivelPermitePartida() {
  if (modoManual && !manualDentroPrazo()) return false;
  if (!nivelRecente() || nivelCaixa == NIVEL_INDEFINIDO) return false;
  return nivelCaixa != NIVEL_CHEIO || ignorarCheioManual();
}

// ====== ENFILEIRAMENTO ======
bool enfileirar(const char* chat, const String &texto) {
  if (!filaSaida) return false;
  if (texto.length() >= sizeof(MsgRede::texto)) {
    Serial.println("[REDE] mensagem maior que MsgRede; envio recusado sem truncar");
    return false;
  }
  MsgRede m = {};
  snprintf(m.chat, sizeof(m.chat), "%s", chat);
  texto.toCharArray(m.texto, sizeof(m.texto));
  if (xQueueSend(filaSaida, &m, 0) != pdTRUE) {
    Serial.println("[REDE] fila de notificacoes cheia");
    return false;
  }
  return true;
}
void notificar(const String &texto) { enfileirar(TG_GRUPO, texto); }

// ====== RELES / FALHA SEGURA ======
// PARADA IMEDIATA: para watchdog, falha, OTA e inicializacao.
// Nao espera 50 ms; nunca bloquear a tarefa de seguranca.
void desligarSaidas() {
  portENTER_CRITICAL(&motorMux);
  sequenciaDesligamento = true;
  digitalWrite(PIN_LIGAR, HIGH);
  digitalWrite(PIN_FREIO, LOW);
  motorLigado = false;
  inicioMotorMs = 0;
  modoManual = false;
  inicioModoManualMs = 0;
  autoLoRaArmado = false;
  sequenciaDesligamento = false;
  portEXIT_CRITICAL(&motorMux);
}

bool wifiRecenteParaPartida() {
  const uint32_t t = ultimoWifiOkMs;
  return WiFi.status() == WL_CONNECTED && t != 0 &&
         (uint32_t)(millis() - t) <= 5000UL;
}
bool loraRecenteParaAuto() {
  return radioPronto && ultimoPacoteLoRaMs != 0 &&
         (uint32_t)(millis() - ultimoPacoteLoRaMs) <= 45000UL;
}
bool permiteLigar() {
  return PERMITIR_ACIONAMENTO_FISICO &&
         !motorLigado && !sequenciaDesligamento && !travaSeguranca && !bloqueioOTA && !tripAssincrono &&
         !otaEmCurso && wifiRecenteParaPartida() && nivelPermitePartida();
}

String relatorio();
String diagnostico();

String motivoRecusaPartida() {
  if (motorLigado) return "A bomba ja esta ligada.";
  if (!PERMITIR_ACIONAMENTO_FISICO) return "Acionamento fisico desabilitado.";
  if (bloqueioOTA || otaEmCurso) return "Atualizacao OTA bloqueando a partida.";
  if (travaSeguranca || tripAssincrono) return "Protecao travada. Consulte /diagnostico.";
  if (sequenciaDesligamento) return "Desligamento em andamento.";
  if (modoManual && !manualDentroPrazo()) return "Tempo do modo manual encerrado.";
  if (!wifiRecenteParaPartida()) return "Wi-Fi indisponivel ou instavel.";
  if (!nivelRecente()) return "Nivel da caixa sem atualizacao recente.";
  if (nivelCaixa == NIVEL_INDEFINIDO) return "Nivel da caixa desconhecido.";
  if (nivelCaixa == NIVEL_CHEIO && !ignorarCheioManual()) {
    if (!modoManual && SOBREPOR_CHEIO_MANUAL)
      return "Por seguranca, nao e possivel ligar a bomba pois a caixa esta cheia. "
             "Para uso fora da caixa, mude para o modo manual (/manual).";
    return "Por seguranca, nao e possivel ligar a bomba pois a caixa esta cheia. "
           "A sobreposicao manual de CHEIO esta desabilitada.";
  }
  return "";
}

// PARADA NORMAL: libera GPIO26, aguarda 50 ms para contato do contator
// abrir, e so depois desativa o auxiliar GPIO27. O intervalo NAO fica
// dentro da secao critica. Nao usar esta rotina para parada de emergencia.
// Chamar somente com motorMux adquirido. Trip tem um unico produtor logico.
void avaliarCorteSobLock(uint32_t agora, bool expirarManualParado) {
  if (tripAssincrono || sequenciaDesligamento) return;
  const bool fimManual = modoManual &&
    (uint32_t)(agora - inicioModoManualMs) >= DURACAO_MANUAL_MS;
  uint8_t motivo = 0;
  if (motorLigado) {
    if ((uint32_t)(agora - inicioMotorMs) >= timerEscolhidoMs) motivo = 1;
    else if ((uint32_t)(agora - ultimoLoopMs) > LIMITE_LOOP_PARADO_MS) motivo = 2;
    else if (bloqueioOTA || otaEmCurso) motivo = 3;
    else if (!ultimoWifiOkMs || (uint32_t)(agora - ultimoWifiOkMs) >= LIMITE_SEM_WIFI_MS) motivo = 4;
    else if (fimManual) motivo = 5;
  } else if (expirarManualParado && fimManual) motivo = 5;
  if (!motivo) return;
  digitalWrite(PIN_LIGAR, HIGH);
  digitalWrite(PIN_FREIO, LOW);
  motorLigado = false;
  inicioMotorMs = 0;
  if (motivo != 5) travaSeguranca = true;
  modoManual = false;
  inicioModoManualMs = 0;
  autoLoRaArmado = false;
  motivoTrip = motivo;
  tripAssincrono = true;
}

// Retorna true somente quando esta chamada ganhou a parada normal.
bool desligarBomba(const String &motivo, bool notificarGrupo = true) {
  portENTER_CRITICAL(&motorMux);
  avaliarCorteSobLock(millis(), false);
  autoLoRaArmado = false;
  const bool estavaLigada = motorLigado && !tripAssincrono;
  if (estavaLigada) {
    sequenciaDesligamento = true;
    digitalWrite(PIN_LIGAR, HIGH);
    motorLigado = false;
    inicioMotorMs = 0;
  } else if (!tripAssincrono) {
    // Mesmo parado, reafirmar saidas seguras sem alterar a ultima razao.
    digitalWrite(PIN_LIGAR, HIGH); digitalWrite(PIN_FREIO, LOW);
  }
  portEXIT_CRITICAL(&motorMux);
  if (!estavaLigada) return false; // nao sobrescrever a razao de um trip
  delay(50);
  portENTER_CRITICAL(&motorMux);
  digitalWrite(PIN_FREIO, LOW);
  sequenciaDesligamento = false;
  portEXIT_CRITICAL(&motorMux);
  ultimaRazao = motivo;
  if (notificarGrupo) notificar(relatorio());
  Serial.println("[MOTOR] DESLIGADA: " + motivo);
  return true;
}

// Somente um comando externo NOVO e autorizado pode iniciar ciclo.
void ligarBomba() {
  if (!permiteLigar()) {
    Serial.println("[MOTOR] /ligar NEGADO (nivel, WiFi, trava ou OTA)");
    return;
  }
  digitalWrite(PIN_FREIO, HIGH);
  delay(50);
  if (!permiteLigar()) {
    digitalWrite(PIN_FREIO, LOW);
    return;
  }
  portENTER_CRITICAL(&motorMux);
  bool pode = PERMITIR_ACIONAMENTO_FISICO && !motorLigado &&
              !sequenciaDesligamento && !travaSeguranca && !bloqueioOTA && !tripAssincrono &&
              ultimoWifiOkMs != 0 &&
              (uint32_t)(millis() - ultimoWifiOkMs) <= 5000UL &&
              !otaEmCurso && nivelPermitePartida();
  if (pode) {
    inicioMotorMs = millis();
    motorLigado = true;
    digitalWrite(PIN_LIGAR, LOW);
  }
  portEXIT_CRITICAL(&motorMux);
  if (!pode) { digitalWrite(PIN_FREIO, LOW); return; }
  ultimaRazao = "EM FUNCIONAMENTO";
  if (motorLigado && !tripAssincrono) notificar(relatorio());
  Serial.println("[MOTOR] LIGADA por comando remoto");
}

// Nao faz rede, flash, SPI, logs ou alocacoes. SO PODE DESLIGAR.
void tarefaSeguranca(void *arg) {
  for (;;) {
    portENTER_CRITICAL(&motorMux);
    avaliarCorteSobLock(millis(), false);
    portEXIT_CRITICAL(&motorMux);
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

// Somente loop: consumir o evento atomicamente, formatar/enfileirar fora do lock.
bool processarCortes() {
  uint8_t motivo = 0;
  portENTER_CRITICAL(&motorMux);
  avaliarCorteSobLock(millis(), true);
  if (tripAssincrono) {
    motivo = motivoTrip;
    tripAssincrono = false;
    motivoTrip = 0;
  }
  portEXIT_CRITICAL(&motorMux);
  if (!motivo) return false;
  totalVaziosConsecutivos = 0;
  ultimoVazioAutoMs = 0;
  ultimaRazao = motivo == 1 ? "TIMER MAXIMO" :
                (motivo == 2 ? "LOOP SEM RESPOSTA" :
                (motivo == 3 ? "OTA" :
                (motivo == 4 ? "WIFI DESCONECTADO 90S" :
                (motivo == 5 ? "FIM DO MODO MANUAL" : "FALHA DE SEGURANCA"))));
  Serial.println("[SEGURANCA] Parada: " + ultimaRazao);
  notificar(relatorio());
  if (motivo == 5) enfileirar(TG_PRIVADO,
    "Tempo do modo manual encerrado. Bomba desligada. "
    "Modo AUTOMATICO (DESARMADO). Use /auto para armar novamente.");
  else enfileirar(TG_PRIVADO, "ALERTA PRIVADO: " + ultimaRazao + ". Consulte /diagnostico.");
  return true;
}

// Saida explicita via /auto: parada normal, sem competir com trip pendente.
void encerrarModoManual(const String &motivo, bool avisar) {
  // A expiracao normal e decidida exclusivamente por avaliarCorteSobLock.
  if (avisar) { processarCortes(); return; }
  const bool parou = desligarBomba(motivo, false);
  portENTER_CRITICAL(&motorMux);
  modoManual = false;
  inicioModoManualMs = 0;
  autoLoRaArmado = false;
  portEXIT_CRITICAL(&motorMux);
  totalVaziosConsecutivos = 0;
  ultimoVazioAutoMs = 0;
  if (parou) notificar(relatorio());
  processarCortes();
}

void supervisionar() {
  processarCortes();
  // Politica de perda de nivel durante bombeamento mantida (R013).
  if (motorLigado && !nivelRecente()) {
    if (!avisoNivelAntigoEnviado) {
      avisoNivelAntigoEnviado = true;
      enfileirar(TG_PRIVADO,
        "AVISO: nivel sem atualizacao ha mais de 90 s. Bomba permanece ligada "
        "ate o timer ou outro corte. Confirme as boias fisicas. /diagnostico");
      Serial.println("[NIVEL] Sinal antigo durante bombeamento; motor segue pelo timer/protecoes.");
    }
  } else avisoNivelAntigoEnviado = false;
}

// ====== RELATORIO OPERACIONAL / INICIALIZACAO ======
// Nunca afirmar nivel CHEIO apenas porque o motor esta desligado.
// O grupo mostra pacotes e RSSI; diagnosticos SPI e boot ficam no privado.
String relatorioFormatado(const String &titulo, bool incluirBoot) {
  const bool ligada = motorLigado;
  String s;
  s.reserve(650);
  s = "📌 <b>" + titulo + "</b>\n";
  s += "------------------------------------------\n";
  if (incluirBoot) s += "🔍 <b>BOOT:</b> " + motivoBoot + "\n";
  s += ligada ? "🔋 <b>BOMBA:</b> LIGADA ✅\n" : "🔋 <b>BOMBA:</b> DESLIGADA 🛑\n";
  if (modoManual) s += "⚙️ <b>MODO:</b> MANUAL (" +
      String((manualRestanteSeg() + 59UL) / 60UL) + " min restantes)\n";
  else if (autoLoRaArmado && PARTIDA_AUTOMATICA_LORA)
    s += "⚙️ <b>MODO:</b> AUTOMATICO (ARMADO) 🤖\n";
  else s += "⚙️ <b>MODO:</b> AUTOMATICO (DESARMADO) 🤖\n";
  if (travaSeguranca) s += "🔒 <b>PROTECAO:</b> TRAVADA (consulte /rearmar no privado)\n";
  s += "⏱️ <b>TIMER PADRAO:</b> " + String(timerEscolhidoMs / 60000UL) + " min\n";
  s += "------------------------------------------\n";
  if (ligada) {
    if (nivelCaixa == NIVEL_CHEIO)
      s += "💧 <b>CAIXA:</b> CHEIA (comando de bombeamento ativo) ⚠️\n";
    else
      s += "💧 <b>CAIXA:</b> Bombeamento em andamento 💧\n";
    if (!nivelRecente())
      s += "⚠️ <b>NIVEL:</b> SEM ATUALIZACAO (sem corte por LoRa)\n";
  } else if (nivelCaixa == NIVEL_CHEIO) {
    s += "💧 <b>CAIXA:</b> Caixa cheia ✅\n";
  } else if (nivelCaixa == NIVEL_MEIO) {
    s += "💧 <b>CAIXA:</b> PELA METADE 🟡\n";
  } else if (nivelCaixa == NIVEL_VAZIO) {
    s += "💧 <b>CAIXA:</b> Caixa vazia 🔴\n";
  } else {
    s += "💧 <b>CAIXA:</b> Aguardando primeiro sinal\n";
  }
  // Contagem de mensagens VALIDAS recebidas aqui na bomba desde o boot.
  // O RSSI pertence ao ULTIMO pacote valido; nao e sinal em tempo real.
  // Nao confundir "radio inicializado" com recepcao recente.
  s += "📡 <b>LoRa:</b> ";
  if (!radioPronto) {
    s += "FALHA ❌ (" + String(pacotesLoRaValidos) + " pct";
    if (pacotesLoRaValidos > 0)
      s += " | ultimo " + String(ultimoRSSI) + " dBm";
    s += ")";
  } else if (pacotesLoRaValidos == 0 || ultimoPacoteLoRaMs == 0) {
    s += "Aguardando 1º pacote ⏳ (0 pct)";
  } else if ((uint32_t)(millis() - ultimoPacoteLoRaMs) > MAX_IDADE_NIVEL_MS) {
    s += "SINAL ANTIGO ⚠️ (" + String(pacotesLoRaValidos) +
         " pct | ultimo " + String(ultimoRSSI) + " dBm)";
  } else {
    s += "OK ✅ (" + String(pacotesLoRaValidos) +
         " pct | " + String(ultimoRSSI) + " dBm)";
  }
  s += "\n";
  s += "📶 <b>WIFI:</b> ";
  if (WiFi.status() == WL_CONNECTED) s += String(WiFi.RSSI()) + " dBm";
  else s += "DESCONECTADO";
  s += " | <b>HEAP LIVRE:</b> " + String(ESP.getFreeHeap() / 1024) + " KB\n";
  s += "⏱️ <b>UPTIME:</b> " + String(millis() / 3600000UL) + " h";
  return s;
}

String relatorio() {
  return relatorioFormatado(motorLigado ? "BOMBA LIGADA" : "BOMBA DESLIGADA", false);
}

String relatorioInicializacaoPrivado() {
  return relatorioFormatado("SISTEMA ONLINE - V51.27-R2", true);
}

String relatorioInicializacaoGrupo() {
  return relatorioFormatado("SISTEMA ONLINE", false);
}

// Diagnosticos SEMPRE enviados apenas ao chat privado.
String diagnostico() {
  String s = "BOMBA V51.27-R2 - DIAGNOSTICO PRIVADO\n";
  s += "Motor: " + String(motorLigado ? "LIGADO" : "DESLIGADO") + "\n";
  s += "LoRa: " + String(radioPronto ? "INICIADO" : "FALHA/RECUPERANDO") + "\n";
  s += "Pacotes validos/invalidos: " + String(pacotesLoRaValidos) + "/" + String(pacotesLoRaInvalidos) + "\n";
  s += "RSSI/SNR: " + String(ultimoRSSI) + " dBm / " + String(ultimoSNR, 1) + " dB\n";
  s += "Ultimo LoRa: " + (ultimoPacoteLoRaMs ? String((millis()-ultimoPacoteLoRaMs)/1000) + " s" : String("NUNCA")) + "\n";
  s += "Inicio/falhas/recuperacoes: " + String(tentativasRadio) + "/" +
       String(falhasRadio) + "/" + String(recuperacoesRadio) + "\n";
  s += "Nivel recente: " + String(nivelRecente() ? "SIM" : "NAO") + "\n";
  s += "Sem sinal por 90s: AVISO (sem desligamento; partida exige nivel recente)\n";
  s += "Auto LoRa: " + String(PARTIDA_AUTOMATICA_LORA ? "DISPONIVEL" : "DESATIVADO") +
       " | Armado: " + String(autoLoRaArmado ? "SIM" : "NAO (use /auto)") + "\n";
  s += "Ultima OTA: " + lerUltimoErroOTA() + "\n";
  s += "Acionamento: " + String(PERMITIR_ACIONAMENTO_FISICO ? "HABILITADO" : "MODO TESTE") + "\n";
  s += "Timer configurado: " + String(timerEscolhidoMs / 60000UL) +
       " min (persistente: " + String(prefsTimerPronta ? "SIM" : "NAO") + ")\n";
  s += "Protecao: " + String(travaSeguranca ? "TRAVADA" : "LIVRE") + "\n";
  s += "OTA: " + String(bloqueioOTA ? "BLOQUEADA P/ ATUALIZACAO" : "LIBERADA") + "\n";
  s += "Nivel recebido: " + String((int)nivelCaixa) + "\n";
  s += "Ultima confirmacao de nivel: ";
  s += ultimaConfirmacaoNivelMs ? String((millis()-ultimaConfirmacaoNivelMs)/1000) + "s" : "NUNCA";
  s += "\nUltimo desligamento: " + ultimaRazao + "\n";
  s += "Reset: " + motivoBoot + " (" + String((int)esp_reset_reason()) + ")\n";
  s += "Status processados no grupo: " + String(statusGrupoProcessados) + "\n";
  s += "WiFi IP: " + WiFi.localIP().toString() + "\n";
  s += "Sketch: " + String(ESP.getSketchSize()) + " bytes"
       " | Espaco OTA livre aprox.: " + String(ESP.getFreeSketchSpace()) + " bytes\n";
  s += "Uptime s: " + String(millis()/1000UL);
  return s;
}

// Telemetria separada para nao ultrapassar MsgRede::texto (1024 bytes).
String diagnosticoRadio() {
  String s = "SX1278 V51.27-R2 - TELEMETRIA (RAM/boot)\n";
  char linha[320];
  for (unsigned i=0; i<2; ++i) {
    const AmostraRadio &a = diagRadio[i];
    snprintf(linha, sizeof(linha),
      "%s: poll/pos/zero=%lu/%lu/%lu; amostras=%lu\n",
      i ? "LIGADA" : "PARADA", (unsigned long)a.consultas,
      (unsigned long)a.positivos, (unsigned long)a.zeros, (unsigned long)a.amostras);
    s += linha;
    if (!a.amostras) { s += "Sem amostra SPI\n"; continue; }
    snprintf(linha, sizeof(linha),
      "Idade amostra=%lus V=%02X OP=%02X FRF=%02X%02X%02X M=%02X/%02X/%02X SW=%02X IRQ=%02X\n"
      "Anomalias V/OP/CFG=%lu/%lu/%lu; IRQ obs T/D/C/H=%lu/%lu/%lu/%lu\n",
      (unsigned long)((millis()-a.instanteMs)/1000UL), a.versao, a.modo,
      a.frf[0], a.frf[1], a.frf[2], a.modem[0], a.modem[1], a.modem[2], a.sync, a.irq,
      (unsigned long)a.versaoRuim, (unsigned long)a.modoRuim, (unsigned long)a.configRuim,
      (unsigned long)a.irqTimeout, (unsigned long)a.irqRxDone,
      (unsigned long)a.irqCrc, (unsigned long)a.irqHeader);
    s += linha;
    if (a.amostrasRSSI) {
      snprintf(linha, sizeof(linha), "RSSI RX ult/min/max=%d/%d/%d dBm (n=%lu; idade=%lus)\n",
        a.rssiUlt, a.rssiMin, a.rssiMax, (unsigned long)a.amostrasRSSI,
        (unsigned long)((millis()-a.instanteRSSIMs)/1000UL));
      s += linha;
    } else s += "RSSI RX: sem amostra\n";
  }
  snprintf(linha, sizeof(linha), "Inicio uptime ms=%lu; auto ms=%lu/%lu/%lu\n",
    (unsigned long)ultimoInicioRadioMs, (unsigned long)tentativaAutoMs[0],
    (unsigned long)tentativaAutoMs[1], (unsigned long)tentativaAutoMs[2]);
  s += linha;
  s += "Manual radio ms=" + (tentativaManualRadioFeita ? String(tentativaManualRadioMs) : String("NUNCA"));
  s += "\nIRQ: observacoes, nao total de eventos. RSSI: amostras em RX.";
  s += "\nUTC plausivel: " + String(time(nullptr)>=1704067200LL ? "SIM" : "NAO") +
    " | Setup fatal: " + String(falhaFatalSetup ? "SIM" : "NAO") +
    " | Baseline RF: " + String(baselineRadioValida ? "SIM" : "NAO");
  return s;
}

void enfileirarDiagnostico(const char* chat, const String &texto) {
  const size_t limite=sizeof(MsgRede::texto)-1;
  if (texto.length()<=limite) { enfileirar(chat,texto); return; }
  // Mensagens diagnosticas sao texto simples com linhas curtas; dividir em LF.
  unsigned inicio=0;
  while (inicio<texto.length()) {
    unsigned fim=inicio;
    while (fim<texto.length() && fim-inicio<limite) ++fim;
    if (fim<texto.length()) {
      while (fim>inicio && texto[fim-1]!='\n') --fim;
      if (fim==inicio) { Serial.println("[DIAG] Linha excede buffer"); return; }
    }
    if (!enfileirar(chat,texto.substring(inicio,fim))) return;
    inicio=fim;
  }
}

// /nivel CHEIO ou /caixa CHEIO vindo do Python nunca liga o motor.
// CHEIO desliga salvo sobreposicao manual autorizada; MEIO/VAZIO atualizam o relatorio.
void atualizarNivel(const String &valor) {
  String v = valor;
  v.trim(); v.toUpperCase();
  if (v == "CHEIO" || v == "CHEIA") {
    autoLoRaArmado = false;
    nivelCaixa = NIVEL_CHEIO;
    ultimaConfirmacaoNivelMs = millis();
    ultimoNivelAtualizadoMs = millis();
    if (motorLigado && !ignorarCheioManual()) {
      // CHEIO desliga em AUTO e em MANUAL sem sobreposicao autorizada.
      desligarBomba("NIVEL CHEIO CONFIRMADO");
    }
  } else if (v == "MEIO" || v == "METADE") {
    nivelCaixa = NIVEL_MEIO;
    ultimaConfirmacaoNivelMs = millis();
    ultimoNivelAtualizadoMs = millis();
  } else if (v == "VAZIO" || v == "VAZIA") {
    nivelCaixa = NIVEL_VAZIO;
    ultimaConfirmacaoNivelMs = millis();
    ultimoNivelAtualizadoMs = millis();
  }
}

// ====== RADIO RA-02 SX1278 - SEM INICIALIZACAO EM LOOP ======
// Sem chamadas SPI em tarefa HTTPS; evita disputar o periférico.
bool iniciarRadio() {
  if (motorLigado || bloqueioOTA || otaEmCurso) return false;
  if (radioJaIniciado) LoRa.end();
  SPI.end();
  delay(5);
  pinMode(PIN_NSS, OUTPUT); digitalWrite(PIN_NSS, HIGH);
  pinMode(PIN_RST, OUTPUT);
  digitalWrite(PIN_RST, LOW); delay(10);
  digitalWrite(PIN_RST, HIGH); delay(10);
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, PIN_NSS);
  LoRa.setPins(PIN_NSS, PIN_RST, PIN_DIO0);
  LoRa.setSPIFrequency(2000000); // Baixa para reduzir sensibilidade dos fios.
  radioJaIniciado = true;
  tentativasRadio++;
  ultimoInicioRadioMs = millis();
  radioPronto = LoRa.begin(433E6);
  if (!radioPronto) {
    falhasRadio++;
    Serial.println("[LORA] LoRa.begin falhou (SPI, 3V3, RST ou modulo)");
    return false;
  }
  LoRa.setSpreadingFactor(12);
  LoRa.setSignalBandwidth(125E3);
  LoRa.setCodingRate4(5);
  LoRa.setSyncWord(0x12);
  LoRa.disableCrc(); // Compatibilidade com caixa V26.76.
  // SOMENTE parsePacket(); nao misturar RX_SINGLE com LoRa.receive().
  Serial.println("[LORA] RA-02 pronto: 433MHz, SF12, BW125kHz, CR4/5");
  return true;
}

// Leitura estritamente passiva: bit 7 do endereco zero. Mesmo SPI/NSS/clock
// da biblioteca. Somente loop, nunca ISR/tarefa de rede/seguranca.
uint8_t lerRegistradorDiag(uint8_t endereco) {
  SPI.beginTransaction(SPISettings(2000000, MSBFIRST, SPI_MODE0));
  digitalWrite(PIN_NSS, LOW);
  SPI.transfer(endereco & 0x7F);
  const uint8_t valor = SPI.transfer(0x00);
  digitalWrite(PIN_NSS, HIGH);
  SPI.endTransaction();
  return valor;
}

void amostrarRadio(uint8_t idx, uint32_t agora) {
  if (idx >= 2) return;
  AmostraRadio &a = diagRadio[idx];
  a.instanteMs = agora;
  a.amostras++;
  a.versao = lerRegistradorDiag(0x42);
  a.modo = lerRegistradorDiag(0x01);
  a.frf[0] = lerRegistradorDiag(0x06);
  a.frf[1] = lerRegistradorDiag(0x07);
  a.frf[2] = lerRegistradorDiag(0x08);
  a.modem[0] = lerRegistradorDiag(0x1D);
  a.modem[1] = lerRegistradorDiag(0x1E);
  a.modem[2] = lerRegistradorDiag(0x26);
  a.sync = lerRegistradorDiag(0x39);
  const bool versaoOk = a.versao == 0x12;
  const uint8_t modo = a.modo & 0x07;
  const bool modoOk = (a.modo & 0x80) && (modo == 6 || modo == 1);
  if (!versaoOk) a.versaoRuim++;
  if (!modoOk) a.modoRuim++;
  const uint8_t cfg[7] = {a.frf[0],a.frf[1],a.frf[2],a.modem[0],a.modem[1],a.modem[2],a.sync};
  const bool nominal = a.frf[0]==0x6C && a.frf[1]==0x40 && a.frf[2]==0x00 &&
    a.modem[0]==0x72 && (a.modem[1]&0xF4)==0xC0 &&
    (a.modem[2]&0x0C)==0x0C && a.sync==0x12;
  if (!baselineRadioValida && versaoOk && modoOk && nominal && !motorLigado) {
    memcpy(baselineRadio,cfg,sizeof(cfg)); baselineRadioValida=true;
  }
  if (!nominal || (baselineRadioValida && memcmp(baselineRadio,cfg,sizeof(cfg)))) a.configRuim++;
  // RSSI LF nominal (-164), somente se amostra de modo indicar RX_SINGLE.
  if (versaoOk && modoOk && modo==6) {
    a.rssiUlt = (int16_t)lerRegistradorDiag(0x1B)-164;
    a.instanteRSSIMs = agora;
    if (!a.amostrasRSSI || a.rssiUlt<a.rssiMin) a.rssiMin=a.rssiUlt;
    if (!a.amostrasRSSI || a.rssiUlt>a.rssiMax) a.rssiMax=a.rssiUlt;
    a.amostrasRSSI++;
  }
  // Ler IRQ por ultimo, imediatamente antes de parsePacket. Nunca escrever.
  a.irq = lerRegistradorDiag(0x12);
  if (a.irq & 0x80) a.irqTimeout++;
  if (a.irq & 0x40) a.irqRxDone++;
  if (a.irq & 0x20) a.irqCrc++;
  if (a.irq & 0x10) a.irqHeader++;
}

void lerRadio() {
  if (!radioPronto || bloqueioOTA || otaEmCurso) return;
  const uint8_t idx = motorLigado ? 1 : 0;
  AmostraRadio &a = diagRadio[idx];
  const uint32_t agora=millis();
  if (!amostraRadioFeita || (uint32_t)(agora-ultimaAmostraRadioMs)>=2000UL) {
    amostraRadioFeita=true;
    ultimaAmostraRadioMs=agora;
    amostrarRadio(idx,agora);
  }
  a.consultas++;
  const int tamanho = LoRa.parsePacket();
  if (tamanho <= 0) { a.zeros++; return; }
  a.positivos++;
  if (tamanho > 15) {
    while (LoRa.available()) LoRa.read();
    pacotesLoRaInvalidos++;
    return;
  }
  char dados[16] = {};
  int usados = 0;
  while (LoRa.available()) {
    int c = LoRa.read();
    if (c < 0) break;
    if (usados < 15) dados[usados++] = (char)c;
  }
  dados[usados] = 0;
  const bool vazio = strcmp(dados, "VAZIO") == 0;
  const bool meio  = strcmp(dados, "MEIO")  == 0;
  const bool cheio = strcmp(dados, "CHEIO") == 0;
  if (!vazio && !meio && !cheio) {
    pacotesLoRaInvalidos++;
    return;
  }
  pacotesLoRaValidos++;
  ultimoPacoteLoRaMs = millis();
  ultimoRSSI = LoRa.packetRssi();
  ultimoSNR = LoRa.packetSnr();
  if (!primeiroPacoteCapturado) {
    primeiroPacoteCapturado = true;
    primeiroPacoteAvisoPendente = true;
    primeiroPacoteTexto = "📡 <b>PRIMEIRO SINAL LORA DETECTADO!</b>\n";
    primeiroPacoteTexto += "Nivel: " + String(dados) +
                           " | RSSI: " + String(ultimoRSSI) + " dBm" +
                           " | SNR: " + String(ultimoSNR, 1) + " dB";
    Serial.println("[LORA] Primeiro pacote VALIDO: " + String(dados));
  }
  ultimoNivelAtualizadoMs = millis();
  ultimaConfirmacaoNivelMs = millis();
  if (cheio) {
    autoLoRaArmado = false;
    nivelCaixa = NIVEL_CHEIO;
    totalVaziosConsecutivos = 0;
    ultimoVazioAutoMs = 0;
    if (motorLigado && !ignorarCheioManual()) desligarBomba("LORA CHEIO");
  } else if (meio) {
    nivelCaixa = NIVEL_MEIO;
    totalVaziosConsecutivos = 0;
    ultimoVazioAutoMs = 0;
  } else {
    nivelCaixa = NIVEL_VAZIO;
    // Ignorar sequencia repetida em intervalo implausivelmente curto.
    if (ultimoVazioAutoMs == 0 ||
        (uint32_t)(millis() - ultimoVazioAutoMs) > 60000UL)
      totalVaziosConsecutivos = 0;
    if (ultimoVazioAutoMs == 0 ||
        (uint32_t)(millis() - ultimoVazioAutoMs) >= 8000UL) {
      if (totalVaziosConsecutivos < 255) totalVaziosConsecutivos++;
      ultimoVazioAutoMs = millis();
    }
    // Dois VAZIO reais e separados, somente depois de /auto autorizado.
    if (PARTIDA_AUTOMATICA_LORA && autoLoRaArmado && !modoManual &&
        totalVaziosConsecutivos >= 2 && loraRecenteParaAuto() &&
        permiteLigar()) ligarBomba();
  }
}

void supervisionarRadio() {
  if (motorLigado || bloqueioOTA || otaEmCurso) return;
  const uint32_t agora = millis();
  const uint32_t referencia = ultimoPacoteLoRaMs ?
      ultimoPacoteLoRaMs : ultimoInicioRadioMs;
  if ((uint32_t)(agora - referencia) < REINICIAR_RADIO_SEM_PACOTES_MS ||
      (uint32_t)(agora - ultimoInicioRadioMs) < INTERVALO_RECUPERACAO_RADIO_MS ||
      recuperacoesRadio >= MAX_RECUPERACOES_RADIO) return;
  tentativaAutoMs[recuperacoesRadio] = agora;
  recuperacoesRadio++;
  Serial.println("[LORA] Recuperacao limitada, bomba desligada");
  iniciarRadio();
}

// Muda o timer em PASSOS DE 5 MINUTOS, apenas com a bomba parada.
// O teto historico de 35 min e mantido como limite de seguranca.
// Salva apenas quando ha mudanca, em NVS separada do lastTG.
void ajustarTimer5Min(bool aumentar, const char* chat, bool comandoAntigo) {
  if (comandoAntigo) { enfileirar(chat, "Comando de timer expirado ou relogio sem sincronismo; envie novamente."); return; }
  if (motorLigado || bloqueioOTA || otaEmCurso || otaGithubSolicitada) {
    enfileirar(chat, "Timer so pode mudar com a bomba parada e sem OTA em andamento.");
    return;
  }
  const uint32_t atual = timerEscolhidoMs;
  if (aumentar && atual >= TIMER_MAXIMO_PERMITIDO_MS) {
    enfileirar(chat, "Limite maximo de seguranca: 35 min. O timer nao foi alterado.");
    return;
  }
  if (!aumentar && atual <= TIMER_MINIMO_PERMITIDO_MS) {
    enfileirar(chat, "Limite minimo: 5 min. O timer nao foi alterado.");
    return;
  }
  const uint32_t novo = aumentar ? atual + PASSO_TIMER_MS : atual - PASSO_TIMER_MS;
  if (novo < TIMER_MINIMO_PERMITIDO_MS || novo > TIMER_MAXIMO_PERMITIDO_MS ||
      !prefsTimerPronta || prefsTimer.putUInt("limiteMin", novo / 60000UL) != sizeof(uint32_t)) {
    enfileirar(chat, "Nao foi possivel salvar o novo timer na NVS. Nenhuma alteracao feita.");
    return;
  }
  timerEscolhidoMs = novo;
  enfileirar(chat, relatorio());
}

// Relogio plausivel nao e autenticacao criptografica; preserva politica de
// comandos recentes sem confiar apenas na idade da fila local.
bool comandoExpirado(uint32_t agora, uint32_t recebido, int64_t utc, uint32_t data) {
  if ((uint32_t)(agora-recebido)>15000UL || utc<1704067200LL || data<1704067200UL) return true;
  const int64_t idade=utc-(int64_t)data;
  return idade>15 || idade< -5;
}

// Rearme nao liga, nao rearma AUTO, nao renova MANUAL; falha fatal nunca libera.
bool rearmarSeguro(bool comandoAntigo) {
  if (comandoAntigo || !wifiRecenteParaPartida()) return false;
  bool aceito=false;
  portENTER_CRITICAL(&motorMux);
  if (!motorLigado && !sequenciaDesligamento && nivelRecente() &&
      nivelCaixa != NIVEL_INDEFINIDO && !confirmacaoOTA && !otaGithubSolicitada &&
      !otaEmCurso && !otaArduinoEmCurso && !tripAssincrono && !falhaFatalSetup &&
      PERMITIR_ACIONAMENTO_FISICO) {
    travaSeguranca=false;
    bloqueioOTA=false; // OTA terminada/falha recuperavel; nunca ativa
    modoManual=false; inicioModoManualMs=0; autoLoRaArmado=false;
    aceito=true;
  }
  portEXIT_CRITICAL(&motorMux);
  if (aceito) { totalVaziosConsecutivos=0; ultimoVazioAutoMs=0; }
  return aceito;
}

// CHEIO atrasado nao renova nivel. Apenas preservar CHEIO ja confirmado e
// recente no manual valido; nunca preservar um nivel contraditorio.
void tratarCheioAtrasado() {
  autoLoRaArmado=false; totalVaziosConsecutivos=0; ultimoVazioAutoMs=0;
  if (!(ignorarCheioManual() && nivelCaixa == NIVEL_CHEIO && nivelRecente()))
    ultimoNivelAtualizadoMs=0;
  if (motorLigado && !ignorarCheioManual())
    desligarBomba("CHEIO VIA TELEGRAM SEM DATA RECENTE");
}

// ====== COMANDOS TELEGRAM ======
// A tarefa de rede valida o ID do remetente antes de enfileirar.
void tratarComando(const ComandoRede &comando) {
  String c = String(comando.texto);
  c.trim();
  int arroba = c.indexOf('@');
  if (arroba > 0) {
    int fim = c.indexOf(' ', arroba);
    c.remove(arroba, (fim < 0) ? c.length()-arroba : fim-arroba);
  }
  // Recusar comando LIGAR se ficou na fila durante bloqueio do programa.
  c.toLowerCase(); // Aceita /STATUS, /Status e /status@NomeDoBot.
  // Alias legivel para o botao AUTOMATICO no grupo.
  if (c == "/automatico") c = "/auto";
  const bool tripConsumido = processarCortes();
  // Data original do Telegram + idade local. NTP valido: falha fechada nos
  // comandos que aumentam risco; /desligar e diagnosticos nunca bloqueados.
  const int64_t agoraUTC = (int64_t)time(nullptr);
  const bool comandoAntigo = comandoExpirado(millis(), comando.recebidoMs, agoraUTC, comando.dataTelegram);
  const bool privado = strcmp(comando.chat, TG_PRIVADO) == 0;
  if (!privado && c != "/status" && c != "/desligar" &&
      !c.startsWith("/nivel ") && !c.startsWith("/caixa ") &&
      c != "/ligar" && c != "/manual" && c != "/auto" &&
      c != "-5" && c != "+5" &&
      c != "-5 min" && c != "+5 min" &&
      c != "/tempo -5" && c != "/tempo +5" &&
      c != "/tempo -5min" && c != "/tempo +5min") {
    enfileirar(comando.chat, "Comando disponivel somente no privado.");
    return;
  }
  if (c == "/status") {
    if (!privado) statusGrupoProcessados++;
    enfileirar(comando.chat, relatorio());
  } else if (c == "/diagnostico") {
    if (privado) {
      enfileirarDiagnostico(comando.chat, diagnostico());
      enfileirarDiagnostico(comando.chat, diagnosticoRadio());
    }
  } else if (c == "/desligar") {
    autoLoRaArmado = false;
    const bool estava = desligarBomba("COMANDO TELEGRAM", false);
    const bool tripPendente = tripAssincrono;
    processarCortes();
    if (estava) notificar(relatorio());
    if (privado || (!estava && !tripPendente && !tripConsumido)) enfileirar(comando.chat, relatorio());
  } else if (c == "/ligar") {
    if (comandoAntigo) {
      enfileirar(comando.chat, "Comando expirado ou relogio UTC indisponivel; envie novamente. /diagnostico");
      return;
    }
    String motivo = motivoRecusaPartida();
    if (!motivo.isEmpty()) {
      enfileirar(comando.chat, "⚠️ " + motivo);
      return;
    }
    ligarBomba();
    if (!motorLigado) {
      motivo = motivoRecusaPartida();
      if (motivo.isEmpty()) motivo = "Partida nao confirmada. Consulte /diagnostico.";
      enfileirar(comando.chat, "⚠️ " + motivo);
    }
  } else if (c.startsWith("/nivel ") || c.startsWith("/caixa ")) {
    const int sep = c.indexOf(' ');
    String v = c.substring(sep+1);
    v.trim(); v.toUpperCase();
    if (v != "CHEIO" && v != "CHEIA" && v != "MEIO" && v != "METADE" &&
        v != "VAZIO" && v != "VAZIA") {
      if (privado) enfileirar(comando.chat, "Uso: /nivel CHEIO, /nivel MEIO ou /nivel VAZIO");
      return;
    }
    // Sem data confiavel, nao renovar nivel nem permitir partida com dado antigo.
    // CHEIO atrasado ainda pode cortar/desarmar em modo normal (fail-safe),
    // sem ser registrado como nivel recente. Manual autorizado mantem excecao.
    if (comandoAntigo) {
      if (v == "CHEIO" || v == "CHEIA") {
        tratarCheioAtrasado();
      }
      if (privado) enfileirar(comando.chat, "Nivel sem data recente/relogio UTC. Nao registrado como atual.");
      return;
    }
    atualizarNivel(v);
    // Evitar poluir o grupo: somente confirma no privado.
    if (privado) enfileirar(comando.chat, relatorio());
  } else if (c == "/lora") {
    if (privado && !motorLigado && !bloqueioOTA && !otaEmCurso) {
      tentativaManualRadioMs=millis(); tentativaManualRadioFeita=true;
      bool ok = iniciarRadio();
      enfileirar(comando.chat, ok ? "RA-02 reinicializado. Use /diagnostico." :
                 "RA-02 nao respondeu. Use /diagnostico.");
    } else if (privado) {
      enfileirar(comando.chat,
                "Reinicio do radio negado: bomba ligada ou atualizacao em andamento.");
    }
  } else if (c == "/rearmar") {
    if (rearmarSeguro(comandoAntigo))
      enfileirar(comando.chat, "Rearme aceito. Bomba desligada, AUTO DESARMADO. Se CHEIO, somente /manual autorizado permite partida.");
    else enfileirar(comando.chat, "Rearme negado. Verifique causa, relogio e /diagnostico.");

  } else if (c == "-5" || c == "-5 min" || c == "/tempo -5" || c == "/tempo -5min") {
    ajustarTimer5Min(false, comando.chat, comandoAntigo);
  } else if (c == "+5" || c == "+5 min" || c == "/tempo +5" || c == "/tempo +5min") {
    ajustarTimer5Min(true, comando.chat, comandoAntigo);
  } else if (c == "/tempo 15min" || c == "/tempo 35min") {
    enfileirar(comando.chat, "Botoes antigos removidos. Use -5 min ou +5 min no teclado atualizado.");
  } else if (c == "/auto") {
    if (comandoAntigo) {
      enfileirar(comando.chat, "Comando automatico expirado ou relogio UTC indisponivel; envie novamente. /diagnostico");
      return;
    }
    if (modoManual) {
      encerrarModoManual("SAIDA DO MODO MANUAL", false);
      enfileirar(comando.chat, "Modo AUTOMATICO (DESARMADO). Bomba desligada. "
                              "Envie /auto novamente para armar o LoRa.");
      return;
    }
    // A religacao autonoma nao e permitida apos boot sem comando explicito.
    if (PARTIDA_AUTOMATICA_LORA && !motorLigado && !travaSeguranca &&
        !bloqueioOTA && !tripAssincrono && wifiRecenteParaPartida() &&
        loraRecenteParaAuto() && nivelRecente() &&
        nivelCaixa != NIVEL_CHEIO && nivelCaixa != NIVEL_INDEFINIDO) {
      totalVaziosConsecutivos = 0;  // exigir NOVOS pacotes apos /auto
      ultimoVazioAutoMs = 0;
      autoLoRaArmado = true;
      enfileirar(comando.chat, "AUTO LoRa ARMADO. Aguarde dois NOVOS pacotes VAZIO separados por 8s.");
    } else {
      autoLoRaArmado = false;
      enfileirar(comando.chat, "Modo automatico selecionado, mas partida LoRa NAO armada. "
                "Exige LoRa recente, WiFi e protecoes livres. /diagnostico");
    }
  } else if (c == "/manual") {
    if (comandoAntigo) {
      enfileirar(comando.chat, "Comando manual expirado ou relogio UTC indisponivel; envie novamente. /diagnostico");
      return;
    }
    if (modoManual && !manualDentroPrazo()) {
      encerrarModoManual("FIM DO MODO MANUAL", true);
      enfileirar(comando.chat, "Prazo encerrado. Envie /manual novamente se necessario.");
      return;
    }
    if (modoManual) {
      enfileirar(comando.chat, relatorio()); // Nao renovar prazo.
      return;
    }
    if (motorLigado || travaSeguranca || tripAssincrono || bloqueioOTA || otaEmCurso || otaGithubSolicitada) {
      enfileirar(comando.chat, "Modo manual exige bomba parada, protecao livre e OTA inativa.");
      return;
    }
    portENTER_CRITICAL(&motorMux);
    inicioModoManualMs = millis();
    modoManual = true;
    autoLoRaArmado = false;
    portEXIT_CRITICAL(&motorMux);
    enfileirar(comando.chat, "⚙️ MODO MANUAL ATIVADO\n"
      "Duracao: 15 minutos. Ao terminar, a bomba desliga e o modo retorna "
      "ao AUTOMATICO (DESARMADO).\n" +
      String(SOBREPOR_CHEIO_MANUAL ?
        "Permite ligar com caixa cheia para uso fora da caixa. "
        "Confirme a mangueira desviada, supervisione e envie /ligar." :
        "Protecao de caixa cheia mantida."));
    enfileirar(comando.chat, relatorio());
  } else if (c == "/atualizar") {
    autoLoRaArmado = false;
    if (motorLigado || otaEmCurso || otaGithubSolicitada) {
      enfileirar(comando.chat, "Atualizacao indisponivel: bomba ligada ou outra OTA em curso.");
    } else {
      confirmacaoOTA = true;
      confirmacaoOTAInicio = millis();
      enfileirar(comando.chat, "Atualizacao GitHub preparada. Confirme em 60s com /confirmar_ota.");
    }
  } else if (c == "/confirmar_ota") {
    if (confirmacaoOTA && !motorLigado && !otaEmCurso &&
        !otaGithubSolicitada &&
        (uint32_t)(millis()-confirmacaoOTAInicio) <= PRAZO_CONFIRMA_OTA_MS) {
      confirmacaoOTA = false;
      autoLoRaArmado = false;
      travaSeguranca = true;
      bloqueioOTA = true;
      desligarSaidas();
      otaGithubSolicitada = true;
      enfileirar(comando.chat, "Atualizacao autorizada. Bomba bloqueada durante o processo.");
    } else {
      confirmacaoOTA = false;
      enfileirar(comando.chat, "Confirmacao OTA expirada ou negada.");
    }
  } else if (c == "/cancelar_ota") {
    confirmacaoOTA = false;
    enfileirar(comando.chat, "Atualizacao cancelada.");
  }
}

// ====== REDE / TELEGRAM (tarefa separada) ======
String encodeURL(const String &texto) {
  const char* h = "0123456789ABCDEF";
  String r; r.reserve(texto.length()*3);
  for (size_t i = 0; i < texto.length(); i++) {
    unsigned char v = (unsigned char)texto[i];
    if ((v >= 'A' && v <= 'Z') || (v >= 'a' && v <= 'z') ||
        (v >= '0' && v <= '9') || v == '_' || v == '-' || v == '.' || v == '~') r += (char)v;
    else { r += '%'; r += h[v >> 4]; r += h[v & 15]; }
  }
  return r;
}

bool enviarTelegramHTTPS(const MsgRede &m, int *codigoHTTP = nullptr) {
  if (codigoHTTP) *codigoHTTP = -1;
  if (WiFi.status() != WL_CONNECTED) return false;
  WiFiClientSecure tls;
  tls.setInsecure(); // Herdado; para producao instalar validacao TLS.
  HTTPClient http;
  http.setConnectTimeout(2500);
  http.setTimeout(4000);
  const String url = String("https://api.telegram.org/bot") + TG_TOKEN + "/sendMessage";
  if (!http.begin(tls, url)) return false;
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");
  const bool ehPrivado = strcmp(m.chat, TG_PRIVADO) == 0;
  const bool ehGrupo = strcmp(m.chat, TG_GRUPO) == 0;
  String corpo = "chat_id=" + String(m.chat) +
      "&parse_mode=HTML&text=" + encodeURL(String(m.texto));
  if (ehPrivado) {
    corpo += "&reply_markup=" + encodeURL(String(TECLADO_PRIVADO));
  } else if (ehGrupo) {
    // Reaplica o teclado no grupo em relatorios/notificacoes; bots de terceiros
    // podem substituir o teclado do chat entre duas mensagens.
    corpo += "&reply_markup=" + encodeURL(String(TECLADO_GRUPO));
  }
  int resp = http.POST(corpo);
  if (codigoHTTP) *codigoHTTP = resp;
  http.end();
  return resp == 200;
}

// Extrai id numerico da primeira ocorrencia de um campo "id" em um objeto
// delimitado. Para getUpdates?limit=1, a resposta contem uma unica mensagem.
bool lerIdObjeto(const String &json, int inicio, int limite, String &id) {
  if (inicio < 0 || limite <= inicio) return false;
  int p = json.indexOf("\"id\":", inicio);
  if (p < 0 || p >= limite) return false;
  p += 5;
  while (p < limite && json[p] == ' ') p++;
  int fim = p;
  if (fim < limite && json[fim] == '-') fim++;
  while (fim < limite && json[fim] >= '0' && json[fim] <= '9') fim++;
  if (fim == p || (fim == p+1 && json[p] == '-')) return false;
  id = json.substring(p, fim);
  return true;
}

// Decodifica o texto JSON incluindo barras invertidas, aspas escapadas e \uXXXX
// ASCII; comandos operacionais so usam ASCII. Rejeita string incompleta.
bool lerTextoJson(const String &json, int pos, String &texto) {
  texto = "";
  if (pos < 0) return false;
  for (int i = pos; i < (int)json.length(); i++) {
    const char c = json[i];
    if (c == '"') return true;
    if (c == '\\') {
      if (++i >= (int)json.length()) return false;
      char e = json[i];
      if (e == 'n') texto += '\n';
      else if (e == 'r') texto += '\r';
      else if (e == 't') texto += '\t';
      else if (e == 'u') {
        if (i + 4 >= (int)json.length()) return false;
        // Apenas comandos ASCII. Escape unicode vira caractere neutro.
        i += 4; texto += '?';
      } else texto += e;
    } else texto += c;
    if (texto.length() > 79) return false;
  }
  return false;
}

// Obtem limites de um objeto JSON sem confundir chaves dentro de strings.
// Procura somente campos de primeiro nivel, ignorando reply_to_message etc.
bool fecharObjetoJson(const String &json, int abre, int &fecha) {
  if (abre < 0 || abre >= (int)json.length() || json[abre] != '{') return false;
  int prof = 0;
  bool dentro = false, escape = false;
  for (int i = abre; i < (int)json.length(); ++i) {
    char c = json[i];
    if (dentro) {
      if (escape) escape = false;
      else if (c == '\\') escape = true;
      else if (c == '"') dentro = false;
      continue;
    }
    if (c == '"') { dentro = true; continue; }
    if (c == '{') ++prof;
    else if (c == '}' && --prof == 0) { fecha = i; return true; }
  }
  return false;
}

int campoPrimeiroNivel(const String &json, int abre, int fecha, const char *nome) {
  int prof = 0;
  for (int i = abre; i <= fecha; ++i) {
    char c = json[i];
    if (c == '{') { ++prof; continue; }
    if (c == '}') { --prof; continue; }
    if (c != '"') continue;
    int fim = i + 1;
    bool escape = false;
    while (fim <= fecha) {
      char t = json[fim];
      if (escape) escape = false;
      else if (t == '\\') escape = true;
      else if (t == '"') break;
      ++fim;
    }
    if (fim > fecha) return -1;
    if (prof == 1 && json.substring(i + 1, fim) == nome) {
      int valor = fim + 1;
      while (valor <= fecha && (json[valor] == ' ' || json[valor] == '\n')) ++valor;
      if (valor <= fecha && json[valor] == ':') {
        ++valor;
        while (valor <= fecha && (json[valor] == ' ' || json[valor] == '\n')) ++valor;
        return valor;
      }
    }
    i = fim;
  }
  return -1;
}

// A tarefa de rede valida o remetente antes de aceitar ligacao, niveis e OTA.
// /status pode ser consultado por qualquer integrante do grupo autorizado.
bool parseTelegram(const String &json, long &id, String &chat,
                   String &remetente, String &texto, uint32_t &dataTelegram) {
  dataTelegram = 0;
  const int up = json.indexOf("\"update_id\":");
  if (up < 0) return false;
  id = json.substring(up + 12).toInt();
  const int m = json.indexOf("\"message\":{", up);
  if (m < 0) return false;
  const int abre = json.indexOf('{', m);
  int fecha = -1;
  if (!fecharObjetoJson(json, abre, fecha)) return false;
  const int pc = campoPrimeiroNivel(json, abre, fecha, "chat");
  const int pf = campoPrimeiroNivel(json, abre, fecha, "from");
  const int pt = campoPrimeiroNivel(json, abre, fecha, "text");
  const int pd = campoPrimeiroNivel(json, abre, fecha, "date");
  if (pd >= 0) {
    uint64_t v=0; int k=pd;
    while (k<=fecha && json[k]>='0' && json[k]<='9') {
      v=v*10+(json[k++]-'0'); if(v>UINT32_MAX) break;
    }
    if (k>pd && v<=UINT32_MAX && k<=fecha &&
        (json[k]==',' || json[k]=='}' || json[k]==' ')) dataTelegram=(uint32_t)v;
  }
  if (pc < 0 || pt < 0 || json[pc] != '{' || json[pt] != '"') return false;
  int fimChat = -1;
  if (!fecharObjetoJson(json, pc, fimChat) ||
      !lerIdObjeto(json, pc, fimChat, chat)) return false;
  remetente = "";
  if (pf >= 0 && json[pf] == '{') {
    int fimFrom = -1;
    if (fecharObjetoJson(json, pf, fimFrom))
      lerIdObjeto(json, pf, fimFrom, remetente);
  }
  if (!lerTextoJson(json, pt + 1, texto)) return false;
  texto.trim();
  // Botoes de timer no grupo enviam texto puro: -5 e +5.
  // Telegram precisa entregar texto comum: bot admin ou privacidade desativada.
  return texto.startsWith("/") || texto == "-5" || texto == "+5" ||
         texto == "-5 min" || texto == "+5 min";
}

String consultarUpdates(long offset) {
  WiFiClientSecure tls;
  tls.setInsecure();
  HTTPClient http;
  http.setConnectTimeout(2500);
  http.setTimeout(4000);
  String url = String("https://api.telegram.org/bot") + TG_TOKEN +
               "/getUpdates?offset=" + String(offset) + "&limit=1&timeout=0";
  if (!http.begin(tls, url)) return "";
  int codigo = http.GET();
  String resposta;
  if (codigo == 200) resposta = http.getString();
  http.end();
  return resposta;
}


// ===== SEGURANCA OTA V51.18: ASSINATURA ECDSA SHA-256 =====
// Chave PUBLICA: pode ser publicada. A chave PRIVADA nunca deve entrar no repo.
// A assinatura protege os BINs seguintes; a PRIMEIRA migracao precisa ser
// instalada por canal ja confiavel. Sem Secure Boot, nao protege contra
// alteracao fisica da flash ou outro firmware que substitua este verificador.
static const char OTA_PUBKEY_PEM[] = R"OTAKEY(-----BEGIN PUBLIC KEY-----
MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEtIRDu0wgQgIknYgl7bBoh8PXqkGa
gDSLruomZv1nGF0J+4FBKHieblWrVpyO2Zsnw40yLIbNavAHQS6g5z6vPw==
-----END PUBLIC KEY-----
)OTAKEY";
static const char *OTA_SIGNATURE_URL =
  "https://raw.githubusercontent.com/patinhastrader-sudo/bomba-repo/main/Bomba.ino.bin.sig";

static int valorHex(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// Assinatura DER da chave P-256, codificada em HEX ASCII.
// HTTPClient::writeToStream decodifica Transfer-Encoding: chunked;
// getStreamPtr() sozinho fornece bytes brutos e NAO deve ser usado aqui.
// Recebemos no maximo 512 bytes SEM alocacao dinamica.
class ColetorAssinaturaLimitado : public Stream {
 public:
  unsigned char dados[512] = {};
  size_t usados = 0;
  bool excedeu = false;

  size_t write(uint8_t b) override { return write(&b, 1); }
  size_t write(const uint8_t *p, size_t n) override {
    if (n > sizeof(dados) - usados) {
      excedeu = true;
      return 0;
    }
    if (n) memcpy(dados + usados, p, n);
    usados += n;
    return n;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
};

static bool obterAssinaturaBin(unsigned char *assinatura, size_t &tamanhoAssinatura) {
  tamanhoAssinatura = 0;
  if (!assinatura) return false;
  WiFiClientSecure tlsAssinatura;
  tlsAssinatura.setInsecure(); // Assinatura protege integridade do BIN, nao TLS geral.
  HTTPClient requisicao;
  requisicao.setConnectTimeout(7000);
  requisicao.setTimeout(15000);
  requisicao.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  if (!requisicao.begin(tlsAssinatura, OTA_SIGNATURE_URL)) return false;
  requisicao.addHeader("Accept-Encoding", "identity");
  requisicao.addHeader("Cache-Control", "no-cache");
  const int status = requisicao.GET();
  const int tamanhoHTTP = requisicao.getSize();
  if (status != HTTP_CODE_OK || tamanhoHTTP > 512 || tamanhoHTTP < -1) {
    requisicao.end();
    return false;
  }
  ColetorAssinaturaLimitado coletor;
  const int copiados = requisicao.writeToStream(&coletor);
  requisicao.end();
  if (copiados < 0 || coletor.excedeu ||
      (size_t)copiados != coletor.usados || coletor.usados == 0) return false;

  // HEX sem limite de linhas: ignorar espacos, tabs e CR/LF inclusive no meio.
  char hex[513] = {};
  size_t nHex = 0;
  for (size_t i = 0; i < coletor.usados; ++i) {
    const char c = (char)coletor.dados[i];
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
    if (nHex >= 512 || valorHex(c) < 0) return false;
    hex[nHex++] = c;
  }
  if (nHex < 16 || (nHex % 2) != 0 || nHex > 512) return false;
  tamanhoAssinatura = nHex / 2;
  for (size_t i = 0; i < tamanhoAssinatura; ++i) {
    int a = valorHex(hex[2*i]);
    int b = valorHex(hex[2*i+1]);
    if (a < 0 || b < 0) return false;
    assinatura[i] = (unsigned char)((a << 4) | b);
  }
  return true;
}

static bool autenticarFirmware(const unsigned char sha256[32],
                                const unsigned char *assinatura, size_t n) {
  mbedtls_pk_context chave;
  mbedtls_pk_init(&chave);
  const int p = mbedtls_pk_parse_public_key(&chave,
    (const unsigned char*)OTA_PUBKEY_PEM, sizeof(OTA_PUBKEY_PEM));
  bool ok = false;
  if (p == 0) {
    ok = (mbedtls_pk_verify(&chave, MBEDTLS_MD_SHA256,
                            sha256, 32, assinatura, n) == 0);
  }
  mbedtls_pk_free(&chave);
  return ok;
}

// Wi-Fi e token do Telegram FICAM NA NVS; jamais no BIN publico.
static String wifiArmazenado, senhaArmazenada, tokenArmazenado;
static bool credencialCompiladaValida(const char *s) {
  return s && s[0] != '\0' && strncmp(s, "__BOMBA_", 8) != 0;
}
static bool credencialSalvaValida(const String &s) {
  return !s.isEmpty() && !s.startsWith("__BOMBA_");
}
static bool carregarCredenciaisNVS() {
  Preferences cred;
  if (!cred.begin("bombaCred", false)) return false;
#ifdef FASE_MIGRACAO
  // Impede gravar marcadores e permite corrigir credenciais ja armazenadas.
  // Todos os 3 valores devem ser validos ANTES de gravar qualquer um.
  if (!credencialCompiladaValida(WIFI_SSID) ||
      !credencialCompiladaValida(WIFI_SENHA) ||
      !credencialCompiladaValida(TG_TOKEN)) {
    cred.end();
    Serial.println("[NVS] MIGRACAO NEGADA: credencial ausente ou marcador");
    return false;
  }
  if (cred.getString("ssid", "") != WIFI_SSID &&
      cred.putString("ssid", WIFI_SSID) == 0) { cred.end(); return false; }
  if (cred.getString("pass", "") != WIFI_SENHA &&
      cred.putString("pass", WIFI_SENHA) == 0) { cred.end(); return false; }
  if (cred.getString("token", "") != TG_TOKEN &&
      cred.putString("token", TG_TOKEN) == 0) { cred.end(); return false; }
#endif
  wifiArmazenado = cred.getString("ssid", "");
  senhaArmazenada = cred.getString("pass", "");
  tokenArmazenado = cred.getString("token", "");
  cred.end();
  if (!credencialSalvaValida(wifiArmazenado) ||
      !credencialSalvaValida(senhaArmazenada) ||
      !credencialSalvaValida(tokenArmazenado)) return false;
  WIFI_SSID = wifiArmazenado.c_str();
  WIFI_SENHA = senhaArmazenada.c_str();
  TG_TOKEN = tokenArmazenado.c_str();
  return true;
}

void otaGitHubNaRede() {
  // GitHub OTA autenticado por assinatura ECDSA-P256. Nenhum aviso Telegram
  // durante o download. A tarefa de seguranca continua desligando a bomba.
  if (!bloqueioOTA || motorLigado || WiFi.status() != WL_CONNECTED) {
    otaGithubSolicitada = false;
    return;
  }
  portENTER_CRITICAL(&motorMux);
  otaEmCurso = true;
  otaGithubSolicitada = false;
  portEXIT_CRITICAL(&motorMux);
  static MsgRede aviso; // uma unica tarefa de rede; evita uso de stack na OTA
  memset(&aviso, 0, sizeof(aviso));
  snprintf(aviso.chat, sizeof(aviso.chat), "%s", TG_PRIVADO);
  snprintf(aviso.texto, sizeof(aviso.texto),
           "Iniciando OTA assinada. Bomba parada e bloqueada.");
  enviarTelegramHTTPS(aviso);

  unsigned char sig[256] = {};
  size_t sigLen = 0;
  if (!obterAssinaturaBin(sig, sigLen)) {
    otaEmCurso = false;
    definirUltimoErroOTA("ASSINATURA AUSENTE/INVALIDA; SEM GRAVACAO");
    snprintf(aviso.texto, sizeof(aviso.texto),
             "OTA NEGADA: assinatura nao encontrada. Bomba bloqueada.");
    enviarTelegramHTTPS(aviso);
    return;
  }

  WiFiClientSecure githubTLS;
  githubTLS.setInsecure(); // Sem CA; ECDSA impede instalar BIN adulterado.
  HTTPClient githubHTTP;
  githubHTTP.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  githubHTTP.setConnectTimeout(7000);
  githubHTTP.setTimeout(20000);
  bool sucesso = false;
  int statusHTTP = -1;
  int tamanho = -1;
  size_t gravados = 0;
  int erroUpdate = 0;
  String falha = "";

  if (githubHTTP.begin(githubTLS, BIN_GITHUB)) {
    githubHTTP.addHeader("Accept-Encoding", "identity");
    githubHTTP.addHeader("Cache-Control", "no-cache");
    statusHTTP = githubHTTP.GET();
    if (statusHTTP == HTTP_CODE_OK) {
      tamanho = githubHTTP.getSize();
      const uint32_t disponivel = ESP.getFreeSketchSpace();
      if (tamanho < 100000 || (uint32_t)tamanho > disponivel) {
        falha = "TAMANHO BIN INVALIDO";
      } else if (!Update.begin((size_t)tamanho, U_FLASH)) {
        falha = "Update.begin falhou";
        erroUpdate = Update.getError();
      } else {
        // SHA do fluxo EXATO de bytes gravado. Nunca Update.end antes da assinatura.
        mbedtls_sha256_context sha;
        mbedtls_sha256_init(&sha);
        int erroHash = mbedtls_sha256_starts(&sha, 0);
        Stream *stream = githubHTTP.getStreamPtr();
        static unsigned char buffer[1024]; // so uma OTA por vez; economiza stack
        if (!stream) {
          erroHash = -1;
          falha = "STREAM GITHUB NULO";
        }
        unsigned long semDadosDesde = millis();
        while (!erroHash && gravados < (size_t)tamanho) {
          const size_t faltam = (size_t)tamanho - gravados;
          const size_t pedir = faltam < sizeof(buffer) ? faltam : sizeof(buffer);
          const size_t lidos = stream->readBytes((char*)buffer, pedir);
          if (lidos == 0) {
            if ((uint32_t)(millis() - semDadosDesde) > 20000UL) {
              falha = "TIMEOUT DOWNLOAD";
              break;
            }
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
          }
          semDadosDesde = millis();
          if (Update.write(buffer, lidos) != lidos) {
            falha = "ERRO GRAVACAO";
            erroUpdate = Update.getError();
            break;
          }
          erroHash = mbedtls_sha256_update(&sha, buffer, lidos);
          gravados += lidos;
        }
        unsigned char digest[32] = {};
        if (!erroHash && gravados == (size_t)tamanho) {
          erroHash = mbedtls_sha256_finish(&sha, digest);
        }
        mbedtls_sha256_free(&sha);
        if (erroHash && falha.isEmpty()) falha = "ERRO SHA256/STREAM";
        else if (gravados == (size_t)tamanho &&
                 !autenticarFirmware(digest, sig, sigLen))
          falha = "ASSINATURA DO FIRMWARE NAO CONFERE";
        else if (gravados == (size_t)tamanho) {
          sucesso = Update.end() && Update.isFinished();
          if (!sucesso) {
            falha = "Update.end falhou";
            erroUpdate = Update.getError();
          }
        }
        if (!sucesso) Update.abort();
      }
    } else falha = "HTTP GitHub falhou";
    githubHTTP.end();
  } else falha = "Nao abriu HTTPS GitHub";
  githubTLS.stop();
  // Em sucesso manter OTA ativa ate o reboot; impede rearme na janela final.
  if (!sucesso) otaEmCurso = false;
  if (sucesso) {
    definirUltimoErroOTA("SUCESSO ASSINADO");
    snprintf(aviso.texto, sizeof(aviso.texto),
             "OTA ASSINADA OK (%u bytes). Reiniciando.", (unsigned)gravados);
    enviarTelegramHTTPS(aviso);
    delay(450);
    ESP.restart();
  } else {
    definirUltimoErroOTA(falha + " HTTP=" + String(statusHTTP) +
                        " bytes=" + String(gravados) + "/" + String(tamanho) +
                        " U=" + String(erroUpdate));
    snprintf(aviso.texto, sizeof(aviso.texto),
             "OTA REJEITADA: %s; HTTP=%d; bytes=%u/%d. Bomba travada.",
             falha.c_str(), statusHTTP, (unsigned)gravados, tamanho);
    enviarTelegramHTTPS(aviso);
    Serial.println("[OTA] " + lerUltimoErroOTA());
  }
}

void tarefaRede(void *arg) {
  bool sincronizado = false;
  uint32_t ultimaConsulta = 0, ultimaConexao = 0, ultimoReenvio = 0;
  uint32_t intervaloReenvio = INTERVALO_REENVIO_TELEGRAM_MS;
  uint8_t tentativasEnvio = 0;
  bool tinhaConexao = false;
  static MsgRede pendente = {}; // reduz stack na tarefa HTTPS
  bool possuiPendente = false;
  for (;;) {
    if (WiFi.status() != WL_CONNECTED) {
      if ((uint32_t)(millis()-ultimaConexao) > 15000UL) {
        ultimaConexao = millis();
        WiFi.reconnect();
      }
      tinhaConexao = false;
      sincronizado = false;
      telegramSincronizado = false;
      vTaskDelay(pdMS_TO_TICKS(300));
      continue;
    }
    if (!tinhaConexao) {
      tinhaConexao = true; ultimaConsulta = millis();
      configTime(0, 0, "pool.ntp.org", "time.google.com"); // assincrono, UTC
    }
    if (!sincronizado) {
      // Nao repetir comandos que chegaram antes do boot, ou durante desconexao.
      String j = consultarUpdates(-1);
      if (j.indexOf("\"ok\":true") >= 0) {
        int at = j.indexOf("\"update_id\":");
        if (at >= 0) {
          long ultimo = j.substring(at + 12).toInt();
          if (ultimo > telegramId) { telegramId = ultimo; prefs.putLong("lastTG", telegramId); }
        }
        String confirma = consultarUpdates(telegramId+1);
        sincronizado = confirma.indexOf("\"ok\":true") >= 0;
        telegramSincronizado = sincronizado;
      }
    }
    if (!possuiPendente && filaSaida && xQueueReceive(filaSaida, &pendente, 0) == pdTRUE) {
      possuiPendente = true;
      tentativasEnvio = 0;
      intervaloReenvio = INTERVALO_REENVIO_TELEGRAM_MS;
      // Primeira tentativa assim que sair da fila.
      ultimoReenvio = millis() - intervaloReenvio;
    }
    if (possuiPendente && (uint32_t)(millis()-ultimoReenvio) >= intervaloReenvio) {
      ultimoReenvio = millis();
      int httpEnvio = -1;
      const bool enviado = enviarTelegramHTTPS(pendente, &httpEnvio);
      if (enviado) {
        possuiPendente = false;
      } else {
        ++tentativasEnvio;
        // 400: HTML/texto invalido. 401/403/404: token/chat/permissao.
        // Esses erros nao se corrigem com mais tentativas da mesma mensagem.
        const bool falhaPermanente = httpEnvio == 400 || httpEnvio == 401 ||
                                     httpEnvio == 403 || httpEnvio == 404;
        intervaloReenvio = (httpEnvio == 429) ? INTERVALO_REENVIO_429_MS :
                            INTERVALO_REENVIO_TELEGRAM_MS;
        if (falhaPermanente || tentativasEnvio >= MAX_TENTATIVAS_TELEGRAM) {
          Serial.printf("[TELEGRAM] Mensagem descartada: HTTP=%d, tentativas=%u\n",
                        httpEnvio, (unsigned)tentativasEnvio);
          possuiPendente = false; // Liberar a fila. Nao reiniciar ESP32.
        }
      }
    }
    if (otaGithubSolicitada) otaGitHubNaRede();
    if (sincronizado && (uint32_t)(millis()-ultimaConsulta) >= 1500UL) {
      ultimaConsulta = millis();
      String j = consultarUpdates(telegramId+1);
      if (j.indexOf("\"ok\":true") >= 0) {
        long id = -1; String chat, remetente, c;
        uint32_t dataTelegram=0;
        bool achou = parseTelegram(j, id, chat, remetente, c, dataTelegram);
        if (!achou) {
          int at = j.indexOf("\"update_id\":");
          if (at >= 0) id = j.substring(at + 12).toInt();
        }
        if (id >= 0 && id > telegramId) {
          telegramId = id;
          // A maioria dos updates (ex.: /nivel a cada minuto) fica
          // somente em RAM. Sincronizacao de boot descarta backlog antigo.
          // Persistimos ID em NVS somente ANTES de comandos criticos.
          if (achou && (chat == TG_PRIVADO || chat == TG_GRUPO)) {
            // Remetente autorizado: /ligar e /nivel requerem SEU usuario,
            // mesmo que os comandos aparecam no grupo.
            String comandoNormalizado = c;
            int a = comandoNormalizado.indexOf('@');
            if (a > 0) {
              int e = comandoNormalizado.indexOf(' ', a);
              comandoNormalizado.remove(a, (e < 0) ? comandoNormalizado.length()-a : e-a);
            }
            comandoNormalizado.toLowerCase();
            const bool eComandoLeitura = comandoNormalizado == "/status";
            const bool eParada = comandoNormalizado == "/desligar";
            const bool eDono = remetente == TG_PRIVADO;
            if (!eDono && !eComandoLeitura && !eParada) continue;
            comandoNormalizado.trim();
            const bool timerAlias = comandoNormalizado == "-5 min" || comandoNormalizado == "+5 min" ||
              comandoNormalizado == "/tempo -5" || comandoNormalizado == "/tempo +5" ||
              comandoNormalizado == "/tempo -5min" || comandoNormalizado == "/tempo +5min";
            const bool comandoCritico = timerAlias || comandoNormalizado == "/ligar" ||
                                        comandoNormalizado == "/desligar" ||
                                        comandoNormalizado == "/auto" ||
                                        comandoNormalizado == "/automatico" ||
                                        comandoNormalizado == "/manual" ||
                                        comandoNormalizado == "-5" ||
                                        comandoNormalizado == "+5" ||
                                        comandoNormalizado == "/atualizar" ||
                                        comandoNormalizado == "/confirmar_ota" ||
                                        comandoNormalizado == "/rearmar";
            if (comandoCritico) {
              // Evita executar uma partida/OTA antiga apos um reboot.
              // A chave lastTG NAO e escrita para atualizacoes de nivel.
              prefs.putLong("lastTG", telegramId);
            }
            ComandoRede cmd = {};
            chat.toCharArray(cmd.chat, sizeof(cmd.chat));
            c.toCharArray(cmd.texto, sizeof(cmd.texto));
            cmd.recebidoMs = millis();
            cmd.dataTelegram = dataTelegram;
            if (filaComandos) xQueueSend(filaComandos, &cmd, 0);
          }
        }
      }
    }
    vTaskDelay(pdMS_TO_TICKS(75));
  }
}

void setup() {
  // DESLIGAR RELES ANTES de Wi-Fi, Telegram, OTA, tarefas e resto.
  digitalWrite(PIN_LIGAR, HIGH);
  digitalWrite(PIN_FREIO, LOW);
  pinMode(PIN_LIGAR, OUTPUT);
  pinMode(PIN_FREIO, OUTPUT);
  delay(50);
  Serial.begin(115200);
  motivoBoot = descreverMotivoBoot();
  Serial.println("[BOOT] V51.27-R2 RA-02. Inicio com MOTOR DESLIGADO.");
  Serial.println("[BOOT] Motivo: " + motivoBoot);
  ultimoLoopMs = millis();
  prefs.begin("bomba51rx", false);  // mesma chave Telegram da V51.07
  telegramId = prefs.getLong("lastTG", 0);
  prefsTimerPronta = prefsTimer.begin("tempoBomba", false);
  if (prefsTimerPronta) {
    const uint32_t minutos = prefsTimer.getUInt("limiteMin", 35);
    if (minutos >= 5 && minutos <= 35 && (minutos % 5) == 0)
      timerEscolhidoMs = minutos * 60000UL;
  } else {
    Serial.println("[NVS] Timer nao persistente; ajustes serao recusados.");
  }
  filaSaida = xQueueCreate(12, sizeof(MsgRede)); // +4192 bytes de payload; fila ainda finita
  filaComandos = xQueueCreate(8, sizeof(ComandoRede));
  if (!filaSaida || !filaComandos) { falhaFatalSetup=true; travaSeguranca=true; desligarSaidas(); }

  // Carregar NVS antes de qualquer Wi-Fi / Telegram.
  const bool credenciaisValidas = carregarCredenciaisNVS();
  if (!credenciaisValidas) {
    falhaFatalSetup = true;
    travaSeguranca = true;
    desligarSaidas();
    Serial.println("[FATAL] Credenciais NVS ausentes. Motor BLOQUEADO.");
  }
  // Radio inicializado ANTES da rede; suas recuperacoes sao limitadas.
  iniciarRadio();
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  if (credenciaisValidas) WiFi.begin(WIFI_SSID, WIFI_SENHA);

  if (xTaskCreatePinnedToCore(tarefaSeguranca, "SegurancaBomba", 3072,
                              nullptr, 3, nullptr, 1) != pdPASS) {
    falhaFatalSetup = true;
    travaSeguranca = true;
    desligarSaidas();
    Serial.println("[FATAL] Sem tarefa de seguranca; acionamento bloqueado");
  }
  if (credenciaisValidas) {
    if (xTaskCreatePinnedToCore(tarefaRede, "TelegramHTTPS", 20480,
                                nullptr, 1, nullptr, 0) != pdPASS) {
      falhaFatalSetup = true;
      travaSeguranca = true;
      desligarSaidas();
      Serial.println("[FATAL] Sem tarefa de rede; acionamento bloqueado");
    }
  } else {
    // Nao criar tarefa de rede sem credenciais: nenhuma reconexao automatica.
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
  }
  // Nao montar relatorio aqui: antes do DHCP apareceria IP 0.0.0.0.
  // Avisos de boot e primeiro pacote sao despachados no loop apos ter IP.
}

void loop() {
  ultimoLoopMs = millis();
  if (WiFi.status() == WL_CONNECTED) ultimoWifiOkMs = millis();
  supervisionar();
  lerRadio();
  supervisionarRadio();

  // V51.13: evitar criar String em cada passagem do loop (2 ms).
  // Consultar estado de IP/Telegram somente enquanto houver avisos pendentes.
  // Primeiro envia boot privado, depois online no grupo; primeiro pacote no privado.
  if (!bootPrivadoEnfileirado || !bootGrupoEnfileirado || primeiroPacoteAvisoPendente) {
    const bool redePronta = WiFi.status() == WL_CONNECTED &&
                            WiFi.localIP() != IPAddress(0, 0, 0, 0) &&
                            telegramSincronizado;
    if (redePronta && !bootPrivadoEnfileirado)
      bootPrivadoEnfileirado = enfileirar(TG_PRIVADO, relatorioInicializacaoPrivado());
    if (redePronta && bootPrivadoEnfileirado && !bootGrupoEnfileirado)
      bootGrupoEnfileirado = enfileirar(TG_GRUPO, relatorioInicializacaoGrupo());
    if (redePronta && bootPrivadoEnfileirado && primeiroPacoteAvisoPendente) {
      if (enfileirar(TG_PRIVADO, primeiroPacoteTexto))
        primeiroPacoteAvisoPendente = false;
    }
  }
  if (WiFi.status() == WL_CONNECTED && !otaArduinoPronto) {
    ArduinoOTA.setHostname("BOMBA-ESP32");
    ArduinoOTA.onStart([]() {
      autoLoRaArmado = false;
      bloqueioOTA = true;
      travaSeguranca = true;
      otaArduinoEmCurso = true;
      desligarSaidas();
      if (!tripAssincrono) ultimaRazao = "ARDUINO OTA";
    });
    ArduinoOTA.onError([](ota_error_t error) {
      // Continuar TRAVADA mesmo apos erro de OTA.
      otaArduinoEmCurso = false;
      Serial.printf("ArduinoOTA erro %u\n", (unsigned)error);
    });
    ArduinoOTA.begin();
    otaArduinoPronto = true;
  }
  // Evitar dois escritores da flash. O handle local roda no loop.
  if (otaArduinoPronto && !otaGithubSolicitada && !otaEmCurso) ArduinoOTA.handle();

  ComandoRede cmd;
  uint8_t n = 0;
  while (filaComandos && n < 3 && xQueueReceive(filaComandos, &cmd, 0) == pdTRUE) {
    tratarComando(cmd);
    ++n;
  }
  if (confirmacaoOTA &&
      (uint32_t)(millis()-confirmacaoOTAInicio) > PRAZO_CONFIRMA_OTA_MS)
    confirmacaoOTA = false;
  delay(2);
}
