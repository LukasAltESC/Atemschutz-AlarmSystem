# Übergibt OTA_PASSWORT aus src/secrets.h an das Upload-Werkzeug, damit es nur
# an einer Stelle steht und nicht in platformio.ini landet.
import re
from pathlib import Path

Import("env")

path = Path(env.subst("$PROJECT_DIR")) / "src" / "secrets.h"
text = path.read_text(encoding="utf-8") if path.is_file() else ""
match = re.search(r'^\s*constexpr\s+char\s+OTA_PASSWORT\[\]\s*=\s*"([^"]*)"', text, re.M)
password = match.group(1) if match else ""

if re.fullmatch(r"[A-Za-z0-9_.-]+", password):
    env.Append(UPLOADERFLAGS=["--auth=" + password])
elif "upload" in COMMAND_LINE_TARGETS:
    print("Fehler: OTA_PASSWORT in src/secrets.h fehlt oder enthält andere Zeichen "
          "als Buchstaben (ohne Umlaute), Ziffern und _ . -")
    env.Exit(1)
