#!/bin/bash
# run_headless_tests.sh [prefiks] [test...]
#
# Pokrene headless testove redom (soak pa voxel.*test komande) i ispise
# njihove zavrsne linije. Logovi idu u Saved/HeadlessTests/<prefiks>_<test>.log.
# Bez popisa testova (ili s "all") pokrene cijeli skup; popis testova koji
# pokrivaju izmijenjene datoteke daje Scripts/affected_tests.py.
# Pokretati iz Git Basha dok je editor ZATVOREN:
#
#     bash Scripts/run_headless_tests.sh poslije
#     bash Scripts/run_headless_tests.sh dio1 $(python Scripts/affected_tests.py)
#
# Prolaz: svaka linija "test GOTOVO" zavrsava s "-> OK", soak ima "FAIL=0" i
# "RETAINED OK", a "LogBlueprint: Error" se ne pojavljuje.
# Prosjek "[PERF] vizuali u streamingu" ovisi o opterecenju racunala (prvi run
# nakon prevodenja zna biti dvostruko sporiji); usporedivati samo runove jedan
# za drugim. Vrijeme izranjanja dropa ([WATER] drop) i doskok knockbacka ([KB])
# ovise o frameovima i polozaju stvorenja: usporedivati priblizno.

PROJECT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$PROJECT/Saved/HeadlessTests"
EDITOR="/c/Program Files/Epic Games/UE_5.6/Engine/Binaries/Win64/UnrealEditor-Cmd.exe"
PREFIX="${1:-run}"
shift
mkdir -p "$OUT"

ALL_TESTS="soak torchtest furnacetest buildtest tooltest pickaxetest particletest entitylighttest cavetest deeptest
	cracktest pickuptest modeltest ticktest usetest loottest cubetest shapetest connecttest stairtest doortest climbtest
	signtest signtexttest scaffoldtest groundtest leaftest planttest bonemealtest plantblocktest flatplanttest
	caveplanttest chesttest blasttest stonecuttertest composttest shelftest spawnertest lanterntest coppertest
	coppershapetest amethysttest slimetest belltest skulltest worldtest zombietest bowtest macetest flytest kbtest
	swimtest mobwatertest boundstest traveltest stargatetest"
TESTS="$*"
if [ -z "$TESTS" ] || [ "$TESTS" = "all" ]; then
	TESTS="$ALL_TESTS"
fi
if [ "$TESTS" = "none" ]; then
	TESTS=""
fi

run() {   # run <oznaka> <timeout s> <argumenti...>
	local tag="$1" timeout="$2"; shift 2
	local log="$OUT/${PREFIX}_$tag.log"
	rm -f "$log"
	"$EDITOR" "$(cygpath -w "$PROJECT/MinecraftClone.uproject")" -game -nullrhi -unattended -nosound -nosplash -log \
		"-ABSLOG=$(cygpath -w "$log")" "$@" > /dev/null 2>&1 &
	local pid=$!
	for _ in $(seq 1 "$timeout"); do sleep 1; kill -0 $pid 2>/dev/null || break; done
	if kill -0 $pid 2>/dev/null; then taskkill //F //PID "$(cat /proc/$pid/winpid)" > /dev/null 2>&1; fi
}

LOGS=()
for t in $TESTS; do
	if [ "$t" = "soak" ]; then
		# Soak se ne gasi sam
		run soak 240 -VoxelSoakTest
	elif [ "$t" = "boundstest" ]; then
		# Granice vrijede samo u konacnom svijetu (Content/Data/Worlds/World2.json)
		run "$t" 180 -VoxelWorld=World2 "-ExecCmds=voxel.$t"
	else
		run "$t" 180 "-ExecCmds=voxel.$t"
	fi
	LOGS+=("${PREFIX}_$t.log")
done

if [ ${#LOGS[@]} -eq 0 ]; then
	echo "Nema testova za pokrenuti."
	exit 0
fi

cd "$OUT" && grep -ahE "GOTOVO|RETAINED|\[PERF\] vizuali|\[CRACK\] lom|\[PICKUP\].*(pokupljen|gotov)|\[KB\].*doskok|\[WATER\] drop .*izronio|LogBlueprint: Error" \
	"${LOGS[@]}" | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-200
