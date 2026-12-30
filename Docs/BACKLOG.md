# Backlog

Popis poznatih dugova i poboljšanja koja nisu hitna, ali ih treba odraditi.

## 0. Per-chunk mob spawn (beskonačan svijet)

**Problem:** Mobovi se spawnaju samo jednom, oko igračevog starta
(PLAN_Chunks.md 3.6). Odlaskom izvan unload radijusa se despawnaju — istraženi
svijet je zato trajno prazan.

**Posao:** spawn pravila po chunku pri prvom učitavanju (deterministički iz
chunk seeda, salt različit od stabala), cap po području, respawn ciklus.
Vidi Minecraftov model: spawn unutar 128 blokova od igrača.

## 0b. ItemDrop nije vezan uz chunkove

Ako se chunk unloada ispod ItemDropa (igrač pobjegne odmah nakon kopanja),
drop propada kroz svijet dok ga KillZ ne počisti. Kozmetički problem —
po potrebi vezati dropove uz chunk (despawn pri unloadu, kao mobovi).

## 0c. Voda: odgođeni ostatak

Rad na vodi je zatvoren 2026-11-25. Ostatak su zvuk pljuska, trzanje na površini,
plivanje mobova u kutiji oko igrača, drop koji prati val, linija vode uz obalu,
bacanje predmeta (Q) i mob u dubokom moru. Popis je u `PLAN_Water.md`, odjeljak
"Odgođeno".

## 0d. Kopanje izvan tla nije sporije

Minecraft dijeli brzinu kopanja s 5 kad igrač nije na tlu (`Player.getDestroySpeed`,
provjereno u 1.21.11 jaru), što vrijedi za skok i za let u survivalu. Naš
`UBlockMiningComponent` to pravilo nema, pa se iz zraka kopa jednako brzo kao
sa tla. Odgođeno iz `PLAN_Flying.md` (letenje bez creative moda).

## 0e. Vizuali podzemlja postoje samo oko igrača

Riješeno 2026-11-27 (`PLAN_Underground.md`, točka 8): blokovi špilja dobivaju vizual i
koliziju samo u kocki od `UndergroundVisualRadius` odsječaka (po 16 blokova) oko igrača.
Ostalo iz toga:

- Mob ili drop koji daleko od igrača upadne u ulaz dublji od `SurfaceVisualDepth` (8)
  blokova nema na što pasti i propada kroz svijet. Mobovi se zasad stvaraju samo oko
  spawna, pa se to ne događa; postat će važno uz per-chunk mob spawn (točka 0).
- Nije provjereno u editoru vidi li se s površine rupa kad se gleda u ulaz dublji od
  32 bloka (iza neizgrađenih zidova nema ničega).

## 0f. Blokovi za građevine su ukrasni

Gumb, poluga i redstone baklja (Docs/PLAN_Structures.md) nemaju funkciju jer
redstone ne postoji, pa imaju samo jedno stanje napajanja. Blok ima jedan model
za sva stanja: dvostruka ploča ne postoji, a gornja ploča je donja podignuta za
osam piksela. Zidni znak nema tekst ni stojeću inačicu. Igrač gornju ploču
postavlja samo klikom na donju stranicu bloka, jer `PlaceItemAt` ne dobiva
mjesto pogotka.

**Stanje 2026-11-29:** model po stanju postoji (Docs/PLAN_AllBlocks.md), ploča ima
donji, gornji i dvostruki model. Poluga i gumb rade na klik, ploča se slaže u dvostruku i bira
polovicu po mjestu klika. Ostaje tekst znaka i stojeći znak.

## 0g. Game target se ne prevodi

`Build.bat MinecraftClone Win64 Development` (igra bez editora) pada na
`FStaticMaterial(Material, SlotName, SlotName)` u `BlockModel.cpp` i
`VoxelWorldParticles.cpp`: taj konstruktor postoji samo u editor buildu.
Editor target i headless testovi rade.

## 0h. Animirane teksture blokova su mirne

Minecraftove animirane teksture (stupac sličica s `.mcmeta`; u igri su to pila rezača
kamena, upaljeno lice visoke peći i dimilice te svjetla grma s krijesnicama) uvoz bloka reže na prvu sličicu
(`import_block_textures.py`, `add_atlas`). Animacija treba materijal koji po vremenu
bira sličicu (`frametime` u tickovima, `interpolate`).

## 0i. Ovca u moru ponekad ne izađe, kopnena ponekad uđe u more

`voxel.mobwatertest` pada povremeno. Na kodu iz refaktoriranja koraka 4 ovca stvorena u moru
nije izašla u 2 od 8 pokretanja. Nakon koraka 5 (isti algoritam, drukčiji raspored frameova)
pao je u 6 od 11 pokretanja: 4 puta ovca iz mora nije izašla, a 2 puta je kopnena ovca od
12. sekunde plivala u moru (stopala 85 UU ispod plohe) do kraja testa. U oba pada te vrste
ovca iz mora izašla je već u 6. sekundi. Logovi su u `Saved/HeadlessTests/k4r*_mobwatertest.log`
i `k5r*_mobwatertest.log`. Treba naći zašto ovca u moru ne nađe put na kopno i kojim putem
kopnena dođe u more, iako filtar navigacije i cilj bijega isključuju vodu.

## 0j. Zombi ne skida zdravlje igraču

Od koraka 11 refaktoriranja igrač ima zdravlje (20) i prima štetu kroz istu metodu `Hurt(FDamageSource, iznos)`
kao stvorenja, s prozorom nepovredivosti od 0.5 s. Nitko ga ipak još ne zove: udarac zombija u
`AZombie::PerformAttack` samo ispiše "HIT!". Prije uključivanja trebaju srca u HUD-u, smrt i ponovno rađanje
na spawnu (Minecraftov `ServerPlayer.die` i respawn), inače igrač ne vidi koliko mu je ostalo, a na nuli se
ništa ne dogodi. Udarac je tada `Player->Hurt(FDamageSource::MobAttack(this), AttackDamage)`, uz knockback
igrača po istoj formuli kao za stvorenja.

## 1. NavMeshBoundsVolume u leveli je divovski

**Problem:** NavMeshBoundsVolume u `Lvl_ThirdPerson` je višestruko veći od
svijeta (~28 km stranica). S tileom od 1000uu to traži 8,2M tileova — iznad
`TileNumberHardLimit` (1M), pa engine odsijeca adresabilni prostor i dijelovi
svijeta ostaju bez navmesha (log: `Navmesh bounds are too large!`).

**Trenutni workaround:** `TileSizeUU=3000` u `DefaultEngine.ini`
(`[/Script/NavigationSystem.RecastNavMesh]`) — 9× manje tileova (~912k < 1M),
pa cijeli svijet stane u limit. Vidi
[PLAN_InstancedStaticMesh.md](PLAN_InstancedStaticMesh.md), sekcija 5.2.

**Novo stanje (chunk streaming, 2026-09-27):** volumen sada PRATI igrača
(`AVoxelWorld::UpdateNavBoundsVolume` ga svaki prelazak chunka centrira na
igračev chunk), ali mu je VELIČINA i dalje autorska iz levele (~28 km).

**Pravi fix (editor):** smanjiti volumen na streaming područje: stranica
~`2 * UnloadRadius * 16 * 100` UU (uz default VisualRadius=6 → unload 8 →
~25.600 UU), visina ~5.000 UU (svijet je visok 4.800). Nakon toga se
`TileSizeUU` override u configu može maknuti (vratiti na default 1000) —
manji tileovi znače finiju granulaciju rebuilda pri kopanju.

## 1b. MaxStackSize se nigdje ne enforca

`FItemDefinition::MaxStackSize = 64` postoji (`BlockDefinition.h`, čita se iz
`Items.json`), ali ga nijedan kod ne primjenjuje — `AddItem`, `AddItemInRange`,
`PlaceOne` i ostali rastu slot neograničeno (jedan slot može držati 10.000
dirta). Fix: `GetMaxStackSize(EItemType)` helper na `UInventoryComponent`
(preko `UBlockRegistry`) + clamp na SVIM mjestima odjednom (AddItem,
AddItemInRange, PlaceOne, QuickMove, ReturnHeldItem merge), ne parcijalno.

## 1c. Lijevi klik na zauzeti slot ne radi swap

`PlaceItem` odbija ne-prazan slot ("swap dolazi kasnije",
`InventoryComponent.cpp`). Minecraft ponašanje: lijevi klik s itemom u ruci na
zauzeti slot istog tipa = merge, drugog tipa = swap ruka↔slot. Kad se uvede,
uskladiti i `PlaceOne` (desni klik na drugi tip danas je namjerno no-op).

## 2. BTTask_FindWanderLocation masovno failanje

**Problem:** `BTTask_FindWanderLocation: Could not find valid wander
location` ispisuje se ogromnom brzinom u logu - u headless testu (`-nullrhi`,
vidi sekcija "Headless Test Run" u CLAUDE.md) izmjereno ~10.000-13.000 failova
u 40-ak sekundi, za sve mobove zajedno.

**Dijagnoza:** Potvrđeno (2026-08-23), kad je uveden noise-based teren, da
problem NIJE vezan uz visinske razlike terena - identičan volumen failova
izmjeren i na potpuno ravnom testnom terenu (`HeightAmplitude=0`), znači
postojao je i prije. Uzrok je vjerojatno u
`BTTask_FindWanderLocation.cpp`: `NavSys->GetRandomReachablePointInRadius(
Origin, Creature->GetWanderRadius(), RandomLocation)` bez ikakvog cooldowna/
retry-limita - ako je `WanderRadius` velik u odnosu na dostupni navmesh oko
moba (rubovi svijeta, litice), većina nasumičnih pokušaja promašuje, a
Behavior Tree ih ponavlja gotovo bez pauze.

**Mogući fix:** smanjiti `WanderRadius` na nešto realnije u odnosu na
gustoću navmesha, i/ili dodati kratki cooldown/retry-limit u
`BTTask_FindWanderLocation` da neuspjeli pokušaji ne pune log iz frame u
frame. Treba prvo utvrditi je li ovo samo log-šum (BT ionako čeka do sljedće
prilike) ili stvarno degradira ponašanje mobova (stoje u mjestu jer nikad ne
dobiju validnu wander lokaciju).
