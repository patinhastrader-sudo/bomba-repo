// Suite 2 — Revisao C1-C4 + Regressoes R1-R5 (62 assercoes), adaptada a OP3-v3 definitiva.
// Adaptacao documentada frente a OP3-v2:
// - C4-6: na OP3-v3, familiar enviando /ligar durante /manual ativo e recusado ja na
//   guarda de modo MANUAL (antes mesmo de checar CHEIO), recebendo a mensagem
//   "Modo MANUAL ativo pelo administrador. Partida normal pelo grupo exige modo AUTOMATICO."
#include "test_common.hpp"

int main() {
  std::cout << "=== SUITE 2: OP3 C1-C4 + REGRESSOES R1-R5 ADAPTADA A OP3-v3 ===\n";

  // =========================================================================
  // C1 — COMPATIBILIDADE COM PYTHON OPERACIONAL (/parar_cheio vs /desligar)
  // =========================================================================
  resetEnv(ESP_RST_SW, true);
  avancar(35000);
  processarUpdateRede(String(mkUpdate(1, TG_GRUPO, "999999", "/auto", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(autoLoRaArmado == true && g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_ARMADO, "C1-1: AUTO armado e persistido");

  g_lora_rx = "VAZIO"; lerRadio();
  avancar(9000);
  g_lora_rx = "VAZIO"; lerRadio();
  check(motorLigado == true && cicloAtivoNvs == 1 && g_nvs_u8["bombaProt"]["cicloAtivo"] == 1, "C1-2: bomba ligada e cicloAtivo=1 na NVS");

  avancar(100000);
  check(!nivelRecente(), "C1-3: nivel LoRa agora antigo (>90s)");

  lerMensagens(filaAlertas); lerMensagens(filaSaida);
  processarUpdateRede(String(mkUpdate(2, TG_PRIVADO, TG_PRIVADO, "/parar_cheio", (uint32_t)g_utc)), true);
  processarCortes();
  avancar(60); avaliarCorteSobLock(millis(), false);
  sincronizarAutoNVS(false);
  check(!motorLigado && !sequenciaDesligamento, "C1-4: /parar_cheio corta bomba imediatamente mesmo em drenagem");
  check(autoLoRaArmado == true && g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_ARMADO, "C1-5: /parar_cheio PRESERVA AUTO continuo e NVS ARMADO");
  check(cicloAtivoNvs == 0 && g_nvs_u8["bombaProt"]["cicloAtivo"] == 0, "C1-6: cicloAtivo limpo apos parada normal");
  check(nivelAtual(nullptr, nullptr) == NIVEL_INDEFINIDO && !nivelPython.valido, "C1-7: /parar_cheio NAO inventa medicao recente");
  check(aguardaNivelPosParada == true, "C1-8: relatorio de parada com nivel antigo arma complemento unico");
  auto alertas = lerMensagens(filaAlertas);
  bool achouAguardando = false;
  for (auto &m : alertas) if (String(m.texto).indexOf("AGUARDANDO ATUALIZACAO") >= 0) achouAguardando = true;
  check(achouAguardando, "C1-9: relatorio imediato de /parar_cheio exibe AGUARDANDO ATUALIZACAO");

  lerMensagens(filaAlertas);
  g_lora_rx = "CHEIO"; lerRadio();
  supervisionarComplemento();
  alertas = lerMensagens(filaAlertas);
  bool achouComp = false;
  for (auto &m : alertas) if (String(m.texto).indexOf("NIVEL DA CAIXA ATUALIZADO") >= 0) achouComp = true;
  check(achouComp, "C1-10: primeiro pacote LoRa valido emite complemento NIVEL DA CAIXA ATUALIZADO");

  lerMensagens(filaSaida);
  processarUpdateRede(String(mkUpdate(3, TG_GRUPO, "999999", "/parar_cheio", (uint32_t)g_utc)), false);
  auto norm = lerMensagens(filaSaida);
  check(norm.size() == 1 && String(norm[0].texto).indexOf("restrito ao administrador") >= 0, "C1-11: /parar_cheio restrito ao administrador");

  avancar(1300000);
  g_lora_rx = "CHEIO"; lerRadio();
  processarUpdateRede(String(mkUpdate(4, TG_PRIVADO, TG_PRIVADO, "/manual", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  processarUpdateRede(String(mkUpdate(5, TG_PRIVADO, TG_PRIVADO, "/ligar", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(motorLigado && modoManual, "C1-12: dono liga em /manual com caixa CHEIA");
  processarUpdateRede(String(mkUpdate(6, TG_PRIVADO, TG_PRIVADO, "/parar_cheio", (uint32_t)g_utc)), false);
  processarCortes();
  check(motorLigado && modoManual, "C1-13: /parar_cheio NAO corta /manual vigente do dono");
  processarUpdateRede(String(mkUpdate(7, TG_PRIVADO, TG_PRIVADO, "/desligar", (uint32_t)g_utc)), false);
  processarCortes();
  avancar(60); avaliarCorteSobLock(millis(), false);
  check(!motorLigado && !modoManual && g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_PARADA_INT, "C1-14: /desligar humano corta /manual e persiste PARADA_INT");

  // =========================================================================
  // C2 — PERSISTENCIA DE autoModo, FALHAS DE ESCRITA E PERDA DE ENERGIA
  // =========================================================================
  resetEnv(ESP_RST_SW, true);
  avancar(35000);
  g_nvs_fail_keys.insert("autoModo");
  lerMensagens(filaSaida); lerMensagens(filaAlertas);
  processarUpdateRede(String(mkUpdate(20, TG_GRUPO, "999999", "/auto", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(autoLoRaArmado == false && autoModoNvs == AUTO_NVS_DESCONHECIDO, "C2-1: falha NVS em /auto reverte autoLoRaArmado");
  norm = lerMensagens(filaSaida);
  bool achouNegadoAuto = false;
  for (auto &m : norm) if (String(m.texto).indexOf("falha ao persistir") >= 0) achouNegadoAuto = true;
  check(achouNegadoAuto, "C2-2: /auto informa falha de persistencia ao chat");
  check(errosAutoNvs >= 1, "C2-3: errosAutoNvs contabilizado");

  g_nvs_fail_keys.clear();
  processarUpdateRede(String(mkUpdate(21, TG_GRUPO, "999999", "/auto", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(autoLoRaArmado == true && g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_ARMADO, "C2-4: /auto persiste apos NVS voltar");

  g_nvs_fail_keys.insert("autoModo");
  lerMensagens(filaAlertas); lerMensagens(filaSaida);
  processarUpdateRede(String(mkUpdate(22, TG_PRIVADO, TG_PRIVADO, "/desligar", (uint32_t)g_utc)), false);
  processarCortes();
  check(!autoLoRaArmado, "C2-5: /desligar desarma RAM imediatamente mesmo com falha NVS");
  check(autoNvsBloqueiaPartida == true && anticiclagemBloqueia() == true, "C2-6: falha ao gravar PARADA_INT sobre ARMADO ativa fail-closed");
  alertas = lerMensagens(filaAlertas);
  bool achouAlertaNvs = false;
  for (auto &m : alertas) if (String(m.texto).indexOf("ALERTA NVS: falha ao gravar") >= 0) achouAlertaNvs = true;
  check(achouAlertaNvs, "C2-7: falha NVS envia ALERTA NVS na fila critica");
  norm = lerMensagens(filaSaida);
  bool achouAvisoParada = false;
  for (auto &m : norm) if (String(m.texto).indexOf("falha ao persistir estado na NVS") >= 0) achouAvisoParada = true;
  check(achouAvisoParada, "C2-8: /desligar informa explicitamente que nao persistiu na NVS");

  g_nvs_fail_keys.clear();
  avancar(5500);
  check(sincronizarAutoNVS(false) == true, "C2-9: retry apos 5s persiste PARADA_INT");
  check(autoModoNvs == AUTO_NVS_PARADA_INT && !autoNvsBloqueiaPartida && !autoNvsFalhaAtiva, "C2-10: bloqueio NVS limpo apos confirmacao");

  resetEnv(ESP_RST_SW, true);
  avancar(35000);
  processarUpdateRede(String(mkUpdate(30, TG_GRUPO, "999999", "/auto", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  g_lora_rx = "VAZIO"; lerRadio();
  avancar(9000);
  g_lora_rx = "VAZIO"; lerRadio();
  check(motorLigado == true && g_nvs_u8["bombaProt"]["cicloAtivo"] == 1 && g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_ARMADO,
        "C2-11: ciclo ativo gravado antes do GPIO");
  processarUpdateRede(String(mkUpdate(31, TG_GRUPO, "999999", "/desligar", (uint32_t)g_utc)), false);
  check(!motorLigado, "C2-12: GPIO cortado imediatamente sem esperar NVS");
  resetEnv(ESP_RST_BROWNOUT, false);
  check(cicloAtivoBootDetectado == true, "C2-13: boot detectou cicloAtivo=1");
  check(autoLoRaArmado == false, "C2-14: perda de energia com ciclo em aberto NAO restaura AUTO");
  check(bootCurtoAplicado == false, "C2-15: boot conservador 60 min aplicado");
  sincronizarAutoNVS(false);
  check(g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_DESCONHECIDO && g_nvs_u8["bombaProt"]["cicloAtivo"] == 0,
        "C2-16: boot limpa autoModo inseguro e cicloAtivo na NVS");

  resetEnv(ESP_RST_POWERON, false);
  check(autoLoRaArmado == false, "C2-17: segundo reboot nao ressuscita AUTO antigo");

  avancar(3700000);
  processarUpdateRede(String(mkUpdate(32, TG_GRUPO, "999999", "/auto", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  g_lora_rx = "VAZIO"; lerRadio(); avancar(9000); g_lora_rx = "VAZIO"; lerRadio();
  check(motorLigado && g_nvs_u8["bombaProt"]["cicloAtivo"] == 1, "C2-18: ciclo normal iniciado");
  avancar(30000); g_lora_rx = "CHEIO"; lerRadio();
  sincronizarAutoNVS(false);
  check(!motorLigado && g_nvs_u8["bombaProt"]["cicloAtivo"] == 0 && g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_ARMADO,
        "C2-19: ciclo normal encerrado limpa cicloAtivo=0 mantendo ARMADO");
  resetEnv(ESP_RST_POWERON, false);
  check(autoLoRaArmado == true && !travaSeguranca, "C2-20: queda de energia em repouso limpo PRESERVA AUTO continuo");

  // =========================================================================
  // C3 — PRIORIDADE ABSOLUTA DE FALHA GRAVE SOBRE PARADA/DESCONHECIDO/MANUAL
  // =========================================================================
  resetEnv(ESP_RST_SW, true);
  avancar(35000);
  processarUpdateRede(String(mkUpdate(40, TG_GRUPO, "999999", "/auto", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  g_lora_rx = "VAZIO"; lerRadio(); avancar(9000); g_lora_rx = "VAZIO"; lerRadio();
  check(motorLigado, "C3-1: bomba ligada");

  avancar(TIMER_MAXIMO_PERMITIDO_MS + 1000);
  processarCortes();
  check(!motorLigado && travaSeguranca && g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_FALHA_GRAVE,
        "C3-2: falha grave grava AUTO_NVS_FALHA_GRAVE");

  processarUpdateRede(String(mkUpdate(41, TG_GRUPO, "999999", "/desligar", (uint32_t)g_utc)), false);
  processarCortes();
  sincronizarAutoNVS(true);
  check(g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_FALHA_GRAVE && autoModoNvs == AUTO_NVS_FALHA_GRAVE,
        "C3-3: /desligar NAO sobrescreve AUTO_NVS_FALHA_GRAVE");

  portENTER_CRITICAL(&motorMux);
  agendarAutoNvsSobLock(AUTO_NVS_DESCONHECIDO);
  portEXIT_CRITICAL(&motorMux);
  sincronizarAutoNVS(true);
  check(g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_FALHA_GRAVE, "C3-4: agendar DESCONHECIDO NAO sobrescreve FALHA_GRAVE");

  resetEnv(ESP_RST_POWERON, false);
  check(travaSeguranca == true && autoLoRaArmado == false && autoModoNvs == AUTO_NVS_FALHA_GRAVE,
        "C3-5: reboot apos /desligar mantem trava de falha grave");

  avancar(3700000);
  g_lora_rx = "MEIO"; lerRadio();
  g_nvs_fail_keys.insert("autoModo");
  processarUpdateRede(String(mkUpdate(42, TG_PRIVADO, TG_PRIVADO, "/rearmar", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(travaSeguranca == true && g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_FALHA_GRAVE,
        "C3-6: /rearmar negado e revertido se NVS falhar ao limpar FALHA_GRAVE");

  g_nvs_fail_keys.clear();
  processarUpdateRede(String(mkUpdate(43, TG_PRIVADO, TG_PRIVADO, "/rearmar", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(!travaSeguranca && !autoLoRaArmado && g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_DESCONHECIDO,
        "C3-7: /rearmar autorizado limpa FALHA_GRAVE e mantem AUTO desarmado");

  // =========================================================================
  // C4 — CONCORRENCIA ENTRE AUTO E PARADA + FAMILIAR EM MODO MANUAL ATIVO
  // =========================================================================
  resetEnv(ESP_RST_SW, true);
  avancar(35000);
  processarUpdateRede(String(mkUpdate(50, TG_GRUPO, "999999", "/auto", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  g_lora_rx = "VAZIO"; lerRadio();
  check(totalVaziosConsecutivos == 1, "C4-1: 1o VAZIO contado");
  avancar(2000);
  processarUpdateRede(String(mkUpdate(51, TG_GRUPO, "999999", "/desligar", (uint32_t)g_utc)), false);
  processarCortes();
  avancar(1000);
  processarUpdateRede(String(mkUpdate(52, TG_GRUPO, "999999", "/auto", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  avancar(8000);
  g_lora_rx = "VAZIO"; lerRadio();
  check(!motorLigado && totalVaziosConsecutivos == 1, "C4-2: 1o VAZIO anterior a parada foi invalidado");

  uint32_t genAtual = geracaoParadaRede;
  autoLoRaArmado = false;
  ligarBomba(false, 0, 0, genAtual, true, false);
  check(!motorLigado, "C4-3: ligarBomba(origemAuto=true) bloqueia se autoLoRaArmado virou false");

  g_lora_rx = "CHEIO"; lerRadio();
  processarUpdateRede(String(mkUpdate(53, TG_PRIVADO, TG_PRIVADO, "/manual", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(modoManual == true && ignorarCheioManual() == true, "C4-4: dono ativa /manual com caixa CHEIA");

  lerMensagens(filaSaida);
  processarUpdateRede(String(mkUpdate(54, TG_GRUPO, "999999", "/ligar", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(!motorLigado, "C4-5: familiar NAO consegue usar excecao de caixa cheia do /manual ativo");
  norm = lerMensagens(filaSaida);
  bool achouBloqueioManual = false;
  for (auto &m : norm) {
    if (String(m.texto).indexOf("Modo MANUAL ativo pelo administrador") >= 0 ||
        String(m.texto).indexOf("restrita ao administrador") >= 0) achouBloqueioManual = true;
  }
  check(achouBloqueioManual, "C4-6: mensagem clara explicando bloqueio do modo MANUAL para familiar");

  lerMensagens(filaSaida);
  processarUpdateRede(String(mkUpdate(55, TG_GRUPO, "999999", "/auto", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(modoManual == true, "C4-7: familiar enviando /auto nao derruba /manual ativo do administrador");

  processarUpdateRede(String(mkUpdate(56, TG_GRUPO, TG_PRIVADO, "/ligar", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(motorLigado == true, "C4-8: administrador continua conseguindo /ligar no /manual com caixa CHEIA");

  // =========================================================================
  // REGRESSOES R1-R5: RADIO OFF x RADIO ON + /manual NVS + /desligar NVS + cicloAtivo
  // =========================================================================
  resetEnv(ESP_RST_SW, true);
  avancar(35000);
  processarUpdateRede(String(mkUpdate(70, TG_GRUPO, "999999", "/auto", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  g_regs[0x01] = 0x01; g_regs[0x39] = 0xF5;
  lerRadio(); avancar(160); lerRadio(); avancar(160); lerRadio();
  check(estadoRadio == RAD_FALHA && falhaRadioAtiva && !falhaRadioCorte && !travaSeguranca && autoLoRaArmado,
        "R1-1: falha SX1278 em OFF bloqueia sem travar e preserva AUTO");
  avancar(5500); supervisionarRadio();
  check(estadoRadio == RAD_AGUARDA_PACOTE && radioBloqueiaPartida(), "R1-2: readback OK vai a RAD_AGUARDA_PACOTE");
  lerMensagens(filaAlertas);
  g_lora_rx = "VAZIO"; lerRadio();
  check(!motorLigado && estadoRadio == RAD_OK && !falhaRadioAtiva && recValidadaRadio == 1,
        "R1-3: pacote de recuperacao valida radio sem ligar reles");

  avancar(9000); g_lora_rx = "VAZIO"; lerRadio();
  avancar(9000); g_lora_rx = "VAZIO"; lerRadio();
  check(motorLigado, "R2-1: bomba ligada em AUTO");
  g_regs[0x01] = 0x01; g_regs[0x39] = 0xF5;
  lerRadio(); avancar(160); lerRadio(); avancar(160); lerRadio();
  check(!motorLigado && travaSeguranca && cortesRadioCarga == 1 && g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_FALHA_GRAVE,
        "R2-2: falha SX1278 em ciclo corta, trava e grava radioCarga + FALHA_GRAVE");
  processarUpdateRede(String(mkUpdate(71, TG_GRUPO, "999999", "/desligar", (uint32_t)g_utc)), false);
  processarCortes(); sincronizarAutoNVS(true);
  check(g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_FALHA_GRAVE && cortesRadioCarga == 1,
        "R2-3: /desligar posterior nao apaga FALHA_GRAVE nem radioCarga");

  resetEnv(ESP_RST_SW, true);
  avancar(35000);
  processarUpdateRede(String(mkUpdate(80, TG_GRUPO, "999999", "/auto", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  g_lora_rx = "MEIO"; lerRadio();
  g_nvs_fail_keys.insert("autoModo");
  processarUpdateRede(String(mkUpdate(81, TG_PRIVADO, TG_PRIVADO, "/manual", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(!modoManual && autoLoRaArmado == true && !autoNvsBloqueiaPartida,
        "R3-1: falha NVS ao entrar em /manual cancela /manual e preserva consistencia RAM/NVS");

  g_nvs_fail_keys.clear();
  g_lora_rx = "VAZIO"; lerRadio(); avancar(9000); g_lora_rx = "VAZIO"; lerRadio();
  check(motorLigado, "R4-1: bomba ligada");
  g_nvs_fail_keys.insert("autoModo");
  lerMensagens(filaSaida);
  processarUpdateRede(String(mkUpdate(82, TG_GRUPO, "999999", "/desligar", (uint32_t)g_utc)), false);
  processarCortes();
  check(!motorLigado && !autoLoRaArmado && autoNvsBloqueiaPartida, "R4-2: /desligar corta imediatamente e ativa fail-closed em erro NVS");
  norm = lerMensagens(filaSaida);
  bool achouAvisoGrupoNvs = false;
  for (auto &m : norm) if (String(m.texto).indexOf("falha ao persistir estado na NVS") >= 0) achouAvisoGrupoNvs = true;
  check(achouAvisoGrupoNvs, "R4-3: grupo avisado sobre falha de persistencia apos /desligar em ciclo");

  resetEnv(ESP_RST_SW, true);
  avancar(35000);
  g_lora_rx = "MEIO"; lerRadio();
  g_nvs_fail_keys.insert("cicloAtivo");
  g_gpio_log.clear();
  processarUpdateRede(String(mkUpdate(90, TG_GRUPO, "999999", "/ligar", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(!motorLigado && !protNvsOk, "R5-1: falha ao gravar cicloAtivo=1 aborta partida antes dos GPIOs");
  bool pulsouFreio = false;
  for (auto &p : g_gpio_log) if (p.first == PIN_FREIO && p.second == HIGH) pulsouFreio = true;
  check(!pulsouFreio, "R5-2: GPIO 27 nunca foi energizado quando cicloAtivo falhou na NVS");

  String d1 = diagnostico();
  String d2 = diagnosticoRadio();
  String d3 = diagnosticoAnticiclagem();
  String r1 = relatorioFormatado("SISTEMA ONLINE - V51.27-R4-OP3", true);
  check(r1.length() < 1024 && d1.length() < 1024 && d2.length() < 1024 && d3.length() < 1024,
        "SIZES: todas as mensagens de diagnostico e relatorio cabem em MsgRede::texto[1024]");

  std::cout << "SUITE 2 RESULTADO: PASS=" << g_pass << " FAIL=" << g_fail << "\n";
  return g_fail == 0 ? 0 : 1;
}
