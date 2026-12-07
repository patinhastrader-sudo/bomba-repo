// Suite 1 — Base OP3 (T01 a T21, originalmente 72 assercoes), adaptada a OP3-v3 definitiva.
// Adaptacoes documentadas frente a OP3-v1:
// - T07/T09: chama sincronizarAutoNVS() apos ciclo encerrado em OFF (limpa cicloAtivo=0),
//   garantindo simulacao fiel do loop() real entre ciclos e reboots.
// - T21: reflete a protecao C4 da OP3-v2/v3, onde familiar enviando /auto NAO derruba
//   o /manual ativo do administrador, mas o proprio administrador encerra o /manual via /auto.
#include "test_common.hpp"

int main() {
  std::cout << "=== SUITE 1: OP3 BASE (T01-T21) ADAPTADA A OP3-v3 ===\n";

  // === T01: Boot limpo (ESP_RST_SW sem reservas) -> 30s, historico desconhecido, nao trava, nao liga AUTO ===
  resetEnv(ESP_RST_SW, true);
  check(perfilProntoSoftware == true, "T01-1: boot software confirmado");
  check(bootCurtoAplicado == true, "T01-2: boot curto 30s preservado");
  check(travaSeguranca == false, "T01-3: boot limpo sem trava manual");
  check(autoLoRaArmado == false, "T01-4: historico desconhecido nao ativa AUTO sozinho");
  check(diagnosticoAnticiclagem().indexOf("condicional 30 s") >= 0, "T01-5: diagnostico exibe boot 30s real");
  check(diagnosticoAnticiclagem().indexOf("BOOT CONDICIONAL 30S") >= 0, "T01-6: origem exibe BOOT CONDICIONAL 30S");

  // === T02: Permissoes do grupo para familiar (ID 999999) ===
  lerMensagens(filaSaida);
  processarUpdateRede(String(mkUpdate(10, TG_GRUPO, "999999", "/manual", (uint32_t)g_utc)), false);
  auto msgs = lerMensagens(filaSaida);
  check(msgs.size() == 1 && String(msgs[0].texto).indexOf("restrito ao administrador") >= 0, "T02-1: familiar em /manual recebe aviso no grupo");
  check(xQueueReceive(filaComandos, nullptr, 0) == pdFALSE, "T02-2: /manual de familiar nao entra em filaComandos");

  avancar(11000);
  processarUpdateRede(String(mkUpdate(11, TG_GRUPO, "999999", "/atualizar", (uint32_t)g_utc)), false);
  check(confirmacaoOTA == false, "T02-3: familiar nao pode /atualizar");

  // === T03: Familiar envia /automatico -> ACEITO, arma AUTO continuo e persiste AUTO_NVS_ARMADO ===
  avancar(20000);
  lerMensagens(filaSaida);
  processarUpdateRede(String(mkUpdate(12, TG_GRUPO, "999999", "/automatico", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(autoLoRaArmado == true, "T03-1: familiar arma /automatico no grupo");
  check(autoModoNvs == AUTO_NVS_ARMADO && g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_ARMADO, "T03-2: AUTO_NVS_ARMADO persistido em bombaProt");

  // === T04: Ciclo automatico continuo: 2 VAZIO >= 8s ligam -> LORA CHEIO desliga e MANTEM AUTO ===
  g_lora_rx = "VAZIO"; lerRadio();
  check(!motorLigado && totalVaziosConsecutivos == 1, "T04-1: 1o VAZIO nao liga");
  avancar(9000);
  g_lora_rx = "VAZIO"; lerRadio();
  check(motorLigado == true, "T04-2: 2o VAZIO >= 8s liga bomba");
  check(g_gpio[PIN_FREIO] == HIGH && g_gpio[PIN_LIGAR] == LOW, "T04-3: GPIOs fisicos acionados (27 HIGH, 26 LOW)");
  check(autoLoRaArmado == true, "T04-4: AUTO permanece armado durante bombeamento");

  avancar(60000);
  g_lora_rx = "CHEIO"; lerRadio();
  sincronizarAutoNVS(false);
  check(motorLigado == false, "T04-5: LORA CHEIO desliga bomba");
  check(g_gpio[PIN_LIGAR] == HIGH && g_gpio[PIN_FREIO] == LOW, "T04-6: GPIOs fisicos desligados");
  check(autoLoRaArmado == true, "T04-7: AUTO permanece armado apos LORA CHEIO");

  // === T05: VAZIO durante anticiclagem NAO desarma AUTO e NAO guarda pacotes antigos ===
  avancar(30000);
  g_lora_rx = "VAZIO"; lerRadio();
  avancar(10000);
  g_lora_rx = "VAZIO"; lerRadio();
  check(!motorLigado, "T05-1: anticiclagem impede religamento");
  check(autoLoRaArmado == true, "T05-2: anticiclagem NAO desarma AUTO");
  check(totalVaziosConsecutivos == 0, "T05-3: VAZIO durante impedimento nao e acumulado");

  avancar(1250000);
  g_lora_rx = "VAZIO"; lerRadio();
  check(!motorLigado && totalVaziosConsecutivos == 1, "T05-4: apos liberar anticiclagem exige 2 NOVOS VAZIO (1o nao liga)");
  avancar(9000);
  g_lora_rx = "VAZIO"; lerRadio();
  check(motorLigado == true, "T05-5: 2o NOVO VAZIO liga segundo ciclo continuo automaticamente");
  check(autoLoRaArmado == true, "T05-6: AUTO segue armado");

  // === T06: Familiar envia /desligar -> parada intencional, desarma AUTO e persiste em NVS ===
  avancar(15000);
  processarUpdateRede(String(mkUpdate(13, TG_GRUPO, "999999", "/desligar", (uint32_t)g_utc)), false);
  processarCortes();
  avancar(60);
  avaliarCorteSobLock(millis(), false);
  sincronizarAutoNVS(false);
  check(!motorLigado, "T06-1: /desligar de familiar para a bomba");
  check(autoLoRaArmado == false, "T06-2: /desligar desarma AUTO");
  check(g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_PARADA_INT, "T06-3: PARADA_INT persistida em NVS");

  // === T07: Reboot apos /desligar NAO esquece parada intencional e aplica boot 60 min ===
  resetEnv(ESP_RST_POWERON, false);
  check(bootCurtoAplicado == false, "T07-1: boot com reservas/POWERON aplica 60 min conservador");
  check(autoLoRaArmado == false, "T07-2: reboot apos /desligar mantem AUTO desarmado");
  check(travaSeguranca == false, "T07-3: parada intencional nao cria trava de falha grave");
  check(diagnosticoAnticiclagem().indexOf("conservador 60 min") >= 0, "T07-4: diagnostico exibe boot 60 min real");

  // === T08: Familiar pode usar /auto durante boot 60 min (sem ligar) ===
  processarUpdateRede(String(mkUpdate(20, TG_GRUPO, "999999", "/auto", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(autoLoRaArmado == true && g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_ARMADO, "T08-1: familiar reativa /auto durante boot 60 min");
  check(!motorLigado, "T08-2: /auto durante bloqueio nao liga bomba");

  // === T09: Reboot em repouso limpo com AUTO_NVS_ARMADO -> preserva AUTO e mantem boot 60 min ===
  resetEnv(ESP_RST_POWERON, false);
  check(autoLoRaArmado == true, "T09-1: reboot em repouso preserva AUTO autorizado anteriormente");
  check(travaSeguranca == false, "T09-2: reboot normal nao trava protecao");
  check(anticiclagemBloqueia() == true, "T09-3: boot 60 min continua bloqueando partidas");

  // === T10: Falha do SX1278 em REPOUSO (OFF) -> bloqueia, recupera, contabiliza episodio/aviso, NAO trava ===
  avancar(3700000);
  lerMensagens(filaAlertas);
  g_regs[0x01] = 0x01; g_regs[0x06] = 0x6C; g_regs[0x07] = 0x80; g_regs[0x39] = 0xF5;
  lerRadio();
  check(estadoRadio == RAD_SUSPEITO && radioBloqueiaPartida(), "T10-1: 1a suspeita bloqueia partida");
  avancar(160); lerRadio();
  avancar(160); lerRadio();
  check(estadoRadio == RAD_FALHA && falhaRadioAtiva == true, "T10-2: falha confirmada em repouso ativa falhaRadioAtiva");
  check(falhaRadioCorte == false && cortesRadioCarga == 0, "T10-3: falha em repouso NAO ativa falhaRadioCorte nem cortesRadioCarga");
  check(travaSeguranca == false, "T10-4: falha em repouso NAO ativa travaSeguranca");
  check(autoLoRaArmado == true, "T10-5: falha em repouso NAO desarma AUTO");
  check(episodiosRadio == 1, "T10-6: episodiosRadio incrementado (novoEpisodio correto)");
  check(radioBloqueiaPartida() == true && !permiteLigar(), "T10-7: partidas bloqueadas enquanto radio em falha OFF");

  avancar(5500);
  supervisionarRadio();
  check(estadoRadio == RAD_AGUARDA_PACOTE && radioExigePacote == true && falhaRadioAtiva == true, "T10-8: readback OK vai para RAD_AGUARDA_PACOTE");
  check(radioBloqueiaPartida() == true, "T10-9: ainda bloqueia partida antes de novo pacote fisico");

  lerMensagens(filaAlertas);
  g_lora_rx = "VAZIO"; lerRadio();
  check(!motorLigado, "T10-10: pacote de recuperacao NAO aciona reles");
  check(estadoRadio == RAD_OK && !radioExigePacote && !falhaRadioAtiva, "T10-11: radio volta a RAD_OK");
  check(recValidadaRadio == 1, "T10-12: recValidadaRadio incrementado");
  check(travaSeguranca == false && autoLoRaArmado == true, "T10-13: operacao normal restabelecida sem /rearmar");
  auto alerts = lerMensagens(filaAlertas);
  bool achouAvisoRec = false;
  for (auto &m : alerts) if (String(m.texto).indexOf("falha em repouso recuperada") >= 0) achouAvisoRec = true;
  check(achouAvisoRec, "T10-14: aviso privado de recuperacao enviado (foiFalha correto)");

  // === T11: Falha OFF NAO limpa trava de outra falha existente ===
  travaSeguranca = true;
  g_regs[0x01] = 0x01;
  lerRadio(); avancar(160); lerRadio(); avancar(160); lerRadio();
  avancar(5500); supervisionarRadio();
  lerMensagens(filaAlertas);
  g_lora_rx = "MEIO"; lerRadio();
  check(estadoRadio == RAD_OK && travaSeguranca == true, "T11-1: recuperacao OFF nunca limpa trava de outra falha");
  alerts = lerMensagens(filaAlertas);
  bool achouPermanece = false;
  for (auto &m : alerts) if (String(m.texto).indexOf("Protecao permanece travada") >= 0) achouPermanece = true;
  check(achouPermanece, "T11-2: aviso informa que protecao permanece travada");
  travaSeguranca = false;

  // === T12: Familiar envia /ligar no grupo -> liga normalmente ===
  g_lora_rx = "MEIO"; lerRadio();
  lerMensagens(filaSaida);
  processarUpdateRede(String(mkUpdate(30, TG_GRUPO, "999999", "/ligar", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(motorLigado == true, "T12-1: familiar consegue /ligar no grupo");

  // === T13: Falha do SX1278 DURANTE BOMBEAMENTO -> corta, trava, desarma AUTO e persiste radioCarga + FALHA_GRAVE ===
  g_regs[0x01] = 0x01; g_regs[0x39] = 0xF5;
  lerRadio(); avancar(160); lerRadio(); avancar(160); lerRadio();
  check(!motorLigado, "T13-1: falha radio em ciclo corta motor imediatamente");
  check(travaSeguranca == true && autoLoRaArmado == false, "T13-2: falha em ciclo trava e desarma AUTO");
  check(cortesRadioCarga == 1 && g_nvs_u32["bombaProt"]["radioCarga"] == 1, "T13-3: radioCarga persistido em NVS");
  check(g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_FALHA_GRAVE, "T13-4: FALHA_GRAVE persistida em NVS");

  resetEnv(ESP_RST_SW, false);
  check(travaSeguranca == true && autoLoRaArmado == false && bootCurtoAplicado == false, "T13-5: reboot nao elimina trava de falha grave");

  // === T14: Reset por PANIC/WDT em boot limpo -> trava de falha grave + nega boot curto 30s ===
  resetEnv(ESP_RST_PANIC, true);
  check(travaSeguranca == true && autoLoRaArmado == false && bootCurtoAplicado == false, "T14-1: ESP_RST_PANIC trava e nega boot curto 30s");

  // === T15: Tamanho de mensagens no pior caso ===
  String d1 = diagnostico();
  String d2 = diagnosticoRadio();
  String d3 = diagnosticoAnticiclagem();
  String r1 = relatorioFormatado("SISTEMA ONLINE - V51.27-R4-OP3", true);
  check(r1.length() < 1024, "T15-1: relatorio cabe em MsgRede::texto[1024]");
  check(d3.length() < 1024, "T15-2: diagnosticoAnticiclagem cabe em MsgRede::texto[1024]");

  // === T16: Python CHEIO fresco desliga bomba e PRESERVA AUTO ===
  resetEnv(ESP_RST_SW, true);
  avancar(35000);
  processarUpdateRede(String(mkUpdate(100, TG_GRUPO, "999999", "/auto", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  g_lora_rx = "VAZIO"; lerRadio();
  avancar(9000);
  g_lora_rx = "VAZIO"; lerRadio();
  check(motorLigado && autoLoRaArmado, "T16-1: ciclo AUTO iniciado");
  avancar(10000);
  processarUpdateRede(String(mkUpdate(101, TG_PRIVADO, TG_PRIVADO, "/nivel CHEIO", (uint32_t)g_utc)), false);
  processarCortes(); processarCheioRede();
  avancar(60); avaliarCorteSobLock(millis(), false);
  check(!motorLigado, "T16-2: CHEIO Python desliga bomba");
  check(autoLoRaArmado == true, "T16-3: CHEIO Python preserva AUTO continuo");

  // === T17: /ligar de familiar com caixa CHEIA e RECUSADO ===
  avancar(1300000);
  g_lora_rx = "CHEIO"; lerRadio();
  lerMensagens(filaSaida);
  processarUpdateRede(String(mkUpdate(102, TG_GRUPO, "999999", "/ligar", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(!motorLigado, "T17-1: familiar NAO consegue ligar bomba com caixa CHEIA");

  // === T18: /rearmar limpa FALHA_GRAVE na NVS (sem ativar AUTO) ===
  travaSeguranca = true; autoLoRaArmado = false;
  agendarAutoNvsSobLock(AUTO_NVS_FALHA_GRAVE); sincronizarAutoNVS(true);
  check(g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_FALHA_GRAVE, "T18-1: FALHA_GRAVE gravada");
  processarUpdateRede(String(mkUpdate(103, TG_PRIVADO, TG_PRIVADO, "/rearmar", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(!travaSeguranca && !autoLoRaArmado && g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_DESCONHECIDO, "T18-2: /rearmar limpa FALHA_GRAVE sem ativar AUTO");

  // === T19: /desligar com bomba ja OFF ainda desarma AUTO e persiste PARADA_INT ===
  processarUpdateRede(String(mkUpdate(104, TG_GRUPO, "999999", "/auto", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(autoLoRaArmado == true, "T19-1: AUTO armado");
  processarUpdateRede(String(mkUpdate(105, TG_GRUPO, "999999", "/desligar", (uint32_t)g_utc)), false);
  processarCortes(); sincronizarAutoNVS(true);
  check(!autoLoRaArmado && g_nvs_u8["bombaProt"]["autoModo"] == AUTO_NVS_PARADA_INT, "T19-2: /desligar em OFF desarma AUTO e persiste PARADA_INT");

  // === T20: /status de familiar no grupo funciona e incrementa contador ===
  uint32_t antesSt = statusGrupoProcessados;
  processarUpdateRede(String(mkUpdate(106, TG_GRUPO, "999999", "/status", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(statusGrupoProcessados == antesSt + 1, "T20-1: /status de familiar no grupo processado");

  // === T21 (adaptado OP3-v3/C4): /manual do dono nao e derrubado por /auto de familiar, mas dono encerra via /auto ===
  avancar(5000);
  processarUpdateRede(String(mkUpdate(107, TG_GRUPO, TG_PRIVADO, "/manual", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(modoManual == true && !autoLoRaArmado, "T21-1: dono ativa /manual");
  processarUpdateRede(String(mkUpdate(108, TG_GRUPO, "999999", "/auto", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(modoManual == true && !autoLoRaArmado, "T21-2: familiar enviando /auto NAO encerra /manual do administrador (C4)");
  processarUpdateRede(String(mkUpdate(109, TG_GRUPO, TG_PRIVADO, "/auto", (uint32_t)g_utc)), false);
  drenarFilaComandos();
  check(modoManual == false && !autoLoRaArmado, "T21-3: administrador enviando /auto encerra /manual desarmado");

  std::cout << "SIZES: relatorio=" << r1.length() << " diag=" << d1.length()
            << " diagRadio=" << d2.length() << " diagAnti=" << d3.length() << "\n";
  std::cout << "SUITE 1 RESULTADO: PASS=" << g_pass << " FAIL=" << g_fail << "\n";
  return g_fail == 0 ? 0 : 1;
}
