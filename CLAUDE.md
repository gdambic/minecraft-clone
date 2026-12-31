# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

MinecraftClone is an **Unreal Engine 5.6** voxel game recreating Minecraft mechanics.

## Build Commands

```bash
# Build via Visual Studio 2022
# 1. Open MinecraftClone.sln
# 2. Configuration: Development Editor | Win64
# 3. Build solution

# Run: Open MinecraftClone.uproject with UE5.6 Editor
# In World Settings: GameMode Override → BP_FirstPersonGameMode
```

No automated test framework is configured. Testing is manual through the editor.

### Headless Test Run (bez editora)

Igra se može pokrenuti headless (puna game logika — BeginPlay, fizika, AI,
navmesh — ali bez renderiranja) i dijagnosticirati čitanjem loga:

```powershell
# Pokreni igru bez renderera, pusti da radi 45 s, pa ugasi proces
$p = Start-Process -FilePath "C:\Program Files\Epic Games\UE_5.6\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" `
  -ArgumentList '"C:\RVS\C++GameDev\MinecraftClone\MinecraftClone.uproject"',
    '-game','-nullrhi','-unattended','-nosound','-nosplash','-log',
    '-ABSLOG="C:\putanja\do\test.log"' -PassThru
Start-Sleep -Seconds 45
if (!$p.HasExited) { Stop-Process -Id $p.Id -Force }
```

Ključni argumenti:
- `-game` — pokreće GameDefaultMap iz DefaultEngine.ini kao igru (ne editor)
- `-nullrhi` — bez GPU-a/renderiranja; game thread, fizika, AI i navmesh rade normalno
- `-unattended` — bez modalnih dijaloga koji bi blokirali proces
- `-ABSLOG="..."` — log u zadanu datoteku (inače `Saved/Logs/MinecraftClone.log`)

Zatim log pretražiti za relevantne markere, npr.:

```powershell
Select-String -Path test.log -Pattern "\[PERF\]|DEBUG|LogNavigation|Error"
```

Postojeći markeri u logu: `[PERF]` (mjerenje GenerateWorld faza),
`[BIOME]` (stupci po biomu, raspon visine i
CRC visina/bioma/terena oko (0,0), ispis prije i poslije bootstrapa; isti seed
mora dati isti CRC; `more (SeaLevel=0)` = udio stupaca pod vodom i lokvi,
`kontinentalnost` = percentili za ugađanje pragova, `najblizi ocean` i `najbliza obala` s `voxel.tp`). `[WATER]` (ploha mora: stupci pod plohom vs. stupci
s vrhom ispod mora u podacima, `OK` = prolaz; ispis na startu i na svakom soak hopu; `pogled ispod vode UKLJUCEN/iskljucen` kad se kamera spusti pod vrh vala nad morem ili izađe; `kutija vode UKLJUCENA/iskljucena` i `igrac PLIVA/vise ne pliva ... vZ=` za plivanje, vZ ~520 = skok na obalu). Brojanje ponavljajućih grešaka
(npr. wander failova) kroz vrijeme dobro otkriva radi li nešto trajno ili
se samo sporo inicijalizira.

Sve headless testove redom pokreće `bash Scripts/run_headless_tests.sh <prefiks>` (Git Bash, editor
zatvoren); logovi su u `Saved/HeadlessTests/`, a na kraju ispiše završnu liniju svakog testa. Iza prefiksa može
doći popis testova; `bash Scripts/run_headless_tests.sh <prefiks> $(python Scripts/affected_tests.py)` pokrene samo
testove koji pokrivaju datoteke izmijenjene prema HEAD-u (tablica sustava i testova je u skripti).

Ograničenja: nema vizualne provjere (highlight, animacije) ni input
interakcije — to ostaje ručni test u editoru.

Dodatni argument `-VoxelSoakTest` pokreće automatski streaming test: teleport
hopovi (uklj. negativne koordinate) + CRC provjera determinizma regeneracije +
retained-modified provjera. Markeri u logu: `[SOAK]` (`GOTOVO: rehash OK=N,
FAIL=0` i `RETAINED OK` = prolaz). Za ručni test streaminga u editoru:
konzolna komanda `voxel.tp <gridX> <gridY>`.

Kopanje i pukotine mjeri `voxel.cracktest [item...]` (default `None
WoodenPickaxe`): kopa blok ispod igrača simuliranim frameovima i za svaku fazu
ispiše `[CRACK] blok=... faza=N`, a na kraju `[CRACK] lom t=... (ocekivano ...)`.
U headless runu se proces nakon testova sam ugasi.

Pickup dropa mjeri `voxel.pickuptest`: spawna drop u pickup zoni igraca i jedan
izvan nje; `[PICKUP] ... pokupljen nakon 0.50 s` i `let gotov nakon 0.150 s` =
prolaz (dalji drop se ne smije pokupiti). Proces se nakon testa sam ugasi.

Plivanje mjeri `voxel.swimtest`: baci igrača u najbliže more dublje od 8
blokova, pusti ga da tone, drži razmak do površine i na njoj, pa ga pusti;
`[WATER] swim t=... mod=... sredina-povrsina=... vZ=...` svakih 0.1 s
(tonjenje ~160 UU/s, dizanje ~190 UU/s). Baci i Dirt drop u more:
`[WATER] drop ... izronio nakon ~1.5 s`. Proces se nakon testa sam ugasi.

Mobove uz more provjerava `voxel.mobwatertest`: ovce na obali bježe od igrača prema
moru, jedna ovca je stvorena u moru; `[WATER] mob test GOTOVO: ... najvise 0 ... -> OK`
= prolaz. `voxel.mobs.avoidwater 0` isključuje popravak za usporedbu. Svakih 10 s
log ispiše `[WATER] stvorenja u moru: N od M`.

Mace mjeri `voxel.macetest`: vrtnja i bacanje u stvorenje 5 blokova ispred igraca (najblizi neprijatelj, inace bilo koje),
pa bacanje s ponovnim pritiskom (kugla padne i lezi) i pustanje; `[MACE] t=... A -> B`
su promjene stanja, `[MACE] test GOTOVO: ... -> OK` = prolaz. `voxel.mace.log 1`
ispisuje stanja i pogotke u igri. Proces se nakon testa sam ugasi.

Zombija mjeri `voxel.zombietest`: prati zombija koji lovi igrača 14 s, pa ga
ozlijedi i ubije. `[ZOMBIE] test: ... mesh=SK_Zombie anim=ABP_Zombie_C` potvrđuje
assete, a `[ZOMBIE] test: nav ...` položaj zombija i igrača, način kretanja i jesu li na navmeshu; linije `lov/ozljeda/smrt` daju walkSpeed, agresivnost, napad, tint i kutove
kostiju od rest poze (GetAngle 0..360, pa 360-x = x na drugu stranu): ruka ~120
dok ima metu, noga do walk*80, root do 90 pri smrti; `GOTOVO: ... uklonjen -> OK`
= prolaz. Proces se nakon testa sam ugasi.

Let mjeri `voxel.flytest`: dvostruki skok, dizanje, lebdenje, let i sprint-let,
klizanje nakon puštanja, 20 s sprint-leta uz provjeru streaminga, slijetanje
Shiftom i prekid leta u moru; `[FLY] stream ... nedovrseno u radijusu` prati
kasni li izgradnja chunkova, `[FLY] test GOTOVO: ... -> OK` = prolaz (očekivano
dizanje 750, let 1089, sprint 2178 UU/s). `voxel.fly.allow 0` zabranjuje let.
Proces se nakon testa sam ugasi.

Špilje provjerava `voxel.cavetest`: generira 9×9 chunkova oko igrača i ispiše
`[CAVE]` linije s udjelom šupljina po pojasevima visine, brojem otvora na površini
i trajanjem generacije chunka sa špiljama i bez njih; `[CAVE] test GOTOVO: dodir mora
i spilje 0 ..., stabla nad rupom 0 ... -> OK` = prolaz (provjerava i da upit za jednu
točku daje isto što i generacija chunka, da je najdonji sloj Bedrock i da ispod Z −63
nema Stonea). Linije `[CAVE] blok <ime> ... po chunku` daju broj blokova svakog tipa,
uključujući rude. `voxel.slice` snimi okomiti presjek svijeta
kroz igrača kao PNG u `Saved/VoxelSlices/` (512×256, piksel = blok; `voxel.slice y`
za drugu os, `voxel.slice z -40` za vodoravni rez 512×512 na visini −40); putanja je u
logu kao `[CAVE] presjek spremljen`. Obje komande rade i na neučitanim chunkovima, a
proces se nakon njih sam ugasi. `[CAVE] konfiguracija` na startu ispiše pročitani
`Underground.json`.

Vizuale podzemlja provjerava `voxel.deeptest`: igrača spusti u najbližu špilju, pa
vrati na površinu; `[DEEP] u spilji: ... bez vizuala 0 ... predalekih odsjecaka 0` i
`[DEEP] test GOTOVO: vizuali u spilji potpuni, uklanjanje radi -> OK` = prolaz. Soak
test na kraju ispiše `[PERF] vizuali u streamingu` (prosjek ms i instanci po chunku) i
`[PERF] vizuali podzemlja` (broj i trajanje odsječaka). Proces se nakon testa sam ugasi.

Baklje provjerava `voxel.torchtest`: nad igračem sagradi mali poligon, postavi baklju na
pod i na zid, pokuša na strop i na lišće, provjeri razine svjetla (i protiv neovisnog
izračuna), prolaznost, ponovno učitavanje chunka, otpadanje i recept;
`[TORCH] ... -> OK` po provjeri i `[TORCH] test GOTOVO: neuspjelih provjera 0 -> OK` =
prolaz. `voxel.light.intensity` (1.0) namješta jačinu svjetla blokova. Proces se nakon
testa sam ugasi.

Plamen i dim baklje provjerava `voxel.particletest`: mjesto nastanka čestica, trajanje,
gibanje (dim staje pod stropom) i učestalost (očekivano 0.183 po ticku za baklju u ćeliji
igrača); `[PARTICLE] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. `voxel.particles 0`
gasi čestice. Proces se nakon testa sam ugasi.

Svjetlo baklje na stvorenjima i dropovima provjerava `voxel.entitylighttest`: uz baklju
stvori dropove, zombija i ovcu i provjeri da im materijal nosi svjetlinu ćelije u kojoj
su, a bez baklje nulu; `[ENTITYLIGHT] igrac: <mesh> ... prima svjetlo` ispiše materijale
igrača; `[ENTITYLIGHT] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon
testa sam ugasi.

Krampe provjerava `voxel.pickaxetest`: recept svake krampe (3 komada materijala iznad 2
štapa), ikonu, što koja krampa može požeti (ugljen, željezo, dijamant) i vrijeme kopanja
kamena (drvena 1.15 s, kamena 0.60, bakrena 0.45, željezna 0.40, zlatna 0.20, dijamantna
0.30) te, 5 s nakon starta, da svaka krampa leži kao drop u izložbi kod spawna;
`[PICKAXE] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon
testa sam ugasi.

Sjekire, lopate i mačeve provjerava `voxel.tooltest`: recept svakog alata u svakom
materijalu (sjekira i zrcalno), štetu i brzinu napada, vrijeme kopanja (sjekira deblo: drvena
1.50 s, kamena 0.75, bakrena 0.60, željezna 0.50, zlatna 0.25, dijamantna 0.40; lopata zemlju:
0.40, 0.20, 0.15, 0.15, 0.10, 0.10), kopanje rukom po Minecraftovoj čvrstoći te, 5 s nakon
starta, da svaki alat leži kao drop u izložbi; `[TOOL] test GOTOVO: neuspjelih provjera
0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Peć provjerava `voxel.furnacetest`: recept (i s miješanim kamenom), smjer pri postavljanju,
kopanje, taljenje korak po korak (jedan predmet 200 tickova, jedan ugljen osam predmeta,
gorivo se ne pali bez ulaza, napredak se bez vatre vraća po dva), svjetlo 13 dok gori,
čestice, pravila polja i Shift+klika kroz igračev inventar, mirovanje dok je chunk izvan
memorije, ispadanje sadržaja i primjerak u izložbi; `[FURNACE] test GOTOVO: neuspjelih
provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Građevine po nacrtu provjerava `voxel.buildtest [ime]` (default `green-atv`): asseti blokova
nacrta, obrisi blokova koji vise na susjedu (zakret stanja) i svaki blok na svom mjestu u
svom stanju, odmah i nakon 2 s; `[BUILD] sloj N od M: ...` po sloju i `[BUILD] test GOTOVO:
neuspjelih provjera 0 -> OK` = prolaz. `voxel.build <ime> [instant]` složi građevinu iz
`Content/Data/Structures/<ime>.json` tri bloka ispred igrača, sloj svakih pola sekunde;
bez imena ispiše nacrte. Proces se nakon testa sam ugasi.

Modele po stanju provjerava `voxel.modeltest`: ploču s tri modela (donja, gornja, dvostruka)
i ogradu složenu iz dijelova, obris svakog stanja, selidbu instance pri promjeni stanja,
dvostruku ploču i ponovno učitavanje chunka; `[MODEL] test GOTOVO: neuspjelih provjera 0 -> OK`
= prolaz. Proces se nakon testa sam ugasi.

Tickove blokova provjerava `voxel.ticktest`: odgođeni tick, pad šljunka (s pet blokova 17
tickova, po Minecraftovoj formuli), stupac kojem nestane oslonac, pad na baklju, chunk izvan
memorije i nasumični tick (broj dodijeljenih prema očekivanom); `[TICK] test GOTOVO: neuspjelih
provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Desni klik provjerava `voxel.usetest`: polugu (prebacuje se), gumb (pritisne se i vrati nakon
20 tickova) i ploču koja po mjestu klika postaje gornja, donja ili dvostruka; `[USE] test GOTOVO:
neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Plijen blokova i sadržaj bloka provjerava `voxel.loottest`: svaki blok 20000 puta s istim sjemenom
(kamen kaldrmu, trava zemlju, rude po broju komada iz jara, šljunak kremen 10 %, lišće sadnicu 5 % i
štap 2 % po 1-2, dvostruka ploča dvije), zidne inačice po tablici stojeće, Bedrock ništa, Limestone
sebe, pa u svijetu dvostruku ploču, kopanje bez pravog alata i sadržaj peći (nastanak, brisanje kad
na mjestu više nije peć, ispadanje); `[LOOT] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. Pri
učitavanju `[LOOT] tablica <blok>: igra jos nema ...` navodi predmete i alate iz tablice kojih igra
još nema (Silk Touch grane, škare, jabuka). Proces se nakon testa sam ugasi.

Kocke iz Minecrafta (korak 3 plana svih blokova) provjerava `voxel.cubetest`: potpunost svakog
bloka iz `Content/Data/Generated/Blocks.json`, podaci prema jaru (vrijeme kopanja, alat, razina),
os debla po kliknutoj stranici, smjer glazirane terakote, svjetlo kroz staklo, guljenje sjekirom,
recepti i gorivo; `[CUBE] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon testa
sam ugasi.

Blokove s modelom iz koraka 4 provjerava `voxel.shapetest`: model za svako stanje, ploča (donja,
dvostruka, lom daje dvije), tepih (oslonac), os lanca, drveni gumb 30 tickova i recepti;
`[SHAPE] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Spajanje ograda, zidova, staklenih ploča i rešetki provjerava `voxel.connecttest` (pravila iz
`FenceBlock`, `IronBarsBlock` i `WallBlock`, stup i visoke strane zida, odspajanje);
`[CONNECT] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Stepenice provjerava `voxel.stairtest` (postavljanje, oblik po susjedima, kolizija, visina koraka
0.6 bloka), a vrata, poklopce i vrata ograde `voxel.doortest` (polovice, šarka, otvaranje, lom,
prolaznost otvorenih vrata ograde, kolizija ograde 1.5 bloka, zvukovi);
`[STAIRS]`/`[DOOR] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Znakove provjerava `voxel.signtest`: stojeći (16 smjerova po pogledu), zidni, viseći sa stropa (ravan
ili na V-lancima) i sa zida, obris po stanju prema dumpu, oslonac (`isSolid`, sredina donje stranice) i
recepti; `[SIGN] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Tekst na znaku provjerava `voxel.signtexttest`: širine Minecraftovog fonta (`Generated/Font.json`,
atlas `/Game/UI/Signs/T_FontAtlas`), upis (širina retka 90, viseći 60), položaj teksta na obje strane,
strana prema igraču, boja (dye) i brisanje pri lomu; `[SIGNTEXT] test GOTOVO: neuspjelih provjera 0 -> OK`
= prolaz. Proces se nakon testa sam ugasi.

Skelu provjerava `voxel.scaffoldtest`: udaljenost do oslonca (0-7) i `bottom`, postavljanje skelom na skelu
(gore, vodoravno, uz Shift), rušenje bez oslonca i pad, pod skele po liku (`FindScaffoldingFloorZ`, vrh samo
iznad i bez Shifta) i igrač koji stoji na tornju i uz Shift se spušta 300 UU/s; `[SCAFFOLD] test GOTOVO:
neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Korak 5 (pijesak, snijeg, zemljani put) provjerava `voxel.groundtest`: slojevi snijega (visina, kolizija,
dodavanje, zamjena jednog sloja), oslonac, otapanje uz svjetlo iznad 11, plijen (`entity_properties`), put
lopatom i povratak u zemlju, recepti i pad pijeska; `[GROUND] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz.
Proces se nakon testa sam ugasi.

Lišće i sadnice (korak 6, dio 6a) provjerava `voxel.leaftest`: podaci lišća svih drva (14 stanja) i biljaka
(model po stanju, kolizija samo azaleje), boja (smreka 619961, breza 80A755, ostalo boja bioma), udaljenost lišća
stabala iz generatora, udaljenost uz deblo i trulenje, `persistent`, postavljanje sadnica (zemlja, glina za azaleju
i mangrovu) i otpadanje bez zemlje; `[LEAF] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon
testa sam ugasi.

Travu, cvijeće i dvostruke biljke (dio 6b) provjerava `voxel.planttest`: podaci 29 biljaka (zamjenjive, boja trave),
nasumični pomak modela prema Minecraftovom `getOffset` iz dumpa, širina križnog modela (`rescale`), svijetli elementi
grma s krijesnicama, podloga (mrtvi grm na pijesku), zamjena trave pri postavljanju, polovice dvostrukih biljaka i
njihov plijen, plijen sa škarama, škare (recept, lišće 0.05 s, vuna 0.25 s) i oko-cvijet po dobu dana;
`[PLANT] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. `voxel.time [ticks]` ispiše ili postavi doba dana
(24000 po danu, oko-cvijet je otvoren od 12600 do 23401). Proces se nakon testa sam ugasi.

Koštano brašno (dio 6c) provjerava `voxel.bonemealtest`: pravilo brašna po bloku (`"bonemeal"` u `Blocks.json`), recepti
i zvuk, rast niske trave i paprati, širenje grmova i suhe trave, dvostruko cvijeće, mangrova, travnati blok (prosjek 50
brašna: 17.7 niskih trava, 2.87 cvijeta), cvijeće po biomu i iskre (`MI_ParticleGlint`); `[BONEMEAL] test GOTOVO:
neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Pune blokove biljaka (dio 6d) provjerava `voxel.plantblocktest`: bundevu i škare (izrezbarena gleda na kliknutu
stranicu, odozgo prema igraču), lubenicu (3-7 kriški), stranice bloka gljive po susjedima, rubne plohe korijenja mangrove
i koštano brašno na mahovini (`VegetationPatchFeature`: u prosjeku 28 stupaca, biljka na 0.6 njih); `[PLANTBLOCK] test
GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Plosnate i viseće biljke (dio 6e) provjerava `voxel.flatplanttest`: latice i lišće na tlu (komad gleda prema igraču,
klik istim predmetom doda komad do četiri, brašno), svjetlucavi lišaj (stranice na punim stranicama susjeda, svjetlo 7,
širenje brašnom), povijušu (penjalica, drži se povijuše iznad, rast nasumičnim tickom: dolje, u stranu i gornja stranica
svaki 1/24 ticka), blijedi mahovinasti tepih (stranice none/low/tall, tepih bez dna iznad), viseći korijen, viseću mahovinu
(niz se ruši tick po tick) i spore cvijeta spora (1 koja pada i 14 u zraku po animateTicku); `[FLATPLANT] test GOTOVO:
neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Biljke koje rastu bez neba (dio 6f) provjerava `voxel.caveplanttest`: kakao (deblo prašume, rast 1 od 5 nasumičnih tickova,
brašno, otpadanje s tri zrna), špiljske vriježe (vrh i tijelo, rast 0.1 po ticku s bobicama 0.11, svjetlo 14, branje desnim
klikom, rušenje tick po tick), bambus (mladica, brašno do visine 12-16, lišće, mač ga lomi odmah), veliki kapljičasti list
(stabljika, brašno, nagib pod igračem: unstable@0 partial@10 full@20 none@120 tickova) i mali kapljičasti list (brašnom veliki
visine 2-5); `[CAVEPLANT] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Škrinju i bačvu (korak 7, dio 7a) provjerava `voxel.chesttest`: podaci i recepti, smjer prema igraču, spajanje u
dvostruku škrinju (i Shiftom s kliknutom), razdvajanje pri lomu, blokiranje punim blokom iznad, poklopac (0.1 po ticku,
stanje `lid` i actor dok je podignut), jedan zvuk dvostruke između polovica, 54 polja (prvo desna polovica), Shift+klik
po `ChestMenu`, ispadanje sadržaja, bačva u šest smjerova sa svojstvom `open` i otvaranje kroz lik;
`[CHEST] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Visoku peć, dimilicu i plijen svinje i ovce (dio 7b) provjerava `voxel.blasttest`: podaci i recepti, recepti taljenja po
vrsti (`blasting` rude, `smoking` meso, 100 tickova), gorivo upola kraće (ugljen 800 tickova, i dalje osam predmeta),
odbijanje tuđih recepata, Shift+klik u dimilicu, dim (visoka peć na prednjoj stranici, dimilica 1.1 bloka iznad dna),
tablice plijena stvorenja (20000 izvlačenja: svinja 1-3 svinjetine, ovca 1-2 ovčetine i vuna svoje boje, ostrižena bez vune,
`furnace_smelt` dok gori) i stvarno ubijenu svinju i ovcu; `[BLAST] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz.
Proces se nakon testa sam ugasi.

Rezač kamena (dio 7c) provjerava `voxel.stonecuttertest`: podaci, obris i kolizija 9 piksela, recept i plijen, 131 recept
`stonecutting` poredan po id-u, polja ulaza i rezultata (46 i 47 dok je prozor otvoren), uzimanje rezultata lijevom, desnom
i punom rukom (svako troši jedan predmet ulaza), zvuk rezanja jednom po ticku, Shift+klik po `StonecutterMenu` (i s punim
inventarom), povrat ulaza pri zatvaranju i prozor (gumb recepta, kotačić, klizač); `[STONECUTTER] test GOTOVO: neuspjelih
provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Kompostište i tegle (dio 7d) provjerava `voxel.composttest`: šanse kompostiranja (`Generated/Compostables.json`, lišće 0.3,
gljiva 0.85, udio od 20000 pokušaja), punjenje sa zvukom i deset iskri, klik koji ide dalje (zemlja, prazna ruka), prijelaz
7 -> 8 nakon 20 tickova, vađenje koštanog brašna, sadnja i vađenje svih 29 biljaka u teglu (i kroz lik), recepti (tegla od
cigli, cigla iz grude gline) i oko-cvijet u tegli; `[COMPOST] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. Proces se
nakon testa sam ugasi.

Police, gramofon i ukrasnu posudu (dio 7e) provjerava `voxel.shelftest`: podaci, 21 ploča i recepti, polje police po točki
pogotka (prednja stranica, tri dijela slijeva nadesno), zamjena cijele hrpe s rukom i zvukovi, prikaz predmeta (`AShelfItemsActor`,
mjerilo 0.25, 0.25 prema stražnjoj ploči), ploča u gramofonu (has_record, natpis "Now Playing" 60 tickova, nota svakih 20 tickova,
kraj nakon trajanja + 20), izbacivanje i lom, posuda (komad po komad, visina zvuka 0.7 + 0.5 * punoća, sedam oblaka prašine,
ljuljanje po `DecoratedPotRenderer`u, krampa je razbije u četiri cigle); `[SHELF] test GOTOVO: neuspjelih provjera 0 -> OK` =
prolaz. Proces se nakon testa sam ugasi.

Stvaratelj mobova i jaja za stvaranje (dio 7f) provjerava `voxel.spawnertest`: podaci bloka i jaja (`"spawnEgg"`: vrsta;
širina i visina iz `Entities.json`), sadržaj nastao pri postavljanju (kašnjenje 20), prazan stvaratelj, jaje na stvaratelju, razdioba kašnjenja
200-799, stvaranje zombija u mračnoj sobi do granice od šest, igrač dalji od 16 blokova, vrtnja (1000 / (kašnjenje + 200)) i
čestice, stvorenje u kavezu (`ASpawnerDisplayActor`, mjerilo 0.53125 / najveća dimenzija), baklja koja priječi zombija, ovca
samo na travi uz svjetlo veće od 8, jaje na tlo (visina po koliziji, ploča) i lom bez plijena; `[SPAWNER] test GOTOVO:
neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Fenjer i svjetiljku od bundeve (korak 8) provjerava `voxel.lanterntest`: podaci, obris i kolizija po stanju, recepti
(fenjer od grumena oko baklje, grumen, lanac), postavljanje (`getNearestLookingDirections`: pod, strop, bok bloka, pogled
gore), oslonac na sredini stranice po stanju (ograda, lanac po osi, ploča, fenjer), otpadanje, svjetlo i plijen;
`[LANTERN] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Bakar (korak 9, dio 9a) provjerava `voxel.coppertest`: podaci 48 bakrenih blokova (stupanj oksidacije, sljedeći i
prethodni stupanj, vosak), recepti, oksidacija u nasumičnom ticku po `ChangeOverTimeBlock` (bez susjeda 0.0427 i 0.0569
po ticku, manje oksidiran susjed do udaljenosti 4 zaustavlja), stanje nakon promjene, sjekira (struganje, skidanje voska),
saće i čestice voska; `[COPPER] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Bakrene oblike (dio 9b) provjerava `voxel.coppershapetest`: podaci 48 blokova, recepti, vrata (oksidira donja polovica,
gornja je slijedi), bakrena škrinja (spajanje bakrenih, manje oksidirana pri postavljanju, sadržaj ostaje, oksidira lijeva
polovica dok je zatvorena), stanje lanca, fenjera i rešetke i bakrena baklja sa zelenim plamenom;
`[COPPERSHAPE] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Ametist i ukrasne blokove (dio 9c) provjerava `voxel.amethysttest`: podaci pupoljaka i grozda (svjetlo 1, 2, 4, 5), obris po
smjeru, recepti, postavljanje na kliknutu stranicu i otpadanje bez čvrste stranice iza, rast iz pupajućeg ametista (1/5 po
ticku, jedan od šest smjerova, mali -> srednji -> veliki -> grozd), plijen (grozd krampom 4 krhotine po oznaci predmeta
`cluster_max_harvestables` iz `Generated/ItemTags.json`, inače 2) i grumen smole kao lišaj bez svjetla; `[AMETHYST] test
GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Blok sluzi i paučinu (dio 9d) provjerava `voxel.slimetest`: podaci (i trenje leda), recepti (blok sluzi, vuna od konca,
skela), kopanje paučine (mač i škare 0.40 s s plijenom, rukom 20 s bez), igrač pada 8 blokova na sluz i odskoči do visine
Minecraftove simulacije (516.2 UU), uz Shift ne odskoči, hod po sluzi 0.2724 brzine hoda, led (hod i klizanje 0.8918 po ticku),
hod kroz paučinu 0.1135 brzine hoda, pad kroz paučinu -7.84 UU/s, zombi na sluzi i u paučini; `[SLIME] test GOTOVO: neuspjelih
provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Zvono (dio 9e) provjerava `voxel.belltest`: postavljanje (pod i strop po pogledu, zid, dva zida, bok ploče), prijelaz
između jednog i dva zida i otpadanje, zvonjava samo po pravoj strani (`isProperHit`, ne iznad 0.8124 bloka), ljuljanje tijela
50 tickova (`sin(t/π)/(4+t/3)` oko (8, 12, 8), rub od strane udarca) i plijen; `[BELL] test GOTOVO: neuspjelih provjera 0 -> OK`
= prolaz. Proces se nakon testa sam ugasi.

Glave mobova (dio 9f) provjerava `voxel.skulltest`: podaci četiri vrste (stojeća i zidna), model iz `SkullModel` (šešir 0.25 piksela
veći, lice po stanju), obris, postavljanje (16 smjerova prema igraču, zidna uz susjed koji nije zamjenjiv, klik na pod uvijek
stojeća), opstanak bez oslonca i plijen; `[SKULL] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Blokove u svijetu (korak 10) provjerava `voxel.worldtest`: za najbližu pustinju i obalu generira 7×7 chunkova i provjeri
slojeve (tri sloja pijeska, pa pješčenjak 0-30 u pustinji i 0-6 na obali po noiseu `surface_secondary`), raspodjelu debljine
pješčenjka na 2048×2048, da pijesak nigdje ne visi nad zrakom (strop je pješčenjak), da biom nema stabala i da je dno pod plitkim
morem pijesak, a pod dubokim šljunak. Za diskove pijeska, gline i šljunka (`"disks"` u `Underground.json`) generira isto
područje i bez njih i provjeri da je svaka razlika u krugu diska s ishodištem u vodi nad dnom. Za biljke (`Vegetation.json`)
generira ravnicu, unutrašnjost pustinje i obalu s biljkama i bez njih: svaka razlika mora biti biljka u zraku, na tlu koje
podnosi, izvan mora, s cijelom dvostrukom biljkom; `[WORLD] biljke, <podrucje> ... po chunku:` daje broj ćelija svake biljke. Za geode (`"geodes"` u `Underground.json`)
nabroji ishodišta na 64×64 chunka i za tri najbliže spawnu provjeri da je svaka razlika u kocki geode, a svaki pupoljak
okrenut od pupajućeg ametista; `[WORLD] geoda N u (x,y,z): ...` daje broj blokova svakog sloja.
`[WORLD] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Luk i strijele provjerava `voxel.bowtest`: podaci i recepti (lukovi od kositra, bronce i zlata, strijela, bronca,
taljenje sirovog kositra), jačina iz tickova napinjanja, štetu iz brzine, napinjanje (kretanje x0.2, vidno polje 0.85),
hitac svakog luka (brzina 3, 3.5 i 4 bloka po ticku), let (gravitacija 0.05, otpor 0.99, u moru 0.6), zabijanje u blok
i pad kad blok nestane, nestanak nakon 1200 tickova, pogodak i odbijanje od zombija, pokupljanje i pravi hitac u teren;
`[BOW] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Ljestve i penjanje provjerava `voxel.climbtest` (počinje 4 s nakon starta, kad igrač stoji na
tlu): postavljanje, penjanje 235.2 UU/s, spuštanje 300 UU/s, Shift 0, otpadanje bez zida;
`[CLIMB] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Putovanje među svjetovima provjerava `voxel.traveltest` (Docs/PLAN_Stargate.md): u glavnoj mapi iskopa blok, postavi
škrinju i označi inventar, otvori svijet World2 (`/Game/Worlds/Lvl_World2`) i provjeri preneseni inventar i nasumično
pojavljivanje na kopnu unutar granica, pa se vrati i provjeri da su izmjene ostale; `[TRAVEL] test GOTOVO: neuspjelih
provjera 0 -> OK` = prolaz. Ručno: `voxel.travel <svijet|/Game/put/mape>`. Proces se nakon testa sam ugasi.

Granice konačnog svijeta provjerava `voxel.boundstest`, pokrenut s `-VoxelWorld=World2` (JSON svijeta iz
`Content/Data/Worlds/`, Docs/PLAN_Stargate.md): granice i seed iz JSON-a, nijedan chunk izvan granica, prazni stupci izvan
granica, vizual odrezane stijene, odbijeno postavljanje i igrač koji stane uz nevidljiv zid; `[BOUNDS] test GOTOVO:
neuspjelih provjera 0 -> OK` = prolaz. Proces se nakon testa sam ugasi.

Vrata Stargatea provjerava `voxel.stargatetest` (Docs/PLAN_Stargate.md): 64 Stargateuma u hotbaru, prsten 5×5 u obje osi
(15. blok ne aktivira, 16. aktivira), gašenje slomljenim prstenom i blokom u otvoru, prsten od kamena i polegnut prsten,
faze prikaza (`AStargateEffectActor`: chevroni svakih 0.5 s, kawoosh od 4.0 s, horizont ustaljen nakon 5.2 s, prije toga
prolazak ne vodi nikamo; gašenje uvuče horizont u 0.6 s),
prolazak pokraj prstena i kroz otvor u World2, preneseni inventar, dolazna vrata s praznim otvorom, igrač ispred njih okrenut
od vrata, granice, prolazak kroz dolazna vrata (ne vodi nikamo) i lom bloka prstena. `[STARGATE] vrata aktivna/ugasena` i
`igrac prosao kroz vrata` bilježe vrata i u igri, a `[STARGATE] vrata (...): biranje/kawoosh/horizont ustaljen/gasenje`
faze prikaza (materijale gradi Tools > MinecraftClone > Build Stargate Materials); `[STARGATE] test GOTOVO: neuspjelih provjera 0 -> OK` = prolaz. Proces se
nakon testa sam ugasi.

Knockback se mjeri komandom `voxel.kbtest [jacina...]` (default `0.4 0.9`
blokova/tick): odbaci stvorenje najbliže igraču i u log ispiše `[KB]` linije s
jačinom, brzinom i dometom pri doskoku. U headless runu (`-ExecCmds="voxel.kbtest"`)
proces se nakon testova sam ugasi da se log flusha.

## Architecture

### Coordinate System
- **X** = Width, **Y** = Length, **Z** = Height (Z is UP, unlike Minecraft's Y-up)
- Block Size = 100 Unreal Units

### Core Classes (Source/MinecraftClone/, mape po domeni)

| Class | Purpose |
|-------|---------|
| `AVoxelWorld` | Fasada svijeta (opći API: `GetBlockTypeAt`, `SetBlockType`, `PlaceBlockAt`...) i koordinator sustava ispod; `SetBlockType` i `UnloadChunk` redom zovu sustave |
| `FVoxelChunkMap` / `FVoxelChunkStreamer` | Pohrana chunkova (Minecraftov ChunkMap: učitani, sačuvani izmijenjeni, generacija na workeru) i odluke streaminga po udaljenosti od igrača (`World/`) |
| `FBlockLightEngine` / `FBlockTickScheduler` | Svjetlo blokova nad pohranom (BlockLightEngine) i odgođeni tickovi blokova (LevelTicks); svijet ih drži iza `TPimplPtr` |
| `UVoxelChunkRenderer` | Prikaz chunkova: ISM instance površine i odsječaka podzemlja po chunku (`FChunkRenderData`), pogodak -> ćelija (`ResolveHit`) |
| `UVoxelWaterComponent` | More: ploha i navigacija mora po chunku, pogled ispod vode, kutija za plivanje, `[WATER]` dijagnostika |
| `UBlockParticleComponent` | Čestice blokova (Minecraftov ParticleEngine): gibanje i prikaz; koji blok ih ispušta odlučuje `animateTick` svijeta |
| `UBlockEntityRenderDispatcher` | Prikaz sadržaja blokova (`Blocks/BlockEntityRenderers.h`): renderer po vrsti (znak, polica, stvaratelj, škrinja, zvono, posuda) |
| `UWorldTravelSubsystem` | Putovanje među svjetovima (GameInstanceSubsystem, Docs/PLAN_Stargate.md): svaki svijet je zasebna mapa; prenosi inventar igrača i čuva izmijenjene chunkove i sadržaj blokova napuštenog svijeta po ključu mapa + JSON svijeta (`Travel`, `voxel.travel`) |
| `UStargateComponent` | Vrata Stargatea na `AVoxelWorld` (Docs/PLAN_Stargate.md): prsten 5×5 od Stargateuma prepozna iz `NotifyNeighborsChanged`, gasi ga slomljen prsten ili blok u otvoru, prolazak središta igrača kroz otvor otvara svijet iz `StargateDestination`; dolazna vrata na mjestu pojavljivanja (`BuildArrivalGate`) |
| `UVoxelWorldSubsystem` | Pristup svijetu: `UVoxelWorldSubsystem::GetVoxelWorld(this)` umjesto pretrage actora; `GetLevel` daje isti svijet kroz sučelje `IVoxelLevelAccessor`/`IVoxelLevelReader` (`VoxelLevel.h`, Minecraftovi LevelAccessor i LevelReader). Registar svijet dohvati jednom (`GetRegistry()`) |
| `UBlockRegistry` | Podaci igre iz `Content/Data` (GameInstanceSubsystem): učita ih u kataloge `FBlockCatalog`, `FItemCatalog`, `FSoundCatalog`, `FBiomeCatalog`, `FLootTableCatalog` i `FEntityTypeCatalog` i fasada je nad njima (`GetBlockDefinition`, `GetItemDefinition`, `GetEntityType`...; cijeli katalog `GetBlocks()`, `GetItems()`...), sve po const referenci |
| `UItemRenderCache` | Prikaz predmeta (GameInstanceSubsystem): ikona, materijal bloka za ruku, materijal slike, ekstrudirani meshevi, slike napinjanja i strijele u letu; svaki asset se učita jednom |
| `UMinecraftCloneSettings` | Asseti koje kod koristi po imenu (Project Settings > Game > MinecraftClone, `UDeveloperSettings` sa soft referencama): klase prozora, font znaka, materijal slike, zvuk pokupljanja, čestice, pukotine...; `GetDefault<UMinecraftCloneSettings>()` |
| `UGameClockSubsystem` | Jedan sat igre: tick od 1/20 s s fazama po `ServerLevel.tick` (odgođeni tickovi blokova, nasumični, entiteti, sadržaj blokova, klijent), vrijeme igre i doba dana (`voxel.time`, nebo); klase se prijave u fazu (`Register`), prikaz čita `GetPartialTick` |
| `FVoxelChunk` / `VoxelGrid` | Chunk 16×16×256, Z −128..127 (flat array, Air=0) + koordinatni helperi (`VoxelChunk.h`) |
| `FChunkGenerator` | Čista, thread-safe generacija podataka chunka (teren+špilje+stabla+showcase, `ChunkGenerator.h`) |
| `FCaveGenerator` | Špilje po Minecraftovim formulama (dvorane, tuneli, uski prolazi, ulazi); čista funkcija seeda i koordinata (`CaveGenerator.h`) |
| `FUndergroundGenerator` | Slojevi kamena (Bedrock, Deepslate) i nakupine kamena i ruda - port Minecraftovog `OreFeature` (`UndergroundGenerator.h`) |
| `FVegetationGenerator` | Biljke na površini po `Vegetation.json` - port `RandomPatchFeature` i `placed_feature` lanca, `SimplexNoise` za broj nakupina (`VegetationGenerator.h`) |
| `FBlockBehavior` | Ponašanje bloka (Minecraftova klasa `Block`): jedna instanca po vrsti, bira je `behavior` iz `Blocks.json` (`FBlockBehavior::Create` u `BlockBehavior.cpp`); oslonac, stanje pri postavljanju, stanje po susjedima, tickovi, desni klik bez predmeta. Podklase su u `Blocks/` po Minecraftovim klasama (`TorchBlock.h`, `DoorBlock.h`, `ContainerBlock.h`...), a svijet vide samo kroz `IVoxelLevelReader/Accessor` |
| `UBlockLightReceiverComponent` | Svjetlo baklje na stvorenjima, dropovima i igraču: svjetlinu ćelije vlasnika upisuje u parametre `LightFallbackPos/Neg` njegovih materijala |
| `AFallingBlock` | Blok koji pada (šljunak): privremeni objekt umjesto bloka, korake mu daje tick blokova u `AVoxelWorld` |
| `UBowComponent` | Luk na liku (Minecraftov BowItem): desna tipka napinje, puštanje ispali strijelu jačine iz tickova napinjanja; usporava kretanje i sužava vidno polje (Docs/PLAN_Bow.md) |
| `AArrowProjectile` | Strijela u letu (AbstractArrow): 20 tickova u sekundi u jedinicama mreže, pogađa kutije kolizije blokova i stvorenja, zabije se, nestane nakon 1200 tickova, igrač je pokupi |
| `FItemBehavior` | Ponašanje predmeta (Minecraftova klasa `Item`): `UseOn` (klik na blok), `Use` (klik u zrak), `StartAttack` (buzdovan); bira ga `behavior` iz `Generated/ItemComponents.json` (`FItemBehavior::Create` u `ItemBehavior.cpp`), predmet koji postavlja blok je `FBlockItem`. Komponente alata, oružja i atributa (`FToolComponent`, `FItemAttributeModifiers`) su u `ItemComponents.h` |
| `FBlockEntity` | Sadržaj bloka (Minecraft BlockEntity, `BlockEntity.h`): osnova i podklase po vrsti (spremnik s poljima iz `containerSize`, škrinja s poklopcem, bačva, peć, gramofon, posuda, znak, stvaratelj, zvono), provjera vrste `CastBlockEntity<T>`; stvara ga ponašanje bloka (`NewBlockEntity`), čuva `AVoxelWorld` po položaju bloka; tick, ispadanje i uklanjanje su virtualne metode (`BlockEntity.cpp`, `SpawnerBlockEntity.cpp`), a promjena (`SetChanged`) javlja prikazu u svijetu da se izgradi iznova |
| `FLootTable` | Minecraftova tablica plijena bloka iz `Content/Data/LootTables` (bazeni, unosi, uvjeti, funkcije); `AVoxelWorld::GetBlockDrops` je zove pri lomu (`LootTable.h`) |
| `FContainerMenu` | Prozor s poljima (Minecraftov AbstractContainerMenu, `Inventory/ContainerMenu.h`): polja igrača i prozora pod jednim indeksom, predmet u ruci, klik, razdioba povlačenjem, dvoklik, Shift+klik (`QuickMoveStack`), zatvaranje (`Removed`); podklase `FInventoryMenu`, `FCraftingMenu`, `FFurnaceMenu`, `FChestMenu`, `FStonecutterMenu`. Otvara ga ponašanje bloka iz `UseWithoutItem` kroz `IMenuOpener` u kontekstu klika |
| `AFirstPersonPlayerController` | Mapiranje unosa i prozori: `IMenuOpener` (`OpenMenu`, `OpenTextEdit` za znak, `CloseMenu`, `ToggleInventory`), registar ekrana po `EMenuType` (`RegisterScreen`), zatvaranje kad `StillValid` padne ili igrač ode predaleko |
| `UFurnaceScreenWidget` | Prozor peći; bez WBP-a, stablo widgeta slaže u C++-u; ekrani samo prikazuju menu i šalju mu klikove |
| `BlockModel` | Model bloka koji nije kocka: Minecraftov JSON modela iz `Blocks.json` -> static mesh u memoriji (`BlockModel.h`) |
| `IHurtable` / `FDamageSource` | Šteta po Minecraftovom `DamageSource` (`Combat/DamageSource.h`): vrsta (player_attack, mob_attack, arrow, generic), uzrok i izravni entitet; `Hurt(Source, iznos)` imaju stvorenja i igrač (igrača zombi još ne udara, BACKLOG 0j) |
| `AItemDrop` | Physics-enabled dropped items with auto-pickup |
| `UInventoryComponent` | 36 polja igrača (27 glavnih + 9 traka); polja prozora i predmet u ruci su u menuu |
| `AFirstPersonCharacter` | Lik igrača: kamera, unos i povezivanje komponenti |
| `UBlockInteractionComponent` | Interakcija igrača (Minecraftovi `GameRenderer.pick`, `startAttack`, `startUseItem`): blok pod nišanom kao podatak (`FBlockHitResult`, blok ostaje ISM instanca), obris, cilj kopanja, udarac stvorenja, desni klik na blok i predmet u ruci; doseg 4.5 bloka |
| `UVoxelCharacterMovement` | Kretanje lika: let i penjanje su vlastiti načini kretanja (`MOVE_Custom`, `EVoxelMovementMode`) s prijelazima u komponenti, sprint, unos skoka i Shifta, trenje blokova, sluz, paučina, pod skele |
| `FTreeGenerator` | Static utility for procedural Oak/Birch tree generation |

### Key Enums

```cpp
// EBlockType: Air, Dirt, Stone, Grass, OakLog, BirchLog, OakLeaves, BirchLeaves, ...
//   podzemlje: Cobblestone, Deepslate, CobbledDeepslate, Bedrock, Granite, Diorite, Tuff,
//   pa po dvije inacice svake rude: CoalOre/DeepslateCoalOre, Iron, Copper, Gold, Redstone, Lapis, Diamond, Emerald
//   baklje: Torch, WallTorch (smjer zidne je u stanju bloka)
//   Furnace (strana na koju gleda i gori li su u stanju bloka)
//   gradevine po nacrtu: GreenWool, BlackWool, GrayWool, SmoothStoneSlab (type), StoneButton i Lever
//   (face + facing), OakWallSign (facing), RedstoneTorch, RedstoneWallTorch (facing)
//   OakFence (north, east, south, west; model slozen iz dijelova)
//   Stonecutter (facing; ponasanje Stonecutter otvara FStonecutterMenu i UStonecutterScreenWidget)
// EItemType: None, Dirt, Stone, Grass, OakLog, BirchLog, OakSapling, BirchSapling, ...
//   podzemlje: Cobblestone, Deepslate, CobbledDeepslate, Granite, Diorite, Tuff, Flint, Coal,
//   RawIron, RawCopper, RawGold, Redstone, LapisLazuli, Diamond, Emerald, Torch
//   krampe: StonePickaxe, CopperPickaxe, IronPickaxe, GoldenPickaxe, DiamondPickaxe (brzine i razine u komponenti alata, ItemComponents.json)
//   poluge: CopperIngot, IronIngot, GoldIngot (taljenjem sirove rude u peci)
//   Furnace, Charcoal (deblo istaljeno u peci; gori i sluzi kao ugljen)
//   sjekire, lopate i macevi: <Wooden|Stone|Copper|Iron|Golden|Diamond><Axe|Shovel|Sword>
//   (brzina kopanja, steta i brzina napada su komponente iz jara u Generated/ItemComponents.json)
//   luk i strijele (Docs/PLAN_Bow.md): RawTin, TinIngot, BronzeIngot, TinBow, BronzeBow, GoldenBow, Arrow, Feather
//   (EBlockType: TinOre, DeepslateTinOre; kositar i bronca nisu Minecraftovi)
//   gradevine po nacrtu: GreenWool, BlackWool, GrayWool, SmoothStoneSlab, StoneButton, Lever, OakSign, RedstoneTorch
// Nove vrijednosti se dodaju NA KRAJ enuma.
// Oba enuma su uint16 (Minecraft ima vise od tisucu blokova) i zato NISU BlueprintType:
// funkcije i polja koji ih koriste nisu vidljivi Blueprintu. Stanje bloka je takoder uint16.
```

### Block Interaction Flow
1. `UBlockInteractionComponent` raycasts from camera (450 units = 4.5 blocks, Minecraftov block_interaction_range)
2. LMB: Destroy block → spawns AItemDrop → auto-pickup adds to inventory
3. RMB: Place block from inventory at adjacent grid position
4. Scroll: Cycle through inventory items

### Leaf Decay System
Lišće je Minecraftov `LeavesBlock`: stanje `distance` (1-7) računa se po šest susjeda kad se susjed promijeni
(deblo s oznakom `logs` daje 0), a `persistent` ima lišće koje je postavio igrač. Lišće na udaljenosti 7 koje
nije postavio igrač istrune u nasumičnom ticku i ispusti što tablica plijena daje bez alata (sadnica 5 %, štap 2 %).
Generator stabala lišću upisuje udaljenost (`FChunkGenParams::LeafDistanceStates`).

## Source Structure

```
Source/MinecraftClone/
├── MinecraftClone.h/.cpp     # Module definition
├── MinecraftClone.Build.cs   # Build configuration
├── World/                    # AVoxelWorld i njegove jezgrene datoteke, chunk, konstante, streaming, svjetlo, voda, navigacija, doba dana
├── Generation/               # Generacija svijeta: teren, biomi, špilje, podzemlje, stabla, biljke
├── Blocks/                   # Registar i definicije blokova, ponašanja blokova (<Ime>Block.h), modeli, plijen, sadržaj bloka; VoxelWorld<Funkcija>.cpp za ono što još nije prešlo u ponašanja
├── Items/                    # Predmeti, drop, ekstrudirani mesh, podaci alata, recepti
├── Inventory/                # UInventoryComponent i menui prozora (FContainerMenu i podklase)
├── UI/                       # Widgeti i prozori
├── Entities/                 # Stvorenja, njihovi kontroleri i AI/ (BT zadaci i servisi)
├── Combat/                   # Šteta, knockback, oružja, luk, strijela, buzdovan
├── Player/                   # Lik, kretanje, kamera, kontroler, kopanje i obris fokusiranog bloka
└── Tests/                    # Headless testovi (voxel.*test): osnova FVoxelTest, jedan test po datoteci, bez Shippinga
```
Zaglavlja se uključuju samo po imenu (`#include "BlockRegistry.h"`); svaka mapa je u `PublicIncludePaths` u
`MinecraftClone.Build.cs`, pa nova mapa mora i tamo.

## Content Organization

- `Content/Data/Blocks.json`, `Items.json` - definicije blokova/itema; učitava ih `UBlockRegistry` (enum vrijednost bez JSON unosa dobije fallback: siva kocka + Error u logu)
- `Content/Data/WorldGen/Underground.json` - podzemlje: `caves` (uključivanje po vrsti, pragovi, veličina, zaštita mora), `layers` (Bedrock, Deepslate) i `features` (nakupine kamena i rude: blok, što zamjenjuje, pokušaja po chunku, veličina, raspon visine, biomi) i `disks`
(diskovi pijeska, gline i šljunka na dnu pod vodom, Minecraftov `DiskFeature`) i `geodes` (ametistne geode, `GeodeFeature`,
vanjski sloj glatki bazalt). Čita ga `FUndergroundConfig::Load`.
`Content/Data/WorldGen/Vegetation.json` - biljke na površini po biomu (Minecraftov korak `vegetal_decoration`: nakupine
`random_patch`, broj po noiseu, rijetkost, karta visina, blok ili izbor bloka); piše ga `python Scripts/build_vegetation_config.py`
iz jara, čita `FVegetationGenerator::Build`. `layers`, `features`, `disks` i `geodes` iz Minecraft jara upisuje `python Scripts/build_underground_config.py`; nova ruda = blok u `Blocks.json`, predmet u `Items.json` i unos u `features`
- Svojstva bloka po Minecraftu u `Blocks.json` (Docs/PLAN_Torches.md): `collision` (false = nije puna kocka: ne sakriva susjede, prolazan, pogađa ga samo nišan), `blocksLight`, `sturdy` (oslonac za baklju), `lightLevel` (0-15), `fullCube` (false uz koliziju = ploča: ima koliziju, ali ne sakriva susjede), `randomTicks` (blok reagira na nasumični tick), `friction` (Minecraftovo trenje bloka kad nije 0.6: sluz 0.8, led 0.98; hod po njemu ide po `LivingEntity.travel`), `containerSize` (broj polja sadržaja bloka; peć 3), `strippedBlock` (u što ga sjekira oguli desnim klikom), `bonemeal` (što koštano brašno radi s blokom: Grass, Grow, Spread, Drop, Below, Age, Feature = mahovina, `VegetationPatchFeature` iz jara; `ApplyBoneMeal`), `shearsCarve` (u što ga škare izrezbare, bundeva), `supportsCenter` (gornja stranica drži baklju u sredini), `centerSupport` (Minecraftov canSupportCenter donje i gornje stranice po stanju, `"du"`, kad se mijenja sa stanjem: fenjer, lanac, ploča, stepenice; `AVoxelWorld::CanSupportCenter`), `replaceable` (Minecraftov canBeReplaced: trava, predmet postavljen na nju ili kraj nje zauzme njeno mjesto), `offset` (nasumični pomak modela po položaju, Minecraftov OffsetType XZ ili XYZ; `shapeOffset` = obris ga prati), `collision` (Minecraftova kolizija po stanju; prazna = prolazno), `translucent` (prozirni materijal, staklo), `behavior` (Pillar = os `axis` po kliknutoj stranici, Carpet = opstaje dok ispod nije zrak, Fence/Wall/Pane/Stairs = stanje po susjedima (`UpdateConnections`), Door/Trapdoor/FenceGate = otvaranje desnim klikom (`openByHand`), Ladder = uz čvrstu stranicu iza sebe, penjalica (oznaka `climbable`), StandingSign/WallSign/CeilingHangingSign/WallHangingSign = znakovi (model iz entitetskog modela, `"quads"` u modelu, obris po stanju u varijanti `"shape"`), Facing = `facing` suprotno od pogleda igrača, Falling = pada bez oslonca, Leaves = udaljenost do debla i trulenje, Vegetation i MangrovePropagule = biljka na bloku s oznakom `dirt` (`placeOn` dodaje druge, npr. glinu; `placeOnTag` je zamjenjuje drugom oznakom, suha vegetacija), DoublePlant = dvije polovice (`half`) koje nastaju i nestaju zajedno, HugeMushroom = stranice bloka gljive gase se uz isti blok, MangroveRoots = rubne plohe modela po svojstvima stranica (uz isto korijenje i punu kocku se ne crtaju), FlowerBed i LeafLitter = do četiri komada (`flower_amount`/`segment_amount`) koje dodaje isti predmet, Multiface = lišaj na stranicama susjeda, Vine = povijuša (penjalica, raste nasumičnim tickom), MossyCarpet = blijedi tepih sa stranicama none/low/tall, HangingRoots, HangingMoss i SporeBlossom = vise s bloka iznad, Cocoa = na deblu prašume (`jungle_logs`), CaveVines/CaveVinesPlant = vrh i tijelo špiljske vriježe (rast prema dolje, bobice), Bamboo/BambooSapling = bambus na `bamboo_plantable_on` (raste samo brašnom), BigDripleaf/BigDripleafStem = list koji se nagne pod likom i stabljika, Eyeblossom = otvara se i zatvara po dobu dana, Composter = kompostište (`level` 0-8, šanse iz `Generated/Compostables.json`), FlowerPot = tegla (`pottedPlant` = biljka u tegli; `UseBlockWithItem`), Shelf = polica (tri polja, desni klik zamijeni hrpu iz ruke s poljem pod nišanom, `UseItemOn`), Jukebox = gramofon (ploča svira, `has_record`), DecoratedPot = ukrasna posuda (jedna hrpa komad po komad, ljuljanje; `shatterTools` = alati koji je razbiju u krhotine, `crackedSoundGroup` = zvuk razbijene), Chest = škrinja (`type` po susjednoj škrinji, `lid` = poklopac podignut, nije Minecraftovo; model iz `ChestModel`, poklopac crta `ABlockPartActor`, šarka `chestLidPivot`), Barrel = bačva (`facing` u šest smjerova, `open`), Spawner = stvaratelj (`BaseSpawner` u sadržaju bloka, vrstu mu zada jaje), Torch/WallTorch = pravila oslonca, Furnace = okretanje prema igraču i čestice dok gori (desni klik otvara prozor peći), CraftingTable = radni stol (desni klik otvara prozor izrade 3x3), Stonecutter = rezač kamena (facing kao Facing, desni klik otvara prozor rezača), Lantern = fenjer, stoji ili visi (`hanging`) na sredini stranice, AmethystCluster = pupoljak i grozd ametista na čvrstoj stranici iza sebe (`facing` = kliknuta stranica), Slime = blok sluzi (odbija lika koji padne na njega, usporava hod; `UVoxelCharacterMovement`), Bell = zvono na podu, stropu ili zidovima (`attachment`), desni klik po pravoj strani zazvoni (`UseWithoutItem` s točkom pogotka), `shaking` = tijelo se ljulja, nije Minecraftovo; tijelo iz `BellModel` crta `ABlockPartActor`, točka `bellPivot`, Cobweb = paučina (lik u njoj se kreće pomakom x0.25/0.05/0.25), Skull/WallSkull = glava moba (16 smjerova `rotation` prema igraču ili zid uz susjed koji nije zamjenjiv; bez oslonca, model iz `SkullModel`), Lever i Button = na podu, zidu ili stropu, desni klik mijenja svojstvo `powered`, gumb se vraća nakon `pressTicks`, WallSign, Slab, RedstoneTorch/RedstoneWallTorch), `properties` + `variants` (stanja bloka; po stanju zakret `yaw`, zakret oko osi x `x` i pomak `offset` u pikselima kao u Minecraftovom blockstates JSON-u, svjetlo `lightLevel` i izgled `variant`), `frontFace` (kocka s posebnom prednjom stranicom, materijal `M_VoxelBlock_Front`), `shape` (obris za ciljanje; `stateShapes` = obris po stanju bloka složenog iz dijelova, latice i lišaj), `models` (imenovani modeli; varijanta stanja bira jedan s `"model": "ime"`), `multipart` (model složen iz dijelova po uvjetu `when`, kao u blockstates JSON-u; ograda) i `model` (prvi model bloka, Minecraftov JSON modela; `textureSize` [širina, visina] kad je tekstura složena od više Minecraftovih; ploha s `"tint"` dobiva boju bioma bloka (`biomeTint`: grass, foliage, dryFoliage = suho lišće iz `dryFoliageTint` u `Biomes.json`), element s `lightEmission` svijetli i u mraku, `rescale` u zakretu rastegne element kao u Minecraftu). `Items.json`: `wallBlock` = zidna inačica bloka koji predmet postavlja, `burnTime` = koliko tickova predmet gori u peći, `jukeboxSong` = pjesma ploče (zvučni događaj, trajanje, opis, natpis "Now Playing"), `spawnEgg` = jaje za stvaranje (vrsta stvorenja; dimenzije su u `Entities.json`)
- Teksturu baklje, materijale sa svjetlom blokova i čestice plamena i dima (`Content/Blocks/Particles`) uvozi Tools > MinecraftClone > Import Torch (`Scripts/import_torch_assets.py`); `MPC_BlockLight` nosi jačinu svjetla za sve materijale blokova. Ista naredba uvozi i notu gramofona (`MI_ParticleNote`). Ista naredba pokreće `Scripts/build_entity_light.py`, koji svjetlo dodaje materijalima stvorenja (`M_Zombie`, `M_Sheep`) i gradi `M_EntityColor` za ruku i buzdovan; novi materijal stvorenja treba dopisati u `ENTITY_MATERIALS` te skripte
- Teksture blokova i predmeta podzemlja uvozi Tools > MinecraftClone > Import Underground Blocks (`Scripts/import_underground_assets.py`, izvlači ih iz jara i gradi materijale i ikone)
- Zvukove desnog klika (vrata, poklopci, vrata ograde, gumbi, poluga) uvozi Import Block Sounds iz `Content/Data/Generated/SoundEvents.json` u `/Game/Audio/Events/<dogadaj>`; koji blok svira koji događaj piše `Generated/BlockUseSounds.json`. Pjesme ploča (`music_disc_*`, ~214 MB) nisu u repou (`.gitignore`): na novom checkoutu ih uvesti istom naredbom, inače gramofon svira bez zvuka i log javi `zvuk ne postoji`
- Lukovi, strijela, pero, kositar i bronca (Docs/PLAN_Bow.md) imaju slike u `Resources/Textures/Custom/` (obični PNG-ovi koje korisnik zamjenjuje svojima); nedostajuće privremene napravi `python Scripts/make_custom_textures.py` iz jara (nikad ne pregazi postojeću), a Tools > MinecraftClone > Import Custom Textures (`Scripts/import_custom_textures.py`) ih uveze (luk ima i `T_Item_<Luk>_Pulling0..2`, strijela `T_Projectile_<ime>`) i izgradi materijale rude. Luk u `Items.json` ima `bowPower` (brzina hica punim lukom), strijela `arrowDamage` (osnovna šteta) i `projectileTexture`. Recepti koji nisu iz jara (lukovi, bronca, taljenje kositra) su u `GAME_RECIPES` u `build_block_data.py`, a kositrena ruda u `EXTRA_FEATURES` u `build_underground_config.py`
- Teksture peći, sličice njezinog prozora (`Content/UI/Furnace`), sličice prozora rezača kamena (`Content/UI/Stonecutter`) i zvuk vatre uvozi Tools > MinecraftClone > Import Furnace (`Scripts/import_furnace_assets.py`)
- `Content/Data/Structures/` - nacrti građevina (paleta blokova sa stanjima + slojevi odozdo prema gore). Piše ih `python Scripts/grabcraft_import.py <adresa na grabcraft.com>`, koji skine JSON nacrta i prevede imena blokova tablicom `RULES`; nepoznato ime je greška i nacrt se ne zapisuje. Teksture blokova za građevine uvozi Tools > MinecraftClone > Import Structure Blocks (`Scripts/import_structure_blocks.py`); novi blok = enum, `Blocks.json`, redak u toj skripti i redak u `RULES` (Docs/PLAN_Structures.md)
- `Content/Data/Generated/` - `Blocks.json`, `Items.json` i `BlockSounds.json` za blokove koje ruka ne piše: `python Scripts/build_block_data.py` (gotovi koraci su u popisu `STEPS` u skripti) ih napiše iz Minecraftovog registra i jara (uz to dopiše vrste na kraj `EBlockType`, `EItemType` i `EBlockSoundGroup`, prepiše cijelu mapu `Content/Data/Recipes` i upiše teksture u `Intermediate/MinecraftData/block_textures.json`). Uz to piše `ItemComponents.json` (ponašanje i komponente alata, oružja i atributa za sve predmete igre, i ručno pisane) i oznake alata u `BlockTags.json`. Skripte čitaju Minecraft 1.21.11 (`MINECRAFT_VERSION` u `minecraft_data.py`), ne najnoviju instaliranu verziju. Igra ih čita iza ručno pisanih datoteka. Teksture, materijale i ikone uvozi Tools > MinecraftClone > Import Block Textures (`Scripts/import_block_textures.py`), zvukove Import Block Sounds. Redoslijed: `minecraft_data.py`, `build_block_data.py`, `build_loot_tables.py`, build, uvoz u editoru
- `Content/Data/Worlds/<ime>.json` - JSON svijeta (Docs/PLAN_Stargate.md): `map` (put mape svijeta; mapu iz JSON-a pravi
`Scripts/create_world_maps.py`, headless `-run=pythonscript`, kao kopiju glavne mape), `spawn` (`"random"` = nasumično kopno unutar
granica), `seed`, `bounds` (`"x"`/`"y"` kao [min, max]; bez osi = beskonačno), `underground`, `vegetation` i `generation` (svojstva `AVoxelWorld` po imenu); bira ga `WorldConfigName` u mapi ili `-VoxelWorld=<ime>`
- `Content/Data/Entities.json` - vrste stvorenja (Minecraftov `EntityType`): id i klasa stvorenja u igri (Blueprint); dimenzije i kategoriju (`friendly`) iz jara piše `build_block_data.py` u `Generated/Entities.json` za vrste čija jaja igra ima. Tablica plijena vrste je `entities/<id>` (`lootTable` je mijenja). Stvorenje zna svoju vrstu (`ACreatureBase::EntityTypeId`), jaje nosi samo vrstu (`spawnEgg.entity`)
- `Content/Data/LootTables/<id bloka>.json` - Minecraftove tablice plijena, prepisane iz jara nepromijenjene (`python Scripts/build_loot_tables.py`, nakon `python Scripts/minecraft_data.py`); tablicu bloka (i posuđenu, npr. zidna baklja ima tablicu baklje) čita iz `registry.json`. Blok bez tablice ispusti jedan `dropItemType` (Limestone); Bedrock ne ispusti ništa. Tablice stvorenja (`ENTITY_TABLES` u skripti, svinja i ovca, s tablicama na koje upućuju) su u `LootTables/Entities/<put>.json`; stvorenje ispusti tablicu svoje vrste (`ACreatureBase::GetLootTableId`) pri smrti
- `Content/Data/Recipes/` - recepti, svi prevedeni iz jara (`build_block_data.py`; ručno se ne pišu) (JSON, file-per-recipe): izrada (`shaped`/`shapeless`; ključ je `"item"` ili popis `"items"` koji se smiju miješati; uzorak vrijedi i zrcalno, kao u Minecraftu) i taljenje (`"type": "smelting"`, datoteke `smelting_*.json`)
- Podaci iz Minecraftovog koda: `python Scripts/minecraft_data.py` pokrene Minecraft iz lokalnog jara (`Scripts/minecraft_dump/BlockDump.java`, refleksijom preko Mojangovih mappingsa) i u `Intermediate/MinecraftData/registry.json` ispiše svaki blok i svako stanje: klasu, čvrstoću, zvuk, svjetlo, obris, koliziju, čvrste stranice i predmet. Odatle se čitaju vrijednosti koje u jaru nisu u JSON-u
- `Content/Data/BlockSounds.json` - sampleovi po sound grupi; assetovi u `Content/Audio/Blocks/` (uvozi ih `Scripts/import_block_sounds.py`)
- `Content/Blueprints/Blocks/` - Block blueprints (BP_Dirt, BP_Stone, etc.)
- `Content/Input/Actions/` - Enhanced Input actions
- `Content/FirstPerson/Blueprints/` - Character and controller BPs

## Module Dependencies

Configured in `MinecraftClone.Build.cs`:
- Core, CoreUObject, Engine, InputCore
- EnhancedInput (modern input system)
- UMG, Slate (UI)

## Key APIs

```cpp
// VoxelWorld (beskonačan svijet: chunkovi 16×16×256 streamaju se oko igrača,
// generacija na worker threadu; teren = ISM instance PO CHUNKU, i za blok pod
// nisanom; izmjene prežive unload u RAM-u, ne restart.
// Streaming properties: VisualRadius (6), ChunkApplyBudgetMs (3 ms po frameu), BootstrapRadius.
// Vizuali i kolizija blokova ispod povrsine (spilje) postoje SAMO u kocki od
// UndergroundVisualRadius (2) odsjecaka po 16 blokova oko igraca; povrsina je sve do
// SurfaceVisualDepth (8) blokova ispod najnize tocke stupca i 4 susjeda.
// Vidi Docs/PLAN_Chunks.md.)
EBlockType GetBlockTypeAt(FIntVector GridPosition);   // tip na poziciji (izvor istine)
void SetBlockType(int32 X, int32 Y, int32 Z, EBlockType Type);
bool PlaceBlockAt(FIntVector GridPosition, EBlockType Type, uint8 State = 0);
// Celija = vrsta bloka + stanje (Minecraft block state) + razina svjetla blokova.
uint8 GetBlockStateAt(FIntVector GridPosition);       // indeks stanja unutar vrste (smjer zidne baklje)
// Svojstva stanja po Minecraftovom Property<T> (Blocks/BlockStateProperties.h): ruke su konstante
// BlockStateProperties::Facing (FIntVector), Half/DoubleBlockHalf, SlabType, Powered, Age...; svojstvo
// iz JSON-a bez ruke je Error pri ucitavanju. Def->GetValue(State, Ruka) (ensure ako ga blok nema),
// GetOptionalValue, SetValue, HasProperty. Po imenu (GetValueName/SetValueByName) samo za podatke iz JSON-a.
// Vrijednosti za vruce petlje po vrsti i stanju: UBlockRegistry::GetStateCache() (FBlockStateCache).
int32 GetBlockLightAt(FIntVector GridPosition);       // 0..15; baklja 14, pad 1 po bloku, ne prolazi kroz pune blokove
bool PlaceItemAt(FIntVector Pos, EItemType Item, FIntVector ClickedFace, FVector LookDir, const FVector* HitLocation = nullptr);  // Minecraftovo postavljanje (baklja: pod ili zid; ploca po tocki pogotka: gornja, donja ili dvostruka)
bool UseBlockAt(FIntVector Pos);  // desni klik na blok koji mijenja sam sebe (poluga, gumb); true = klik potrosen
bool CanBlockSurvive(EBlockType Type, uint8 State, FIntVector Pos);  // oslonac; blok bez oslonca otpada kad mu se promijeni susjed
bool BuildStructure(const FString& Name, bool bInstant = false);  // gradevina iz Content/Data/Structures ispred igraca, sloj po sloj
bool SetBlockStateAt(FIntVector Pos, uint8 NewState);  // promjena stanja postojeceg bloka: podaci, svjetlo, izgled (pec pali i gasi vatru)

// Tickovi blokova (Docs/PLAN_AllBlocks.md, VoxelWorldTicks.cpp): 20 u sekundi, samo za ucitane chunkove;
// pokrece ih UGameClockSubsystem u svojim fazama (RegisterGameTicks), testovi tick pomicu sa GetClock()->StepServerTick().
// Odgodeni: blok bude pozvan za zadani broj tickova ako je tada jos iste vrste (RunScheduledBlockTick).
// Nasumicni: 3 celije po odsjecku chunka po ticku, samo vrste s "randomTicks" (RunRandomBlockTick).
void ScheduleBlockTick(const FIntVector& Pos, int32 DelayTicks);

// Sadrzaj bloka (FBlockEntity): nastaje pri prvom pristupu iz ponasanja bloka (NewBlockEntity),
// prezivi unload chunka, brise se kad na mjestu vise nije ta vrsta, pri lomu ispadne.
FBlockEntity* GetBlockEntity(FIntVector Pos, bool bCreate = true);  // nullptr ako vrsta nema sadrzaj ili chunk nije ucitan
// Podklasa: CastBlockEntity<FFurnaceBlockEntity>(Entity) (nullptr ako je druga vrsta); TickBlockEntities() = jedan tick svih
// Pec (Docs/PLAN_Furnace.md): sadrzaj pripada bloku, ne igracu. Racuna se 20 puta u
// sekundi dok je chunk ucitan (faza sadrzaja blokova u satu igre), i kad je prozor zatvoren.
FFurnaceBlockEntity* GetFurnaceData(FIntVector Pos, bool bCreate = true);  // GetBlockEntity samo za pec
int32 GetFuelBurnTime(EItemType Item);  // tickovi gorenja (Items.json "burnTime"), 0 = nije gorivo
bool CanSmeltItem(EItemType Item);      // postoji recept taljenja
// Prozori (Inventory/ContainerMenu.h): menu drzi polja 0-35 (igrac), 36-44 (mreza izrade), 45 (rezultat) i od 46
// nadalje (spremnik); pec: 46 (ulaz), 47 (gorivo), 48 (rezultat); dvostruka skrinja 54 polja, prvo desna polovica;
// CanPlaceInSlot = pravila polja. Testovi stvaraju menu izravno (MakeShared<FFurnaceMenu>(*Inventory, Pos)) ili
// desnim klikom igraca (FVoxelTest::PlayerUseBlock), pa ga nadu u kontroleru (GetMenu, CastMenu<T>).
// Skrinja i bacva (VoxelWorldContainers.cpp): ponasanje Chest/Barrel otvara FChestMenu i UContainerScreenWidget.
bool GetContainerPositions(const FIntVector& Pos, TArray<FIntVector>& Out);  // false = nije spremnik ili je skrinja blokirana
void StartOpenContainer(const TArray<FIntVector>&); void StopOpenContainer(const TArray<FIntVector>&);  // zvuk, poklopac, open
FVector GridToWorld(int32 X, int32 Y, int32 Z);
int32 GetTerrainHeightAt(int32 X, int32 Y);           // povrsina PRIJE spilja (more, pretrage kopna)
int32 GetGroundHeightAt(int32 X, int32 Y);            // najvisi cvrsti blok - za postavljanje igraca/mobova
bool IsCaveCellAt(FIntVector GridPosition);           // je li generirana celija izdubljena spiljom
bool ResolveHitToGrid(const FHitResult& Hit, FIntVector& OutPos, EBlockType& OutType);
void DestroyBlockAt(FIntVector Pos);                  // unisti + drop, bez actora (vidi bDropItems dolje)
FBox GetBlockOutlineBox(EBlockType Type);             // oblik obruba (mesh bounds)

// Obrub fokusiranog bloka (Minecraft zicani okvir; Docs/PLAN_BlockOutline.md).
// UBlockOutlineComponent zivi na characteru s apsolutnim transformom i crta 12
// bridova kao screen-space translucentne linije kroz vlastiti scene proxy -
// bez materijala i bez asseta. Stimanje u igri: voxel.outline.px (2.5),
// voxel.outline.alpha (0.4), voxel.outline.inflate (0.3), voxel.outline.depthbias.
void UBlockOutlineComponent::SetOutlineBox(const FBox& LocalBox);

// Zvukovi blokova (sound grupa po materijalu; Docs/PLAN_BlockSounds.md).
// Blok u Blocks.json navodi "soundGroup", BlockSounds.json mapira grupu na
// sampleove u Content/Audio/Blocks. Zvuk NE ovisi o alatu - alat mijenja samo
// broj ponavljanja prije loma. Hit svira UBlockMiningComponent svakih
// 0.2 s, break AVoxelWorld::NotifyBlockDestroyed, place PlaceBlockAt.
static void UBlockSoundLibrary::PlayBlockSound(const UObject* Ctx, EBlockType Type,
                                               EBlockSoundEvent Event, const FVector& Location);
static float UBlockSoundLibrary::GetHitSoundInterval();   // voxel.sound.hitinterval
USoundBase* UBlockRegistry::GetRandomBlockSound(EBlockType Type, EBlockSoundEvent Event);
// Stimanje: voxel.sound.hitvolume/breakvolume/placevolume, *pitch,
// voxel.sound.pitchjitter, voxel.sound.hitfadeout, voxel.sound.maxperframe.
// Provjera: voxel.sndtest.

// Kopanje i pukotine (Docs/PLAN_BlockDamage.md). UBlockMiningComponent na
// characteru odlucuje (progres, alat, zvuk udarca, lom kroz DestroyBlockAt);
// UBlockCrackComponent na svijetu crta pukotinu kao malo vecu kocku s
// M_BlockCrack. Asseti: Tools > MinecraftClone > Import Block Cracks.
// Stimanje: voxel.crack.opacity, voxel.crack.inflate, voxel.crack.stage N.
void AVoxelWorld::SetBlockCrack(uint32 BreakerId, FIntVector Pos, int32 Stage);  // -1 brise
void AVoxelWorld::DestroyBlockAt(FIntVector Pos, bool bDropItems = true, EItemType Tool = EItemType::None);
// Sto ispadne kaze tablica plijena bloka za predmet kojim je razbijen (bez Fortunea i Silk Toucha)
void AVoxelWorld::GetBlockDrops(EBlockType Type, uint16 State, EItemType Tool, TArray<FLootDrop>& Out, FRandomStream* Random = nullptr);

// Drop i alat: blok s "requiresTool" (Blocks.json) bez pravog alata se razbije bez dropa;
// "timeToDestroy" = vrijeme kopanja rukom = Minecraftova cvrstoca * 1.5 (zemlja 0.75, deblo 3.0);
// 0 = puca trenutno (baklja), negativno = ne moze se iskopati (Bedrock).
// Brzinu i pravi alat daje komponenta alata predmeta (Minecraftov Tool, Items/ItemComponents.h) po oznakama
// mineable/* i incorrect_for_*_tool iz BlockTags.json; stetu i brzinu napada modifikatori atributa.
// Komponente pise build_block_data.py u Content/Data/Generated/ItemComponents.json.
float FToolComponent::GetMiningSpeed(EBlockType Type) const;
bool FToolComponent::IsCorrectForDrops(EBlockType Type) const;
float FItemDefinition::GetAttackDamage() const;   // attack_damage igraca (1) s modifikatorima predmeta

// Letenje (Docs/PLAN_Flying.md): dvostruki Space pali/gasi let, Space gore,
// Shift dolje, Ctrl sprint (i na tlu). UVoxelCharacterMovement u letu racuna
// vanilla brzinu i gasi let pri dodiru tla; ulazak u more prekida let.
void AFirstPersonCharacter::SetCreativeFlying(bool bFly);   // voxel.fly.allow; isto UVoxelCharacterMovement::SetCreativeFlying
bool AFirstPersonCharacter::IsCreativeFlying() const;

// Knockback (vanilla formula, jacina u blokovima/tick; Docs/PLAN_Knockback.md)
static bool UCombatLibrary::ApplyKnockback(ACharacter* Victim, FVector HorizontalDir,
                                           float StrengthBlocksPerTick, float KnockbackResistance);
void ACreatureBase::ReceiveKnockback(FVector HorizontalDir, float StrengthBlocksPerTick);
bool ACreatureBase::CanBeHurt() const;   // prozor nepovredivosti 0.5 s
bool IHurtable::Hurt(const FDamageSource& Source, float Amount);   // true = primatelj je umro; FDamageSource::PlayerAttack(Igrac), Arrow(Strijela, Strijelac)...
// Per-mob: KnockbackResistance (0..1), AttackKnockback, HurtImmunityTime

// InventoryComponent - Slot API
FInventorySlot GetSlot(int32 SlotIndex);
void SetSlot(int32 SlotIndex, EItemType Type, int32 Quantity);
bool SwapSlots(int32 SlotA, int32 SlotB);
const TArray<FInventorySlot>& GetAllSlots();

// InventoryComponent - Utility
void AddItem(EItemType Type, int32 Amount = 1);  // Smart add for pickup
int32 RemoveItem(EItemType Type, int32 Amount = 1);
int32 GetItemCount(EItemType Type);
// Pretvorbe predmet <-> blok su u registru: Registry->GetBlockTypeForItem / GetItemTypeForBlock / CanItemBePlaced
```

## Documentation

Detailed docs in Croatian available in `Docs/`:
- `BACKLOG.md` - Poznati dugovi i odgođena poboljšanja
- `PLAN_BlockRegistry.md` - Data-driven block registry design
- `PLAN_Performance.md` - Rendering/performance analysis
- `PLAN_Knockback.md` - Knockback pri melee udarcu (vanilla formula, sprint-hit, per-mob otpor)
- `PLAN_Biomes.md` - Biomi i biome tint za Grass/lišće (Biomes.json + PerInstanceCustomData)
- `PLAN_StonyPeaks.md` - Treći biom Stony Peaks (noise planina, viši svijet, kamena površina s kalcitom, plan)
- `PLAN_Oceans.md` - Razina mora (Z=0) i noise kontinentalnosti: oceani, obala, dno mora, spawn na kopnu (implementirano)
- `PLAN_Water.md` - Realistična voda: vlastita ploha po chunku sa Single Layer Water materijalom, valovi, pogled ispod vode, plivanje, plutanje dropova, mobovi izvan mora (zatvoreno; ostatak odgođen)
- `PLAN_Underground.md` - Podzemlje po Minecraftu: špilje iz šuma (dvorane, tuneli, uski prolazi), pravi Minecraftovi blokovi kamena i rude, konfiguracija u Underground.json (implementirano: špilje, slojevi kamena, nakupine i rude; kamena i željezna krampa još ne postoje)
- `PLAN_Torches.md` - Baklje po Minecraftu: stanje bloka po ćeliji, svojstva bloka (kolizija, obris, oslonac), postavljanje, razine svjetla blokova, plamen i dim, svjetlo na stvorenjima, dropovima i ruci (implementirano)
- `PLAN_Furnace.md` - Peć po Minecraftu: blok s osam stanja, sadržaj peći u svijetu, taljenje, gorivo, prozor peći, čestice i zvuk (implementirano, čeka pregled u editoru)
- `PLAN_Structures.md` - Građevine po nacrtu s Grabcrafta: uvoz nacrta, slaganje sloj po sloj, blokovi koji nisu kocke (ploča, gumb, poluga, znak, redstone baklja) i položaj modela po stanju (implementirano za Green ATV)
- `PLAN_AllBlocks.md` - Svi preostali Minecraftovi blokovi osim Nethera, Enda i redstonea: donesene odluke, što čeka koji sustav i deset koraka rada (koraci 1-10 gotovi, plan zatvoren; ostalo se ne radi)
- `BLOCK_AUDIT.md` - Generirani popis svih Minecraftovih blokova po skupinama (ima ga, koji korak, što čeka); piše ga `python Scripts/minecraft_block_audit.py --write`
- `PLAN_Refactoring.md` - Refaktoriranje prema UE i OOP obrascima: testovi izvan svijeta, tipizirana svojstva stanja, mrtvi kod, jedan sat igre i doba dana, tipizirana stanja, ponašanja blokova i predmeta po Minecraftovim klasama `Block` i `Item` (komponente predmeta iz jara), polimorfni sadržaj bloka, menui i prozori, registri i šteta, podjela `AVoxelWorld` i lika (plan)
- `PLAN_PerfRecorder.md` - Snimka performansi tijekom igre (uzorak po frameu u memoriji, CSV u `Saved/PerfSessions` na kraju igre, `voxel.perf.save`) i analiza `python Scripts/analyze_perf_session.py`
- `PLAN_Chunks.md` - Chunk sustav i beskonačan svijet (streaming oko igrača, async generacija)
- `PLAN_BlockOutline.md` - Minecraft obrub fokusiranog bloka (screen-space linije u vlastitom scene proxyju)
- `PLAN_BlockSounds.md` - Zvukovi kopanja i lomljenja blokova (sound grupe po materijalu, plan)
- `PLAN_BlockDamage.md` - Pukotine pri kopanju (destroy_stage 0-9 iz Minecraft jara, kopanje odvojeno od prikaza, implementirano)
- `PLAN_ItemNameHighlight.md` - Ime odabranog itema iznad hotbara (2 s + fade, `UHotbarWidget`, `[ITEMNAME]` u logu, implementirano)
- `PLAN_Mace.md` - Mace: doslovni Terraria thrown flail (vrtnja, bacanje, drop) s drškom u ruci, kugla i lanac u svijetu (implementirano)
- `PLAN_Bow.md` - Luk i strijele po Minecraftu (napinjanje, jačina hica, let i zabijanje strijele), kositreni, brončani i zlatni luk (razlikuju se brzinom hica), kositar i bronca, zamjenjive teksture u `Resources/Textures/Custom/` (plan)
- `PLAN_Flying.md` - Letenje kao u Minecraft creativeu (dvostruki skok, vanilla brzine leta, slijetanje, Ctrl sprint), bez creative moda (implementirano)
- `PLAN_FirstPersonHand.md` - First-person hand/viewmodel system
- `PLAN_HoldingDisplay.md` - Prikaz odabranog itema u ruci (sprite, implementirano)
- `PLAN_ItemExtrusion.md` - 3D ekstrudirani item mesh iz 16x16 teksture (Minecraft stil, implementirano)
- `IMPLEMENTACIJA_ItemExtrusion.md` - Detaljno objašnjenje izvedbe item ekstruzije, korak po korak
- `BLOCK_TEXTURES_AND_MATERIALS.md` - Teksture i materijali blokova, rotacija
- `TEXTURE_SPEC.md` - Popis PNG datoteka koje treba nacrtati
- `PLAN_Zombie.md` - Minecraft zombi: model/tekstura/animacije iz vanilla formula kao asseti (Blender skripta + import), logika u C++
- `sheep.md` - Sheep passive mob implementation
- `Blokovi_Itemi_Minecraft.md` - Block/item reference table
