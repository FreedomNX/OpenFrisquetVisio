#include "connect-model.h"
#include <cmath>
#include "connect-declarations.inc"
#include "Frisquet/BoilerFirmware.h"
#include "connect-class.inc"
#include "connect-methods.inc"

void delay(uint32_t) { assert(false && "le décodage ne doit pas attendre"); }

struct Model {
    FrisquetRadio radio;
    Config cfg;
    MqttManager mqtt;
    Zone z1, z2, z3;
    Chaudiere boiler;
    Connect connect{radio, cfg, mqtt, z1, z2, z3, boiler};
};

std::vector<byte> response(size_t size) {
    std::vector<byte> data(size, 0);
    data[6] = size - 7;
    return data;
}
void put(std::vector<byte> &data, size_t at, uint16_t value) {
    data[at] = value >> 8;
    data[at + 1] = value;
}

int main() {
    Model m;
    assert(!m.boiler.statusKnown);
    assert(!m.connect.applyBoilerStatus(nullptr, 9));
    auto status = response(9);
    status[7] = 0x29; status[8] = 6;
    assert(m.connect.applyBoilerStatus(status.data(), status.size()));
    assert(m.boiler.statusKnown && m.boiler.boilerStatus == 0x29);
    for (size_t size = 0; size < 9; ++size)
        assert(!m.connect.applyBoilerStatus(status.data(), size));
    for (byte declared : {0, 1, 3, 255}) {
        auto bad = status; bad[6] = declared; bad[7] = 0;
        assert(!m.connect.applyBoilerStatus(bad.data(), bad.size()));
        assert(m.boiler.boilerStatus == 0x29);
    }
    auto longStatus = status; longStatus.push_back(0);
    assert(!m.connect.applyBoilerStatus(longStatus.data(), longStatus.size()));
    status[7] = 0x28; status[8] = 1; // Disparition de l'anomalie, indépendamment du jour.
    assert(m.connect.applyBoilerStatus(status.data(), status.size()) && m.boiler.boilerStatus == 0x28);
    auto information = response(63);
    put(information, 7, 215);
    put(information, 19, 205);
    put(information, 25, 1290); // sentinelle : température extérieure indisponible
    put(information, 41, 200);
    put(information, 43, 300);
    assert(m.connect.applyInformation(information.data(), information.size()));
    assert(m.z1.ambient == 21.5f && m.z1.setpoint == 20.5f);
    assert(m.boiler.outdoor == -999 && m.boiler.powerEcs == 20.0f && m.boiler.powerHeat == 30.0f);
    const byte version[] = {0x7e, 0x80, 55, 1, 0x81, 3, 4, 0x19, 0x02, 0, 0x11};
    assert(m.connect.setVersionFirmware(version, sizeof(version)));
    assert(m.connect.applyInformation(information.data(), information.size()));
    assert(m.boiler.powerEcs == 200.0f && m.boiler.powerHeat == 300.0f);
    assert(!m.connect.applyInformation(nullptr, information.size()));
    for (size_t n = 0; n < information.size(); ++n)
        assert(!m.connect.applyInformation(information.data(), n));
    for (byte length : {0, 57, 255}) {
        auto bad = information;
        bad[6] = length;
        put(bad, 7, 999);
        assert(!m.connect.applyInformation(bad.data(), bad.size()));
    }
    assert(m.z1.ambient == 21.5f && m.z1.setpoint == 20.5f);

    // PAC (0x84) : bloc 0x7ABA, zones, extérieure (0x7AC3) et ballon ECS. Le champ « CDC » (0x7AC5, copie du tampon publié depuis 0x7B78)
    // va à PompeAChaleur ; pression comme sur chaudière ; corps de chauffe, fumées, puissances et mode de
    // fonctionnement ignorés.
    Model pac;
    pac.cfg.boiler = 0x84;
    auto bloc = response(63);
    put(bloc, 7, 215);
    put(bloc, 19, 205);
    put(bloc, 25, 95);      // extérieure
    put(bloc, 27, 525);     // ballon ECS
    put(bloc, 29, 315);     // départ de la PAC, à la place du corps de chauffe
    put(bloc, 31, 235);     // tampon, départ Z1
    put(bloc, 41, 20);
    put(bloc, 43, 30);
    put(bloc, 47, 0x1A00);  // pression 1,30 bar
    put(bloc, 49, 0x4001);  // demande de chauffe Z1, pas un mode chaudière
    assert(pac.connect.applyInformation(bloc.data(), bloc.size()));
    assert(pac.z1.ambient == 21.5f && pac.z1.setpoint == 20.5f && pac.z1.departure == 23.5f);
    assert(pac.boiler.outdoor == 9.5f && pac.boiler.ecs == 52.5f);
    assert(pac.boiler.cdc == -999 && pac.boiler.fumes == -999 && pac.boiler.powerEcs == -999
        && pac.boiler.powerHeat == -999 && std::fabs(pac.boiler.pressure - 1.3f) < 1e-4f && pac.boiler.state == 0xffff);
    assert(pac.boiler.pacModel.blocs == 1 && pac.boiler.pacModel.adresse == 0x7ABA
        && pac.boiler.pacModel.mots == 28 && pac.boiler.pacModel.donnees == bloc.data() + 7);
    assert(m.boiler.pacModel.blocs == 0);
    auto exterieureAbsente = bloc;
    for (uint16_t valeur : {0x04F6, 0x050A}) {
        put(exterieureAbsente, 25, valeur);
        assert(pac.connect.applyInformation(exterieureAbsente.data(), exterieureAbsente.size()));
        assert(pac.boiler.outdoor == 9.5f);
    }
    // Zone sans sonde (0x04F6 = 127,0 °C) : inconnue sur PAC, valeur inchangée sur chaudière.
    for (Model *machine : {&pac, &m}) {
        auto sansSonde = machine == &pac ? bloc : information;
        for (size_t champ : {9, 15, 21, 33}) put(sansSonde, champ, 0x04F6);  // Z2 : ambiante, consignes, départ
        assert(machine->connect.applyInformation(sansSonde.data(), sansSonde.size()));
        const auto &z2 = machine->z2;
        if (machine == &pac)
            assert(std::isnan(z2.ambient) && std::isnan(z2.setpoint) && std::isnan(z2.departure)
                && std::isnan(z2.target) && machine->z1.ambient == 21.5f);
        else
            assert(z2.ambient == 127.0f && z2.setpoint == 127.0f && z2.departure == 127.0f && z2.target == 127.0f);
    }

    auto consumption = response(63);
    put(consumption, 25, 123);
    put(consumption, 27, 456);
    assert(m.connect.applyConsumption(consumption.data(), consumption.size()));
    assert(m.boiler.consEcs == 123 && m.boiler.heat == 456);
    assert(m.boiler.jourConsommation == 0);
    // 1er janvier : l'heure chaudière avance, seul un nouveau relevé reçoit une date.
    const uint32_t premierJanvier = 1798761600;
    seconds = premierJanvier + 3599;
    assert(m.connect.applyConsumption(consumption.data(), consumption.size()));
    assert(m.boiler.jourConsommation == 0);
    seconds++;
    assert(m.connect.applyConsumption(consumption.data(), consumption.size()));
    assert(m.boiler.jourConsommation == premierJanvier / 86400 - 1);
    seconds += 86400;
    assert(!m.connect.applyConsumption(nullptr, consumption.size()));
    for (size_t n = 0; n < consumption.size(); ++n)
        assert(!m.connect.applyConsumption(consumption.data(), n));
    for (byte length : {0, 55, 57, 255}) {
        auto bad = consumption;
        bad[6] = length;
        put(bad, 25, 999);
        assert(!m.connect.applyConsumption(bad.data(), bad.size()));
    }
    assert(m.boiler.consEcs == 123 && m.boiler.heat == 456);

    assert(m.boiler.jourConsommation == premierJanvier / 86400 - 1);

    auto ecs = response(9);
    ecs[8] = 9;
    assert(m.connect.applyEcs(ecs.data(), ecs.size()));
    assert(m.connect.getModeECS() == Chaudiere::MODE_ECS::ECO);
    assert(!m.connect.applyEcs(nullptr, ecs.size()));
    for (size_t n = 0; n < ecs.size(); ++n)
        assert(!m.connect.applyEcs(ecs.data(), n));
    ecs[6] = 1;
    ecs[8] = 1;
    assert(!m.connect.applyEcs(ecs.data(), ecs.size()));
    assert(m.connect.getModeECS() == Chaudiere::MODE_ECS::ECO);
    puts("OK : décodage Connect, puissances, troncatures, longueurs déclarées et état préservé");
}
