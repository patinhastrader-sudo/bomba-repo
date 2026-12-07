# Bateria Permanente de Testes de Regressao — BOMBA V51.27-R4-OP3

Esta pasta consolida todos os testes automatizados desenvolvidos para a linha **OP3** (adaptados a **OP3-v3 definitiva**), executados diretamente sobre o arquivo integral `Bomba/Bomba.ino` sem modifica-lo.

## Suites Incluidas

1. **`test_op3_v1_base.cpp`** — 21 cenarios (`T01`–`T21`) cobrindo boot condicional `30 s`, boot conservador `60 min`, `ESP_RST_PANIC`, permissoes de grupo + aviso nao silencioso, ciclo automatico continuo apos `LORA CHEIO` e `CHEIO` Python, descarte de `VAZIO` durante anticiclagem, `/desligar` persistido, separacao de falha SX1278 em repouso (`OFF`) vs. em ciclo (`ON`), `/rearmar` e isolamento de `/manual`.
2. **`test_op3_v2_c1_c4.cpp`** — Cenarios `C1`–`C4` + regressoes `R1`–`R5`: protocolo `/parar_cheio` (inclusive em drenagem e sem presumir nivel), falhas de escrita NVS em `autoModo`/`cicloAtivo` (*fail-closed* + `ALERTA NVS` + retry), queda de energia com ciclo em aberto, prioridade absoluta de `AUTO_NVS_FALHA_GRAVE` sobre `/desligar`, concorrencia `AUTO` x parada e bloqueio de familiar em `/manual`.
3. **`test_op3_v3_operacional.cpp`** — Requisitos operacionais finais (`REQ 1`–`8`): `/ligar` voluntario no `AUTOMATICO` (caixa `VAZIA`/`MEIO`) sem mudar para `MANUAL` nem desarmar `AUTO`, isolamento de `cicloSobreporCheio`, alerta prioritario ao grupo em `TIMER MAXIMO` (sem `CHEIO`, contextualizado em `/manual` com `CHEIO` e retry sob saturacao de `filaAlertas`), bloqueio pos-timer e parada intencional.
4. **`test_r023_estatico.py`** — Verificacao estatica byte a byte (SHA-256) dos 16 blocos centrais da regra **R023** contra a base `3b78ed4`, ausencia de credenciais hardcoded/`FASE_MIGRACAO`, pinagem, parametros RF SX1278 (`RX_SINGLE`) e presenca do controlador fisico real.
5. **`test_python_contingencia.py`** — Testes unitarios de `python/ponte_python_contingencia_OP3.py` (`/parar_cheio`, bloqueio de `/desligar`, filtragem de frases negativas, normalizacao Unicode, cooldown pos-boot e validacao de idade da mensagem).

## Como Executar Localmente

### Linux / WSL / macOS / Git Bash (com `g++` e `python3`)

Na raiz do repositorio `bomba-repo`:

```bash
chmod +x tests/run_all_tests.sh
./tests/run_all_tests.sh Bomba/Bomba.ino

```

Para executar uma suite C++ isoladamente contra outro arquivo de firmware:

```bash
g++ -std=c++17 -Wall -Wextra -Itests -Itests/esp_mock \
  -DBOMBA_FIRMWARE_PATH="\"Bomba/Bomba.ino\"" \
  tests/test_op3_v3_operacional.cpp -o /tmp/test_v3
/tmp/test_v3

```

### Windows (PowerShell com MinGW/MSYS2 `g++` e `python`)

```powershell
g++ -std=c++17 -Wall -Wextra -Itests -Itests/esp_mock -DBOMBA_FIRMWARE_PATH="\"Bomba/Bomba.ino\"" tests/test_op3_v1_base.cpp -o test_v1.exe
.\test_v1.exe
g++ -std=c++17 -Wall -Wextra -Itests -Itests/esp_mock -DBOMBA_FIRMWARE_PATH="\"Bomba/Bomba.ino\"" tests/test_op3_v2_c1_c4.cpp -o test_v2.exe
.\test_v2.exe
g++ -std=c++17 -Wall -Wextra -Itests -Itests/esp_mock -DBOMBA_FIRMWARE_PATH="\"Bomba/Bomba.ino\"" tests/test_op3_v3_operacional.cpp -o test_v3.exe
.\test_v3.exe
python tests/test_r023_estatico.py Bomba/Bomba.ino
python tests/test_python_contingencia.py

```

## Execucao Automatica no GitHub Actions

O workflow `.github/workflows/testes-regressao-op3.yml` roda automaticamente em `push`, `pull_request` e `workflow_dispatch` com permissao `contents: read`, **sem compilar/assinar/publicar OTA**, arquivando o log completo em `resultados-testes-regressao-op3`.

> **Limite de escopo:** testes em host validam logica de software e regressao funcional, mas nao substituem compilacao ESP32 Core 3.3.8 nem comportamento eletrico/hidraulico real em campo.


## Reproducao independente — 07/12/2026

Pacote reconstruido a partir do texto colado da outra IA, nao do ZIP original. Firmware alvo: blob f8988e0d9e162bc9a59bdab95bf4a917fbbe7258; SHA-256 93101a9fb522d0bda928b5762cc03994504c6a1696c615a6e07a889ade76bde7. As cinco suites passaram (73/62/38/34/17, total 224) neste ambiente Linux. Workflow complementado com `set -o pipefail` e captura stderr. Nenhuma alteracao no firmware ou no Python original da outra IA. Os testes usam mocks: nao verificam concorrencia real, flash sob perda de energia, RF, TLS ou relés fisicos. Workflow de regressao separado nao bloqueia sozinho publicacao OTA em main.
