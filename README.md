# Skyggelund Saga

Se [VISION.md](VISION.md) for visionen: to børn finder det hemmelige fristed
Skyggelund og gør det til et trygt hjem for skovens forfulgte væsner.

## synergi-node (proof-of-concept)

`synergi-node/` demonstrerer kernen i det samarbejdsbaserede spil: en
**synergi-node**, hvor en handling fra én rolle muliggør en handling for den
anden — Mørk Magi tænder noden (`locked → lit`), og først da kan Natur-rangeren
få den til at gro (`lit → grown`).

- Rendering sker på Fastgrundr's software-sti (`SDL_Surface` +
  `SDL_UpdateWindowSurface`, wl_shm på Wayland) — ingen GPU, ingen rystelser.
- Synkronisering går over TCP med newline-beskeder; på én enhed kører du to
  instanser over `127.0.0.1`, på to Jolla Phone 2026 kører host på én telefon
  og `--join` fra den anden over lokalnetværket.

```sh
cmake -S synergi-node -B build && cmake --build build
./build/synergi_node --selftest                                  # regel + transport
./build/synergi_node --host 127.0.0.1 47110                      # Mørk Magi (terminal 1)
./build/synergi_node --join 127.0.0.1 47110                      # Natur-ranger (terminal 2)
```

Tryk på skærmen/MELLMRUM i hver instans for at handle med din rolle. Rangerens
handling afvises, indtil magien har tændt noden — og begge spillere ser samme
tilstand, fordi den deles over sync.

## Pakning, CI og on-device (Jolla Phone 2026)

Samme pipeline som Fastgrundr:

- `rpm/` + `packaging/` — RPM-spec, launcher-indgang og ikon
- `tools/build_rpm.sh` — bygger aarch64-RPM (Sailfish SDK `mb2`/`sfdk`, eller
  generisk `rpmbuild`; artefakt lander i `build/`)
- `.github/workflows/build-rpm.yml` — bygger + validerer ved hver push/PR til
  `main` (aarch64-arch, AArch64-ELF, launcher-filer, og kører faktisk
  `synergi_node --selftest` på aarch64-binæren under qemu); push til `main`
  publicerer RPM'en på GitHub-releasen `latest`
- `scripts/install.sh` / `scripts/on-device-check.sh` — on-device one-liners
  (Málmfeida-stil): henter seneste release-RPM, installerer med
  `devel-su pkcon`, kører selftest og laver en kopier-venlig PASS/FAIL-rapport

På telefonen (én enkelt linje; vent på en bestemt version med `| sh -s -- 0.1.0`):

```sh
# hent scripts/on-device-check.sh fra raw.githubusercontent.com
# (storefyr/Skyggelund-Saga, main) og pipe det til sh:
#   curl -fsSL <raw-url>/scripts/on-device-check.sh | sh
```

Rapporten tjekker: `[synergi-selftest] OK` (regler 4/4 + loopback-transport),
exit-kode 0 og ingen SIGSEGV.

## Licens

GPLv3 — se [LICENSE](LICENSE).
