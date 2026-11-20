# Wildlife audio: sources and licences

Every call the game plays is cut from a recording published under a Creative Commons licence or in the public domain, except the zebra, which is synthesised (explained below). The original files, with their licence metadata and SHA-256, are in `assets_src/audio/` (`SOURCES.json`); `tools/audio/cook_audio.py` turns them into the clips in this folder. The cooked clips are adaptations of the recordings (cut, filtered, noise-reduced, level-matched), as the licences allow.

**Share-alike.** Several recordings are CC BY-SA. The clips cut from them in this folder are therefore also available under the same CC BY-SA licence (the clips only: the game code and the other assets keep their own licences). A build that ships these clips must keep this file.

## Recordings used

| Species | Clips | Recordist / author | Source | Licence |
|---|---|---|---|---|
| RedDeerStag | stag_roar_1, stag_roar_2, stag_roar_3, stag_roar_4 | British Library (recordist not stated on Commons) | [File:Red Deer (Cervus elaphus) (W1CDR0001424 BD3).ogg](https://commons.wikimedia.org/wiki/File:Red_Deer_(Cervus_elaphus)_(W1CDR0001424_BD3).ogg) | [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0) |
| RedDeerStag | stag_roar_5 | Jugrü | [File:Hirsch roehrt.ogg](https://commons.wikimedia.org/wiki/File:Hirsch_roehrt.ogg) | [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0) |
| Fox | fox_bark_1, fox_bark_2, fox_bark_3, fox_bark_4 | British Library (recordist not stated on Commons) | [File:Red Fox (Vulpes vulpes) (W1CDR0001529 BD12).ogg](https://commons.wikimedia.org/wiki/File:Red_Fox_(Vulpes_vulpes)_(W1CDR0001529_BD12).ogg) | [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0) |
| Heron | heron_call_1, heron_call_2 | Joost van Bruggen | [File:Ardea cinerea - Grey Heron XC432231.mp3](https://commons.wikimedia.org/wiki/File:Ardea_cinerea_-_Grey_Heron_XC432231.mp3) | [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0) |
| Mallard | mallard_quacks_1, mallard_quacks_2, mallard_quacks_3 | Jonathon Jongsma | [File:Anas platyrhynchos - Mallard XC112828.mp3](https://commons.wikimedia.org/wiki/File:Anas_platyrhynchos_-_Mallard_XC112828.mp3) | [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0) |
| Mallard | mallard_call_4 | Jonathon Jongsma | [File:Anas platyrhynchos - Mallard XC62258.mp3](https://commons.wikimedia.org/wiki/File:Anas_platyrhynchos_-_Mallard_XC62258.mp3) | [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0) |
| Ptarmigan | ptarmigan_call_1, ptarmigan_call_2 | British Library (recordist not stated on Commons) | [File:Ptarmigan (Lagopus mutus) (W1CDR0001418 BD38).ogg](https://commons.wikimedia.org/wiki/File:Ptarmigan_(Lagopus_mutus)_(W1CDR0001418_BD38).ogg) | [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0) |
| Elephant | elephant_trumpet_1 | தகவலுழவன் | [File:Elephant voice - trumpeting.ogg](https://commons.wikimedia.org/wiki/File:Elephant_voice_-_trumpeting.ogg) | [CC0](http://creativecommons.org/publicdomain/zero/1.0/deed.en) |
| Elephant | elephant_rumble_1 | King L, Soltis J, Douglas-Hamilton I, Savage A, Vollrath F | [File:Bee-Threat-Elicits-Alarm-Call-in-African-Elephants-pone.0010346.s001.ogg](https://commons.wikimedia.org/wiki/File:Bee-Threat-Elicits-Alarm-Call-in-African-Elephants-pone.0010346.s001.ogg) | [CC BY 2.5](https://creativecommons.org/licenses/by/2.5) |
| Elephant | elephant_rumble_2 | King L, Soltis J, Douglas-Hamilton I, Savage A, Vollrath F | [File:Bee-Threat-Elicits-Alarm-Call-in-African-Elephants-pone.0010346.s002.ogg](https://commons.wikimedia.org/wiki/File:Bee-Threat-Elicits-Alarm-Call-in-African-Elephants-pone.0010346.s002.ogg) | [CC BY 2.5](https://creativecommons.org/licenses/by/2.5) |
| Elephant | elephant_rumble_3 | King L, Soltis J, Douglas-Hamilton I, Savage A, Vollrath F | [File:Bee-Threat-Elicits-Alarm-Call-in-African-Elephants-pone.0010346.s003.ogg](https://commons.wikimedia.org/wiki/File:Bee-Threat-Elicits-Alarm-Call-in-African-Elephants-pone.0010346.s003.ogg) | [CC BY 2.5](https://creativecommons.org/licenses/by/2.5) |
| Elephant | elephant_call_4, elephant_call_5, elephant_call_6 | Tuoichen | [Loxodonta africana, observation 48825579, sound 103908](https://www.inaturalist.org/observations/48825579) | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| Lion | lion_roar_1, lion_roar_2 | த*உழவன் | [File:Lion raring-sound1TamilNadu178.ogg](https://commons.wikimedia.org/wiki/File:Lion_raring-sound1TamilNadu178.ogg) | [Public domain](https://commons.wikimedia.org/wiki/File:Lion_raring-sound1TamilNadu178.ogg) |
| Lion | lion_bout_3 | Jonathan Growcott, Alex Lobora, Andrew Markham, Charlotte E. Searle, Johan Wahlström, Matthew Wijers, Benno I. Simmons | [File:Lionroar.wav](https://commons.wikimedia.org/wiki/File:Lionroar.wav) | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0) |
| Lion | lion_grunts_4, lion_grunts_5 | Damien Wallace | [Panthera leo melanochaita, observation 303066452, sound 1590301](https://www.inaturalist.org/observations/303066452) | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) |
| Ambient | ambient_curlew | Pascal Christe | [File:Numenius arquata - Eurasian Curlew XC466469.mp3](https://commons.wikimedia.org/wiki/File:Numenius_arquata_-_Eurasian_Curlew_XC466469.mp3) | [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0) |

## Zebra: synthesised

`zebra_bark_1` to `zebra_bark_3` are not recordings. No plains zebra call under an open licence that could be confirmed as a zebra was available: the one Wikimedia Commons file (Grévy's zebra "Sound Effects", CC BY-SA 4.0) is described by its author as a combination of hippo and donkey sounds, and the one iNaturalist recording (CC0, observation 293825875) is noise with only faint low pulses. The game therefore uses three short barks generated by `synth_zebra()` in `tools/audio/cook_audio.py` (a two-part harmonic "kwa-ha" with moving resonances and breath noise). They are original to this project and are released under CC0. They are a stylised imitation of a plains zebra's bark and should be replaced by a real recording when a suitably licensed one is found.

## Evaluated and rejected

* `zebra_inat_1547380.m4a`: plains zebra, iNaturalist observation 293825875 (CC0): evaluated and rejected. The recording is noise-dominated (insects, about -64 dB) with only faint low pulses; it cannot be confirmed as a zebra call, so it is not used.
* `lion_inat_1590302.mp3`: lion, iNaturalist observation 303066452 (CC0): evaluated and rejected. The file does not decode (invalid data).

## Downloaded but not used

* `fox_bellender_fuchs.ogg` (Fox, Jugrü, CC BY-SA 3.0): kept in `assets_src/audio/` with the others, but no clip is cut from it: another file of the same species gave the cleaner calls.
* `heron_XC432919.mp3` (Heron, Joost van Bruggen, CC BY-SA 4.0): kept in `assets_src/audio/` with the others, but no clip is cut from it: another file of the same species gave the cleaner calls.

## Not covered

The hind, the calf and the mountain hare have no clips: no suitable open recording of their calls was found, and the hare is almost silent in the wild. They make no call sound. Footsteps, the shutter, wind, rain and water are synthesised in code (`src/audio/audio.cpp`).

## Clips

| Clip | Species | Kind | Seconds | Cut from |
|---|---|---|---|---|
| stag_roar_1 | RedDeerStag | call | 1.80 | reddeer_bl_W1CDR0001424_BD3.ogg (11.75-13.55 s) |
| stag_roar_2 | RedDeerStag | call | 1.75 | reddeer_bl_W1CDR0001424_BD3.ogg (14.10-15.85 s) |
| stag_roar_3 | RedDeerStag | alert | 2.75 | reddeer_bl_W1CDR0001424_BD3.ogg (32.90-35.65 s) |
| stag_roar_4 | RedDeerStag | alert | 2.45 | reddeer_bl_W1CDR0001424_BD3.ogg (39.30-41.75 s) |
| stag_roar_5 | RedDeerStag | call | 2.40 | reddeer_hirsch_roehrt.ogg (1.15-3.55 s) |
| fox_bark_1 | Fox | alert | 1.15 | fox_bl_W1CDR0001529_BD12.ogg (2.05-3.20 s) |
| fox_bark_2 | Fox | alert | 0.95 | fox_bl_W1CDR0001529_BD12.ogg (15.15-16.10 s) |
| fox_bark_3 | Fox | call | 1.10 | fox_bl_W1CDR0001529_BD12.ogg (22.75-23.85 s) |
| fox_bark_4 | Fox | alarm | 0.85 | fox_bl_W1CDR0001529_BD12.ogg (28.45-29.30 s) |
| heron_call_1 | Heron | alarm | 1.90 | heron_XC432231.mp3 (4.55-6.45 s) |
| heron_call_2 | Heron | call | 0.90 | heron_XC432231.mp3 (6.45-7.35 s) |
| mallard_quacks_1 | Mallard | call | 4.15 | mallard_XC112828.mp3 (2.55-6.70 s) |
| mallard_quacks_2 | Mallard | alarm | 2.05 | mallard_XC112828.mp3 (6.85-8.90 s) |
| mallard_quacks_3 | Mallard | call | 2.45 | mallard_XC112828.mp3 (11.65-14.10 s) |
| mallard_call_4 | Mallard | alert | 1.85 | mallard_XC62258.mp3 (0.95-2.80 s) |
| ptarmigan_call_1 | Ptarmigan | call | 1.75 | ptarmigan_bl_W1CDR0001418_BD38.ogg (1.05-2.80 s) |
| ptarmigan_call_2 | Ptarmigan | alarm | 1.55 | ptarmigan_bl_W1CDR0001418_BD38.ogg (7.45-9.00 s) |
| elephant_trumpet_1 | Elephant | alert | 1.35 | elephant_trumpeting.ogg (0.00-1.35 s) |
| elephant_rumble_1 | Elephant | call | 2.30 | elephant_alarm_king2010_1.ogg (0.15-2.45 s) |
| elephant_rumble_2 | Elephant | call | 2.25 | elephant_alarm_king2010_2.ogg (0.30-2.55 s) |
| elephant_rumble_3 | Elephant | alarm | 4.45 | elephant_alarm_king2010_3.ogg (1.00-5.45 s) |
| elephant_call_4 | Elephant | alert | 1.75 | elephant_inat_103908.mp3 (0.20-1.95 s) |
| elephant_call_5 | Elephant | call | 1.65 | elephant_inat_103908.mp3 (3.50-5.15 s) |
| elephant_call_6 | Elephant | alarm | 2.25 | elephant_inat_103908.mp3 (10.65-12.90 s) |
| lion_roar_1 | Lion | call | 2.25 | lion_roar_tamilnadu.ogg (0.20-2.45 s) |
| lion_roar_2 | Lion | call | 1.85 | lion_roar_tamilnadu.ogg (4.75-6.60 s) |
| lion_bout_3 | Lion | alert | 3.20 | lion_roar_growcott2025.wav (15.90-19.10 s) |
| lion_grunts_4 | Lion | alarm | 2.25 | lion_inat_1590301.mp3 (0.00-2.25 s) |
| lion_grunts_5 | Lion | alert | 3.70 | lion_inat_1590301.mp3 (2.25-5.95 s) |
| zebra_bark_1 | Zebra | call | 1.11 | synthesised by tools/audio/cook_audio.py (synth_zebra)  |
| zebra_bark_2 | Zebra | alert | 0.53 | synthesised by tools/audio/cook_audio.py (synth_zebra)  |
| zebra_bark_3 | Zebra | alarm | 1.65 | synthesised by tools/audio/cook_audio.py (synth_zebra)  |
| ambient_curlew | Ambient | call | 4.70 | curlew_XC466469.mp3 (3.85-8.55 s) |
