#pragma once
#ifndef BOMBA_FIRMWARE_PATH
#define BOMBA_FIRMWARE_PATH "../Bomba/Bomba.ino"
#endif

#include BOMBA_FIRMWARE_PATH
#include <iostream>

static int g_pass = 0, g_fail = 0;

static void check(bool cond, const char* name) {
  if (cond) {
    ++g_pass;
    std::cout << "[PASS] " << name << "\n";
  } else {
    ++g_fail;
    std::cerr << "[FAIL] " << name << "\n";
  }
}

static void resetEnv(esp_reset_reason_t rst, bool clearNvs = false) {
  if (clearNvs) {
    g_nvs_u32.clear(); g_nvs_u8.clear(); g_nvs_long.clear(); g_nvs_str.clear();
  }
  g_nvs_fail_prot = false;
  g_nvs_fail_keys.clear();
  g_nvs_str["bombaCred"]["ssid"] = "Starlink";
  g_nvs_str["bombaCred"]["pass"] = "Senha123";
  g_nvs_str["bombaCred"]["token"] = "123456:ABC";
  g_reset_reason = rst;
  g_millis = 100000;
  g_esp_timer_us = 100000000LL;
  g_utc = 1765000000LL;
  g_wifi_status = WL_CONNECTED;
  g_lora_begin_ok = true;
  g_lora_rx.clear();
  g_gpio.clear();
  g_gpio_log.clear();

  motorLigado = false; sequenciaDesligamento = false; travaSeguranca = false;
  falhaFatalSetup = false; bloqueioOTA = false; tripAssincrono = false; motivoTrip = 0;
  inicioMotorMs = 0; ultimoLoopMs = g_millis; ultimoWifiOkMs = g_millis;
  ultimoNivelAtualizadoMs = 0; timerEscolhidoMs = TIMER_MAXIMO_PERMITIDO_MS;
  otaGithubSolicitada = false; otaEmCurso = false; otaArduinoEmCurso = false;
  confirmacaoOTA = false;
  radioPronto = false; falhaRadioCorte = false; falhaRadioAtiva = false; falhaRadioFoiEmCiclo = false;
  radioExigePacote = false; radioAguardaRx = false; estadoRadio = RAD_OK; causaRadio = SAUDE_OK;
  confirmacoesRadio = 0; recFalhaRadio = 0; recTotalRadio = 0; etapaFalhaRadio = 0; etapaSilencioRadio = 0;
  episodiosRadio = 0; recValidadaRadio = 0; alertaCotaSilencio = false; alertaFalhaPersistente = false;
  tentouAlertaPersistente = false; recManualRadio = 0; glitchesSpiRefutados = 0;
  pacotesLoRaValidos = 0; pacotesLoRaInvalidos = 0; totalVaziosConsecutivos = 0; ultimoVazioAutoMs = 0;
  geracaoPrimeiroVazio = 0;
  autoLoRaArmado = false; modoManual = false; cicloSobreporCheio = false; inicioModoManualMs = 0;
  timerCicloMinutos = 35; tripTimerMinutos = 0; tripTimerComCheioValido = false; tripTimerEmManual = false;
  alertaTimerGrupoPendente = false; alertaTimerGrupoTexto = ""; ultimaTentativaAlertaTimerMs = 0;
  nivelLoRa = {}; nivelPython = {}; nivelCaixa = NIVEL_INDEFINIDO; ultimoPacoteLoRaMs = 0; ultimoPacoteLoRaMonoMs = 0;
  perfilProntoSoftware = false; credenciaisBootOk = false; redeBootConfirmada = 0; proximaVerificacaoBoot = 0;
  cortesRadioCarga = 0; reservasDuraveis = 0; abortadasProt = 0; partidasProt = 0; qtdJanela = 0;
  partidaEmAndamento = false; seqEstadoMotor = 0; geracaoParadaRede = 0; telegramId = 0; ultimoIdPersistido = 0;
  cheioRemotoPendente = false; confirmaParadaPrivado = false; confirmaParadaGrupo = false; confirmaParadaCheioPrivado = false;
  aguardaNivelPosParada = false; avisoVazioTravadoEnfileirado = false;
  errosAutoNvs = 0; tentouAutoNvs = false; alertaAutoNvsEnviado = false; ultimoAlvoAlertaNvs = 255;

  setup();
  ultimoWifiOkMs = g_millis;
  redeBootConfirmada = 1;
  supervisionarBootOTA();
}

static void avancar(uint32_t ms) {
  g_millis += ms;
  g_esp_timer_us += (int64_t)ms * 1000LL;
  g_utc += (time_t)(ms / 1000UL);
  ultimoLoopMs = g_millis;
  ultimoWifiOkMs = g_millis;
}

static std::string mkUpdate(long id, const char* chat, const char* from, const char* text, uint32_t dt) {
  char b[512];
  snprintf(b, sizeof(b),
    "{\"ok\":true,\"result\":[{\"update_id\":%ld,\"message\":{\"chat\":{\"id\":%s},\"from\":{\"id\":%s},\"date\":%u,\"text\":\"%s\"}}]}",
    id, chat, from, dt, text);
  return std::string(b);
}

static void drenarFilaComandos() {
  ComandoRede cmd;
  while (xQueueReceive(filaComandos, &cmd, 0) == pdTRUE) {
    processarCheioRede();
    tratarComando(cmd);
  }
  sincronizarAutoNVS(false);
}

static std::vector<MsgRede> lerMensagens(QueueHandle_t q) {
  std::vector<MsgRede> out;
  MsgRede m;
  while (xQueueReceive(q, &m, 0) == pdTRUE) out.push_back(m);
  return out;
}
