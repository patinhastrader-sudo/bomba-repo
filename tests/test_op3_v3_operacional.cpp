// Suite 3 — Requisitos operacionais finais da OP3-v3 (38 assercoes).
// Cobre: /ligar voluntario no AUTO (VAZIA/MEIO), isolamento total de cicloSobreporCheio,
// alerta prioritario contextual em TIMER MAXIMO (sem CHEIO, em MANUAL com CHEIO, e retry
// sob saturacao de filaAlertas), protecao pos-timer e persistencia de parada intencional.
#include "test_common.hpp"

int main() {
  std::cout << "=== SUITE 3: OP3-v3 REQUISITOS OPERACIONAIS FINAIS (REQ 1-8) ===\n";

  // =========================================================================
  // REQ 1, 2, 3: Familiar /ligar no AUTOMATICO (MEIO ou VAZIO) antecipa ciclo
  // =========================================================================
  resetEnv(ESP_RST_SW, true);
  avancar(35000);
  processarUpdateRede(String(mkUpdate(1, TG_GRUPO, "999999", "/auto", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(autoLoRaArmado == true && !modoManual, "REQ1-1: AUTO armado");

  g_lora_rx = "MEIO"; lerRadio();
  processarUpdateRede(String(mkUpdate(2, TG_GRUPO, "999999", "/ligar", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(motorLigado == true, "REQ1-2: familiar liga bomba no AUTO com caixa PELA METADE");
  check(modoManual == false && cicloSobreporCheio == false, "REQ2-1: /ligar no AUTO NAO muda para MANUAL nem ativa excecao CHEIO");
  check(autoLoRaArmado == true && g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_ARMADO, "REQ2-2: /ligar no AUTO NAO desarma autorizacao automatica");

  avancar(45000);
  g_lora_rx = "CHEIO"; lerRadio();
  sincronizarAutoNVS(false);
  check(!motorLigado && autoLoRaArmado == true && g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_ARMADO,
        "REQ3-1: LORA CHEIO desliga normalmente e permanece em AUTO continuo");
  check(g_nvs_u8["bombaProt"]["cicloAtivo"] == 0, "REQ3-2: cicloAtivo limpo apos CHEIO");

  avancar(1300000);
  processarUpdateRede(String(mkUpdate(3, TG_GRUPO, "999999", "/desligar", (uint32_t)g_utc)), false);
  processarCortes();
  g_lora_rx = "VAZIO"; lerRadio();
  processarUpdateRede(String(mkUpdate(4, TG_GRUPO, "999999", "/ligar", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(motorLigado == true && !modoManual && !autoLoRaArmado && !cicloSobreporCheio,
        "REQ1/2-3: familiar liga em AUTO DESARMADO com caixa VAZIA sem virar MANUAL nem armar AUTO");
  avancar(30000);
  g_lora_rx = "CHEIO"; lerRadio();
  check(!motorLigado && !autoLoRaArmado, "REQ3-3: CHEIO desliga mantendo AUTO DESARMADO");

  // =========================================================================
  // REQ 4 & 5: Modo MANUAL para caixa CHEIA (dono) e isolamento contra familiar
  // =========================================================================
  resetEnv(ESP_RST_SW, true);
  avancar(35000);
  g_lora_rx = "MEIO"; lerRadio();
  processarUpdateRede(String(mkUpdate(10, TG_PRIVADO, TG_PRIVADO, "/manual", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(modoManual == true, "REQ5-1: dono ativou /manual com caixa MEIO");

  lerMensagens(filaSaida);
  processarUpdateRede(String(mkUpdate(11, TG_GRUPO, "999999", "/ligar", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(!motorLigado && !cicloSobreporCheio, "REQ5-2: familiar BLOQUEADO de ligar durante /manual ativo mesmo com caixa MEIO");
  auto norm = lerMensagens(filaSaida);
  bool achouMsgManual = false;
  for (auto &m : norm) if (String(m.texto).indexOf("Modo MANUAL ativo pelo administrador") >= 0) achouMsgManual = true;
  check(achouMsgManual, "REQ5-3: mensagem clara explicando que partida normal exige AUTOMATICO");

  g_lora_rx = "CHEIO"; lerRadio();
  processarUpdateRede(String(mkUpdate(12, TG_PRIVADO, TG_PRIVADO, "/ligar", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(motorLigado && modoManual && cicloSobreporCheio, "REQ4-1: dono liga em /manual com caixa CHEIA e cicloSobreporCheio=true");
  avancar(10000);
  g_lora_rx = "CHEIO"; lerRadio();
  check(motorLigado, "REQ4-2: LORA CHEIO ignorado durante ciclo MANUAL do dono");
  processarUpdateRede(String(mkUpdate(13, TG_PRIVADO, TG_PRIVADO, "/parar_cheio", (uint32_t)g_utc)), false);
  processarCortes();
  check(motorLigado, "REQ4-3: /parar_cheio ignorado durante ciclo MANUAL do dono");

  cicloSobreporCheio = false;
  g_lora_rx = "CHEIO"; lerRadio();
  check(!motorLigado, "REQ5-4: defesa em profundidade — sem cicloSobreporCheio, CHEIO corta imediatamente");

  // =========================================================================
  // REQ 6 & 7: Alerta prioritario ao grupo em TIMER MAXIMO + protecao pos-timer
  // =========================================================================
  resetEnv(ESP_RST_SW, true);
  avancar(35000);
  for (int k = 0; k < 3; ++k) {
    processarUpdateRede(String(mkUpdate(20 + k, TG_PRIVADO, TG_PRIVADO, "-5", (uint32_t)g_utc)), false);
    drenarFilaComandos();
  }
  check(timerEscolhidoMs == 20UL * 60000UL, "REQ6A-1: timer ajustado para 20 min");
  processarUpdateRede(String(mkUpdate(25, TG_GRUPO, "999999", "/auto", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  g_lora_rx = "MEIO"; lerRadio();
  processarUpdateRede(String(mkUpdate(26, TG_GRUPO, "999999", "/ligar", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(motorLigado && timerCicloMinutos == 20, "REQ6A-2: ciclo iniciado com 20 min registrados");

  lerMensagens(filaAlertas);
  avancar(20UL * 60000UL);
  portENTER_CRITICAL(&motorMux);
  avaliarCorteSobLock(millis(), false);
  portEXIT_CRITICAL(&motorMux);
  check(!motorLigado && g_gpio[PIN_LIGAR] == HIGH && g_gpio[PIN_FREIO] == LOW, "REQ6A-3: corte fisico imediato por TIMER MAXIMO");
  processarCortes();
  auto alerts = lerMensagens(filaAlertas);
  const String esperado6A =
    "⚠️ BOMBA DESLIGADA VIA TEMPO DE SEGURANÇA (20 MINUTOS)\n"
    "ANTES DE RELIGAR NOVAMENTE, VERIFIQUE SE NÃO HÁ CANOS ESTOURADOS, POIS A BOIA DE CIMA NÃO ENVIOU SINAL DE CAIXA CHEIA.";
  bool achouExato6A = false;
  for (auto &m : alerts) {
    if (strcmp(m.chat, TG_GRUPO) == 0 && String(m.texto) == esperado6A) achouExato6A = true;
  }
  check(achouExato6A, "REQ6A-4: alerta prioritario EXATO enviado ao grupo com (20 MINUTOS)");

  check(travaSeguranca == true && autoLoRaArmado == false, "REQ7-1: trava ativada e AUTO desarmado apos TIMER MAXIMO");
  check(g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_FALHA_GRAVE, "REQ7-2: FALHA_GRAVE persistida na NVS");
  avancar(1300000);
  g_lora_rx = "VAZIO"; lerRadio(); avancar(9000); g_lora_rx = "VAZIO"; lerRadio();
  check(!motorLigado, "REQ7-3: novos pacotes VAZIO nao religam bomba apos TIMER MAXIMO");
  resetEnv(ESP_RST_POWERON, false);
  check(travaSeguranca == true && autoLoRaArmado == false, "REQ7-4: reboot nao libera trava do TIMER MAXIMO");

  // 6B: Timer 10 min em MANUAL com CHEIO valido -> nao acusa boia
  resetEnv(ESP_RST_SW, true);
  avancar(35000);
  for (int k = 0; k < 5; ++k) {
    processarUpdateRede(String(mkUpdate(40 + k, TG_PRIVADO, TG_PRIVADO, "-5", (uint32_t)g_utc)), false);
    drenarFilaComandos();
  }
  check(timerEscolhidoMs == 10UL * 60000UL, "REQ6B-1: timer ajustado para 10 min");
  g_lora_rx = "CHEIO"; lerRadio();
  processarUpdateRede(String(mkUpdate(46, TG_PRIVADO, TG_PRIVADO, "/manual", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  processarUpdateRede(String(mkUpdate(47, TG_PRIVADO, TG_PRIVADO, "/ligar", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(motorLigado && modoManual && cicloSobreporCheio && timerCicloMinutos == 10, "REQ6B-2: ciclo MANUAL iniciado com timer 10 min e CHEIO");

  avancar(9UL * 60000UL + 30000UL);
  g_lora_rx = "CHEIO"; lerRadio();
  lerMensagens(filaAlertas);
  avancar(30000UL);
  processarCortes();
  alerts = lerMensagens(filaAlertas);
  bool achouCtxManual = false, acusouBoiaIncorretamente = false;
  for (auto &m : alerts) {
    String txt(m.texto);
    if (strcmp(m.chat, TG_GRUPO) == 0 && txt.indexOf("TEMPO DE SEGURANÇA (10 MINUTOS)") >= 0) {
      if (txt.indexOf("USO MANUAL COM SINAL VÁLIDO DE CAIXA CHEIA") >= 0) achouCtxManual = true;
      if (txt.indexOf("BOIA DE CIMA NÃO ENVIOU") >= 0) acusouBoiaIncorretamente = true;
    }
  }
  check(achouCtxManual && !acusouBoiaIncorretamente, "REQ6B-3: alerta contextualizado em MANUAL com CHEIO (nao acusa boia)");

  // 6C: Fila de alertas saturada no TIMER MAXIMO -> retry em supervisionarAlertas() apos 3s
  resetEnv(ESP_RST_SW, true);
  avancar(35000);
  g_lora_rx = "MEIO"; lerRadio();
  processarUpdateRede(String(mkUpdate(60, TG_GRUPO, "999999", "/ligar", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(motorLigado, "REQ6C-1: bomba ligada (35 min)");
  lerMensagens(filaAlertas);
  for (int i = 0; i < 8; ++i) enfileirarAlerta(TG_PRIVADO, "OCUPADO");
  avancar(35UL * 60000UL);
  processarCortes();
  check(!motorLigado, "REQ6C-2: corte fisico ocorreu mesmo com filaAlertas cheia");
  check(alertaTimerGrupoPendente == true, "REQ6C-3: alertaTimerGrupoPendente armado sob saturacao");
  lerMensagens(filaAlertas);
  avancar(3100);
  supervisionarAlertas();
  check(alertaTimerGrupoPendente == false, "REQ6C-4: retry entregou alerta pendente na fila prioritaria");
  alerts = lerMensagens(filaAlertas);
  bool achouRetry = false;
  for (auto &m : alerts) {
    if (strcmp(m.chat, TG_GRUPO) == 0 && String(m.texto).indexOf("TEMPO DE SEGURANÇA (35 MINUTOS)") >= 0) achouRetry = true;
  }
  check(achouRetry, "REQ6C-5: mensagem entregue no retry com (35 MINUTOS)");

  // =========================================================================
  // REQ 8: Parada intencional (/desligar) preservada apos reboot + falha NVS
  // =========================================================================
  resetEnv(ESP_RST_SW, true);
  avancar(35000);
  processarUpdateRede(String(mkUpdate(70, TG_GRUPO, "999999", "/auto", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  g_lora_rx = "MEIO"; lerRadio();
  processarUpdateRede(String(mkUpdate(71, TG_GRUPO, "999999", "/ligar", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(motorLigado && autoLoRaArmado, "REQ8-1: bomba ligada em AUTO");
  g_nvs_fail_keys.insert("autoModo");
  lerMensagens(filaAlertas); lerMensagens(filaSaida);
  processarUpdateRede(String(mkUpdate(72, TG_GRUPO, "999999", "/desligar", (uint32_t)g_utc)), false);
  processarCortes();
  check(!motorLigado && !autoLoRaArmado && autoNvsBloqueiaPartida, "REQ8-2: /desligar corta imediato e ativa fail-closed se NVS falhar");
  alerts = lerMensagens(filaAlertas);
  bool achouAlertaNvs = false;
  for (auto &m : alerts) if (String(m.texto).indexOf("ALERTA NVS") >= 0) achouAlertaNvs = true;
  check(achouAlertaNvs, "REQ8-3: ALERTA NVS enviado no privado");
  g_nvs_fail_keys.clear();
  avancar(5100);
  avaliarCorteSobLock(millis(), false);
  check(sincronizarAutoNVS(false) == true, "REQ8-4: retry persiste PARADA_INT e limpa cicloAtivo=0");
  check(g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_PARADA_INT && g_nvs_u8["bombaProt"]["cicloAtivo"] == 0,
        "REQ8-5: PARADA_INT e cicloAtivo=0 confirmados na NVS");
  resetEnv(ESP_RST_POWERON, false);
  check(!autoLoRaArmado && !travaSeguranca && autoModoNvs == AUTO_NVS_PARADA_INT,
        "REQ8-6: reboot preserva parada intencional");

  String d1 = diagnostico();
  String d2 = diagnosticoRadio();
  String d3 = diagnosticoAnticiclagem();
  String r1 = relatorioFormatado("SISTEMA ONLINE - V51.27-R4-OP3", true);
  check(r1.length() < 1024 && d1.length() < 1024 && d2.length() < 1024 && d3.length() < 1024 && esperado6A.length() < 1024,
        "SIZES: todas as mensagens cabem em MsgRede::texto[1024]");

  std::cout << "SUITE 3 RESULTADO: PASS=" << g_pass << " FAIL=" << g_fail << "\n";
  return g_fail == 0 ? 0 : 1;
}
