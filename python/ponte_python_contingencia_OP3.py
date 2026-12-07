#!/usr/bin/env python3
"""
Ponte auxiliar Telethon — contingencia de parada por caixa cheia (R048 / OP3-v3).

Principios operacionais:
- Zero credenciais hardcoded: configurar via variaveis de ambiente.
- O LoRa/ESP32 opera o modo automatico continuo; este script atua como
  contingencia auxiliar enviando /parar_cheio ao detectar CHEIO/CHEIA.
- NUNCA envia /desligar (reservado para parada humana intencional que desarma
  o automatico na NVS).
- /parar_cheio preserva o automatico continuo, respeita /manual vigente do
  administrador e nao inventa medicao recente de nivel no ESP32.
- Por padrao, PERMITIR_LIGAR_PYTHON = False (autonomia de partida no LoRa).
"""
import os
import re
import time
import unicodedata
from datetime import datetime, timezone
from typing import Optional, Tuple

# Mantido False por padrao (R048): LoRa controla partidas automaticas.
PERMITIR_LIGAR_PYTHON = False
MAX_IDADE_MSG_SEG = 20.0
MAX_ADIANTAMENTO_SEG = 15.0
COOLDOWN_PARAR_CHEIO_SEG = 30.0
COOLDOWN_LIGAR_SEG = 60.0

_NEGATIVAS = (
    "NAO",
    "SEM",
    "NUNCA",
    "FALHA",
    "AGUARDANDO",
    "INDEFINIDO",
    "ANTIGO",
)


def normalizar(texto: Optional[str]) -> str:
    """Remove acentos (Unicode NFKD) e converte para maiusculas."""
    if not texto:
        return ""
    sem_acentos = "".join(
        ch for ch in unicodedata.normalize("NFKD", texto)
        if not unicodedata.combining(ch)
    )
    return sem_acentos.upper().strip()


def detectar_cheio_inequivoco(texto_norm: str) -> bool:
    """Detecta indicacao positiva e inequivoca de caixa cheia."""
    if not texto_norm:
        return False
    if not re.search(r"\bCHEI[OA]\b", texto_norm):
        return False
    for neg in _NEGATIVAS:
        if re.search(rf"\b{neg}\b", texto_norm):
            return False
    return True


def detectar_vazio_inequivoco(texto_norm: str) -> bool:
    """Detecta indicacao positiva de caixa vazia (usado apenas se habilitado)."""
    if not texto_norm:
        return False
    if not re.search(r"\bVAZI[OA]\b", texto_norm):
        return False
    for neg in _NEGATIVAS:
        if re.search(rf"\b{neg}\b", texto_norm):
            return False
    return True


def mensagem_dentro_prazo(
    msg_date: Optional[datetime],
    now_utc: Optional[datetime] = None,
    max_idade_seg: float = MAX_IDADE_MSG_SEG,
) -> bool:
    """Valida se a data UTC da mensagem esta dentro da janela segura."""
    if msg_date is None:
        return False
    ref = now_utc or datetime.now(timezone.utc)
    dt = msg_date.astimezone(timezone.utc) if msg_date.tzinfo else msg_date.replace(tzinfo=timezone.utc)
    idade = (ref - dt).total_seconds()
    return -MAX_ADIANTAMENTO_SEG <= idade <= max_idade_seg


def decidir_comando(
    raw_text: Optional[str],
    msg_date: Optional[datetime],
    now_utc: datetime,
    agora_mono: float,
    ultimo_parar_mono: Optional[float],
    ultimo_ligar_mono: Optional[float] = None,
    permitir_ligar: bool = PERMITIR_LIGAR_PYTHON,
) -> Tuple[Optional[str], Optional[float], Optional[float]]:
    """
    Funcao pura para decisao de contingencia.
    Retorna (comando_ou_None, novo_ultimo_parar_mono, novo_ultimo_ligar_mono).
    """
    if not raw_text or not mensagem_dentro_prazo(msg_date, now_utc):
        return None, ultimo_parar_mono, ultimo_ligar_mono

    texto = normalizar(raw_text)
    if detectar_cheio_inequivoco(texto):
        if ultimo_parar_mono is None or (agora_mono - ultimo_parar_mono) >= COOLDOWN_PARAR_CHEIO_SEG:
            return "/parar_cheio", agora_mono, ultimo_ligar_mono
        return None, ultimo_parar_mono, ultimo_ligar_mono

    if permitir_ligar and detectar_vazio_inequivoco(texto):
        if ultimo_ligar_mono is None or (agora_mono - ultimo_ligar_mono) >= COOLDOWN_LIGAR_SEG:
            return "/ligar", ultimo_parar_mono, agora_mono
        return None, ultimo_parar_mono, ultimo_ligar_mono

    return None, ultimo_parar_mono, ultimo_ligar_mono


def main() -> None:
    from telethon import TelegramClient, events

    api_id = int(os.environ["TG_API_ID"])
    api_hash = os.environ["TG_API_HASH"]
    session_name = os.environ.get("TG_SESSION", "bomba_contingencia")
    bot_caixa = os.environ["BOT_CAIXA"]          # ex.: @ESP32_CAIXA_bot
    bot_bomba = os.environ["BOT_BOMBA"]          # ex.: @BOMBAPOCO_Bot
    permitir_ligar = os.environ.get("PERMITIR_LIGAR_PYTHON", "0") == "1" or PERMITIR_LIGAR_PYTHON

    estado = {"ultimo_parar": None, "ultimo_ligar": None}
    client = TelegramClient(session_name, api_id, api_hash)

    @client.on(events.NewMessage(chats=bot_caixa))
    async def ao_receber_caixa(event):
        cmd, novo_parar, novo_ligar = decidir_comando(
            raw_text=event.raw_text,
            msg_date=event.date,
            now_utc=datetime.now(timezone.utc),
            agora_mono=time.monotonic(),
            ultimo_parar_mono=estado["ultimo_parar"],
            ultimo_ligar_mono=estado["ultimo_ligar"],
            permitir_ligar=permitir_ligar,
        )
        estado["ultimo_parar"] = novo_parar
        estado["ultimo_ligar"] = novo_ligar
        if cmd:
            await client.send_message(bot_bomba, cmd)
            print(f"[PYTHON] Contingencia enviada para {bot_bomba}: {cmd}", flush=True)

    print(
        f"[PYTHON] Ponte de contingencia iniciada (/parar_cheio; ligar_python={permitir_ligar}).",
        flush=True,
    )
    client.start()
    client.run_until_disconnected()


if __name__ == "__main__":
    main()
