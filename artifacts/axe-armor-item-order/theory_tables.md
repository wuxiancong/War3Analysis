## Theory tables

### Axe level armor / HP / EHP / +1 armor marginal

| Lv | AGI | Armor | Red% | HP | EHP | +1arm Δred% | +1arm ΔEHP | +3arm(RoP) ΔEHP | EHP w/ RoP |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | 20.0 | 1.80 | 9.75% | 625 | 692 | 4.636% | 37.5 | 112.5 | 805 |
| 2 | 22.2 | 2.11 | 11.23% | 672 | 758 | 4.489% | 40.4 | 121.0 | 879 |
| 3 | 24.4 | 2.42 | 12.66% | 720 | 824 | 4.349% | 43.2 | 129.6 | 954 |
| 4 | 26.6 | 2.72 | 14.05% | 768 | 893 | 4.215% | 46.1 | 138.2 | 1031 |
| 5 | 28.8 | 3.03 | 15.39% | 815 | 963 | 4.088% | 48.9 | 146.7 | 1110 |
| 6 | 31.0 | 3.34 | 16.69% | 862 | 1035 | 3.966% | 51.8 | 155.2 | 1191 |
| 7 | 33.2 | 3.65 | 17.96% | 910 | 1109 | 3.849% | 54.6 | 163.8 | 1273 |
| 8 | 35.4 | 3.96 | 19.18% | 958 | 1185 | 3.738% | 57.5 | 172.3 | 1357 |

### Camp expected DPS vs Axe (Stout on) and RoP savings

| Camp | Lv | DPS noRoP | DPS +RoP | Saved HP/s | vs RoR +2HP/s | Tranq armor DPS (+4) |
|---|---:|---:|---:|---:|---|---:|
| B5 | 1 | 23.0 | 19.8 | 3.2 | armor>RoR | 18.9 |
| B5 | 3 | 22.3 | 19.2 | 3.0 | armor>RoR | 18.4 |
| B5 | 5 | 21.6 | 18.7 | 2.9 | armor>RoR | 17.9 |
| B5 | 7 | 20.9 | 18.2 | 2.7 | armor>RoR | 17.5 |
| E5 | 1 | 18.8 | 15.5 | 3.2 | armor>RoR | 14.7 |
| E5 | 3 | 17.9 | 15.0 | 2.9 | armor>RoR | 14.2 |
| E5 | 5 | 17.2 | 14.5 | 2.7 | armor>RoR | 13.7 |
| E5 | 7 | 16.6 | 14.0 | 2.6 | armor>RoR | 13.3 |
| I5 | 1 | 34.0 | 28.1 | 5.9 | armor>RoR | 26.5 |
| I5 | 3 | 32.6 | 27.1 | 5.6 | armor>RoR | 25.5 |
| I5 | 5 | 31.3 | 26.1 | 5.2 | armor>RoR | 24.6 |
| I5 | 7 | 30.1 | 25.2 | 4.9 | armor>RoR | 23.8 |
| F5 | 1 | 18.8 | 15.5 | 3.2 | armor>RoR | 14.7 |
| F5 | 3 | 17.9 | 15.0 | 2.9 | armor>RoR | 14.2 |
| F5 | 5 | 17.2 | 14.5 | 2.7 | armor>RoR | 13.7 |
| F5 | 7 | 16.6 | 14.0 | 2.6 | armor>RoR | 13.3 |
| W5 | 1 | 34.0 | 28.1 | 5.9 | armor>RoR | 26.5 |
| W5 | 3 | 32.6 | 27.1 | 5.6 | armor>RoR | 25.5 |
| W5 | 5 | 31.3 | 26.1 | 5.2 | armor>RoR | 24.6 |
| W5 | 7 | 30.1 | 25.2 | 4.9 | armor>RoR | 23.8 |

### Cumulative 60s–360s (fight 30% / rest-or-walk 70%)

Saved HP from RoP = fight_frac × Σ saved_dps × dt; RoR HP = uptime_frac × 2 × dt (assume not full HP 55% of non-fight).

| Order | RoP@ | RoR@ | Boots@ | RoP save HP | RoR gain HP | Boots before 2:51? |
|---|---:|---:|---:|---:|---:|---|
| A Boots→RoP→RoR | 200 | 280 | 130 | 161 | 88 | yes |
| B RoR→Boots→RoP | 280 | 90 | 200 | 84 | 297 | NO (miss 2:51 stack MS) |
| C RoP→RoR→Boots | 70 | 160 | 280 | 274 | 220 | NO (miss 2:51 stack MS) |