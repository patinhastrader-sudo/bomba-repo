/*
  BOMBA V51.27-R4-OP3-REMOTO-REC3 - RA-02 (TIMER SEM CORTE POR AUSENCIA LORA) (NVS + OTA ASSINADA) SX1278 + PYTHON/TELEGRAM + GITHUB OTA
  Base obrigatoria: commit 3b78ed4 (blob 2205bdc84e24be7e937fe50d872609b4e1327f09).

  OPERACIONAL OP3-REMOTO-REC: base OP3-REMOTO-IMEDIATO (boot sem espera fixa, reconhecimento remoto
  em 2 passos da trava de radio) + recuperacao automatica do SX1278 em ciclo apos 5s da partida
  quando em contingencia remota, retomando leitura LoRa e corte por LORA CHEIO no mesmo ciclo.
  No grupo: sete botoes /ligar, /desligar, /status, /manual, /automatico, -5, +5.
  No privado: /diagnostico, /rearmar, /lora, OTA e configuracoes restritas ao administrador.

  Compatibilidade caixa V26.76: 433 MHz, SF12, BW125k, CR4/5,
  sync word 0x12, CRC desabilitado, strings VAZIO/MEIO/CHEIO.

  O LoRa monitora e CHEIO desliga no AUTO. Na OP3, /auto permanece autorizado
  entre ciclos normais por caixa cheia e impedimentos temporais de anticiclagem,
  sempre exigindo 2 NOVOS pacotes VAZIO separados por pelo menos 8s apos liberar
  impedimentos. /desligar (parada intencional) e falhas graves desarmam e persistem em NVS.
  O Python tambem pode enviar /nivel ... e /ligar pelo Telegram.
  A bomba so pode ligar com nivel RECENTE (LoRa ou Python). CHEIO bloqueia
  salvo no MANUAL temporario para uso fora da caixa, com saida de agua segura.
  Durante o bombeamento, simples falta de nivel por 90s gera AVISO.
  Falha interna confirmada do radio corta e trava (V51.28-R3).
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
// V51.28-R3 BANCADA SIMULADA (R039): falha interna do SX1278 confirmada -> corte/trava.
// Recuperacao exclusiva OFF; configuracao + pacote novo antes de /rearmar.
// Silencio simples continua sendo aviso; RX_SINGLE, NRESET e RF preservados.
// Candidata NAO compilada/validada em ESP32. Nao publicar antes da auditoria.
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
#include <esp_ota_ops.h>
#include <esp_timer.h>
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
// Recuperacao periodica com cadencia limitada, sem cota vitalicia.
static const uint32_t CONFIRMA_RADIO_MS = 150UL, ESPERA_REC_RADIO_MS = 2000UL;

// 90 s valem para VALIDAR novas partidas e mostrar nivel/sinal antigo.
// Uma bomba JA LIGADA nao desliga apenas por falta de atualizacao LoRa/Python.
// O timer e as protecoes fisicas independentes continuam indispensaveis.
static const uint32_t MAX_IDADE_NIVEL_MS = 90000UL;

// Partida autonoma exige autorizacao /auto (persistida em bombaProt/autoModo),
// 2 NOVOS VAZIO separados por 8 s apos fim de impedimentos, nivel/Wi-Fi recentes,
// timer e segurancas livres. Parada intencional (/desligar) e falhas graves desarmam.
// Se nao houver boia de corte independente, DESATIVE o acionamento fisico.
static const bool PARTIDA_AUTOMATICA_LORA = true;

// Somente para instalacao COM boia de corte maximo e protecao contra seco.
// R034/R035/R036: parametros provisorios, campo nao validado.
// Controlador real presente. Portao de software nao comprova seguranca fisica.
// Portao de software de cada boot, NAO homologacao eletrica/hidraulica.
// Nunca inicia um ciclo antes da confirmacao de rede + verificacao OTA.
static bool perfilProntoSoftware = false; // escritor loop; publicacao sob motorMux
static bool credenciaisBootOk = false;
static uint32_t redeBootConfirmada = 0; // atomicamente Core 0 -> loop
static uint64_t proximaVerificacaoBoot = 0;
static bool avisoBootAtrasado = false, slotAlternativoBootavel = false;
static int estadoImagemBoot = -1, erroEstadoImagem = -1, erroConfirmacaoImagem = -1;
// R069: nao marcar automaticamente a imagem antes da verificacao da aplicacao.
extern "C" bool verifyRollbackLater() { return true; }

// R065: 10 min OFF, 20 min entre inicios e 3 tentativas/60 min sao escolhas
// provisorias de engenharia, NAO especificacao do motor nem autorizacao de campo.
static constexpr uint64_t REPOUSO_MS = 600000ULL;
static constexpr uint64_t ENTRE_PARTIDAS_MS = 1200000ULL;
static constexpr uint64_t JANELA_PARTIDAS_MS = 3600000ULL;
static constexpr uint8_t LIMITE_PARTIDAS = 3;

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
// /ligar, /desligar, /status, /auto e /automatico liberados a integrantes do grupo principal.
// /manual, -5, +5, /nivel, /diagnostico, /rearmar, /lora e OTA restritos ao administrador.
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

enum : uint8_t {
  COMP_NENHUM = 0,
  COMP_POS_PARADA = 1,
  COMP_BOOT_NIVEL = 2,
  COMP_BOOT_ONLINE = 3
};
struct MsgRede { char chat[24]; char texto[1024]; bool snapshot; uint8_t tipoComplemento; uint32_t seqEstado; uint64_t expiraMonoMs; uint32_t geracaoNivelMsg; };
struct ComandoRede { char chat[24]; char texto[80]; uint32_t recebidoMs; uint32_t dataTelegram; uint32_t geracaoParada; bool ehDono; };
// R070/OP3: prototipos explicitos apos os tipos, para o preprocessador Arduino.
void solicitarCheioRede(const ComandoRede &cmd);
void solicitarParadaCheioRede(bool privado);
bool snapshotObsoleto(const MsgRede &msg);
void reabrirComplementoDescartado(const MsgRede &msg, bool postAmbiguo);
void confirmarComplementoEnviado(const MsgRede &msg);
void notificarComplementoDescartadoFalha(const MsgRede &msg, bool permanente);
void tratarComando(const ComandoRede &comando);
void agendarAutoNvsSobLock(uint8_t modo, bool permitirLimparFalhaGrave = false);
bool sincronizarAutoNVS(bool forcarAgora = false);
const char* nomeAutoModoNvs(uint8_t modo);
static QueueHandle_t filaSaida = nullptr;
static QueueHandle_t filaAlertas = nullptr; // independente de diagnosticos
static uint32_t alertasPerdidos = 0, alertasEntregues = 0;
static uint32_t relatoriosObsoletosDescartados=0, relatoriosPerdidos=0;
static uint32_t seqEstadoMotor=0; // motorMux; RAM/boot, filas nao sobrevivem reboot
static uint32_t ultimaParadaSeq=0, episodioSeq=0;
static bool aguardaNivelPosParada=false;
static uint64_t episodioAte=0;
static uint32_t ultimaTentativaComplemento=0;
static bool tentouComplemento=false;
static bool transicaoPendente=false;
static uint32_t transicaoPendenteSeq=0, ultimaTentativaTransicaoMs=0;
static uint32_t comandosDescartados = 0;
static volatile uint32_t geracaoParadaRede = 0;
static bool confirmaParadaPrivado=false, confirmaParadaGrupo=false, confirmaParadaCheioPrivado=false; // sob motorMux
static QueueHandle_t filaComandos = nullptr;
static ComandoRede cheioRemotoEvento={};
static volatile bool cheioRemotoPendente=false; // motorMux; nunca depende de fila normal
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
static volatile uint8_t motivoTrip = 0; // 1 timer; 2 loop; 3 OTA; 4 WiFi; 5 manual; 6 radio; 7 WiFi reserva; 8 parada remota; 10 CHEIO remoto; 11 backlog/sem sincronismo; 12 parada auxiliar CHEIO (Python)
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
// Estado e contadores de recuperacao: somente loop/setup.
// falhaRadioCorte: EXCLUSIVA para corte emergencial em ciclo (motorMux).
// falhaRadioAtiva/falhaRadioFoiEmCiclo: rastreiam episodio de falha interna no loop
// (inclusive em repouso OFF), desacopladas do corte em ciclo.
// Contingencia remota (sem manutencao eletrica presencial do RA-02):
// false = reset do SX1278 com bomba ja ligada nao corta aos 300ms; suspende LoRa,
//         alerta o privado, mantem timer/Python (/parar_cheio)/desligar ativos,
//         recupera o radio em OFF e bloqueia NOVAS partidas ate pacote fisico novo.
// true  = modo estrito pos-manutencao (corte imediato + trava persistente radioCarga).
static const bool CORTAR_MOTOR_FALHA_RADIO_EM_CICLO = false;
static uint32_t falhasRadioEmCicloContingencia = 0; // contador RAM/boot
static volatile bool falhaRadioCorte = false;
static bool falhaRadioAtiva = false;
static bool falhaRadioFoiEmCiclo = false;
static bool radioExigePacote = false;
static bool radioAguardaRx = false; // rotina nominal: nao bloqueia Python, mas nao declara LoRa OK
enum : uint8_t { RAD_OK, RAD_SUSPEITO, RAD_FALHA, RAD_AGUARDA_PACOTE };
enum : uint8_t { SAUDE_OK, SAUDE_SPI, SAUDE_FSK, SAUDE_MODO, SAUDE_CFG, SAUDE_INIT };
static uint8_t estadoRadio = RAD_OK, causaRadio = SAUDE_OK, confirmacoesRadio = 0;
static uint32_t recFalhaRadio = 0, recTotalRadio = 0;
static uint8_t etapaFalhaRadio = 0, etapaSilencioRadio = 0;
static uint32_t ultimaConfirmacaoRadioMs = 0, ultimaRecRadioMs = 0;
static uint32_t falhaDetectadaMs = 0, primeiroDefeitoCicloMs = 0;
static bool primeiroDefeitoCicloFeito = false, recTotalFeita = false;
static uint32_t episodiosRadio = 0, recValidadaRadio = 0;
static bool alertaCotaSilencio = false, alertaFalhaPersistente = false;
static uint32_t ultimaTentativaAlertaPersistenteMs = 0;
static bool tentouAlertaPersistente = false;
static uint32_t recManualRadio = 0;
static uint32_t glitchesSpiRefutados = 0, primeiraFalhaConfirmadaCicloMs = 0;
static bool primeiraFalhaConfirmadaCicloFeita = false;
static bool radioBloqueiaPartida() {
  return estadoRadio != RAD_OK || radioExigePacote || falhaRadioAtiva || falhaRadioCorte;
}
const char* nomeEstadoRadio() {
  switch (estadoRadio) {
    case RAD_SUSPEITO: return "SUSPEITO";
    case RAD_FALHA: return "FALHA";
    case RAD_AGUARDA_PACOTE: return "AGUARDA PACOTE";
    default: return "CONFIG OK";
  }
}
const char* nomeCausaRadio() {
  switch (causaRadio) {
    case SAUDE_SPI: return "SPI/VERSION";
    case SAUDE_FSK: return "FSK (RESET SUSPEITO)";
    case SAUDE_MODO: return "MODO/BANCO";
    case SAUDE_CFG: return "CONFIG";
    case SAUDE_INIT: return "INIT";
    default: return "NENHUMA";
  }
}
static uint32_t ultimoInicioRadioMs = 0;
static uint32_t ultimoPacoteLoRaMs = 0;
static uint64_t ultimoPacoteLoRaMonoMs=0; // somente pacote fisico valido
static uint32_t recuperacoesRadio = 0;
static uint32_t tentativasRadio = 0;
static uint32_t falhasRadio = 0;
static uint32_t pacotesLoRaValidos = 0;
static uint32_t pacotesLoRaInvalidos = 0;
static uint32_t totalVaziosConsecutivos = 0;
static uint32_t ultimoVazioAutoMs = 0;
static uint32_t geracaoPrimeiroVazio = 0;
static volatile bool autoLoRaArmado = false; // Definido no boot conforme bombaProt/autoModo e integridade.
static int ultimoRSSI = 0;
static float ultimoSNR = 0.0f;
// Exclusivos do loop (incluindo setup). IRQ amostrada, NAO contagem integral.
struct AmostraRadio {
  uint32_t consultas, positivos, zeros, amostras, versaoRuim, modoRuim, configRuim;
  uint32_t irqTimeout, irqRxDone, irqCrc, irqHeader, amostrasRSSI;
  uint32_t instanteMs, instanteRSSIMs;
  uint8_t versao, modo, frf[3], modem[3], sync, irq;
  bool bancoLoRaValido;
  int16_t rssiUlt, rssiMin, rssiMax;
};
static AmostraRadio diagRadio[2] = {}; // 0 parado, 1 ligado (comando)
static uint32_t ultimaAmostraRadioMs = 0;
static bool amostraRadioFeita = false;
static uint32_t tentativaAutoMs[3] = {}; // mesma cota original; uptime ms
static uint32_t tentativaManualRadioMs = 0;
static bool tentativaManualRadioFeita = false;
static bool baselineRadioValida = false;
// Baseline nominal verificada por classificarRadio; nao manter copia morta.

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
static volatile bool cicloSobreporCheio = false; // true SOMENTE em ciclo iniciado pelo dono com /manual vigente
static volatile uint32_t inicioModoManualMs = 0;
static volatile uint32_t timerCicloMinutos = TIMER_MAXIMO_PERMITIDO_MS / 60000UL;
static volatile uint32_t tripTimerMinutos = 0;
static volatile bool tripTimerComCheioValido = false;
static volatile bool tripTimerEmManual = false;
static bool alertaTimerGrupoPendente = false;
static String alertaTimerGrupoTexto = "";
static uint32_t ultimaTentativaAlertaTimerMs = 0;
static const uint32_t DURACAO_MANUAL_MS = 15UL * 60000UL;
// Excecao APENAS para /manual autorizado pelo administrador, com mangueira desviada
// da caixa e supervisao. Nao desativa boia fisica, termico, protecao contra seco
// ou demais cortes. O firmware nao confirma fisicamente o destino da agua.
static const bool SOBREPOR_CHEIO_MANUAL = true;

bool manualDentroPrazo() {
  return modoManual &&
    (uint32_t)(millis() - inicioModoManualMs) < DURACAO_MANUAL_MS;
}
bool ignorarCheioManual() {
  return SOBREPOR_CHEIO_MANUAL && manualDentroPrazo();
}
// Durante bombeamento, somente ciclo explicitamente iniciado pelo administrador em /manual
// pode ignorar sinal CHEIO. Partida normal de familiar ou AUTO nunca herda essa excecao.
bool cicloIgnoraCheio() {
  return cicloSobreporCheio && ignorarCheioManual();
}
uint32_t manualRestanteSeg() {
  if (!modoManual) return 0;
  uint32_t decorrido = (uint32_t)(millis() - inicioModoManualMs);
  return decorrido >= DURACAO_MANUAL_MS ? 0 :
      (DURACAO_MANUAL_MS - decorrido + 999UL) / 1000UL;
}
static bool otaArduinoPronto = false;
static bool confirmacaoOTA = false;
static uint32_t confirmacaoOTAInicio = 0, confirmacaoOTAGeracao=0;
static bool confirmacaoLimparRadio = false;
static uint32_t confirmacaoLimparRadioInicio = 0, confirmacaoLimparRadioGeracao = 0;
static long telegramId = 0, ultimoIdPersistido=0;
static String ultimaRazao = "INICIALIZACAO";
static String motivoBoot = "DESCONHECIDO";
static bool bootPrivadoEnfileirado = false;
static bool bootGrupoEnfileirado = false;
static volatile bool bootGrupoSemNivel = false; // protegido por motorMux
static bool primeiroPacoteAvisoPendente = false;
static volatile bool primeiroPacoteGrupoPendente = false; // protegido por motorMux
static volatile bool primeiroPacoteGrupoEmVoo = false; // protegido por motorMux
static volatile bool primeiroPacoteGrupoEntregue = false; // protegido por motorMux
static volatile bool primeiroPacoteCapturado = false; // escrito sob motorMux
static uint8_t reaberturasPrimeiroGrupo = 0; // protegido por motorMux
static constexpr uint8_t MAX_REABERTURAS_BOOT_GRUPO = 8;
static constexpr uint64_t PRAZO_BOOT_NIVEL_GRUPO_MS = 1800000ULL;
static uint32_t ultimaTentativaPrimeiroGrupoMs = 0;
static bool tentouPrimeiroGrupo = false;
static String primeiroPacoteTexto = "";
static volatile uint32_t statusGrupoProcessados = 0;
static volatile bool telegramSincronizado = false;
// Alerta sem desligamento: apenas uma notificacao por episodio de sinal antigo.
// Controlado no loop principal, sem uso de rede na tarefa de seguranca.
static bool avisoNivelAntigoEnviado = false;
static uint32_t ultimoAvisoNivelTentativaMs = 0;
static bool tentouAvisoNivel=false;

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
static NivelCaixa nivelCaixa = NIVEL_INDEFINIDO; // ultimo historico, NAO decisao atual
static uint32_t ultimaConfirmacaoNivelMs = 0;
struct RegistroNivel { NivelCaixa valor; uint64_t monoMs; bool valido; };
static RegistroNivel nivelLoRa={}, nivelPython={};
static uint32_t geracaoNivel=0;
uint64_t agoraMonoMs();
// Chamar apenas no loop ou sob motorMux. A validade LoRa nao depende do Python.
NivelCaixa nivelAtual(uint8_t *origem, uint64_t *vence);
NivelCaixa nivelAtual(uint8_t *origem, uint64_t *vence) {
  const uint64_t agora=agoraMonoMs();
  const bool lora=nivelLoRa.valido && estadoRadio==RAD_OK && radioPronto && !radioAguardaRx && !radioExigePacote &&
    agora>=nivelLoRa.monoMs && agora-nivelLoRa.monoMs<=MAX_IDADE_NIVEL_MS;
  const bool py=nivelPython.valido && agora>=nivelPython.monoMs && agora-nivelPython.monoMs<=MAX_IDADE_NIVEL_MS;
  uint8_t fonte=0;
  if (!cheioRemotoPendente) {
    if (lora && py) {
      // CHEIO fresco de qualquer fonte prevalece para seguranca e exibicao.
      if (nivelLoRa.valor==NIVEL_CHEIO && nivelPython.valor!=NIVEL_CHEIO) fonte=1;
      else if (nivelPython.valor==NIVEL_CHEIO && nivelLoRa.valor!=NIVEL_CHEIO) fonte=2;
      else fonte=nivelLoRa.monoMs>=nivelPython.monoMs ? 1 : 2;
    } else if (lora) fonte=1;
    else if (py) fonte=2;
  }
  if (origem) *origem=fonte;
  if (vence) *vence=fonte==1 ? nivelLoRa.monoMs+MAX_IDADE_NIVEL_MS : fonte==2 ? nivelPython.monoMs+MAX_IDADE_NIVEL_MS : 0;
  return fonte==1 ? nivelLoRa.valor : fonte==2 ? nivelPython.valor : NIVEL_INDEFINIDO;
}
void registrarNivelFonte(bool python, NivelCaixa valor);
void registrarNivelFonte(bool python, NivelCaixa valor) {
  portENTER_CRITICAL(&motorMux);
  RegistroNivel &r=python ? nivelPython : nivelLoRa;
  if (!r.valido || r.valor!=valor) ++geracaoNivel;
  r.valor=valor; r.monoMs=agoraMonoMs(); r.valido=true;
  if (!python) ultimoPacoteLoRaMonoMs=r.monoMs;
  nivelCaixa=valor; ultimoNivelAtualizadoMs=millis(); ultimaConfirmacaoNivelMs=ultimoNivelAtualizadoMs;
  portEXIT_CRITICAL(&motorMux);
}

bool nivelRecente() {
  return !radioBloqueiaPartida() && nivelAtual(nullptr,nullptr)!=NIVEL_INDEFINIDO;
}



bool nivelPermitePartida(bool permitirExcecaoManual = false) {
  if (cheioRemotoPendente || radioBloqueiaPartida() || (modoManual && !manualDentroPrazo())) return false;
  const NivelCaixa n = nivelAtual(nullptr,nullptr);
  if (!nivelRecente() || n == NIVEL_INDEFINIDO) return false;
  return n != NIVEL_CHEIO || (permitirExcecaoManual && ignorarCheioManual());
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
// Fila finita e separada. Sem rede/flash/espera no caminho de seguranca.
// Se cheia, contabiliza perda (RAM/boot); nao promete entrega garantida.
bool enfileirarAlerta(const char* chat, const String &texto) {
  if (!filaAlertas || texto.length() >= sizeof(MsgRede::texto)) {
    __atomic_add_fetch(&alertasPerdidos, 1U, __ATOMIC_RELAXED); return false;
  }
  MsgRede m = {};
  snprintf(m.chat, sizeof(m.chat), "%s", chat);
  texto.toCharArray(m.texto, sizeof(m.texto));
  if (xQueueSend(filaAlertas, &m, 0) != pdTRUE) {
    __atomic_add_fetch(&alertasPerdidos, 1U, __ATOMIC_RELAXED); return false;
  }
  return true;
}
void notificarAlerta(const String &texto) { enfileirarAlerta(TG_GRUPO, texto); }


// ====== ANTICICLAGEM R034/R035/R036 ======
// Todos os campos abaixo, exceto objeto Preferences, protegidos por motorMux.
// Janela inteira apos TODO boot: nao confiar em UTC, nem em historico parcial.
// NVS separada: contador duravel de reservas, gravado antes de qualquer pulso.
static Preferences prefsProt;
static bool protNvsOk = false, partidaEmAndamento = false;
static uint32_t cortesRadioCarga = 0; // historico monotono; somente loop/setup
static uint32_t radioCargaReconhecida = 0; // ultima ocorrencia reconhecida
static bool radioCargaPendente() {
  return cortesRadioCarga == UINT32_MAX || cortesRadioCarga != radioCargaReconhecida;
}
static uint64_t auxiliarDesligaAte = 0;
static uint32_t geracaoPartida = 0, reservasDuraveis = 0, abortadasProt = 0, partidasProt = 0;
static uint64_t repousoAte = 0, entreAte = 0, bootAte = 0;
static uint64_t partidasJanela[LIMITE_PARTIDAS] = {};
static uint8_t qtdJanela = 0;
static uint8_t origemRepouso = 0; // 0 boot, 1 parada, 2 aborto
enum : uint8_t {
  AUTO_NVS_DESCONHECIDO = 0,
  AUTO_NVS_ARMADO = 1,
  AUTO_NVS_PARADA_INT = 2,
  AUTO_NVS_FALHA_GRAVE = 3
};
static uint8_t autoModoNvs = AUTO_NVS_DESCONHECIDO; // ultimo valor lido/salvo em bombaProt
static uint8_t autoNvsDesejado = AUTO_NVS_DESCONHECIDO; // protegido por motorMux
static bool autoNvsPendente = false; // protegido por motorMux
static bool autoNvsFalhaAtiva = false; // protegido por motorMux
static bool autoNvsBloqueiaPartida = false; // protegido por motorMux (fail-closed se falhar desarmar/gravar falha)
static uint32_t errosAutoNvs = 0;
static uint8_t cicloAtivoNvs = 0; // 1 gravado antes de acionar GPIO; limpo em OFF apos sincronizar autoModo
static bool cicloAtivoBootDetectado = false;
static uint32_t ultimoErroAutoNvsMs = 0;
static bool tentouAutoNvs = false;
static bool alertaAutoNvsEnviado = false;
static uint8_t ultimoAlvoAlertaNvs = 255;
static bool bootCurtoAplicado = false;
// Certificado de janela vazia vinculado ao contador monotono de reservas.
// Nao representa nivel, autorizacao AUTO nem limpeza de falha.
static uint32_t intervalosCert = UINT32_MAX;
static uint64_t proximaCertJanela = 0;
static const char* origemEstadoBoot = "HISTORICO DESCONHECIDO";

const char* nomeAutoModoNvs(uint8_t modo) {
  switch (modo) {
    case AUTO_NVS_ARMADO: return "AUTO ARMADO";
    case AUTO_NVS_PARADA_INT: return "PARADA INTENCIONAL";
    case AUTO_NVS_FALHA_GRAVE: return "FALHA GRAVE";
    default: return "DESCONHECIDO";
  }
}
// C3: prioridade absoluta de FALHA_GRAVE. Nenhuma parada normal/intencional,
// /manual ou DESCONHECIDO pode sobrescrever falha grave previamente registrada.
// Somente rearmarSeguro() aprovado passa permitirLimparFalhaGrave = true.
void agendarAutoNvsSobLock(uint8_t modo, bool permitirLimparFalhaGrave) {
  const bool falhaGraveAtiva = (autoNvsDesejado == AUTO_NVS_FALHA_GRAVE) ||
                               (autoModoNvs == AUTO_NVS_FALHA_GRAVE) ||
                               travaSeguranca ||
                               (radioCargaPendente()) ||
                               falhaFatalSetup;
  if (falhaGraveAtiva && modo != AUTO_NVS_FALHA_GRAVE && !permitirLimparFalhaGrave) {
    if (autoModoNvs != AUTO_NVS_FALHA_GRAVE) {
      autoNvsDesejado = AUTO_NVS_FALHA_GRAVE;
      autoNvsPendente = true;
    }
    return;
  }
  autoNvsDesejado = modo;
  autoNvsPendente = true;
}
// Exclusivo loop (Core 1), fora de motorMux. Persiste mudancas de autoModo e
// limpa cicloAtivo=0 somente apos parada concluida e autoModo persistido.
// Falha de escrita e reportada, bloqueia estado inseguro e alerta o privado.
bool sincronizarAutoNVS(bool forcarAgora) {
  portENTER_CRITICAL(&motorMux);
  const bool pend = autoNvsPendente;
  const uint8_t alvo = autoNvsDesejado;
  const bool emCiclo = motorLigado || partidaEmAndamento || sequenciaDesligamento;
  const bool nvsOk = protNvsOk;
  portEXIT_CRITICAL(&motorMux);
  const bool precisaLimparCiclo = !emCiclo && cicloAtivoNvs != 0;
  if (!pend && !precisaLimparCiclo) return true;
  if (!nvsOk) {
    const bool inseguro = pend && (alvo == AUTO_NVS_FALHA_GRAVE ||
      (autoModoNvs == AUTO_NVS_ARMADO && alvo != AUTO_NVS_ARMADO));
    portENTER_CRITICAL(&motorMux);
    autoNvsFalhaAtiva = true;
    if (inseguro) autoNvsBloqueiaPartida = true;
    portEXIT_CRITICAL(&motorMux);
    if (pend && (!alertaAutoNvsEnviado || ultimoAlvoAlertaNvs != alvo)) {
      ultimoAlvoAlertaNvs = alvo;
      alertaAutoNvsEnviado = enfileirarAlerta(TG_PRIVADO,
        "ALERTA NVS: bombaProt indisponivel ao persistir (" + String(nomeAutoModoNvs(alvo)) +
        "). Partidas bloqueadas. /diagnostico");
    }
    return false;
  }
  if (!forcarAgora && tentouAutoNvs && (uint32_t)(millis() - ultimoErroAutoNvsMs) < 5000UL) return false;
  bool okGeral = true;
  if (pend) {
    if (alvo == autoModoNvs) {
      portENTER_CRITICAL(&motorMux);
      if (autoNvsDesejado == alvo) {
        autoNvsPendente = false;
        autoNvsFalhaAtiva = false;
        autoNvsBloqueiaPartida = false;
      }
      portEXIT_CRITICAL(&motorMux);
      alertaAutoNvsEnviado = false;
    } else {
      tentouAutoNvs = true;
      ultimoErroAutoNvsMs = millis();
      const bool ok = prefsProt.putUChar("autoModo", alvo) == sizeof(uint8_t) &&
                      prefsProt.getUChar("autoModo", 255) == alvo;
      if (ok) {
        autoModoNvs = alvo;
        tentouAutoNvs = false;
        alertaAutoNvsEnviado = false;
        ultimoAlvoAlertaNvs = 255;
        portENTER_CRITICAL(&motorMux);
        if (autoNvsDesejado == alvo) {
          autoNvsPendente = false;
          autoNvsFalhaAtiva = false;
          autoNvsBloqueiaPartida = false;
        }
        portEXIT_CRITICAL(&motorMux);
      } else {
        okGeral = false;
        errosAutoNvs++;
        const bool inseguro = (alvo == AUTO_NVS_FALHA_GRAVE) ||
          (autoModoNvs == AUTO_NVS_ARMADO && alvo != AUTO_NVS_ARMADO);
        portENTER_CRITICAL(&motorMux);
        autoNvsFalhaAtiva = true;
        if (inseguro) autoNvsBloqueiaPartida = true;
        portEXIT_CRITICAL(&motorMux);
        Serial.println("[NVS] Falha ao persistir autoModo em bombaProt");
        if (!alertaAutoNvsEnviado || ultimoAlvoAlertaNvs != alvo) {
          ultimoAlvoAlertaNvs = alvo;
          alertaAutoNvsEnviado = enfileirarAlerta(TG_PRIVADO,
            "ALERTA NVS: falha ao gravar estado (" + String(nomeAutoModoNvs(alvo)) +
            ") em bombaProt; flash mantem (" + String(nomeAutoModoNvs(autoModoNvs)) +
            "). " + String(inseguro ? "Partidas bloqueadas ate persistir. " : "") + "/diagnostico");
        }
      }
    }
  }
  // Limpar cicloAtivo somente com saidas em OFF e apos autoModo sincronizado.
  if (okGeral && precisaLimparCiclo) {
    portENTER_CRITICAL(&motorMux);
    const bool aindaOff = !motorLigado && !partidaEmAndamento && !sequenciaDesligamento && !autoNvsPendente;
    portEXIT_CRITICAL(&motorMux);
    if (aindaOff) {
      tentouAutoNvs = true;
      ultimoErroAutoNvsMs = millis();
      const bool okCiclo = prefsProt.putUChar("cicloAtivo", 0) == sizeof(uint8_t) &&
                           prefsProt.getUChar("cicloAtivo", 255) == 0;
      if (okCiclo) {
        cicloAtivoNvs = 0;
        tentouAutoNvs = false;
        portENTER_CRITICAL(&motorMux);
        if (!autoNvsPendente) autoNvsFalhaAtiva = false;
        portEXIT_CRITICAL(&motorMux);
      } else {
        okGeral = false;
        errosAutoNvs++;
        portENTER_CRITICAL(&motorMux);
        autoNvsFalhaAtiva = true;
        portEXIT_CRITICAL(&motorMux);
        Serial.println("[NVS] Falha ao limpar cicloAtivo em bombaProt");
        if (!alertaAutoNvsEnviado) {
          alertaAutoNvsEnviado = enfileirarAlerta(TG_PRIVADO,
            "ALERTA NVS: falha ao limpar cicloAtivo apos parada. Em caso de queda de energia, AUTO sera desarmado no boot. /diagnostico");
        }
      }
    }
  }
  return okGeral;
}
uint64_t agoraMonoMs() { return (uint64_t)esp_timer_get_time()/1000ULL; }
// Somente sob lock. Prazo absoluto monotonicamente nao decrescente para OFF.
uint64_t prazoPartidaSobLock(uint64_t agora) {
  (void)agora;
  uint64_t prazo = repousoAte;
  if (entreAte > prazo) prazo = entreAte;
  if (bootAte > prazo) prazo = bootAte;
  if (qtdJanela == LIMITE_PARTIDAS && partidasJanela[0]+JANELA_PARTIDAS_MS > prazo)
    prazo = partidasJanela[0]+JANELA_PARTIDAS_MS;
  return prazo;
}
bool anticiclagemSobLock(uint64_t agora) {
  return !perfilProntoSoftware || !protNvsOk || autoNvsBloqueiaPartida || radioCargaPendente() || agora < prazoPartidaSobLock(agora);
}
bool anticiclagemBloqueia() {
  portENTER_CRITICAL(&motorMux);
  const bool b = anticiclagemSobLock(agoraMonoMs()) || partidaEmAndamento;
  portEXIT_CRITICAL(&motorMux);
  return b;
}
// Rejeitar tambem comando recebido ANTES do fim do repouso, mesmo se a fila
// somente o entregar depois. Idade local usa a mesma base millis do Telegram.
bool anticiclagemComando(uint32_t recebido, uint32_t dataTelegram, int64_t utc) {
  const uint64_t agora = agoraMonoMs();
  uint64_t idade = (uint32_t)(millis()-recebido);
  // UTC serve SOMENTE para rejeitar comando potencialmente antigo, nunca para
  // encurtar prazo monotono. Margem de 1s para resolucao da data Telegram.
  if (utc>=1704067200LL && dataTelegram>=1704067200UL && utc<(int64_t)dataTelegram) return true;
  if (utc>=1704067200LL && dataTelegram>=1704067200UL && utc>=(int64_t)dataTelegram) {
    const uint64_t idadeRemota=((uint64_t)(utc-dataTelegram)+1ULL)*1000ULL;
    if(idadeRemota>idade) idade=idadeRemota;
  }
  const uint64_t chegada = agora >= idade ? agora-idade : 0;
  portENTER_CRITICAL(&motorMux);
  const bool b = !perfilProntoSoftware || !protNvsOk || autoNvsBloqueiaPartida || radioCargaPendente() || partidaEmAndamento || chegada < prazoPartidaSobLock(agora);
  portEXIT_CRITICAL(&motorMux);
  return b;
}
void registrarParadaSobLock(bool abortada, bool desarmarAuto = true) {
  if (motorLigado && !abortada) { ++seqEstadoMotor; ultimaParadaSeq=seqEstadoMotor; aguardaNivelPosParada=false; }
  const uint64_t ate = agoraMonoMs()+REPOUSO_MS;
  if (ate > repousoAte) repousoAte = ate;
  origemRepouso = abortada ? 2 : 1;
  if (abortada) abortadasProt++;
  partidaEmAndamento=false; cicloSobreporCheio=false; ++geracaoPartida;
  if (desarmarAuto) autoLoRaArmado=false;
}
// Certificar somente quando todos os intervalos de partida e repouso venceram,
// com saidas comandadas OFF e sem ciclo pendente. Escritor exclusivo: loop.
// A proxima reserva duravel muda o contador antes de qualquer GPIO ativo,
// invalidando automaticamente o certificado antigo, inclusive em reboot.
void certificarIntervalos() {
  const uint64_t agora=agoraMonoMs();
  if (agora < proximaCertJanela) return;
  portENTER_CRITICAL(&motorMux);
  const uint32_t res=reservasDuraveis;
  bool livre=perfilProntoSoftware && protNvsOk && !autoNvsBloqueiaPartida &&
    !travaSeguranca && !falhaFatalSetup && !radioCargaPendente() &&
    autoModoNvs!=AUTO_NVS_FALHA_GRAVE && !motorLigado && !partidaEmAndamento &&
    !sequenciaDesligamento && !tripAssincrono && cicloAtivoNvs==0 &&
    !autoNvsPendente && !bloqueioOTA && !otaGithubSolicitada && !otaEmCurso &&
    !otaArduinoEmCurso && agora>=prazoPartidaSobLock(agora);
  for(uint8_t i=0;i<qtdJanela;i++)
    if(agora<partidasJanela[i] || agora-partidasJanela[i]<ENTRE_PARTIDAS_MS) livre=false;
  portEXIT_CRITICAL(&motorMux);
  if(!livre || intervalosCert==res || res==UINT32_MAX) return;
  proximaCertJanela=agora+60000ULL;
  if(prefsProt.putUInt("intervalosOK",res)==sizeof(uint32_t) &&
     prefsProt.getUInt("intervalosOK",UINT32_MAX)==res) intervalosCert=res;
}
// Historico sem certificado: intervalo entre partidas contado desde o boot; nenhum credito por UTC.
// A separacao minima de 20 min implica no maximo tres reservas numa janela movel de uma hora,
// inclusive atravessando reboot, se o historico anterior respeitou a mesma regra.
// O contador em NVS e monotono. Uma reserva invalida o certificado antigo.

void iniciarProtecaoBancada() {
  const uint64_t agora = agoraMonoMs();

  // Sem espera de 20 min ou 10 min no boot: permite partida imediata apos confirmar
  // Wi-Fi, Telegram, NVS e LoRa. Anticiclagem normal (10 min OFF / 20 min entre
  // partidas / 3 em 60 min) continua atuando apos cada partida/parada real em execucao.
  repousoAte = agora;
  bootAte = agora;
  entreAte = agora;
  bootCurtoAplicado = true;
  intervalosCert = UINT32_MAX;
  proximaCertJanela = 0;
  autoModoNvs = AUTO_NVS_DESCONHECIDO;

  protNvsOk = prefsProt.begin("bombaProt", false);

  if (protNvsOk && prefsProt.isKey("reservas")) {
    reservasDuraveis = prefsProt.getUInt("reservas", UINT32_MAX);
    if (reservasDuraveis == UINT32_MAX) protNvsOk = false;
  }

  if (protNvsOk && prefsProt.isKey("intervalosOK")) {
    intervalosCert = prefsProt.getUInt("intervalosOK", UINT32_MAX);
  }
  if (protNvsOk && prefsProt.isKey("radioCarga")) {
    cortesRadioCarga = prefsProt.getUInt("radioCarga", UINT32_MAX);
    if (cortesRadioCarga == UINT32_MAX) protNvsOk = false;
  }

  radioCargaReconhecida = 0;
  if (protNvsOk && prefsProt.isKey("radioAck")) {
    radioCargaReconhecida = prefsProt.getUInt("radioAck", UINT32_MAX);
    if (radioCargaReconhecida == UINT32_MAX || radioCargaReconhecida > cortesRadioCarga) protNvsOk = false;
  }
  if (protNvsOk && prefsProt.isKey("autoModo")) {
    const uint8_t lido = prefsProt.getUChar("autoModo", 255);
    if (lido > AUTO_NVS_FALHA_GRAVE) protNvsOk = false;
    else autoModoNvs = lido;
  }
  cicloAtivoNvs = 0;
  cicloAtivoBootDetectado = false;
  if (protNvsOk && prefsProt.isKey("cicloAtivo")) {
    const uint8_t cLido = prefsProt.getUChar("cicloAtivo", 255);
    if (cLido > 1) protNvsOk = false;
    else { cicloAtivoNvs = cLido; cicloAtivoBootDetectado = (cLido != 0); }
  }
  autoNvsDesejado = autoModoNvs;
  autoNvsPendente = false;
  autoNvsFalhaAtiva = false;
  autoNvsBloqueiaPartida = false;

  const esp_reset_reason_t razaoReset = esp_reset_reason();
  const bool resetGraveCpu = (razaoReset == ESP_RST_PANIC ||
                              razaoReset == ESP_RST_INT_WDT ||
                              razaoReset == ESP_RST_TASK_WDT ||
                              razaoReset == ESP_RST_WDT);

  // Boot imediato ativo por determinacao do proprietario: nenhuma espera de 20 min no boot.
  // Falhas graves, radioCarga pendente e ciclo em aberto continuam tratados abaixo.

  // Distingue falha grave, queda com ciclo em aberto, parada intencional,
  // historico desconhecido e AUTO anterior seguro (em OFF).
  if (!protNvsOk || radioCargaPendente() || autoModoNvs == AUTO_NVS_FALHA_GRAVE || resetGraveCpu) {
    travaSeguranca = true;
    autoLoRaArmado = false;
    if (resetGraveCpu && protNvsOk && autoModoNvs != AUTO_NVS_FALHA_GRAVE) {
      autoNvsDesejado = AUTO_NVS_FALHA_GRAVE;
      autoNvsPendente = true;
    }
    origemEstadoBoot = resetGraveCpu ? "FALHA GRAVE CPU (PANIC/WDT)" :
                       (radioCargaPendente() ? "CORTE RADIO EM CICLO" :
                       (!protNvsOk ? "FALHA NVS PROT" : "FALHA GRAVE ANTERIOR"));
  } else if (cicloAtivoBootDetectado) {
    // Perda de energia/reboot durante ciclo ou antes de confirmar parada na NVS:
    // nunca restaurar AUTO_NVS_ARMADO potencialmente inseguro.
    travaSeguranca = false;
    autoLoRaArmado = false;
    if (autoModoNvs == AUTO_NVS_ARMADO) {
      autoNvsDesejado = AUTO_NVS_DESCONHECIDO;
      autoNvsPendente = true;
    }
    origemEstadoBoot = "REBOOT COM CICLO EM ABERTO (AUTO DESARMADO)";
  } else if (autoModoNvs == AUTO_NVS_PARADA_INT) {
    travaSeguranca = false;
    autoLoRaArmado = false;
    origemEstadoBoot = "PARADA INTENCIONAL (/desligar)";
  } else if (autoModoNvs == AUTO_NVS_ARMADO) {
    travaSeguranca = false;
    autoLoRaArmado = PARTIDA_AUTOMATICA_LORA;
    origemEstadoBoot = "AUTO AUTORIZADO ANTERIORMENTE";
  } else {
    travaSeguranca = false;
    autoLoRaArmado = false;
    origemEstadoBoot = reservasDuraveis > 0 ? "HISTORICO DESCONHECIDO (COM RESERVAS)" : "HISTORICO DESCONHECIDO (LIMPO)";
  }
}

String diagnosticoAnticiclagem() {
  const uint64_t agora=agoraMonoMs();
  portENTER_CRITICAL(&motorMux);
  const uint64_t prazo=prazoPartidaSobLock(agora);
  const bool ok=protNvsOk && !autoNvsBloqueiaPartida, pend=partidaEmAndamento;
  const bool nvsAutoFalha=autoNvsFalhaAtiva;
  const bool bootPronto=perfilProntoSoftware, travaRadio=radioCargaPendente();
  const uint32_t res=reservasDuraveis, abort=abortadasProt, part=partidasProt;
  const uint8_t origem=origemRepouso;
  const char* causa = travaRadio ? "TRAVA RADIO EM CICLO" : (!bootPronto ? "BOOT EM VERIFICACAO" : (!ok ? "NVS FALHA" : (pend ? "RESERVA" : (prazo<=agora ? "LIVRE" :
    (prazo==bootAte ? "BOOT SEM ESPERA FIXA" :
    (qtdJanela==LIMITE_PARTIDAS && prazo==partidasJanela[0]+JANELA_PARTIDAS_MS ? "JANELA" :
    (prazo==repousoAte ? (origem==2 ? "ABORTO" : "PARADA") : "ENTRE PARTIDAS")))))));
  uint8_t ativos=0;
  for (uint8_t i=0;i<qtdJanela;i++) if (agora>=partidasJanela[i] && agora-partidasJanela[i]<JANELA_PARTIDAS_MS) ativos++;
  portEXIT_CRITICAL(&motorMux);
  String t="CONTROLADOR FISICO - sem feedback de rotacao/corrente\n";
  t += "Anticiclagem: " + String(travaRadio ? "TRAVA RADIO EM CICLO" : (!bootPronto ? "BOOT EM VERIFICACAO" : (!ok ? "NVS FALHA" : (pend ? "RESERVA" : (prazo>agora ? "BLOQUEADA" : "LIVRE")))));
  t += " | restante s: " + String((unsigned long)(prazo>agora ? (prazo-agora+999)/1000 : 0));
  t += "\nOrigem: " + String(causa);
  if (travaRadio && !ok) t += " | NVS FALHA";
  if (travaRadio && !bootPronto) t += " | BOOT EM VERIFICACAO";
  t += " | reservas NVS: " + String(res) + " | comandos de partida: " + String(part) + " | abortadas: " + String(abort);
  t += "\nBoot efetivo: liberacao imediata (sem espera de boot) | estado: " + String(origemEstadoBoot);
  t += "\nNVS autoModo: " + String(nomeAutoModoNvs(autoModoNvs)) + (nvsAutoFalha ? " (FALHA GRAVACAO)" : " (OK)") + " | cicloAtivo: " + String(cicloAtivoNvs) + " | erros: " + String(errosAutoNvs);
  t += "\nJanela provisoria NAO validada: " + String(ativos) + "/" + String(LIMITE_PARTIDAS) + " em 60 min; OFF 10 min; entre partidas 20 min.";
  t += "\nAlertas aceitos TG/falhas (RAM): " + String(__atomic_load_n(&alertasEntregues,__ATOMIC_RELAXED)) + "/" + String(__atomic_load_n(&alertasPerdidos,__ATOMIC_RELAXED)) + " | comandos descartados: " + String(__atomic_load_n(&comandosDescartados,__ATOMIC_RELAXED));
  return t;
}
String motivoAnticiclagem() {
  const uint64_t agora=agoraMonoMs();
  portENTER_CRITICAL(&motorMux);
  const uint64_t prazo=prazoPartidaSobLock(agora);
  const bool ok=protNvsOk && !autoNvsBloqueiaPartida, pend=partidaEmAndamento;
  portEXIT_CRITICAL(&motorMux);
  if (radioCargaPendente()) return "Corte radio em ciclo pendente de reconhecimento. Partidas bloqueadas; /diagnostico.";
  if (!perfilProntoSoftware) return "Verificacao de boot/rede pendente; partida bloqueada.";
  if (!ok) return "Anticiclagem: falha NVS; partida bloqueada.";
  if (pend) return "Anticiclagem: reserva em andamento.";
  if (prazo<=agora) return "Anticiclagem: comando anterior a liberacao ou horario ambiguo. Envie novo comando.";
  return "Anticiclagem: partida recusada. Restante " + String((unsigned long)(prazo>agora?(prazo-agora+999)/1000:0)) + " s. Envie novo comando apos liberar.";
}

// ====== RELES / FALHA SEGURA ======
// PARADA IMEDIATA: para watchdog, falha, OTA e inicializacao.
// Nao espera 50 ms; nunca bloquear a tarefa de seguranca.
// Somente sob motorMux. GPIO26 ja esta OFF na parada normal.
void finalizarAuxiliarSobLock() {
  digitalWrite(PIN_FREIO, LOW);
  const uint64_t ate = agoraMonoMs()+REPOUSO_MS;
  if (ate>repousoAte) repousoAte=ate;
  auxiliarDesligaAte=0;
  sequenciaDesligamento=false;
}
// Somente sob motorMux. Primeiro cortar principal; nunca esperar no lock.
void iniciarParadaNormalSobLock(bool desarmarAuto = true) {
  registrarParadaSobLock(false, desarmarAuto);
  digitalWrite(PIN_LIGAR,HIGH);
  motorLigado=false; inicioMotorMs=0;
  sequenciaDesligamento=true;
  auxiliarDesligaAte=agoraMonoMs()+50ULL;
}
void desligarSaidas() {
  portENTER_CRITICAL(&motorMux);
  const bool sequenciaPendente=sequenciaDesligamento;
  sequenciaDesligamento = true;
  if (motorLigado || partidaEmAndamento) registrarParadaSobLock(!motorLigado);
  digitalWrite(PIN_LIGAR, HIGH);
  motorLigado = false;
  inicioMotorMs = 0;
  modoManual = false;
  cicloSobreporCheio = false;
  inicioModoManualMs = 0;
  autoLoRaArmado = false;
  if (sequenciaPendente) finalizarAuxiliarSobLock();
  else { digitalWrite(PIN_FREIO,LOW); auxiliarDesligaAte=0; sequenciaDesligamento=false; }
  portEXIT_CRITICAL(&motorMux);
}

bool wifiRecenteParaPartida() {
  const uint32_t t = ultimoWifiOkMs;
  return WiFi.status() == WL_CONNECTED && t != 0 &&
         (uint32_t)(millis() - t) <= 5000UL;
}
bool loraRecenteParaAuto() {
  const uint64_t agora=agoraMonoMs();
  return !radioBloqueiaPartida() && !radioAguardaRx && radioPronto && nivelLoRa.valido &&
    agora>=nivelLoRa.monoMs && agora-nivelLoRa.monoMs<=45000ULL;
}
bool otaOuFatalBloqueiaPartida() {
  return bloqueioOTA || otaEmCurso || otaGithubSolicitada || otaArduinoEmCurso || confirmacaoOTA || falhaFatalSetup;
}
bool permiteLigar(bool permitirExcecaoManual = false) {
  if (modoManual && !permitirExcecaoManual) return false;
  return perfilProntoSoftware && !anticiclagemBloqueia() &&
         !motorLigado && !sequenciaDesligamento && !travaSeguranca && !bloqueioOTA && !tripAssincrono &&
         !otaOuFatalBloqueiaPartida() && wifiRecenteParaPartida() && nivelPermitePartida(permitirExcecaoManual);
}

String relatorio();
bool publicarRelatorio(const char* chat, bool prioritario);
String diagnostico();

String motivoRecusaPartida(bool permitirExcecaoManual = false) {
  if (motorLigado) return "A bomba ja esta ligada.";
  if (radioCargaPendente()) return "Corte radio em ciclo pendente de reconhecimento. Partidas bloqueadas; /diagnostico.";
  if (!perfilProntoSoftware) return "Verificacao de boot/rede pendente; partida bloqueada.";
  if (anticiclagemBloqueia()) return motivoAnticiclagem();
  if (falhaFatalSetup) return "Falha fatal de inicializacao; partida bloqueada.";
  if (otaOuFatalBloqueiaPartida()) return "Atualizacao OTA bloqueando a partida.";
  if (travaSeguranca || tripAssincrono) return "Protecao travada. Consulte /diagnostico.";
  if (sequenciaDesligamento) return "Desligamento em andamento.";
  if (radioBloqueiaPartida()) return "Radio sem configuracao/comunicacao validada. Consulte /diagnostico.";
  if (modoManual && !manualDentroPrazo()) return "Tempo do modo manual encerrado.";
  if (modoManual && !permitirExcecaoManual)
    return "Modo MANUAL ativo pelo administrador. Partida normal pelo grupo exige modo AUTOMATICO.";
  if (!wifiRecenteParaPartida()) return "Wi-Fi indisponivel ou instavel.";
  if (!nivelRecente()) return "Nivel da caixa sem atualizacao recente.";
  if (nivelAtual(nullptr,nullptr) == NIVEL_INDEFINIDO) return "Nivel da caixa desconhecido.";
  if (nivelAtual(nullptr,nullptr) == NIVEL_CHEIO && !(permitirExcecaoManual && ignorarCheioManual())) {
    if (modoManual && ignorarCheioManual() && !permitirExcecaoManual)
      return "Por seguranca, nao e possivel ligar a bomba pois a caixa esta cheia. "
             "A sobreposicao em modo manual e restrita ao administrador.";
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
  // Servico no loop E na tarefa de seguranca: auxiliar nunca depende de rede.
  if (sequenciaDesligamento) {
    uint8_t emergencia=0;
    if ((uint32_t)(agora-ultimoLoopMs)>LIMITE_LOOP_PARADO_MS) emergencia=2;
    else if (bloqueioOTA || otaEmCurso) emergencia=3;
    else if (!ultimoWifiOkMs || (uint32_t)(agora-ultimoWifiOkMs)>=LIMITE_SEM_WIFI_MS) emergencia=4;
    else if (falhaRadioCorte) emergencia=6;
    if (emergencia || agoraMonoMs()>=auxiliarDesligaAte) finalizarAuxiliarSobLock();
    if (emergencia) {
      travaSeguranca=true; modoManual=false; inicioModoManualMs=0; autoLoRaArmado=false;
      if (emergencia!=3) agendarAutoNvsSobLock(AUTO_NVS_FALHA_GRAVE);
      if (!tripAssincrono || motivoTrip==8 || motivoTrip==10) { motivoTrip=emergencia; tripAssincrono=true; }
    }
    return;
  }
  if (tripAssincrono) return;
  const bool fimManual = modoManual &&
    (uint32_t)(agora - inicioModoManualMs) >= DURACAO_MANUAL_MS;
  uint8_t motivo = 0;
  if (motorLigado) {
    if ((uint32_t)(agora - inicioMotorMs) >= timerEscolhidoMs) motivo = 1;
    else if ((uint32_t)(agora - ultimoLoopMs) > LIMITE_LOOP_PARADO_MS) motivo = 2;
    else if (bloqueioOTA || otaEmCurso) motivo = 3;
    else if (!ultimoWifiOkMs || (uint32_t)(agora - ultimoWifiOkMs) >= LIMITE_SEM_WIFI_MS) motivo = 4;
    else if (falhaRadioCorte) motivo = 6;
    else if (fimManual) motivo = 5;
  } else if (partidaEmAndamento) {
    if ((uint32_t)(agora-ultimoLoopMs)>LIMITE_LOOP_PARADO_MS) motivo=2;
    else if (bloqueioOTA || otaEmCurso) motivo=3;
    else if (!ultimoWifiOkMs || (uint32_t)(agora-ultimoWifiOkMs)>5000UL) motivo=7;
    else if (falhaRadioCorte) motivo=6;
    else if (fimManual) motivo=5;
  } else if (expirarManualParado && fimManual) motivo = 5;
  if (!motivo) return;
  if (motivo == 1) {
    tripTimerMinutos = timerCicloMinutos ? timerCicloMinutos : (timerEscolhidoMs / 60000UL);
    tripTimerComCheioValido = (nivelAtual(nullptr, nullptr) == NIVEL_CHEIO);
    tripTimerEmManual = modoManual || cicloSobreporCheio;
  }
  if (motorLigado || partidaEmAndamento) registrarParadaSobLock(!motorLigado);
  digitalWrite(PIN_LIGAR, HIGH);
  digitalWrite(PIN_FREIO, LOW);
  motorLigado = false;
  inicioMotorMs = 0;
  if (motivo != 5) {
    travaSeguranca = true;
    if (motivo != 3) agendarAutoNvsSobLock(AUTO_NVS_FALHA_GRAVE);
  } else {
    agendarAutoNvsSobLock(AUTO_NVS_DESCONHECIDO);
  }
  modoManual = false;
  cicloSobreporCheio = false;
  inicioModoManualMs = 0;
  autoLoRaArmado = false;
  motivoTrip = motivo;
  tripAssincrono = true;
}

// Retorna true somente quando esta chamada ganhou a parada normal.
bool desligarBomba(const String &motivo, bool notificarGrupo = true, bool desarmarAuto = true) {
  portENTER_CRITICAL(&motorMux);
  avaliarCorteSobLock(millis(), false);
  if (desarmarAuto) autoLoRaArmado = false;
  const bool estavaLigada = motorLigado && !tripAssincrono;
  if (estavaLigada) {
    iniciarParadaNormalSobLock(desarmarAuto);
  } else if (!tripAssincrono && !sequenciaDesligamento) {
    if (partidaEmAndamento) registrarParadaSobLock(true, desarmarAuto);
    // Mesmo parado, reafirmar saidas seguras sem alterar a ultima razao.
    digitalWrite(PIN_LIGAR, HIGH); digitalWrite(PIN_FREIO, LOW);
  }
  portEXIT_CRITICAL(&motorMux);
  if (!estavaLigada) return false; // nao sobrescrever a razao de um trip
  // Margem para quantizacao de tick; guarda monotona de 50 ms permanece.
  delay(55);
  portENTER_CRITICAL(&motorMux);
  if (sequenciaDesligamento && agoraMonoMs()>=auxiliarDesligaAte) finalizarAuxiliarSobLock();
  portEXIT_CRITICAL(&motorMux);
  ultimaRazao = motivo;
  if (notificarGrupo) publicarRelatorio(TG_GRUPO,true);
  Serial.println("[MOTOR] DESLIGADA: " + motivo);
  return true;
}

// Somente um comando externo NOVO e autorizado pode iniciar ciclo.
// Reserva antes de qualquer acionamento; perfil validado obrigatorio.
// As duas etapas revalidam token, protecoes e nivel. NVS sempre fora do lock.
bool guardasPartidaSobLock(bool origemAuto = false, bool permitirExcecaoManual = false) {
  if (origemAuto && (!PARTIDA_AUTOMATICA_LORA || !autoLoRaArmado || modoManual)) return false;
  if (modoManual && !permitirExcecaoManual) return false;
  return perfilProntoSoftware && !autoNvsBloqueiaPartida && !radioCargaPendente() && !motorLigado && !sequenciaDesligamento &&
    !travaSeguranca && !bloqueioOTA && !tripAssincrono && !otaEmCurso &&
    !otaGithubSolicitada && !otaArduinoEmCurso && !confirmacaoOTA && !falhaFatalSetup &&
    ultimoWifiOkMs!=0 && (uint32_t)(millis()-ultimoWifiOkMs)<=5000UL && nivelPermitePartida(permitirExcecaoManual);
}
bool comandoExpirado(uint32_t agora, uint32_t recebido, int64_t utc, uint32_t data);
// Prazo do Telegram revalidado fora do lock (time/NTP); idade local tambem
// dentro do lock. AUTO usa autorizacao LoRa existente e geracao de parada.
bool prazoPartidaValido(bool validar, uint32_t recebido, uint32_t data, uint64_t &limiteRemoto) {
  if (!validar) return true;
  const uint64_t antes=agoraMonoMs();
  const int64_t utc=(int64_t)time(nullptr);
  if (utc<(int64_t)data || comandoExpirado(millis(),recebido,utc,data)) return false;
  // Telegram fornece segundos inteiros. Margem conservadora de 1 segundo;
  // NTP nunca pode estender o prazo remoto ja calculado nesta tentativa.
  const uint64_t idade=(uint64_t)(utc-(int64_t)data)+1ULL;
  if (idade>=15ULL) return false;
  const uint64_t novo=antes+(15ULL-idade)*1000ULL;
  if (novo<limiteRemoto) limiteRemoto=novo;
  return agoraMonoMs()<limiteRemoto;
}
bool prazoLocalPartida(bool validar,uint32_t recebido,uint64_t limiteRemoto) {
  return !validar || ((uint32_t)(millis()-recebido)<=15000UL && agoraMonoMs()<limiteRemoto);
}
bool verificarRadioAntesParse(uint32_t agora);
// Apenas loop: readback completo antes de cada etapa fisica, SPI fora do lock.
bool radioVerificadoParaPartida() {
  amostraRadioFeita=false;
  return verificarRadioAntesParse(millis()) && !radioBloqueiaPartida();
}
void ligarBomba(bool validarPrazo, uint32_t recebidoMs, uint32_t dataTelegram, uint32_t geracaoEsperada, bool origemAuto = false, bool permitirExcecaoManual = false) {
  uint64_t limiteRemoto=UINT64_MAX;
  if (!permiteLigar(permitirExcecaoManual) || !wifiRecenteParaPartida() || !prazoPartidaValido(validarPrazo,recebidoMs,dataTelegram,limiteRemoto)) return;
  portENTER_CRITICAL(&motorMux);
  if (!guardasPartidaSobLock(origemAuto, permitirExcecaoManual) || partidaEmAndamento || anticiclagemSobLock(agoraMonoMs()) ||
      geracaoParadaRede!=geracaoEsperada || !prazoLocalPartida(validarPrazo,recebidoMs,limiteRemoto)) {
    portEXIT_CRITICAL(&motorMux); return;
  }
  partidaEmAndamento=true;
  const uint32_t token=++geracaoPartida;
  const uint32_t anterior=reservasDuraveis;
  portEXIT_CRITICAL(&motorMux);
  // Reserva duravel + marca cicloAtivo=1 ANTES de energizar qualquer GPIO:
  // queda de energia durante ciclo ou antes de gravar parada na NVS nunca restaura AUTO.
  const bool gravouRes=anterior<UINT32_MAX-1 &&
    prefsProt.putUInt("reservas",anterior+1)==sizeof(uint32_t) &&
    prefsProt.getUInt("reservas",UINT32_MAX)==anterior+1;
  const bool gravouCiclo=gravouRes &&
    prefsProt.putUChar("cicloAtivo",1)==sizeof(uint8_t) &&
    prefsProt.getUChar("cicloAtivo",255)==1;
  const bool gravou=gravouRes && gravouCiclo;
  if (gravouCiclo) cicloAtivoNvs=1;
  const bool radio1=radioVerificadoParaPartida();
  const bool wifi1=wifiRecenteParaPartida();
  const bool prazo1=prazoPartidaValido(validarPrazo,recebidoMs,dataTelegram,limiteRemoto);
  portENTER_CRITICAL(&motorMux);
  if (gravouRes) reservasDuraveis=anterior+1;
  if (!gravou) protNvsOk=false;
  // Contabilizar reserva mesmo se o trip ja invalidou o token.
  const uint64_t reserva=agoraMonoMs();
  if (gravouRes) {
    while (qtdJanela && reserva-partidasJanela[0]>=JANELA_PARTIDAS_MS) {
      for(uint8_t i=1;i<qtdJanela;i++) partidasJanela[i-1]=partidasJanela[i];
      --qtdJanela;
    }
    // Capacidade foi verificada antes de reservar, unico produtor loop.
    if(qtdJanela<LIMITE_PARTIDAS) partidasJanela[qtdJanela++]=reserva;
    else protNvsOk=false;
  }
  const bool pode=gravou && protNvsOk && partidaEmAndamento && geracaoPartida==token &&
    radio1 && wifi1 && prazo1 && prazoLocalPartida(validarPrazo,recebidoMs,limiteRemoto) && geracaoParadaRede==geracaoEsperada && guardasPartidaSobLock(origemAuto, permitirExcecaoManual);
  if (!pode) {
    if (partidaEmAndamento && geracaoPartida==token) registrarParadaSobLock(true, !protNvsOk);
    if(gravouRes) { entreAte=reserva+ENTRE_PARTIDAS_MS; if(repousoAte<reserva+REPOUSO_MS) repousoAte=reserva+REPOUSO_MS; }
    portEXIT_CRITICAL(&motorMux);
    sincronizarAutoNVS(true);
    return;
  }
  // A propria reserva consome a vaga; nao recontar a janela no commit.
  entreAte=reserva+ENTRE_PARTIDAS_MS;
  // Reserva duravel e todas as guardas confirmadas ANTES do auxiliar.
  digitalWrite(PIN_FREIO,HIGH);
  const uint64_t auxiliarAtivoDesde=agoraMonoMs();
  portEXIT_CRITICAL(&motorMux);
  // Margem para quantizacao de tick; commit ainda exige >=50 ms.
  delay(55);
  const bool radio2=radioVerificadoParaPartida();
  const bool wifi2=wifiRecenteParaPartida();
  const bool prazo2=prazoPartidaValido(validarPrazo,recebidoMs,dataTelegram,limiteRemoto);
  portENTER_CRITICAL(&motorMux);
  const bool commit=partidaEmAndamento && geracaoPartida==token && protNvsOk && radio2 && agoraMonoMs()-auxiliarAtivoDesde>=50ULL && wifi2 && prazo2 && prazoLocalPartida(validarPrazo,recebidoMs,limiteRemoto) && geracaoParadaRede==geracaoEsperada && guardasPartidaSobLock(origemAuto, permitirExcecaoManual);
  if(commit) {
    partidaEmAndamento=false; inicioMotorMs=millis();
    timerCicloMinutos=timerEscolhidoMs/60000UL;
    cicloSobreporCheio=(permitirExcecaoManual && ignorarCheioManual());
    entreAte=agoraMonoMs()+ENTRE_PARTIDAS_MS;
    primeiroDefeitoCicloFeito=false; primeiroDefeitoCicloMs=0;
    primeiraFalhaConfirmadaCicloFeita=false; primeiraFalhaConfirmadaCicloMs=0;
    digitalWrite(PIN_LIGAR,LOW);
    motorLigado=true; ++seqEstadoMotor; aguardaNivelPosParada=false; partidasProt++;
  } else if(partidaEmAndamento && geracaoPartida==token) {
    digitalWrite(PIN_LIGAR,HIGH); digitalWrite(PIN_FREIO,LOW);
    registrarParadaSobLock(true, !protNvsOk);
  }
  portEXIT_CRITICAL(&motorMux);
  if (!commit) { sincronizarAutoNVS(true); return; }
  ultimaRazao="COMANDO DE ACIONAMENTO ATIVO";
  if (motorLigado && !tripAssincrono) publicarRelatorio(TG_GRUPO,true);
  Serial.println("[MOTOR] Comando de acionamento ativo; sem feedback fisico");
}

// Recepcao de /desligar autorizada na rede: nao depende da fila de comandos.
// Invalida reservas e comandos de partida/modo anteriores. Somente OFF.
void solicitarParadaRede(bool privado, bool backlog = false) {
  portENTER_CRITICAL(&motorMux);
  ++geracaoParadaRede;
  avaliarCorteSobLock(millis(),false);
  const bool haviaCiclo=motorLigado || partidaEmAndamento;
  if (motorLigado && !backlog) iniciarParadaNormalSobLock();
  else {
    if (haviaCiclo) registrarParadaSobLock(!motorLigado);
    digitalWrite(PIN_LIGAR,HIGH);
    if (backlog && sequenciaDesligamento) finalizarAuxiliarSobLock();
    else if (!sequenciaDesligamento) digitalWrite(PIN_FREIO,LOW);
  }
  motorLigado=false; inicioMotorMs=0; modoManual=false; inicioModoManualMs=0; autoLoRaArmado=false;
  agendarAutoNvsSobLock(backlog ? AUTO_NVS_FALHA_GRAVE : AUTO_NVS_PARADA_INT);
  if (!tripAssincrono && haviaCiclo) { motivoTrip=backlog ? 11 : 8; tripAssincrono=true; if (backlog) travaSeguranca=true; }
  if (privado) confirmaParadaPrivado=true;
  else if (!haviaCiclo) confirmaParadaGrupo=true;
  portEXIT_CRITICAL(&motorMux);
}

// C1: parada auxiliar por CHEIO vinda de contingencia Python (/parar_cheio).
// Prioridade imediata de corte, NAO desarma AUTO continuo, NAO grava PARADA_INT
// e NAO inventa medicao recente de nivel. Respeita excecao /manual vigente.
void solicitarParadaCheioRede(bool privado) {
  portENTER_CRITICAL(&motorMux);
  ++geracaoParadaRede;
  avaliarCorteSobLock(millis(),false);
  if (!cicloIgnoraCheio()) {
    const bool haviaCiclo=motorLigado || partidaEmAndamento;
    if (motorLigado) iniciarParadaNormalSobLock(false);
    else {
      if (haviaCiclo) registrarParadaSobLock(true, false);
      digitalWrite(PIN_LIGAR,HIGH);
      if (!sequenciaDesligamento) digitalWrite(PIN_FREIO,LOW);
    }
    motorLigado=false; inicioMotorMs=0;
    if (!ignorarCheioManual()) { modoManual=false; inicioModoManualMs=0; }
    cicloSobreporCheio=false;
    if (haviaCiclo && !tripAssincrono) { motivoTrip=12; tripAssincrono=true; }
  }
  if (privado) confirmaParadaCheioPrivado=true;
  portEXIT_CRITICAL(&motorMux);
}

// CHEIO autenticado: slot de seguranca e corte sem depender da fila, inclusive
// se o comando estiver atrasado. Nunca renova validade aqui. Manual vigente
// preserva excecao existente; reserva em curso sempre revalida pendencia.
void solicitarCheioRede(const ComandoRede &cmd) {
  portENTER_CRITICAL(&motorMux);
  cheioRemotoEvento=cmd; cheioRemotoPendente=true; ++geracaoNivel;
  ++geracaoParadaRede;
  avaliarCorteSobLock(millis(),false);
  // CHEIO normal preserva autorizacao do modo automatico continuo.
  if (!cicloIgnoraCheio()) {
    const bool haviaCiclo=motorLigado || partidaEmAndamento;
    if (motorLigado) iniciarParadaNormalSobLock(false);
    else {
      if (haviaCiclo) registrarParadaSobLock(true, false);
      digitalWrite(PIN_LIGAR,HIGH);
      if (!sequenciaDesligamento) digitalWrite(PIN_FREIO,LOW);
    }
    motorLigado=false; inicioMotorMs=0;
    if (!ignorarCheioManual()) { modoManual=false; inicioModoManualMs=0; }
    cicloSobreporCheio=false;
    if (haviaCiclo && !tripAssincrono) { motivoTrip=10; tripAssincrono=true; }
  }
  portEXIT_CRITICAL(&motorMux);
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
  uint32_t timerMin = 0;
  bool timerCheio = false, timerManual = false;
  bool confirmaPrivado=false, confirmaGrupo=false, confirmaCheioPriv=false;
  portENTER_CRITICAL(&motorMux);
  avaliarCorteSobLock(millis(), true);
  confirmaPrivado=confirmaParadaPrivado; confirmaGrupo=confirmaParadaGrupo;
  confirmaCheioPriv=confirmaParadaCheioPrivado;
  confirmaParadaPrivado=confirmaParadaGrupo=confirmaParadaCheioPrivado=false;
  if (tripAssincrono) {
    motivo = motivoTrip;
    if (motivo == 1) {
      timerMin = tripTimerMinutos;
      timerCheio = tripTimerComCheioValido;
      timerManual = tripTimerEmManual;
    }
    tripAssincrono = false;
    motivoTrip = 0;
  }
  portEXIT_CRITICAL(&motorMux);
  // Persiste mudanca de autoModo logo apos a parada (fora do lock, sem atrasar GPIO).
  const bool nvsSyncOk = sincronizarAutoNVS(true);
  if (confirmaCheioPriv) {
    enfileirar(TG_PRIVADO, cicloIgnoraCheio() ?
      "Parada auxiliar /parar_cheio ignorada: ciclo MANUAL do administrador vigente; nivel nao presumido." :
      "Parada auxiliar /parar_cheio processada; automatico preservado; nivel nao presumido.");
  }
  if (confirmaPrivado) {
    publicarRelatorio(TG_PRIVADO,false);
    if (!nvsSyncOk) enfileirar(TG_PRIVADO,"AVISO: parada executada, mas houve falha ao persistir estado na NVS. /diagnostico");
  }
  if (!motivo && confirmaGrupo) {
    publicarRelatorio(TG_GRUPO,false);
    if (!nvsSyncOk) enfileirar(TG_GRUPO,"AVISO: parada executada, mas houve falha ao persistir estado na NVS.");
  }
  if (!motivo) return false;
  totalVaziosConsecutivos = 0;
  ultimoVazioAutoMs = 0;
  ultimaRazao = motivo == 1 ? "TIMER MAXIMO" :
                (motivo == 2 ? "LOOP SEM RESPOSTA" :
                (motivo == 3 ? "OTA" :
                (motivo == 4 ? "WIFI DESCONECTADO 90S" :
                (motivo == 5 ? "FIM DO MODO MANUAL" :
                (motivo == 6 ? "FALHA INTERNA LORA" : (motivo == 7 ? "WIFI INSTAVEL NA RESERVA 5S" : (motivo == 8 ? "COMANDO TELEGRAM" : "FALHA DE SEGURANCA")))))));
  if (motivo==10) ultimaRazao="CHEIO VIA TELEGRAM (CORTE PREVENTIVO)";
  if (motivo==11) ultimaRazao="TELEGRAM SEM SINCRONISMO (CORTE PREVENTIVO)";
  if (motivo==12) ultimaRazao="PARADA AUXILIAR CHEIO (PYTHON)";
  Serial.println("[SEGURANCA] Parada: " + ultimaRazao);
  publicarRelatorio(TG_GRUPO,true);
  if (motivo == 1) {
    const uint32_t xx = timerMin ? timerMin : (timerEscolhidoMs / 60000UL);
    String alertaTimer = "⚠️ BOMBA DESLIGADA VIA TEMPO DE SEGURANÇA (" + String(xx) + " MINUTOS)\n";
    if (!timerCheio) {
      alertaTimer += "ANTES DE RELIGAR NOVAMENTE, VERIFIQUE SE NÃO HÁ CANOS ESTOURADOS, POIS A BOIA DE CIMA NÃO ENVIOU SINAL DE CAIXA CHEIA.";
    } else if (timerManual) {
      alertaTimer += "DESLIGAMENTO OCORREU DURANTE USO MANUAL COM SINAL VÁLIDO DE CAIXA CHEIA. ANTES DE RELIGAR, VERIFIQUE A INSTALAÇÃO E REARME A PROTEÇÃO.";
    } else {
      alertaTimer += "HÁ SINAL VÁLIDO DE CAIXA CHEIA REGISTRADO. ANTES DE RELIGAR, VERIFIQUE A INSTALAÇÃO E REARME A PROTEÇÃO.";
    }
    if (!enfileirarAlerta(TG_GRUPO, alertaTimer)) {
      alertaTimerGrupoTexto = alertaTimer;
      alertaTimerGrupoPendente = true;
      ultimaTentativaAlertaTimerMs = millis();
    } else {
      alertaTimerGrupoPendente = false;
    }
  }
  if (motivo == 8 && !nvsSyncOk) enfileirar(TG_GRUPO,"AVISO: bomba desligada, mas houve falha ao persistir estado na NVS.");
  if (motivo == 5) enfileirarAlerta(TG_PRIVADO,
    "Tempo do modo manual encerrado. Bomba desligada. "
    "Modo AUTOMATICO (DESARMADO). Use /auto para armar novamente.");
  else if (motivo!=8 && motivo!=10 && motivo!=12) enfileirarAlerta(TG_PRIVADO, "ALERTA PRIVADO: " + ultimaRazao + ". Consulte /diagnostico.");
  return true;
}

// Saida explicita via /auto: parada normal, sem competir com trip pendente.
void encerrarModoManual(const String &motivo, bool avisar) {
  // A expiracao normal e decidida exclusivamente por avaliarCorteSobLock.
  if (avisar) { processarCortes(); return; }
  const bool parou = desligarBomba(motivo, false, true);
  portENTER_CRITICAL(&motorMux);
  modoManual = false;
  cicloSobreporCheio = false;
  inicioModoManualMs = 0;
  autoLoRaArmado = false;
  agendarAutoNvsSobLock(AUTO_NVS_DESCONHECIDO);
  portEXIT_CRITICAL(&motorMux);
  sincronizarAutoNVS(true);
  totalVaziosConsecutivos = 0;
  ultimoVazioAutoMs = 0;
  if (parou) publicarRelatorio(TG_GRUPO,true);
  processarCortes();
}

void supervisionarAlertas() {
  if (alertaTimerGrupoPendente && filaAlertas && uxQueueSpacesAvailable(filaAlertas) &&
      (uint32_t)(millis() - ultimaTentativaAlertaTimerMs) >= 3000UL) {
    ultimaTentativaAlertaTimerMs = millis();
    if (enfileirarAlerta(TG_GRUPO, alertaTimerGrupoTexto)) {
      alertaTimerGrupoPendente = false;
      alertaTimerGrupoTexto = "";
    }
  }
  static uint32_t informado=0, ultimaTentativa=0;
  static bool tentou=false;
  const uint32_t perdas=__atomic_load_n(&alertasPerdidos,__ATOMIC_RELAXED);
  if (perdas==informado || !filaAlertas || !uxQueueSpacesAvailable(filaAlertas) ||
      (tentou && (uint32_t)(millis()-ultimaTentativa)<60000UL)) return;
  tentou=true; ultimaTentativa=millis();
  if (enfileirarAlerta(TG_PRIVADO,"AVISO: houve falhas de fila/envio de alertas criticos (RAM/boot): " + String(perdas) + ". Consulte /diagnostico.")) informado=perdas;
}
void supervisionar() {
  processarCortes();
  supervisionarAlertas();
  // Politica de perda de nivel durante bombeamento mantida (R013):
  // alerta de >90s dispara apenas quando a idade real do ultimo nivel valido excede 90s.
  const bool nivelExpirou90s = ultimoNivelAtualizadoMs == 0 ||
      (uint32_t)(millis() - ultimoNivelAtualizadoMs) > MAX_IDADE_NIVEL_MS;
  if (motorLigado && !nivelRecente() && nivelExpirou90s) {
    if (!avisoNivelAntigoEnviado && (!tentouAvisoNivel || (uint32_t)(millis()-ultimoAvisoNivelTentativaMs)>=3000UL)) {
      tentouAvisoNivel=true; ultimoAvisoNivelTentativaMs=millis();
      avisoNivelAntigoEnviado = enfileirarAlerta(TG_PRIVADO,
        "AVISO: nivel sem atualizacao ha mais de 90 s. Bomba permanece ligada "
        "ate o timer ou outro corte. Confirme as boias fisicas. /diagnostico");
      Serial.println("[NIVEL] Sinal antigo durante bombeamento; motor segue pelo timer/protecoes.");
    }
  } else { avisoNivelAntigoEnviado = false; tentouAvisoNivel=false; }
}

// ====== RELATORIO OPERACIONAL / INICIALIZACAO ======
// Nunca afirmar nivel CHEIO apenas porque o motor esta desligado.
// O grupo mostra pacotes e RSSI; diagnosticos SPI e boot ficam no privado.
String relatorioFormatado(const String &titulo, bool incluirBoot, uint32_t *seqCapturada = nullptr, bool *nivelIndeterminado = nullptr, uint64_t *venceNivel = nullptr, uint32_t *genNivel = nullptr) {
  portENTER_CRITICAL(&motorMux);
  const bool ligada = motorLigado;
  const uint32_t seq=seqEstadoMotor;
  if (seqCapturada) *seqCapturada=seq;
  const bool manual=modoManual, manualSobrepor=cicloSobreporCheio, armado=autoLoRaArmado, travada=travaSeguranca, fatal=falhaFatalSetup;
  const bool bootPronto=perfilProntoSoftware, travaRadio=radioCargaPendente();
  const uint32_t manualSeg=manualRestanteSeg(), timer=timerEscolhidoMs;
  uint8_t origemNivel=0;
  const NivelCaixa nivel=nivelAtual(&origemNivel,venceNivel);
  const bool nivelVisivel=nivel!=NIVEL_INDEFINIDO;
  if (nivelIndeterminado) *nivelIndeterminado=!nivelVisivel;
  if (genNivel) *genNivel=geracaoNivel;
  const uint8_t estado=estadoRadio;
  const bool pronto=radioPronto, aguarda=radioAguardaRx, bloqueia=radioBloqueiaPartida();
  const uint32_t pacotes=pacotesLoRaValidos;
  const uint64_t monoSnapshot=agoraMonoMs();
  const bool loraRecente=pacotes>0 && monoSnapshot>=ultimoPacoteLoRaMonoMs && monoSnapshot-ultimoPacoteLoRaMonoMs<=MAX_IDADE_NIVEL_MS;
  const int rssi=ultimoRSSI;
  portEXIT_CRITICAL(&motorMux);
  const bool complemento=titulo=="NIVEL DA CAIXA ATUALIZADO";
  String s;
  s.reserve(650);
  s = "📌 <b>" + (titulo.startsWith("BOMBA ") ? String(ligada ? "BOMBA LIGADA" : "BOMBA DESLIGADA") : titulo) + "</b>\n";
  s += "------------------------------------------\n";
  if (incluirBoot) s += "🔍 <b>BOOT:</b> " + motivoBoot + "\n";
  s += ligada ? "🔋 <b>BOMBA:</b> LIGADA ✅\n" : "🔋 <b>BOMBA:</b> DESLIGADA 🛑\n";
  if (!complemento) {
  if (manual) s += "⚙️ <b>MODO:</b> MANUAL (" +
      String((manualSeg + 59UL) / 60UL) + " min restantes)\n";
  else if (armado && PARTIDA_AUTOMATICA_LORA)
    s += "⚙️ <b>MODO:</b> AUTOMATICO (ARMADO) 🤖\n";
  else s += "⚙️ <b>MODO:</b> AUTOMATICO (DESARMADO) 🤖\n";
  if (!bootPronto) s += "🔒 <b>PROTECAO:</b> BOOT EM VERIFICACAO\n";
  if (fatal) s += "🔒 <b>PROTECAO:</b> FALHA FATAL (/diagnostico)\n";
  if (travaRadio) s += "🔒 <b>PROTECAO:</b> CORTE RADIO EM CICLO (/diagnostico)\n";
  else if (travada && !fatal) s += "🔒 <b>PROTECAO:</b> TRAVADA (consulte /rearmar no privado)\n";
  s += "⏱️ <b>TIMER PADRAO:</b> " + String(timer / 60000UL) + " min\n";
  s += "------------------------------------------\n";
  }
  if (!nivelVisivel)
    s += "💧 <b>CAIXA:</b> AGUARDANDO ATUALIZACAO ⏳\n";
  else {
    s += nivel==NIVEL_CHEIO ? "💧 <b>CAIXA:</b> CHEIA 🟢" : nivel==NIVEL_MEIO ? "💧 <b>CAIXA:</b> PELA METADE 🟡" : "💧 <b>CAIXA:</b> VAZIA 🔴";
    if (origemNivel==2) s += " (Python)";
    else if (complemento) s += " (LoRa)";
    if (nivel==NIVEL_CHEIO && ligada && manual && manualSobrepor) s += " (comando de bombeamento ativo) ⚠️";
    s += "\n";
  }
  // Contagem de mensagens VALIDAS recebidas aqui na bomba desde o boot.
  // O RSSI pertence ao ULTIMO pacote valido; nao e sinal em tempo real.
  // Nao confundir "radio inicializado" com recepcao recente.
  s += "📡 <b>LoRa:</b> ";
  const bool rxRecente=estado==RAD_OK && pronto && !aguarda &&
    !bloqueia && pacotes>0 && loraRecente;
  if (estado==RAD_SUSPEITO) s += "VERIFICANDO ⚠️";
  else if (!pronto || estado==RAD_FALHA) s += "FALHA ❌";
  else if (aguarda || estado==RAD_AGUARDA_PACOTE) s += "AGUARDANDO NOVO PACOTE ⏳";
  else if (!pacotes) s += "Aguardando 1º pacote ⏳";
  else s += rxRecente ? "OK ✅" : "SINAL ANTIGO ⚠️";
  s += " (" + String(pacotes) + " pct | ";
  if (!pacotes) s += "RSSI indisponivel";
  else { if (!rxRecente) s += "ultimo "; s += String(rssi) + " dBm"; }
  s += ")";
  s += "\n";
  if (!complemento) {
  s += "📶 <b>WIFI:</b> ";
  if (WiFi.status() == WL_CONNECTED) s += String(WiFi.RSSI()) + " dBm";
  else s += "DESCONECTADO";
  s += " | <b>HEAP LIVRE:</b> " + String(ESP.getFreeHeap() / 1024) + " KB\n";
  }
  s += "⏱️ <b>UPTIME:</b> " + String((unsigned long)(monoSnapshot / 3600000ULL)) + " h | registro: " + String((unsigned long)(monoSnapshot/1000ULL)) + " s boot | seq: " + String(seq);
  return s;
}

String relatorio() {
  return relatorioFormatado(motorLigado ? "BOMBA LIGADA" : "BOMBA DESLIGADA", false);
}

// Um canal para ambas as transicoes; status no canal normal tambem tem seq.
// A perda de snapshot e contabilizada, sem condicionar a parada ao envio.
bool enfileirarSnapshot(const char* chat, const String &texto, uint32_t seq, bool prioritario, uint64_t expira=0, uint32_t genNivel=0, uint8_t tipoComp=COMP_NENHUM) {
  MsgRede msg={}; msg.snapshot=true; msg.tipoComplemento=tipoComp; msg.seqEstado=seq; msg.expiraMonoMs=expira; msg.geracaoNivelMsg=genNivel;
  snprintf(msg.chat,sizeof(msg.chat),"%s",chat);
  QueueHandle_t fila=prioritario ? filaAlertas : filaSaida;
  if (!fila || texto.length()>=sizeof(msg.texto)) {
    __atomic_add_fetch(&relatoriosPerdidos,1U,__ATOMIC_RELAXED); if (prioritario) __atomic_add_fetch(&alertasPerdidos,1U,__ATOMIC_RELAXED); return false;
  }
  texto.toCharArray(msg.texto,sizeof(msg.texto));
  if (xQueueSend(fila,&msg,0)!=pdTRUE) {
    __atomic_add_fetch(&relatoriosPerdidos,1U,__ATOMIC_RELAXED); if (prioritario) __atomic_add_fetch(&alertasPerdidos,1U,__ATOMIC_RELAXED); return false;
  }
  return true;
}
bool publicarRelatorio(const char* chat, bool prioritario) {
  uint32_t seq=0; bool semNivel=false;
  const String texto=relatorioFormatado("BOMBA ESTADO",false,&seq,&semNivel);
  const bool enfileirou=enfileirarSnapshot(chat,texto,seq,prioritario);
  if (prioritario && strcmp(chat,TG_GRUPO)==0) {
    portENTER_CRITICAL(&motorMux);
    if (seq==seqEstadoMotor) {
      transicaoPendente=!enfileirou; transicaoPendenteSeq=seq; ultimaTentativaTransicaoMs=millis();
    }
    if (enfileirou && seq && seq==seqEstadoMotor && seq==ultimaParadaSeq && !motorLigado && episodioSeq!=seq) {
      episodioSeq=seq; aguardaNivelPosParada=semNivel; episodioAte=agoraMonoMs()+1800000ULL; tentouComplemento=false;
    }
    portEXIT_CRITICAL(&motorMux);
  }
  return enfileirou;
}
bool snapshotObsoleto(const MsgRede &msg) {
  if (!msg.snapshot) return false;
  portENTER_CRITICAL(&motorMux);
  const bool obsoleto=msg.seqEstado!=seqEstadoMotor || (msg.expiraMonoMs && (agoraMonoMs()>msg.expiraMonoMs || msg.geracaoNivelMsg!=geracaoNivel));
  portEXIT_CRITICAL(&motorMux);
  return obsoleto;
}

// Somente loop. Se a fila estava cheia, tentar novamente o estado atual,
// sem ressuscitar LIGADA antiga e sem afetar qualquer corte.
void supervisionarTransicaoPendente() {
  portENTER_CRITICAL(&motorMux);
  if (transicaoPendente && transicaoPendenteSeq!=seqEstadoMotor) transicaoPendente=false;
  const bool tentar=transicaoPendente && (uint32_t)(millis()-ultimaTentativaTransicaoMs)>=3000UL;
  portEXIT_CRITICAL(&motorMux);
  if (tentar && filaAlertas && uxQueueSpacesAvailable(filaAlertas)) publicarRelatorio(TG_GRUPO,true);
}

// Somente loop; mesmo canal das transicoes, nunca controla o motor.
// Se fila cheia, manter episodio pendente ate prazo; evitar flood de perdas.
// Snapshot complementar descartado ANTES de POST: rearmar somente o mesmo episodio.
// Nao reabrir apos HTTP 200 ou descarte definitivo por falha de envio ambiguo.
void reabrirComplementoNaoEnviado(uint32_t seq) {
  portENTER_CRITICAL(&motorMux);
  if (seq==episodioSeq && seq==seqEstadoMotor && !motorLigado && agoraMonoMs()<=episodioAte)
    aguardaNivelPosParada=true;
  portEXIT_CRITICAL(&motorMux);
}
// Chamado pelo Core 0 quando um snapshot complementar e descartado por obsolescencia
// (mudanca de estado/ciclo, nova geracao de nivel ou expiracao de validade).
void reabrirComplementoDescartado(const MsgRede &msg, bool postAmbiguo) {
  portENTER_CRITICAL(&motorMux);
  if (msg.tipoComplemento == COMP_POS_PARADA) {
    if (!postAmbiguo && msg.expiraMonoMs && msg.seqEstado == episodioSeq &&
        msg.seqEstado == seqEstadoMotor && !motorLigado && agoraMonoMs() <= episodioAte)
      aguardaNivelPosParada = true;
  } else if (msg.tipoComplemento == COMP_BOOT_NIVEL) {
    primeiroPacoteGrupoEmVoo = false;
    if (!primeiroPacoteGrupoEntregue && agoraMonoMs() <= PRAZO_BOOT_NIVEL_GRUPO_MS &&
        reaberturasPrimeiroGrupo < MAX_REABERTURAS_BOOT_GRUPO) {
      reaberturasPrimeiroGrupo++;
      primeiroPacoteGrupoPendente = true;
    }
  } else if (msg.tipoComplemento == COMP_BOOT_ONLINE) {
    bootGrupoSemNivel = true;
    if (primeiroPacoteCapturado && !primeiroPacoteGrupoEntregue && !primeiroPacoteGrupoEmVoo &&
        agoraMonoMs() <= PRAZO_BOOT_NIVEL_GRUPO_MS &&
        reaberturasPrimeiroGrupo < MAX_REABERTURAS_BOOT_GRUPO) {
      reaberturasPrimeiroGrupo++;
      primeiroPacoteGrupoPendente = true;
    }
  }
  portEXIT_CRITICAL(&motorMux);
}
// Chamado pelo Core 0 somente apos HTTP 200 confirmado no Telegram.
void confirmarComplementoEnviado(const MsgRede &msg) {
  if (msg.tipoComplemento == COMP_NENHUM) return;
  portENTER_CRITICAL(&motorMux);
  if (msg.tipoComplemento == COMP_BOOT_NIVEL) {
    primeiroPacoteGrupoEmVoo = false;
    primeiroPacoteGrupoEntregue = true;
    primeiroPacoteGrupoPendente = false;
    bootGrupoSemNivel = false;
  } else if (msg.tipoComplemento == COMP_BOOT_ONLINE) {
    if (!bootGrupoSemNivel) {
      primeiroPacoteGrupoEntregue = true;
      primeiroPacoteGrupoPendente = false;
    }
  }
  portEXIT_CRITICAL(&motorMux);
}
// Chamado pelo Core 0 quando a mensagem esgota tentativas na rede e e descartada.
// Erros permanentes (400/401/403/404) nao reabrem; falhas transitorias (Wi-Fi/WAN/429/5xx)
// reabrem o aviso pos-boot dentro do prazo e limite de reaberturas.
void notificarComplementoDescartadoFalha(const MsgRede &msg, bool permanente) {
  if (msg.tipoComplemento == COMP_NENHUM) return;
  portENTER_CRITICAL(&motorMux);
  if (msg.tipoComplemento == COMP_BOOT_NIVEL) {
    primeiroPacoteGrupoEmVoo = false;
    if (!permanente && !primeiroPacoteGrupoEntregue &&
        agoraMonoMs() <= PRAZO_BOOT_NIVEL_GRUPO_MS &&
        reaberturasPrimeiroGrupo < MAX_REABERTURAS_BOOT_GRUPO) {
      reaberturasPrimeiroGrupo++;
      primeiroPacoteGrupoPendente = true;
    }
  } else if (msg.tipoComplemento == COMP_BOOT_ONLINE) {
    bootGrupoSemNivel = true;
    if (!permanente && primeiroPacoteCapturado && !primeiroPacoteGrupoEntregue &&
        !primeiroPacoteGrupoEmVoo && agoraMonoMs() <= PRAZO_BOOT_NIVEL_GRUPO_MS &&
        reaberturasPrimeiroGrupo < MAX_REABERTURAS_BOOT_GRUPO) {
      reaberturasPrimeiroGrupo++;
      primeiroPacoteGrupoPendente = true;
    }
  }
  portEXIT_CRITICAL(&motorMux);
}
void supervisionarComplemento() {
  portENTER_CRITICAL(&motorMux);
  const uint64_t agora=agoraMonoMs();
  if (aguardaNivelPosParada && (motorLigado || seqEstadoMotor!=episodioSeq || agora>episodioAte)) aguardaNivelPosParada=false;
  const bool pronto=aguardaNivelPosParada && nivelAtual(nullptr,nullptr)!=NIVEL_INDEFINIDO;
  const uint32_t episodio=episodioSeq;
  const uint64_t limite=episodioAte;
  portEXIT_CRITICAL(&motorMux);
  if (!pronto || !filaAlertas || !uxQueueSpacesAvailable(filaAlertas) || (tentouComplemento && (uint32_t)(millis()-ultimaTentativaComplemento)<3000UL)) return;
  tentouComplemento=true; ultimaTentativaComplemento=millis();
  uint32_t seq=0, gen=0; bool semNivel=false; uint64_t vence=0;
  const String texto=relatorioFormatado("NIVEL DA CAIXA ATUALIZADO",false,&seq,&semNivel,&vence,&gen);
  if (semNivel || seq!=episodio || !vence) return;
  portENTER_CRITICAL(&motorMux);
  const bool enviar=aguardaNivelPosParada && episodioSeq==episodio && seqEstadoMotor==episodio && !motorLigado && agoraMonoMs()<=episodioAte;
  if (enviar) aguardaNivelPosParada=false;
  portEXIT_CRITICAL(&motorMux);
  if (enviar && !enfileirarSnapshot(TG_GRUPO,texto,seq,true,vence<limite ? vence : limite,gen,COMP_POS_PARADA))
    reabrirComplementoNaoEnviado(seq);
}

// Aviso historico de falta de agua: somente loop; nunca altera protecao ou saidas.
// Uma notificacao aceita na fila por episodio; nivel desconhecido nao encerra episodio.
static bool avisoVazioTravadoEnfileirado=false, tentouAvisoVazioTravado=false;
static uint64_t ultimaTentativaVazioTravado=0;
void supervisionarVazioTravado() {
  portENTER_CRITICAL(&motorMux);
  const uint64_t agora=agoraMonoMs();
  const bool parada=!motorLigado && !partidaEmAndamento && !sequenciaDesligamento;
  const bool trava=travaSeguranca;
  const NivelCaixa nivel=nivelAtual(nullptr,nullptr);
  portEXIT_CRITICAL(&motorMux);
  if (!parada || !trava || (nivel!=NIVEL_INDEFINIDO && nivel!=NIVEL_VAZIO)) {
    avisoVazioTravadoEnfileirado=false; tentouAvisoVazioTravado=false; return;
  }
  if (nivel!=NIVEL_VAZIO || avisoVazioTravadoEnfileirado) return;
  if (tentouAvisoVazioTravado && agora-ultimaTentativaVazioTravado<30000ULL) return;
  tentouAvisoVazioTravado=true; ultimaTentativaVazioTravado=agora;
  // Texto explicita o instante da observacao, nao estado atual apos retry.
  String texto="⚠️ <b>AVISO DE CAIXA VAZIA</b>\nRegistro: "+String((unsigned long)(agora/1000ULL))+" s desde boot.\n"
    "Na observacao: CAIXA VAZIA, BOMBA COMANDADA OFF, PROTECAO TRAVADA.\nConsulte /status e /diagnostico. Verificacao local necessaria.";
  avisoVazioTravadoEnfileirado=enfileirarAlerta(TG_GRUPO,texto);
}

String relatorioInicializacaoPrivado() {
  return relatorioFormatado("SISTEMA ONLINE - V51.27-R4-OP3-REMOTO-REC3", true);
}

String relatorioInicializacaoGrupo() {
  return relatorioFormatado("SISTEMA ONLINE", false);
}

// Diagnosticos SEMPRE enviados apenas ao chat privado.
String diagnostico() {
  String s = "BOMBA V51.27-R4-OP3-REMOTO-REC3 - DIAGNOSTICO PRIVADO\n";
  s += "Motor (comando, sem feedback): " + String(motorLigado ? "LIGADO" : "DESLIGADO") + "\n";
  s += "Relatorios obsoletos/perdidos: " + String(__atomic_load_n(&relatoriosObsoletosDescartados,__ATOMIC_RELAXED)) + "/" + String(__atomic_load_n(&relatoriosPerdidos,__ATOMIC_RELAXED)) + "\n";
  s += "LoRa: " + String(nomeEstadoRadio()) + (radioAguardaRx ? " (RX pendente)" : "") + "\n";
  s += "Pacotes validos/invalidos: " + String(pacotesLoRaValidos) + "/" + String(pacotesLoRaInvalidos) + "\n";
  s += "RSSI/SNR: " + String(ultimoRSSI) + " dBm / " + String(ultimoSNR, 1) + " dB\n";
  s += "Ultimo LoRa: " + (ultimoPacoteLoRaMs ? String((millis()-ultimoPacoteLoRaMs)/1000) + " s" : String("NUNCA")) + "\n";
  s += "Inicio/falhas/recuperacoes: " + String(tentativasRadio) + "/" +
       String(falhasRadio) + "/" + String(recuperacoesRadio) + "\n";
  s += "Nivel recente: " + String(nivelRecente() ? "SIM" : "NAO") + "\n";
  s += String("Radio em ciclo: ") + (CORTAR_MOTOR_FALHA_RADIO_EM_CICLO ? "CORTE/TRAVA" : "REC AUTO 5s + timer/Python") + " | ev: " + String(falhasRadioEmCicloContingencia) + "\n";
  s += "Auto LoRa: " + String(PARTIDA_AUTOMATICA_LORA ? "DISPONIVEL" : "DESATIVADO") +
       " | Armado: " + String(autoLoRaArmado ? "SIM (continuo)" : "NAO (use /auto)") +
       " | NVS: " + String(nomeAutoModoNvs(autoModoNvs)) + "\n";
  s += "Ultima OTA: " + lerUltimoErroOTA() + "\n";
  s += String("Portao software: ") + (perfilProntoSoftware ? "CONFIRMADO" : "BLOQUEADO") + "\n";
  s += "Boot OTA estado/erro/confirmacao: " + String(estadoImagemBoot) + "/" + String(erroEstadoImagem) + "/" + String(erroConfirmacaoImagem) + "\n";
  s += "Slot alternativo bootavel (API): " + String(!perfilProntoSoftware ? "NAO CONSULTADO" : (slotAlternativoBootavel ? "SIM" : "NAO")) + " (identidade nao validada)\n";
  s += "Cortes radio total/reconhecidos: " + String(cortesRadioCarga) + "/" + String(radioCargaReconhecida) + "\n";
  s += "Timer configurado: " + String(timerEscolhidoMs / 60000UL) +
       " min (persistente: " + String(prefsTimerPronta ? "SIM" : "NAO") + ")\n";
  s += "Protecao: " + String(travaSeguranca ? "TRAVADA" : "LIVRE") + "\n";
  s += "OTA: " + String(bloqueioOTA ? "BLOQUEADA P/ ATUALIZACAO" : "LIBERADA") + "\n";
  s += "Nivel historico: " + String((int)nivelCaixa) + "\n";
  const uint64_t agoraNivel=agoraMonoMs();
  s += "Nivel LoRa/Python (hist): " + String((int)nivelLoRa.valor) + "/" + String((int)nivelPython.valor) + "\n";
  s += "Idade LoRa/Python s: " + (nivelLoRa.valor==NIVEL_INDEFINIDO ? String("NUNCA") : String((unsigned long)((agoraNivel-nivelLoRa.monoMs)/1000ULL))) + "/" + (nivelPython.valor==NIVEL_INDEFINIDO ? String("NUNCA") : String((unsigned long)((agoraNivel-nivelPython.monoMs)/1000ULL))) + "\n";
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
  String s = "SX1278 V51.27-R4-OP3-REMOTO-REC3 - RAM/boot\n";
  char linha[320];
  for (unsigned i=0; i<2; ++i) {
    const AmostraRadio &a = diagRadio[i];
    snprintf(linha, sizeof(linha),
      "%s: poll/pos/zero=%lu/%lu/%lu; amostras=%lu\n",
      i ? "CMD LIGADA" : "CMD PARADA", (unsigned long)a.consultas,
      (unsigned long)a.positivos, (unsigned long)a.zeros, (unsigned long)a.amostras);
    s += linha;
    if (!a.amostras) { s += "Sem amostra SPI\n"; continue; }
    snprintf(linha, sizeof(linha),
      "Idade=%lus V=%02X OP=%02X FRF=%02X%02X%02X %s=%02X/%02X/%02X/%02X/%02X\n"
      "Anom V/OP/CFG=%lu/%lu/%lu; IRQ obs T/D/C/H=%lu/%lu/%lu/%lu\n",
      (unsigned long)((millis()-a.instanteMs)/1000UL), a.versao, a.modo,
      a.frf[0], a.frf[1], a.frf[2],
      a.bancoLoRaValido ? "M1/M2/M3/SW/IRQ" : "R1D/1E/26/39/12",
      a.modem[0], a.modem[1], a.modem[2], a.sync, a.irq,
      (unsigned long)a.versaoRuim, (unsigned long)a.modoRuim, (unsigned long)a.configRuim,
      (unsigned long)a.irqTimeout, (unsigned long)a.irqRxDone,
      (unsigned long)a.irqCrc, (unsigned long)a.irqHeader);
    s += linha;
    if (a.amostrasRSSI) {
      snprintf(linha, sizeof(linha), "RSSI RX u/min/max=%d/%d/%d dBm (n=%lu; idade=%lus)\n",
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
  s += "\nIRQ so LoRa; RSSI em RX.";
  s += "\nEstado: " + String(nomeEstadoRadio()) + " | Ult causa: " + nomeCausaRadio();
  s += "\nEp: " + String(episodiosRadio) + " | Rec OK: " + String(recValidadaRadio);
  s += "\nRec falha/total/manual: " + String(recFalhaRadio) + "/" + String(recTotalRadio) + "/" + String(recManualRadio);
  s += " | etapas F/S: " + String(etapaFalhaRadio) + "/" + String(etapaSilencioRadio);
  s += "\nRX pendente: " + String(radioAguardaRx ? "SIM" : "NAO") + " | glitches: " + String(glitchesSpiRefutados);
  s += "\nFalha ciclo ms: " + (primeiraFalhaConfirmadaCicloFeita ? String(primeiraFalhaConfirmadaCicloMs) : String("NUNCA"));
  s += "\nSuspeita ciclo ms: " + (primeiroDefeitoCicloFeito ? String(primeiroDefeitoCicloMs) : String("NUNCA"));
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
  String v=valor; v.trim(); v.toUpperCase();
  if (v=="CHEIO" || v=="CHEIA") {
    registrarNivelFonte(true,NIVEL_CHEIO);
    if (motorLigado && !cicloIgnoraCheio()) desligarBomba("NIVEL CHEIO CONFIRMADO", true, false);
  } else if (v=="MEIO" || v=="METADE") registrarNivelFonte(true,NIVEL_MEIO);
  else if (v=="VAZIO" || v=="VAZIA") registrarNivelFonte(true,NIVEL_VAZIO);
}

// ====== RADIO RA-02 SX1278 - SEM INICIALIZACAO EM LOOP ======
// Sem chamadas SPI em tarefa HTTPS; evita disputar o periférico.
bool iniciarRadio() {
  const bool permiteEmCiclo = !CORTAR_MOTOR_FALHA_RADIO_EM_CICLO && motorLigado &&
      (uint32_t)(millis() - inicioMotorMs) >= 5000UL;
  if ((motorLigado && !permiteEmCiclo) || partidaEmAndamento || sequenciaDesligamento ||
      bloqueioOTA || otaEmCurso || otaGithubSolicitada || otaArduinoEmCurso || confirmacaoOTA) return false;
  // Nao usar LoRa.end(): escreve modo LoRa mesmo se o banco estiver em FSK.
  // SPI.end + reset fisico (mesma sequencia R2) reinicializa o periferico.
  SPI.end();
  delay(5);
  pinMode(PIN_NSS, OUTPUT); digitalWrite(PIN_NSS, HIGH);
  pinMode(PIN_RST, OUTPUT);
  digitalWrite(PIN_RST, LOW); delay(10);
  digitalWrite(PIN_RST, HIGH); delay(10);
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, PIN_NSS);
  LoRa.setPins(PIN_NSS, PIN_RST, PIN_DIO0);
  LoRa.setSPIFrequency(2000000); // Baixa para reduzir sensibilidade dos fios.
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

// Classificacao pura, tambem usada pelos testes host. Bank compartilhado (bit 6)
// nao e banco LoRa normal. STDBY e RX_SINGLE sao estados legitimos.
uint8_t classificarRadio(uint8_t v, uint8_t op, const uint8_t* cfg) {
  if (v != 0x12) return SAUDE_SPI;
  if (!(op & 0x80)) return SAUDE_FSK;
  if ((op & 0x40) || ((op & 7) != 1 && (op & 7) != 6)) return SAUDE_MODO;
  if (cfg && !(cfg[0]==0x6C && cfg[1]==0x40 && cfg[2]==0x00 &&
      cfg[3]==0x72 && (cfg[4]&0xF4)==0xC0 && (cfg[5]&0x0C)==0x0C && cfg[6]==0x12))
    return SAUDE_CFG;
  return SAUDE_OK;
}

uint8_t amostrarRadio(uint8_t idx, uint32_t agora) {
  if (idx >= 2) return SAUDE_SPI;
  AmostraRadio &a = diagRadio[idx];
  a.instanteMs = agora; a.amostras++;
  a.versao = lerRegistradorDiag(0x42); a.modo = lerRegistradorDiag(0x01);
  a.frf[0] = lerRegistradorDiag(0x06); a.frf[1] = lerRegistradorDiag(0x07);
  a.frf[2] = lerRegistradorDiag(0x08);
  a.modem[0] = lerRegistradorDiag(0x1D); a.modem[1] = lerRegistradorDiag(0x1E);
  a.modem[2] = lerRegistradorDiag(0x26); a.sync = lerRegistradorDiag(0x39);
  const uint8_t cfg[7] = {a.frf[0],a.frf[1],a.frf[2],a.modem[0],a.modem[1],a.modem[2],a.sync};
  const uint8_t saude = classificarRadio(a.versao,a.modo,cfg);
  a.bancoLoRaValido = a.versao==0x12 && (a.modo&0xC0)==0x80;
  if (saude==SAUDE_SPI) a.versaoRuim++;
  else if (saude==SAUDE_FSK || saude==SAUDE_MODO) a.modoRuim++;
  // Em FSK os enderecos sao outros: contar como banco/modo, nao CFG LoRa.
  if (saude==SAUDE_CFG) a.configRuim++;
  if (!baselineRadioValida && saude==SAUDE_OK && !motorLigado) {
    baselineRadioValida=true;
  }
  if (saude==SAUDE_OK && (a.modo&7)==6) {
    a.rssiUlt = (int16_t)lerRegistradorDiag(0x1B)-164;
    a.instanteRSSIMs = agora;
    if (!a.amostrasRSSI || a.rssiUlt<a.rssiMin) a.rssiMin=a.rssiUlt;
    if (!a.amostrasRSSI || a.rssiUlt>a.rssiMax) a.rssiMax=a.rssiUlt;
    a.amostrasRSSI++;
  }
  a.irq = lerRegistradorDiag(0x12); // bruto; em FSK nao e IRQ
  if (a.bancoLoRaValido) {
    if (a.irq & 0x80) a.irqTimeout++;
    if (a.irq & 0x40) a.irqRxDone++;
    if (a.irq & 0x20) a.irqCrc++;
    if (a.irq & 0x10) a.irqHeader++;
  }
  return saude;
}

// Separa falha recuperavel em repouso (OFF) de falha durante ciclo (ON).
// - Em repouso (OFF): bloqueia partidas via estadoRadio/radioExigePacote/falhaRadioAtiva
//   sem ativar travaSeguranca, sem limpar outras travas e sem desarmar AUTO.
// - Em ciclo com CORTAR_MOTOR_FALHA_RADIO_EM_CICLO == true: corta imediatamente, trava,
//   desarma AUTO e persiste radioCarga + FALHA_GRAVE.
// - Em ciclo com CORTAR_MOTOR_FALHA_RADIO_EM_CICLO == false (contingencia remota):
//   suspende LoRa, invalida nivelLoRa, alerta privado e mantem o ciclo sob timer/Python
//   (/parar_cheio)/desligar; partidaEmAndamento ainda aborta via radio1/radio2 antes de
//   GPIO26 LOW; novas partidas ficam bloqueadas ate recuperacao em OFF + novo pacote fisico.
void confirmarFalhaRadio(uint8_t causa) {
  const bool novoEpisodio = !falhaRadioAtiva;
  falhaRadioAtiva=true;
  estadoRadio=RAD_FALHA; causaRadio=causa; radioExigePacote=true; radioAguardaRx=true;
  radioPronto=false; confirmacoesRadio=0; falhaDetectadaMs=millis();
  portENTER_CRITICAL(&motorMux);
  const bool ligadaAgora=motorLigado;
  const bool radioEmCiclo=motorLigado || partidaEmAndamento || sequenciaDesligamento;
  const bool cortarEmCiclo=radioEmCiclo && CORTAR_MOTOR_FALHA_RADIO_EM_CICLO;
  nivelLoRa.valido=false; ++geracaoNivel;
  if (motorLigado && !primeiraFalhaConfirmadaCicloFeita) {
    primeiraFalhaConfirmadaCicloFeita=true; primeiraFalhaConfirmadaCicloMs=millis()-inicioMotorMs;
  }
  if (!ligadaAgora || cortarEmCiclo) {
    modoManual=false; inicioModoManualMs=0;
  }
  if (cortarEmCiclo) {
    if (cortesRadioCarga<UINT32_MAX) ++cortesRadioCarga;
    falhaRadioCorte=true;
    avaliarCorteSobLock(millis(),false);
    travaSeguranca=true;
    autoLoRaArmado=false;
    agendarAutoNvsSobLock(AUTO_NVS_FALHA_GRAVE);
  }
  portEXIT_CRITICAL(&motorMux);
  totalVaziosConsecutivos=0; ultimoVazioAutoMs=0;
  if (cortarEmCiclo) {
    falhaRadioFoiEmCiclo=true;
    processarCortes();
    // Depois do corte; nunca atrasar GPIO por flash.
    const bool salvo=protNvsOk && prefsProt.putUInt("radioCarga",cortesRadioCarga)==sizeof(uint32_t) &&
      prefsProt.getUInt("radioCarga",UINT32_MAX)==cortesRadioCarga;
    if (!salvo) { portENTER_CRITICAL(&motorMux); protNvsOk=false; portEXIT_CRITICAL(&motorMux); }
    sincronizarAutoNVS(true);
    enfileirarAlerta(TG_PRIVADO,"CORTE SX1278 EM CICLO: NAO INSISTA. Partidas bloqueadas; verifique a instalacao. /diagnostico");
  } else if (radioEmCiclo && novoEpisodio) {
    if (falhasRadioEmCicloContingencia<UINT32_MAX) ++falhasRadioEmCicloContingencia;
  }
  if (novoEpisodio) {
    episodiosRadio++;
    if (cortarEmCiclo) {
      enfileirarAlerta(TG_PRIVADO,"ALERTA SX1278 (EM CICLO): " + String(nomeCausaRadio()) +
        ". Motor cortado e protecao travada. /diagnostico");
    } else if (radioEmCiclo) {
      enfileirarAlerta(TG_PRIVADO,"ALERTA SX1278 EM CICLO (CONTINGENCIA REMOTA): " + String(nomeCausaRadio()) +
        ". Reinicio automatico do radio em 5s; ciclo segue sob timer/Python (/parar_cheio)/desligar. /diagnostico");
    } else {
      enfileirarAlerta(TG_PRIVADO,"ALERTA SX1278 (EM REPOUSO): " + String(nomeCausaRadio()) +
        ". Partidas bloqueadas ate recuperacao OFF e novo pacote LoRa. /diagnostico");
    }
  }
}

// Um teste a cada 2s + V/OP antes de cada parse. Confirma 3 leituras espacadas
// de 150ms; suspende parse na primeira suspeita. Sem delay de confirmacao.
// Existe janela inevitavel entre leitura e escrita SPI; nao promete 0 glitches.
bool verificarRadioAntesParse(uint32_t agora) {
  if (!radioPronto || estadoRadio==RAD_FALHA) return false;
  const uint8_t idx = motorLigado ? 1 : 0;
  if (estadoRadio==RAD_SUSPEITO) {
    if ((uint32_t)(agora-ultimaConfirmacaoRadioMs)<CONFIRMA_RADIO_MS) return false;
    ultimaConfirmacaoRadioMs=agora;
    const uint8_t saude=amostrarRadio(idx,agora);
    ultimaAmostraRadioMs=agora; amostraRadioFeita=true;
    if (saude==SAUDE_OK) {
      confirmacoesRadio=0; estadoRadio=radioExigePacote ? RAD_AGUARDA_PACOTE : RAD_OK;
      return true;
    }
    causaRadio=saude;
    if (++confirmacoesRadio>=3) confirmarFalhaRadio(saude);
    return false;
  }
  const uint8_t v=lerRegistradorDiag(0x42), op=lerRegistradorDiag(0x01);
  uint8_t saude=classificarRadio(v,op,nullptr);
  if (saude!=SAUDE_OK || !amostraRadioFeita || (uint32_t)(agora-ultimaAmostraRadioMs)>=2000UL) {
    amostraRadioFeita=true; ultimaAmostraRadioMs=agora;
    const uint8_t completa=amostrarRadio(idx,agora);
    if (saude!=SAUDE_OK && completa==SAUDE_OK) glitchesSpiRefutados++;
    saude=completa;
  }
  if (saude==SAUDE_OK) return true;
  portENTER_CRITICAL(&motorMux);
  if (motorLigado && !primeiroDefeitoCicloFeito) {
    primeiroDefeitoCicloFeito=true; primeiroDefeitoCicloMs=agora-inicioMotorMs;
  }
  ++geracaoNivel;
  portEXIT_CRITICAL(&motorMux);
  estadoRadio=RAD_SUSPEITO; causaRadio=saude;
  confirmacoesRadio=1; ultimaConfirmacaoRadioMs=agora;
  return false;
}

// Readback completo logo apos LoRa.begin/configuracao. Nao declara pacote novo.
// Recuperacao nominal por silencio/manual preserva fallback Python recente.
// Falha interna sempre exige pacote fisico posterior.
bool iniciarRadioVerificado(bool exigirPacote) {
  if (!iniciarRadio()) { confirmarFalhaRadio(SAUDE_INIT); return false; }
  const uint8_t saude=amostrarRadio(motorLigado ? 1 : 0, millis());
  if (saude!=SAUDE_OK) { falhasRadio++; confirmarFalhaRadio(saude); return false; }
  radioPronto=true;
  radioExigePacote = radioExigePacote || exigirPacote;
  estadoRadio=radioExigePacote ? RAD_AGUARDA_PACOTE : RAD_OK;
  confirmacoesRadio=0; amostraRadioFeita=true; ultimaAmostraRadioMs=millis();
  return true;
}

// Centraliza toda recuperacao posterior ao boot, inclusive /lora.
// P1: intervalos por episodio, sem reset de contadores historicos.
uint32_t intervaloFalhaRadio(uint8_t etapa) {
  return etapa==0 ? 5000UL : etapa==1 ? 30000UL : etapa==2 ? 60000UL : 300000UL;
}
uint32_t intervaloSilencioRadio(uint8_t etapa) {
  return etapa==0 ? 120000UL : etapa==1 ? 300000UL : 900000UL;
}
bool podeRecuperarRadio(uint32_t agora, bool manual) {
  const bool recEmCicloPermitida = !CORTAR_MOTOR_FALHA_RADIO_EM_CICLO && motorLigado &&
      (estadoRadio==RAD_FALHA || radioExigePacote) &&
      (uint32_t)(agora - inicioMotorMs) >= 5000UL;
  if ((motorLigado && !recEmCicloPermitida) || partidaEmAndamento || sequenciaDesligamento ||
      bloqueioOTA || otaEmCurso || otaGithubSolicitada || otaArduinoEmCurso ||
      confirmacaoOTA || estadoRadio==RAD_SUSPEITO) return false;
  if ((uint32_t)(agora-ultimoInicioRadioMs)<ESPERA_REC_RADIO_MS) return false;
  if (manual && recTotalFeita && (uint32_t)(agora-ultimaRecRadioMs)<30000UL) return false;
  const bool falha=estadoRadio==RAD_FALHA;
  // Manual e automatico compartilham a cadencia: sem bypass por /lora.
  if (falha) {
    const uint32_t referencia=falhaDetectadaMs;
    return (uint32_t)(agora-referencia)>=intervaloFalhaRadio(etapaFalhaRadio) &&
      (!recTotalFeita || (uint32_t)(agora-ultimaRecRadioMs)>=intervaloFalhaRadio(etapaFalhaRadio));
  }
  // Falha confirmada com readback nominal continua no mesmo episodio;
  // aguardar ao menos 120s para RX, ou intervalo de falha se maior.
  if (radioExigePacote && estadoRadio==RAD_AGUARDA_PACOTE) {
    const uint32_t intervalo=intervaloFalhaRadio(etapaFalhaRadio)>120000UL ? intervaloFalhaRadio(etapaFalhaRadio) : 120000UL;
    return (uint32_t)(agora-ultimoInicioRadioMs)>=intervalo &&
      (!recTotalFeita || (uint32_t)(agora-ultimaRecRadioMs)>=intervalo);
  }
  // Readback nominal exige oportunidade de RX; inclusive depois de falha.
  const uint64_t monoRx=agoraMonoMs();
  if (ultimoPacoteLoRaMonoMs && (monoRx<ultimoPacoteLoRaMonoMs ||
      monoRx-ultimoPacoteLoRaMonoMs<REINICIAR_RADIO_SEM_PACOTES_MS)) return false;
  if (radioAguardaRx || estadoRadio==RAD_AGUARDA_PACOTE || !manual) {
    if ((uint32_t)(agora-ultimoInicioRadioMs)<intervaloSilencioRadio(etapaSilencioRadio)) return false;
  }
  return !recTotalFeita || (uint32_t)(agora-ultimaRecRadioMs)>=120000UL;
}
bool executarRecRadio(bool manual) {
  const uint32_t agora=millis();
  if (!podeRecuperarRadio(agora,manual)) return false;
  recTotalRadio++; recTotalFeita=true; ultimaRecRadioMs=agora;
  if (manual) recManualRadio++;
  else { recuperacoesRadio++; tentativaAutoMs[0]=tentativaAutoMs[1]; tentativaAutoMs[1]=tentativaAutoMs[2]; tentativaAutoMs[2]=agora; }
  if (estadoRadio==RAD_FALHA || radioExigePacote || falhaRadioAtiva) {
    recFalhaRadio++;
    if (!manual && etapaFalhaRadio<3) etapaFalhaRadio++;
  } else {
    if (!manual && etapaSilencioRadio<2) etapaSilencioRadio++;
  }
  // Recuperacao em repouso nao desarma AUTO nem aciona reles; descarta VAZIO antigos.
  totalVaziosConsecutivos=0; ultimoVazioAutoMs=0;
  portENTER_CRITICAL(&motorMux);
  radioAguardaRx=true; ++geracaoNivel;
  portEXIT_CRITICAL(&motorMux);
  return iniciarRadioVerificado(radioExigePacote || falhaRadioAtiva || falhaRadioCorte || estadoRadio==RAD_FALHA);
}

void lerRadio() {
  if (bloqueioOTA || otaEmCurso || otaGithubSolicitada || otaArduinoEmCurso) return;
  if (!verificarRadioAntesParse(millis())) return;
  AmostraRadio &a = diagRadio[motorLigado ? 1 : 0];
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
  // Revalidar banco/config antes de aceitar payload, especialmente pos-reset.
  const uint8_t saudePacote=amostrarRadio(motorLigado ? 1 : 0,millis());
  if (saudePacote!=SAUDE_OK) {
    portENTER_CRITICAL(&motorMux);
    if (motorLigado && !primeiroDefeitoCicloFeito) {
      primeiroDefeitoCicloFeito=true; primeiroDefeitoCicloMs=millis()-inicioMotorMs;
    }
    ++geracaoNivel;
    portEXIT_CRITICAL(&motorMux);
    estadoRadio=RAD_SUSPEITO; causaRadio=saudePacote; confirmacoesRadio=1;
    ultimaConfirmacaoRadioMs=millis(); return;
  }
  const bool recuperado=radioExigePacote;
  const bool foiFalha=falhaRadioAtiva || falhaRadioCorte;
  const bool foiEmCiclo=falhaRadioFoiEmCiclo || falhaRadioCorte;
  radioAguardaRx=false; alertaCotaSilencio=false; alertaFalhaPersistente=false; tentouAlertaPersistente=false; etapaFalhaRadio=0; etapaSilencioRadio=0;
  pacotesLoRaValidos++;
  ultimoPacoteLoRaMs = millis();
  ultimoRSSI = LoRa.packetRssi();
  ultimoSNR = LoRa.packetSnr();
  if (!primeiroPacoteCapturado) {
    portENTER_CRITICAL(&motorMux);
    primeiroPacoteCapturado = true;
    if (!primeiroPacoteGrupoEntregue && !primeiroPacoteGrupoEmVoo)
      primeiroPacoteGrupoPendente = true;
    portEXIT_CRITICAL(&motorMux);
    primeiroPacoteAvisoPendente = true;
    primeiroPacoteTexto = "📡 <b>PRIMEIRO SINAL LORA DETECTADO!</b>\n";
    primeiroPacoteTexto += "Nivel: " + String(dados) +
                           " | RSSI: " + String(ultimoRSSI) + " dBm" +
                           " | SNR: " + String(ultimoSNR, 1) + " dB";
    Serial.println("[LORA] Primeiro pacote VALIDO: " + String(dados));
  }
  registrarNivelFonte(false,cheio ? NIVEL_CHEIO : meio ? NIVEL_MEIO : NIVEL_VAZIO);
  if (recuperado) {
    radioExigePacote=false; falhaRadioAtiva=false; falhaRadioFoiEmCiclo=false; estadoRadio=RAD_OK;
    portENTER_CRITICAL(&motorMux);
    falhaRadioCorte=false;
    const bool aindaTravada=travaSeguranca || radioCargaPendente();
    portEXIT_CRITICAL(&motorMux);
    recValidadaRadio++;
    // Recuperacao nunca aciona reles diretamente e nunca limpa travas de outras falhas.
    totalVaziosConsecutivos=0; ultimoVazioAutoMs=0;
    if (foiFalha) {
      if (aindaTravada || foiEmCiclo) {
        enfileirarAlerta(TG_PRIVADO,"SX1278: configuracao e novo pacote validados. Protecao permanece travada. /diagnostico");
      } else {
        enfileirarAlerta(TG_PRIVADO,"SX1278: falha recuperada e novo pacote validado. Operacao normal restabelecida. /diagnostico");
      }
    }
  }
  if (cheio) {
    // Desligamento normal por caixa cheia mantem o automatico continuo armado.
    totalVaziosConsecutivos = 0;
    ultimoVazioAutoMs = 0;
    if (motorLigado && !cicloIgnoraCheio()) desligarBomba("LORA CHEIO", true, false);
  } else if (meio) {
    totalVaziosConsecutivos = 0;
    ultimoVazioAutoMs = 0;
  } else {
    // C4: captura atomica de autoLoRaArmado e geracaoParadaRede sob motorMux;
    // qualquer /desligar concorrente invalida contagem anterior e a tentativa.
    portENTER_CRITICAL(&motorMux);
    const bool autoAtivoSnap = PARTIDA_AUTOMATICA_LORA && autoLoRaArmado && !modoManual &&
                               !motorLigado && !partidaEmAndamento && !sequenciaDesligamento;
    const uint32_t geracaoAuto = geracaoParadaRede;
    portEXIT_CRITICAL(&motorMux);
    if (recuperado || !autoAtivoSnap || !permiteLigar(false)) {
      totalVaziosConsecutivos = 0;
      ultimoVazioAutoMs = 0;
      geracaoPrimeiroVazio = geracaoAuto;
    } else {
      // Se houve /desligar ou CHEIO entre o 1o e o 2o VAZIO, reiniciar contagem.
      if (totalVaziosConsecutivos > 0 && geracaoPrimeiroVazio != geracaoAuto) {
        totalVaziosConsecutivos = 0;
        ultimoVazioAutoMs = 0;
      }
      // Ignorar sequencia repetida em intervalo implausivelmente curto.
      if (ultimoVazioAutoMs == 0 ||
          (uint32_t)(millis() - ultimoVazioAutoMs) > 60000UL)
        totalVaziosConsecutivos = 0;
      if (ultimoVazioAutoMs == 0 ||
          (uint32_t)(millis() - ultimoVazioAutoMs) >= 8000UL) {
        if (totalVaziosConsecutivos == 0) geracaoPrimeiroVazio = geracaoAuto;
        if (totalVaziosConsecutivos < 255) totalVaziosConsecutivos++;
        ultimoVazioAutoMs = millis();
      }
      // Dois NOVOS VAZIO reais e separados na mesma geracao; ligarBomba revalida AUTO sob lock.
      if (totalVaziosConsecutivos >= 2 && loraRecenteParaAuto() && permiteLigar(false)) {
        totalVaziosConsecutivos=0; ultimoVazioAutoMs=0;
        ligarBomba(false,0,0,geracaoAuto,true,false);
      }
    }
  }
}

void supervisionarRadio() {
  const uint32_t agora=millis();
  if ((radioExigePacote || falhaRadioAtiva) && etapaFalhaRadio>=3 && !alertaFalhaPersistente &&
      (!tentouAlertaPersistente || (uint32_t)(agora-ultimaTentativaAlertaPersistenteMs)>=30000UL)) {
    tentouAlertaPersistente=true; ultimaTentativaAlertaPersistenteMs=agora;
    alertaFalhaPersistente=enfileirarAlerta(TG_PRIVADO,"SX1278: falha interna persistente; recuperacao periodica OFF, protecao mantida. /diagnostico");
  }
  if (!podeRecuperarRadio(agora,false)) return;
  if (estadoRadio!=RAD_FALHA && !radioExigePacote) {
    if (etapaSilencioRadio>=2 && !alertaCotaSilencio)
      alertaCotaSilencio=enfileirarAlerta(TG_PRIVADO,"SX1278: silencio persistente; recuperacao periodica OFF. /diagnostico");
  }
  executarRecRadio(false);
}

// Muda o timer em PASSOS DE 5 MINUTOS, apenas com a bomba parada.
// O teto historico de 35 min e mantido como limite de seguranca.
// Salva apenas quando ha mudanca, em NVS separada do lastTG.
void ajustarTimer5Min(bool aumentar, const char* chat, bool comandoAntigo) {
  if (comandoAntigo) { enfileirar(chat, "Comando de timer expirado ou relogio sem sincronismo; envie novamente."); return; }
  if (motorLigado || partidaEmAndamento || sequenciaDesligamento || bloqueioOTA || otaEmCurso || otaGithubSolicitada || otaArduinoEmCurso || confirmacaoOTA) {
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
  publicarRelatorio(chat,false);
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
  const bool tinhaFalhaNvs=(autoModoNvs==AUTO_NVS_FALHA_GRAVE);
  const bool estavaTravada=travaSeguranca;
  const bool tinhaBloqueioOta=bloqueioOTA;
  portENTER_CRITICAL(&motorMux);
  if (!motorLigado && !partidaEmAndamento && !sequenciaDesligamento && !radioBloqueiaPartida() && nivelRecente() &&
      nivelAtual(nullptr,nullptr) != NIVEL_INDEFINIDO && !confirmacaoOTA && !otaGithubSolicitada &&
      !otaEmCurso && !otaArduinoEmCurso && !tripAssincrono && !falhaFatalSetup &&
      perfilProntoSoftware && !radioCargaPendente() && protNvsOk) {
    travaSeguranca=false;
    bloqueioOTA=false; // OTA terminada/falha recuperavel; nunca ativa
    modoManual=false; inicioModoManualMs=0; autoLoRaArmado=false;
    agendarAutoNvsSobLock(AUTO_NVS_DESCONHECIDO, true);
    aceito=true;
  }
  portEXIT_CRITICAL(&motorMux);
  if (!aceito) return false;
  if (!sincronizarAutoNVS(true) && (tinhaFalhaNvs || autoNvsBloqueiaPartida)) {
    // Falhou limpar falha grave na NVS: reverter trava em RAM (fail-closed).
    portENTER_CRITICAL(&motorMux);
    travaSeguranca=estavaTravada || tinhaFalhaNvs;
    bloqueioOTA=tinhaBloqueioOta;
    if (tinhaFalhaNvs) { autoNvsDesejado=AUTO_NVS_FALHA_GRAVE; autoNvsPendente=false; }
    portEXIT_CRITICAL(&motorMux);
    return false;
  }
  totalVaziosConsecutivos=0; ultimoVazioAutoMs=0;
  return true;
}

// Reconhecimento da trava persistente de corte de radio (radioAck = cortesRadioCarga).
// Aceita canal local USB/Serial OU confirmacao remota em 2 passos no Telegram privado
// (/limpar_trava_radio -> /confirmar_limpar_radio). Nunca liga o motor, preserva o
// historico em cortesRadioCarga, persiste FALHA_GRAVE antes do ack e mantem a protecao
// travada (exigindo /rearmar separado e respeitando integralmente a anticiclagem).
static bool reconhecerCorteRadio(const char *origemTexto) {
  portENTER_CRITICAL(&motorMux);
  const uint32_t alvo = cortesRadioCarga;
  const bool elegivel = radioCargaPendente() && alvo != UINT32_MAX &&
      radioCargaReconhecida < alvo && protNvsOk && perfilProntoSoftware &&
      travaSeguranca && !motorLigado && !partidaEmAndamento && !sequenciaDesligamento &&
      !modoManual && !autoLoRaArmado && cicloAtivoNvs == 0 &&
      !autoNvsBloqueiaPartida && !tripAssincrono && !otaOuFatalBloqueiaPartida() &&
      loraRecenteParaAuto() && nivelAtual(nullptr,nullptr) != NIVEL_INDEFINIDO;
  portEXIT_CRITICAL(&motorMux);
  if (!elegivel || amostrarRadio(0,millis()) != SAUDE_OK) return false;

  portENTER_CRITICAL(&motorMux);
  agendarAutoNvsSobLock(AUTO_NVS_FALHA_GRAVE);
  portEXIT_CRITICAL(&motorMux);
  if (!sincronizarAutoNVS(true) || autoModoNvs != AUTO_NVS_FALHA_GRAVE) return false;

  // Ainda bloqueada por FALHA_GRAVE, inclusive se houver reboot entre escritas.
  const bool salvo = prefsProt.putUInt("radioAck",alvo) == sizeof(uint32_t) &&
      prefsProt.getUInt("radioAck",UINT32_MAX) == alvo;
  if (!salvo) {
    portENTER_CRITICAL(&motorMux);
    protNvsOk = false;
    portEXIT_CRITICAL(&motorMux);
    return false;
  }
  portENTER_CRITICAL(&motorMux);
  radioCargaReconhecida = alvo;
  portEXIT_CRITICAL(&motorMux);
  enfileirarAlerta(TG_PRIVADO,"Reconhecimento do corte de radio registrado via " + String(origemTexto) +
    " (" + String(cortesRadioCarga) + "/" + String(radioCargaReconhecida) +
    "). Bomba OFF, AUTO desarmado e protecao ainda travada. Envie /rearmar no privado para liberar.");
  return true;
}

// Canal USB/UART local preservado como contingencia presencial.
static void manutencaoRadioSerial() {
  static char linha[64] = {};
  static uint8_t usados = 0;
  static bool descartar = false;
  static uint32_t ultimoByte = 0;
  if (usados && (uint32_t)(millis()-ultimoByte)>5000UL) { usados=0; descartar=true; }
  for (uint8_t i=0;i<32 && Serial.available()>0;i++) {
    const int c=Serial.read();
    if (c<0) break;
    ultimoByte=millis();
    if (c=='\r') { continue; }
    if (c=='\n') {
      linha[usados]='\0';
      if (!descartar && strcmp(linha,"MANUTENCAO RADIO VERIFICADA LOCAL") == 0) {
        Serial.println(reconhecerCorteRadio("Serial/USB local") ?
            "Reconhecimento persistido. Motor OFF, AUTO desarmado; protecao mantida." :
            "Reconhecimento negado. Verifique manutencao e diagnostico.");
      }
      usados=0; descartar=false;
    } else if (!descartar) {
      if (c<32 || c>126 || usados>=sizeof(linha)-1) descartar=true;
      else linha[usados++]=(char)c;
    }
  }
}

// CHEIO atrasado nao renova nivel. Apenas preservar CHEIO ja confirmado e
// recente no manual valido; nunca preservar um nivel contraditorio.
void tratarCheioAtrasado() {
  totalVaziosConsecutivos=0; ultimoVazioAutoMs=0;
  if (!(ignorarCheioManual() && nivelAtual(nullptr,nullptr)==NIVEL_CHEIO && nivelRecente())) {
    portENTER_CRITICAL(&motorMux);
    nivelLoRa.valido=false; nivelPython.valido=false; ++geracaoNivel;
    ultimoNivelAtualizadoMs=0;
    portEXIT_CRITICAL(&motorMux);
  }
  if (motorLigado && !cicloIgnoraCheio())
    desligarBomba("CHEIO VIA TELEGRAM SEM DATA RECENTE", true, false);
}

// Exclusivo loop. Se houve corte concorrente antes desta funcao, o relatorio
// pode sair primeiro; nao inventar CHEIO fresco sem validar a data.
void processarCheioRede() {
  ComandoRede cmd={};
  portENTER_CRITICAL(&motorMux);
  const bool pendente=cheioRemotoPendente;
  if (pendente) { cmd=cheioRemotoEvento; cheioRemotoPendente=false; }
  portEXIT_CRITICAL(&motorMux);
  if (!pendente) return;
  totalVaziosConsecutivos=0; ultimoVazioAutoMs=0;
  const bool antigo=comandoExpirado(millis(),cmd.recebidoMs,(int64_t)time(nullptr),cmd.dataTelegram);
  if (antigo) tratarCheioAtrasado();
  else atualizarNivel("CHEIO");
  if (strcmp(cmd.chat,TG_PRIVADO)==0) enfileirar(cmd.chat,antigo ? "CHEIO antigo: protecao aplicada; nivel nao confirmado." : "CHEIO recebido via Python/Telegram.");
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
  if ((c=="/ligar" || c=="/manual" || c=="/auto" || c=="/rearmar" || c=="/limpar_trava_radio" || c=="/confirmar_limpar_radio" || c.startsWith("/nivel ") || c.startsWith("/caixa ")) && comando.geracaoParada!=geracaoParadaRede) {
    enfileirar(comando.chat,"Comando anterior a parada; envie novamente."); return;
  }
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
    publicarRelatorio(comando.chat,false);
  } else if (c == "/diagnostico") {
    if (privado) {
      if (!filaSaida || uxQueueSpacesAvailable(filaSaida)<5) { enfileirar(comando.chat,"Diagnostico ocupado; tente novamente."); return; }
      enfileirarDiagnostico(comando.chat, diagnostico());
      enfileirarDiagnostico(comando.chat, diagnosticoRadio());
      enfileirarDiagnostico(comando.chat, diagnosticoAnticiclagem());
    }
  } else if (c == "/desligar") {
    portENTER_CRITICAL(&motorMux);
    autoLoRaArmado = false;
    agendarAutoNvsSobLock(AUTO_NVS_PARADA_INT);
    portEXIT_CRITICAL(&motorMux);
    const bool estava = desligarBomba("COMANDO TELEGRAM", false, true);
    const bool nvsOk = sincronizarAutoNVS(true);
    const bool tripPendente = tripAssincrono;
    processarCortes();
    if (estava) publicarRelatorio(TG_GRUPO,true);
    if (privado || (!estava && !tripPendente && !tripConsumido)) publicarRelatorio(comando.chat,false);
    if (!nvsOk) enfileirar(comando.chat,"AVISO: parada executada, mas houve falha ao persistir estado na NVS.");
  } else if (c == "/ligar") {
    if (comandoAntigo) {
      enfileirar(comando.chat, "Comando expirado ou relogio UTC indisponivel; envie novamente. /diagnostico");
      return;
    }
    // Mesmo criterio de prazoPartidaValido; motivo explicito sem relaxar margem.
    const int64_t idadePartida=agoraUTC-(int64_t)comando.dataTelegram;
    if (idadePartida<0 || idadePartida>=14) {
      enfileirar(comando.chat,"Partida recusada: data Telegram fora da margem segura UTC (0 a 13 s). Envie novo comando; /diagnostico.");
      return;
    }
    if (anticiclagemComando(comando.recebidoMs,comando.dataTelegram,agoraUTC)) { enfileirar(comando.chat,motivoAnticiclagem()); return; }
    // C4: excecao de caixa cheia em /manual e exclusiva do administrador.
    const bool podeSobreporCheio = comando.ehDono;
    String motivo = motivoRecusaPartida(podeSobreporCheio);
    if (!motivo.isEmpty()) {
      enfileirar(comando.chat, "⚠️ " + motivo);
      return;
    }
    ligarBomba(true,comando.recebidoMs,comando.dataTelegram,comando.geracaoParada,false,podeSobreporCheio);
    if (!motorLigado) {
      if (comandoExpirado(millis(),comando.recebidoMs,(int64_t)time(nullptr),comando.dataTelegram)) { enfileirar(comando.chat,"Partida abortada: comando expirou durante processamento."); return; }
      if (radioBloqueiaPartida()) { enfileirar(comando.chat,"Partida nao confirmada: radio sem configuracao/comunicacao validada; respeite a anticiclagem. /diagnostico"); return; }
      motivo = motivoRecusaPartida(podeSobreporCheio);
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
    if (privado) publicarRelatorio(comando.chat,false);
  } else if (c == "/lora") {
    if (privado && comandoAntigo) { enfileirar(comando.chat,"Reinicio radio negado: UTC indisponivel ou comando expirado."); return; }
    if (privado && podeRecuperarRadio(millis(),true)) {
      tentativaManualRadioMs=millis(); tentativaManualRadioFeita=true;
      bool ok = executarRecRadio(true);
      enfileirar(comando.chat, ok ? (radioExigePacote ? "RA-02 configurado; exige novo pacote. /diagnostico" : "RA-02 configurado; nivel anterior nao renovado. /diagnostico") :
                 "RA-02 nao validado. Use /diagnostico.");
    } else if (privado) {
      enfileirar(comando.chat,partidaEmAndamento || (motorLigado && (CORTAR_MOTOR_FALHA_RADIO_EM_CICLO || (estadoRadio!=RAD_FALHA && !radioExigePacote))) ? "Reinicio radio negado: bomba em ciclo (radio OK ou modo estrito)." :
        (bloqueioOTA || otaEmCurso || otaGithubSolicitada || otaArduinoEmCurso || confirmacaoOTA ? "Reinicio radio negado: OTA." :
        "Reinicio radio negado: cadencia ou estado suspeito. /diagnostico"));
    }
  } else if (c == "/rearmar") {
    if (rearmarSeguro(comandoAntigo))
      enfileirar(comando.chat, "Rearme aceito. Bomba parada, AUTO DESARMADO; anticiclagem intacta.");
    else if (radioCargaPendente())
      enfileirar(comando.chat, "Rearme negado: ha corte de radio em ciclo pendente de reconhecimento. Use /limpar_trava_radio no privado ou consulte /diagnostico.");
    else enfileirar(comando.chat, "Rearme negado. Verifique causa, relogio e /diagnostico.");
  } else if (c == "/limpar_trava_radio") {
    if (!privado || !comando.ehDono) return;
    if (comandoAntigo) { enfileirar(comando.chat, "Comando expirado ou relogio UTC indisponivel; envie novamente."); return; }
    if (!radioCargaPendente()) {
      enfileirar(comando.chat, "Nao ha trava pendente de corte de radio em ciclo. Se a protecao estiver travada, use /rearmar.");
      return;
    }
    if (motorLigado || partidaEmAndamento || sequenciaDesligamento || otaOuFatalBloqueiaPartida() ||
        !perfilProntoSoftware || !protNvsOk || !loraRecenteParaAuto() || nivelAtual(nullptr,nullptr) == NIVEL_INDEFINIDO) {
      enfileirar(comando.chat, "Reconhecimento indisponivel agora: exige bomba OFF, boot confirmado, NVS OK e LoRa validado com pacote recente (<45s). /diagnostico");
      return;
    }
    confirmacaoLimparRadio = true;
    confirmacaoLimparRadioInicio = millis();
    confirmacaoLimparRadioGeracao = comando.geracaoParada;
    enfileirar(comando.chat, "Reconhecimento remoto do corte de radio preparado (historico " + String(cortesRadioCarga) +
      " preservado; bomba segue travada ate /rearmar). Confirme em 60s digitando /confirmar_limpar_radio ou cancele com /cancelar_limpar_radio.");
  } else if (c == "/confirmar_limpar_radio") {
    if (!privado || !comando.ehDono) return;
    const bool dentroPrazo = confirmacaoLimparRadio && !comandoAntigo &&
        comando.geracaoParada == geracaoParadaRede &&
        comando.geracaoParada == confirmacaoLimparRadioGeracao &&
        (uint32_t)(millis() - confirmacaoLimparRadioInicio) <= PRAZO_CONFIRMA_OTA_MS;
    confirmacaoLimparRadio = false;
    if (!dentroPrazo) {
      enfileirar(comando.chat, "Confirmacao de reconhecimento expirada ou invalida. Envie /limpar_trava_radio novamente.");
      return;
    }
    if (reconhecerCorteRadio("Telegram privado (remoto)")) {
      enfileirar(comando.chat, "Trava de radio reconhecida (" + String(cortesRadioCarga) + "/" + String(radioCargaReconhecida) +
        "). Bomba OFF, AUTO desarmado e protecao ainda travada. Envie /rearmar agora e depois /auto.");
    } else {
      enfileirar(comando.chat, "Reconhecimento remoto negado: verifique se LoRa esta OK/recente (<45s), bomba OFF e /diagnostico.");
    }
  } else if (c == "/cancelar_limpar_radio") {
    if (!privado || !comando.ehDono) return;
    confirmacaoLimparRadio = false;
    enfileirar(comando.chat, "Reconhecimento de trava de radio cancelado.");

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
      if (!comando.ehDono) {
        enfileirar(comando.chat, "Modo MANUAL ativo pelo administrador. Use /desligar para parada imediata ou aguarde o encerramento.");
        return;
      }
      encerrarModoManual("SAIDA DO MODO MANUAL", false);
      enfileirar(comando.chat, "Modo AUTOMATICO (DESARMADO). Bomba desligada. "
                              "Envie /auto novamente para armar o LoRa.");
      return;
    }
    // Autorizar /auto nao aciona reles imediatamente; a partida continua condicionada
    // a anticiclagem, portao de boot, radio validado, caixa nao cheia e 2 NOVOS VAZIO >= 8s.
    if (!PARTIDA_AUTOMATICA_LORA) {
      enfileirar(comando.chat, "Partida automatica LoRa desativada no firmware.");
      return;
    }
    if (radioCargaPendente()) {
      enfileirar(comando.chat, "AUTO negado: corte de radio em ciclo. Consulte /diagnostico no privado.");
      return;
    }
    if (!protNvsOk || autoNvsBloqueiaPartida || travaSeguranca || tripAssincrono || otaOuFatalBloqueiaPartida()) {
      enfileirar(comando.chat, "AUTO negado: protecao travada, OTA ativa ou falha NVS. Consulte /diagnostico no privado.");
      return;
    }
    const uint8_t nvsAntes = autoModoNvs;
    const bool autoAntes = autoLoRaArmado;
    totalVaziosConsecutivos = 0;  // exigir NOVOS pacotes apos /auto
    ultimoVazioAutoMs = 0;
    portENTER_CRITICAL(&motorMux);
    const bool armar = comando.geracaoParada == geracaoParadaRede && !tripAssincrono &&
                       !travaSeguranca && !otaOuFatalBloqueiaPartida() &&
                       !radioCargaPendente() && protNvsOk && !autoNvsBloqueiaPartida &&
                       autoModoNvs != AUTO_NVS_FALHA_GRAVE && autoNvsDesejado != AUTO_NVS_FALHA_GRAVE;
    if (armar) {
      autoLoRaArmado = true;
      agendarAutoNvsSobLock(AUTO_NVS_ARMADO);
    }
    const bool ligadaAgora = motorLigado;
    const bool impedimentoAtivo = anticiclagemSobLock(agoraMonoMs()) || partidaEmAndamento ||
                                  sequenciaDesligamento || radioBloqueiaPartida() ||
                                  !wifiRecenteParaPartida() ||
                                  nivelAtual(nullptr, nullptr) == NIVEL_CHEIO ||
                                  nivelAtual(nullptr, nullptr) == NIVEL_INDEFINIDO;
    portEXIT_CRITICAL(&motorMux);
    if (!armar) { enfileirar(comando.chat, "AUTO negado: estado mudou."); return; }
    // C2: nunca confirmar /auto se a gravacao em NVS falhar.
    if (!sincronizarAutoNVS(true)) {
      portENTER_CRITICAL(&motorMux);
      autoLoRaArmado = autoAntes;
      if (autoNvsDesejado == AUTO_NVS_ARMADO) { autoNvsDesejado = nvsAntes; autoNvsPendente = false; }
      portEXIT_CRITICAL(&motorMux);
      enfileirar(comando.chat, "AUTO negado: falha ao persistir autorizacao na NVS. Consulte /diagnostico no privado.");
      return;
    }
    if (ligadaAgora) {
      enfileirar(comando.chat, "AUTO LoRa ATIVADO (continuo). Bomba segue no ciclo atual e permanecera no automatico apos encher.");
    } else if (impedimentoAtivo) {
      enfileirar(comando.chat, "AUTO LoRa ATIVADO (continuo). Aguardara fim dos impedimentos atuais (anticiclagem/boot/caixa cheia/radio) e 2 NOVOS pacotes VAZIO separados por 8s.");
    } else {
      enfileirar(comando.chat, "AUTO LoRa ATIVADO (continuo). Aguardando 2 NOVOS pacotes VAZIO separados por 8s.");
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
    if (!motorLigado && anticiclagemComando(comando.recebidoMs,comando.dataTelegram,agoraUTC)) { enfileirar(comando.chat,motivoAnticiclagem()); return; }
    if (modoManual) {
      publicarRelatorio(comando.chat,false); // Nao renovar prazo.
      return;
    }
    if (radioBloqueiaPartida()) { enfileirar(comando.chat,"Modo manual negado: radio nao validado."); return; }
    if (motorLigado || travaSeguranca || tripAssincrono || otaOuFatalBloqueiaPartida()) {
      enfileirar(comando.chat, "Modo manual exige bomba parada, protecao livre e OTA inativa.");
      return;
    }
    const uint8_t nvsAntesManual = autoModoNvs;
    const bool autoAntesManual = autoLoRaArmado;
    portENTER_CRITICAL(&motorMux);
    if (comando.geracaoParada!=geracaoParadaRede || tripAssincrono || travaSeguranca || otaOuFatalBloqueiaPartida() || anticiclagemSobLock(agoraMonoMs())) {
      portEXIT_CRITICAL(&motorMux); enfileirar(comando.chat,"Manual negado: estado mudou."); return;
    }
    inicioModoManualMs = millis();
    modoManual = true;
    autoLoRaArmado = false;
    agendarAutoNvsSobLock(AUTO_NVS_DESCONHECIDO);
    portEXIT_CRITICAL(&motorMux);
    if (!sincronizarAutoNVS(true) && nvsAntesManual == AUTO_NVS_ARMADO) {
      portENTER_CRITICAL(&motorMux);
      modoManual = false; inicioModoManualMs = 0; autoLoRaArmado = autoAntesManual;
      if (autoNvsDesejado == AUTO_NVS_DESCONHECIDO) {
        autoNvsDesejado = nvsAntesManual; autoNvsPendente = false; autoNvsBloqueiaPartida = false;
      }
      portEXIT_CRITICAL(&motorMux);
      enfileirar(comando.chat, "Manual negado: falha ao atualizar estado na NVS. /diagnostico");
      return;
    }
    enfileirar(comando.chat, "⚙️ MODO MANUAL ATIVADO\n"
      "Duracao: 15 minutos. Ao terminar, a bomba desliga e o modo retorna "
      "ao AUTOMATICO (DESARMADO).\n" +
      String(SOBREPOR_CHEIO_MANUAL ?
        "Manual permite CHEIO somente com desvio de agua verificado no local. "
        "Nao dispensa protecoes fisicas; exige supervisao local." :
        "Protecao de caixa cheia mantida."));
    publicarRelatorio(comando.chat,false);
  } else if (c == "/atualizar") {
    // OTA assinada: sem UTC, aceitar somente apos drenagem e idade local curta.
    const bool otaAntiga=(uint32_t)(millis()-comando.recebidoMs)>15000UL || (agoraUTC>=1704067200LL && comandoAntigo);
    if (otaAntiga) { enfileirar(comando.chat,"Comando OTA expirado; envie novamente."); return; }
    autoLoRaArmado = false;
    if (comando.geracaoParada!=geracaoParadaRede || motorLigado || partidaEmAndamento || sequenciaDesligamento || otaEmCurso || otaGithubSolicitada || otaArduinoEmCurso || confirmacaoOTA) {
      enfileirar(comando.chat, "Atualizacao indisponivel: bomba ligada ou outra OTA em curso.");
    } else {
      confirmacaoOTA = true;
      confirmacaoOTAInicio = millis(); confirmacaoOTAGeracao=comando.geracaoParada;
      enfileirar(comando.chat, "Atualizacao GitHub preparada. Confirme em 60s com /confirmar_ota.");
    }
  } else if (c == "/confirmar_ota") {
    const bool otaAntiga=(uint32_t)(millis()-comando.recebidoMs)>15000UL || (agoraUTC>=1704067200LL && comandoAntigo);
    if (!otaAntiga && comando.geracaoParada==geracaoParadaRede && comando.geracaoParada==confirmacaoOTAGeracao && confirmacaoOTA && !motorLigado && !partidaEmAndamento && !sequenciaDesligamento && !otaEmCurso &&
        !otaGithubSolicitada && !otaArduinoEmCurso &&
        (uint32_t)(millis()-confirmacaoOTAInicio) <= PRAZO_CONFIRMA_OTA_MS) {
      confirmacaoOTA = false;
      portENTER_CRITICAL(&motorMux);
      autoLoRaArmado = false;
      travaSeguranca = true;
      bloqueioOTA = true;
      portEXIT_CRITICAL(&motorMux);
      desligarSaidas();
      otaGithubSolicitada = true;
      enfileirar(comando.chat, "Atualizacao autorizada. Bomba bloqueada durante o processo.");
    } else {
      confirmacaoOTA = false;
      enfileirar(comando.chat, "Confirmacao OTA expirada ou negada.");
    }
  } else if (c == "/cancelar_ota") {
    confirmacaoOTA = false;
    confirmacaoLimparRadio = false;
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

// Exclusivo Core 0; desacoplado para testar com filas e HTTPS simulados.
void despacharSaidaRede() {
  static uint32_t ultimoReenvio=0, intervaloReenvio=INTERVALO_REENVIO_TELEGRAM_MS;
  static uint8_t tentativasEnvio=0;
  static MsgRede pendente={};
  static bool possuiPendente=false;
  static MsgRede alertaPendente={};
  static bool possuiAlerta=false, limite429Ativo=false;
  static bool alertaPostAmbiguo=false, normalPostAmbiguo=false;
  static uint8_t tentativasAlerta=0;
  static uint32_t ultimoAlerta=0, intervaloAlerta=INTERVALO_REENVIO_TELEGRAM_MS, ultimo429=0;
  if (!possuiAlerta && filaAlertas && xQueueReceive(filaAlertas,&alertaPendente,0)==pdTRUE) {
    possuiAlerta=true; alertaPostAmbiguo=false; tentativasAlerta=0; ultimoAlerta=millis()-INTERVALO_REENVIO_TELEGRAM_MS; intervaloAlerta=INTERVALO_REENVIO_TELEGRAM_MS;
  }
  if (!possuiPendente && !possuiAlerta && filaSaida && xQueueReceive(filaSaida,&pendente,0)==pdTRUE) {
    possuiPendente=true; normalPostAmbiguo=false; tentativasEnvio=0; intervaloReenvio=INTERVALO_REENVIO_TELEGRAM_MS;
    ultimoReenvio=millis()-intervaloReenvio;
  }
  // Alerte antes de diagnosticos. HTTP 429 respeitado por ambos os canais.
  bool &tem = possuiAlerta ? possuiAlerta : possuiPendente;
  MsgRede &msg = possuiAlerta ? alertaPendente : pendente;
  uint8_t &tent = possuiAlerta ? tentativasAlerta : tentativasEnvio;
  uint32_t &ultimo = possuiAlerta ? ultimoAlerta : ultimoReenvio;
  uint32_t &intervalo = possuiAlerta ? intervaloAlerta : intervaloReenvio;
  bool &postAmbiguo=possuiAlerta ? alertaPostAmbiguo : normalPostAmbiguo;
  if (tem && snapshotObsoleto(msg)) {
    reabrirComplementoDescartado(msg, postAmbiguo);
    __atomic_add_fetch(&relatoriosObsoletosDescartados,1U,__ATOMIC_RELAXED);
    tem=false;
  }
  if (tem && (!limite429Ativo || (uint32_t)(millis()-ultimo429)>=INTERVALO_REENVIO_429_MS) && (uint32_t)(millis()-ultimo)>=intervalo) {
    ultimo=millis(); int httpEnvio=-1;
    const bool wifiAntes = (WiFi.status() == WL_CONNECTED);
    if (enviarTelegramHTTPS(msg,&httpEnvio)) {
      if (possuiAlerta) __atomic_add_fetch(&alertasEntregues,1U,__ATOMIC_RELAXED);
      confirmarComplementoEnviado(msg);
      tem=false;
    } else {
      ++tent;
      if (wifiAntes && httpEnvio!=429 && httpEnvio!=400 && httpEnvio!=401 && httpEnvio!=403 && httpEnvio!=404) postAmbiguo=true;
      const bool permanente=httpEnvio==400 || httpEnvio==401 || httpEnvio==403 || httpEnvio==404;
      if (httpEnvio==429) { limite429Ativo=true; ultimo429=millis(); }
      intervalo=httpEnvio==429 ? INTERVALO_REENVIO_429_MS : INTERVALO_REENVIO_TELEGRAM_MS;
      if (permanente || tent>=MAX_TENTATIVAS_TELEGRAM) {
        if (msg.snapshot) __atomic_add_fetch(&relatoriosPerdidos,1U,__ATOMIC_RELAXED);
        if (possuiAlerta) __atomic_add_fetch(&alertasPerdidos,1U,__ATOMIC_RELAXED);
        notificarComplementoDescartadoFalha(msg, permanente);
        Serial.printf("[TELEGRAM] Mensagem descartada: HTTP=%d, tentativas=%u\n",httpEnvio,(unsigned)tent);
        tem=false;
      }
    }
  }
  if (limite429Ativo && (uint32_t)(millis()-ultimo429)>=INTERVALO_REENVIO_429_MS) limite429Ativo=false;
}

// Retorna true somente ao observar backlog vazio. Durante drenagem, apenas
// ordens de parada e CHEIO autenticadas sao executadas.
// Exclusivo Core 0. Parada/CHEIO ja aplicados antes de chamar flash.
bool persistirIdRede() {
  if (telegramId==ultimoIdPersistido) return true;
  if (prefs.putLong("lastTG",telegramId)!=sizeof(long)) return false;
  ultimoIdPersistido=telegramId;
  return true;
}
bool processarUpdateRede(const String &j, bool drenando) {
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
            // Permissoes OP3: integrantes do grupo principal podem usar /ligar,
            // /desligar, /status, /auto e /automatico. Comandos administrativos
            // (OTA, diagnostico, /manual, timer, /rearmar, /lora, /nivel) exigem dono.
            String comandoNormalizado = c;
            int a = comandoNormalizado.indexOf('@');
            if (a > 0) {
              int e = comandoNormalizado.indexOf(' ', a);
              comandoNormalizado.remove(a, (e < 0) ? comandoNormalizado.length()-a : e-a);
            }
            comandoNormalizado.toLowerCase();
            comandoNormalizado.trim();
            const bool noGrupo = chat == TG_GRUPO;
            const bool eComandoLeitura = comandoNormalizado == "/status";
            const bool eParada = comandoNormalizado == "/desligar";
            const bool eLigar = comandoNormalizado == "/ligar";
            const bool eAuto = comandoNormalizado == "/auto" || comandoNormalizado == "/automatico";
            const bool eDono = remetente == TG_PRIVADO;
            const bool permitidoGrupo = noGrupo && (eComandoLeitura || eParada || eLigar || eAuto);
            if (!eDono && !permitidoGrupo) {
              if (noGrupo && !drenando) {
                static uint32_t ultimoAvisoPermissaoMs = 0;
                static bool avisoPermissaoFeito = false;
                if (!avisoPermissaoFeito || (uint32_t)(millis() - ultimoAvisoPermissaoMs) >= 10000UL) {
                  avisoPermissaoFeito = true;
                  ultimoAvisoPermissaoMs = millis();
                  enfileirar(TG_GRUPO,
                    "Comando restrito ao administrador. No grupo, qualquer integrante pode usar /ligar, /desligar, /status e /automatico.");
                }
              }
              return false;
            }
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
                                        comandoNormalizado == "/rearmar" || comandoNormalizado == "/lora" ||
                                        comandoNormalizado == "/limpar_trava_radio" ||
                                        comandoNormalizado == "/confirmar_limpar_radio";
            const uint32_t recebidoRedeMs=millis();
            // Parada intencional (/desligar): prioridade imediata, desarma AUTO e persiste PARADA_INT.
            if (eParada) { solicitarParadaRede(chat == TG_PRIVADO); if (!persistirIdRede()) Serial.println("[NVS] lastTG parada nao persistido"); return false; }
            // C1: parada auxiliar por CHEIO (/parar_cheio, Python/dono): prioridade imediata,
            // preserva AUTO continuo e NAO inventa medicao recente de nivel.
            if (eDono && comandoNormalizado == "/parar_cheio") {
              solicitarParadaCheioRede(chat == TG_PRIVADO);
              if (!persistirIdRede()) Serial.println("[NVS] lastTG parar_cheio nao persistido");
              return false;
            }
            const bool eNivel = comandoNormalizado.startsWith("/nivel ") || comandoNormalizado.startsWith("/caixa ");
            String valorNivel = eNivel ? comandoNormalizado.substring(comandoNormalizado.indexOf(' ')+1) : String("");
            valorNivel.trim();
            if (eDono && eNivel && (valorNivel=="cheio" || valorNivel=="cheia")) {
              ComandoRede cheio={};
              chat.toCharArray(cheio.chat,sizeof(cheio.chat));
              c.toCharArray(cheio.texto,sizeof(cheio.texto));
              cheio.recebidoMs=recebidoRedeMs; cheio.dataTelegram=dataTelegram;
              solicitarCheioRede(cheio); if (!persistirIdRede()) Serial.println("[NVS] lastTG CHEIO nao persistido"); return false;
            }
            if (drenando) return false;
            if (comandoCritico) {
              // Evita executar uma partida/OTA antiga apos um reboot.
              // A chave lastTG NAO e escrita para atualizacoes de nivel.
              if (!persistirIdRede()) {
                enfileirar(TG_PRIVADO,"Comando critico negado: falha ao persistir lastTG."); return false;
              }
            }
            ComandoRede cmd = {};
            chat.toCharArray(cmd.chat, sizeof(cmd.chat));
            c.toCharArray(cmd.texto, sizeof(cmd.texto));
            cmd.recebidoMs = recebidoRedeMs;
            cmd.dataTelegram = dataTelegram;
            cmd.geracaoParada=geracaoParadaRede;
            cmd.ehDono = eDono;
            if (!filaComandos || xQueueSend(filaComandos,&cmd,0)!=pdTRUE) {
              __atomic_add_fetch(&comandosDescartados,1U,__ATOMIC_RELAXED);
              enfileirar(chat.c_str(),"Fila de comandos cheia; comando descartado. Envie novamente.");
            }
          }
        }
      }
  return j.indexOf("\"ok\":true")>=0 && j.indexOf("\"result\":[]")>=0;
}

// Uma iteracao real de drenagem; falha WAN nao equivale a lote de backlog.
// Teto por tempo observado, nao garantia de latencia de transporte.
bool processarDrenagemRede(const String &j, uint32_t inicio, uint32_t &lotes, uint32_t &esperaMs) {
  const long antes=telegramId;
  if (processarUpdateRede(j,true)) {
    if (!persistirIdRede()) Serial.println("[NVS] lastTG drenagem nao persistido");
    esperaMs=75; return true;
  }
  const bool loteReal=j.indexOf("\"ok\":true")>=0 && telegramId>antes;
  if (loteReal && lotes<UINT32_MAX) ++lotes;
  esperaMs=loteReal ? 75UL : 2000UL;
  if (lotes>=12 || (uint32_t)(millis()-inicio)>=30000UL) {
    portENTER_CRITICAL(&motorMux);
    const bool ativo=motorLigado || partidaEmAndamento;
    portEXIT_CRITICAL(&motorMux);
    if (ativo) solicitarParadaRede(false,true);
  }
  return false;
}

void invalidarComandosRede() {
  portENTER_CRITICAL(&motorMux);
  ++geracaoParadaRede;
  portEXIT_CRITICAL(&motorMux);
}
void tarefaRede(void *arg) {
  bool sincronizado=false;
  uint32_t ultimaConsulta=0, ultimaConexao=0, drenagemInicio=millis(), drenagemLotes=0;
  bool tinhaConexao=false;
  for (;;) {
    if (WiFi.status() != WL_CONNECTED) {
      if ((uint32_t)(millis()-ultimaConexao) > 15000UL) {
        ultimaConexao = millis();
        WiFi.reconnect();
      }
      if (sincronizado) invalidarComandosRede();
      tinhaConexao = false;
      sincronizado = false;
      telegramSincronizado = false;
      __atomic_store_n(&redeBootConfirmada,0U,__ATOMIC_RELEASE);
      vTaskDelay(pdMS_TO_TICKS(300));
      continue;
    }
    if (!tinhaConexao) {
      tinhaConexao = true; ultimaConsulta = millis(); drenagemInicio=millis(); drenagemLotes=0;
      configTime(0, 0, "pool.ntp.org", "time.google.com"); // assincrono, UTC
    }
    if (!sincronizado) {
      // Sem offset negativo: drenar um update por vez, inclusive no boot.
      // Em backlog longo, parar o ciclo sem esperar o final da drenagem.
      String j = consultarUpdates(telegramId+1);
      uint32_t esperaMs=75;
      sincronizado=processarDrenagemRede(j,drenagemInicio,drenagemLotes,esperaMs);
      telegramSincronizado=sincronizado;
      if (sincronizado && persistirIdRede()) __atomic_store_n(&redeBootConfirmada,1U,__ATOMIC_RELEASE);
      if (!sincronizado) {
        despacharSaidaRede();
        vTaskDelay(pdMS_TO_TICKS(esperaMs));
        continue;
      }
    }
    if (otaGithubSolicitada) otaGitHubNaRede();
    if (sincronizado && (uint32_t)(millis()-ultimaConsulta) >= 1500UL) {
      ultimaConsulta = millis();
      String j = consultarUpdates(telegramId+1);
      if (j.indexOf("\"ok\":true")<0) { __atomic_store_n(&redeBootConfirmada,0U,__ATOMIC_RELEASE); invalidarComandosRede(); sincronizado=false; telegramSincronizado=false; drenagemInicio=millis(); drenagemLotes=0; }
      else { processarUpdateRede(j,false); if(!__atomic_load_n(&redeBootConfirmada,__ATOMIC_ACQUIRE) && persistirIdRede()) __atomic_store_n(&redeBootConfirmada,1U,__ATOMIC_RELEASE); }
    }
    despacharSaidaRede();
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
  iniciarProtecaoBancada();
  Serial.begin(115200);
  motivoBoot = descreverMotivoBoot();
  Serial.println("[BOOT] V51.27-R4-OP3-REMOTO-REC3 OPERACIONAL. Boot OFF; verificacao de software pendente.");
  Serial.println("[BOOT] Estado inicial: " + String(origemEstadoBoot) + " | boot sem espera fixa");
  Serial.println("[BOOT] Motivo: " + motivoBoot);
  ultimoLoopMs = millis();
  prefs.begin("bomba51rx", false);  // mesma chave Telegram da V51.07
  telegramId = prefs.getLong("lastTG", 0); ultimoIdPersistido=telegramId;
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
  filaAlertas = xQueueCreate(8, sizeof(MsgRede));
  if (!filaSaida || !filaComandos || !filaAlertas) { falhaFatalSetup=true; travaSeguranca=true; desligarSaidas(); }

  // Carregar NVS antes de qualquer Wi-Fi / Telegram.
  const bool credenciaisValidas = carregarCredenciaisNVS();
  credenciaisBootOk=credenciaisValidas;
  if (!credenciaisValidas) {
    falhaFatalSetup = true;
    travaSeguranca = true;
    desligarSaidas();
    Serial.println("[FATAL] Credenciais NVS ausentes. Motor BLOQUEADO.");
  }
  // Radio inicializado ANTES da rede; suas recuperacoes sao limitadas.
  iniciarRadioVerificado(false);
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

// Decisao pura compartilhada com harness: timeout nao libera motor.
bool bootSoftwarePodeConfirmar(bool cred, bool fatal, bool nvs, bool wifi, bool tg, bool otaAtiva) {
  return cred && !fatal && nvs && wifi && tg && !otaAtiva;
}
// Somente loop; nunca altera particao anterior nem reinicia em timeout.
// O bootloader pode fazer rollback autonomo se ja suportar esse recurso.
void supervisionarBootOTA() {
  if (perfilProntoSoftware) return;
  const uint64_t agora=agoraMonoMs();
  if (agora<proximaVerificacaoBoot) return;
  proximaVerificacaoBoot=agora+5000ULL;
  if (agora>=300000ULL && !avisoBootAtrasado) {
    avisoBootAtrasado=true;
    Serial.println("[BOOT] 5 min sem confirmacao completa; motor permanece bloqueado, rede continua.");
  }
  if (!bootSoftwarePodeConfirmar(credenciaisBootOk,falhaFatalSetup,protNvsOk,
       WiFi.status()==WL_CONNECTED,__atomic_load_n(&redeBootConfirmada,__ATOMIC_ACQUIRE)!=0,
       otaOuFatalBloqueiaPartida())) return;
  const esp_partition_t *p=esp_ota_get_running_partition();
  if (!p) return;
  esp_ota_img_states_t st=ESP_OTA_IMG_UNDEFINED;
  const esp_err_t err=esp_ota_get_state_partition(p,&st);
  erroEstadoImagem=(int)err; estadoImagemBoot=err==ESP_OK ? (int)st : -1;
  if (err==ESP_OK && st==ESP_OTA_IMG_PENDING_VERIFY) {
    const esp_err_t ok=esp_ota_mark_app_valid_cancel_rollback();
    erroConfirmacaoImagem=(int)ok;
    if(ok!=ESP_OK) return;
    if(esp_ota_get_state_partition(p,&st)!=ESP_OK || st!=ESP_OTA_IMG_VALID) return;
    estadoImagemBoot=(int)st;
  } else if (err==ESP_OK) {
    // NEW pode permanecer em bootloader sem rollback; confirma somente software.
    if (st!=ESP_OTA_IMG_VALID && st!=ESP_OTA_IMG_UNDEFINED && st!=ESP_OTA_IMG_NEW) return;
  } else if (err!=ESP_ERR_NOT_FOUND && err!=ESP_ERR_NOT_SUPPORTED) return;
  // Consulta potencialmente custosa somente em boot OFF, nunca no diagnostico sob carga.
  slotAlternativoBootavel=esp_ota_check_rollback_is_possible();
  // Sem estado disponivel, confirma apenas software; nao afirmar rollback.
  // Boot sem temporizacao fixa; intervalos e travas de partida independentes.
  portENTER_CRITICAL(&motorMux);
  perfilProntoSoftware=true;
  portEXIT_CRITICAL(&motorMux);
  enfileirarAlerta(TG_PRIVADO,"BOOT: comunicacao e verificacao de software concluidas. Estado: " + String(origemEstadoBoot) +
    " (sem espera fixa de boot; protecoes de partida independentes)." + " Consulte /diagnostico.");
}

void loop() {
  ultimoLoopMs = millis();
  if (WiFi.status() == WL_CONNECTED) ultimoWifiOkMs = millis();
  supervisionarBootOTA();
  processarCheioRede();
  supervisionar();
  if (bloqueioOTA && travaSeguranca && !otaEmCurso && !otaGithubSolicitada && !otaArduinoEmCurso && autoModoNvs != AUTO_NVS_FALHA_GRAVE) {
    portENTER_CRITICAL(&motorMux);
    agendarAutoNvsSobLock(AUTO_NVS_FALHA_GRAVE);
    portEXIT_CRITICAL(&motorMux);
  }
  sincronizarAutoNVS(false);
  certificarIntervalos();
  lerRadio();
  supervisionarTransicaoPendente();
  supervisionarComplemento();
  supervisionarVazioTravado();
  supervisionarRadio();
  manutencaoRadioSerial();

  // V51.13: evitar criar String em cada passagem do loop (2 ms).
  // Consultar estado de IP/Telegram somente enquanto houver avisos pendentes.
  // Primeiro envia boot privado, depois online no grupo; primeiro pacote no privado
  // e atualizacao do nivel da caixa no grupo caso o SISTEMA ONLINE tenha saido sem nivel.
  if (!bootPrivadoEnfileirado || !bootGrupoEnfileirado || primeiroPacoteAvisoPendente || primeiroPacoteGrupoPendente) {
    const bool redePronta = WiFi.status() == WL_CONNECTED &&
                            WiFi.localIP() != IPAddress(0, 0, 0, 0) &&
                            telegramSincronizado;
    if (redePronta && !bootPrivadoEnfileirado) {
      uint32_t seq=0;
      String texto=relatorioFormatado("SISTEMA ONLINE - V51.27-R4-OP3-REMOTO-REC3",true,&seq);
      bootPrivadoEnfileirado=enfileirarSnapshot(TG_PRIVADO,texto,seq,false);
    }
    if (redePronta && bootPrivadoEnfileirado && !bootGrupoEnfileirado) {
      uint32_t seq=0; bool semNivelBoot=false;
      String texto=relatorioFormatado("SISTEMA ONLINE",false,&seq,&semNivelBoot);
      portENTER_CRITICAL(&motorMux);
      bootGrupoSemNivel=semNivelBoot;
      portEXIT_CRITICAL(&motorMux);
      bootGrupoEnfileirado=enfileirarSnapshot(TG_GRUPO,texto,seq,false,0,0,COMP_BOOT_ONLINE);
      if (!bootGrupoEnfileirado) {
        portENTER_CRITICAL(&motorMux);
        bootGrupoSemNivel=true;
        portEXIT_CRITICAL(&motorMux);
      }
    }
    if (redePronta && bootPrivadoEnfileirado && primeiroPacoteAvisoPendente) {
      if (enfileirar(TG_PRIVADO, primeiroPacoteTexto))
        primeiroPacoteAvisoPendente = false;
    }
    if (redePronta && bootGrupoEnfileirado && primeiroPacoteGrupoPendente) {
      portENTER_CRITICAL(&motorMux);
      const uint64_t agoraBoot=agoraMonoMs();
      if (agoraBoot > PRAZO_BOOT_NIVEL_GRUPO_MS) primeiroPacoteGrupoPendente = false;
      const bool prontoBootNivel = primeiroPacoteGrupoPendente && !primeiroPacoteGrupoEmVoo &&
                                   !primeiroPacoteGrupoEntregue && bootGrupoSemNivel &&
                                   nivelAtual(nullptr, nullptr) != NIVEL_INDEFINIDO;
      portEXIT_CRITICAL(&motorMux);
      if (prontoBootNivel && filaSaida && uxQueueSpacesAvailable(filaSaida) &&
          (!tentouPrimeiroGrupo || (uint32_t)(millis() - ultimaTentativaPrimeiroGrupoMs) >= 3000UL)) {
        tentouPrimeiroGrupo = true;
        ultimaTentativaPrimeiroGrupoMs = millis();
        uint32_t seq=0, gen=0; bool semNivel=false; uint64_t vence=0;
        // Usa o estado e seq atuais (inclusive se um ciclo ja iniciou antes do envio).
        String texto=relatorioFormatado("NIVEL DA CAIXA ATUALIZADO",false,&seq,&semNivel,&vence,&gen);
        if (!semNivel && vence) {
          portENTER_CRITICAL(&motorMux);
          const bool enviarBoot = primeiroPacoteGrupoPendente && !primeiroPacoteGrupoEmVoo &&
                                  !primeiroPacoteGrupoEntregue && bootGrupoSemNivel;
          if (enviarBoot) {
            primeiroPacoteGrupoPendente = false;
            primeiroPacoteGrupoEmVoo = true;
          }
          portEXIT_CRITICAL(&motorMux);
          if (enviarBoot && !enfileirarSnapshot(TG_GRUPO,texto,seq,false,vence,gen,COMP_BOOT_NIVEL)) {
            portENTER_CRITICAL(&motorMux);
            primeiroPacoteGrupoEmVoo = false;
            if (!primeiroPacoteGrupoEntregue) primeiroPacoteGrupoPendente = true;
            portEXIT_CRITICAL(&motorMux);
          }
        }
      }
    }
  }
  if (WiFi.status() == WL_CONNECTED && !otaArduinoPronto) {
    ArduinoOTA.setHostname("BOMBA-ESP32");
    ArduinoOTA.onStart([]() {
      portENTER_CRITICAL(&motorMux);
      autoLoRaArmado = false;
      bloqueioOTA = true;
      travaSeguranca = true;
      otaArduinoEmCurso = true;
      portEXIT_CRITICAL(&motorMux);
      desligarSaidas();
      if (!tripAssincrono) ultimaRazao = "ARDUINO OTA";
    });
    ArduinoOTA.onError([](ota_error_t error) {
      // Continuar TRAVADA mesmo apos erro de OTA e registrar falha grave na NVS.
      portENTER_CRITICAL(&motorMux);
      otaArduinoEmCurso = false;
      agendarAutoNvsSobLock(AUTO_NVS_FALHA_GRAVE);
      portEXIT_CRITICAL(&motorMux);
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
    processarCheioRede();
    tratarComando(cmd);
    ++n;
  }
  if (confirmacaoOTA &&
      (uint32_t)(millis()-confirmacaoOTAInicio) > PRAZO_CONFIRMA_OTA_MS)
    confirmacaoOTA = false;
  if (confirmacaoLimparRadio &&
      (uint32_t)(millis()-confirmacaoLimparRadioInicio) > PRAZO_CONFIRMA_OTA_MS)
    confirmacaoLimparRadio = false;
  delay(2);
}
