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
# Le tampon est une valeur de la PAC, pas le départ d'une zone ; le ballon est la température ECS commune.
assert 'pacTemperature(pac, "pacTemperatureTampon")' in pac_page and "getZone1" not in pac_page
assert '"Ballon ECS " + number(boiler.getTemperatureECS())' in pac_page
helpers = screen[screen.index("// Valeur `id` de l'objet JSON de la PAC"):screen.index("void line(")]

program = r'''
#include <cassert>
#include <cstdio>
#include <string>
struct String : std::string {
    String() = default;
    String(const char* s) : std::string(s) {}
    String(const std::string& s) : std::string(s) {}
    int indexOf(const String& s, unsigned from = 0) const { auto i = find(s, from); return i == npos ? -1 : int(i); }
    int indexOf(char c, unsigned from = 0) const { auto i = find(c, from); return i == npos ? -1 : int(i); }
    String substring(unsigned a, unsigned b) const { return substr(a, b - a); }
    unsigned length() const { return size(); }
};
''' + helpers + r'''
int main() {
    const String json = "{\"pacCompresseur\":true,\"pacModeEcs\":\"Eco\",\"pacTemperatureTampon\":34.5,"
                        "\"pacConsigneTampon\":null,\"pacFrequenceCompresseur\":48,\"pacConsigneDepart\":-2.0}";
    assert(pacValeur(json, "pacCompresseur") == "true");
    assert(pacValeur(json, "pacFrequenceCompresseur") == "48");
    assert(pacValeur(json, "pacModeEcs") == "\"Eco\"");
    assert(pacValeur(json, "pacInconnue") == "");
    assert(pacTemperature(json, "pacTemperatureTampon") == "34.5 C");
    assert(pacTemperature(json, "pacConsigneTampon") == "--");
    assert(pacTemperature(json, "pacConsigneDepart") == "-2.0 C");
    assert(pacTemperature(json, "pacInconnue") == "--");
    assert(pacValeur("{}", "pacCompresseur") == "");
    // "pacCompresseur" ne doit pas trouver "pacFrequenceCompresseur".
    assert(pacValeur("{\"pacFrequenceCompresseur\":48}", "pacCompresseur") == "");
    puts("OK");
}
'''

with tempfile.TemporaryDirectory(prefix="ofv-pac-portail-") as directory:
    temp = Path(directory)
    (temp / "test.cpp").write_text(program)
    subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined",
                    "-fno-sanitize-recover=all", str(temp / "test.cpp"), "-o", str(temp / "test")], check=True)
    subprocess.run([str(temp / "test")], check=True, capture_output=True)

print("OK: PAC sans valeurs gaz dans le portail, heatPump dans les API, page PAC de l'écran")
