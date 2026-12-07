#!/usr/bin/env python3
"""
Suite 5 — Testes unitarios da ponte Python auxiliar (/parar_cheio).
Executa sem credenciais e sem necessidade de Telethon instalado.
"""
import os
import sys
from datetime import datetime, timedelta, timezone

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "python")))
import ponte_python_contingencia_OP3 as ponte


def main() -> int:
    print("=== SUITE 5: TESTES DA PONTE PYTHON (/parar_cheio) ===")
    passed = 0
    failed = 0

    def check(cond: bool, name: str):
        nonlocal passed, failed
        if cond:
            passed += 1
            print(f"[PASS] {name}")
        else:
            failed += 1
            print(f"[FAIL] {name}", file=sys.stderr)

    now = datetime(2026, 12, 7, 14, 0, 0, tzinfo=timezone.utc)
    recent = now - timedelta(seconds=3)
    old = now - timedelta(seconds=25)
    future_bad = now + timedelta(seconds=30)

    # 1. Configuracao padrao segura e sem credenciais
    src = open(ponte.__file__, "r", encoding="utf-8").read()
    check(ponte.PERMITIR_LIGAR_PYTHON is False, "PY-1: PERMITIR_LIGAR_PYTHON desabilitado por padrao")
    check('"/desligar"' not in src and "'/desligar'" not in src, "PY-2: script nunca envia /desligar")
    check('os.environ["TG_API_ID"]' in src and 'os.environ["TG_API_HASH"]' in src, "PY-3: credenciais lidas apenas de variaveis de ambiente")

    # 2. Normalizacao e deteccao de CHEIO/CHEIA
    check(ponte.normalizar("Caixa d'água: NÃO está cheia!") == "CAIXA D'AGUA: NAO ESTA CHEIA!", "PY-4: normalizacao remove acentos Unicode")
    check(ponte.detectar_cheio_inequivoco(ponte.normalizar("CAIXA CHEIA ✅")) is True, "PY-5: detecta CHEIA")
    check(ponte.detectar_cheio_inequivoco(ponte.normalizar("Nivel: CHEIO")) is True, "PY-6: detecta CHEIO")
    check(ponte.detectar_cheio_inequivoco(ponte.normalizar("A boia não enviou sinal de caixa cheia")) is False, "PY-7: rejeita frase negativa (nao enviou)")
    check(ponte.detectar_cheio_inequivoco(ponte.normalizar("Aguardando confirmacao de cheio")) is False, "PY-8: rejeita frase incerta (aguardando)")
    check(ponte.detectar_cheio_inequivoco(ponte.normalizar("PELA METADE")) is False, "PY-9: nao dispara em MEIO")

    # 3. Decisao /parar_cheio e cooldown (inclusive logo apos boot, mono=2.0s)
    cmd, up, ul = ponte.decidir_comando("CAIXA CHEIA", recent, now, 2.0, None, None)
    check(cmd == "/parar_cheio" and up == 2.0, "PY-10: primeiro CHEIO apos boot (mono=2s) envia /parar_cheio")

    cmd, up, ul = ponte.decidir_comando("CAIXA CHEIA", recent, now, 10.0, up, ul)
    check(cmd is None and up == 2.0, "PY-11: segundo CHEIO dentro de 30s bloqueado por cooldown")

    cmd, up, ul = ponte.decidir_comando("CAIXA CHEIA", recent, now, 32.0, up, ul)
    check(cmd == "/parar_cheio" and up == 32.0, "PY-12: CHEIO apos 30s envia /parar_cheio novamente")

    # 4. Rejeicao por idade ou data ausente/futura
    cmd, _, _ = ponte.decidir_comando("CAIXA CHEIA", old, now, 100.0, None, None)
    check(cmd is None, "PY-13: mensagem > 20s ignorada")
    cmd, _, _ = ponte.decidir_comando("CAIXA CHEIA", None, now, 100.0, None, None)
    check(cmd is None, "PY-14: mensagem sem data ignorada")
    cmd, _, _ = ponte.decidir_comando("CAIXA CHEIA", future_bad, now, 100.0, None, None)
    check(cmd is None, "PY-15: mensagem com data futura > 15s ignorada")

    # 5. VAZIO nao envia /ligar por padrao; envia somente se explicitamente habilitado
    cmd, _, _ = ponte.decidir_comando("CAIXA VAZIA", recent, now, 100.0, None, None, permitir_ligar=False)
    check(cmd is None, "PY-16: VAZIO nao envia /ligar no modo padrao")
    cmd, _, ul = ponte.decidir_comando("CAIXA VAZIA", recent, now, 100.0, None, None, permitir_ligar=True)
    check(cmd == "/ligar" and ul == 100.0, "PY-17: VAZIO envia /ligar somente quando explicitamente habilitado")

    print(f"SUITE 5 RESULTADO: PASS={passed} FAIL={failed}")
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
