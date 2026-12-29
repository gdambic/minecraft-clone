# Svi Minecraftovi blokovi

Stanje: plan je zatvoren 2026-12-04. Koraci 1 do 10 su gotovi (vidi "Što je napravljeno" na kraju; korak 10 razrađen je u
odjeljku 5f). Sve što nije napravljeno ne radi se: svjetlucavi lišaj u špiljama (`multiface_growth`) i blokovi koji su na popisu
čekali drugi sustav (voda i lava, zdravlje igrača, svjetlo neba, ostali sustavi, stvorenja i vozila).

Tvrdnje o tome kako se pojedini blok ponaša u Minecraftu ovdje su po sjećanju. Svaki
korak rada počinje čitanjem klase bloka i podataka iz jara, kao kod baklji i peći.

## 1. Opseg

Minecraft 1.21.11 ima 1166 vrsta bloka u registru. Igra ih ima 49 (i Limestone, kojeg u
Minecraftu nema). Ne radi se 228: Nether 119, End 36, redstone 57 i 16 tehničkih
blokova bez predmeta. Na neki sustav čeka 219. Napraviti treba 670, od čega su velika
većina inačice istog bloka u drugom materijalu ili boji.

Točan popis po skupinama je u `BLOCK_AUDIT.md`, koji piše
`python Scripts/minecraft_block_audit.py --write`.

Vrijedi jedno načelo, koje je proizašlo iz odluka: blok se dodaje samo ako u igri može
imati svoju funkciju. Blok čija funkcija traži sustav koji igra nema čeka taj sustav
kao poseban plan.

## 2. Donesene odluke

Odluka 1, lava. Lava ostaje po strani zajedno s vodom. Ne dodaju se lava ni blok
magme. Obsidijan se dodaje samo kao blok, obična kocka koja ne nastaje ni iz čega.

Odluka 2, blokovi kojima voda treba za jedno pravilo. Oranica, šećerna trska, beton u
prahu i led ne dodaju se dok voda ne dođe na red. Ploče, stepenice i ograde se dodaju,
ali se ne mogu potopiti. Posljedica je da čekaju i usjevi koji rastu samo na oranici
(pšenica, mrkva, krumpir, cikla, stabljike bundeve i lubenice), motika i sjemenke.
Beton se dodaje kao obična kocka bez recepta, jer nastaje samo iz praha.

Odluka 3, blokovi čija funkcija ide kroz redstone. Poluga se prebacuje, gumb se
pritisne i sam vrati, a drvena vrata, drveni poklopac i vrata ograde otvaraju se na
klik. Nijedan ne šalje signal. Željezna vrata i željezni poklopac dodaju se kao ukras
koji se ne otvara.

Odluka 4, zdravlje igrača. Zdravlje ne ulazi u ovaj plan. Blokovi kojima je šteta
igraču dio funkcije čekaju: kaktus, grm bobica, vatra, logorska vatra, TNT, nakovanj,
stalaktit, bala sijena i krevet. S vatrom i TNT-om čeka i kresivo, a s kresivom i svijeće, jer ih pali samo
kresivo (`FlintAndSteelItem.useOn`); bez paljenja nemaju funkciju svjetla.

Odluka 5, svjetlo neba. Ne uvodi se. Širenje trave, rast sadnica i gljive čekaju.
Sadnica se može posaditi kao blok, ali ne izraste, pa nova drva postoje samo kao
blokovi iz izložbe.

Odluka 6, predmeti koje blokovi trebaju. Škare, boje, koštano brašno i hrana ulaze u
plan, s receptima. Hrana su sirovo i pečeno meso svinje i ovce te jabuka iz hrastovog
lišća; može se ispeći, ali se ne jede dok nema zdravlja i gladi. S hranom ulazi i
dimilica. Kost, zelena boja i crna boja nemaju izvor u igri, pa postoje samo u izložbi.

Odluka 7, radni blokovi iza kojih stoji sustav. Ne dodaju se dok njihov sustav ne dođe
kao poseban plan. Čekaju brus, stol za začaravanje, stalak za napitke, kovački stol,
tkalački stan, kartografski stol i stalak za knjigu. Polica s knjigama i strelarski
stol dodaju se kao obične kocke.

Odluka 8, blokovi koji trebaju stvorenje ili vozilo. Ne dodaju se dok to ne dođe kao
poseban plan. Čekaju košnica, pčelinje gnijezdo, blok meda, blok saća i tračnice.

Odluka 9, pojavljivanje u svijetu. Svi novi blokovi leže u izložbi kod spawna. Uz to
se u postojeća četiri bioma dodaje ono što u njih po Minecraftu spada: pijesak i
pješčenjak u pustinju, trava i cvijeće na ravnicu, pijesak i glina na obalu i dno mora,
ametistne geode u podzemlje. Novi biomi se ne rade.

Stvaratelj mobova radi se u cijelosti (dio 7f), za stvorenja koja igra ima s modelom: ovcu i
zombija. Svinja nema model (BP_Pig), pa njezino jaje čeka.

## 3. Što čeka i na što

Ovo je popis budućih planova koje su odluke otvorile, s blokovima koji na svaki čekaju.

Voda i lava: voda i lava kao blokovi, blok magme, kanta, spužva, kotao, lopoč, alge,
morska trava, koralji, prizmarin, morska svjetiljka, oranica i usjevi, šećerna trska,
beton u prahu, led, potapanje blokova.

Zdravlje igrača: kaktus, grm bobica, vatra, logorska vatra, TNT, nakovanj, stalaktit,
bala sijena, krevet, jedenje hrane, kresivo i svijeće.

Svjetlo neba: širenje trave, rast sadnica u stabla, gljive.

Trajnost alata, začaranja, napitci, zastave, karte, knjige: brus, stol za začaravanje,
stalak za napitke, kovački stol, tkalački stan, kartografski stol, stalak za knjigu.

Pčele i vagon: košnica, pčelinje gnijezdo, blok meda, blok saća, tračnice.

Novi biomi: prirodno pojavljivanje ostalih drva, crvenog pijeska, snijega i terakote.

## 4. Temelji u kodu

Ovo se radi prije ijednog novog bloka.

Igra danas ne može imati više od 256 vrsta bloka ni više od 256 vrsta predmeta, jer se
spremaju u jedan bajt. Oboje prelazi na dva bajta, kao i stanje bloka.

Blok danas ima jedan model za sva stanja, koji se samo zakreće i pomiče. Model se
ubuduće bira po stanju, a uvodi se i Minecraftov način slaganja modela iz dijelova,
kojim se crtaju ograda, zid i staklena ploča.

Svijet dobiva nasumični tick, po kojem bakar oksidira i ametist raste, i odgođeni
tick, po kojem pijesak pada i gumb se sam vraća.

Desni klik na blok danas poznaje samo radni stol i peć, a postavljanje bloka ne zna
točku pogotka na stranici. Oboje se poopćuje. Sadržaj peći poopćuje se u sadržaj bilo
kojeg bloka, a drop u tablicu plijena s više vrsta predmeta.

## 5. Redoslijed rada

Korak 1: skripta koja iz jara pročita popis blokova, usporedi ga s našim i ispiše što
nedostaje, a zatim piše podatke blokova, predmeta i recepata umjesto ruke. Čvrstoća,
zvuk i razina svjetla u jaru nisu u podacima nego u kodu; njihovo čitanje još nije
isprobano i prvi je rizik plana. Teksture svih blokova uvozi jedna naredba.

Korak 2: temelji iz četvrtog odjeljka. Postojeći testovi moraju proći nepromijenjeni,
a vrijeme izgradnje chunka ne smije porasti.

Korak 3: obične kocke. Obrađeni kamen, pješčenjak, cigla, glina, terakota, beton, vuna
u svim bojama, blokovi minerala, daske i debla svih drva, staklo, obsidijan, polica s
knjigama, strelarski stol. Deblo i slični blokovi okreću se po osi, što se ispravlja i
na postojećim deblima. Staklo traži proziran materijal. Ovdje dolaze i boje s
receptima.

Korak 4: oblici. Ploče s dvostrukim stanjem, stepenice s kutovima, ograde, zidovi,
staklene ploče i rešetke koje se spajaju sa susjedima, vrata i poklopci, ljestve i
skela s penjanjem, tepisi, stojeći i viseći znak s tekstom, poluga i gumb s funkcijom.

Korak 5: blokovi koji padaju i tlo. Pijesak, crveni pijesak i šljunak padaju kad
ostanu bez oslonca. Lopata pravi put. Snijeg se slaže u slojeve.

Korak 6: biljke bez rasta. Sadnice kao blok, lišće svih drva, niska i visoka trava,
paprat, suhi grm, cvijeće, bundeva i lubenica kao gotovi blokovi, povijuša s
penjanjem, mahovina. Uz njih škare i koštano brašno. Za bambus, kakao i povijušu u
jaru treba provjeriti ovisi li im rast o svjetlu; ako ovisi, ne rastu.

Korak 7: spremnici i radni blokovi. Škrinja i dvostruka škrinja, bačva, visoka peć,
dimilica s hranom, rezač kamena, kompostište, tegla za biljku, gramofon i stvaratelj
mobova.

Korak 8: svjetla. Fenjer i svjetiljka od bundeve, na postojećem sustavu svjetla blokova.
Svijeće čekaju kresivo (odluka 4).

Korak 9: ostatak. Bakar s oksidacijom i voštenjem, ametist koji raste u kristale, blok
sluzi, paučina, zvono, glave mobova. Ukrasna posuda je napravljena u dijelu 7e.

Korak 10: svijet. Pijesak i pješčenjak u pustinji, trava i cvijeće na ravnici, pijesak
i glina na obali i dnu mora, ametistne geode. Izložba kod spawna dobiva sve nove
blokove i predmete.

## 5a. Korak 3 u pojedinostima

Korak 3 dodaje 176 kocki. Ruke ih ne pišu: sve podatke piše jedna skripta,
`Scripts/build_block_data.py`, iz registra koji daje Minecraftov kod i iz datoteka u
jaru. Skripta za svaki blok koraka dopisuje vrstu na kraj enuma bloka i predmeta, a
unose piše u zasebne datoteke `Content/Data/Generated/Blocks.json`, `Items.json` i
`BlockSounds.json`, koje igra čita iza ručno pisanih. Generirane datoteke se svaki put
prepišu cijele; ručno pisane skripta nikad ne dira.

Iz registra dolaze čvrstoća (vrijeme kopanja rukom je čvrstoća puta 1.5), treba li
blok alat, razina svjetla i propušta li blok svjetlo. Klasa alata i potrebna razina
dolaze iz oznaka `mineable/*` i `needs_*_tool`, a ime iz `en_us.json`. Izgled dolazi
iz blockstates JSON-a i modela: kocka s jednom teksturom, stup s gornjom i bočnom
teksturom ili kocka s gornjom, bočnom i donjom.

Tri vrste kocki traže i kod. Deblo, drvo, kost i slični stupovi imaju svojstvo `axis`
i postavljaju se po osi kliknute stranice (`RotatedPillarBlock`); to dobivaju i
postojeća hrastova i brezova debla. Glazirana terakota gleda suprotno od igrača i
okreće se po stanju. Staklo je prozirno: dobiva prozirni materijal, ne sakriva
susjede i propušta svjetlo, a obojeno staklo ima Minecraftovu teksturu svake boje.

Zvukovi se također čitaju iz Minecrafta. Dump registra za svaki Minecraftov `SoundType`
ispiše događaje loma, udarca i postavljanja, a skripta iz toga i iz Minecraftovog
`sounds.json` napiše grupe u `BlockSounds.json` i popis za uvoz zvukova. Grupa koja
igri još nedostaje (staklo, metal, blato, cigle od tufa) dodaje se kao nova vrijednost
na kraj enuma grupa.

Teksture svih kocki uvozi jedna naredba iz editora, koja čita isti popis kao skripta,
pa materijale i ikone gradi postojeći `build_block_materials.py`.

Recepti se prevode iz jara u format igre: oblikovani, bezoblični i taljenje, s
oznakama razriješenim u popis predmeta. Recept se piše samo ako igra ima rezultat i
svaki sastojak. Skripta piše cijelu mapu `Content/Data/Recipes`, i stare recepte, jer
je svaki ručni recept imao svoj izvornik u jaru, samo s manje materijala. Boje ulaze kao predmeti: plava iz lapisa ima recept, a bojanje vune,
stakla i terakote ima recepte s bojom. Beton nema recept (odluka 2), a izrezani i
kameni blokovi koji se rade samo na rezaču kamena čekaju korak 7.

Provjera je `voxel.cubetest`: za svaki novi blok podaci prema registru (vrijeme
kopanja, alat, svjetlo, zvuk, plijen), postavljanje debla po svakoj osi i terakote
po svakom smjeru, svjetlo kroz staklo i nekoliko recepata.

## 5b. Korak 4 u pojedinostima

Korak 4 ima 220 blokova u 19 Minecraftovih klasa. Igra već čita Minecraftov oblik
modela i blockstates JSON-a, pa ih `build_block_data.py` prepisuje iz jara: razriješi
roditelje modela, a teksture modela složi slijeva nadesno u jednu teksturu bloka i
pomakne UV. Kad lice nema `uv`, skripta upiše Minecraftov zadani (`FaceBakery`), a igra
dobiva zakret UV-a lica (`rotation`) i `uvlock`, koje trebaju stepenice. Korak ide u
šest dijelova, svaki s testom.

Dio 4a: prijevod modela i blokovi kojima ne treba novo ponašanje: ploče svih
materijala, tepisi, lanac (os kao deblo) i drveni gumbi (30 tickova).

Dio 4b: spajanje sa susjedima po Minecraftovom `updateShape`. Ograda, zid, staklena
ploča i rešetke mijenjaju stanje kad se susjed promijeni; to dobiva i hrastova ograda.

Dio 4c: stepenice. Oblik (ravne, unutarnji i vanjski kut) računa se iz susjednih
stepenica, a kolizija se slaže od više kutija po stanju.

Dio 4d: vrata, poklopci i vrata ograde otvaraju se desnim klikom. Vrata su dva bloka,
a šarka se bira po susjedima kao u `DoorBlock`. Željezna vrata i poklopac se ne
otvaraju (odluka 3).

Dio 4e: ljestve s penjanjem. Dio 4e2: skela, kojoj kolizija ovisi o tome stoji li igrač
iznad nje i spušta li se (`ScaffoldingBlock.getCollisionShape`), uz udaljenost od
oslonca i padanje; to traži koliziju po liku, a ne po bloku, pa ide zasebno.

Dio 4f: stojeći, zidni i viseći znakovi s tekstom koji igrač upiše. Znakovi nemaju
model u blockstates JSON-u nego ih crta `SignRenderer`/`HangingSignRenderer` iz koda, pa
dump pokreće Minecraftove `createSignLayer` i `createHangingSignLayer` i ispisuje
kutije s UV-ovima (`entityModels` u `registry.json`); generator ih s transformacijama
renderera (pomak, umanjenje 2/3 za obični znak, zrcaljenje osi y i z) pretvara u model
bloka. Ide u dva dijela: 4f1 su blokovi (modeli za sva drva, postavljanje i oslonac po
`StandingSignBlock`, `WallSignBlock`, `CeilingHangingSignBlock`, `WallHangingSignBlock`),
a 4f2 tekst (sadržaj bloka s prednjom i stražnjom stranom, prozor za upis, crtanje
teksta na znaku).

## 5c. Korak 6 u pojedinostima

Korak 6 ima 76 blokova u 40 Minecraftovih klasa. Jar je pročitan za ono o čemu ovisi
podjela. Sadnica raste samo uz svjetlo 9 iznad sebe (`SaplingBlock.randomTick`,
`getMaxLocalRawBrightness`), a bambus isto tako (`BambooStalkBlock.randomTick`,
`getRawBrightness`), pa po odluci 5 sami od sebe ne rastu. Kakao (`CocoaBlock`), povijuša
(`VineBlock`), špiljske vriježe (`GrowingPlantHeadBlock`) i viseća sadnica mangrove rastu
bez provjere svjetla, pa rastu kao u Minecraftu. Koštano brašno ne gleda svjetlo; ono
raste sve što Minecraft raste osim stabala, jer sadnica i azaleja traže generator drva
koji igra nema (stabla ostalih drva dolaze s novim biomima). Klik brašnom na sadnicu za
sada ne radi ništa i brašno se ne troši.

Korak ide u šest dijelova, svaki s testom.

Dio 6a: lišće svih drva i sadnice. Lišće dobiva Minecraftovu udaljenost do debla
(`distance` 1 do 7) i oznaku `persistent` za lišće koje je postavio igrač
(`LeavesBlock`). Udaljenost se računa po šest susjeda kad se susjed promijeni, a lišće
na udaljenosti 7 koje nije postavio igrač istrune u nasumičnom ticku. To zamjenjuje
današnje trulenje hrastovog i brezovog lišća pretragom do šest blokova, a generator
stabala lišću upisuje udaljenost kao Minecraftov `TreeFeature`. Boja lišća je
Minecraftova (`BlockColors`): smreka i breza stalnu boju, hrast, prašuma, akacija, tamni
hrast, mangrova i povijuša boju bioma. Sadnice svih drva, sadnica mangrove, azaleja i
cvjetna azaleja postavljaju se kao blokovi na zemlju, bez kolizije, i ne rastu.

Dio 6b: trava i cvijeće. Niska trava, paprat, grm, suhi grm, suha trava, svjetlucavi grm,
cvijeće, oko-cvijet (otvara se noću, zatvara danju), te dvostruke biljke: visoka trava,
velika paprat, suncokret, jorgovan, ružin grm, božur i vrčasta biljka. Biljke stoje na
zemlji, nemaju koliziju, travu zamijeni blok koji se na nju postavi, a model je
pomaknut za nasumični pomak po položaju kao Minecraftov `OffsetType`. Uz njih dolaze
škare (recept, brzina kopanja, uvjet `match_tool` u tablicama plijena), bez kojih trava
i lišće ispuštaju samo ono što Minecraft ispušta bez njih.

Dio 6c: koštano brašno. Predmet s receptom iz kosti i bloka kosti, desni klik po
`BonemealableBlock` svakog bloka (trava po travnatom bloku, visoka trava iz niske,
cvijeće koje se umnoži, mahovina koja se širi) i zelene čestice.

Dio 6d: puni blokovi. Bundeva, izrezbarena bundeva (škare je izrezbare), lubenica s
krišom lubenice, blokovi velikih gljiva sa stranicama po susjedima
(`HugeMushroomBlock`), mahovina, blijeda mahovina i korijenje mangrove. Time dobivaju
recept mahovinasti tepih, mahovinasta kaldrma i mahovinaste kamene cigle.

Dio 6e: plosnate i viseće biljke. Lišće na tlu, ružičaste latice i divlje cvijeće slažu
se do četiri komada u bloku (`FlowerBedBlock`, `LeafLitterBlock`), blijedi mahovinasti
tepih dobiva stranice po susjedima, a svjetlucavi lišaj i povijuša prianjaju na više
stranica bloka (`MultifaceBlock`); povijuša je penjalica i širi se. Viseće korijenje,
blijeda viseća mahovina i cvijet spora vise s bloka iznad.

Dio 6f: biljke koje rastu bez neba. Kakao na deblu prašume, špiljske vriježe s
bobicama koje svijetle, bambus i mladica bambusa (rastu samo brašnom), te velika i mala
kapljičasta biljka; velika se nagne kad igrač stane na nju.

## 5d. Korak 7 u pojedinostima

Korak 7 ima 49 blokova. Više od polovice čine tegle s biljkom (29), a ostalo su spremnici, peći,
rezač kamena, kompostište, gramofon, ukrasna posuda i stvaratelj mobova. Zajedničko im je
da nose sadržaj bloka ili da desni klik na njih nešto radi, pa se oslanjaju na sadržaj
bloka iz koraka 2 i na prozor peći, koji se ovdje poopćuje u prozor spremnika. Korak ide u
šest dijelova, svaki s testom, a svaki počinje čitanjem klase bloka iz jara.

Dio 7a: škrinja i bačva. Škrinja ima 27 polja i spaja se sa susjednom škrinjom istog
smjera u dvostruku s 54 polja (`ChestBlock`, svojstvo `type`). Minecraft je ne crta iz
modela bloka nego iz entitetskog modela (`ChestModel`), pa generator uzima kutije iz dumpa
kao kod znakova, a poklopac se pri otvaranju podiže kao u `ChestLidController`. Bačva je
obična kocka s 27 polja i svojstvom `open`. Uz njih dolazi opći prozor spremnika po
`ContainerScreen` i pravila Shift+klika po `ChestMenu`, te zvukovi otvaranja i zatvaranja.

Dio 7b: visoka peć i dimilica s hranom. Obje su peć koja radi dvostruko brže i prima samo
svoje recepte (`blasting`, `smoking`). Hrana su sirovo i pečeno meso svinje i ovce; svinja
i ovca je ispuštaju po svojim tablicama plijena iz jara umjesto današnjih ručno pisanih
dropova.

Dio 7c: rezač kamena. Prozor s popisom recepata `stonecutting` iz jara za predmet u ulazu
(`StonecutterMenu`), na blokovima kamena koji postoje od koraka 3 i 4.

Dio 7d: kompostište i tegle. Kompostište puni razine po vjerojatnostima iz
`ComposterBlock.COMPOSTABLES` i na vrhu daje koštano brašno. Tegla prima biljku desnim
klikom i postaje jedan od 29 blokova tegle s biljkom (`FlowerPotBlock`); tegle s kaktusom, gljivama i biljkama
Nethera čekaju svoje biljke.

Dio 7e: gramofon, police i ukrasna posuda. Gramofon svira ploču; ploče nemaju izvor u igri,
pa postoje samo u izložbi. Polica drži tri predmeta i mijenja ih s rukom igrača
(`ShelfBlock`). Ukrasna posuda drži jednu hrpu predmeta i zaljulja se kad se puni.

Dio 7f: stvaratelj mobova, u cijelosti (odluka na kraju drugog odjeljka).
Stvara stvorenja po `BaseSpawner` (kašnjenje, domet, najviše stvorenja u blizini), a vrstu
mu zadaje jaje za stvaranje. Pravila svjetla za stvaranje pročitati iz jara; ako traže
svjetlo neba, po odluci 5 vrijedi samo svjetlo blokova.

## 5e. Korak 9 u pojedinostima

Korak 9 ima 125 blokova, od kojih je 98 bakar. Jar je pročitan za ono o čemu ovisi podjela.
Bakar oksidira u nasumičnom ticku bez provjere svjetla (`ChangeOverTimeBlock.changeOverTime`):
blok s vjerojatnošću 0.0569 pogleda bakrene blokove iste vrste na Manhattanovoj udaljenosti do 4,
i ako je neki manje oksidiran, ne mijenja se; inače prijeđe u sljedeći stupanj s vjerojatnošću
koja raste s udjelom više oksidiranih susjeda, a za neoksidirani blok je još pomnožena s 0.75
(`WeatheringCopper.getChanceModifier`). Vosak dolazi samo od saća, a saće od pčela (odluka 8),
pa saće postoji samo u izložbi, kao kost. Isto vrijedi za sluzavu kuglicu, smolu, paučinu, zvono,
glave mobova i tešku jezgru: nemaju izvor u igri osim izložbe.

Korak ide u šest dijelova, svaki s testom.

Dio 9a: bakreni blokovi i oksidacija. Bakreni blok, rezani i isklesani bakar, rešetka, rezana
ploča i stepenice u četiri stupnja oksidacije i s voskom (48 blokova) te blok sirovog bakra.
Oksidacija u nasumičnom ticku, sjekira koja struže stupanj ili vosak (`AxeItem`), saće koje
voskom zaustavi oksidaciju (`HoneycombItem`), čestice i zvukovi struganja i voska, recepti iz
jara. Rešetka ne sakriva susjede i propušta svjetlo.

Dio 9b: bakreni oblici. Vrata, poklopci, rešetke prozora, lanci, fenjeri i škrinje u svim
stupnjevima i s voskom (48 blokova) te bakrena baklja sa zelenim plamenom. Oslanjaju se na
postojeća ponašanja iz koraka 4, 7 i 8 i na oksidaciju iz dijela 9a.

Dio 9c: ametist i ukrasni blokovi. Ametistni blok, pupajući ametist koji u nasumičnom ticku
stvara pupoljke na susjednim stranicama, tri veličine pupoljka i grozd koji krampom ispušta
krhotine, te krhotina s receptima. Uz njih blokovi smole (blok, cigle, ploča, stepenice, zid,
isklesane cigle, grumen smole koji prianja na stranice kao lišaj), kapljičnjak i teška jezgra.

Dio 9d: sluz i paučina. Blok sluzi odbaci lik koji padne na njega i uspori onoga koji hoda po
njemu (`SlimeBlock`), a paučina uspori lik koji je u njoj (`WebBlock`); oboje vrijedi i za
stvorenja.

Dio 9e: zvono. Visi na četiri načina, zvoni i zaljulja se na klik po pravoj strani
(`BellBlock`, `BellBlockEntity`), a crta se iz entitetskog modela kao škrinja.

Dio 9f: glave mobova. Lubanja kostura, glave zombija, creepera i igrača, stojeće u 16 smjerova
i zidne, iz entitetskog modela (`SkullBlock`, `SkullModel`).

## 5f. Korak 10 u pojedinostima

Korak 10 ne dodaje blokove nego ih stavlja u svijet. Sve vrijednosti ovdje pročitane su iz jara:
pravila površine iz `worldgen/noise_settings/overworld.json`, popisi značajki po biomu iz
`worldgen/biome/*.json`, značajke iz `configured_feature` i `placed_feature`, a ponašanje iz
klasa `GeodeFeature`, `DiskFeature`, `RandomPatchFeature` i `SimpleBlockFeature`. Visine se
preračunavaju kao kod ruda: Z = Y − 63.

Minecraftov noise kod nas ne postoji u istom obliku, pa se pragovi noisea preuzimaju kao početna
točka i ugađaju prema izmjerenom udjelu, kao kod oceana. Broj pokušaja, raspon, šanse i redoslijed
preuzimaju se doslovno. Svaka značajka koja prelazi rub chunka radi kao stabla i rude: chunk računa
izvore u sebi i u osam susjeda fiksnim redom, a upisuje samo svoje ćelije. Chunk je cijeli stupac,
pa je blok ispod biljke uvijek u istom chunku i odluka o osloncu je ista u svakom chunku.

Korak ide u četiri dijela, svaki s testom.

Korisnik je 2026-12-04 potvrdio obje odluke ovog koraka: obala postaje peti biom (dio 10a), a
glatki bazalt nova kocka (dio 10d).

Dio 10a: površina pustinje i obale. U Minecraftu pustinja ima pijesak do dubine površinskog sloja,
a ispod njega pješčenjak do dodatnih 0 do 30 blokova po drugom noiseu površine; obala isto, s
dodatnih 0 do 6. Gdje je ispod površinskog bloka zrak (strop špilje), umjesto pijeska stoji
pješčenjak, da pijesak ne visi nad šupljinom. Naš `FBiomeGenData` zato dobiva treći sloj ispod
površinskog, s debljinom iz noisea, i pravilo stropa. Pustinja dobiva pijesak i pješčenjak umjesto
trave i zemlje, a njezina stabla nestaju, jer Minecraftova pustinja nema stabala.

Obala u Minecraftu nije pravilo površine nego biom (`beach`), koji se bira istim pojasom
kontinentalnosti koji kod nas već postoji (od −0.19 do −0.11, `PLAN_Oceans.md`). Prijedlog je da
obala postane peti unos u `Biomes.json` s pravilom `"placement": "coast"`, bez stabala. To je
odstupanje od odluke 9 ("novi biomi se ne rade"), potvrđeno 2026-12-04; bez njega pijesak na obali
ne može nastati po Minecraftovom pravilu.

Dio 10b: dno mora. Plitko dno je već zemlja, a duboko šljunak na kamenu, što odgovara
Minecraftovim pravilima površine. Na to dolaze tri značajke `disk`, koje Minecraft stavlja u svaki
biom gdje je na dnu voda: pijesak (3 po chunku, polumjer 2-6, pola visine 2, zamjenjuje zemlju i
travu, a nad zrakom stavlja pješčenjak), glina (1 po chunku, polumjer 2-3, pola visine 1, zamjenjuje
zemlju i glinu) i šljunak (1 po chunku, polumjer 2-5, pola visine 2, zamjenjuje zemlju i travu).
Uvjet je da je iznad dna voda, što kod nas daje `IsSeaWater`. Duboko dno je šljunak, pa diskovi
pijeska i gline nastaju samo na plitkom dnu, kao u Minecraftu.

Dio 10c: biljke na površini. Iz popisa značajki ravnice uzima se ono što igra ima: visoka trava
(`patch_tall_grass_2`), grm (`patch_bush`), cvijeće ravnice (`flower_plains`: maslačak, a po noiseu
mak, plavi bluet, ivančica i različak ili četiri tulipana), niska trava (`patch_grass_plain`, 5 ili 10
nakupina po chunku po noiseu, 32 pokušaja) i bundeva (jednom u 300 chunkova, samo na travi). Pustinja
dobiva cvijeće (`flower_default`), nisku travu, suhu travu (`patch_dry_grass_desert`), mrtvi grm i
bundevu; na pijesku od toga opstanu samo suha trava i mrtvi grm, jer Minecraft za svaki pokušaj
provjeri može li biljka stajati na tom mjestu (`SimpleBlockFeature` zove `canSurvive`). Nakupina
bira pokušaje oko ishodišta kao `RandomPatchFeature`: pomak je razlika dva slučajna broja do raspona
po svakoj osi, a ishodište je na visini iz Minecraftove karte visina koju značajka navodi
(`MOTION_BLOCKING` broji blokove koji priječe kretanje i tekućine, `WORLD_SURFACE_WG` svaki blok koji
nije zrak; obje broje lišće i vodu, razlikuju se samo po biljkama). Dvostruke biljke se postavljaju s obje
polovice. Gljive, šećerna trska, kaktus, morska trava i alge čekaju (odluke 2, 4 i 5), a grm s
krijesnicama uz vodu čeka vodu kao blok, jer njegov uvjet traži blok vode u susjedstvu.

Dio 10d: ametistne geode. `amethyst_geode` je u svakom biomu: jednom u 24 chunka, na nasumičnom
mjestu u chunku, na visini od Z −121 do Z −33. Oblik je Minecraftov: 3 do 4 točke razmaknute 4 do 6
blokova od ishodišta, svaka sa svojim pomakom 1 do 2, a za svaki blok u kocki ±16 zbroj
1/√(udaljenost² + pomak) po točkama, uz mali noise, uspoređuje se s pragovima slojeva: unutra zrak
(1.7), pa ametistni blok (2.2), kalcit (3.2) i vanjski glatki bazalt (4.2). U unutarnjem sloju je
s vjerojatnošću 0.083 pupajući ametist umjesto ametistnog bloka, a uz pupajući s vjerojatnošću 0.35
nastaje pupoljak ili grozd okrenut od stijenke. S vjerojatnošću 0.95 geoda dobiva pukotinu, koja je
skup još nekoliko točaka koje izbuše otvor. Geoda se odbacuje ako je više od jedne točke u zraku ili
u bloku s oznakom `geode_invalid_blocks`; špilju i more kod nas daju `IsCaveCell` i `IsSeaWater`.
Ne dira blokove s oznakom `features_cannot_replace` (Bedrock, stvaratelj, škrinja). Geoda se
generira nakon slojeva kamena, a prije nakupina ruda, kao u Minecraftu (korak `LOCAL_MODIFICATIONS`
prije `UNDERGROUND_ORES`).

Vanjski sloj geode je glatki bazalt, kojeg igra nema jer ga popis iz koraka 1 vodi kao Nether blok.
U Overworldu nastaje samo u geodi, pa se dodaje kao obična kocka kroz `build_block_data.py`, s
receptom i teksturom iz jara. Pupajući ametist time dobiva izvor u igri, pa izlazi s popisa blokova
koji postoje samo u izložbi.

Izložba kod spawna već sadrži svaki blok iz registra, a predmete bez izvora u igri (`"showcase"`).
U ovom koraku dobiva provjeru: test za svaki predmet traži izvor (recept, taljenje, tablicu plijena,
generaciju svijeta) ili mjesto u izložbi, i javlja svaki koji nema ni jedno.

Provjera je `voxel.worldtest`, koji generira područje chunkova oko pustinje, obale, plitkog mora i
ravnice (nalazi ih kao `voxel.swimtest` najbliže more) i ispiše `[WORLD]` linije: udio pijeska i
pješčenjaka po dubini u pustinji i na obali, nijedan pijesak nad zrakom, broj diskova po vrsti i da
leže samo pod vodom, broj biljaka svake vrste po chunku prema očekivanom iz jara, nijedna biljka bez
oslonca, broj geoda prema 1/24, udio pupajućeg ametista u unutarnjem sloju, da je svaki pupoljak uz
pupajući ametist, da upit za jednu točku daje isto što i generacija chunka, i predmete bez izvora.
Postojeći CRC visina i bioma u `[BIOME]` mijenja se jednom, a soak test i dalje mora dati isti CRC
pri regeneraciji. Vrijeme izgradnje chunka mjeri `[PERF]` i ne smije porasti više od izmjerenog
udjela novih značajki.

## 6. Kako se provjerava

Svaki korak dobiva konzolnu test komandu po uzoru na postojeće (`voxel.tooltest`,
`voxel.furnacetest`), koja u headless runu ispiše broj neuspjelih provjera. Očekivane
vrijednosti dolaze iz jara.

Skripta iz prvog koraka nakon svakog koraka ispiše koliko blokova još nedostaje. Plan
je gotov kad na popisu ostanu samo blokovi iz trećeg odjeljka te blokovi Nethera, Enda
i redstonea.

## 7. Što je napravljeno

Korak 1, popis i podaci iz jara, gotov je. Rizik čitanja čvrstoće, zvuka i svjetla
riješen je drukčije nego što je plan predviđao: umjesto čitanja bytecodea skripta
pokrene sam Minecraftov kod. `Scripts/minecraft_dump/BlockDump.java` učita registar
blokova i za svaki blok i svako njegovo stanje ispiše klasu, čvrstoću, zvuk, razinu
svjetla, obris, koliziju, čvrste stranice i predmet. Pokreće ga
`python Scripts/minecraft_data.py`, a rezultat je `Intermediate/MinecraftData/registry.json`
(1166 blokova, 29671 stanje, 1505 predmeta). Provjereno na poznatim vrijednostima: kamen
1.5, baklja svjetlo 14, peć 3.5 i svjetlo 13 dok gori.

`Scripts/minecraft_block_audit.py` razvrsta svaki Minecraftov blok prema odlukama iz
drugog odjeljka. Pravila su u tablici `RULES` na vrhu skripte. Pri razvrstavanju je
trebalo protumačiti nekoliko blokova koje odluke ne spominju: zbijeni i plavi led ulaze
kao obične kocke jer se ne tope; torta čeka zdravlje jer se jede; zastave čekaju
tkalački stan; blokovi sa srebrnim ribicama, žablja svjetla i kipovi bakrenog golema
čekaju svoja stvorenja; sumnjivi pijesak i šljunak čekaju arheologiju.

Broj blokova po koraku: obične kocke 176, oblici 220, blokovi koji padaju i tlo 5,
biljke 76, spremnici i radni blokovi 49, svjetla 19, ostatak 125.

Korak 2, prvi dio, gotov je: vrsta bloka, vrsta predmeta i stanje bloka su dva bajta.
Tablice svojstava po vrsti bloka primaju 2048 vrsta i žive izvan actora svijeta, jer
Unreal položaj polja unutar objekta sprema u dva bajta.

Unreal vrstu vidljivu Blueprintu ograničava na jedan bajt, pa vrsta bloka i vrsta
predmeta više nisu vidljive Blueprintu, kao ni funkcije i polja koji ih koriste.
Koristio ih je jedan graf: u `BP_FirstPersonCharacter` ispis inventara pretvarao je
vrstu predmeta u tekst. Čvor `Enum to String` je uklonjen iz tog grafa, pa ispis više
ne sadrži ime predmeta. Ostatak Blueprinta nije diran i prevodi se bez greške.

Provjera: svi postojeći testovi daju isti rezultat kao prije izmjene (soak, baklje,
peć, građevine, alati, krampe, čestice, svjetlo na stvorenjima, špilje, vizuali
podzemlja, pukotine, pickup). Izgradnja vizuala chunka u streamingu mjerena je po dva
puta na starom i na novom kodu u istim uvjetima: 2.22 i 2.25 ms prije, 2.22 i 2.19 ms
poslije.

Korak 2, drugi dio, gotov je: model bloka se bira po stanju. Blok u `Blocks.json` uz
`"model"` smije imati imenovane modele u `"models"`, a varijanta stanja bira jedan od
njih (`"model": "ime"`). Blok smije imati i `"multipart"`, isti oblik kao u Minecraftovom
blockstates JSON-u: popis dijelova s uvjetom `"when"` i modelom koji se dodaje, po
potrebi zakrenut. Za svaku različitu kombinaciju dijelova igra složi jedan model, pa
ćelija i dalje ima jednu instancu jednog mesha. Model se gradi tek kad se prvi put
pojavi u svijetu. Vizuali chunka grupiraju se po vrsti bloka i modelu, a promjena
stanja seli blok iz jedne skupine u drugu.

Na tome su napravljena dva bloka. Glatka kamena ploča ima tri Minecraftova modela
(donja, gornja, dvostruka) umjesto jednog podignutog za osam piksela. Hrastova ograda
je prvi blok složen iz dijelova: stup i do četiri prečke, 16 stanja i 16 modela. Ograda
se još ne spaja sama sa susjedima i igrač još ne može složiti dvostruku ploču; to je
korak 4.

Provjera: `voxel.modeltest` (`[MODEL] test GOTOVO: neuspjelih provjera 0 -> OK`)
provjeri obris svakog stanja ploče i ograde prema Minecraftovom obliku, selidbu
instance pri promjeni stanja, fokusirani blok, ponovno učitavanje chunka i lom.
Postojeći testovi daju isti rezultat kao prije. Brzina izgradnje vizuala mjerena je
naizmjence na starom i novom kodu: 2.38 i 2.66 ms staro, 2.43 i 2.52 ms novo.

Još nije napravljeno, a pripada modelima: `uvlock` (tekstura koja se ne zakreće s
modelom, trebaju je stepenice), kolizija od više kutija po stanju (ograda je u
Minecraftu visoka blok i pol) i svojstva po stanju umjesto po vrsti (dvostruka ploča
bi trebala zaustavljati svjetlo i sakrivati susjede).

Korak 2, treći dio, gotov je: tickovi blokova. Svijet 20 puta u sekundi odradi jedan
tick, u kojem redom izvrši dospjele odgođene tickove, podijeli nasumične tickove i
pomakne blokove koji padaju.

Odgođeni tick prati Minecraftov `LevelTicks`: isti blok čeka najviše jedan tick, a kad
rok dođe, tick se izvrši samo ako je na tom mjestu još uvijek ista vrsta bloka
(`ServerLevel.tickBlock`). Tickovi chunka koji izađe iz memorije čekaju s preostalim
vremenom i nastavljaju kad se chunk vrati.

Nasumični tick prati `ServerLevel.tickChunk`: u svakom odsječku chunka tri nasumične
ćelije po ticku (`random_tick_speed` je u jaru 3), a tick dobije samo blok vrste koja
u `Blocks.json` ima `"randomTicks": true`. Odsječak bez takvog bloka se preskače. Takve
vrste još ne postoje, pa nasumični tick zasad ne troši ništa.

Prvi korisnik odgođenog ticka je šljunak, koji sada pada (`"behavior": "Falling"`).
Kao u `FallingBlock`, dva ticka nakon postavljanja ili promjene susjeda provjeri je li
ćelija ispod slobodna i ako jest, postane entitet koji pada: gravitacija 0.04 bloka po
ticku, otpor zraka 0.98 (`FallingBlockEntity`). Kad sjedne, opet je blok; ako je mjesto
zauzeto blokom bez kolizije (baklja), ispadne kao predmet. Kroz more pada do dna, jer
more u podacima nije blok. Šljunak koji je generirao svijet miruje dok mu se ne
promijeni susjed, kao u Minecraftu.

Provjera: `voxel.ticktest` (`[TICK] test GOTOVO: neuspjelih provjera 0 -> OK`). Pad s
pet blokova traje 17 tickova, koliko daje i formula. Nasumični tick je izmjeren na 4000
tickova jednog chunka: 33151 dodijeljenih prema 33278 očekivanih. Postojeći testovi
daju isti rezultat kao prije.

Pojednostavljeno: blok koji pada sudara se s ćelijom kao s punom kockom, pa će na
ploču sjesti kao da je puna, a ne ozljeđuje stvorenja.

Korak 2, četvrti dio, gotov je: desni klik poznaje ponašanje bloka i točku pogotka.

Blok koji na klik mijenja sam sebe dobiva klik prije postavljanja predmeta iz ruke
(Minecraftov `useWithoutItem`). Poluga se svakim klikom prebaci. Kameni gumb se
pritisne, klik dok je pritisnut ne radi ništa, a nakon 20 tickova se sam vrati; trajanje
je pročitano iz jara (kameni 20, drveni 30) i zadaje ga `"pressTicks"`. Oba bloka imaju
svojstvo `powered` i drugi model za uključeno stanje, prepisan iz jara, te Minecraftov
zvuk klika (`random/click`, glasnoća 0.3, visina 0.6 pri uključivanju i 0.5 pri
isključivanju). Signal ne šalju.

Postavljanje predmeta dobiva točku u kojoj je zraka nišana pogodila blok. Ploča po njoj
bira polovicu kao u `SlabBlock`: klik u gornju polovicu bočne stranice ili na donju
stranicu bloka iznad daje gornju ploču. Ista ploča postavljena na polovicu daje
dvostruku ploču na istom mjestu.

Provjera: `voxel.usetest` (`[USE] test GOTOVO: neuspjelih provjera 0 -> OK`). Dio u
liku (čitanje točke pogotka i poziv svijeta na desni klik) nije pokriven testom, jer
headless run nema unos; to treba kliknuti u editoru.

Još nije napravljeno: dvostruka ploča pri lomu daje jednu ploču umjesto dvije (čeka
tablicu plijena), a zaustavljanje svjetla i sakrivanje susjeda vrijede po vrsti bloka,
ne po stanju.

Korak 2, peti dio, gotov je: tablica plijena i sadržaj bloka. Time je korak 2 gotov.

Blok pri lomu ispusti ono što kaže njegova Minecraftova tablica plijena. Tablice su
prepisane iz jara nepromijenjene u `Content/Data/LootTables`, po jedna za svaki blok
igre (`python Scripts/build_loot_tables.py`). Koju tablicu blok ima čita se iz samog
Minecraftovog koda (`BlockBehaviour.getLootTable`, dodano u `BlockDump.java`), jer
zidna baklja, zidni znak i zidna redstone baklja nemaju svoju nego posuđuju tablicu
stojeće inačice. Igra tablicu računa po pravilima iz jara: bazeni s brojem izvlačenja,
unosi s težinom, uvjetima i granama (`alternatives`, `group`, `sequence`), te funkcije
koje mijenjaju broj komada (`set_count`, `apply_bonus`, `limit_count`). Formule su
provjerene u bytecodeu (`LootPool`, `UniformGenerator`, `BinomialDistributionGenerator`,
`ApplyBonusCount`, `SetItemCountFunction`).

Igra nema eksplozija ni začaranja, pa uvjet preživljavanja eksplozije uvijek prolazi,
a Fortune i Silk Touch imaju razinu 0. Predmet ili alat iz tablice kojeg igra još nema
(škare, jabuka, ruda kao predmet za Silk Touch) zauzme svoje mjesto u tablici, ali ne
ispadne; pri učitavanju se ispiše u log. Kopiranje imena i stanja u predmet
(`copy_components`, `copy_state`) ne radi ništa, jer predmeti to još ne nose.

Polja `dropChance`, `dropCountMin`, `dropCountMax`, `rareDropItemType` i
`rareDropChance` su uklonjena iz `Blocks.json`; `dropItemType` ostaje za blokove bez
tablice (Limestone) i za pretvorbu bloka u predmet. Promjene u igri koje iz toga
slijede: trava ispusti zemlju, lišće uz sadnicu ispusti i štap (2 %, jedan ili dva),
a dvostruka ploča dvije ploče.

Sadržaj peći je poopćen u sadržaj bloka (`FBlockEntity`, kao Minecraftov
`BlockEntity`). Vrsta bloka s `"containerSize"` u `Blocks.json` dobije sadržaj s toliko
polja pri prvom pristupu (peć 3). Sadržaj zna kojoj vrsti pripada: kad na mjestu više
nije ta vrsta, nije dostupan i briše se u sljedećem ticku, pa novi blok ništa ne
nasljeđuje. Pri lomu bloka sadržaj ispadne, i kad lom sam ne daje plijen. Prozori
škrinje i bačve doći će u koraku 7.

Provjera: `voxel.loottest` (`[LOOT] test GOTOVO: neuspjelih provjera 0 -> OK`). Svaki
blok se razbije 20000 puta s istim sjemenom i udjeli se uspoređuju s vrijednostima iz
jara unutar četiri standardne devijacije: kremen 0.0998 prema 0.1, sadnica hrasta
0.0502 prema 0.05, štap 0.0180 prema 0.02, bakar od 2 do 5 komada po 0.25. U svijetu
dvostruka ploča ispusti dvije ploče, a peć razbijena bez plijena ispusti svoj sadržaj.

Korak 3, prvi dio, gotov je: 176 kocki iz jara s podacima, teksturama, materijalima,
ikonama, zvukovima, tablicama plijena i receptima, te 16 boja kao predmeta.

Podatke piše `python Scripts/build_block_data.py step3`. Vrijeme kopanja, alat i
razina dolaze iz registra i oznaka, ime iz `en_us.json`, gorivo iz Minecraftovog koda
(`FuelValues.vanillaBurnTimes`; popis je u bytecodeu, pa ga `minecraft_data.fuel_values`
izvrši iz ispisa javapa). Zvučne grupe dolaze iz Minecraftovih `SoundType` (dump ih
sada ispisuje s događajima), pa je igra dobila 17 novih grupa sa sampleovima iz
`sounds.json`. Teksture, materijale i ikone uvozi Tools > MinecraftClone > Import
Block Textures (`Scripts/import_block_textures.py`), zvukove Import Block Sounds.

Svojstvo stanja koje zadaje izgled dobiva Minecraftovu zadanu vrijednost na prvo
mjesto, jer svijet bez stanja upisuje stanje 0: deblo stoji uspravno (`axis=y`), a ne
položeno. Deblo, drvo i kost postavljaju se po osi kliknute stranice
(`RotatedPillarBlock`), što sada vrijedi i za hrastovo i brezovo deblo. Glazirana
terakota gleda suprotno od pogleda igrača (`GlazedTerracottaBlock`). Svjetlo stranice
zakrenutog bloka računa se s punim zakretom stanja, a ne samo s yawom, jer bi položeno
deblo inače dobilo svjetlo krive stranice.

Sjekira desnim klikom guli deblo i drvo u oguljenu inačicu iste osi (`AxeItem.useOn`).
Popis parova pročitan je iz bytecodea `AxeItem` i jednak je pravilu imena
`stripped_<ime>`, pa ga skripta upisuje kao `"strippedBlock"`. Zvuk guljenja
(`item.axe.strip`) još se ne svira.

Sva stakla su prozirna: `ItemBlockRenderTypes` u 1.21.11 svako staklo stavlja u sloj
`TRANSLUCENT`, pa dobivaju novi materijal `M_VoxelBlock_Translucent` s prozirnošću iz
alfe teksture. Staklo ne sakriva susjede, obično i obojeno propušta svjetlo, a
zatamnjeno ne. Bez Silk Toucha razbijeno staklo ne ispusti ništa, kao u Minecraftu.

Recepti bez oblika sada primaju popis predmeta po sastojku (bojanje vune prima svaku
vunu osim one iste boje), a pridruživanje predmeta sastojcima traži se kao u
Minecraftu. Izrada iz svakog zauzetog polja uzme po jedan predmet, i kod recepta bez
oblika.

Pojednostavljeno: kocka igre ima gornju, bočnu i donju teksturu. Stol za strijele ima
u Minecraftu prednju i bočnu stranu različite, a ovdje sve četiri bočne nose prednju.
Glazirana terakota u Minecraftu zakreće uzorak drukčije na svakoj stranici; ovdje se
zakreće cijela kocka. Trešnjino i bambusovo deblo u Minecraftu ne zakreću bočnu
teksturu (`uv_locked`); ovdje se zakreću kao ostala debla. Podzol i micelij nemaju
svojstvo `snowy`, jer snijega još nema.

Bez recepta za sada ostaju blokovi čiji sastojak igra još nema: cigle (cigla od gline),
staklo (pijesak, korak 5), polica (knjiga), mahovinasti kamen (povijuša ili mahovina,
korak 6), bambus, te izrezbareni blokovi kojima trebaju ploče (korak 4). Beton nema
recept po odluci 2, a debla i opsidijan ga nemaju ni u Minecraftu.

Provjera: `voxel.cubetest` (`[CUBE] test GOTOVO: neuspjelih provjera 0 -> OK`):
potpunost svakog generiranog bloka, podaci prema jaru, os i postavljanje debla, smjer
terakote, svjetlo kroz staklo (12 iza običnog, 0 u zatamnjenom), guljenje, recepti
(krampa od smrekovih dasaka, bojanje vune, plava boja iz lapisa) i gorivo. Izgled u
igri još treba pogledati u editoru.

Korak 3 je završen dodatkom izložbe: kocke više ne stanu u chunk (0,0), pa izložba
ondje zadržava prvih pet redova i stup sa zidnim bakljama, a ostali blokovi nastavljaju
u chunkovima zapadno od spawna, (-1,0), (-2,0) i dalje, po osam redova u chunku.

Korak 4, dio 4a, gotov je: 66 blokova s modelom (ploče svih materijala, tepisi, lanac,
drveni gumbi). Generator sada piše sve gotove korake bez argumenata
(`python Scripts/build_block_data.py`, popis `STEPS` u skripti) i prepisuje
Minecraftove blockstates i modele: razriješi roditelje, teksture modela složi u jednu
(`atlas`, uvoz ih slaže u T_<Blok>), lice bez `uv` dobiva Minecraftov zadani UV
(`FaceBakery.defaultFaceUV`, provjereno u bytecodeu), a zakret UV-a lica (`rotation`)
igra sada crta po `BlockElementFace.getU/getV` i `Quadrant`. Prijevod modela glatke
kamene ploče ispada jednak modelu koji je u koraku 2 prepisan ručno.

Tepih opstaje dok ispod njega nije zrak (`CarpetBlock.canSurvive`), lanac se postavlja
po osi kao deblo, a drveni gumb ostaje pritisnut 30 tickova (`ticksToStayPressed` iz
dumpa). Blok s jednim modelom bez zadanog obrisa sada ima obris oko modela, a ne punu
kocku. Predmeti tih blokova dobivaju izometrijsku ikonu složenu iz Minecraftovog modela
predmeta (`items/<id>.json`, npr. gumb crta `oak_button_inventory`), istom projekcijom i
sjenčanjem kao ikone kocki; predmet koji je ravna slika (lanac) dobiva teksturu iz jara.

Usput je popravljen `ensure` u engineu: ISM komponenta stvorena u istom frameu u kojem
joj se instanca doda, makne i opet doda (guljenje debla, ponovno postavljanje bloka)
navigaciji je predavala neizračunate granice. Komponente blokova su sada
`UVoxelInstancedMesh`, koja granice izračuna prije svakog dodavanja instance.

Bez recepta su lanac (treba željezni grumen) i mahovinasti tepih (mahovina, korak 6).

Provjera: `voxel.shapetest` (`[SHAPE] test GOTOVO: neuspjelih provjera 0 -> OK`): model
za svako stanje svakog bloka, hrastova ploča (donja visine 8, dvostruka, lom daje dvije),
tepih (visina 1, na tepihu, otpada bez oslonca), os lanca, hrastov gumb 30 tickova i
recepti (šest ploča od tri daske, tri tepiha od dvije vune).

Korak 4, dio 4b, gotov je: 45 blokova koji se spajaju sa susjedima (ograde svih drva,
zidovi, staklene ploče u svim bojama, rešetke), a hrastova ograda iz koraka 2 sada se
također spaja i dobila je vlastiti materijal i ikonu.

Stanje se računa po pravilima iz bytecodea: ograda se spaja s punom stranicom susjeda i
s ogradom iste vrste (`FenceBlock.connectsTo`), ploča i rešetke s punom stranicom,
pločom, rešetkama i zidom (`IronBarsBlock.attachsTo`), a zid sa zidom, punom stranicom,
pločom i rešetkama (`WallBlock.connectsTo`). Lišće, barijera, bundeve, lubenica i
shulker kutije nikad nisu oslonac za spajanje (`Block.isExceptionForConnection`). Strana
zida je visoka kad tlocrt donje stranice bloka iznad pokriva Minecraftov testni
pravokutnik, a stup se diže po `WallBlock.shouldRaisePost`: sam zid, kraj ili kut ima
stup, ravan visok zid nema, a ravan nizak zid ga ima ispod zida sa stupom, ispod baklje
ili znaka (oznaka `wall_post_override`) ili kad ga blok iznad pokriva u sredini. Stanje
se računa pri postavljanju i pri svakoj promjeni susjeda, a promjena se javlja dalje.

Oznake koje pravila trebaju (`walls`, `fences`, `wooden_fences`, `wall_post_override` i
iznimke spajanja) generator piše u `Content/Data/Generated/BlockTags.json`, za sve
blokove igre, i ručno pisane.

Uz to: dijelovi multiparta s `uvlock` dobivaju zadani UV mjesta na kojem su nakon
zakreta; staklene ploče imaju prozirni materijal modela (`M_BlockModel_Translucent`);
slika predmeta koji je ravna slika čita se iz Minecraftovog modela predmeta (staklena
ploča crta teksturu stakla). Baklja se sada drži i na bloku koji gornju stranicu nudi
samo u sredini (zid, ograda, staklena ploča), po `canSupportCenter`; dump za to ispisuje
i `SupportType.CENTER` za svako stanje. To vrijedi po vrsti bloka, po zadanom stanju.

Provjera: `voxel.connecttest` (`[CONNECT] test GOTOVO: neuspjelih provjera 0 -> OK`):
ograda uz ogradu, kamen, lišće i zid; ploča uz staklo, rešetke i zid; zid sam, ravan,
pod kamenom (visok), pod bakljom (stup), u kutu i ispod zida sa stupom; odspajanje kad
susjed nestane.

Korak 4, dio 4c, gotov je: 35 stepenica. Stepenica gleda u smjeru pogleda igrača, a
klik na donju stranicu bloka iznad ili u gornju polovicu bočne stranice daje gornju
polovicu (`StairBlock.getStateForPlacement`). Oblik se računa iz stepenica ispred i iza
po `getStairsShape` i `canTakeShape` (provjereno u bytecodeu): okomita stepenica ispred
daje vanjski kut, iza unutarnji, a stepenica druge polovice se ne spaja. Varijanta s
`uvlock` dobiva unaprijed zakrenut model s teksturom poravnatom sa svijetom.

Igrač sada ima Minecraftovu visinu koraka 0.6 bloka (atribut `step_height`, provjereno
u jaru), pa se na ploču i stepenicu zakorakne bez skoka, a na punu kocku ne.

Provjera: `voxel.stairtest` (`[STAIRS] test GOTOVO: neuspjelih provjera 0 -> OK`).

Korak 4, dio 4d, gotov je: 32 bloka (vrata, poklopci i vrata ograde svih drva te
željezna vrata i poklopac).

Vrata su dva bloka. Postavljaju se samo ako je iznad mjesta zrak, gledaju u smjeru
pogleda, a šarka se bira po `DoorBlock.getHinge`: puni blokovi i vrata lijevo i desno,
pa točka klika. Polovica kopira stanje druge polovice (`updateShape`), donja bez gornje
nestaje i ispušta vrata, a gornja treba donju ispod sebe; zato lom bilo koje polovice
daje jedna vrata, kao u Minecraftu. Poklopac na bočnoj stranici gleda od nje i bira
polovicu po visini klika, a na podu ili stropu gleda suprotno od igrača
(`TrapDoorBlock.getStateForPlacement`). Vrata ograde gledaju u smjeru pogleda, otvaraju
se od igrača i pritom se okrenu prema njemu ako su gledala prema njemu, a `in_wall`
dobivaju kad su između zidova. Ograda i zid se spajaju s vratima ograde okrenutima
okomito na smjer spoja (`FenceGateBlock.connectsToDirection`). Željezna vrata i poklopac
ne otvaraju se rukom (`BlockSetType.canOpenByHand`), kao po odluci 3.

Kolizija blokova s posebnim oblikom sada je Minecraftova kolizija po stanju iz dumpa
(`"collision"` u podacima bloka): ograda i zid visoki su 1.5 bloka, stepenice su dvije
kutije, vrata i poklopac tanka ploča, a otvorena vrata ograde nemaju koliziju. Prolazno
stanje zadržava kutiju za nišan, ali igrač, mobovi i navmesh kroz njega prolaze. Time
je zamijenjena kolizija od elemenata modela iz dijela 4c.

Zvuk desnog klika sada je Minecraftov događaj bloka: vrata, poklopci i gumbi iz
`BlockSetType`, vrata ograde iz `WoodType`, poluga `block.lever.click`. Generator ih piše
u `Generated/BlockUseSounds.json`, a sampleove svakog događaja, s glasnoćom i visinom
koje zadaje Minecraftov `sounds.json`, u `Generated/SoundEvents.json`. Kameni gumb je do
sada svirao zvuk poluge; sada svira `block.stone_button.click_on`, s istim sampleom ali
iz pravog događaja, a drveni gumb svoj drveni klik.

Provjera: `voxel.doortest` (`[DOOR] test GOTOVO: neuspjelih provjera 0 -> OK`): dvije
polovice vrata, otvaranje obje, željezna se ne otvaraju, lom gornje polovice daje jedna
vrata, šarka po susjednom bloku, poklopac na stranici i na podu, vrata ograde (smjer,
otvaranje od igrača, prolaznost, spoj s ogradom, `in_wall`), visina kolizije ograde i
zvukovi.

Korak 4, dio 4e, gotov je: ljestve i penjanje. Ljestve se postavljaju uz čvrstu stranicu
bloka iza sebe, prvim vodoravnim smjerom najbližim pogledu (`LadderBlock`), i otpadnu kad
toga bloka nestane. Penjalica je blok s oznakom `climbable` ili otvoren poklopac iznad
ljestava istog smjera (`LivingEntity.onClimbable`, `trapdoorUsableAsLadder`). Na
penjalici je vodoravna brzina po osi najviše 0.15 bloka po ticku, a pad najviše 0.15;
guranje u zid ili skok daje dizanje 0.2 bloka po ticku, što uz gravitaciju i otpor
iznosi 0.1176 bloka po ticku (235.2 UU/s); Shift drži igrača na mjestu
(`handleOnClimbable`, `travel`, sve provjereno u bytecodeu). Sudar s zidom računa se kao
Minecraftov `horizontalCollision`: pomak po osi x ili z kraći od traženog.

Usput su popravljene dvije stare greške. `WorldToGrid` je ćeliju računao odsijecanjem
(`Floor`), a `GridToWorld` vraća središte ćelije, pa je svaka točka u gornjoj polovici
ćelije završavala u susjednoj; sada zaokružuje. I `SetBlockType` u zrak nije davao
instancu susjedima koji su time postali izloženi, pa su ostajali bez kolizije (igrač je
propadao kroz tlo ispod uklonjenog bloka); sada ih otkriva kao `DestroyBlockAt`.

Provjera: `voxel.climbtest` (`[CLIMB] test GOTOVO: neuspjelih provjera 0 -> OK`):
postavljanje uz zid i ne u zraku, penjanje 235.2 UU/s, spuštanje 300 UU/s, Shift 0,
silazak na tlo i otpadanje ljestava bez zida. Mobovi se po ljestvama još ne penju.

Korak 4, dio 4f1, gotov je: 40 znakova, po deset drva od svake vrste (stojeći, zidni,
viseći sa stropa i viseći sa zida), i 19 novih predmeta znakova s receptima iz jara.
Hrastov zidni znak, dosad ručno pisan za građevine, sada je generiran kao i ostali.

Minecraft znak ne crta iz modela bloka nego iz entitetskog modela u kodu, pa generator
uzima kutije iz dumpa (`entityModels`) i na njih primijeni što radi renderer: pomak,
zakret po stanju i mjerilo 2/3 za obični znak, odnosno 1 za viseći, s obrnutim osima y i
z (`SignRenderer`, `HangingSignRenderer`, provjereno u bytecodeu). Rezultat su gotovi
četverokuti u ćeliji, koje model bloka sada prima uz elemente (`"quads"`), na teksturi
znaka od 64 × 32 piksela. Stojeći i stropni znak imaju 16 smjerova po 22.5 stupnjeva, a
obris stanja ostaje Minecraftov iz dumpa (stojeći znak ima isti obris u svim smjerovima),
pa registry model zakrenut po stanju složi unaprijed i obris stanja uzme iz podataka.

Pravila postavljanja i oslonca su prepisana iz bytecodea. Stojeći znak gleda prema igraču
u jednom od 16 smjerova (`convertToSegment(yRot + 180)`) i treba čvrstu tvar ispod sebe,
a zidni iza sebe. Čvrsta tvar je Minecraftov `isSolid`, koji dump sada ispisuje; znakovi
ga imaju iako nemaju koliziju, a ljestve ga nemaju iako je imaju. Stropni znak visi o
sredini donje stranice bloka iznad (ograda, lanac, drugi viseći znak). Pod punom donjom
stranicom je ravan i okrenut prema igraču, a inače, ili kad igrač drži Shift, visi na
lancima u obliku slova V u jednom od 16 smjerova; ispod visećeg znaka iste osi kao pogled
je opet ravan. Zidni viseći znak postavlja se klikom na bočnu stranicu i drži se gredom
za blok ili zidni viseći znak lijevo ili desno od sebe (`WallHangingSignBlock.canPlace`).
Kad oslonca nestane, ne otpada, jer `WallHangingSignBlock` nema `canSurvive`. Greda mu
ima koliziju. Predmet visećeg znaka nudi stropnu inačicu za smjer gore, a zidnu za
vodoravne smjerove (`HangingSignItem`).

Oznake koje ta pravila trebaju, `legacy_solid` (`isSolid` zadanog stanja),
`center_support_down` (sredina donje stranice kao oslonac), `all_hanging_signs` i
`wall_hanging_signs`, generator piše u `BlockTags.json` za sve blokove igre.

Pojednostavljeno: obris zidnog visećeg znaka je jedna kutija oko ploče i grede, a u
Minecraftu su dvije. Uvjet za ravni stropni znak uzima čvrstoću donje stranice bloka
iznad po vrsti bloka, a ne po stanju, kao i ostala pravila oslonca u igri. Tekst na
znaku i prozor za upis su dio 4f2.

Provjera: `voxel.signtest` (`[SIGN] test GOTOVO: neuspjelih provjera 0 -> OK`): broj
znakova i model za svako stanje, obris po stanju prema dumpu, visina ploče stojećeg znaka
17.33 piksela, smjer stojećeg znaka po pogledu, zidni znak na stojećem znaku i ne na
ljestvama, otpadanje bez oslonca, stropni znak pod kamenom, ogradom i uz Shift, viseći
znak ispod visećeg, zidni viseći znak i recepti. Izgled je pregledan u editoru.

Korak 4, dio 4f2, gotov je: tekst na znaku. Znak nosi sadržaj bloka s prednjom i stražnjom
stranom, po četiri retka, bojom teksta i oznakom voska, kao Minecraftov `SignBlockEntity`.
Postavljen znak odmah otvara upis prednje strane (`SignItem`), a desni klik na znak otvara
upis strane okrenute igraču (`isFacingFrontText`: kut od središta znaka do igrača najviše
90 stupnjeva od zakreta znaka). Igrač koji drži Shift i predmet umjesto toga postavlja
predmet. Boja (dye) desnim klikom oboji tekst te strane ako na njoj ima teksta i boja je
drukčija; troši se jedna boja i svira `item.dye.use`. Inače klik ide dalje i otvara upis.

Tekst se crta Minecraftovim fontom iz jara. Generator iz `font/default.json` i slika fonta
napiše `Generated/Font.json` po `BitmapProvider` (širina slova je zadnji stupac s alfom plus
jedan, slovo se crta od `7 - ascent`), a uvoz slike složi u atlas `T_FontAtlas`. Hrvatska
slova su u `accented.png`; unifont je u jaru prazan, pa znakove kojih bitmap fontovi nemaju
igra ne prima. U svijetu tekst crta po jedan actor po znaku s tekstom (`ASignTextActor`,
materijal `M_SignText`), istim pomacima i zakretom kao model, pa pomakom i mjerilom teksta iz
renderera (obični znak 1/96 bloka po pikselu fonta, viseći 0.9/64). Retci su centrirani,
visoki 10 piksela (viseći 9), a boja je Minecraftova tamnija boja teksta (0.4 po kanalu).
Svjetlo baklji na tekst dolazi iz ćelije znaka.

Prozor za upis prati `SignEditScreen` i `HangingSignEditScreen`: Minecraftovo automatsko
mjerilo sučelja, naslov na visini 40, ploča i štap modela za obični znak, slika iz
`gui/hanging_signs` za viseći, retci s kursorom koji trepće svakih 6 tickova i gumb Done.
Redak se prihvati samo dok mu širina ne prelazi 90 piksela (viseći 60); strelice gore i
dolje i Enter mijenjaju redak kružno, a Esc i Done spremaju tekst.

Pojednostavljeno: nema odabira teksta Shiftom ni brisanja i pomicanja po riječima, a od
međuspremnika samo lijepljenje. Pozadina prozora je jednolično zatamnjenje bez zamućenja.
Tinta koja svijetli i vosak postoje u podacima, ali igra još nema predmete koji ih daju.

Provjera: `voxel.signtexttest` (`[SIGNTEXT] test GOTOVO: neuspjelih provjera 0 -> OK`):
širine slova prema slici fonta, hrvatska slova, upis (širina retka, kružni retci, brisanje,
odbijeni znakovi), položaj teksta na obje strane znaka, strana prema igraču, boja i brisanje
teksta pri lomu. Prozor za upis treba isprobati u editoru.

Korak 4, dio 4e2, gotov je: skela. Time je korak 4 gotov.

Skela nosi udaljenost do oslonca (`distance`, 0 do 7) i `bottom`, po `ScaffoldingBlock`
(provjereno u bytecodeu). Skela na punoj gornjoj stranici ima 0, skela na skeli preuzme
udaljenost one ispod, a vodoravni susjed daje svoju plus jedan. Pri postavljanju i svakoj
promjeni susjeda skela dobije tick sljedeći tick, u kojem se udaljenost izračuna iznova i
javi susjedima. Kad dođe do 7, skela koja je već bila na 7 postane blok koji pada, a ostala
se razbije i ispusti sebe; zato se skela bez oslonca ruši tick po tick. Skela se razbija
trenutno. Klik skelom na skelu (`ScaffoldingBlockItem`) traži prvo slobodno mjesto prema
gore od kliknute skele, a klik na njezin vrh vodoravno u smjeru pogleda, najviše 7 koraka;
uz Shift ide u smjeru kliknute stranice.

Kolizija skele u Minecraftu ovisi o liku (`EntityCollisionContext`), pa skela u svijetu nema
kolizije, a pod pod nogama igrača računa `UVoxelCharacterMovement`: vrh skele drži igrača
čija su stopala iznad njega i koji ne drži Shift, a skela bez oslonca (`bottom`) ima još i
donju ploču od dva piksela. Skela je penjalica (oznaka `climbable`), ali Shift u njoj ne drži
igrača na mjestu kao na ljestvama (`handleOnClimbable` iznimka za skelu), pa se uz Shift kroz
toranj spušta brzinom 300 UU/s, a skokom penje.

Pojednostavljeno: pod skele postoji samo za igrača; mobovi kroz skelu prolaze, kao što se
ni po ljestvama još ne penju. Recept (bambus i konac) čeka bambus i paukove.

Provjera: `voxel.scaffoldtest` (`[SCAFFOLD] test GOTOVO: neuspjelih provjera 0 -> OK`):
toranj i vodoravni krak (udaljenosti 0 do 7, `bottom`), pod na vrhu, uz Shift, unutar tornja
i u skeli bez oslonca, postavljanje uz Shift, rušenje bez oslonca (deset skela ispadne), pad
skele koja je već na 7, te igrač koji stoji na vrhu tornja i uz Shift se kroz njega spušta.

Korak 5 je gotov: pijesak, crveni pijesak, sloj snijega, blok snijega i zemljani put, te gruda
snijega kao predmet.

Pijesak i crveni pijesak padaju kao šljunak (generator svakoj Minecraftovoj klasi koja nasljeđuje
`FallingBlock` daje isto ponašanje). Tale se u staklo, a od četiri se slaže pješčenjak.

Snijeg ima osam slojeva po `SnowLayerBlock` (provjereno u bytecodeu): sloj je visok dva piksela,
kolizija je sloj niža, pa jedan sloj nema kolizije. Klik snijegom na gornju stranicu snijega doda
sloj, a jedan sloj snijega zamijeni bilo koji blok koji se na njega postavi. Snijeg se drži na
punoj gornjoj stranici kolizije bloka ispod (lišće da, donja ploča ne) i na punom snijegu, ne
drži se na ledu (oznaka `snow_layer_cannot_survive_on`), a uz svjetlo blokova iznad 11 se u
nasumičnom ticku otopi. Plijen je iz jara: grude po broju slojeva, samo lopatom i samo kad snijeg
razbije lik. Za to tablice plijena sada poznaju uvjet `entity_properties`: igrač koji kopa ga
ispunjava, a otapanje i otpadanje bez oslonca ne. Blok snijega daje četiri grude.

Lopata desnim klikom na travu, zemlju, podzol, grubu zemlju, micelij i zemlju s korijenjem
(`ShovelItem.FLATTENABLES`, oznaka `shovel_flattenable`) pravi zemljani put, ako iznad nije
ništa i klik nije na donju stranicu; svira `item.shovel.flatten`. Put je visok 15 piksela, a kad
iznad njega dođe čvrsta tvar, sljedeći tick postane zemlja. Put postavljen ispod bloka odmah je
zemlja.

Uz to: postavljanje bloka predmetom sada provjerava može li blok opstati na mjestu, kao
Minecraftov `BlockItem.canPlace`. Do sada se to provjeravalo samo za blokove s vlastitim
pravilima postavljanja.

Pojednostavljeno: svjetlo i skrivanje susjeda vrijede po vrsti bloka, pa puni snijeg (8 slojeva)
ne zaustavlja svjetlo. Pijesak nema čestice prašine kad visi nad zrakom (nema ih ni šljunak).
Trava ispod snijega ne dobiva svojstvo `snowy`. Gruda snijega se još ne baca.

Provjera: `voxel.groundtest` (`[GROUND] test GOTOVO: neuspjelih provjera 0 -> OK`): slojevi i
njihova visina i kolizija, oslonac snijega, zamjena jednog sloja, otapanje uz baklju, plijen,
zemljani put (lopata, ispod bloka, tick u zemlju), recepti i pad pijeska.


Korak 6, dio 6a, gotov je: lišće svih jedanaest drva, osam sadnica, sadnica mangrove, azaleja i
cvjetna azaleja. Hrastovo i brezovo lišće i sadnice više nisu ručno pisani nego generirani kao ostali.

Lišće prati `LeavesBlock` (provjereno u bytecodeu). Nosi udaljenost do debla (`distance`, 1 do 7) i
`persistent`. Kad se susjed promijeni, lišće zakaže tick ako susjed nije deblo ili udaljenost ne
odgovara, a u ticku uzme najmanju udaljenost susjeda plus jedan; deblo je svaki blok s oznakom `logs`
(udaljenost 0), a svaki blok sa svojstvom `distance` daje svoju vrijednost (u Minecraftu i skela).
Promjena se javlja susjedima, pa se udaljenost širi tick po tick. Lišće koje je postavio igrač je
`persistent` i ne trune; ostalo lišće na udaljenosti 7 istrune u nasumičnom ticku i ispusti plijen
bez alata. Time je uklonjeno staro trulenje (pretraga do šest blokova svake 2.5 sekunde). Generator
stabala lišću upisuje udaljenost pretragom od debla kroz krošnju, kao `TreeFeature.updateLeaves`, pa
chunk sa stablom sada ima zapisana stanja. Lišće u izložbi je `persistent`, jer uz njega nema debla.
Svjetlo kroz lišće pada kao kroz zrak: Minecraft oduzima `max(1, lightBlock)`, a lišće ima 1.

Boja je Minecraftova (`BlockColors`, `FoliageColor`): smreka 619961 i breza 80A755 stalno, hrast,
prašuma, akacija, tamni hrast i mangrova boja bioma, a trešnja, azaleja i blijedi hrast bez boje.
Materijal lišća sada boji sve stranice, a ikona lišća crta stražnje plohe kroz rupe, kao Minecraft.

Sadnice, azaleje i sadnica mangrove stoje na bloku s oznakom `dirt` (`VegetationBlock.mayPlaceOn`),
azaleja i sadnica mangrove još i na glini, i otpadnu s plijenom kad podloge nestane. Postavljena
sadnica mangrove je odrasla (`age` 4) i ne visi; viseća treba lišće mangrove iznad sebe. Azaleja je
grm s kolizijom od pet kutija, ostale biljke su prolazne. Sadnice ne rastu (odluka 5).

Model biljke (`block/cross`) ima ravne elemente s obje suprotne stranice u istoj ravnini; Minecraft
svaku crta samo s njezine strane, a materijal modela u igri je dvostran, pa su se stranice borile oko
piksela i treperile. Stranica ravnog elementa koji ima i suprotnu stranicu sada je pomaknuta 0.02
piksela prema van, pa se s bilo koje strane vidi ona koja gleda prema promatraču.

Pojednostavljeno: lišće ne ispušta čestice lišća koje pada (`TintedParticleLeavesBlock`), ni kapi
vode. Ikona lišća nosi boju prvog bioma, a Minecraft predmetu lišća daje stalnu boju (`FOLIAGE_DEFAULT`),
kao što igra već radi i za travu.

Provjera: `voxel.leaftest` (`[LEAF] test GOTOVO: neuspjelih provjera 0 -> OK`): podaci lišća i
biljaka, boja, udaljenost svakog lišća stabala oko igrača prema `updateDistance`, niz lišća uz deblo
(1 do 6, pa 7), trulenje samo na 7, niz bez debla (sve 7, sve istrune, igračevo ostaje), postavljanje
sadnica, viseća sadnica mangrove, otpadanje bez zemlje i kolizija azaleje.


Korak 6, dio 6b, gotov je: niska trava, paprat, grm, mrtvi grm, niska i visoka suha trava, grm s
krijesnicama, trinaest cvjetova, otvoreni i zatvoreni oko-cvijet te dvostruke biljke (visoka trava, velika
paprat, suncokret, jorgovan, ružin grm, božur i vrčasta biljka), ukupno 29 blokova, i škare. Svi su
generirani iz jara, a recepti za boje iz cvijeća došli su sami s predmetima.

Biljke stoje na bloku s oznakom `dirt` kao sadnice. Mrtvi grm i suhe trave stoje na oznaci
`dry_vegetation_may_place_on` (pijesak, terakota, zemlja), kao `DryVegetationBlock.mayPlaceOn`. Model
biljke pomaknut je po položaju kao Minecraftov `OffsetType`: dump sada ispisuje vrstu pomaka (XZ ili XYZ),
najveći pomak i pomak na četiri položaja, a igra ga računa formulom `Mth.getSeed` iz bytecodea. Obje
polovice visoke trave imaju isti pomak jer seed ne gleda visinu. Obris cvijeta prati pomak, obris trave
ne, kao u Minecraftu (`FlowerBlock.getShape` pomiče oblik, `TallGrassBlock.getShape` ne).

Trava se može zamijeniti (`canBeReplaced`). Predmet kliknut na travu zauzme njeno mjesto, a predmet
postavljen kraj trave prepiše travu na ciljnoj ćeliji, bez plijena. Predmet iste biljke je ne zamjenjuje.
To je Minecraftov `BlockPlaceContext`: pri zamjeni kliknutog bloka smjerovi se ne preslažu po kliknutoj
stranici, a ploča, stepenice i poklopac računaju polovicu po kliknutoj ćeliji.

Dvostruka biljka postavlja obje polovice (`half`), samo ako je iznad zrak ili trava. Lom bilo koje
polovice ukloni obje, kao `DoublePlantBlock.updateShape`; suncokret ispusti jedan predmet, a visoka trava
škarama dvije niske trave. Za to je tablica plijena dobila uvjet `location_check` (blok na pomaku od
razbijenog), jer visoka trava gleda svoju drugu polovicu.

Boja trave dolazi samo na plohe s `tintindex` (`BlockColors`: niska trava, paprat, grm, visoka trava i
velika paprat). Model bloka sada nosi drugi UV kanal: oznaku `tintindex` i svjetlinu elementa s
`light_emission`, pa krijesnice i oko-cvijet svijetle i u mraku. Ikona trave obojena je bojom iz
`colormap/grass.png` za temperaturu 0.5 i vlagu 1.0, kao `GrassColorSource` predmeta.

Usput je ispravljen križni model: Minecraftov `rescale` u zakretu elementa (`BlockElementRotation`)
rastegne element okomito na os za 1 / cos 45°, pa biljka ide od kuta do kuta ćelije. Igra to dosad nije
čitala, pa su i sadnice iz 6a bile uže. Ispravljen je i generator: dodatni predmeti (gruda snijega, škare)
dobivaju Minecraftovu veličinu hrpe (16 i 1).

Oko-cvijet se otvara i zatvara po dobu dana. Igra nema Minecraftovo sunce (odluka 5), pa je dobila sat:
`dayTime` raste za jedan po ticku blokova, 24000 po danu. Cvijet je otvoren od ticka 12600 do 23401
(`timeline/day.json`). U nasumičnom ticku cvijet koji ne odgovara dobu promijeni vrstu uz dugi zvuk, a
istim cvjetovima u kvadru 7 × 5 × 7 zakaže tick za 5 do 10 tickova po bloku udaljenosti, pa se promjena
širi kao val s kratkim zvukom. `voxel.time [ticks]` ispiše ili postavi sat.

Škare imaju recept i brzine iz `ShearsItem.createToolProperties`: lišće 15, vuna 5, ostalo kao ruka.
Lišće škarama pada za jedan tick, vuna za 0.25 s.

Pojednostavljeno: trava i sjemenke. Trava bez škara ne ispušta ništa, jer sjemenke čekaju oranicu
(odluka 2). Grm s krijesnicama nema krijesnice ni zvuk noću, jer oboje ovisi o svjetlu neba (odluka 5);
mrtvi grm, suhe trave i oko-cvijet nemaju ambijentalne zvukove, a promjena oko-cvijeta nema čestice.
Fokusirani blok trave nosi koliziju za nišan pomaknutu s modelom, dok obris ostaje u sredini. Generator
svijeta još ne sadi travu i cvijeće; to dolazi s biomima.

Provjera: `voxel.planttest` (`[PLANT] test GOTOVO: neuspjelih provjera 0 -> OK`): podaci 29 biljaka
(model, kolizija, zamjenjive, boja trave), pomak prema dumpu na četiri položaja, širina križnog modela i
svijetli elementi krijesnica, podloga, zamjena trave, dvostruke biljke i njihov plijen, plijen sa
škarama, škare (recept, brzina, hrpa) i oko-cvijet po dobu dana i u valu.


Korak 6, dio 6c, gotov je: koštano brašno i kost. Oba predmeta i recepti (kost daje tri brašna, blok kosti
devet, devet brašna blok kosti, brašno bijelu boju) došli su iz jara. Kost se još ne može dobiti, jer je
ispušta kostur.

Desni klik brašnom radi kao `BoneMealItem.useOn`: brašno se troši samo kad je blok valjana meta, a tada
blok naraste, pojave se zelene iskre i čuje se zvuk `item.bone_meal.use`. Što brašno radi s blokom piše
generator u polje `"bonemeal"` po Minecraftovoj klasi (provjereno u bytecodeu `performBonemeal` svake klase).
Niska trava i paprat narastu u visoku travu i veliku paprat ako iznad imaju zrak. Niska suha trava postane
visoka, a visoka suha trava širi nisku na susjeda. Grm i grm s krijesnicama šire se na slobodnog vodoravnog
susjeda na kojem mogu stajati. Suncokret, jorgovan, ružin grm i božur ispuste svoj predmet. Lišće mangrove
pusti viseću sadnicu ispod sebe, a viseća sadnica odraste za jedan, do dobi 4.

Travnati blok ponavlja `GrassBlock.performBonemeal`: 128 pokušaja od bloka iznad, pokušaj i napravi i / 16
nasumičnih koraka po travnatom bloku, na niskoj travi je jedan od deset da i ona dobije brašno, a u
praznu ćeliju ide u jednom od osam slučajeva cvijet bioma, inače niska trava. Cvijet je iz biomovog
`flower` featurea u jaru: ravnica po šumu bira tulipane, jedan od četiri cvijeta ili maslačak
(`flower_plain`), pustinja i ocean mak i maslačak 2 : 1 (`flower_default`), kameni vrhovi ništa. Šum
ravnice je Minecraftov `NormalNoise` sa sjemenom iz `FRandomStream`, kao kod špilja, pa su mrlje tulipana
na drugim mjestima nego u Minecraftu.

Iskre su Minecraftova čestica `HAPPY_VILLAGER` (`SuspendedTownParticle`, tekstura `particle/glint`, uvozi je
Import Torch). Travnati blok ih baci 45 iznad sebe u kvadru 6 × 1 × 6, samo nad blokom koji nije zrak, a
ostali blokovi 15 u svojoj ćeliji do vrha obrisa. Iskre se crtaju po bloku kakav je bio prije rasta: Minecraft
događaj 1505 šalje odmah, a promjenu bloka tek na kraju ticka (`ChunkHolder.broadcastChanges`).

Usput je ispravljen obris biljaka iz dijelova 6a i 6b. Igra je dosad uzimala kutiju oko modela, a sada uzima
Minecraftov `getShape` iz dumpa: niska trava je visoka 13 piksela, cvijet 10, sadnica 12, a sadnica mangrove
ima obris po dobi.

Pojednostavljeno: brašno na vodi (morska trava i koralji, `growWaterPlant`) ne radi, jer voda nije blok u igri.
Sadnice, azaleje i stojeća sadnica mangrove rastu u stablo, kojeg igra još nema, pa brašno na njima ne radi
ništa i ne troši se. Korijen (`RootedDirtBlock`) ima pravilo za viseći korijen, ali ono vrijedi tek kad viseći
korijen dođe u dijelu 6e. Mahovina je brašno dobila u dijelu 6d.

Provjera: `voxel.bonemealtest` (`[BONEMEAL] test GOTOVO: neuspjelih provjera 0 -> OK`): pravila 22 bloka,
predmeti, recepti i zvuk, niska trava i paprat (iskre u obrisu), širenje grmova i suhe trave, dvostruko
cvijeće, mangrova, travnati blok (položaji, iskre, prosjek 50 brašna prema simulaciji istog algoritma:
17.7 niskih trava i 2.87 cvijeta), cvijeće po biomu i iskre (materijal, usporavanje 0.99 po ticku).

Korak 6, dio 6d, gotov je: bundeva, izrezbarena bundeva, lubenica i kriška lubenice, smeđi i crveni blok gljive,
stabljika gljive, mahovina, blijeda mahovina, korijenje mangrove i blatno korijenje mangrove, ukupno deset blokova.
Svi su generirani iz jara. Mahovina je otvorila recepte za mahovinasti tepih, mahovinastu kaldrmu i mahovinaste
kamene cigle, korijenje recept za blatno korijenje, a devet kriški daje lubenicu.

Škare desnim klikom izrezbare bundevu kao `PumpkinBlock.useItemOn`: izrezbarena bundeva gleda na kliknutu stranicu,
a kad je kliknuta odozgo ili odozdo, prema igraču. Svira `block.pumpkin.carve`. Izrezbarena bundeva je kocka s
prednjom stranicom kao peć (`orientable` u jaru), a postavljena gleda prema igraču. Lubenica ispušta tri do sedam
kriški.

Blok gljive ima šest svojstava stranica. Postavljen blok zatvori stranicu do istog bloka, a susjed isto zatvori svoju;
kad susjed ode, stranica ostaje zatvorena, jer `HugeMushroomBlock.updateShape` stranicu samo gasi. Model je
Minecraftov multipart od dvanaest plošnih modela (vanjska i unutarnja tekstura po stranici), a blok je puna
neprozirna kocka. Gljiva ne ispušta gljivu, jer smeđe i crvene gljive igra nema (odluka 5), a stabljika bez Silk
Toucha ne ispušta ništa.

Koštano brašno na mahovini radi kao `BonemealableFeaturePlacerBlock`: kad je iznad zrak, na bloku iznad postavi
feature `moss_patch_bonemeal` (`VegetationPatchFeature`, prepisan iz bytecodea). Radijus je po osi 2 ili 3, kutovi
kvadra se preskaču, a rubni stupci ostaju u tri od četiri slučaja. Svaki stupac traži tlo do pet blokova niže ili
više, a blok s oznakom `moss_replaceable` (kamen, zemlja, blato i slično) postane mahovina. Na 60 % stupaca izraste
biljka po težinama iz jara: niska trava, mahovinasti tepih, visoka trava, azaleja i cvjetna azaleja. Postavke
featurea generator čita iz `configured_feature` u jaru i piše u polje `"bonemeal"`. Iskre su kao kod travnatog bloka
(`NEIGHBOR_SPREADER`).

Korijenje mangrove je Minecraftov model od ravnina s tankim plohama na rubu bloka. Minecraft rubnu plohu ne crta uz
isto korijenje (`MangroveRootsBlock.skipRendering`) ni uz blok koji zaklanja stranicu (`cullface`). Igra crta blok kao
jednu instancu modela, pa se to ne može odlučiti po plohi pri crtanju. Zato korijenje u igri ima šest svojstava
stranica koja Minecraftov blok nema, a model je složen kao multipart: jezgra uvijek, rubna ploha dok je njena stranica
otvorena. Stranica se zatvori uz isto korijenje i uz punu kocku koja zaustavlja svjetlo, a otvori se kad takav susjed
ode. Bez toga bi se tanke plohe dvaju susjednih korijenja preklapale i treperile. Svjetlo kroz korijenje prolazi kao
kroz lišće.

Pojednostavljeno: rezbarenje ne ispušta četiri sjemenke bundeve, jer sjemenke čekaju oranicu (odluka 2), i ne troši
škare, jer alati nemaju trajnost. Izrezbarena bundeva se ne može nositi na glavi i ne stvara golema. Blijeda mahovina
brašnom širi podlogu i travu, ali ne i blijedi mahovinasti tepih, koji dolazi u dijelu 6e; njegova težina u izboru
ostaje, pa tada brašno samo ne postavi ništa. Generator će ga uključiti sam kad blok postoji.

Provjera: `voxel.plantblocktest` (`[PLANTBLOCK] test GOTOVO: neuspjelih provjera 0 -> OK`): podaci deset blokova i
pravila brašna, recepti, plijen (lubenica u prosjeku 5 kriški), škare na bundevi, stranice gljive, rubne plohe
korijenja, mahovina brašnom (150 pokušaja: 27.65 stupaca prema očekivanih 28, biljka na 0.594 stupaca prema 0.600,
težine biljaka unutar 0.005), blijeda mahovina (0.348 prema 0.350), daske koje se ne zamijene i tlo tri bloka niže.

Korak 6, dio 6e, gotov je: ružičaste latice, divlje cvijeće, lišće na tlu, blijedi mahovinasti tepih, svjetlucavi lišaj,
povijuša, viseći korijen, blijeda viseća mahovina i cvijet spora, ukupno devet blokova. Svi su generirani iz jara, a pravila
su prepisana iz bytecodea njihovih klasa (danas `MultifaceBlock.cpp` i `HangingPlantBlock.cpp`).

Latice, divlje cvijeće i lišće na tlu slažu se do četiri komada u bloku (`SegmentableBlock`). Prvi komad gleda prema igraču,
a klik istim predmetom na blok doda komad, osim uz Shift. Latice stoje na zemlji kao cvijeće, lišće na tlu na svakoj čvrstoj
gornjoj stranici. Brašno latici doda komad, a na četiri ispusti latice. Stabljike latica imaju boju trave, a lišće na tlu
boju suhog lišća bioma, koju biomi sada imaju iz Minecraftove `colormap/dry_foliage.png` (`dryFoliageTint`). Pri lomu ispadne
onoliko predmeta koliko je komada.

Svjetlucavi lišaj i povijuša prianjaju na stranice susjeda koje su pune po osloncu ili koliziji (`MultifaceBlock.canAttachTo`),
pa povijuša visi i s lišća. Isti predmet bloku doda stranicu, prvu u smjeru pogleda koja ima oslonac; drugi predmet ga
zamijeni. Kad susjed nestane, otpada samo njegova stranica, a bez ijedne stranice blok nestaje. Lišaj svijetli razinom 7, a
brašno ga proširi na jednu novu stranicu u istoj ćeliji, u susjednoj ili preko ruba bloka (`MultifaceSpreader`). Povijuša
nema donju stranicu, drži se i povijuše iznad sebe, penjalica je i raste nasumičnim tickom (`VineBlock.randomTick`): u stranu
uz zid, preko ugla, gore i dolje, dok u kvadru 9 × 3 × 9 nema pet povijuša. Lišaj i povijuša ispuštaju se samo škarama, koje ih
kopaju dvostruko brže.

Blijedi mahovinasti tepih ima dno i četiri stranice `none`, `low` i `tall` (`MossyCarpetBlock`). Postavljen tepih dobije niske
stranice uz pune stranice susjeda, a na blok iznad u pola slučajeva dođe tepih bez dna sa stranicama koje se nastavljaju uz
zid, svaka s vjerojatnošću pola. Ispod takvog tepiha stranica postane visoka. Tepih bez dna nema koliziju, ne ispada i nestaje
kad ostane bez stranica. Brašno na tepihu s dnom postavi gornji tepih sa svim stranicama koje mogu nastati. Brašno na blijedoj
mahovini sada postavlja i tepih (`SimpleBlockFeature` zove `MossyCarpetBlock.placeAt`), pa provjera dijela 6d očekuje biljku na
0.6 stupaca kao kod obične mahovine.

Viseći korijen visi s čvrste donje stranice, a cvijet spora sa sredine donje stranice (ograda i lanac ga drže). Blijeda
viseća mahovina visi s pune stranice ili s iste mahovine, vrh niza ima svojstvo `tip`, brašno niz produži ispod vrha, a kad
oslonac nestane, niz se ruši blok po blok svakim tickom (`HangingMossBlock.tick`). Pod deblom ili lišćem blijedog hrasta
mahovina jednom u 500 `animateTickova` zašumi (`block.pale_hanging_moss.idle`). Korijen brašnom raste ispod korijenske zemlje
(pravilo iz dijela 6c sad ima blok).

Cvijet spora u svakom `animateTicku` ispusti sporu koja pada iz cvijeta i nestane na tlu (`DripParticle.FallingParticle`) i
četrnaest pokušaja spore u zraku u praznim ćelijama do deset blokova okolo i devet ispod (`SuspendedParticle`, 500 do 1000
tickova, najviše 1000 odjednom). Obje su tekstura `particle/drip_fall` u zelenoj boji 0.32, 0.5, 0.22; uvozi je Import Torch
kao `MI_ParticleSpore`.

Obris blokova složenih iz dijelova (latice, lišaj, povijuša, tepih) je Minecraftov obris svakog stanja iz dumpa (`stateShapes`),
a ne kutija oko modela, jer stabljike latica izlaze iz svog kvadranta.

Pojednostavljeno: voda nije blok, pa svojstvo `waterlogged` lišaja i korijena izostaje, a lišaj se ne širi u vodu. Povijuša
raste po pravilu igre `doVinesSpread`, koje je uvijek uključeno. Dok blijedog hrasta nema u generatoru, mahovina šumi samo pod
postavljenim deblom ili lišćem.

Provjera: `voxel.flatplanttest` (`[FLATPLANT] test GOTOVO: neuspjelih provjera 0 -> OK`): podaci devet blokova, recepti (latice
u ružičastu, divlje cvijeće u žutu boju, blijedi tepih, mahovinasta kaldrma od povijuše), plijen po komadima i stranicama,
latice i lišće na tlu, lišaj (brašnom 40 novih stranica u 40 pokušaja, sve s osloncem), povijuša, rast povijuše (4800 tickova:
dolje 173, u stranu 399 i gornja stranica 185 prema očekivanih 200, 400 i 200), blijedi tepih (tepih iznad u 212 od 400
postavljanja), viseće biljke (niz mahovine 3, 2, 1, 0 po ticku) i spore (1 i 14 po animateTicku, spora na tlu nakon 37 tickova,
mahovina zašumi 45 puta u 20000 prema očekivanih 40).

Korak 6, dio 6f, gotov je, a s njim i cijeli korak 6: kakao, špiljske vriježe (vrh i tijelo), bambus, mladica bambusa, veliki
kapljičasti list sa stabljikom i mali kapljičasti list, ukupno osam blokova, te predmeti zrna kakaa i svjetlucave bobice. Svi su
generirani iz jara, a pravila su prepisana iz bytecodea njihovih klasa (`VoxelWorldCavePlants.cpp`).

Kakao se postavlja na bok debla prašume (oznaka `jungle_logs`) i okrenut je prema njemu. Nasumičnim tickom u jednom od pet
tickova odraste za jedan, do dobi 2, a brašno mu doda jednu dob. Zreo ispusti tri zrna, mlađi jedno. Bez debla otpadne.

Špiljska vriježa visi s čvrste donje stranice bloka ili s druge vriježe. Svjetlucave bobice postavljaju vrh nasumične dobi (0 do
24); vrh nad kojim nastane nova vriježa postane tijelo, a tijelo bez vriježe ispod sebe ponovno vrh. Vrh nasumičnim tickom s
vjerojatnošću 0.1 naraste u zrak ispod sebe, dok ne dosegne dob 25, a nova vriježa ima bobice u 11 % slučajeva. Brašno vriježi da
bobice, bobice svijetle razinom 14, a desni klik ih ubere po tablici `harvest/cave_vine` (prepisuje je `build_loot_tables.py` u
`Content/Data/LootTables/Harvest`) uz zvuk branja. Vriježa bez oslonca ne nestaje odmah nego za jedan tick, pa se niz ruši blok po
blok. Vriježe su penjalice.

Bambus se postavlja na oznaku `bamboo_plantable_on`: na podlozi nastane mladica, na bambusu ili ispod bambusa bambus. Sam ne raste,
jer traži svjetlo neba (odluka 5). Brašno na mladici stvori bambus iznad nje i mladica postane bambus, a brašno na bambusu podigne
vrh za jedan ili dva bloka po `BambooStalkBlock.growBamboo`: lišće odozgo veliko, veliko, malo, dob se širi niz stabljiku, a od
visine 11 vrh u četvrtini slučajeva prestane rasti (na 15 uvijek), pa je stabljika visoka 12 do 16 blokova. Kolizija je stup od tri
piksela pomaknut nasumičnim pomakom po položaju, a obris prati veličinu lišća. Bez podloge bambus pada blok po blok, tick po tick.

Veliki kapljičasti list stoji na oznaci `big_dripleaf_placeable` i gleda prema igraču; list postavljen na list preuzme njegov smjer,
a donji postane stabljika. Brašno na listu ili stabljici podigne list za jedan blok. Kad lik stane na list (na tlu, stopala iznad
11/16 bloka), list se počne naginjati: odmah `unstable`, nakon 10 tickova `partial`, nakon još 10 `full` i nakon 100 opet `none`,
uz Minecraftove zvukove. Kolizija prati nagib (gornja ploha na 15, 15, 13 piksela, a pri punom nagibu nema je), pa igrač propadne.
Mali kapljičasti list je dvostruka biljka na glini i mahovini koja gleda prema igraču; brašno ga pretvori u veliki visok 2 do 5
blokova, koliko ima mjesta. Ispušta se samo škarama.

Usput: mač kopa kao u Minecraftu (`ToolMaterial.applySwordProperties`): bambus i mladicu odmah, a lišće, povijušu, lišaj, bundeve,
lubenicu, kakao i kapljičasti list 1.5 puta brže. Varijanta stanja čiji ključ ne navodi sva svojstva (`berries=true` špiljske
vriježe) sada vrijedi za sva stanja s tim vrijednostima, kao u Minecraftu; prije je vrijedila samo za jedno, što je skelu na
udaljenosti većoj od 0 crtalo kao stabilnu. Generator sada zna za blokove bez predmeta (mladica, tijelo vriježe) i za blokove čiji
predmet postavlja drugi blok (stabljika lista).

Pojednostavljeno: voda nije blok, pa svojstvo `waterlogged` izostaje i mali list ne raste na zemlji pod vodom. Redstonea nema, pa
signal ne vraća list. Dropovi ne naginju list (samo likovi), a strijela ga ne pogađa jer projektila nema. Bambus crta prvi od četiri
Minecraftova modela stabljike (igra još ne bira model po položaju). Bobice i kriška lubenice se ne jedu dok nema gladi.

Provjera: `voxel.caveplanttest` (`[CAVEPLANT] test GOTOVO: neuspjelih provjera 0 -> OK`): podaci osam blokova (svjetlo bobica,
kolizija bambusa i lista po nagibu, zvukovi, gorivo), recepti (smeđa boja, štap i blok od bambusa), plijen, kakao (na deblu
prašume, 379 od 2000 nasumičnih tickova prema očekivanih 400, brašno, mač 0.20 s prema ruci 0.30 s, otpadanje s tri zrna),
vriježe (rast 178 od 2000 prema 200, bobice 24 prema 22, brašno, svjetlo 14, branje, rušenje 3, 2, 1, 0 po ticku), bambus (mladica,
14 blokova nakon 9 brašna, lišće, mač 0 s, rušenje), veliki list (stabljika, brašno do stropa, rušenje), mali list (visine 2, 3, 4
i 5 u 103, 96, 95 i 106 od 400) i nagib pod igračem (unstable, partial nakon 10, full nakon 20 i none nakon 120 tickova; igrač
propadne).

Korak 7, dio 7a, gotov je: škrinja i bačva, uz opći prozor spremnika.

Škrinja se postavlja okrenuta prema igraču i sama se spoji s jednostrukom škrinjom istog smjera lijevo ili desno od sebe u
dvostruku (`ChestBlock.getStateForPlacement`, `getChestType`). Igrač koji drži Shift i klikne bočnu stranicu jednostruke
škrinje spoji novu s njom i preuzme njen smjer, ako ona ne gleda duž kliknute osi; Shift inače sprečava spajanje. Kad
polovici nestane par, postaje jednostruka (`updateShape`). Škrinja se ne otvara ako je iznad nje (ili iznad druge
polovice) vodič redstonea (`isChestBlockedAt`); generator za to piše oznaku `redstone_conductor` iz novog podatka
`conductor` u dumpu. Dvostruka ima 54 polja, prvih 27 iz desne polovice (`DoubleBlockCombiner`: desna je FIRST).

Minecraft škrinju ne crta iz modela bloka nego iz `ChestModel` u `ChestRenderer`, pa dump sada ispisuje i tri modela
škrinje (jednostruku i obje polovice), a generator iz njih slaže četverokute kao kod znakova, na teksturi od tri slike
64 × 64. Za svaku vrstu postoje tri modela: cijela zatvorena škrinja, samo donji dio i poklopac s bravom. Poklopac se
podiže za 0.1 po ticku (`ChestLidController`) i crta se zakrenut za `-(1 - (1 - o)³) · 90°` oko šarke, s
interpolacijom između tickova. Dok je podignut, blok je u stanju `lid=open` (svojstvo koje Minecraft nema) i instanca
crta samo donji dio, a poklopac crta zaseban actor u materijalu bloka koji prima svjetlo ćelije. Dvostruka škrinja
uzima veću otvorenost polovica. Prvo otvaranje i zadnje zatvaranje sviraju zvuk škrinje (glasnoća 0.5, visina 0.9 do
1.0); dvostruku svira samo desna polovica, između obje. Ikona predmeta se slaže iz četverokuta modela.

Bačva je puna kocka sa smjerom u svih šest smjerova (suprotno od najbližeg smjera pogleda) i svojstvom `open` dok je
prozor otvoren, a zvuk svira na prednjoj stranici (`BarrelBlockEntity`).

Polja peći poopćena su u polja otvorenog spremnika: indeksi od 46 nadalje vrijede dok je prozor otvoren i mogu pripadati
jednom ili dvama blokovima. Prozor (`UContainerScreenWidget`) ima tri ili šest redova po devet polja i igračev inventar.
Shift+klik radi po `ChestMenu.quickMoveStack` i `moveItemStackTo`: iz spremnika u inventar od zadnjeg polja hotbara
unatrag, iz inventara u spremnik redom, prvo dopunom hrpa iste vrste, pa jednom hrpom u prvo prazno polje. Usput, kao
u `ServerPlayerGameMode.useItemOn`, igrač koji drži Shift i predmet više ne otvara radni stol, peć ni spremnik nego
postavlja predmet.

Pojednostavljeno: vodič redstonea iznad škrinje gleda se po vrsti bloka, a ne po stanju (dvostruka ploča ne blokira).
Mačka na škrinji ne postoji. Voda nije blok, pa svojstvo `waterlogged` izostaje.

Provjera: `voxel.chesttest` (`[CHEST] test GOTOVO: neuspjelih provjera 0 -> OK`), 22 provjere: podaci i recepti,
postavljanje i spajanje (i Shiftom), razdvajanje pri lomu, blokiranje kamenom i ne staklom, poklopac (0.10 nakon jednog
ticka, 1.00 nakon deset, 0.50 pet tickova nakon zatvaranja, zatvoren nakon jedanaest, prednji brid 15 piksela iznad
šarke), jedan zvuk dvostruke u sredini, 54 polja i Shift+klik, ispadanje sadržaja, bačva i otvaranje kroz lik.
Testovi peći, plijena, modela i desnog klika daju isti rezultat. Prozor i poklopac treba pogledati u editoru.

Korak 7, dio 7b, gotov je: visoka peć, dimilica, sirovo i pečeno meso svinje i ovce te plijen stvorenja iz tablica.

Visoka peć i dimilica su peć s drugom vrstom recepata. Generator ih piše iz jara kao modele po stanju (`facing`, `lit`,
svjetlo 13 dok gori) s poljem `"recipeType"` (`blasting`, `smoking`); ručno pisana peć ostaje `smelting`. Recepti taljenja
nose svoju vrstu, pa svaka peć traži samo svoje: visoka peć sirovo željezo, bakar i zlato (rude kao blokovi ne postoje kao
predmeti), dimilica svinjetinu i ovčetinu, sve za 100 tickova. Gorivo im gori upola kraće (`BlastFurnaceBlockEntity` i
`SmokerBlockEntity.getBurnDuration` dijele s dva, provjereno u bytecodeu), pa jedan ugljen i dalje istali osam predmeta.
Shift+klik i polje ulaza poštuju vrstu peći (`AbstractFurnaceMenu.canSmelt`), a prozor peći nosi ime bloka. Visoka peć
dok gori pušta samo dim na prednjoj stranici do 9 piksela iznad dna, dimilica dim 1.1 bloka iznad dna sredine; svaka u
desetini poziva svira svoj zvuk (`block.blastfurnace.fire_crackle`, `block.smoker.smoke`).

Svinja i ovca više nemaju ručno pisan plijen: `build_loot_tables.py` prepisuje tablice `entities/pig` i `entities/sheep`
s tablicama na koje upućuju (vuna po boji) u `LootTables/Entities`, a stvorenje pri smrti izvuče svoju tablicu
(`ACreatureBase::GetLootTableId`). Tablica plijena zato sada zna unos `loot_table`, uvjet o liku (`is_on_fire`, boja
ovce, ostriženost; zacarano napadačevo oružje nikad ne prolazi) i funkciju `furnace_smelt`; `enchanted_count_increase`
uz Looting 0 ne radi ništa. Svinja ispusti 1-3 sirove svinjetine, ovca 1-2 ovčetine i blok bijele vune umjesto starog
predmeta `Wool`. Ovce u igri su bijele i ne mogu se ostrići, a stvorenja ne gore, pa pečeno meso pri smrti ne ispada.

Pojednostavljeno: svinja nema Blueprint s modelom (`BP_Pig`), pa je u svijetu nema i svinjetina u igri nema izvor;
test provjerava plijen na samoj C++ klasi. Peć ne daje iskustvo, jer igra nema iskustva.

Provjera: `voxel.blasttest` (`[BLAST] test GOTOVO: neuspjelih provjera 0 -> OK`), 19 provjera: podaci, ikone, recepti
izrade i taljenja po vrsti, postavljanje i kopanje, visoka peć (ugljen 800 tickova, poluga nakon 100, osam bakrenih poluga
po ugljenu, ne pali se uz svinjetinu), dimilica (štap 50 tickova, hlađenje po dva, svinjetina nakon 100, ne pali se uz
željezo), Shift+klik, čestice i zvukovi, tablice svinje i ovce na 20000 izvlačenja (prosjek 2.0 svinjetine, 1.5 ovčetine,
točno jedna vuna, crna ovca crnu, ostrižena bez vune, goruća svinja pečenu) te ubijena svinja i ovca, i izložba.

Korak 7, dio 7c, gotov je: rezač kamena s prozorom recepata.

Rezač je blok s modelom iz jara i četiri smjera; postavlja se licem prema igraču kao glazirana terakota
(`StonecutterBlock.getStateForPlacement`). Obris i kolizija su stupac od 9 piksela iz dumpa (`Block.column(16, 0, 9)`),
a ne kutija oko modela, jer pila u modelu seže do vrha bloka. Generator prevodi recepte `stonecutting` iz jara: od 254
njih 131 ima sastojak i rezultat koje igra ima (ostali traže blokove Nethera, Enda i blokove koji još nisu dodani).
Igra ih slaže po id-u recepta, kao Minecraftov `RecipeManager`, pa kamen daje redom isklesane kamene cigle, ploču, stepenice
i zid od kamenih cigli, kamene cigle, kamenu ploču i kamene stepenice.

Rezač nema sadržaj bloka. Kao u `StonecutterMenu`, ulaz i rezultat pripadaju prozoru: inventar ih drži kao polja 46 i 47
dok je prozor otvoren, a pri zatvaranju se rezultat briše, a ulaz vraća igraču (ono što ne stane padne kraj njega).
Klik na gumb recepta postavi rezultat; druga vrsta predmeta u ulazu briše odabir, a više predmeta iste vrste ga ne dira.
Uzimanje rezultata troši jedan predmet ulaza i postavlja rezultat iznova. Pravila klika su Minecraftova (`Slot.tryRemove`):
puna ruka istog predmeta uzima cijeli rezultat ako stane, a desni klik praznom rukom uzme polovicu rezultata i svejedno
potroši cijeli predmet, pa se od kamena dobije jedna ploča umjesto dvije. Shift+klik na rezultat reže sve dok ima ulaza
i dok rezultat stane u inventar (od kraja, hotbar prvi), a dio koji ne stane padne kraj igrača. Shift+klik iz inventara
šalje u ulaz samo predmet koji rezač prima, ostalo ide između glavnog dijela i hotbara. Dvostruki klik ne skuplja iz
rezultata. Zvuk rezanja (`ui.stonecutter.take_result`) svira na bloku najviše jednom po ticku, a klik na gumb recepta
(`ui.stonecutter.select_recipe`) bez položaja u svijetu.

Prozor (`UStonecutterScreenWidget`) slaže `StonecutterScreen`: mreža od četiri stupca i tri vidljiva reda gumba 16x18
piksela od (52, 14), klizač 12x15 u stazi od 54 piksela, kotačić miša pomiče za red, a vučenje klizača računa položaj kao
Minecraft. Sličice gumba i klizača uvozi Tools > MinecraftClone > Import Furnace u `/Game/UI/Stonecutter`.

Pojednostavljeno: pila u Minecraftu ima animiranu teksturu (tri sličice, jedna po ticku); igra kod svih animiranih
tekstura zasad uzima prvu sličicu (BACKLOG 0h). Prozor nema opise predmeta pod mišem, kao ni ostali prozori.

Provjera: `voxel.stonecuttertest` (`[STONECUTTER] test GOTOVO: neuspjelih provjera 0 -> OK`), 22 provjere: podaci,
obris i kolizija, recept i plijen, broj i redoslijed recepata, postavljanje, odabir, uzimanje lijevom, desnom i punom
rukom, zvuk po ticku, dvostruki klik, promjena ulaza, Shift+klik na rezultat, iz inventara, iz ulaza i s punim
inventarom, zatvaranje te prozor kroz lik (klik na gumb, kotačić, klizač, povrat ulaza).

Korak 7, dio 7d, gotov je: kompostište i tegle.

Kompostište ima devet razina (`ComposterBlock`). Desni klik predmetom koji se kompostira potroši jedan predmet i s
njegovom šansom podigne razinu; prazno kompostište naraste uvijek. Šanse su Minecraftove (`COMPOSTABLES`, lišće 0.3,
kriška lubenice 0.5, cvijeće 0.65, blok gljive 0.85): dump ih čita iz igre i generator ih upisuje u
`Generated/Compostables.json` za sve predmete koje igra ima. Puno kompostište (razina 7) ne prima ništa, a za 20 tickova
postane spremno (8) uz zvuk. Desni klik na spremno kompostište, bilo čime, izbaci jedno koštano brašno iznad bloka i
isprazni ga. Svako punjenje svira zvuk (uspješno ili ne) i diže deset iskri iznad sadržaja, s trajanjem 3 do 7 tickova.
Kolizija je dno od 2 piksela i četiri zida po dumpu, pa igrač može stati u kompostište. Razbijeno spremno kompostište
ispusti i brašno, po tablici plijena. Lijevak i komparator čekaju redstone.

Tegla prima biljku desnim klikom (`FlowerPotBlock`) i postaje jedan od 29 blokova tegle s biljkom; dump za svaku teglu
ispisuje biljku koju drži (`potted`). Puna tegla vraća biljku na klik praznom rukom ili predmetom koji ne ide u teglu, i to
ravno u inventar (što ne stane, padne kraj igrača). Kao u Minecraftu, klik na teglu nikad ne postavlja blok: prazna
tegla klik potroši i kad predmet ne ide u nju, pa se uz teglu gradi uz Shift. Oko-cvijet u tegli se otvara noću i zatvara
danju u nasumičnom ticku, bez vala prema susjedima. Paprat u tegli ima boju trave bioma. Razbijena tegla ispusti teglu i
biljku. Tegla se pravi od tri cigle, pa su uz nju došle gruda gline (glina ispušta četiri) i cigla, koja se peče iz grude.

Provjera: `voxel.composttest` (`[COMPOST] test GOTOVO: neuspjelih provjera 0 -> OK`), 22 provjere: podaci, tegle s
biljkom, šanse, recepti, plijen gline, postavljanje i kolizija, punjenje sa zvukom i iskrama, klik koji ide dalje,
punjenje do 7 i prijelaz u 8 nakon 20 tickova, plijen, vađenje brašna, postavljeno puno kompostište, udio uspjeha od
20000 pokušaja (lišće 0.3003, gljiva 0.8497), tegla s praznom rukom i zemljom, sadnja i vađenje svih 29 biljaka, sadnja
i vađenje kroz lik te oko-cvijet u tegli.

Korak 7, dio 7e, gotov je: police, gramofon i ukrasna posuda.

Polica (deset drva bez Nethera) ima tri polja (`ShelfBlockEntity`). Desni klik na prednju stranicu zamijeni cijelu hrpu
iz ruke s poljem pod nišanom (`ShelfBlock.swapSingleItem`): polje se bira po vodoravnoj točki pogotka, u tri jednaka
dijela, slijeva nadesno gledano s prednje strane (`SelectableSlotContainer.getHitSlot`). Prazna ruka uzima predmet,
predmet na prazno polje ga ostavlja, predmet na puno polje ih zamijeni; svaki slučaj ima svoj zvuk, a klik na prazno
polje praznom rukom ne radi ništa. Polica se postavlja licem prema igraču. Svojstva `powered` i `side_chain` postoje i
model ih prati, ali bez redstonea ostaju `false` i `unconnected`, pa nema zamjene cijelog hotbara. Predmete crta
`AShelfItemsActor` po `ShelfRenderer`u: mjerilo 0.25, pomak (polje - 1) * 0.3125 u stranu i 0.25 prema stražnjoj ploči,
sredina na pola visine; ravna slika gleda prema van, blok je okrenut za 180 stupnjeva (`on_shelf` iz `block.json`).
Izgled predmeta je isti kao kod dropa. Razbijena polica ispusti sebe i sve iz polja.

Gramofon je kocka s jednim poljem i svojstvom `has_record`. Ploča iz ruke ulazi (jedan komad) i svira; dump za svaki
predmet ispisuje pjesmu iz komponente `JUKEBOX_PLAYABLE`, a generator iz `data/minecraft/jukebox_song` upisuje zvuk,
trajanje, izlaz komparatora i opis u `Items.json` (`"jukeboxSong"`). Igra ima svih 21 ploča; nemaju izvor u svijetu, pa
leže u izložbi (red Y = 22). Pjesma traje svoje trajanje plus 20 tickova (`JukeboxSong.hasFinished`), svakih 20 tickova
iznad gramofona izleti nota (`NoteParticle`, boja po nasumičnoj visini tona) i nakon kraja ploča ostaje unutra. Zvuk se
čuje do 64 bloka s linearnim padom (`SimpleSoundInstance.forJukeboxSong`, glasnoća 4). Klik na gramofon s pločom, čime
god, izbaci ploču iznad bloka; razbijen gramofon također je izbaci. Iznad hotbara se tri sekunde vidi "Now Playing: ..."
s bojom koja se vrti (`Gui.setNowPlaying`). Chunk koji ode iz memorije ugasi zvuk; kad se vrati, pjesma se ne nastavlja
čuti, kao u Minecraftu. Izlaz komparatora i signal čekaju redstone.

Ukrasna posuda nema model u blockstates JSON-u: generator je slaže iz dva sloja `DecoratedPotRenderer`a iz dumpa, kao
škrinju, sa stranama bez krhotine (krhotine dolaze s arheologijom). Desni klik hrpom stavlja jedan komad unutra dok je
posuda prazna ili ima isti predmet i nije puna; zvuk punjenja je viši što je posuda punija (0.7 + 0.5 * punoća), iz
posude se digne sedam oblaka prašine (`DustPlumeParticle`, sličice dima) i posuda se zaljulja. Druga vrsta ili prazna
ruka daju zvuk neuspjeha i drugo ljuljanje. Ljuljanje je zakret instance (ili fokusiranog actora) oko donje sredine po
formulama renderera, 7 odnosno 10 tickova. Posuda se postavlja okrenuta u smjeru pogleda. Razbijena rukom ispusti sebe i
sadržaj; alatom iz oznake `breaks_decorated_pots` (krampe, sjekire, lopate, mačevi, buzdovan) se prvo razbije
(`cracked`), zvuči kao razbijena posuda (`SoundType.DECORATED_POT_CRACKED`, `"crackedSoundGroup"`) i ispusti četiri
cigle. Tablice plijena za to koriste unos `dynamic` (`sherds`), koji igra sada razumije.

Pjesme ploča zauzimaju oko 214 MB u `Content/Audio/Events`, jer Unreal pri uvozu sprema nekomprimirani izvor. Zato nisu u repou (`.gitignore`); uvoze se lokalno naredbom Import Block Sounds.

Provjera: `voxel.shelftest` (`[SHELF] test GOTOVO: neuspjelih provjera 0 -> OK`), 20 provjera: podaci, ploče, recepti,
postavljanje i polja po točki pogotka (obje strane), zamjena, uzimanje i ostavljanje sa zvukovima, prikaz predmeta,
lom police, umetanje ploče i natpis, 3581 tick pjesme sa 179 nota, izbacivanje, lom gramofona koji svira, punjenje
posude (zvuk, oblaci, ljuljanje), nagib ljuljanja po formuli (0.80 i 3.09 stupnjeva), puna posuda, lom rukom i krampom.

Korak 7, dio 7f, gotov je: stvaratelj mobova i jaja za stvaranje. Time je gotov cijeli korak 7.

Stvaratelj je kocka s izrezanim pikselima (Minecraftov model `cube_all_inner_faces` ima i unutarnje plohe sa
zrcaljenim UV-om, što daje isto što i dvostrani masked materijal). Ne sakriva susjede, svjetlo prolazi kao kroz lišće,
kopa se krampom 7.5 s i ne ispušta ništa. Sadržaj bloka nastaje kad se blok postavi i nosi vrstu stvorenja i brojače
iz `BaseSpawner`a sa zadanim vrijednostima: kašnjenje 20, pa 200 do 799 tickova, četiri pokušaja po ciklusu, domet
stvaranja 4 bloka, najviše šest stvorenja iste vrste u kocki stvaratelja proširenoj za 4, igrač bliže od 16 blokova.
Prazan stvaratelj samo odbrojava. Jaje na stvaratelju mu zada vrstu i potroši se; jaje drugdje stvori stvorenje na
kliknutom bloku ili do njega, s visinom po koliziji kao `EntityType.getYOffset` (na ploči stoji na ploči).

Pokušaj stvaranja ponavlja `serverTick`: nasumično mjesto u dometu (visina od bloka ispod do bloka iznad), kutija
stvorenja ne smije sjeći kolizijsku kutiju bloka, pa pravila mjesta po vrsti. Ovca traži travnati blok ispod i svjetlo
veće od 8 (`Animal.checkAnimalSpawnRules`). Zombi traži svjetlo blokova 0 (`Monster.isDarkEnoughToSpawn` s
Overworldovim `monster_spawn_block_light_limit` 0). Po odluci 5 svjetlo neba ne postoji, pa vrijedi samo svjetlo
blokova: stvaratelj zombija radi u svakoj mračnoj prostoriji, i na površini. Slijede brojanje stvorenja iste klase,
`getWalkTargetValue` i provjera da u kutiji nema mora ni drugog lika. Svako stvorenje donese 20 dima i plamena oko
stvaratelja i 20 oblaka oko sebe (`ExplodeParticle`, iste sličice kao dim). Ciklus u kojem ništa ne nastane ne mijenja
kašnjenje, pa stvaratelj pokušava svaki tick.

Klijentski dio (`clientTick`) dok je igrač blizu svaki tick pusti dim i plamen unutar kaveza i vrti stvorenje za
1000 / (kašnjenje + 200) stupnjeva / 10. Stvorenje u kavezu je `ASpawnerDisplayActor`: mesh, materijali i animacija iz
Blueprinta stvorenja, mjerilo 0.53125 podijeljeno najvećom dimenzijom (zombi 0.2724, ovca 0.4087), nagib 30 stupnjeva
unatrag i svjetlo baklji iz ćelije stvaratelja. Dimenzije i kategoriju stvorenja dump čita iz `EntityType` jajeta
(`"spawnEgg"` u `Items.json`). Jaja nemaju izvor u igri, pa leže u izložbi iza ploča.

UE-ov `CharacterMovement` lik pri stvaranju odmah spusti na pod ispod sebe ako je blizu (`AdjustFloorHeight`), dok
Minecraftovo stvorenje padne tek u svom ticku. Mjesto koje stvaratelj zada je Minecraftovo.

Provjera: `voxel.spawnertest` (`[SPAWNER] test GOTOVO: neuspjelih provjera 0 -> OK`), 21 provjera: podaci bloka i
jaja, sadržaj pri postavljanju, prazan stvaratelj, jaje na stvaratelju, razdioba kašnjenja (20000 izvlačenja,
prosjek 499.7), stvaranje zombija u mraku do granice od šest, igrač izvan dometa, vrtnja i čestice, prikaz zombija i
ovce, baklja koja priječi zombija, ovca samo na travi uz svjetlo veće od 8, jaje na travu, na ploču i na bočnu
stranicu zida te lom bez plijena.

Korak 8 gotov je: fenjer i svjetiljka od bundeve. Svijeće su po odluci 4 prebačene među blokove koji čekaju
zdravlje, jer ih pali samo kresivo.

Fenjer prati `LanternBlock`. Stoji na sredini gornje stranice bloka ispod ili visi sa sredine donje stranice bloka
iznad (`canSurvive` preko `Block.canSupportCenter`), a pri postavljanju uzima prvi okomiti smjer s popisa
`getNearestLookingDirections` u kojem opstaje: gore znači viseći. Kliknuta stranica bira samo poredak, pa klik na bok
bloka uz pogled malo dolje proba prvo stojeći, a ako ispod nema oslonca, viseći. Bez oslonca otpada i ispusti sebe.
Svijetli 15 u oba stanja, svjetlo prolazi kroz njega, a obris i kolizija po stanju su dvije kutije iz dumpa.
Recept je osam grumena željeza oko baklje; s grumenom je došao i recept lanca te taljenje željeznih alata u grumen.
Svjetiljka od bundeve je izrezbarena bundeva sa svjetlom 15 i receptom iz jara.

Usput je popravljen oslonac na sredini stranice. Igra ga je uzimala po vrsti bloka, iz zadanog stanja, a u dumpu se
kod 126 vrsta igre mijenja sa stanjem: viseći fenjer ne drži ništa ispod sebe, a stojeći drži; vodoravni lanac ne
drži; donja ploča drži samo odozdo, gornja samo odozgo; stepenice i poklopci po polovici. Generator sada takvim
vrstama piše `"centerSupport"` po stanju, a baklja, fenjer, viseći znak i cvijet spora pitaju `CanSupportCenter`.

Provjera: `voxel.lanterntest` (`[LANTERN] test GOTOVO: neuspjelih provjera 0 -> OK`): podaci, obris po stanju,
recepti, postavljanje na pod, pod strop, na bok bloka i pogledom gore, oslonac na ogradi, lancu i ploči, otpadanje,
svjetlo (fenjer 15, tri bloka dalje 12, svjetiljka 15) i plijen.

Korak 9, dio 9a, gotov je: bakreni blokovi i oksidacija. Bakreni blok, rezani i isklesani bakar, rešetka, rezana
ploča i stepenice postoje u četiri stupnja oksidacije i s voskom (48 blokova), uz blok sirovog bakra i saće.

Bakar oksidira u nasumičnom ticku kao `ChangeOverTimeBlock.changeOverTime`: s vjerojatnošću 0.0569 blok pregleda
bakrene blokove do Manhattanove udaljenosti 4; manje oksidiran susjed zaustavlja promjenu, a inače blok prijeđe u
sljedeći stupanj s vjerojatnošću ((stariji + 1) / (stariji + isti + 1))² puta 0.75 za neoksidirani, odnosno 1 za
ostale. Bakar s voskom nije među susjedima koji se broje i ne oksidira. Stanje bloka prijeđe u novi blok po imenima
svojstava (`withPropertiesOf`), pa gornja ploča ostaje gornja, a stepenice zadrže smjer.

Sjekira prvo guli deblo, zatim struže jedan stupanj oksidacije, a na bloku s voskom skida vosak
(`AxeItem.evaluateNewBlockState`); guljenje sada svira `item.axe.strip`, kojeg dosad nije bilo. Saće daje vosak
(`HoneycombItem.useOn`) i troši se samo kad uspije. Tablice sljedećeg stupnja i voska dump čita iz samog
Minecraftovog koda (`WeatheringCopper.NEXT_BY_BLOCK`, `HoneycombItem.WAXABLES`), a obrnute tablice za struganje i
skidanje voska slaže registry. Svaka promjena pusti 3 do 5 čestica na svakoj stranici bloka
(`ParticleUtils.spawnParticlesOnBlockFaces`, 0.55 bloka od središta), kao Minecraftov `GlowParticle` sa sličicom
`glow`: narančaste za vosak, bijele za skidanje voska, zelenoplave za struganje, s trajanjem 10 do 39 tickova.
Čestica je sedma vrsta u nizu čestica blokova (`MI_ParticleGlow` iz Import Torch). Rešetka je u Minecraftu u sloju
CUTOUT, pa je kocka s izrezanim pikselima koja ne sakriva susjede i propušta svjetlo.

Saće daju pčele (odluka 8), pa leži u izložbi kod spawna. Predmet bez izvora u igri sada nosi oznaku `"showcase"` u
`Items.json` i sam dođe u red izložbe uz ploče i jaja; tako su u izložbu došli i kost, zelena i crna boja, za koje je
odluka 6 to predviđala, a dosad ih tamo nije bilo.

Usput je popravljena greška iz dijela 7e: niz komponenti čestica imao je pet mjesta za šest vrsta, pa je nota
gramofona pisala izvan niza. Niz sada ima mjesto za svih sedam vrsta.

Provjera: `voxel.coppertest` (`[COPPER] test GOTOVO: neuspjelih provjera 0 -> OK`), 8 provjera: podaci svih 48
blokova (stupanj, lanci u oba smjera, vosak, nasumični tick, kopanje), recepti (blok, poluge, rezani bakar, rešetka,
ploča, stepenice, sirovi bakar, vosak od saća i pet recepata rezača kamena), oksidacija bez susjeda u 40000 tickova
(0.0423 prema 0.0427 i 0.0569 prema 0.0569), uz susjede (manje oksidiran zaustavlja, udaljenost 5 i vosak se ne
broje, dva starija i jedan isti 0.0340 prema 0.0320), stanje nakon promjene, sjekira, saće i položaj, brzina i
trajanje čestica.

Korak 9, dio 9b, gotov je: bakreni oblici. Vrata, poklopci, rešetke prozora, lanci, fenjeri i škrinje postoje u četiri
stupnja oksidacije i s voskom (48 blokova), uz bakrenu baklju i bakreni grumen, sastojak lanca, fenjera i baklje.
Generator bakreni blok vodi kao njegov osnovni blok (`WeatheringCopperDoorBlock` kao `DoorBlock`), pa vrata, poklopci,
rešetke, lanci i fenjeri rade po pravilima iz koraka 4 i 8, a oksidacija, sjekira i saće po dijelu 9a.

Vrata oksidiraju samo donjom polovicom (`WeatheringCopperDoorBlock.randomTick`), a gornja je slijedi. U Minecraftu to
radi `DoorBlock.updateShape`: polovica prihvaća bilo koja vrata kao drugu polovicu i preuzme njihovo stanje i vrstu.
Igra je dosad tražila da druga polovica bude ista vrsta, pa bi promjena jedne polovice srušila vrata; sada pravilo
prati Minecraft, i u pravilu opstanka gornje polovice, koje igra pita na mjestu na kojem Minecraft zove updateShape.

Bakrena škrinja se spaja sa svakom bakrenom škrinjom (oznaka `copper_chests`). Nova polovica postavljena uz bakrenu
škrinju postane manje oksidirana od dvije, a ako vosak ima samo jedna, obje se gledaju bez voska
(`CopperChestBlock.getLeastOxidizedChestOfConnectedBlocks`); druga polovica zatim postane isti blok
(`CopperChestBlock.updateShape`). Oksidira samo lijeva ili jednostruka polovica, i samo dok je škrinja zatvorena
(`WeatheringCopperChestBlock.randomTick`). Sadržaj pri promjeni vrste ostaje, jer `shouldChangedStateKeepBlockEntity`
čuva sadržaj kad je nova vrsta također bakrena škrinja. Tekstura je po stupnju oksidacije, s voskom ista
(`Sheets.chooseMaterial`), a zvuk otvaranja i zatvaranja dump čita iz `ChestBlock.openSound` i `closeSound`: bakrena
škrinja ima svoj, a istrošena i oksidirana svoj zvuk.

Bakrena baklja je `TorchBlock` sa svjetlom 14 i česticom `copper_fire_flame` (dump čita `TorchBlock.flameParticle`), koja
se giba kao obični plamen jer obje stvara isti provider; razlikuje se sličica (`MI_ParticleCopperFlame` iz Import Torch,
osma vrsta čestice). U izložbi stojeća bakrena baklja stoji u redu, a na stupu ostaju zidne obične baklje.

Provjera: `voxel.coppershapetest` (`[COPPERSHAPE] test GOTOVO: neuspjelih provjera 0 -> OK`), 6 provjera: podaci 48
blokova, baklje i grumena, recepti iz jara, vrata (gornja polovica sama ne oksidira, donja oksidira i gornja je slijedi
sa smjerom, šarkom i otvorenošću, sjekira na gornjoj i saće na donjoj mijenjaju obje, otvaranje rukom), škrinje
(oksidirana i s voskom postanu bakrena dvostruka škrinja sa sadržajem, desna i otvorena ne oksidiraju, lijeva oksidira
s desnom, saće i sjekira na obje), oksidacija lanca, fenjera i rešetke sa stanjem i bakrena baklja (pod, zid, svjetlo,
zeleni plamen i dim).

Korak 9, dio 9c, gotov je: ametist i ukrasni blokovi. Ametistni blok, pupajući ametist, mali, srednji i veliki pupoljak,
grozd ametista, blok smole, cigle smole s pločom, stepenicama i zidom, isklesane cigle smole, grumen smole, kapljičnjak i
teška jezgra postoje u igri (15 blokova), uz krhotinu ametista i ciglu smole.

Pupajući ametist u nasumičnom ticku s vjerojatnošću 1/5 odabere jedan od šest smjerova (`BuddingAmethystBlock.randomTick`):
u zrak dođe mali pupoljak, a pupoljak koji gleda u taj smjer naraste u srednji, veliki pa grozd. Pupoljci i grozd su novo
ponašanje `AmethystCluster`: gledaju na kliknutu stranicu i opstaju dok blok iza njih ima čvrstu stranicu
(`AmethystClusterBlock.canSurvive`); obris i kolizija su po smjeru iz dumpa, a svjetlo 1, 2, 4 i 5. Grozd krampom ispušta
četiri krhotine, inače dvije, a pupoljci i pupajući ametist bez Silk Toucha ništa. Tablica grozda pita oznaku predmeta
`cluster_max_harvestables`, pa igra sada čita i oznake predmeta: generator ih piše u `Generated/ItemTags.json`
(`GAME_ITEM_TAGS`), a tablice plijena ih koriste u uvjetu `match_tool`.

Grumen smole je Minecraftov `MultifaceBlock`, isto ponašanje kao svjetlucavi lišaj, bez svjetla i bez širenja brašnom; svjetlo
propušta jer mu je lightBlock 1. Teška jezgra je model bez pravila postavljanja i opstanka (`HeavyCoreBlock` ima samo obris),
pa u `Blocks.json` nosi `"behavior": "None"`. Ostali blokovi su kocke ili postojeće ploče, stepenice i zidovi. Grumen
smole, teška jezgra i pupajući ametist nemaju izvor u igri (geoda, škripave srži i trial komora nema), pa ih ima samo izložba;
kapljičnjak se pravi od šiljastog kapljičnjaka, koji čeka, pa i on zasad nema recept.

Usput su ispravljena dva zastarjela očekivanja testova: visoka peć od dijela 9b ima pet recepata (bakreni alati u grumen), a
provjera modela u shapetestu prihvaća ponašanje None kad ga generator izričito navodi.

Provjera: `voxel.amethysttest` (`[AMETHYST] test GOTOVO: neuspjelih provjera 0 -> OK`), 10 provjera: podaci, obris po smjeru,
recepti (ametistni blok, zatamnjeno staklo, blok smole i natrag, cigle, isklesane, taljenje grumena), postavljanje (vrh, bok,
strop, ne na ogradu i lišće), otpadanje (grozd ispusti dvije krhotine, pupoljak ništa), rast u 30000 tickova (0.2017 prema
0.2, svaki smjer oko 1/30), stupnjevi do grozda, plijen, svjetlo i grumen smole (dvije stranice, brašno ne radi ništa,
otpadanje po stranicama).

Korak 9, dio 9d, gotov je: blok sluzi i paučina. Oba bloka postoje u igri, uz sluzavu kuglicu i konac. Sluzava kuglica
nema izvor (sluzi nema), pa leži u izložbi; konac ispušta paučina, pa sada postoje i recepti koji su ga čekali: bijela vuna
od četiri konca i skela.

Pravila kretanja žive u `UVoxelCharacterMovement`, koje sada imaju i stvorenja (`ACreatureBase` mu zadaje taj razred), pa
vrijede za igrača i za zombija jednako. Pod skele ostaje samo igraču, kao i dosad. Lik koji padne na sluz bez Shifta odskoči
(`SlimeBlock.updateEntityMovementAfterFallOn`, `bounceUp`): u Minecraftu se okomita brzina obrne, a otpor zraka 0.98 po ticku
smanjuje svaki sljedeći odskok. Igra nema Minecraftov otpor zraka, pa `MinecraftSlimeBounceHeight` po tickovima simulira pad
s iste visine i dizanje nakon obrata, a lik dobije brzinu koja ga digne točno toliko (s 8 blokova 5.16 bloka, s 5 blokova
3.53). Brzina sudara do 0.08 bloka po ticku ne podigne lika ni za jedan tick, pa stojeći lik ne poskakuje. Hod po sluzi ide
po `LivingEntity.travel` s trenjem 0.8 i `SlimeBlock.stepOn`, koji svaki tick pomnoži vodoravnu brzinu s 0.4 + |vy| * 0.2;
stojeći lik na sluzi svaki tick malo odskoči, pa mu se |vy| ustali na 0.08 * 0.98 / 1.98 i faktor je 0.408. Stalna brzina
hoda po sluzi je zato 0.272 brzine hoda; uz Shift stepOn ne vrijedi i lik ne odskače.

Trenje bloka je novo polje `friction` u `Blocks.json` (iz dumpa, kad nije 0.6), a hod po bloku s drugim trenjem ide istom
formulom: brzina po ticku je (v + A) * K, s A = 0.216 / trenje³ i K = trenje * 0.91. Zato i led koji igra već ima (zbijeni
0.98, plavi 0.989) sada kliže: do stalne brzine raste sporo i nakon puštanja klizi, po ticku zadržava 0.892 brzine. Po
običnom bloku hod je i dalje UE-ov.

Paučina nema kolizije; lik koji je u njoj (`WebBlock.entityInside`) pomak pomnoži s (0.25, 0.05, 0.25), a brzina mu se svaki
tick poništi (`Entity.makeStuckInBlock`, `Entity.move`). Pomak je zato ubrzanje jednog ticka: po tlu 0.1135 brzine hoda, u
zraku petina toga, a pad je stalan, 0.0784 * 0.05 bloka po ticku (7.84 UU/s). Mač i škare imaju pravilo `minesAndDrops`
za paučinu brzinom 15 (`ToolMaterial.applySwordProperties`, `ShearsItem.createToolProperties`): kopaju je 0.4 s i s njima
ispušta plijen, škare paučinu, mač konac; rukom i drugim alatom traje 20 s bez plijena. Sluz puca odmah.

Sluz je model od dvije kocke (vanjska i unutarnja) u prozirnom sloju, paučina križni model s obrisom pune kocke. Oba bloka
propuštaju svjetlo: generator za blokove s modelom sada piše `blocksLight` tek za lightBlock veći od 1, jer Minecraft oduzima
max(1, lightBlock), pa je lightBlock 1 isto što i zrak. Postojećim blokovima se time ništa ne mijenja.

Dropovi nisu dio ovog dijela: njihov pad u igri nije Minecraftov (stalna brzina 400 UU/s), pa ne odskaču od sluzi i ne
zapinju u paučini.

Provjera: `voxel.slimetest` (`[SLIME] test GOTOVO: neuspjelih provjera 0 -> OK`), 11 provjera: podaci (i trenje leda),
recepti (blok sluzi i natrag, vuna od konca, skela), kopanje i plijen paučine, igrač pada 8 blokova na sluz (516.2 UU prema
516.2), Shift (bez odskoka), hod po sluzi (163.5 UU/s prema 600 * 0.2724), led (hod i klizanje), hod kroz paučinu (68.1 UU/s),
pad kroz paučinu (-7.84 UU/s), zombi pada 5.2 bloka na sluz (352.9 UU) i zombi u paučini (-7.84 UU/s).

Korak 9, dio 9e, gotov je: zvono. Zvono se postavlja na pod, pod strop, na zid ili između dva zida
(`BellBlock.getStateForPlacement`): klik na gornju ili donju stranicu daje pod ili strop okrenut po pogledu igrača, klik na
bok daje zid okrenut prema kliknutom bloku, a dva zida kad drže oba susjeda na toj osi. Kad bok ne drži (bok ploče), zvono
stane na pod ako je ispod čvrsta stranica, inače visi sa stropa. Zvono na dva zida ne pada kad nestane jedan zid, nego
ostane visjeti o drugom, a zvono na jednom zidu prijeđe na dva kad se nasuprot pojavi zid (`BellBlock.updateShape`). Zvono
nema izvor u igri osim izložbe; recepta nema ni u Minecraftu.

Desni klik zazvoni samo po pravoj strani (`BellBlock.isProperHit`): ne odozgo ni odozdo i ne iznad 0.8124 visine bloka;
zvono na podu po osi svog okvira, zvono na zidu po drugoj vodoravnoj osi, a zvono sa stropa sa svake strane. Klik po drugoj
strani ide dalje kao i za svaki blok. Zvuk je `block.bell.use` glasnoćom 2. Tijelo se 50 tickova ljulja od strane udarca,
kutom sin(t / π) / (4 + t / 3) oko točke (8, 12, 8) (`BellBlockEntity`, `BellModel.setupAnim`), a novi udarac ga pokrene
iznova. Signal, prepad i projektili ne postoje u igri, pa ni njihova pravila zvona.

Okvir je Minecraftov model bloka, a tijelo dolazi iz entitetskog modela `BellModel` (dump ga ispisuje kao `bell_body`).
Kao kod škrinje, model bloka u mirovanju nosi i tijelo, a dok se ljulja blok je u stanju `shaking=true` (nije Minecraftovo),
okvir je bez tijela i tijelo crta `ABlockPartActor`. Renderer tijelo ne okreće po smjeru zvona, pa ga generator u modelu
svakog zakreta okvira okrene natrag. Generator usput svojstva kojih Minecraft nema (`lid`, `shaking`) proširi i u
`centerSupport`, inače bi stanja s njima ostala bez oslonca.

Provjera: `voxel.belltest` (`[BELL] test GOTOVO: neuspjelih provjera 0 -> OK`), 8 provjera: podaci, obris po stanju,
postavljanje (pod, strop, zid, dva zida, bok ploče, bez oslonca), zidovi (jedan i dva, otpadanje s plijenom), zvonjava po
strani, ljuljanje (smjer i kut ruba tijela, novi udarac, kraj nakon 50 tickova), lom dok se ljulja i plijen.

Korak 9, dio 9f, gotov je, a s njim i cijeli korak 9: glave mobova. Lubanja kostura, glava zombija, creepera i igrača postoje
kao predmeti, a svaka kao stojeći i zidni blok. Predmet je `StandingAndWallBlockItem` kao baklja i znak: klik na pod daje
stojeću glavu okrenutu licem prema igraču u jednom od 16 smjerova (`SkullBlock.getStateForPlacement`, `rotation` je segment
kuta pogleda, bez +180 kao kod znaka), a klik na bok bloka ili donju stranicu stropa daje zidnu glavu kad je u vodoravnom smjeru
pogleda susjed koji nije zamjenjiv (`WallSkullBlock.getStateForPlacement`: zrak i trava nisu zid, ali ne traži ni čvrstu
stranicu). Klik na pod uz zid daje stojeću glavu, jer je prvi smjer uvijek suprotan kliknutoj stranici. Glava nema uvjet
opstanka i ne otpada kad nestane pod ili zid. Svojstvo `powered` ostaje false, jer ga postavlja samo signal redstonea. Glave
nemaju izvor u igri osim izložbe (stojeća glava ondje gleda prema igraču, zidna se ne izlaže), a ispuste same sebe. Nošenje
na glavi čeka oklop, a lice za maskiranje od stvorenja čeka creepera i kostura.

Model crta `SkullBlockRenderer` iz `SkullModel` (dump ga ispisuje kao `skull_mob` i `skull_humanoid`): kostur i creeper samo
glavu s teksturom 64 x 32, zombi i igrač i šešir 0.25 piksela veći s teksturom 64 x 64; igrač ima zadanu kožu (`slim/steve`).
Generator model slaže pomakom, mjerilom (-1, -1, 1) i zakretom glave kao renderer, pa je zakret svakog stanja isti `yaw` kao
kod znaka. Ikona predmeta slijedi `SkullSpecialRenderer` (glava okrenuta za 180) i `template_skull` (pomak 3 piksela, mjerilo
1 umjesto 0.625 bloka), pa je lice slijeva kao u Minecraftovom inventaru. Kostur withera i piglin su Netherovi, zmaj Endov.

Provjera: `voxel.skulltest` (`[SKULL] test GOTOVO: neuspjelih provjera 0 -> OK`), 6 provjera: podaci, model (veličina, šešir,
smjer lica po stanju), obris, postavljanje (pod u dva smjera, bok, pod uz zid, strop sa zidom i s travom), opstanak bez poda i
zida, plijen.

Korak 10, dio 10a, gotov je: površina pustinje i obale. Obala je peti biom (`Beach` u `Biomes.json`, `"placement":
"coast"`), koji dobivaju stupci s kontinentalnošću između −0.19 i −0.11, istim pojasom koji spušta teren prema moru; na
uzorku 2048 x 2048 to je 8.3 % stupaca. Boje su ravnice, jer Minecraftova obala ima istu temperaturu i vlagu. Pustinja i
obala imaju tri sloja pijeska na vrhu, a ispod njih pješčenjak debljine `(int) map(surface_secondary, −1, 1, 0, raspon)`,
kao Minecraftov `StoneDepthCheck` sa `secondary_depth_range` (pustinja 30, obala 6; polja `deepBlock` i `deepDepthRange`).
Naš noise je fraktalni Perlin, a ne `NormalNoise`, i pokriva samo oko ±0.37, pa ga `SurfaceSecondaryGain` (2.7) rasteže
tako da percentili 1 i 99 debljine u pustinji budu 0 i 30. Pijesak iznad izdubljene ćelije postaje pješčenjak
(`ceilingBlock`, Minecraftov `stone_depth` ceiling), pa pijesak nigdje ne visi nad špiljom. Pod plitkim morem dno je
materijal bioma (`shallowWaterBlock`: zemlja, a u pustinji i na obali pijesak, s pješčenjakom ispod), kao Minecraftova grana
`water(-6)`; duboko dno ostaje šljunak. Pustinja i obala nemaju stabala. CRC terena u `[BIOME]` promijenio se jednom
(sada `2E13452F` za zadani seed), CRC bioma stupaca oko (0,0) nije.

Provjera: `voxel.worldtest` (`[WORLD] test GOTOVO: neuspjelih provjera 0 -> OK`), za sada 12 provjera dijela 10a: biomi,
raspodjela debljine pješčenjka na širokom uzorku, a za najbližu pustinju i obalu (7 x 7 chunkova) slojevi svakog
neizdubljenog stupca, najdeblji pješčenjak, pijesak nad zrakom, debla i dno pod plitkim i dubokim morem.

Dio 10b gotov je: diskovi pijeska, gline i šljunka na dnu pod vodom. `Scripts/build_underground_config.py` ih iz jara
upisuje u `Underground.json` kao `"disks"` (redom iz koraka underground_ores ravnice, odmah iza ruda), a generator ih
postavlja nakon nakupina ruda (`FUndergroundGenerator::ApplyDisks`). Pokušaji po chunku, polumjer, pola visine, meta i
pravilo pješčenjaka nad zrakom su doslovni iz `configured_feature` i `placed_feature`; postavljanje stupca je port
`DiskFeature.place`. Ishodište je ćelija iznad dna (`OCEAN_FLOOR_WG`), a disk nastaje samo ako je u njoj more. Biomski filtar
propušta sve, jer je svaki disk u svakom Minecraftovom biomu koji imamo. Disk prelazi rub chunka kao ruda: chunk računa
diskove sebe i osam susjeda fiksnim redom. Meta su zemlja i trava (glina: zemlja i glina), pa diskovi nastaju na plitkom
zemljanom dnu oceana i rubu kopna uz njega, a ne na pješčanom dnu obale ni na šljunku dubokog mora, kao u Minecraftu.
Na plitkom oceanu kraj spawna mjereno je 1.16 diska pijeska, 0.36 gline i 0.44 šljunka po chunku.

Provjera dijela 10b u `voxel.worldtest`: područje se generira i bez diskova, pa svaka razlika mora biti u krugu diska kojem je
stari blok meta, svaka ćelija mete u krugu mora se promijeniti, a ishodište mora biti voda tik iznad dna; svaka vrsta diska
mora nešto zamijeniti. Soak (rehash FAIL=0), cavetest i groundtest prolaze s diskovima.

Dio 10c gotov je: biljke na površini. `Scripts/build_vegetation_config.py` iz jara čita korak `vegetal_decoration` ravnice,
pustinje, obale, oceana i kamenih vrhova i upisuje `Content/Data/WorldGen/Vegetation.json`. Redoslijed je Minecraftov:
topološki poredak popisa svih bioma, sa svim stablima kao jednim čvorom, pa visoka trava i grm idu prije stabala, a cvijeće,
niska trava, suha trava, mrtvi grm i bundeva poslije njih. Gljive, šećerna trska, kaktus, grm s krijesnicama, morska trava i
alge su preskočeni s razlogom u skripti, a i svjetlucavi lišaj, jer je on `multiface_growth` po stijenama špilja, a ne
nakupina na površini; on ostaje otvoren. Generator (`FVegetationGenerator`) je port `placed_feature` lanca i
`RandomPatchFeature`: `noise_threshold_count` čita `BIOME_INFO_NOISE` (Minecraftov `SimplexNoise` s jednom oktavom i fiksnim
sjemenom 2345, prenesen po bytecodeu) na kutu chunka podijeljenom s 200, zatim rijetkost, nasumičan stupac u chunku, karta
visina i biom ishodišta, pa pokušaji s pomakom razlike dva broja. Svaki pokušaj traži zrak (morska voda nije zrak), blok ispod
iz uvjeta značajke i `canSurvive` biljke, isto pravilo koje igra koristi (`UBlockRegistry::PlantMayPlaceOn`); dvostruka biljka
traži zrak i iznad sebe i dobiva obje polovice. Cvijeće ravnice bira `noise_threshold_provider` preko našeg `NormalNoise`
s parametrima iz jara. Stablo zauzme mjesto biljke s oznakom `replaceable_by_trees` (bez lišća, da se stabla međusobno ne
mijenjaju), a dvostrukoj biljci nestane i druga polovica.

Dva odstupanja su nužna zbog generacije po chunku. Karta visina ishodišta je funkcija stupca (tlo kroz ulaze u špilje, more
do razine mora i, za značajke nakon stabala, krošnje stabala 5x5 chunkova), pa ne broji biljke koje su prije postavile druge
nakupine; zato su obje karte visina iste. I pokušaji nakupine imaju vlastiti slučajni niz, da chunk koji tuđu nakupinu
preskače jer do njega ne seže ne pomakne niz sljedećoj.

Provjera dijela 10c u `voxel.worldtest`: raspon `BIOME_INFO_NOISE` (−0.998..0.998, ispod −0.8 na 2.2 % kutova chunkova), a
za ravnicu, unutrašnjost pustinje i obalu (7 x 7 chunkova) usporedba s istim područjem bez biljaka: svaka razlika mora biti
biljka u ćeliji koja je bila zrak, na tlu koje biljka podnosi, izvan mora, s cijelom dvostrukom biljkom. Ravnica mora imati
nisku i visoku travu, grm i cvijeće, pustinja mrtvi grm i suhu travu. U ravnici oko spawna izmjereno je po chunku 47 ćelija
niske trave, 8.3 ćelije visoke trave, 1.65 grma i oko 1.7 cvijeta; generacija 49 chunkova s biljkama traje kao i bez njih
unutar šuma (45 i 39 ms).

Dio 10d gotov je: ametistne geode, čime je korak 10 zatvoren. Glatki bazalt je nova kocka (`build_block_data.py`, korak
`step10`; audit ga više ne vodi kao Netherov blok), s teksturom, tablicom plijena i receptom taljenja iz bazalta koji igra
već ima. `Scripts/build_underground_config.py` upisuje geodu u `Underground.json` kao `"geodes"`: rijetkost 1/24, visina
Z −121..−33, slojevi, pukotina, pupoljci i oznake `features_cannot_replace` i `geode_invalid_blocks` (samo blokovi koje igra
ima). Generator je port `GeodeFeature.place` (`FUndergroundGenerator::PlaceGeode`), a poziva se nakon slojeva kamena, prije
nakupina ruda. Tri ili četiri točke s pomakom 4-6 po svakoj osi, zbroj `1/√(d² + pomak) + noise` po točkama uspoređen s
pragovima slojeva, pukotina od tri točke na jednoj od četiri strane, noise `NormalNoise` iz sjemena svijeta s prvom oktavom
−4, i pupoljci okrenuti prema prvom praznom susjedu redom `Direction.values()` doslovni su. Točka u zraku (špilja, more ili
iznad tla) broji se kao nedopuštena, pa više od jedne odbacuje geodu.

Jedno odstupanje je nužno zbog generacije po chunku: geoda prelazi rub chunka, pa svaki chunk koji dodiruje računa cijelu
geodu. Minecraft slučajne brojeve ćelija (zamjenski sloj s pupajućim ametistom, hoće li ćelija dobiti pupoljak, vrsta
pupoljka) vuče redom obilaska, a kod nas su vezani uz položaj ćelije, da odluka bude ista u svakom chunku. Raspodjela je ista.

Provjera dijela 10d u `voxel.worldtest`: podaci (glatki bazalt, stanje pupoljka za svaki smjer), ishodišta na 64 x 64 chunka
(1 na 25.4 chunka uz očekivanih 24, Z u rasponu, 93 % ih postane geoda) i tri geode najbliže spawnu, generirane s geodama i
bez njih: svaka razlika mora biti u kocki neke geode, svaki pupoljak na svom mjestu i okrenut od pupajućeg ametista iza sebe,
a pupajući ametist je 8 do 11 % unutarnjeg sloja (Minecraft 8.3 %). Chunkovi s geodom generiraju se oko dvostruko dulje
(3 x 3 chunka 13-15 ms prema 7 ms).
