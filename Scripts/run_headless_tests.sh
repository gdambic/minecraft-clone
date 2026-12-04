#!/bin/bash
# run_headless_tests.sh [prefiks]
#
# Pokrene sve headless testove redom (soak pa voxel.*test komande) i ispise
# njihove zavrsne linije. Logovi idu u Saved/HeadlessTests/<prefiks>_<test>.log.
# Pokretati iz Git Basha dok je editor ZATVOREN:
#
#     bash Scripts/run_headless_tests.sh poslije
#
# Prolaz: svaka linija "test GOTOVO" zavrsava s "-> OK", soak ima "FAIL=0" i
# "RETAINED OK", a "LogBlueprint: Error" se ne pojavljuje.
# Prosjek "[PERF] vizuali u streamingu" ovisi o opterecenju racunala (prvi run
# nakon prevodenja zna biti dvostruko sporiji); usporedivati samo runove jedan
# za drugim.

PROJECT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$PROJECT/Saved/HeadlessTests"
EDITOR="/c/Program Files/Epic Games/UE_5.6/Engine/Binaries/Win64/UnrealEditor-Cmd.exe"
PREFIX="${1:-run}"
mkdir -p "$OUT"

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

# Soak se ne gasi sam
run soak 240 -VoxelSoakTest
for t in torchtest furnacetest buildtest tooltest pickaxetest particletest entitylighttest cavetest deeptest \
	cracktest pickuptest modeltest ticktest usetest loottest cubetest shapetest connecttest stairtest doortest climbtest signtest signtexttest scaffoldtest groundtest leaftest planttest bonemealtest plantblocktest flatplanttest caveplanttest chesttest blasttest stonecuttertest composttest shelftest spawnertest lanterntest coppertest coppershapetest amethysttest slimetest belltest skulltest worldtest; do
	run "$t" 180 "-ExecCmds=voxel.$t"
done

cd "$OUT" && grep -hE "GOTOVO|RETAINED|\[PERF\] vizuali|\[CRACK\] lom|\[PICKUP\].*(pokupljen|gotov)|LogBlueprint: Error" \
	"${PREFIX}"_*.log | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-200
