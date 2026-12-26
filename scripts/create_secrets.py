# Legt src/secrets.h beim ersten Build aus der Vorlage an. Eine vorhandene
# Datei wird nie verändert. Sie steht in .gitignore und bleibt lokal.
import shutil
from pathlib import Path

Import("env")

src = Path(env.subst("$PROJECT_DIR")) / "src"
if not (src / "secrets.h").exists():
    shutil.copyfile(src / "secrets.example.h", src / "secrets.h")
    print("Hinweis: src/secrets.h angelegt. OTA-Passwort und Heim-WLAN dort eintragen "
          "und neu bauen, bis dahin ist beides aus.")
