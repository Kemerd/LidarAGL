# Glasair III flight profile

This is the profile the full-sortie simulation of the LidarAGL flies (card T3). Every number has one source in its row and appears nowhere else.

## Speeds

| Item | mph | kt | Source |
| --- | --- | --- | --- |
| Final approach speed | 95 to 100 | 83 to 87 | D-073 (owner's POH) |
| Vle / Vlo, maximum gear extended and operating | 140 | 122 | D-073 (owner's POH) |
| Vfe, maximum flap extension | 120 | 104 | D-073 (owner's POH) |
| Vy, best rate of climb | 130 | 113 | D-073 (owner's POH) |
| Vx, best angle of climb | 100 | 87 | D-073 (owner's POH) |
| Vso, stall flaps down, gross | 78 | 68 | D-073 (owner's POH) |
| Vso, stall flaps down, solo | 70 | 61 | D-073 (owner's POH) |
| Vs, stall clean, solo | 74 | 64 | D-073 (owner's POH) |

## Pattern procedure

| Phase | Speed (kt) | Height | Configuration | Source |
| --- | --- | --- | --- | --- |
| Takeoff and climb | 113 | climbing to pattern altitude | gear up after positive rate | D-073 (owner) |
| Downwind | 110 | level at pattern altitude | gear up | D-073 (owner) |
| Before base | 100 | level at pattern altitude | gear down below 120 kt, before turning base | D-073 (owner) |
| Base | 90 | level at pattern altitude | gear down | D-073 (owner) |
| Final | 84 | all the descent from pattern altitude to the runway | gear down | D-073 (owner) |

## Sink rates

| Case | Rate (ft/min) | Source |
| --- | --- | --- |
| Normal approach | 2000 | owner, 2026-09-22 ("glasair 3 can approach at like 2000 fpm") |
| Gear down at idle | 3500 to 4000 | owner, 2026-09-22 |
| Firmware design limit every rate rule must hold to | 6000 | owner, 2026-09-22 ("ideally we support any descent rate") |

## The sortie

1. Power-up on the ramp (the unit boots on the ground)
2. Taxi a few metres
3. Takeoff and climb to pattern altitude
4. A full pattern and a full-stop landing
5. Taxi back
6. Takeoff, pattern, touch-and-go
7. Pattern, go-around
8. Pattern, full-stop landing
9. Taxi back and park

## Not from the POH

- Pattern altitude 1000 ft above ground: simulation's choice
- Flare starts at 20 ft: simulation's choice
- Go-around starts at 100 ft from a 2000 ft/min final, 150 ft from a 3750 ft/min final: simulation's choice. At
  3750 ft/min the softest pull-up the simulation flies (0.5 g, 16 ft/s²) loses 122 ft, so a go-around begun at
  100 ft would meet the runway.
- Touch-and-go ground roll about 5 s: simulation's choice