| scenario | seed | verdict | trace fnv1a64 | failing lines | words heard |
|---|---|---|---|---|---|
| nominal_flare | 1 | PASS | 1a63bba6453df8d7 |  | three hundred@298ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@52ft(on_time), thirty@32ft(on_time), ten@13ft(on_time) |
| nominal_flare | 2 | PASS | 8c453966998cfba0 |  | three hundred@294ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@14ft(on_time) |
| nominal_flare | 3 | PASS | 730099736e006eb5 |  | calib error@0ft(alert), three hundred@302ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| nominal_flare_sleep1 | 1 | FAIL | 16f12e6fc07457e8 | light_sleeps=0 | three hundred@298ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| nominal_flare_sleep1 | 2 | FAIL | 3fa451527c908f9f | light_sleeps=0 | three hundred@294ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@14ft(on_time) |
| nominal_flare_sleep1 | 3 | FAIL | 50c75f0f371647fd | light_sleeps=0 | calib error@0ft(alert), three hundred@302ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| steep_3750 | 1 | PASS | 2e3cdfd58d92506b |  | three hundred@303ft(on_time), two hundred@205ft(on_time), one hundred@106ft(on_time), fifty@55ft(on_time), thirty@34ft(on_time), ten@13ft(on_time) |
| steep_3750 | 2 | PASS | 6624cf43f3976966 |  | two hundred@206ft(on_time), one hundred@106ft(on_time), fifty@54ft(on_time), ten@14ft(on_time) |
| steep_3750 | 3 | PASS | b4b7584e2ae124fe |  | calib error@0ft(alert), two hundred@205ft(on_time), one hundred@105ft(on_time), forty@46ft(on_time), ten@15ft(on_time) |
| steep_3750_sleep1 | 1 | FAIL | 9d0681f13b0d6204 | light_sleeps=0 | three hundred@302ft(on_time), two hundred@205ft(on_time), one hundred@106ft(on_time), fifty@55ft(on_time), thirty@34ft(on_time), ten@13ft(on_time) |
| steep_3750_sleep1 | 2 | FAIL | 36c7e95e013b51df | light_sleeps=0 | two hundred@206ft(on_time), one hundred@106ft(on_time), fifty@54ft(on_time), ten@14ft(on_time) |
| steep_3750_sleep1 | 3 | FAIL | e9c53a0401315c2e | light_sleeps=0 | calib error@0ft(alert), two hundred@205ft(on_time), one hundred@105ft(on_time), forty@46ft(on_time), ten@14ft(on_time) |
| descent_6000 | 1 | PASS | f70adb8c90438615 |  | three hundred@302ft(on_time), two hundred@209ft(on_time), one hundred@106ft(on_time), fifty@55ft(on_time), thirty@34ft(on_time), ten@13ft(on_time) |
| descent_6000 | 2 | PASS | ad48940f24f32802 |  | two hundred@207ft(on_time), one hundred@108ft(on_time), fifty@54ft(on_time), ten@14ft(on_time) |
| descent_6000 | 3 | PASS | e4729cb116f4acd5 |  | calib error@0ft(alert), two hundred@204ft(on_time), one hundred@109ft(on_time), forty@47ft(on_time), ten@15ft(on_time) |
| descent_6000_sleep1 | 1 | FAIL | 3892af1a2212ecb5 | light_sleeps=0 | three hundred@301ft(on_time), two hundred@209ft(on_time), one hundred@106ft(on_time), fifty@55ft(on_time), thirty@34ft(on_time), ten@13ft(on_time) |
| descent_6000_sleep1 | 2 | FAIL | af38b560c9f25a29 | light_sleeps=0 | two hundred@207ft(on_time), one hundred@108ft(on_time), fifty@54ft(on_time), ten@14ft(on_time) |
| descent_6000_sleep1 | 3 | FAIL | 3d84f9e221be3c86 | light_sleeps=0 | calib error@0ft(alert), two hundred@205ft(on_time), one hundred@109ft(on_time), forty@47ft(on_time), ten@15ft(on_time) |
| grass_approach | 1 | PASS | 1a376e6603e16454 |  | two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| grass_approach | 2 | PASS | 06f02938f369595d |  | two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@14ft(on_time) |
| grass_approach | 3 | PASS | 0d2ac4a25c2a7c9d |  | calib error@0ft(alert), two hundred@202ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| grass_approach_sleep1 | 1 | FAIL | 17612d3bcca65a99 | light_sleeps=0 | two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| grass_approach_sleep1 | 2 | FAIL | b4adf7c6c50f08c5 | light_sleeps=0 | two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| grass_approach_sleep1 | 3 | FAIL | 7b702db1ce7e06a8 | light_sleeps=0 | calib error@0ft(alert), two hundred@202ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| go_around_40 | 1 | FAIL | 50ca0195b4527853 | rungs_missed=1 | three hundred@298ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@52ft(on_time), thirty@33ft(on_time), ten@12ft(on_time), three hundred@298ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| go_around_40 | 2 | PASS | cd393471c389de79 |  | three hundred@294ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), twenty@23ft(on_time), three hundred@295ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@14ft(on_time) |
| go_around_40 | 3 | PASS | 476ee0b341cf86f2 |  | calib error@0ft(alert), three hundred@302ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@34ft(on_time), two hundred@204ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| go_around_40_sleep1 | 1 | FAIL | 9bd8c9bbb6518b88 | rungs_missed=1 light_sleeps=0 | three hundred@298ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@12ft(on_time), three hundred@297ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| go_around_40_sleep1 | 2 | FAIL | 853816538bbf5ca6 | light_sleeps=0 | three hundred@294ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), twenty@23ft(on_time), three hundred@295ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@14ft(on_time) |
| go_around_40_sleep1 | 3 | FAIL | bbc02eb1b071b9b7 | light_sleeps=0 | calib error@0ft(alert), three hundred@302ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@34ft(on_time), ten@13ft(on_time) |
| touch_and_go | 1 | PASS | 8172028d33028ba9 |  | three hundred@298ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@52ft(on_time), thirty@32ft(on_time), ten@13ft(on_time), three hundred@297ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| touch_and_go | 2 | PASS | 4b68a6cb0de4a721 |  | three hundred@294ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@14ft(on_time), three hundred@293ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@52ft(on_time), thirty@32ft(on_time), ten@14ft(on_time) |
| touch_and_go | 3 | PASS | 2d34b676f442e887 |  | calib error@0ft(alert), three hundred@302ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@52ft(on_time), thirty@32ft(on_time), ten@13ft(on_time) |
| touch_and_go_sleep1 | 1 | FAIL | ee4f4913dac978a4 | light_sleeps=0 | three hundred@298ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time), three hundred@297ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| touch_and_go_sleep1 | 2 | FAIL | cfc91c74c5533f1a | light_sleeps=0 | three hundred@294ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@14ft(on_time), three hundred@293ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@14ft(on_time) |
| touch_and_go_sleep1 | 3 | FAIL | 37683e6cb1610715 | light_sleeps=0 | calib error@0ft(alert), three hundred@302ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| taxi_3min | 1 | PASS | 6bb4480b27150ec1 |  | three hundred@298ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@52ft(on_time), thirty@32ft(on_time), ten@13ft(on_time) |
| taxi_3min | 2 | PASS | 1c94a5fa4b10141b |  | three hundred@294ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@14ft(on_time) |
| taxi_3min | 3 | PASS | 0486122b8249df6e |  | calib error@0ft(alert), three hundred@302ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| taxi_3min_sleep1 | 1 | FAIL | 626c0a1d19a67dcb | light_sleeps=0 | three hundred@298ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| taxi_3min_sleep1 | 2 | FAIL | 9b234abc08bede27 | light_sleeps=0 | three hundred@294ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@14ft(on_time) |
| taxi_3min_sleep1 | 3 | FAIL | 27f185dd5243de02 | light_sleeps=0 | calib error@0ft(alert), three hundred@302ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| lost_150_2s | 1 | PASS | a5feabc5f0c5ee50 |  | three hundred@298ft(on_time), two hundred@203ft(on_time), calib error@106ft(alert), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| lost_150_2s | 2 | PASS | 4bfc5a22b3276f79 |  | three hundred@294ft(on_time), two hundred@203ft(on_time), calib error@105ft(alert), fifty@53ft(on_time), thirty@33ft(on_time), ten@14ft(on_time) |
| lost_150_2s | 3 | PASS | c48bdb1b215c82ee |  | calib error@0ft(alert), three hundred@302ft(on_time), two hundred@203ft(on_time), calib error@112ft(alert), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| lost_150_2s_sleep1 | 1 | FAIL | 44b0c9f834db3f6c | unidentified_sounds=1 light_sleeps=0 | three hundred@298ft(on_time), two hundred@203ft(on_time), calib error@107ft(alert), ?@59ft(unidentified), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| lost_150_2s_sleep1 | 2 | FAIL | 31e161264fb87b1d | unidentified_sounds=1 light_sleeps=0 | three hundred@294ft(on_time), two hundred@203ft(on_time), calib error@106ft(alert), ?@59ft(unidentified), fifty@53ft(on_time), thirty@33ft(on_time), ten@14ft(on_time) |
| lost_150_2s_sleep1 | 3 | FAIL | 258938d413de522c | light_sleeps=0 | calib error@0ft(alert), three hundred@302ft(on_time), two hundred@203ft(on_time), calib error@112ft(alert), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| lost_whole_approach | 1 | PASS | 3763270f7e880a83 |  |  |
| lost_whole_approach | 2 | PASS | 0443c6befe46b58c |  |  |
| lost_whole_approach | 3 | PASS | ca940bbe62314afb |  | calib error@0ft(alert) |
| lost_whole_approach_sleep1 | 1 | FAIL | b997197cde52a6d3 | light_sleeps=0 |  |
| lost_whole_approach_sleep1 | 2 | FAIL | 7b6b4cee77254c02 | light_sleeps=0 |  |
| lost_whole_approach_sleep1 | 3 | FAIL | 911960ec1c1ade30 | light_sleeps=0 | calib error@0ft(alert) |
| lost_whole_approach_230 | 1 | PASS | 33ce5a5ed06ecec3 |  |  |
| lost_whole_approach_230 | 2 | PASS | 56949507f60b7170 |  |  |
| lost_whole_approach_230 | 3 | PASS | c97019b2ceb41ecd |  | calib error@0ft(alert) |
| lost_whole_approach_230_sleep1 | 1 | FAIL | b36ba1a19a572c41 | light_sleeps=0 |  |
| lost_whole_approach_230_sleep1 | 2 | FAIL | 99bb52d3bfe57347 | light_sleeps=0 |  |
| lost_whole_approach_230_sleep1 | 3 | FAIL | a356c61d40e2e196 | light_sleeps=0 | calib error@0ft(alert) |
| stuck_pattern | 1 | FAIL | f10359640b0d2d26 | tone_blind_audible=1502 | three hundred@300ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| stuck_pattern | 2 | FAIL | 131ad259542ecb36 | tone_blind_audible=1502 | three hundred@303ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@14ft(on_time) |
| stuck_pattern | 3 | FAIL | e064cdca98b622dc | tone_blind_audible=1499 | calib error@0ft(alert), three hundred@302ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| stuck_pattern_sleep1 | 1 | FAIL | 7b232b8b5579de78 | tone_blind_audible=1501 light_sleeps=0 | three hundred@300ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| stuck_pattern_sleep1 | 2 | FAIL | a16a3bb25eed165c | tone_blind_audible=1501 light_sleeps=0 | three hundred@303ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@14ft(on_time) |
| stuck_pattern_sleep1 | 3 | FAIL | d9959a199e4502ec | tone_blind_audible=1497 light_sleeps=0 | calib error@0ft(alert), three hundred@302ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| unplug_200 | 1 | PASS | 42e0779c0ef02057 |  | three hundred@298ft(on_time), two hundred@203ft(on_time), calib error@156ft(alert) |
| unplug_200 | 2 | PASS | 8112f4fdb11ec474 |  | three hundred@294ft(on_time), two hundred@203ft(on_time), calib error@157ft(alert) |
| unplug_200 | 3 | PASS | 9cd04f734b8bec7c |  | calib error@0ft(alert), three hundred@302ft(on_time), two hundred@203ft(on_time), calib error@156ft(alert) |
| unplug_200_sleep1 | 1 | FAIL | c326c9d46413bf35 | unidentified_sounds=1 light_sleeps=0 | three hundred@298ft(on_time), two hundred@203ft(on_time), ?@160ft(unidentified), calib error@157ft(alert) |
| unplug_200_sleep1 | 2 | FAIL | 9b4d08193927dfa4 | unidentified_sounds=1 light_sleeps=0 | three hundred@294ft(on_time), two hundred@203ft(on_time), ?@160ft(unidentified), calib error@157ft(alert) |
| unplug_200_sleep1 | 3 | FAIL | 6446cb7d3fc834af | unidentified_sounds=1 light_sleeps=0 | calib error@0ft(alert), three hundred@302ft(on_time), two hundred@203ft(on_time), ?@159ft(unidentified), calib error@156ft(alert) |
| garbage_cruise | 1 | PASS | 637a8022873eb6f7 |  | three hundred@298ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@52ft(on_time), thirty@32ft(on_time), ten@13ft(on_time) |
| garbage_cruise | 2 | PASS | 39d9955e46c072ad |  | calib error@1000ft(alert), three hundred@294ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@14ft(on_time) |
| garbage_cruise | 3 | PASS | 031ff330239092da |  | calib error@0ft(alert), calib error@1000ft(alert), three hundred@302ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| garbage_cruise_sleep1 | 1 | FAIL | 5d063fdad017f440 | light_sleeps=0 | three hundred@298ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| garbage_cruise_sleep1 | 2 | FAIL | 7c33ea55948896b8 | light_sleeps=0 | calib error@1000ft(alert), three hundred@294ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@14ft(on_time) |
| garbage_cruise_sleep1 | 3 | FAIL | 15ea4e86fba8a020 | unidentified_sounds=1 light_sleeps=0 | calib error@0ft(alert), calib error@1000ft(alert), ?@304ft(unidentified), three hundred@301ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| garbage_approach | 1 | PASS | ad29c17fa8adb641 |  | three hundred@298ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@32ft(on_time), ten@13ft(on_time) |
| garbage_approach | 2 | PASS | d0b46a6c0f171a6c |  | calib error@527ft(alert), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@14ft(on_time) |
| garbage_approach | 3 | PASS | baa4fb1166e1d1ce |  | calib error@0ft(alert), calib error@519ft(alert) |
| garbage_approach_sleep1 | 1 | FAIL | 6b57326539b9e0bc | light_sleeps=0 | three hundred@298ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@32ft(on_time), ten@13ft(on_time) |
| garbage_approach_sleep1 | 2 | FAIL | a34c29abfc86af52 | light_sleeps=0 | calib error@527ft(alert), one hundred@104ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@14ft(on_time) |
| garbage_approach_sleep1 | 3 | FAIL | 641517a4a5925d65 | unidentified_sounds=1 light_sleeps=0 | calib error@0ft(alert), calib error@518ft(alert), ?@0ft(unidentified) |
| garbage_parked | 1 | PASS | 4887d93f7d1521b5 |  |  |
| garbage_parked | 2 | PASS | 0d4cfcfc1e8e4e5c |  |  |
| garbage_parked | 3 | PASS | cbdc075cc6fcb158 |  | calib error@0ft(alert) |
| garbage_parked_sleep1 | 1 | FAIL | 08475a0efecfc0e9 | light_sleeps=0 |  |
| garbage_parked_sleep1 | 2 | FAIL | 8e1d93cbdace5766 | light_sleeps=0 |  |
| garbage_parked_sleep1 | 3 | FAIL | 1a9bf9ce3378a302 | light_sleeps=0 | calib error@0ft(alert) |
| brownout_150 | 1 | PASS | 7a9d5a4ffd780ba2 |  | three hundred@298ft(on_time), two hundred@203ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| brownout_150 | 2 | PASS | b3a38b25675e9704 |  | three hundred@294ft(on_time), two hundred@203ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@14ft(on_time) |
| brownout_150 | 3 | PASS | b2dbdddcf23d0f03 |  | calib error@0ft(alert), three hundred@302ft(on_time), two hundred@203ft(on_time), calib error@89ft(alert), thirty@33ft(on_time), ten@14ft(on_time) |
| brownout_150_sleep1 | 1 | FAIL | e19a5b06b49f1196 | light_sleeps=0 | three hundred@298ft(on_time), two hundred@203ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| brownout_150_sleep1 | 2 | FAIL | c07a156727009c38 | light_sleeps=0 | three hundred@294ft(on_time), two hundred@203ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@14ft(on_time) |
| brownout_150_sleep1 | 3 | FAIL | 500fbb8404d57068 | light_sleeps=0 | calib error@0ft(alert), three hundred@302ft(on_time), two hundred@203ft(on_time), calib error@89ft(alert), thirty@33ft(on_time), ten@14ft(on_time) |
| brownout_x3_20s | 1 | PASS | aa757eb5b7c8576a |  | three hundred@301ft(on_time), two hundred@204ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| brownout_x3_20s | 2 | PASS | dedaad267904bb3d |  | three hundred@301ft(on_time), two hundred@204ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| brownout_x3_20s | 3 | PASS | 243eb055a35b572f |  | calib error@0ft(alert), calib error@539ft(alert), calib error@305ft(alert), two hundred@203ft(on_time), calib error@72ft(alert), ten@13ft(on_time) |
| brownout_x3_20s_sleep1 | 1 | FAIL | 1765134260c99ba8 | light_sleeps=0 | three hundred@301ft(on_time), two hundred@204ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| brownout_x3_20s_sleep1 | 2 | FAIL | e608ffeabe82e398 | light_sleeps=0 | three hundred@301ft(on_time), two hundred@204ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| brownout_x3_20s_sleep1 | 3 | FAIL | c427fd8ea097caa5 | light_sleeps=0 | calib error@0ft(alert), calib error@539ft(alert), calib error@305ft(alert), two hundred@203ft(on_time), calib error@72ft(alert), ten@13ft(on_time) |
| power_at_100 | 1 | PASS | 5299488b7dda172d |  | thirty@33ft(on_time), ten@13ft(on_time) |
| power_at_100 | 2 | PASS | ac4c747eca121c56 |  | thirty@33ft(on_time), ten@14ft(on_time) |
| power_at_100 | 3 | PASS | f5b4634505654ae0 |  | calib error@39ft(alert) |
| power_at_100_sleep1 | 1 | PASS | f3bb0af347b44973 |  | thirty@33ft(on_time), ten@13ft(on_time) |
| power_at_100_sleep1 | 2 | PASS | 4c9c9d77530c459b |  | thirty@33ft(on_time), ten@14ft(on_time) |
| power_at_100_sleep1 | 3 | PASS | 3fec3f3ba966f4ed |  | calib error@39ft(alert) |
| long_run | 1 | PASS | 8bb92aaa6f048ef2 |  | three hundred@298ft(on_time), two hundred@203ft(on_time), one hundred@102ft(on_time), fifty@53ft(on_time), thirty@32ft(on_time), ten@13ft(on_time) |
| long_run | 2 | PASS | d664765f61caed76 |  | three hundred@294ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@14ft(on_time) |
| long_run | 3 | PASS | e93ac32f0d5da325 |  | calib error@0ft(alert), three hundred@302ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| long_run_sleep1 | 1 | FAIL | 75917f6bdfc306d8 | light_sleeps=0 | three hundred@298ft(on_time), two hundred@203ft(on_time), one hundred@102ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
| long_run_sleep1 | 2 | FAIL | c73975964bb55daf | light_sleeps=0 | three hundred@294ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@14ft(on_time) |
| long_run_sleep1 | 3 | FAIL | 31ef7ae4da7343d0 | light_sleeps=0 | calib error@0ft(alert), three hundred@302ft(on_time), two hundred@203ft(on_time), one hundred@103ft(on_time), fifty@53ft(on_time), thirty@33ft(on_time), ten@13ft(on_time) |
