# Plan: Stargate i drugi svijet

Status: sva četiri koraka su napisana i izmjerena (granice i JSON svijeta, nova mapa i putni subsystem, Stargateum i
prijelaz, efekti aktivacije i horizonta). Izgled efekata čeka pregled u editoru. Povratak kroz vrata nije dio plana.

## Cilj

Igrač od posebnog bloka Stargateuma složi uspravan prsten 5×5 bez sredine (16 blokova oboda, otvor 3×3). Kad
postavi posljednji blok, vrata se aktiviraju kao u seriji Stargate SG-1. Kad igrač prođe kroz aktivna vrata, učitava
se drugi svijet. Parametre tog svijeta zadaje JSON datoteka. Za sada postoji samo jedan drugi svijet: konačan, širok
100 blokova i dug 10000, s današnjom visinom svijeta (256 slojeva, Z −128 do 127). Igrač se u njemu pojavljuje na
nasumičnom mjestu, a na rubu svijeta je nevidljiv zid.

## Što kod danas pretpostavlja

Svijet je beskonačan. Streaming nema granicu po X i Y, a generator nema pojam ruba.

Igrač je visok 192 UU, a širok 68 UU (kapsula polumjera 34). Otvor prstena 3×3 je 300×300 UU, pa igrač kroz njega
prolazi hodom.

Spremanje igre ne postoji. Izmjene svijeta žive u memoriji dok igra radi. `UBlockRegistry` je
`GameInstanceSubsystem`, pa preživi promjenu mape. Na tome se može graditi prijenos igrača između svjetova.

## Odluka: drugi svijet je zasebna mapa

Drugi svijet je nova mapa (npr. `Lvl_World2`) sa svojim `AVoxelWorld` actorom i, po potrebi, svojim GameModeom.
Prijelaz ide kroz `OpenLevel`. Zasebna mapa dopušta drukčiji GameMode, actore, mobove, osvjetljenje, nebo i postavke
fizike, bez grananja postojećeg koda po svijetu. Zamjena podataka unutar iste mape bila bi brža za prijelaz, ali bi
svaku razliku među svjetovima pretvorila u uvjet u zajedničkom kodu.

Posljedica: kad se mapa promijeni, uništi se i stari `AVoxelWorld` sa svim izmjenama. Zato dodajemo
`GameInstanceSubsystem` za putovanje. On prenosi inventar igrača u novi svijet i čuva izmijenjene chunkove starog
svijeta, tako da vrata koja je igrač sagradio postoje i kad se jednom bude vraćao. Povratak nije dio ovog koraka, ali
podatke za njega ne bacamo.

`AVoxelWorld` u mapi dobiva jedno polje: ime JSON datoteke svijeta. Prazno polje znači današnji svijet, s današnjim
vrijednostima iz Details panela, pa se postojeća mapa ne mijenja.

## JSON svijeta

Datoteka je `Content/Data/Worlds/<ime>.json`. Sadrži granice svijeta po X i Y u blokovima (ili oznaku da je os
beskonačna), seed i parametre generacije. Parametri generacije su postojeće postavke `AVoxelWorld` (visina terena,
noise, kontinenti, planine, površina, more) i put do vlastitog `Underground.json` i `Vegetation.json`, tako da svijet
može imati drukčije špilje, rude i biljke. Sve što JSON ne navede ostaje na današnjoj vrijednosti. Format se zadaje
tako da kasniji svjetovi dodaju nova polja bez mijenjanja starih.

Prvi drugi svijet zadaje granice 100×10000 i, dok ne odlučimo drukčije, današnji teren s drugim seedom.

## Granice konačnog svijeta

Streaming ne traži chunkove izvan granica, a generator izvan granica ne daje ništa. Na rubu stoje četiri nevidljiva
zida cijele visine svijeta, kolizijski volumeni koji blokiraju igrača, stvorenja, dropove i strijele. Postavljanje
bloka izvan granica se odbija. Rub je tako nevidljiv, a teren uz njega izgleda kao odrezan; to se vidi pogledom
preko zida.

## Nasumično pojavljivanje

Pri ulasku u svijet bira se nasumičan stupac unutar granica, najmanje nekoliko blokova od ruba, koji je kopno (vrh
iznad mora) i ima mjesta za igrača. Igrač se postavlja na `GetGroundHeightAt`. Ako pokušaj padne u more, bira se
sljedeći. Izbor nije vezan za seed svijeta, pa je mjesto pri svakom ulasku drukčije. Prije postavljanja igrača
generiraju se chunkovi oko odabranog mjesta, kao danas bootstrap oko ishodišta.

## Blok Stargateum

Stargateum je novi blok i predmet: vrijednost na kraju `EBlockType` i `EItemType`, unos u `Blocks.json` i
`Items.json` i tekstura u `Resources/Textures/Custom/` (privremena dok je ne zamijeniš svojom, kao kod luka). Nije
Minecraftov blok, pa mu svojstva (čvrstoća, alat, zvuk) zadajemo sami. Za sada ga igrač dobiva na početku igre: 64
komada u prvom slobodnom polju hotbara. Ruda ili recept dolaze kasnije.

## Prepoznavanje prstena

Svaki put kad se postavi Stargateum, svijet provjeri uspravne ravnine po X i po Y kroz taj blok. Prsten vrijedi kad
je 16 ćelija oboda 5×5 Stargateum, a unutarnjih 3×3 zrak. Isti test pokreće se kad se Stargateum ukloni ili kad se
blok postavi u otvor, da se aktivna vrata ugase. Vrata se pamte u svijetu po položaju sredine i osi.

## Aktivacija kao u seriji

U seriji se vrata aktiviraju u tri faze. Prvo se zaključavaju chevroni: sedam svjetala na obodu pale se jedno po
jedno, narančasto. Zatim iz prstena prema naprijed izleti nestabilni vrtlog ("kawoosh"), oko tri metra daleko, i
povuče se natrag. Na kraju ostaje ploha horizonta događaja koja izgleda kao uspravna površina plave vode koja se
mreška i baca svjetlucav odsjaj na okolinu. Pri gašenju se ploha uvuče prema sredini.

U igri to radi zaseban actor vrata, nastao kad se prsten prepozna. Sedam blokova oboda su chevroni: gornji srednji,
oba gornja kuta, srednji blok svake strane i oba donja kuta. Pale se redom, gornji posljednji, svaki s narančastim
svjetlom bloka i zvukom zaključavanja, s razmakom od oko pola sekunde. Kawoosh je mesh koji raste iz sredine prema
naprijed i vraća se, s prozirnim plavim materijalom. Horizont je ravnina u otvoru 3×3 s materijalom koji koristi
postojeći valoviti materijal mora (Single Layer Water) ili jednostavniju translucentnu inačicu s pomičnom normalom,
plus plavo svjetlo bloka u ćelijama ispred vrata. Kawoosh u seriji uništava ono što zahvati; u prvom koraku to
izostavljamo. Zvukovi iz serije nisu u repou; dok ih nema, koriste se postojeći zvukovi blokova.

## Prolazak kroz vrata

Prijelaz se aktivira kad središte igrača prijeđe ravninu horizonta unutar otvora, s bilo koje strane. Prijelaz
zatamni ekran, spremi inventar i izmjene trenutnog svijeta u subsystem i otvori mapu drugog svijeta, gdje se igrač
pojavi na nasumičnom mjestu.

## Vrata na mjestu dolaska

Na nasumično odabranom mjestu svijet složi prsten od Stargateuma na tlu, u nasumičnoj od dvije osi, ukloni teren iz
otvora i iz prostora od dva bloka ispred i iza vrata, i odmah ga aktivira. Igrač se pojavi ispred vrata, okrenut od
njih, kao da je upravo izašao kroz horizont. Dolazna vrata prikazuju samo ustaljeni horizont, bez chevrona i kawoosha.
Ta vrata su obični blokovi svijeta: igrač ih može razbiti i Stargateum pokupiti. Dok povratak ne postoji, prolazak kroz
dolazna vrata ne radi ništa.

## Testovi

Headless test `voxel.stargatetest` slaže prsten u obje osi, provjerava da 15. blok ne aktivira ništa, a 16. aktivira,
da uklonjeni blok i blok u otvoru gase vrata, da prsten od drugog bloka ne vrijedi i redoslijed faza aktivacije po
vremenu i da igrač na početku ima 64 Stargateuma u hotbaru. Zatim provede igrača kroz horizont i provjeri da se
otvorila nova mapa, da je inventar prenesen, da je igrač unutar granica na kopnu, da ispred njega stoje aktivna vrata
s praznim otvorom, da se izvan granica ne generira ništa i da nevidljiv zid zaustavlja igrača i postavljanje
bloka. Marker je `[STARGATE]`. Izgled efekata ostaje ručni test u editoru.

## Redoslijed rada

Prvo granice svijeta i JSON svijeta, s provjerom da postojeći svijet daje isti CRC kao prije (`[BIOME]`, soak test).
Zatim nova mapa, putni subsystem i nasumično pojavljivanje. Zatim blok Stargateum, prepoznavanje prstena i prijelaz
bez efekata. Na kraju efekti aktivacije i horizonta.

## Otvorena pitanja

Nema otvorenih pitanja. Plan čeka potvrdu za početak rada.

## Pri izvedbi

**Prvi korak: granice i JSON svijeta (2026-12-30).** `AVoxelWorld` ima polje `WorldConfigName`, a argument naredbenog
retka `-VoxelWorld=<ime>` ga zamijeni, pa se drugi svijet može isprobati u postojećoj mapi i prije nove mape. JSON
(`Content/Data/Worlds/World2.json`) zadaje `seed`, `bounds` (`"x": [min, max]`, `"y": [min, max]`, os koje nema je
beskonačna), `underground` i `vegetation` (putevi u `Content/Data`) i `generation`, u kojem su ključevi imena svojstava
`AVoxelWorld` iz Details panela. Svojstvo se postavlja refleksijom, pa novo polje ne traži izmjenu učitavanja. Prvi drugi
svijet ima granice X 0..99 i Y 0..9999 i seed 20261228.

Granice (`FWorldBounds`, `World/WorldBounds.h`) su u parametrima generacije. Generator stupce izvan granica ostavi
prazne i ne stavlja stabla kojima je deblo izvan njih. Streaming ne učitava chunk koji je cijeli izvan granica, a takav
susjed se pri izgradnji vizuala broji kao gotov. Izvan granica visina terena i tla je ispod dna svijeta i nema mora, pa
je cijela odrezana stijena na rubu izložena i ima vizuale. `PlaceBlockAt`, `PlaceItemAt` i `SetBlockData` odbijaju ćeliju
izvan granica. Zidovi su četiri `UBoxComponent` profila BlockAll, od dna svijeta do 4096 blokova iznad stropa.

Dropovi se gibaju samo okomito, pa ih zid ne treba zaustavljati. Strijela ne koristi fiziku nego mrežu blokova, pa kroz
zid zasad proleti i nestane nakon 1200 tickova; to ostaje za korak s testom `voxel.stargatetest`.

Test `voxel.boundstest` (pokreće ga `run_headless_tests.sh` s `-VoxelWorld=World2`) provjerava JSON, streaming, prazne
stupce izvan granica i tlo na rubu, visine i more izvan granica, vizual odrezane stijene, postavljanje i igrača koji
stane uz zid. CRC terena beskonačnog svijeta (`[BIOME]` u soaku) ostao je isti.

**Drugi korak: nova mapa, putni subsystem i nasumično pojavljivanje (2026-12-30).** Mapu drugog svijeta,
`/Game/Worlds/Lvl_World2`, pravi `Scripts/create_world_maps.py` (headless, `-run=pythonscript`) za svaki JSON svijeta
s poljem `"map"`. Mapa je kopija glavne mape napravljena kao "nova mapa iz predloška", jer glavna mapa drži actore u
zasebnim datotekama, a obična kopija paketa mape ih ne bi kopirala. Actoru svijeta u novoj mapi skripta upiše
`WorldConfigName = World2`. Mapa koja već postoji se ne dira.

JSON svijeta ima dva nova polja. `"map"` je put mape svijeta, a `"spawn": "random"` uključuje nasumično pojavljivanje.
Nasumičan stupac bira se unutar granica, osam blokova od ruba, iz vremena a ne iz seeda, i mora biti kopno bez ulaza u
špilju (isti uvjet koji glavni svijet koristi kad PlayerStart padne nad špilju). Bootstrap se generira oko tog stupca,
a igrač se postavlja na tlo kao danas kod pomaka spawna na kopno.

`UWorldTravelSubsystem` (GameInstanceSubsystem) vodi putovanje. `Travel` prima ime JSON-a svijeta ili put mape, spremi
inventar (36 polja i odabrano polje trake), unloada svaki učitan chunk trenutnog svijeta istim putem kao kad chunk
izađe iz radijusa i preuzme podatke izmijenjenih chunkova i sav sadržaj blokova. Zatim zatamni ekran pola sekunde i
otvori mapu. Novi svijet na početku `BeginPlay` uzme svoje sačuvane izmjene, ako ih ima, a lik umjesto početnog
inventara uzme preneseni. Izmjene se čuvaju po ključu mapa + JSON svijeta, pa se i povratak u glavnu mapu (konzolna
komanda `voxel.travel /Game/ThirdPerson/Lvl_ThirdPerson`) vraća s iskopanim blokovima i škrinjama. Odgođeni tickovi
blokova i doba dana se ne prenose; pri povratku teče novo vrijeme igre.

Test `voxel.traveltest` počinje u glavnoj mapi: iskopa blok, postavi škrinju s pet ugljena, upiše oznaku u inventar i
otvori World2. Tamo provjeri mapu i JSON, inventar polje po polje, pojavljivanje na kopnu unutar granica, 20 nasumičnih
izbora (svi valjani i različiti) i da izvan granica nema učitanih chunkova. Zatim se vrati u glavnu mapu i provjeri
iskopani blok, škrinju i njezin sadržaj. Test preživi promjenu mape jer ga drži delegat subsystema
(`OnWorldEntered`), a headless proces gasi sam.

**Treći korak: Stargateum, prsten i prijelaz bez efekata (2026-12-30).** Stargateum je blok i predmet na kraju
`EBlockType` i `EItemType`, s unosima u ručno pisanim `Blocks.json` i `Items.json`. Kopa se 7.5 s rukom, traži krampu
bilo kojeg materijala za plijen (oznaka `mineable/pickaxe` iz `GAME_TAG_MEMBERS` u `build_block_data.py`) i zvuči kao metal.
Privremenu teksturu (`Resources/Textures/Custom/stargateum.png`) piše `make_custom_textures.py` iz Minecraftovog isklesanog
crnog kamena prebojanog u tamni plavosivi metal, a uvozi je Import Custom Textures. Igrač na početku ima 64 komada u prvom
slobodnom polju hotbara.

Vrata vodi `UStargateComponent` na `AVoxelWorld`. Svaka promjena bloka prolazi kroz `NotifyNeighborsChanged`, pa
komponenta tamo dobije položaj. Postavljen Stargateum provjeri 32 moguća prstena kroz sebe (16 mjesta na obodu, dvije osi).
Promjena unutar prstena aktivnih vrata ponovi provjeru tih vrata i ugasi ih ako prsten više ne vrijedi. Ugašena vrata se
ne pale sama kad se otvor isprazni; prsten se zatvara iznova postavljanjem bloka oboda, kao biranje u seriji.

Prolazak se računa svaki frame kao odsječak od prošlog do sadašnjeg položaja središta igrača: ako siječe ravninu kroz
središte prstena unutar otvora 3×3, putni subsystem otvara svijet iz svojstva `StargateDestination` (zadano `World2`).
`World2.json` ga kroz `"generation"` postavlja na prazno, pa vrata sagrađena u drugom svijetu svijetle, ali ne vode nikamo.
Putovanje kroz vrata subsystem pamti, a novi svijet nakon bootstrapa na stupcu pojavljivanja složi dolazna vrata u
nasumičnoj osi. Donji red prstena zamijeni gornji blok tla, pa je otvor u razini tla i kroz njega se hoda bez skoka. Teren se
uklanja iz otvora i iz dva bloka ispred i iza, od tla do vrha otvora. Igrač se pojavi dva bloka ispred vrata, okrenut od
njih. Dolazna vrata su obični blokovi: krampa ih razbije, a prolazak kroz njih samo zapiše `[STARGATE]` liniju.

Aktivna vrata ne preživljavaju promjenu mape: kad se igrač vrati u svijet (`voxel.travel`), prsten stoji u sačuvanim
chunkovima, ali vrata se ponovo aktiviraju tek kad se blok oboda zamijeni. To ostaje za korak povratka.

**Četvrti korak: efekti aktivacije i horizonta (2026-12-30).** Svaka aktivna vrata imaju svoj `AStargateEffectActor`
(World/). Stvara ga `UStargateComponent` kad prepozna prsten, a vrijeme mu daje iz ticka svijeta, pa actor nema vlastiti
tick. Chevroni su narančasti aditivni sjaj malo veći od bloka oboda, svaki s malim narančastim svjetlom; zaključavaju se
svakih pola sekunde redom od gornjeg kuta niz jednu stranu, pa uz drugu, a gornji srednji posljednji. Pola sekunde nakon
sedmog chevrona iz otvora izleti kawoosh (kugla rastegnuta do tri bloka ispred ravnine, brzo van i sporije natrag, 1.2 s)
prema strani na kojoj je stajao igrač kad je zatvorio prsten. Horizont se pojavi s kawooshem i ostaje: ravnina 3×3 s
plavom bojom koja se mreška u krugovima, i plavo svjetlo koje lagano treperi. Kroz vrata se prolazi tek kad je horizont
ustaljen, 5.2 s nakon aktivacije; prolazak ranije samo zapiše `[STARGATE]` liniju. Pri gašenju se chevroni ugase odmah,
a horizont se u 0.6 s uvuče prema sredini; vrata koja se još biraju nestanu odmah. Dolazna vrata imaju odmah ustaljen
horizont, bez chevrona i kawoosha.

Plan je predviđao svjetlo bloka za chevrone i horizont. Svjetlo blokova ima samo razinu, bez boje, i bilo bi upisano u
podatke chunka, pa bi upaljeni chevroni ostali u sačuvanim chunkovima. Zato boju daju pravi UE point lighti bez sjene
(materijali blokova su osvijetljeni). Materijale `M_StargateHorizon`, `M_StargateKawoosh` i `M_StargateChevron` u
`/Game/Stargate` gradi Tools > MinecraftClone > Build Stargate Materials (`Scripts/build_stargate_materials.py`), a putevi
su u Project Settings > Game > MinecraftClone > Stargate. Zvukovi su privremeni postojeći događaji: chevron
`block.iron_trapdoor.close`, kawoosh `entity.arrow.shoot` niže visine, gašenje `block.iron_door.close`. Jačine svjetala
i trajanja su konstante u `StargateEffectActor.h/.cpp`; boje, sjaj i mreškanje su parametri materijala.

Test `voxel.stargatetest` provjerava početni inventar, prsten u obje osi (15. blok ne aktivira, 16. aktivira), gašenje
slomljenim prstenom i blokom u otvoru, prsten od kamena i polegnut prsten, prolazak pokraj prstena, prolazak kroz otvor u
World2, preneseni inventar, dolazna vrata s praznim prostorom, položaj i smjer igrača, granice, prolazak kroz dolazna vrata
i lom bloka prstena. Uz to provjerava raspored faza, da prolazak dok se vrata biraju ne vodi nikamo, da se chevroni
pale redom bez preskakanja, da kawoosh ide prema igraču i postoji zajedno s horizontom, da se horizont ustali na vrijeme,
da se slomljenim prstenom uvuče i prikaz nestane i da dolazna vrata odmah imaju ustaljen horizont bez chevrona.
