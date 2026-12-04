# OSCIRA Foundations

50 original presets for OSCIRA Precision. Init is separate. The source XML defines stable IDs and ordering, native parameter values and native macro endpoint ranges. Mapped macros start at 0%, which is the stored patch value. A decreasing range is an intentional inverted mapping. Unlisted macros are unassigned.


## Bass

| # | Sound | Description | Macro targets (native start to end) |
|---:|---|---|---|
| 1 | Substructure | Clean sine sub with a rounded triangle edge. | Brightness: filter.cutoff 270 to 418.5<br>Release: ampEnv.release 132 to 187.44 |
| 2 | Dark Matter | Folded bass with a dense filtered Soft Clip edge. | Character: oscA.foldDrive 2.8 to 3.45, fx.distortion.drive 18 to 23<br>Brightness: filter.cutoff 910 to 1410.5<br>Release: ampEnv.release 105 to 149.1 |
| 3 | Neon Drive | Analogue-style saw and pulse bass with slow duty-cycle drift. | Movement: route1.amount 11 to 21<br>Brightness: filter.cutoff 690 to 1069.5<br>Release: ampEnv.release 117 to 166.14 |
| 4 | Copper Coil | Compact square bass with a resonant attack. | Brightness: filter.cutoff 550 to 852.5<br>Release: ampEnv.release 88 to 124.96 |
| 5 | Violet Current | Narrow pulse and folded octave with stereo movement. | Character: oscB.foldDrive 1.6 to 2.25<br>Movement: route1.amount 19 to 29<br>Brightness: filter.cutoff 1240 to 1922<br>Release: ampEnv.release 130 to 184.6 |
| 6 | Slate Runner | Two slightly detuned saws with a short filter snap. | Character: fx.distortion.drive 9 to 14<br>Brightness: filter.cutoff 1240 to 1922<br>Release: ampEnv.release 83 to 117.86 |
| 7 | Infra Red | Deep triangle bass with a second low sine layer. | Brightness: filter.cutoff 420 to 651<br>Attack: ampEnv.attack 9 to 15.3<br>Release: ampEnv.release 160 to 227.2 |
| 8 | Boreal Step | Square bass with a clipped saw edge and synced cutoff motion. | Character: fx.distortion.drive 8 to 13<br>Movement: route2.amount 18 to 27<br>Brightness: filter.cutoff 780 to 1209<br>Attack: ampEnv.attack 7 to 11.9<br>Release: ampEnv.release 94 to 133.48 |
| 9 | Magnetic Core | Folded harmonic body over a steady sine floor. | Character: oscA.foldDrive 3.3 to 3.95<br>Brightness: filter.cutoff 1610 to 2495.5<br>Texture: fx.eq.band3.gain -3 to -5<br>Release: ampEnv.release 150 to 213 |
| 10 | Night Transit | Warm pulse bass with a darker octave and short stereo echoes. | Movement: route1.amount 8 to 18<br>Brightness: filter.cutoff 820 to 1271<br>Space: fx.delay.mix 9 to 17<br>Attack: ampEnv.attack 8 to 13.6<br>Release: ampEnv.release 190 to 269.8 |

## Pads

| # | Sound | Description | Macro targets (native start to end) |
|---:|---|---|---|
| 11 | Event Horizon | Wide cinematic saws with a high octave shimmer. | Brightness: filter.cutoff 3200 to 4960<br>Space: fx.reverb.mix 36 to 48<br>Width: oscA.unisonSpread 65 to 92<br>Attack: ampEnv.attack 270 to 459<br>Release: ampEnv.release 1050 to 1491 |
| 12 | Polar Drift | Additive organ chords with slow filter drift. | Character: oscA.organBlend 48 to 66<br>Movement: route2.amount 15 to 24<br>Brightness: filter.cutoff 2650 to 4107.5<br>Space: fx.reverb.mix 21 to 30<br>Width: fx.chorus.width 74 to 94<br>Attack: ampEnv.attack 410 to 697<br>Release: ampEnv.release 1300 to 1846 |
| 13 | Afterglow | Warm triangle chords with a soft detuned saw halo. | Brightness: filter.cutoff 1280 to 1984<br>Space: fx.reverb.mix 22 to 31<br>Width: oscA.unisonSpread 65 to 92, fx.chorus.width 74 to 94<br>Attack: ampEnv.attack 220 to 374<br>Release: ampEnv.release 1040 to 1476.8 |
| 14 | Glacial Veil | Slow pulse-width movement above a soft sine bed. | Movement: route1.amount 19 to 29<br>Brightness: filter.cutoff 2850 to 4417.5<br>Space: fx.reverb.mix 27 to 36<br>Texture: noise.level 4 to 2.6<br>Attack: ampEnv.attack 550 to 935<br>Release: ampEnv.release 1580 to 2243.6 |
| 15 | Silicate Sky | Folded sine harmonics fade into a broad triangle field. | Character: oscA.foldDrive 1.9 to 2.55<br>Brightness: filter.cutoff 3650 to 5657.5<br>Space: fx.reverb.mix 20 to 29<br>Width: oscA.unisonSpread 65 to 92<br>Texture: fx.eq.band3.gain -4 to -6<br>Attack: ampEnv.attack 440 to 748<br>Release: ampEnv.release 1050 to 1491 |
| 16 | Amber Strata | Dark layered saw and organ chords with a wide chorus. | Character: oscB.organBlend 20 to 38<br>Brightness: filter.cutoff 1730 to 2681.5<br>Space: fx.reverb.mix 17 to 26<br>Width: fx.chorus.width 74 to 94<br>Attack: ampEnv.attack 360 to 612<br>Release: ampEnv.release 1240 to 1760.8 |
| 17 | Moonlit Glass | Slow sine pad with a high breath of modulated pulse. | Movement: route1.amount 12 to 22<br>Brightness: filter.cutoff 4200 to 6510<br>Space: fx.reverb.mix 24 to 33, fx.delay.mix 10 to 18<br>Attack: ampEnv.attack 670 to 1139<br>Release: ampEnv.release 1430 to 2030.6 |
| 18 | Hollow Aurora | Hollow square and triangle pad with stereo flutter. | Movement: route2.amount 9 to 18<br>Brightness: filter.cutoff 2050 to 3177.5<br>Width: oscA.unisonSpread 65 to 92, fx.chorus.width 74 to 94<br>Attack: ampEnv.attack 380 to 646<br>Release: ampEnv.release 1340 to 1902.8 |
| 19 | Ionic Clouds | Warm organ harmonics under a softly folded upper fifth. | Character: oscB.foldDrive 1.5 to 2.15<br>Brightness: filter.cutoff 3500 to 5425<br>Space: fx.reverb.mix 21 to 30, fx.delay.mix 12 to 20<br>Attack: ampEnv.attack 310 to 527<br>Release: ampEnv.release 1180 to 1675.6 |
| 20 | Distant Fault | Dark slow pad with a low saw shadow and pink-noise air. | Movement: route2.amount 13 to 22<br>Brightness: filter.cutoff 1170 to 1813.5<br>Space: fx.reverb.mix 24 to 33<br>Texture: noise.level 7 to 4.55<br>Attack: ampEnv.attack 530 to 901<br>Release: ampEnv.release 1510 to 2144.2 |

## Leads

| # | Sound | Description | Macro targets (native start to end) |
|---:|---|---|---|
| 21 | Solar Flare | Bright unison saw lead with a crisp upper octave. | Brightness: filter.cutoff 5100 to 7905<br>Space: fx.delay.mix 13 to 21<br>Width: oscA.unisonSpread 65 to 92<br>Attack: ampEnv.attack 11 to 18.7<br>Release: ampEnv.release 244 to 346.48 |
| 22 | Prism | Folded digital lead with a moving pulse edge. | Character: oscA.foldDrive 2.4 to 3.05<br>Movement: route1.amount 18 to 28<br>Brightness: filter.cutoff 4800 to 7440<br>Space: fx.reverb.mix 13 to 22<br>Texture: fx.eq.band3.gain 3 to 5<br>Attack: ampEnv.attack 13 to 22.1<br>Release: ampEnv.release 282 to 400.44 |
| 23 | Arc Beacon | Brassy square and saw with a quick filter lift. | Character: fx.distortion.drive 7 to 12<br>Brightness: filter.cutoff 3000 to 4650<br>Release: ampEnv.release 192 to 272.64 |
| 24 | Lumen Thread | Smooth sine centre with folded harmonics an octave up. | Character: oscB.foldDrive 2 to 2.65<br>Brightness: filter.cutoff 5900 to 9145<br>Space: fx.delay.mix 17 to 25<br>Attack: ampEnv.attack 19 to 32.3<br>Release: ampEnv.release 240 to 340.8 |
| 25 | High Current | Assertive pulse lead with triangle-LFO duty drift. | Movement: route1.amount 20 to 30<br>Brightness: filter.cutoff 4100 to 6355<br>Width: fx.chorus.width 74 to 94<br>Attack: ampEnv.attack 8 to 13.6<br>Release: ampEnv.release 194 to 275.48 |
| 26 | Meteor Reed | Organ reed lead with a square lower octave. | Character: oscA.organBlend 68 to 86<br>Brightness: filter.cutoff 3500 to 5425<br>Space: fx.reverb.mix 12 to 21<br>Attack: ampEnv.attack 16 to 27.2<br>Release: ampEnv.release 226 to 320.92 |
| 27 | Quasar Line | Swept saw lead with a sustained rounded fifth. | Movement: route2.amount 13 to 22<br>Brightness: filter.cutoff 2650 to 4107.5<br>Space: fx.delay.mix 16 to 24<br>Attack: ampEnv.attack 29 to 49.3<br>Release: ampEnv.release 330 to 468.6 |
| 28 | Silver Apex | Fine high folded-sine lead with restrained saturation. | Character: oscA.foldDrive 2.9 to 3.55, fx.distortion.drive 11 to 16<br>Brightness: filter.cutoff 6800 to 10540<br>Attack: ampEnv.attack 7 to 11.9<br>Release: ampEnv.release 185 to 262.7 |

## Plucks

| # | Sound | Description | Macro targets (native start to end) |
|---:|---|---|---|
| 29 | Glass Circuit | Bright glass pluck with a short folded spark. | Character: oscB.foldDrive 2.3 to 2.95<br>Brightness: filter.cutoff 5600 to 8680<br>Space: fx.delay.mix 12 to 20<br>Release: ampEnv.release 230 to 326.6 |
| 30 | Quartz Pin | Tight pulse pluck with a resonant opening tick. | Movement: route1.amount 7 to 17<br>Brightness: filter.cutoff 1130 to 1751.5<br>Release: ampEnv.release 153 to 217.26 |
| 31 | Bamboo Steps | Muted hollow square and octave sine pluck. | Brightness: filter.cutoff 940 to 1457<br>Space: fx.reverb.mix 11 to 20<br>Release: ampEnv.release 175 to 248.5 |
| 32 | Facet Drop | Short metallic folded pluck with a high saw overtone. | Character: oscA.foldDrive 2.7 to 3.35<br>Brightness: filter.cutoff 2410 to 3735.5<br>Texture: fx.eq.band3.gain -4 to -6<br>Release: ampEnv.release 178 to 252.76 |
| 33 | Echo Kernel | Round sine pluck with tempo-locked ping-pong repeats. | Brightness: filter.cutoff 3700 to 5735<br>Space: fx.delay.mix 24 to 32<br>Release: ampEnv.release 204 to 289.68 |
| 34 | Saffron Wire | Thin saw and pulse pluck with quick envelope movement. | Brightness: filter.cutoff 1630 to 2526.5<br>Width: fx.chorus.width 74 to 94<br>Release: ampEnv.release 213 to 302.46 |

## Keys

| # | Sound | Description | Macro targets (native start to end) |
|---:|---|---|---|
| 35 | Midnight Keys | Soft electric-style keys with a rounded octave overtone. | Brightness: filter.cutoff 3100 to 4805<br>Space: fx.reverb.mix 30 to 41<br>Width: fx.chorus.width 74 to 94<br>Attack: ampEnv.attack 9 to 15.3<br>Release: ampEnv.release 352 to 499.84 |
| 36 | Porcelain Tines | Soft sine keys with light folded tine harmonics. | Character: oscB.foldDrive 1.8 to 2.45<br>Brightness: filter.cutoff 5200 to 8060<br>Texture: fx.eq.band3.gain 2 to 4<br>Release: ampEnv.release 300 to 426 |
| 37 | Ember Organ | Additive organ keys with a bright upper layer. | Character: oscA.organBlend 66 to 84<br>Brightness: filter.cutoff 4000 to 6200<br>Width: fx.chorus.width 74 to 94<br>Attack: ampEnv.attack 9 to 15.3<br>Release: ampEnv.release 220 to 312.4 |
| 38 | Dust Piano | Muted electric-style keys with a short square attack. | Brightness: filter.cutoff 1790 to 2774.5<br>Space: fx.reverb.mix 14 to 23<br>Texture: noise.level 3 to 1.95<br>Release: ampEnv.release 318 to 451.56 |
| 39 | Tape Lounge | Warm pulse keys with slow duty drift and chorus. | Movement: route1.amount 11 to 21<br>Brightness: filter.cutoff 1600 to 2480<br>Space: fx.delay.mix 9 to 17<br>Width: fx.chorus.width 74 to 94<br>Attack: ampEnv.attack 10 to 17<br>Release: ampEnv.release 379 to 538.18 |

## Textures

| # | Sound | Description | Macro targets (native start to end) |
|---:|---|---|---|
| 40 | Broken Signal | A degraded Bitcrush layer with a grainy filtered edge. | Character: oscA.foldDrive 2.3 to 2.95, fx.distortion.crushRate 4500 to 3150<br>Brightness: filter.cutoff 4800 to 7440<br>Texture: noise.level 9 to 5.85<br>Attack: ampEnv.attack 95 to 161.5<br>Release: ampEnv.release 540 to 766.8 |
| 41 | Mineral Wind | Broad pink-noise wind with a low tonal centre. | Movement: route2.amount 17 to 26<br>Brightness: filter.cutoff 1850 to 2867.5<br>Space: fx.reverb.mix 24 to 33<br>Texture: noise.level 28 to 18.2<br>Attack: ampEnv.attack 370 to 629<br>Release: ampEnv.release 985 to 1398.7 |
| 42 | Frost Telegraph | Cold stepped texture with a slow filter wobble. | Character: oscB.foldDrive 2 to 2.65, fx.distortion.crushRate 8500 to 5950<br>Movement: route2.amount 20 to 29<br>Brightness: filter.cutoff 2710 to 4200.5<br>Space: fx.delay.mix 10 to 18<br>Attack: ampEnv.attack 55 to 93.5<br>Release: ampEnv.release 570 to 809.4 |
| 43 | Haze Lattice | Organ harmonics and drifting pulse width under long chorus. | Character: oscA.organBlend 51 to 69<br>Movement: route1.amount 19 to 29<br>Brightness: filter.cutoff 2430 to 3766.5<br>Space: fx.reverb.mix 20 to 29<br>Width: fx.chorus.width 74 to 94<br>Attack: ampEnv.attack 295 to 501.5<br>Release: ampEnv.release 1050 to 1491 |
| 44 | Carbon Bloom | Slow folding tone with a bright noise bloom. | Character: oscA.foldDrive 3.2 to 3.85<br>Brightness: filter.cutoff 2950 to 4572.5<br>Space: fx.reverb.mix 23 to 32<br>Texture: noise.level 9 to 5.85<br>Attack: ampEnv.attack 490 to 833<br>Release: ampEnv.release 1230 to 1746.6 |

## Rhythmic

| # | Sound | Description | Macro targets (native start to end) |
|---:|---|---|---|
| 45 | Pulse Engine | Host-synced amplitude pulses and moving pulse width. | Movement: route1.amount 18 to 28, route2.amount 41 to 50<br>Brightness: filter.cutoff 2460 to 3813<br>Attack: ampEnv.attack 13 to 22.1<br>Release: ampEnv.release 239 to 339.38 |
| 46 | Phase Relay | Tempo-locked cutoff sweeps with dotted repeats. | Movement: route2.amount 32 to 41<br>Brightness: filter.cutoff 1480 to 2294<br>Space: fx.delay.mix 18 to 26<br>Attack: ampEnv.attack 9 to 15.3<br>Release: ampEnv.release 276 to 391.92 |
| 47 | Triad Clock | Triplet amplitude modulation with a soft organ body. | Character: oscA.organBlend 34 to 52<br>Movement: route2.amount 34 to 43<br>Brightness: filter.cutoff 2300 to 3565<br>Width: fx.chorus.width 74 to 94<br>Attack: ampEnv.attack 15 to 25.5<br>Release: ampEnv.release 260 to 369.2 |

## Sound Effects

| # | Sound | Description | Macro targets (native start to end) |
|---:|---|---|---|
| 48 | Static Impact | White-noise percussion with a short pitched thump. | Brightness: filter.cutoff 2200 to 3410<br>Space: fx.reverb.mix 13 to 22<br>Texture: noise.level 45 to 29.25<br>Release: ampEnv.release 240 to 340.8 |
| 49 | Gravity Well | Rising folded-sine transition with a long stereo tail. | Character: oscA.foldDrive 3.1 to 3.75<br>Brightness: filter.cutoff 670 to 1038.5<br>Space: fx.reverb.mix 28 to 37, fx.delay.mix 17 to 25<br>Attack: ampEnv.attack 810 to 1377<br>Release: ampEnv.release 1620 to 2300.4 |
| 50 | Ion Splash | Bright noise splash with a fast falling filter sweep. | Brightness: filter.cutoff 3100 to 4805<br>Space: fx.reverb.mix 19 to 28<br>Texture: noise.level 34 to 22.1, fx.eq.band3.gain -4 to -6<br>Attack: ampEnv.attack 8 to 13.6<br>Release: ampEnv.release 490 to 695.8 |
