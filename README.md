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

## Licens

GPLv3 — se [LICENSE](LICENSE).
