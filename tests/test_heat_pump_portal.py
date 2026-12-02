"""Pompe à chaleur : réponses du portail sans valeurs gaz, et page PAC de l'écran Heltec V3.

Run: python3 tests/test_heat_pump_portal.py
"""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
portal = (ROOT / "src/Portal.cpp").read_text()
screen = (ROOT / "src/LocalScreen.cpp").read_text()


def extract(source, signature):
    start = source.index(signature)
    end = source.index("{", start) + 1
    depth = 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


dashboard = extract(portal, "void Portal::handleDashboard(")
assert 'json += "\\"heatPump\\":" + String(pac ? "true" : "false") + ",";' in dashboard
assert 'if (pac) json += "\\"heatPumpValues\\":" + chaudiere.pac().json() + ",";' in dashboard
# Sur PAC, aucune valeur gaz n'est envoyée : ces lectures ne se font que dans le bloc chaudière.
gaz = extract(dashboard, "if (!pac) {")
for getter in ("getTemperatureCDC", "getTemperatureFumees", "getPuissanceInstantaneeECS",
               "getPuissanceInstantaneeChauffage", "getJourConsommation", "getConsommationECS",
               "getConsommationChauffage", "getConsommationsMensuelles", "getConsommationsAnneePrecedente"):
    assert dashboard.count(getter) == gaz.count(getter) > 0, getter
historique = extract(portal, "void Portal::handleHistoriqueVeille(")
assert historique.index("estPac()") < historique.index("HistoriqueVeille archive;")
assert '_srv.send(404, "text/plain; charset=utf-8", "Pas de consommation gaz sur une pompe à chaleur.");' in historique
for handler in ("void Portal::handleStatus(", "void Portal::handleGetConfig("):
    assert '"\\"heatPump\\":' in extract(portal, handler) and "estPac()" in extract(portal, handler), handler

render = extract(screen, "void LocalScreen::render(")
pac_page = extract(render, "if (boiler.estPac()) {")
assert '"PAC - RX ancien" : "PAC"' in pac_page and "Chaudiere" not in pac_page and "Puiss" not in pac_page
# Le tampon est une valeur de la PAC (0x7B75), pas le départ d'une zone ; le ballon est la température ECS
# commune. Les mots sont lus directement, sans reconstruire le JSON de la PAC à chaque image.
assert "getZone1" not in pac_page and "json()" not in pac_page and "pacValeur" not in screen
assert '"Ballon ECS " + number(boiler.getTemperatureECS())' in pac_page
number = extract(screen, "String number(")
# L'intervalle de lecture de la PAC est renvoyé par GET /api/config.
assert '"\\"pacPollInterval\\":" + String(_frisquetManager.config().pacPollInterval())' in extract(
    portal, "void Portal::handleGetConfig(")

program = r"""
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>
using std::isfinite;
struct String : std::string {
    String() = default;
    String(const char* s) : std::string(s) {}
    String(const std::string& s) : std::string(s) {}
    String(float v, int decimales) { char b[16]; snprintf(b, sizeof(b), "%.*f", decimales, v); assign(b); }
};
String operator+(const char* a, const String& b) { return String(a) + std::string(b); }
String operator+(const String& a, const char* b) { return std::string(a) + b; }
struct Pac {
    std::map<uint16_t, uint16_t> memoire;
    bool mot(uint16_t adresse, uint16_t& valeur) const {
        auto it = memoire.find(adresse);
        if (it == memoire.end()) return false;
        valeur = it->second;
        return true;
    }
};
struct Boiler {
    Pac p;
    float ecs = NAN;
    bool estPac() const { return true; }
    Pac& pac() { return p; }
    float getTemperatureECS() const { return ecs; }
};
std::vector<String> lignes;
void line(int, const String& texte, bool = false) { lignes.push_back(texte); }
""" + number + r"""
void page(Boiler& boiler, bool stale) {
    lignes.clear();
""" + pac_page + r"""
}
int main() {
    Boiler boiler;
    page(boiler, true);
    assert((lignes == std::vector<String>{"PAC - RX ancien", "Tampon --", "Ballon ECS --", "Compresseur --"}));
    boiler.p.memoire = {{0x7B70, 0x0302}, {0x7B75, 0x00EA}};
    boiler.ecs = 52.5f;
    page(boiler, false);
    assert((lignes == std::vector<String>{"PAC", "Tampon 23.4 C", "Ballon ECS 52.5 C", "Compresseur ON"}));
    // Compresseur à l'arrêt (bit 0 de l'octet haut), tampon sans sonde (0x04F6) ou négatif.
    boiler.p.memoire = {{0x7B70, 0x0201}, {0x7B75, 0x04F6}};
    page(boiler, false);
    assert(lignes[1] == "Tampon --" && lignes[3] == "Compresseur OFF");
    boiler.p.memoire[0x7B75] = 0xFFEC;
    page(boiler, false);
    assert(lignes[1] == "Tampon -2.0 C");
    puts("OK");
}
"""

with tempfile.TemporaryDirectory(prefix="ofv-pac-portail-") as directory:
    temp = Path(directory)
    (temp / "test.cpp").write_text(program)
    subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined",
                    "-fno-sanitize-recover=all", str(temp / "test.cpp"), "-o", str(temp / "test")], check=True)
    subprocess.run([str(temp / "test")], check=True, capture_output=True)

print("OK: PAC sans valeurs gaz dans le portail, heatPump et intervalle de lecture dans les API, page PAC de l'écran")
