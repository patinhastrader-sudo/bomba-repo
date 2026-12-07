#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
FW_PATH="${1:-${REPO_ROOT}/Bomba/Bomba.ino}"
BUILD_DIR="${TMPDIR:-/tmp}/bomba_op3_tests_build"

if [[ ! -f "${FW_PATH}" ]]; then
  echo "ERRO: firmware nao encontrado em ${FW_PATH}" >&2
  exit 1
fi

mkdir -p "${BUILD_DIR}"
ABS_FW="$(cd "$(dirname "${FW_PATH}")" && pwd)/$(basename "${FW_PATH}")"

echo "============================================================"
echo "BATERIA DE REGRESSAO BOMBA V51.27-R4-OP3"
echo "Firmware alvo: ${ABS_FW}"
echo "============================================================"

CXX_FLAGS=(-std=c++17 -Wall -Wextra "-I${SCRIPT_DIR}" "-I${SCRIPT_DIR}/esp_mock" "-DBOMBA_FIRMWARE_PATH=\"${ABS_FW}\"")

echo ""
echo "[1/5] Compilando e executando Suite 1 (OP3 Base T01-T21)..."
g++ "${CXX_FLAGS[@]}" "${SCRIPT_DIR}/test_op3_v1_base.cpp" -o "${BUILD_DIR}/test_op3_v1_base"
"${BUILD_DIR}/test_op3_v1_base"

echo ""
echo "[2/5] Compilando e executando Suite 2 (OP3 C1-C4 + Regressoes R1-R5)..."
g++ "${CXX_FLAGS[@]}" "${SCRIPT_DIR}/test_op3_v2_c1_c4.cpp" -o "${BUILD_DIR}/test_op3_v2_c1_c4"
"${BUILD_DIR}/test_op3_v2_c1_c4"

echo ""
echo "[3/5] Compilando e executando Suite 3 (OP3-v3 Operacional Req 1-8)..."
g++ "${CXX_FLAGS[@]}" "${SCRIPT_DIR}/test_op3_v3_operacional.cpp" -o "${BUILD_DIR}/test_op3_v3_operacional"
"${BUILD_DIR}/test_op3_v3_operacional"

echo ""
echo "[4/5] Executando Suite 4 (Verificacao Estatica R023 / RF / Pinagem)..."
python3 "${SCRIPT_DIR}/test_r023_estatico.py" "${ABS_FW}"

echo ""
echo "[5/5] Executando Suite 5 (Testes Unitarios Ponte Python /parar_cheio)..."
python3 "${SCRIPT_DIR}/test_python_contingencia.py"

echo ""
echo "============================================================"
echo "TODAS AS 5 SUITES APROVADAS COM SUCESSO."
echo "============================================================"
