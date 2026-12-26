#!/bin/sh
# scenarios_check.sh - run every scenario headless with --check (make scenarios-check)
#
# Each line: minimum arrivals | allowed extra movers in non-walkable cells | arguments.
# Minimums are ~80% of the measured baseline at 3000 ticks (runs are deterministic),
# so tuning has room but a collapse (deadlock, everyone queuing forever) fails.
# Always checked: nobody stuck > 2 s, nobody newly inside a wall, the scenario's own
# check (ladders: never two climbers on one segment, never against a one-way ladder or door). Exit code 1 if any run fails.
#
# Games (src/core/games.c) run here too. Headless runs use a fixed seed (0 unless
# --seed), so survival and dollhouse are deterministic like the scenarios.

BIN=${BIN:-./build/bin/path}
TICKS=${TICKS:-3000}

failed=0
total=0
while IFS='|' read -r minArr allowNW args; do
    minArr=$(echo $minArr); allowNW=$(echo $allowNW)
    case "$minArr" in ''|\#*) continue ;; esac
    total=$((total + 1))
    # shellcheck disable=SC2086
    out=$($BIN --headless $args --ticks "$TICKS" --check --check-min-arrivals "$minArr" \
          --check-max-nonwalkable "$allowNW" 2>&1)
    code=$?
    arrivals=$(printf '%s\n' "$out" | sed -n 's/^Arrivals (reached goal): \([0-9]*\).*/\1/p')
    if [ $code -eq 0 ]; then
        printf 'PASS  %-50s arrivals %s (min %s)\n' "$args" "$arrivals" "$minArr"
    else
        failed=$((failed + 1))
        printf 'FAIL  %-50s arrivals %s (min %s)\n' "$args" "$arrivals" "$minArr"
        printf '%s\n' "$out" | grep -E '^FAIL|error|Unknown scenario' | sed 's/^/      /'
    fi
done <<'EOF'
49  | 0 | --scenario ladders
82  | 0 | --scenario ladder-choice
107 | 0 | --set scenarioMovers 48 --scenario ladder-choice
77  | 0 | --scenario ladder-oneway
175 | 0 | --scenario door-oneway
98  | 0 | --scenario oneway-tiers
85  | 0 | --scenario mood
240 | 0 | --scenario faces
49  | 0 | --scenario social
300 | 0 | --scenario hallway
216 | 0 | --scenario doorway
0   | 0 | --scenario doorsmoke
227 | 0 | --scenario doorlock
0   | 0 | --scenario drain
0   | 0 | --scenario drain-build
0   | 0 | --scenario basins
0   | 0 | --scenario pumploop
0   | 0 | --scenario leverflood
0   | 0 | --scenario plategate
0   | 0 | --scenario galerij
0   | 0 | --scenario visiting
0   | 0 | --set scenarioSize 64 --scenario galerij-big
160 | 0 | --scenario gathering
75  | 0 | --scenario social-ties
40  | 0 | --scenario garden-party
240 | 0 | --scenario tag
26  | 0 | --scenario hide-and-seek
107 | 0 | --scenario mingle
14  | 0 | --scenario campfire
27  | 0 | --scenario follow-leader
53  | 0 | --scenario pack-hunt
33  | 0 | --scenario cover
103 | 0 | --scenario personal-space
105 | 0 | --scenario hunt-cover
46  | 0 | --scenario play-hungry
26  | 0 | --scenario playtime
38  | 0 | --scenario crafting
0   | 0 | --scenario explosions
0   | 0 | --scenario collapse
0   | 0 | --scenario blasting
0   | 0 | --scenario powder-fire
0   | 0 | --scenario flood
0   | 0 | --scenario landslide
0   | 0 | --scenario flashfire
0   | 0 | --scenario gasroom
0   | 0 | --scenario firedamp
0   | 0 | --scenario throwing
0   | 0 | --scenario throwscare
0   | 0 | --scenario throwhunt
0   | 0 | --scenario pasture
0   | 0 | --scenario pengate
0   | 0 | --scenario dairy
0   | 0 | --scenario hay
7   | 0 | --scenario train
9   | 0 | --scenario train-long
60  | 0 | --set scenarioMovers 16 --scenario train-long
750 | 0 | --scenario hubs
250 | 0 | --scenario island
94  | 0 | --scenario train-double
87  | 0 | --set trainSpeed 9 --scenario train-double
116 | 0 | --scenario metro
142 | 0 | --scenario widetrack-loop
6   | 0 | --scenario widetrack-ride
117 | 0 | --scenario widetrack-commute
4   | 0 | --scenario widetrack-haul
4   | 0 | --scenario widetrack-build
10  | 0 | --scenario widetrack-lunch
67  | 0 | --scenario transfer
57  | 0 | --scenario transit-chain
10  | 0 | --scenario belt
# belt-lift: 2 haulers, 9-12 at 3000 ticks depending on small timing changes (polite passing
# nudges: 12 -> 9); both finish all the work, 117-119 arrivals, by tick 18000
7   | 0 | --scenario belt-lift
31  | 0 | --scenario belt-build
17  | 0 | --scenario belt-workshop
0   | 0 | --scenario belt-play
5   | 0 | --scenario tide
0   | 0 | --scenario drift
260 | 0 | --scenario tide-island
45  | 0 | --scenario trash
57  | 0 | --scenario heat
51  | 0 | --scenario inventory
58  | 0 | --scenario scrounge
1   | 0 | --scenario bottlerun
8   | 0 | --scenario hands-jobs
62  | 0 | --scenario subway
57  | 0 | --scenario subway-deep
17  | 0 | --scenario cargo
380 | 0 | --scenario elevator
36  | 0 | --scenario elevator-build
45  | 0 | --scenario elevator-tall
140 | 0 | --scenario elevator-stairs
21  | 0 | --scenario worksplit
36  | 0 | --set jobDistanceWeight 0.2 --scenario worksplit
171 | 0 | --set jobDistanceWeight 0.2 --set scenarioMovers 40 --scenario worksplit
# dollhouse: the residents stop to talk (talk.c), so they walk less: 28 -> 20
16  | 0 | --game dollhouse
2   | 0 | --game survival
23  | 0 | --game island
# town: 6 starter homes (2 beds each), newcomers every 0.1 h walk in from the west edge; with the
# grain chain (farm, mill, bakery) people spend long stretches tilling: 35 -> 23 arrivals
18  | 0 | --set townArrivalGH 0.1 --set townStarter 6 --game town
# towncompost: a worn-out town field; the check: two compost heaps made from 18 straw, four loads spread (six by ~4200 ticks)
0   | 0 | --scenario towncompost
# townmanure: a worn-out farm and a pasture, no straw; the check: pats dropped, a compost heap from them, a load spread
0   | 0 | --scenario townmanure
# townpasture: a town pasture lot; the check: the herd stays in its railings and doesn't shrink, a herder is hired
0   | 0 | --scenario townpasture
# townhay: mid-autumn, ripe wheat by a grazed-down pasture; the check: harvest straw reached the hay store, cows ate from the trough, the herd didn't shrink
0   | 0 | --scenario townhay
# townbutcher: a pasture 3 head past its keep and a butcher; the check: culled to the keep (spare bulls, then the oldest cow), never under a bull and two cows, a cow butchered, no more culled than the meat target asks
0   | 0 | --scenario townbutcher
# townburger: a diner with bread and meat in its kitchen and four hungry people; the check: burgers made and eaten, the kitchen left alone, no wrappers
0   | 0 | --scenario townburger
# townsmoke: a butcher with raw meat and straw, a diner with bread only; the check: the surplus smoked, burgers made from it
0   | 0 | --scenario townsmoke
# townsocial: a diner, two homes, four lonely people; the check: an outing found company, social rose
0   | 0 | --scenario townsocial
# towndairy: a pasture with cows giving milk and a dairy; the check: milked into pots, cheese made and eaten, nobody drinks the pots' milk
0   | 0 | --scenario towndairy
# townbrewery: a brewery with an empty rack and a beer batch on the go, a beet farm, a diner and a supermarket with colas; the check: beets lifted, drinks at the diner, six empties returned, the beer brewed and a cola batch brewed from returned bottles
0   | 0 | --scenario townbrewery
# townkiln: peat and sand pits, a glass kiln and a brewery with an empty rack on flat ground; the check: peat and sand dug, charcoal, glass and bottles made, a blown bottle at the brewery
0   | 0 | --scenario townkiln
# townkegs: a woodlot, a woodshop, a brewery with keg vats (a keg to start) and a diner with a keg tap (a tapping's cups); the check: a pine felled, planks sawn, a keg or cups made from them, a cola keg filled and tapped, draft drunk, a cup set down
0   | 0 | --scenario townkegs
# townclothing: a flax farm with ripe flax, a tailor (a cart of fibre) and a tannery with spare leather, clothes that last a day; the check: flax pulled, linen woven, a tunic sewn, a piece put on from the rack, clothes worn out
0   | 0 | --scenario townclothing
# field (field_gen.c): no movers; the check: the map as generated is one walkable piece
0   | 0 | --set fieldRelief 1 --set fieldWater 2 --scenario field
0   | 0 | --set fieldRelief 0 --set fieldWater 1 --scenario field
0   | 0 | --set fieldRelief 1 --set fieldWater 0 --scenario field
0   | 0 | --set scenarioSize 128 --set fieldRelief 1 --set fieldWater 1 --scenario field
0   | 0 | --game field
EOF

echo
if [ $failed -gt 0 ]; then
    echo "scenarios-check: $failed of $total FAILED"
    exit 1
fi
echo "scenarios-check: all $total passed"
