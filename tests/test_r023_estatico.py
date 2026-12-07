#!/usr/bin/env python3
"""
Suite 4 — Verificacao estatica permanente de preservacao R023, credenciais,
pinagem, parametros RF SX1278 (RX_SINGLE) e integridade OTA assinada.
"""
import hashlib
import os
import re
import sys

DEFAULT_FW = os.path.join(os.path.dirname(__file__), "..", "Bomba", "Bomba.ino")

EXPECTED_R023_HASHES = {
    "carregarCredenciaisNVS": ("static bool carregarCredenciaisNVS()", None, "21c326c163ef56311ab9e721fe159a4c6474d608f329d3a6c95c4c37a1f683af"),
    "autenticarFirmware":     ("static bool autenticarFirmware(", None, "51a6b951ef863ad0b545c16c7dcae6cb9402f4816a271d1de6d712efb9087075"),
    "obterAssinaturaBin":     ("static bool obterAssinaturaBin(", None, "801fd0b893bc37bc1090b53f256e2dcd7d8fcc7bac90c946c793487a9deb6efd"),
    "otaGitHubNaRede":        ("void otaGitHubNaRede()", None, "f9388ad04262b844ea96d4bdb64ba2a2b2080d3de3420a82ca0a433d89865b77"),
    "enviarTelegramHTTPS":    ("bool enviarTelegramHTTPS(", None, "6e1c98702d82ee55b0f166f18bfd04d1e2127c55ff195e204869c166f98ec0b4"),
    "consultarUpdates":       ("String consultarUpdates(", None, "e7057bfcbe4e8fab8550089894a0ab7e8a25f4e219434e66297b07e66834e596"),
    "parseTelegram":          ("bool parseTelegram(", None, "cc0f326f8c8550832222d440d194f78236b817e4e8e462b2ce2fd7ba5575991e"),
    "OTA_PUBKEY_PEM":         ("static const char OTA_PUBKEY_PEM[]", ')OTAKEY";', "17e396f8cd429b2f632333ec9b232d566e64019fced1682df2280086c1d59539"),
    "TECLADO_PRIVADO":        ("static const char* TECLADO_PRIVADO", ')KBD";', "0a4143b5531b19c6c9e925357f310134f2c75f4d65469aca8af1f0d94a79041f"),
    "TECLADO_GRUPO":          ("static const char* TECLADO_GRUPO", ')KBD";', "d21c2114985d35505689c63d4248f55343c7230af227a7bed463c36d94990051"),
    "BIN_GITHUB":             ("static const char* BIN_GITHUB", 'Bomba.ino.bin";', "58f3d7bb764580b373a16ba1b7adb6ec2159c07c74909a46a66883bc88e48a7e"),
    "OTA_SIGNATURE_URL":      ("static const char *OTA_SIGNATURE_URL", 'Bomba.ino.bin.sig";', "df56a4681e5cc5f3681d5df08635a2a64fda4bd260484da52544a0e5a61371e4"),
    "iniciarRadio":           ("bool iniciarRadio()", None, "742f4e8058334c96485e08404aaf264293e3837d1f4f20e027adf622b519d4c5"),
    "tarefaRede":             ("void tarefaRede(void *arg)", None, "fd41ff6a57e02d76dfd0535155e63d5a6e8746bf529cf6d365a7fadc25fe41c5"),
    "despacharSaidaRede":     ("void despacharSaidaRede()", None, "479a6a99ce9fea08efd491f06ae597d4c2d516bfba1f335ac6097c6d0efd181c"),
    "processarDrenagemRede":  ("bool processarDrenagemRede(", None, "7ba5256d4060e55c6af08f0fff54f32365c323858bf6d64fd6db1af6bc826cda"),
}

def extract_block(text: str, start_sig: str, end_marker=None) -> str:
    idx = text.find(start_sig)
    if idx < 0:
        raise ValueError(f"Bloco nao encontrado: {start_sig}")
    if end_marker:
        end = text.find(end_marker, idx)
        if end < 0:
            raise ValueError(f"Delimitador final nao encontrado: {end_marker}")
        return text[idx:end + len(end_marker)]
    i = text.find("{", idx)
    depth = 0
    in_str = in_chr = in_line = esc = False
    while i < len(text):
        c = text[i]
        if in_line:
            if c == "\n":
                in_line = False
        elif in_str:
            if esc: esc = False
            elif c == "\\": esc = True
            elif c == '"': in_str = False
        elif in_chr:
            if esc: esc = False
            elif c == "\\": esc = True
            elif c == "'": in_chr = False
        else:
            if c == "/" and i + 1 < len(text) and text[i + 1] == "/":
                in_line = True
                i += 1
            elif c == '"': in_str = True
            elif c == "'": in_chr = True
            elif c == "{": depth += 1
            elif c == "}":
                depth -= 1
                if depth == 0:
                    return text[idx:i + 1]
        i += 1
    raise ValueError(f"Chaves desbalanceadas em: {start_sig}")

def main() -> int:
    fw_path = sys.argv[1] if len(sys.argv) > 1 else DEFAULT_FW
    print(f"=== SUITE 4: VERIFICACAO ESTATICA R023/RF/PINAGEM ({fw_path}) ===")
    raw = open(fw_path, "rb").read()
    text = raw.decode("utf-8")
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

    # 1. Zero hardcoded credentials & FASE_MIGRACAO disabled
    check("static const char* WIFI_SSID = nullptr;" in text, "R023-CRED-1: WIFI_SSID = nullptr")
    check("static const char* WIFI_SENHA = nullptr;" in text, "R023-CRED-2: WIFI_SENHA = nullptr")
    check("static const char* TG_TOKEN = nullptr;" in text, "R023-CRED-3: TG_TOKEN = nullptr")
    check("#define FASE_MIGRACAO" not in text, "R023-CRED-4: #define FASE_MIGRACAO ausente")

    # 2. Exact pinout and RF parameters + RX_SINGLE (no LoRa.receive())
    check("static const uint8_t PIN_NSS = 22, PIN_RST = 32, PIN_DIO0 = 23;" in text, "RF-PIN-1: NSS=22, RST=32, DIO0=23")
    check("static const uint8_t PIN_SCK = 5, PIN_MISO = 18, PIN_MOSI = 19;" in text, "RF-PIN-2: SCK=5, MISO=18, MOSI=19")
    check("static const uint8_t PIN_LIGAR = 26;" in text, "GPIO-PIN-1: PIN_LIGAR=26")
    check("static const uint8_t PIN_FREIO = 27;" in text, "GPIO-PIN-2: PIN_FREIO=27")
    check("LoRa.begin(433E6)" in text, "RF-CFG-1: 433 MHz")
    check("LoRa.setSpreadingFactor(12);" in text, "RF-CFG-2: SF12")
    check("LoRa.setSignalBandwidth(125E3);" in text, "RF-CFG-3: BW 125 kHz")
    check("LoRa.setCodingRate4(5);" in text, "RF-CFG-4: CR 4/5")
    check("LoRa.setSyncWord(0x12);" in text, "RF-CFG-5: SyncWord 0x12")
    check("LoRa.disableCrc();" in text, "RF-CFG-6: CRC OFF (caixa V26.76)")
    code_no_comments = re.sub(r"//.*", "", text)
    check("LoRa.receive(" not in code_no_comments, "RF-CFG-7: RX_SINGLE preservado (sem LoRa.receive())")

    # 3. Byte-for-byte SHA-256 integrity of all 16 R023 core blocks
    for name, (sig, endm, expected_sha) in EXPECTED_R023_HASHES.items():
        try:
            blk = extract_block(text, sig, endm)
            actual = hashlib.sha256(blk.encode("utf-8")).hexdigest()
            check(actual == expected_sha, f"R023-HASH: {name} identico a 3b78ed4")
        except Exception as exc:
            check(False, f"R023-HASH: {name} erro ({exc})")

    # 4. Physical relay controller active (not bancada-only static_assert)
    check("static_assert(!PERMITIR_ACIONAMENTO_FISICO" not in text, "CTRL-1: controlador fisico real presente")
    check("digitalWrite(PIN_FREIO,HIGH);" in text and "digitalWrite(PIN_LIGAR,LOW);" in text, "CTRL-2: acionamento fisico sequenciado presente")
    check("extern \"C\" bool verifyRollbackLater() { return true; }" in text, "OTA-1: verifyRollbackLater() preservado")

    print(f"SUITE 4 RESULTADO: PASS={passed} FAIL={failed}")
    return 0 if failed == 0 else 1

if __name__ == "__main__":
    sys.exit(main())
