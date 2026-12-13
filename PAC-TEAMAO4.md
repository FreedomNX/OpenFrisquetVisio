# Carte mémoire d'une pompe à chaleur Frisquet (TEAMAO 4 SWELL)

Relevé sur une **TEAMAO 4 SWELL 8 kW** (régulation Eco Radio System Visio, firmware PAC
**36.05.0111**, identifiant radio **0x84**), du 30/11 au 12/12/2026, par écoute de la box Connect,
lectures au nom du satellite, lectures du module en Connect actif toutes les 60 s (depuis le 03/12),
essais (consigne, ambiante, mode, mode ECS, réglages des menus Mise en service et SAV) et recoupements
avec l'écran de la PAC, le cloud Frisquet, un compteur électrique sur l'alimentation de la PAC et une
sonde posée sur le départ chauffage. 523 mots lus, 139 ont bougé au moins une fois.

## Conventions

- **Codage** : `t10` = dixièmes de °C signés (`0x04F6` = 127,0 = pas de sonde) ; `entier` ;
  `h` / `b` = octet haut / bas ; `bit N` = bit de l'octet haut sauf mention ; `BCD` = chiffres
  décimaux en hexadécimal ; `horloge` = secondes depuis 1970 en heure locale, mot bas d'abord.
- **Statut** : ✅ **sûr** seulement si la valeur a été vue identique sur l'écran de la PAC au même moment, si elle
  a changé exactement comme un essai fait sur la PAC ou par écriture radio, ou si c'est un fait du protocole
  (identifiants d'association, NetworkID, dates et heures) · 🟢 **probable** pour tout le reste : cohérent avec les
  mesures (compteur électrique, sondes, bilans), sans preuve directe · ⬜ **non décodé** : aucun sens connu (« ? »,
  zones vides).
- **Publié** : identifiant de l'entité publiée par ce firmware (`<base>/pac/…` ou entité chaudière
  existante). Les numéros de série ne sont pas reproduits ici.
- Les valeurs isolées et incohérentes viennent de réponses mal associées pendant l'écoute ; elles
  sont ignorées.

## Résumé

| Statut | Lignes du tableau |
|---|---|
| ✅ sûr | 27 |
| ✅ sûr en partie (un octet ou des bits), le reste probable ou non décodé | 10 |
| 🟢 probable | 66 |
| ⬜ non décodé | 27 |

**Encore inconnus parmi les mots qui bougent** : octet bas de `7AB3`, `7B81` octet haut, `7B82` octet
haut, `7B83` octet bas, `7B8B` bits 0-5, `7B91`, `7BAD` octet bas, `7BAE`, `7BBB`. Relevés à 60 s du Connect
actif depuis le 03/12 au soir.
**Pas encore localisés** : influence d'ambiance (absente en « extérieure seule »),
dégivrage en cours, appoint en cours, calibration en cours (aucun bit propre dans les blocs relus : seule la
commande à 100 % la signale), propreté du filtre, température de consigne ECS.

## 0x7531 – 0x7544 : identité

| Adresse | Contenu | Codage | Exemple | Statut | Publié |
|---|---|---|---|---|---|
| `7531`–`7540` | vide | | `0000` | ⬜ non décodé | |
| `7541`–`7542` | version du firmware de la PAC | BCD | `3605 0111` = 36.05.0111 | 🟢 probable | version (lecture initiale) |
| `7543`–`7544` | ? | | `0015 0018` | ⬜ non décodé | |

## 0x7919 – 0x7965 : associations et réglages

| Adresse | Contenu | Codage | Exemple | Statut | Publié |
|---|---|---|---|---|---|
| `7919` | vide | | `0000` | ⬜ non décodé | |
| `791A`–`791B` | identifiant réseau radio (NetworkID), comme `9C58`–`9C59` | octets | — | ✅ sûr | |
| `791C`–`791E` | appareils associés : (`CE`, `08`) satellite Z1, (`F7`, `7E`) Connect (`F2` avec la box, `F7` depuis l'association du module le 03/12) | octets | `CE00 CE08 F77E` | ✅ sûr | |
| `791F`–`792C` | emplacements d'association libres | | `FFFF` | 🟢 probable | |
| `7931` | ? | | `3602` | ⬜ non décodé | |
| `793A`–`793B` | **date de la prochaine antilégionelle** (minuit) : 03/12 → 10/12 → 17/12, avancée de 7 jours (la période réglée) vers 01:00 le jour même ; le ballon monte à 58,5 °C tous les soirs et aucune chauffe de plus n'a été vue ces nuits-là | horloge | `2600 6B23` = 17/12 | 🟢 probable | |
| `793E`–`7942` | ? | | `3CFF 8783 9626 2000 0002` | ⬜ non décodé | |
| `7943` | circuit 1 : **pente × 10 = quartet haut de l'octet bas** ; octet haut bit `0x20` mis en passant ensemble Marche Chauffage 3 → 4, antilégionelle, ECS Boost, Autocontrôle et dégivrage préférentiel (réglage du circuit : Marche Chauffage probable) (`4CEA` pente 1,4 → `4CFA` pente 1,5, essai sur l'écran de la PAC le 03/12) ; octet haut `4C` et quartet bas `A` : type de circuit ou de régulation ? (radiateurs, extérieure seule ; l'influence d'ambiance n'existe pas dans ce mode) | h / b | `4CEA` | ✅ sûr (pente) · 🟢 probable (reste) | |
| `7944` | circuit 1 : départ mini / départ maxi (°C) ; `1432` → `1937` en passant mini 25 / maxi 55 sur la PAC (03/12) | h / b | `1432` = 20 / 50 | ✅ sûr | `pacDepartMiniZ1`, `pacDepartMaxiZ1` (copie `7BAA`) |
| `7945` | circuit 1 : `C0` = régulation « température extérieure seule » ? | h / b | `C001` | 🟢 probable | |
| `7946`–`7948` | circuit 2 (mêmes champs, valeurs par défaut) | | `8B0F 143C 0001` | 🟢 probable | |
| `7949`–`794B`, `794C`–`794E` | circuits 3 et 4 (défaut : mini 20, maxi 60) | | `4B0F 143C 0001` | 🟢 probable | |
| `794F`–`7953` | ? | | `4847 0040 0005 3328 3601` | ⬜ non décodé | |
| `7954` | −5,0 °C (point de bivalence ?) | t10 | `FFCE` | 🟢 probable | |
| `7955` | octet haut **anti courts cycles de l'appoint** (min, 10 → 20 changé sur la PAC le 03/12) ; octet bas 20 ? | h / b | `0A14` | ✅ sûr (haut) · 🟢 probable (bas) | |
| `7956`–`7957` | ? | | `5CC7 1200` | ⬜ non décodé | |
| `7958`–`795E` | numéro de série | ASCII | — | 🟢 probable | |
| `7960`–`7963` | ? | | `6464 6464 01E7 3404` | ⬜ non décodé | |
| `7964`–`7965` | vide | | `0000` | ⬜ non décodé | |

## 0x7AA8 – 0x7B17 : vue « chaudière » de la PAC (disposition chaudière 0x79E0 + 0xC8)

Lue par le Connect actif (bloc Information `0x7ABA`) ; la box d'une PAC ne lit que `0x7AE0`.

| Adresse | Contenu | Codage | Exemple | Statut | Publié |
|---|---|---|---|---|---|
| `7AA8` | température du ballon ECS (= `7B79`) | t10 | `0208` = 52,0 | 🟢 probable | |
| `7AA9` | tampon (= `7B78`) | t10 | `00F6` | 🟢 probable | |
| `7AAA` | départ radiateurs (= `7B75`) | t10 | `00EA` | 🟢 probable | |
| `7AAB`–`7AAC` | sondes absentes | t10 | `04F6` | 🟢 probable | |
| `7AAD` | = `7B7E` | t10 | `00AF` | 🟢 probable | |
| `7AB2` | **pression d'eau du circuit**, codée comme sur chaudière (bar × 5120, par pas de 0,1 bar) : elle suit la température de l'eau, 1,2 bar vers 20 °C, 1,3 vers 23, 1,4 vers 35, 1,5 vers 42, 1,6 vers 48 °C (3 069 relevés du 03 au 06/12) ; l'écran de la PAC affichait 1,3 bar à l'arrêt le 30/11 et 1,4 à 1,5 bar en chauffe le 03/12. Piste donnée par le tableur des mainteneurs | /5120 | `1A00` = 1,30 bar | 🟢 probable | pression (par `7ACE`) |
| `7AB3` | **demande de chauffe Z1** = bit 6 (`0x4000`) ; octet bas : `01` hors ECS, `1F` pendant la chauffe du ballon (03/12 22:14-22:45), `1D` ensuite jusqu'à la fin du boost Max (00:14) : bits `0x1C` = mode ECS Max demandé ?, bit `0x02` = ballon en chauffe ? (sur chaudière, le même champ passe de `05` à `07` en chauffe ECS, d'après le tableur des mainteneurs) | bits | `4001` | 🟢 probable | `pacDemandeChauffeZ1` (Connect actif) |
| `7ABA` | ambiante Z1 reçue du satellite | t10 | `00BF` = 19,1 | ✅ sûr | zone 1 |
| `7ABB`–`7ABC` | ambiantes Z2, Z3 (pas de zone) | t10 | `04F6` | 🟢 probable | |
| `7ABD` | **consigne d'eau Z1** (loi d'eau) | t10 | `00E1` = 22,5 | 🟢 probable | consigne de départ Z1 (Connect actif) |
| `7ABE`–`7ABF` | consignes d'eau Z2, Z3 (défaut 19,8) | t10 | `00C6` | 🟢 probable | |
| `7AC0` | consigne Z1 reçue du satellite | t10 | `008C` = 14,0 | ✅ sûr | zone 1 |
| `7AC3` | température extérieure | t10 | `0059` = 8,9 | 🟢 probable | extérieure |
| `7AC4` | ballon ECS (champ « ECS » de la chaudière) | t10 | `0208` | 🟢 probable | température ECS |
| `7AC5` | **tampon** (champ « CDC » du bloc Information) | t10 | `00F3` | 🟢 probable | `pacTemperatureTampon` sur `30.xx` ; sur `36.xx`, publié depuis `7B78` |
| `7AC6` | départ radiateurs (champ « départ Z1 », = `7B75`) | t10 | `00EA` | 🟢 probable | départ Z1 |
| `7AC7`–`7AC8` | départs Z2, Z3 | t10 | `04F6` | 🟢 probable | |
| `7AC9` | sonde côté frigorigène ? (= `7B7E`) | t10 | `00AF` | 🟢 probable | |
| `7ACA`–`7ACD` | fumées, puissances (sans objet sur PAC) | | `0000` | 🟢 probable | non publiés sur PAC |
| `7ACE` | = `7AB2` : **pression d'eau** (champ « pression » de la chaudière, même codage) | /5120 | `1A00` = 1,30 bar | 🟢 probable | pression (entité commune) |
| `7ACF` | = `7AB3` (champ « mode de fonctionnement ») | | `4001` | 🟢 probable | non publié |
| `7ADE`–`7ADF` | horloge de la PAC | horloge | `D33E 6B0E` | ✅ sûr | |
| `7AE0` | mode ECS (copie de `A0FC`) ; bit `0x02` de l'octet bas = **inertie B** du circuit (réglage SAV) | b | `0081` = Stop | ✅ sûr (inertie, mode ECS) | |
| `7AE1`–`7AE6` | copie des réglages des circuits 1, 3, 4 ; recopiée au passage du satellite (x0:11), pas tout de suite | | `4CEA 1432 4B0F 143C …` | ✅ sûr (circuit 1) · 🟢 probable (circuits 3, 4) | |
| `7AE7` | octet haut **heure de l'autocontrôle − 4** (`07` = 11:00, `09` = 13:00, `0B` = 15:00 ; copie `7BAD`) ; octet bas 3 ? | h / b | `0703` | ✅ sûr (haut) · ⬜ non décodé (bas) | |
| `7AE9`–`7AEA` | copies de `7955` et `7954` | | `0A14 FFCE` | ✅ sûr (`7AE9` haut) · 🟢 probable (reste) | |
| `7AF8`–`7AFB` | copie de `7BE0`–`7BE3` (versions des appareils associés) | | `0308 2700 027E 2101` | 🟢 probable | |
| `7AFC`–`7B17` | vide | | `FFFF` | ⬜ non décodé | |

## 0x7B70 – 0x7B8B : état (lu par la box toutes les 3 min)

| Adresse | Contenu | Codage | Exemple | Statut | Publié |
|---|---|---|---|---|---|
| `7B70` | bit 0 **compresseur** (reste à 1 ~2 min après l'arrêt), bit 1 **circulateur** ; bit 3 (`0B`) : levé au démarrage en chauffage quand la consigne de départ (`7B7B`) dépasse le tampon d'au moins 14 K (30/11-10/12 : 8 démarrages à 14,4-19,1 K, tous ; une centaine à 13,4 K ou moins, aucun), pendant 10 à 25 min ; encore levé quand le compresseur s'arrête, il reste figé jusqu'au démarrage suivant (octet haut `08`) ; en ECS levé une seule fois sur sept chauffes du ballon (04/12) ; pas de changement de fréquence visible (52 Hz aussi à 13 K d'écart) ; octet bas `02` | bits | `0302` | ✅ sûr (bits 0-1) · 🟢 probable (bit 3) | `pacCompresseur`, `pacCirculateur`, état PAC |
| `7B71` | sorties : `0x40` circulateur, `0x04` **sortie eau chaude** (levée pendant toute la chauffe du ballon et seulement là : 03/12 22:08-22:45 ; sert à `pacEcsEnCours` avec `7B7B` au-dessus du départ maxi) ; `0x08` vu une fois, au premier démarrage après deux jours d'arrêt (09/12 18:43) ; bit 13 (`2040`) vu 10 min le 05/12 à 18:43, circulateur en marche à 174 L/h, commande 0 %, pendant un réglage dans le menu SAV : sens inconnu | bits bas | `0044` | 🟢 probable | `pacEcsEnCours` |
| `7B72` | ? | | `0080` | ⬜ non décodé | |
| `7B73` | **mode ECS appliqué** : `E0` Max, `60` Eco, `40` Eco+, `00` Stop ; ~5 min après l'écriture de `A0FC` | b | `00E0` | ✅ sûr | `pacModeEcs` ; mode ECS en Connect passif |
| `7B74` | **débit condenseur** (L/h) | entier | `03D2` = 978 | ✅ sûr | `pacDebitCondenseur` |
| `7B75` | **départ vers les radiateurs** (la température de l'écran d'accueil de la PAC : 38,0 affiché 38 °C le 03/12 ; = `7AC6`) | t10 | `00EA` = 23,4 | ✅ sûr | départ Z1 (par `7AC6`) |
| `7B76` | ballon ECS bas (pas de sonde) | t10 | `04F6` | ✅ sûr | |
| `7B77` | **consigne tampon** = loi d'eau, « Consigne T tampon » du menu Info (25,4 affiché 25 le 30/11 à 20:21) ; ≈ Tc + 1,46 × (Tc − T ext), Tc = consigne d'ambiance du mode en cours (03/12) ; 34,57 − 1,574 × T ext relevé le 01/12 à consigne fixe | t10 | `00E7` = 23,1 | ✅ sûr | `pacConsigneTampon` |
| `7B78` | **« T tampon »** du menu Info de la PAC (41,4 affiché 41 le 03/12) ; eau chauffée par le condenseur | t10 | `00F6` | ✅ sûr | `pacTemperatureTampon` |
| `7B79` | **ballon ECS** | t10 | `020D` = 52,5 | ✅ sûr | température ECS (entité commune) |
| `7B7A` | ? | | `0000` | ⬜ non décodé | |
| `7B7B` | **consigne de départ** : = `7B77` en chauffage, 65,0 en ECS, 5,0 circuit arrêté | t10 | `00E7` | 🟢 probable | `pacConsigneDepart` |
| `7B7C` | sonde d'eau côté PAC (≈ départ, +0,3 K) | t10 | `00FA` | 🟢 probable | |
| `7B7D` | **retour d'eau du condenseur** : en marche, débit × (`7B78` − `7B7D`) × 1,163 intégré sur la journée = compteur `7B8E` (5,8 contre 6 kWh le 01/12) ; à l'arrêt, écart de 0,3 K | t10 | `00D7` = 21,5 | 🟢 probable | `pacTemperatureRetour`, `pacPuissanceThermique` (calculée) |
| `7B7E` | **liquide frigorigène côté module intérieur** : égal à l'eau du condenseur en marche, retombe vers 20 °C (température du local) dans l'heure qui suit l'arrêt | t10 | `00FF` | 🟢 probable | |
| `7B7F` | deux températures en °C entiers, proches l'une de l'autre : **refoulement du compresseur** (63-68 au démarrage, 86-91 en chauffage vers 47 °C d'eau, 99 / 102 en ECS), perdent ~35 K dans l'heure qui suit l'arrêt | h / b | `262A` = 38 / 42 | 🟢 probable | |
| `7B80` | deux **températures de l'unité extérieure** en °C (octets signés) : à l'arrêt elles suivent l'air extérieur (octet haut : r = 0,90, +0,8 K en moyenne sur 461 relevés du 03-04/12), en marche elles sont ~4 K plus froides (batterie de l'évaporateur qui prend la chaleur de l'air : 1 °C par 4-5 °C dehors). Octet haut : batterie extérieure probable ; octet bas : seconde sonde (aspiration ?). Le menu Info ne les affiche pas | h / b signés | `0101` | 🟢 probable | |
| `7B81` | octet haut, non signé : 0 au repos, monte après un démarrage (jusqu'à 255 en ECS) puis redescend, 0 à 4 en marche stable ; pas des degrés-minutes ; octet bas, signé : **troisième température de l'unité extérieure** (aspiration ?) : égale à `7B80` à l'arrêt (r = 0,92 avec son octet bas), 1 à 4 °C en marche, remonte jusqu'à 24 °C dans les 10 min qui suivent une chauffe du ballon | h / b | `0005` | 🟢 probable (bas) · ⬜ non décodé (haut) | |
| `7B82` | octet bas **fréquence du compresseur** (Hz) ; octet haut 0 à l'arrêt, 70 en marche par 2-5 °C dehors, 40 par 8-9 °C (vitesse du ventilateur × 10 tr/min ?) | h / b | `291E` = 41 / 30 Hz | 🟢 probable | `pacFrequenceCompresseur` |
| `7B83` | octet haut = **basse pression** du circuit frigorifique, bar relatifs × 10 (à l'arrêt = pression de saturation du R32 à l'extérieure, 0,97 × Psat + 0,33, écart moyen 0,09 bar sur 147 relevés ; 4,5 bar en ECS = évaporation vers −10 °C) ; octet bas 144 fixe à l'arrêt, 42-44 au démarrage, 62-124 à 52 Hz, 206-246 à 20-34 Hz (position du détendeur ?) | h / b | `6120` | 🟢 probable (haut) · ⬜ non décodé (bas) | |
| `7B84`–`7B89` | ? | | `0000` | ⬜ non décodé | |
| `7B8A` | **courant absorbé** (A, entier) | entier | `0014` = 20 | 🟢 probable | `pacCourant` |
| `7B8B` | bits 6-15 = **commande du débit condenseur en %**, « Cde débit cond. actuel » du menu Info (`08CD` = 35 × 64 + 13, affiché 035 le 30/11 à 20:21) : 33 à 36 % circulateur en marche, 0 à l'arrêt, 100 % pendant la calibration quotidienne (débit de 1 700 à 1 790 L/h) ; bits 0-5 : entier de 12 à 16 (13 au démarrage, 14 ou 15 ensuite, 16 en ECS), sens inconnu ; pas la tension secteur (r = −0,04 avec le compteur électrique) | bits | `08CD` | ✅ sûr (bits 6-15) · ⬜ non décodé (bits 0-5) | `pacCommandeDebit` |

## 0x7B8C – 0x7BA7 : horloge et compteurs du jour

| Adresse | Contenu | Codage | Exemple | Statut | Publié |
|---|---|---|---|---|---|
| `7B8C`–`7B8D` | horloge de la PAC | horloge | | ✅ sûr | |
| `7B8E` | **chaleur produite chauffage du jour** (kWh, remis à 0 à minuit et au redémarrage de la PAC : 05/12 à 16:20, comme tous les compteurs du jour) ; recoupé par le bilan débit × écart départ-retour | entier | `0005` | 🟢 probable | `pacChaleurChauffageJour` |
| `7B8F` | **chaleur produite ECS du jour** | entier | `0003` | 🟢 probable | `pacChaleurEcsJour` |
| `7B90` | **électricité chauffage du jour** (kWh, tronqué) : à 1,3 kWh près du compteur électrique de l'alimentation de la PAC, hors chauffe du ballon (04/12 : 10 contre 11,25 ; 06/12 : 9 contre 8,48 ; 09/12 : 2 contre 2,52 ; 10/12 : 12 contre 11,99), 0,8 à 1,2 kWh mesurés par unité | entier | `0001` | 🟢 probable | `pacElectriciteChauffageJour` |
| `7B91` | compteur du jour qui ne monte que pendant la chauffe du ballon, mais pas l'électricité ECS : 1 pour 2,44 kWh mesurés le 10/12, 1 pour 2,37 le 11/12, 2 pour 3,25 le 12/12, 4 pour 3,93 le 07/12 | entier | `0002` | ⬜ non décodé | |
| `7B92`–`7B95` | compteurs du jour inutilisés (refroidissement, appoint ?) | | `0000` | 🟢 probable | |
| `7B96` | compteur du jour qui ne monte qu'en chauffage : une partie de l'électricité de `7B90`, sans doute le compresseur sans les auxiliaires : chaque unité vaut 0,83 kWh au compteur électrique + 0,46 kW par heure de compresseur (10 intervalles du 06 au 10/12, écart résiduel 0,13 kWh), quand chaque unité de `7B90` vaut 0,97 kWh quelle que soit la durée de marche (20 intervalles) ; 7 le 04/12, 8 le 10/12 pour 12 de `7B90` ; aucun dégivrage vu | entier | `0003` | 🟢 probable | |
| `7B97` | **électricité ECS du jour** (kWh, tronqué) : égale à la partie entière du compteur électrique de l'alimentation de la PAC pendant la chauffe du ballon, 8 soirs sur 8 du 04 au 12/12 (3 pour 4,10 ; 3 pour 3,91 ; 2 pour 2,62 ; 3 pour 3,93 ; 2 pour 2,25 ; 2 pour 2,44 ; 2 pour 2,37 ; 3 pour 3,25 kWh) ; chaque unité k est franchie quand le compteur électrique est entre k − 0,1 et k + 0,4 kWh. Ce n'est pas le pendant de `7B96`, qui reste loin du compteur électrique en chauffage (3 pour 7,45 kWh le 06/12) | entier | `0003` | 🟢 probable | `pacElectriciteEcsJour` |
| `7B98`–`7B9E` | ? | | `0000`, `4000` | ⬜ non décodé | |
| `7B9F` | 19,8 °C (consigne par défaut) | t10 | `00C6` | 🟢 probable | |
| `7BA0` | **extérieure arrondie au degré** (pilote l'arrêt du chauffage) | t10 | `0050` = 8,0 | 🟢 probable | `pacTemperatureExterieureMoyenne` |
| `7BA1` | ambiante Z1 | t10 | | ✅ sûr | |
| `7BA2` | ambiante Z2 | t10 | `04F6` | 🟢 probable | |
| `7BA3` | consigne d'eau (= `7B77`) | t10 | | 🟢 probable | |
| `7BA4` | 19,8 °C | t10 | `00C6` | ⬜ non décodé | |
| `7BA5` | consigne Z1 | t10 | `008C` | 🟢 probable | |
| `7BA7` | Valeur extérieure observée sur la TEAMAO étudiée, adresse non renseignée sur certaines installations | t10 | `0059` = 8,9 | 🟢 probable | non utilisée ; l'extérieure est lue à `7AC3` |

## 0x7BA8 – 0x7BBB : réglages et compteurs

| Adresse | Contenu | Codage | Exemple | Statut | Publié |
|---|---|---|---|---|---|
| `7BA8` | octet bas, bits 5-7 = **résultat de la calibration du débit** : commande du circulateur = 32 + ce champ, en % (2 861 relevés sur 2 867 du 30/11 au 10/12 ; champ 1 avec 33 % affiché le 03/12, champ 3 avec 35 % affiché le 30/11) ; refait à chaque calibration : à l'heure de l'autocontrôle (11:03), ou plus tard si le compresseur tourne (04/12 à 19:23), le circulateur passe ~5 min à 100 % ; bit 0 = 1 ; octet haut 4 ? | h / b | `0441` | ✅ sûr (bits 5-7) · ⬜ non décodé (reste) | non publié |
| `7BA9`–`7BAA` | copie des réglages du circuit 1 (`7943`–`7944`), mise à jour au retour à l'écran d'accueil | | `4CEA 1432` | ✅ sûr | pente, départs mini / maxi |
| `7BAB`–`7BAC` | copie d'un circuit par défaut | | `4B0F 143C` | 🟢 probable | |
| `7BAD` | octet haut **heure de l'autocontrôle − 4** (copie de `7AE7`) ; octet bas signé : 0, −5 ou −10, change après certaines calibrations, sens inconnu | h / b | `0700` | ✅ sûr (haut) · ⬜ non décodé (bas) | `pacHeureAutocontrole` |
| `7BAE` | 130 en permanence : **pas la pression** (la PAC affiche 1,4 à 1,5 bar le 03/12 ; la pression est en `7AB2` / `7ACE`) | entier | `0082` | ⬜ non décodé | |
| `7BAF`–`7BB2` | ? | | `50C0 0380 25DA 1C00` | ⬜ non décodé | |
| `7BB3` | bits 3-12 = **temps de réchauffage ECS** en minutes, « Temps réchauffage ECS » du menu Info (`6200` = 64 min, affiché 064 le 30/11 à 20:21) : remis au départ de la chauffe du ballon, +1 par minute de chauffe, puis garde la durée jusqu'à la chauffe suivante (8 chauffes du 30/11 au 09/12, à 1-3 min près de la sortie eau chaude de `7B71`) ; bits 13-15 = 3 | bits | `6200` | ✅ sûr (bits 3-12) · ⬜ non décodé (bits 13-15) | `pacTempsRechauffageEcs` |
| `7BB4` | −5,0 °C (= `7954`) | t10 | `FFCE` | 🟢 probable | |
| `7BB5` | copie de `7955` : octet haut anti courts cycles (min) | h / b | `0A14` | ✅ sûr (haut) | `pacAntiCourtsCycles` |
| `7BB6` | `0033` constant (« Propreté filtre 3/3 » du menu Info, un quartet par chiffre ? non vérifié) | | `0033` | ⬜ non décodé | |
| `7BB7` | **marche du compresseur du jour, en dizaines de minutes** (tronqué, 0 à minuit) : 14 pour 139 min mesurées à la prise le 01/12, 17 pour 175 min le 02/12 | entier | `000B` | 🟢 probable | `pacMarcheCompresseurJour` (min) |
| `7BB9` | **minutes de production ECS du jour** (6, 26, 46, 57 pendant la chauffe de 22:07-23:08, 0 à minuit) | entier | `0039` | 🟢 probable | `pacProductionEcsJour` (min) |
| `7BBB` | ? | | `6390` | ⬜ non décodé | |

## 0x7BC4 – 0x7BFB : divers

| Adresse | Contenu | Codage | Exemple | Statut | Publié |
|---|---|---|---|---|---|
| `7BC4`–`7BCB` | vide | | `0000` | ⬜ non décodé | |
| `7BCC`, `7BCD`, `7BD0` | constants sur deux jours (compteurs de longue durée ?) | entier | 4177, 3391, 2457 | 🟢 probable | |
| `7BD2` | ? | | `00E6` | ⬜ non décodé | |
| `7BD3`–`7BDF` | ? (souvent `0000` / `4000`) | | | ⬜ non décodé | |
| `7BE0`–`7BE3` | **versions des appareils associés**, deux mots par appareil : (version corrective, identifiant) puis (version majeure, mineure), disposition relevée sur chaudière par les mainteneurs (`7AF8`–`7AFD` : satellite, sonde extérieure, Connect) ; ici satellite `08` en 27.00.03 et box Connect `7E` en 21.01.02 (01/12), `FF7E FFFF` depuis que le module tient le rôle du Connect (pas de version) | octets | `0308 2700 027E 2101` | 🟢 probable | |
| `7BF0`–`7BF4` | ? | | `3404 FF01 6502 0000 0116` | ⬜ non décodé | |
| `7BF5` | compteur (`36` → `37` lors de la calibration du 01/12 11:01 ?) | entier | `0037` | 🟢 probable | |

## 0x9C40 – 0x9C5A, 0xA029 – 0xA09B, 0xA0F0 – 0xA104 ; mémoire du satellite 0xA154 – 0xA16A

| Adresse | Contenu | Codage | Exemple | Statut | Publié |
|---|---|---|---|---|---|
| `9C54`–`9C57` | date et heure, état et jour (copie de `A02B`–`A02E`) | BCD | | ✅ sûr | |
| `9C58`–`9C59` | identifiant réseau radio (NetworkID) de l'installation | octets | — | ✅ sûr | |
| `9C5A` | identifiant radio de l'appareil (`84` = la PAC) | b | `0084` | 🟢 probable | |
| `A029` | température extérieure | t10 | | ✅ sûr | extérieure |
| `A02B`–`A02D` | date et heure | BCD | `26 12 01 22 07 48` | ✅ sûr | |
| `A02E` | **état** : `28` chauffage actif, `20` chauffage arrêté par la PAC (au-dessus d'environ 8,8 °C dehors, reprise sous 7 °C), `24` hors gel contact sec ; octet bas = jour | h / b | `2802` | 🟢 probable | état et anomalie PAC |
| `A02F` | ambiante Z1 (écrite par le satellite) | t10 | | ✅ sûr | zone 1 |
| `A030` | consigne Z1 | t10 | | ✅ sûr | zone 1 |
| `A031` | mode Z1 (`05` confort, `00` réduit, `10` hors gel, `2x` auto / dérogation) | b | | ✅ sûr | zone 1 |
| `A034` | ambiante Z2 | t10 | `04F6` | 🟢 probable | |
| `A039`–`A03C` | ? | | `4000` | ⬜ non décodé | |
| `A03E`–`A044` | seconde copie du bloc satellite, décalée de `0x1A` : `A043` = extérieure (= `A029` au passage du satellite), le reste vide (`04F6` / `0000`, pas de zone 2) ; les autres valeurs vues étaient des réponses mal associées | t10 | `0059` | 🟢 probable | |
| `A045`–`A048` | date, heure, état (copie) | BCD | | 🟢 probable | |
| `A05D`–`A05E` | champs chaudière sans objet | | `00C6 04F6` | 🟢 probable | |
| `A063`–`A08B` | consommations mensuelles de la chaudière : vides sur PAC | | `0000` | 🟢 probable | non lues sur PAC |
| `A095`, `A097`, `A099`, `A09B` | 1760, 16, 1980, 19 | entier | | ⬜ non décodé | |
| `A0FC` | **mode ECS** écrit par la box : `B9` Max, `99` Eco, `91` Eco+, `81` Stop (écrit ~10 s après l'API) | b | `0081` | ✅ sûr | mode ECS |
| `A0FD`–`A103` | numéro de série | ASCII | — | 🟢 probable | |
| `A104` | vide | | `FFFF` | ⬜ non décodé | |
| `A154`–`A16A` | mémoire **du satellite** Z1, pas de la PAC (lue à travers la PAC par une trame `17`, voir Comportements observés ; une lecture `03` adressée à la PAC est refusée) : réglages Confort / Réduit / Hors gel ((v+50)/10 °C), sélecteur, options, programme 7 × 6 octets | octets | `5A7D 5A06 0100 …` | ✅ sûr | zone 1 |

## Couverture

**Règle de lecture** : la PAC répond à une lecture (type `03`) seulement si toute la plage demandée est dans une
zone lisible ; sinon elle répond `83 02`. Exemples du 04/12 : `9C40` × 24 mots lu, `9C40` × 28 refusé ; `7533` × 2
lu, `7534` × 20 refusé ; `A16B` × 1 refusé. Écritures (type `17`) au nom du satellite essayées : acceptées en
`A02F` (ambiante), `A030` (consigne), `A031` (mode) et `A0FC` (mode ECS), refusées (`97 02`) en `7943` (réglages du
circuit 1, qui ne se changent que sur l'écran de la PAC) ; les autres adresses n'ont pas été essayées.

Balayages : le 02/12, une adresse sur 8 (lecture d'un mot) de `0x7000` à `0x7FFF` et de `0x9800` à `0xA3FF` ; le
03/12, le reste de la mémoire (`0x0000`–`0x6FFF`, `0x8000`–`0x97FF`, `0xA400`–`0xFFFF`) par blocs de 28 mots
jointifs, 2 088 lectures, toutes refusées. Le 04/12, un balayage mot par mot de `0x7000`–`0x7FFF` et
`0x9800`–`0xA3FF` (7 168 lectures ; les 75 adresses restées sans réponse, relues le 05/12 : `7AD5`, `7AE5`, `7B0F`, `7BB0` et
`7BF4`, dans les zones, sont lisibles, les autres refusées ; `7AA8`, refusé une fois le 04/12, est lisible) donne les
seules zones lisibles de la PAC : `7531`–`7544`, `7919`–`7965`, `7AA8`–`7B17`, `7B70`–`7BFB`, `9C40`–`9C5A`,
`A029`–`A09B` et `A0F0`–`A104`. Aucune autre zone, même d'un seul mot.

Non trouvés dans la mémoire lisible : historique des anomalies et des pressions, consommations mensuelles, réglages ECS Boost, période de l'antilégionelle (sa
prochaine date est en `793A`), eco circulateur et dégivrage préférentiel. Dégivrage et appoint électrique en cours : pas encore observés (pas de
nuit assez froide, batterie extérieure restée au-dessus de 0 °C).

## Réglages SAV (menu Réglages, essais du 03/12)

Changés un par un puis remis, sauf l'anti courts cycles, passé à 20 min le 05/12 ; la PAC recopie ses réglages
dans `7AE0`–`7AFB` et `7BA8`–`7BBB` quand on revient à son écran d'accueil (ou au passage suivant du satellite).
Le reste est revenu à l'identique.

| Réglage (valeur d'origine) | Où | Statut |
|---|---|---|
| Appoint chauffage › anti courts cycles (10 min) | `7955` octet haut, copies `7AE9` et `7BB5` : `0A` → `14` à 20 min | ✅ sûr |
| Autocontrôle (11:00, par pas de 2 h) | `7AE7` octet haut = heure − 4 (copie `7BAD`) : `07`, `09` à 13:00, `0B` à 15:00 | ✅ sûr |
| Régulation chauffage › circuit principal › inertie (Standard) | `7AE0` bit `0x02` de l'octet bas (`81` → `83` en inertie B) | ✅ sûr |
| Régulation chauffage › circuit principal › Marche Chauffage (3) | `7943` octet haut bit `0x20` (copies `7AE1`, `7BA9`) à 4 ; codage des autres valeurs inconnu | 🟢 probable |
| Eco circulateur (Actif), dégivrage préférentiel (tampon interne), antilégionelle (7 jours), ECS Boost (22:00) | aucune trace dans la mémoire lisible en radio | non trouvé |

L'autocontrôle de 11:00 est la « calibration » vue le 01/12 à 11:01 (débit de 1716 L/h circulateur « arrêté ») ;
l'ECS Boost de 22:00 lance la chauffe du ballon de 22:05. Valeurs usine : jamais.

## Comportements observés

- **Loi d'eau** (mode « température extérieure seule ») : `7B77` ≈ Tc + 1,46 × (Tc − T ext), Tc étant la
  consigne d'ambiance du mode en cours. Relevés du 03/12 : Hors Gel 14 °C, ext 10,0 → 19,8 ; Confort 19 °C, ext
  10,0 → 32,4 et ext 13,1 → 27,8 ; Confort 24 °C, ext ≈ 13 → 40,1, appliqué à la lecture suivante (cloud).
  Monter la consigne Confort relève donc l'eau ; l'ambiante mesurée ne la change pas. Une ambiante sous la
  consigne lève la demande de chauffe (`7AB3` bit 6) et le compresseur démarre dans les 3 minutes.
- **Arrêt du chauffage par la PAC** : `A02E` passe à `20`, `7B7B` à 5,0, circulateur coupé, au passage du
  satellite quand l'extérieure dépasse environ 8,8 °C ; reprise sous 7,0 °C.
- **Hors Gel par temps froid** (nuit du 02 au 03/12, régulation « extérieure seule », mode Hors Gel) : PAC
  arrêtée toute la nuit (`7B70` = `00`, `7B7B` = 5,0) avec une extérieure de 6,1 à 7,4 °C ; seule la chauffe du
  ballon de 22 h 05 a tourné (état `03`, sans le bit 3).
- **Cycles courts** : la moitié des marches durent 3 min 15 – 3 min 30.
- **Calibration probable** (01/12 11:01) : 2 min sous la veille électrique, débit de 1716 L/h circulateur
  « arrêté », puis `7BF5` + 1, `7BA8` bit `0x20` et `7B8B` bit `0x40` à 0.
- **Rafraîchissement** : la PAC ne met à jour `0x7B70` qu'environ toutes les 5 minutes (lectures toutes les
  30 s identiques entre deux mises à jour) ; la box le lit toutes les 3 minutes, le module actif à
  l'intervalle réglé dans les paramètres (150 s par défaut).
- **Écriture au nom du satellite** : `0xA0FC` (mode ECS) accepté et appliqué en `0x7B73` environ 5 minutes
  plus tard ; `0x7943` (réglages du circuit 1) refusé (réponse `0x97`, code `02`).
