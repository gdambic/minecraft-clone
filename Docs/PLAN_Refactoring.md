# Plan: refaktoriranje prema UE i OOP obrascima

Status: u radu. Koraci 1-9 su pushani, korak 10 je napisan.

## Cilj

Kod ima 61 000 redaka u 206 datoteka. Igra radi i svaka funkcionalnost ima headless test, ali je dodavanje novog
bloka, predmeta ili stvorenja sve skuplje: novo ponašanje traži izmjene u više datoteka, a gotovo sve završi u jednoj
klasi. Cilj je raspodijeliti kod po odgovornostima tako da novi blok, predmet, prozor ili stvorenje bude nova klasa uz
jednu registraciju, bez promjene postojećih. Ponašanje igre se ne mijenja ni u jednom koraku, osim dva popravka
navedena u koraku 1.

Svaki broj u ovom planu dobiven je pretragom koda ili asseta. Imena Minecraftovih klasa i metoda provjerena su u
mappingsima za 1.21.11, a redoslijed faza ticka u bytecodeu `ServerLevel.tick` (javap).

## Što je danas dobro i ostaje

Generacija svijeta (`FChunkGenerator`, `FCaveGenerator`, `FUndergroundGenerator`, `FVegetationGenerator`) su čiste
funkcije seeda i koordinata. Worker dobiva kopiju parametara i dijeljeni red za rezultat, ne dira actore ni UObjecte,
a zastarjeli rezultat prepoznaje po broju zahtjeva. Podaci za generator biljaka grade se iz registra na game threadu,
prije slanja na worker. To je ispravan model i ne mijenja se.

Blokovi i predmeti su opisani podacima (`Blocks.json`, `Items.json`), a `UBlockRegistry` i `UCraftingRecipeRegistry`
su `GameInstanceSubsystem`i, što je UE način za globalni servis. Teren se crta kao ISM instance po chunku, što je
obrazac Flyweight. Svijet drži tablice svojstava po vrsti bloka kao nizove (puna kocka, svjetlo, ponašanje), što je za
petlje svjetla i vizuala ispravan, podatkovno orijentiran raspored. Komponente chunka (ISM, ploha mora) drži živima
`OwnedComponents` svijeta, što je u kodu i zapisano. Timeri s lambdama hvataju slabe pokazivače (`WeakThis`,
`WeakWorld`), osim jednog slučaja navedenog niže.

Tablica plijena (`FLootTable`) parsira se jednom pri učitavanju u stablo uvjeta i funkcija, a pri lomu se samo
izvršava. To je obrazac Interpreter sa zatvorenim skupom vrsta, istim kao u Minecraftu.

Hijerarhija stvorenja (`ACreatureBase`, `AEnemyBase`, `AMobBase`) i AI preko Behavior Treeja odgovaraju UE-u. Oružja
žive u komponentama (`UBowComponent`, `UMaceComponent`), widgeti prozora imaju zajedničku osnovu
`UInventoryScreenWidget`, a promjene polja inventara stižu u UI kroz delegat `OnSlotChanged`.

## Što je izmjereno

### Svijet

`AVoxelWorld` je klasa s previše odgovornosti. Zaglavlje ima 2124 retka i 151 javnu metodu, a klasa je raspoređena u
40 datoteka `VoxelWorld*.cpp`. U njoj su streaming chunkova, vizuali, svjetlo, tickovi, sadržaj blokova, čestice,
snimač performansi, pravila 65 ponašanja blokova i testovi. Javni API miješa opće operacije (`GetBlockTypeAt`,
`SetBlockType`) s operacijama pojedinih blokova (`RingBellAt`, `ApplyBoneMeal`, `ApplyHoneycomb`, `UseSpawnEgg`,
`UseBlockWithStack`). Zaglavlje uključuje 55 datoteka, pa svaka izmjena u njemu znači ponovno prevođenje četvrtine
projekta.

`SetBlockType` u 54 retka redom zove šest sustava (sadržaj bloka, podaci, svjetlo, vizuali, tickovi, susjedi) i
promociju fokusiranog bloka u actor. Redoslijed je bitan i danas je ispravan, ali je skriven u jednoj funkciji.

Struktura chunka (`FVoxelChunk`) drži i podatke (vrsta, stanje, svjetlo, biom) i prikaz (ISM komponente po vrsti,
odsječke podzemlja, plohu mora, kutije za navmesh). Minecraft to razdvaja na `LevelChunk` i klijentski prikaz odsječka.

Svijet se traži na tri načina: `TActorIterator<AVoxelWorld>` na 54 mjesta (49 u konzolnim komandama u datotekama
svijeta, pet u klasama izvan njega: `BlockMiningComponent`, `BlockLightReceiverComponent`, `HotbarWidget`,
`VoxelCharacterMovement`, `VoxelNavigation`), `GetActorOfClass` u liku i dropu, i predani pokazivač u strijeli i luku.
Uz to postoji šest gotovo istih pomoćnih funkcija `FindVoxelWorld...`. `UBlockRegistry::Get` s provjerom na `nullptr`
poziva se 214 puta. Statičke pomoćne funkcije u `UInventoryComponent` (`CanItemBePlaced` i dvije pretvorbe vrsta) do
registra dolaze preko `GEngine->GameViewport`, na šest mjesta.

### Vrijeme igre

Igra nema jedan sat. Sedam brojača svaki za sebe iz `DeltaSeconds` broji tickove od 1/20 s: peći (s njim i
stvaratelj, preko istog `FurnaceTickAccumulator`), tickovi blokova, čestice, strijela, luk, zombi i prozor znaka.
Konstanta od 1/20 s napisana je zasebno u 11 datoteka. Vrijeme igre (`BlockTickCount`, Minecraftov `getGameTime`)
broji samo jedan od brojača.

Doba dana postoji dvaput i nije povezano. `AVoxelWorld::DayTime` broji tickove i po njemu se otvara oko-cvijet i
ravna komanda `voxel.time`. `ADayNightCycle::CurrentTime` broji sekunde puta `TimeScale` i po njemu se okreće nebo.
`voxel.time 13000` zato oko-cvijetu kaže da je noć, a nebo ostaje kakvo jest.

Minecraft ima jedan tick poslužitelja s fiksnim redoslijedom. Prema bytecodeu `ServerLevel.tick` u 1.21.11 redom
idu: vrijeme (`tickTime`), odgođeni tickovi blokova, tickovi tekućina, chunkovi (nasumični tickovi i stvaranje
stvorenja), događaji blokova, stvorenja i na kraju sadržaj blokova. Čestice i prozori tikaju u zasebnom ticku
klijenta. Ovdje redoslijed ovisi o redoslijedu tickanja actora u UE-u.

Buzdovan ima svoj brojač od 1/60 s. To je Terrarijin sat i ispravno je da ostane zaseban.

### Blokovi

Ponašanje bloka bira se `switch`em po `EBlockBehavior` na 11 mjesta (`CanBlockSurvive`, odgođeni i nasumični tick,
desni klik, spajanje, građevine, biljke) i usporedbom `Behavior == EBlockBehavior::...` na desetcima drugih, među
njima i u `AnimateBlock` (Minecraftov `animateTick`, koji bira čestice i zvuk po bloku). Novo ponašanje traži izmjenu
svakog od tih mjesta.

`FBlockDefinition` ima oko 60 polja, a velik dio pripada samo jednom ponašanju: zakretište poklopca škrinje,
zakretište zvona, parametri teksta znaka, sljedeći i prethodni stupanj oksidacije, inačica s voskom i bez, biljka u
tegli, alati koji razbijaju posudu, trajanje pritiska gumba, pravilo koštanog brašna, podloge biljke. U Minecraftu su
to parametri konstruktora podklase (`ButtonBlock` dobiva trajanje pritiska, `WeatheringCopperFullBlock` stupanj
oksidacije), a zajednička svojstva su u `BlockBehaviour.Properties`.

Stanje bloka se čita i piše kao tekst. `GetStatePropertyValue` i `WithStatePropertyValue` zovu se na 376 mjesta;
svaki poziv linearno traži svojstvo po imenu, vrati ili primi `FString` i uspoređuje tekst, i to i u tickovima.
Pogrešno napisano ime svojstva ne javi grešku, nego vrati prazan tekst. Uvjeti tablica plijena isto čuvaju svojstva
kao parove tekstova.

Tablice po vrsti bloka koje svijet drži (`FBlockTypeTables`: puna kocka, svjetlo, emisija po stanju, zakret po
stanju, model po stanju, ponašanje, nasumični tick) izvedene su iz registra, ali pripadaju `AVoxelWorld`, pa ih
ostali dijelovi ne mogu čitati. Minecraft takve vrijednosti predračuna po stanju bloka (`BlockStateBase` i njegov
`Cache`).

### Sadržaj bloka

`FBlockEntity` je jedna struktura sa svim poljima svih vrsta: polja spremnika, brojači peći, tekst znaka, gramofon,
ljuljanje posude i stvaratelj. Svaki sadržaj nosi sve to, iako koristi jedan dio. Minecraft ima podklasu po vrsti
(`FurnaceBlockEntity`, `SignBlockEntity`, `SpawnerBlockEntity`). Zato `AVoxelWorld::Tick` svaki frame zove pet
zasebnih funkcija (`TickFurnaces`, `SyncSignTexts`, `SyncShelfItems`, `SyncSpawnerDisplays`, `SyncJukeboxAudio`) koje
za sebe prolaze sadržaje ili svoje actore i provjeravaju vrstu i broj revizije. `BlockEntity.h` uključuje cijeli
`InventoryComponent.h` samo zbog strukture `FInventorySlot`.

### Registar i podaci predmeta

`UBlockRegistry` (1735 redaka) drži devet vrsta podataka: blokove, predmete, materijale i ekstrudirane meshove
predmeta, zvukove blokova i zvukove desnog klika, biome, oznake, tablice plijena, šanse kompostiranja i biljke u
tegli. Podaci igre i asseti za prikaz su u istoj klasi. Funkcije `GetAllBlockDefinitions` i `GetItemDefinitionCopy`
vraćaju kopije; `GetMaxStackSize` u inventaru kopira cijelu definiciju predmeta pri svakom pozivu.

`FItemDefinition` uz opća polja ima polja pojedinih predmeta (gorivo, boja teksta znaka, pjesma ploče, jaje za
stvaranje, jačina luka, šteta strijele, tekstura projektila), a podaci alata i oružja su tablice u C++-u
(`ToolData.cpp`, `WeaponData.cpp`). Minecraft od 1.20.5 opisuje predmet komponentama podataka; u 1.21.11 postoje
`DataComponents.TOOL`, `WEAPON`, `ATTRIBUTE_MODIFIERS`, `JUKEBOX_PLAYABLE` i `MAX_STACK_SIZE`.

### Desni klik i predmeti

`AFirstPersonCharacter::PlaceBlock` ima 163 retka i ručno pisan lanac od jedanaest koraka: prozor bloka, znak, polica
i gramofon, kompostište i tegla, zvono, poluga i gumb, koštano brašno, saće, jaje za stvaranje, predmet na blok i tek
onda postavljanje. Provjera "Shift s predmetom preskače blok" ponavlja se četiri puta. Minecraftov
`ServerPlayerGameMode.useItemOn` za isto ima tri poziva: `useItemOn` bloka, `useWithoutItem` bloka i `useOn`
predmeta. Provjere `EItemType::BoneMeal` i `EItemType::Shears` raspršene su po desetak datoteka svijeta, a lik zna za
svako oružje posebno (`UBowComponent::IsBow`, `UMaceComponent::IsMace`).

### Stvorenja i šteta

Vrsta stvorenja se iz imena dobiva tvrdo upisanim uvjetima (`GetCreatureClass`: "zombie" vraća `ZombieClass`,
"sheep" i "pig" traže podklasu u `MobSpawns`). Minecraft ima registar `EntityType` s tvornicom, dimenzijama i
tablicom plijena.

`ACreatureBase::TakeDamage(float)` skriva istoimenu virtualnu funkciju `AActor::TakeDamage` (C++ skrivanje imena), a
šteta ne nosi izvor. Lik igrača nema zdravlje, pa je napad zombija na igrača u kodu zakomentiran. Minecraft štetu
opisuje s `DamageSource` (vrsta, napadač, projektil).

### Inventar, prozori i lik

`UInventoryComponent` (1684 retka) uz 36 polja igrača vodi i izradu, peć, škrinju i rezač kamena: polja svakog
prozora, pravila polja, Shift+klik i uzimanje rezultata, i za to drži referencu na `AVoxelWorld`. Pravila povlačenja
mišem (razdioba po poljima) i dvoklika žive u widgetu `UInventoryScreenWidget`, a u Minecraftu su u
`AbstractContainerMenu.doClick`. Widget je tako i prikaz i logika.

`AFirstPersonCharacter` (1501 redak) uz kretanje vodi ciljanje bloka, postavljanje, napad, let, penjanje, stvaranje i
otvaranje svih prozora i način unosa za UI. Prozor se bira `switch`em po `EBlockInteraction` u liku, pa lik mora znati
za svaku vrstu prozora; u Minecraftu blok vrati `MenuProvider`, a ekran za vrstu menua nađe `MenuScreens.register`.
Po UE konvenciji UI pripada kontroleru ili HUD-u, a `AFirstPersonPlayerController` danas ima 69 redaka i postavlja
samo mapiranje unosa.

Let i penjanje dijele način kretanja `MOVE_Flying` i razlikuju se zastavicama (`bCreativeFlying`, `bClimbing`), a
prijelaze između njih odlučuje lik. UE za to ima vlastite načine kretanja (`MOVE_Custom`).

Fokusirani blok je actor (`ABlock`), koji `PromoteToActor` stvori umjesto ISM instance. Prema
`PLAN_InstancedStaticMesh.md` actor je nosio obrub, napredak kopanja i drop. Obrub danas crta `UBlockOutlineComponent`
po položaju, kopanje vodi `UBlockMiningComponent`, pukotinu `UBlockCrackComponent`, a lik od actora čita samo položaj
i vrstu bloka. `ABlock` ima 78 redaka; opis u CLAUDE.md ("destruction system, drop spawning") je zastario.

### Asseti i konfiguracija

Putanje asseta napisane su kao tekst (`TEXT("/Game/...")`) 41 put u 14 datoteka, a sinkrono učitavanje
(`LoadObject`, `TryLoad`, `LoadSynchronous`) postoji na 37 mjesta, među njima i pri svakom pokupljanju dropa i
strijele. UE za to ima `UDeveloperSettings` sa soft referencama, koje se vide u Project Settings.

Veličina bloka definirana je na četiri mjesta: `AVoxelWorld::BlockSize` (svojstvo koje se može mijenjati u editoru),
`ABlock::BlockSize`, `UCombatLibrary::BlockSizeUU` i `AFallingBlock::BlockSizeUU`, a doslovno `100` za blok piše se još
u dropu, buzdovanu, pokretu lika i zombiju. Kad bi netko u editoru promijenio `BlockSize`, ta mjesta bi ostala na 100.

Od 495 poziva `UE_LOG` njih 434 ide u `LogTemp`. Svih 200 datoteka je u jednoj mapi `Voxel/`.

### Testovi i pomoćni kod

Igra ima 53 test komande. Njih 46 je u datotekama svijeta kao metode `AVoxelWorld` (49 test metoda u zaglavlju), a
ostale su u `Zombie.cpp`, `MaceComponent.cpp`, `ItemDrop.cpp`, `BlockMiningComponent.cpp`, `CombatLibrary.cpp` i
`BlockSoundLibrary.cpp`. Testovi zauzimaju oko pola datoteka u kojima su: u `VoxelWorldBell.cpp` test počinje u retku
323 od 647, u `VoxelWorldFurnace.cpp` u 365 od 815, u `VoxelWorldCopper.cpp` u 251 od 827. Pomoćni kod je prepisan:
lokalna lambda za provjeru (`Check` ili `Expect`) postoji 49 puta, a gašenje procesa nakon testa 53 puta. Lik ima
pet metoda `Set...InputForTest`.

### Mrtvi i dijagnostički kod

Pretraga koda i asseta ne nalazi korisnike za: klase iz UE predloška (`AMinecraftCloneCharacter`,
`AMinecraftCloneGameMode`, `AMinecraftClonePlayerController`) zajedno s Blueprintima predloška koji ih nasljeđuju
preko redirecta `TP_ThirdPerson*` u `DefaultEngine.ini` (`BP_ThirdPersonCharacter`, `BP_ThirdPersonGameMode`,
`BP_ThirdPersonPlayerController` u `Content/ThirdPerson/Blueprints/`; ni mapa ni konfiguracija ne upućuju na
`BP_ThirdPersonGameMode`, a on je jedini korisnik ostala dva),
`UBlockInventoryWidget` i `UBlockInventoryItemWidget` s `WBP_BlockInventory` i `WBP_BlockInventoryItem`,
`AEnemySpawnPoint` s `BP_EnemySpawnPoint` (nije postavljen ni u jednoj mapi), `WBP_FullInventory_BACKUP` te
`FItemData`, `UInventoryComponent::GetItemData` i `DT_ItemData` iz vremena prije JSON registra.

`AEnemyAIController::OnPossess` svakom zombiju pokrene timer od 2 s s dijagnostikom (`DEBUG:` linije u logu) i
izravnim `MoveToActor` prema igraču, mimo Behavior Treeja. Lambda hvata sirovi `this`; timer vezan uz lambdu ne briše
se kad se kontroler uništi, pa ako zombi umre u te dvije sekunde i GC prođe prije isteka, poziv ide na oslobođenu
memoriju. To je jedino takvo mjesto u kodu.

## Obrasci koje uvodimo

**Ponašanje bloka: Strategy po Minecraftovoj klasi `Block`.** Svaka vrsta bloka dobiva instancu klase ponašanja,
kao što u Minecraftovom registru svaki blok ima svoj objekt `Block`. Osnova ima virtualne metode koje Minecraft ima
na `Block` i `BlockBehaviour`: može li blok opstati, stanje pri postavljanju, promjena oblika kad se promijeni susjed,
`useItemOn` i `useWithoutItem`, odgođeni i nasumični tick, `animateTick` (čestice i zvuk), lom i stvaranje sadržaja
bloka. Za svaku metodu osnova ima podrazumijevano ponašanje. Podklasa po ponašanju prati jednu klasu iz jara
(`BellBlock.useWithoutItem` postaje metoda ponašanja zvona), a polja koja pripadaju samo jednom ponašanju prelaze iz
`FBlockDefinition` u tu podklasu, kao parametri konstruktora u Minecraftu. Instanca ponašanja nema promjenjivo
stanje: sve što se mijenja živi u ćeliji ili u sadržaju bloka, pa je sigurno čitati je i s worker threada.

**Stanje bloka: tipizirana svojstva i predmemorija po stanju.** Ručka svojstva po Minecraftovom `Property<T>` (ime se
pri učitavanju pretvori u indeks), a vrijednosti koje se čitaju u vrućim petljama (puna kocka, svjetlo, emisija,
zakret, model) predračunaju se po stanju, kao `BlockStateBase.Cache`. Tablice iz `FBlockTypeTables` sele iz svijeta
uz registar i ostaju nizovi, pa raspored podataka ostaje podatkovno orijentiran.

**Sadržaj bloka: polimorfna hijerarhija po Minecraftovom `BlockEntity`.** Osnova drži položaj i vrstu, a podklase
(spremnik, peć, znak, gramofon, posuda, stvaratelj) svoja polja. Podklasa koja tika ima svoj tick (Minecraftov
`BlockEntityTicker`), a podklasa s prikazom javlja promjenu, pa prikaz ne provjerava reviziju svaki frame. Sadržaj
stvara ponašanje bloka (`EntityBlock.newBlockEntity`), što je obrazac Factory Method.

**Jedan sat igre: Game Loop s fiksnim korakom.** `UTickableWorldSubsystem` broji tickove od 1/20 s i u svakom ticku
pokreće faze redom kao `ServerLevel.tick`: vrijeme igre i doba dana, odgođeni tickovi blokova, nasumični tickovi,
stvorenja i projektili, sadržaj blokova. Iza toga ide faza klijenta (čestice, prozori). Klase s vlastitim brojačem
prijavljuju se u svoju fazu (obrazac Update Method). Doba dana je jedno i nebo ga čita. Interpolacija prikaza između
tickova (danas u zombiju i stvaratelju) čita udio ticka iz sata. Buzdovan zadržava svoj Terrarijin sat od 60 Hz.

**Ponašanje predmeta: Strategy po Minecraftovoj klasi `Item`, podaci kao komponente.** Metode `UseOn` (klik
predmetom na blok) i `Use` (klik u zrak). Koštano brašno, saće, škare, sjekira, jaje za stvaranje, luk i buzdovan
postaju podklase; luk i buzdovan pritom zovu svoje komponente na liku. Podaci predmeta postaju komponente po
Minecraftovim `DataComponents` (alat, oružje, pjesma ploče, jaje, luk, strijela), pa `FItemDefinition` drži samo
opća polja i komponente koje predmet ima. Alati i oružja dobivaju komponente iz jara kroz `minecraft_data.py`, a
`ToolData.cpp` i `WeaponData.cpp` nestaju. Desni klik lika postaje Minecraftov `useItemOn`: `useItemOn` bloka, pa
`useWithoutItem` bloka, pa `useOn` predmeta, s provjerom Shifta na jednom mjestu.

**Prozori: Template Method po Minecraftovom `AbstractContainerMenu`, s registrom ekrana.** Podklase `InventoryMenu`,
`CraftingMenu`, `FurnaceMenu`, `ChestMenu` i `StonecutterMenu`. Osnova vodi cijeli klik (`doClick`: držanje mišem,
razdioba povlačenjem, dvoklik skupljanja), a podklasa daje polja, pravila polja i `QuickMoveStack` (Shift+klik).
Ponašanje bloka na desni klik vrati opis prozora (Minecraftov `MenuProvider`), kontroler ga otvori, a widget za vrstu
menua nađe u registru, kao `MenuScreens.register`. Widget samo prikazuje menu i šalje mu klikove (model i prikaz
odvojeni). `UInventoryComponent` zadržava samo 36 polja igrača i ne zna za svijet.

**Pristup svijetu: sučelje po Minecraftovom `LevelReader` i `LevelAccessor`, kroz subsystem.** Sučelje za čitanje
(vrsta, stanje, svjetlo) i za pisanje (postavljanje bloka, zakazivanje ticka, sadržaj bloka). Ponašanja blokova i
predmeta ovise o sučelju, ne o `AVoxelWorld` i njegovoj 151 javnoj metodi. Do svijeta se dolazi kroz
`UWorldSubsystem`, UE način za servis vezan uz mapu.

**Promjena bloka: Mediator, ne Observer.** `SetBlockType` ostaje jedan koordinator s fiksnim redoslijedom.
Slušatelji multicast delegata nemaju zajamčen redoslijed, a svjetlo mora biti izračunato prije vizuala i sadržaj
bloka obrisan prije podataka. I Minecraftov `Level.setBlock` zove korake izravno. Koordinator samo postaje kratak jer
svaki korak pripada svom sustavu.

**Registri po vrsti podatka.** `UBlockRegistry` ostaje subsystem koji učitava podatke i drži zasebne kataloge
blokova, predmeta, zvukova, bioma, oznaka i tablica plijena (Facade prema ostatku igre), s pristupom po const
referenci umjesto kopija. Materijali i ekstrudirani meshovi prelaze u zasebnu predmemoriju za prikaz, a fiksne
putanje asseta u jedan `UDeveloperSettings` sa soft referencama. Uz to dolazi registar vrsta stvorenja po
Minecraftovom `EntityType`: ime, klasa (Blueprint), širina i visina, tablica plijena i je li pasivno.
`GetCreatureClass` postaje pretraga u registru (Factory).

**Šteta: `DamageSource` po Minecraftu.** Struktura s vrstom štete, napadačem i projektilom, i metoda `Hurt`
(Minecraftovo ime) umjesto `TakeDamage(float)`, pa se više ne skriva funkcija enginea. Zdravlje dobiva i igrač, kroz
istu metodu.

**Testovi: Template Method.** Zajednička osnova broji provjere, ispisuje `[OZNAKA] ... -> OK` i završnu liniju
`test GOTOVO: neuspjelih provjera N`, registrira konzolnu komandu i gasi headless proces. Test daje samo korake.
Izlaz u logu ostaje znak po znak isti, pa `Scripts/run_headless_tests.sh` i markeri iz CLAUDE.md vrijede i dalje.

## Koraci

Nakon svakog koraka i svakog dijela koraka pokreću se testovi koji pokrivaju izmijenjene datoteke
(`bash Scripts/run_headless_tests.sh <prefiks> $(python Scripts/affected_tests.py)`) i moraju dati iste rezultate kao
prije izmjene. Izmjena zajedničkog zaglavlja ili podataka igre time sama pokreće cijeli skup. Cijeli skup, s usporedbom
`[PERF]` linija soak testa, pokreće se jednom prije commita. Veliki koraci rade se u dijelovima, kao koraci 9a-9f plana
svih blokova.

**Korak 1: mrtvi kod, dva popravka i sitnice.** Brišemo klase i assete iz odjeljka o mrtvom kodu; prije brisanja
asseta svaki provjeravamo u Reference Vieweru u editoru. Dijagnostiku iz `AEnemyAIController::OnPossess` selimo u
test zombija, sa slabim pokazivačem i bez izravnog `MoveToActor`, i ispravljamo CLAUDE.md gdje opisuje `DEBUG:`
linije. Doba dana spajamo: nebo čita `DayTime` iz svijeta, pa `voxel.time` mijenja i nebo. Zadana duljina ciklusa
neba (90 + 600 + 90 + 420 s) jednaka je Minecraftovom danu od 24 000 tickova, ali ciklus neba počinje zorom, a
`DayTime` 0 je Minecraftovo jutro, pa se faze neba preslikavaju na Minecraftove granice dana i noći. Vrijednosti u
`BP_DayNightCycle` prije toga provjeravamo u editoru. Veličina bloka postaje
jedna konstanta (uz piksele po bloku i trajanje ticka) u zaglavlju konstanti, a svojstvo `BlockSize` u editoru
nestaje. `LogTemp` zamjenjuju kategorije po sustavu; markeri su u tekstu poruke, a skripte ne traže `LogTemp`, što je
provjereno. Ispravljamo opis `ABlock` u CLAUDE.md.

**Korak 2: testovi izvan igre.** Zajednička osnova testova, a testovi se sele u mapu `Tests/` i prevode se samo
izvan Shippinga. Konzolne komande ostaju istog imena. Test koristi javni API; gdje mu treba unutrašnjost, dobiva usko
`friend` pravo, ne javnu metodu. Pet metoda `Set...InputForTest` na liku zamjenjuje jedna ulazna točka za simulirani
unos. Ovaj korak ide rano jer su testovi mreža sigurnosti za sve ostale: dok su metode `AVoxelWorld`, svaka podjela
te klase ruši i njih.

**Korak 3: mape po domeni.** Datoteke iz `Voxel/` sele se u mape `World/`, `Generation/`, `Blocks/`, `Items/`,
`Inventory/`, `UI/`, `Entities/`, `Combat/` i `Tests/`. Selidba ne mijenja kod, osim include putanja. Ide prije
velikih koraka da nove klase odmah dobiju mjesto. Pri selidbi je dodana mapa `Player/` za lik i njegove komponente
(korak 13 ih ionako dijeli), a datoteke `VoxelWorld<Blok>.cpp` već sada idu u `Blocks/`, kamo ih korak 7 svejedno
smješta. Zaglavlja se i dalje uključuju samo po imenu, a nove mape su u `PublicIncludePaths`.

**Korak 4: tipizirana stanja i predmemorija po stanju.** Ručke svojstava; česta svojstva (`facing`, `half`, `axis`,
`powered`, `open`, `lit`, `type`) dobivaju konstantne ručke s vrijednostima kao enum. Nepoznato ime svojstva je greška
pri učitavanju. Prepisuje se svih 376 poziva i uvjeti tablica plijena. Tablice `FBlockTypeTables` sele iz svijeta uz
registar.

**Korak 5: sučelje svijeta i subsystem.** Sučelja za čitanje i pisanje svijeta i `UVoxelWorldSubsystem`.
`AVoxelWorld` ih implementira. Pretrage u pet klasa izvan svijeta, `GetActorOfClass` u liku i dropu, šest funkcija
`FindVoxelWorld...` i pristup registru preko `GEngine->GameViewport` prelaze na subsystem; konzolne komande ga dobivaju
kroz osnovu testova. Registar se dohvaća jednom i čuva. Pri izvedbi: sučelja su `IVoxelLevelReader` i
`IVoxelLevelAccessor` u `World/VoxelLevel.h`, a svijet se prijavljuje u subsystem u `PostInitializeComponents`, prije
svakog `BeginPlay`. Registar čuvaju svijet (`GetRegistry`), lik i kretanje lika; jednokratni pozivi (stvaranje meshova,
prozori) i dalje zovu `UBlockRegistry::Get`. Statičke pretvorbe iz `UInventoryComponent` su obrisane, pozivatelji pitaju
registar.

**Korak 6: jedan sat igre.** Subsystem sata s fazama po `ServerLevel.tick` i fazom klijenta. Sedam brojača prelazi na
njega jedan po jedan, a vrijeme igre i doba dana su njegovi. Testovi koji broje tickove (pad šljunka 17 tickova, peć
200 tickova po predmetu, gumb 20 tickova, ljuljanje zvona 50 tickova) provjeravaju da se ništa nije pomaknulo. Ide
prije ponašanja blokova da se njihovi tickovi odmah prijave u svoju fazu. Pri izvedbi: sat je `UGameClockSubsystem` u
`World/GameClockSubsystem.h`, običan `UWorldSubsystem` koji tickove broji u `FWorldDelegates::OnWorldPreActorTick`, a ne
`UTickableWorldSubsystem`. Tickable objekti u UE-u tikaju nakon svih actora, a ovako su tickovi odrađeni prije actora,
kao što je svaki stari brojač radio na početku svog `Tick`a, pa actori u istom frameu vide nove tickove i pripadni udio
ticka. Faze su odgođeni tickovi blokova, nasumični tickovi, entiteti (list kapljičastog lista, blokovi koji padaju,
zombi, strijela, napinjanje luka), sadržaj blokova (peć, stvaratelj, gramofon, poklopci, zvona) i klijent (natpis
"Now Playing", čestice, treptanje kursora na znaku). Nadoknada nakon zastoja je za sve 10 tickova po frameu; čestice su
prije imale 5. Testovi tick pomiču sa `StepServerTick` (sve faze osim klijenta), umjesto starog `StepBlockTick`.

**Korak 7: ponašanja blokova.** Osnova ponašanja i registar koji svakoj vrsti bloka pri učitavanju napravi instancu
po `behavior` iz `Blocks.json`, s njezinim parametrima. Svaki `switch` po `EBlockBehavior` i `AnimateBlock` postaju
virtualni pozivi, a operacije pojedinih blokova (`RingBellAt`, `UseBlockWithStack` i slične) izlaze iz javnog API-ja
svijeta. Ponašanja se sele skupinu po skupinu: oslonac (baklje, gumbi, poluge, ljestve, tepih), spajanje (ograde,
zidovi, ploče, stepenice), vrata i poklopci, biljke, spremnici, padajući blokovi, bakar, ostalo. Datoteke
`VoxelWorld<Funkcija>.cpp` postaju datoteke ponašanja u mapi `Blocks/`. Enum `EBlockBehavior` ostaje samo kao ključ za
odabir klase iz JSON-a. Pri izvedbi: osnova je `FBlockBehavior` u `Blocks/BlockBehavior.h` s Minecraftovim imenima metoda
(`CanSurvive`, `GetStateForPlacement`, `UpdateShape`, `SetPlacedBy`, `OnPlace`, `OnNeighborChanged`, `Tick`, `RandomTick`,
`AnimateTick`, `UseWithoutItem`, `CanBeReplaced`), a ponašanja dobivaju svijet samo kroz `IVoxelLevelReader` i
`IVoxelLevelAccessor`, koja su zato narasla za ono što su pravila tražila (oslonac stranice, zvukovi, čestice, slučajnost
tickova, padanje). Instancu po vrsti pravi `FBlockBehavior::Create`, a svijet je čita iz predmemorije stanja.
`UpdateShape` vraća vrstu i stanje, pa promjena vrste (bakrena škrinja) i lom (zrak) idu istim putem. Klase su
grupirane po Minecraftovim roditeljskim klasama u 21 datoteci (npr. `CrossCollisionBlock.h` za ograde, rešetke i zidove,
`ContainerBlock.h` za spremnike), a `VoxelWorldAmethyst.cpp` i `VoxelWorldFlatPlants.cpp` su obrisani. Pupajući ametist
dobio je vlastitu vrijednost `BuddingAmethyst` na kraju enuma. Nijedan `switch` po `EBlockBehavior` nije ostao izvan
testa građevina. U svijetu ostaju usporedbe vrste koje pripadaju kasnijim koracima: otvaranje spremnika, police, gramofon,
posuda i zvono (`UseBlockWithStack`, `RingBellAt`) čekaju korak 8, skela i smjer zidnog visećeg znaka pri postavljanju
korak 9, a sluz i paučina su pravila kretanja lika (korak 13). Koštano brašno i nagib kapljičastog lista pod likom
ostali su u svijetu.

**Korak 8: sadržaj bloka.** Polimorfna hijerarhija sadržaja, koju stvara ponašanje bloka. `FInventorySlot` seli u svoje
zaglavlje (Minecraftov `ItemStack`). Pet funkcija `Tick...` i `Sync...` iz `AVoxelWorld::Tick` prelazi u tick i prikaz
podklasa. Pri izvedbi: osnova `FBlockEntity` i podklase su u `Blocks/BlockEntity.h` (spremnik, škrinja, bačva, peć, gramofon,
posuda, znak, stvaratelj, zvono); UE se prevodi bez RTTI-ja, pa vrstu provjerava `CastBlockEntity<T>` po oznaci podklase.
Sadržaj pravi `FBlockBehavior::NewBlockEntity`, svijet ga drži kao `TUniquePtr`, a `FInventorySlot` je u
`Items/ItemStack.h`. Tick, ispadanje pri lomu i uklanjanje (Minecraftovi `BlockEntityTicker`, `preRemoveSideEffects` i
`setRemoved`) su virtualne metode, napisane u `BlockEntity.cpp` i `SpawnerBlockEntity.cpp` kroz sučelje svijeta, koje je
zato dobilo recepte, slučajnost stvaratelja i čestica, stvaranje stvorenja, sudar kutije, zvuk pjesme i predmet na
položaju. Prikaz (tekst znaka, predmeti na polici, stvorenje u kavezu, poklopac škrinje, tijelo zvona, ljuljanje posude)
gradi se samo za položaje koje je sadržaj javio (`SetChanged` -> `BlockEntityChanged`), kojima se promijenio blok ili čiji
je chunk dobio ili izgubio vizuale; svaki frame se samo vrte stvorenja u kavezima i animiraju poklopci, zvona i posude
koji se miču. Poklopac škrinje, broj igrača koji drže spremnik otvorenim i ljuljanje zvona prešli su iz zasebnih mapa
svijeta u sadržaj bloka, a desni klik police, gramofona i posude (`UseItemOn`) i zvona (`UseWithoutItem` s točkom pogotka)
u ponašanja; `UseBlockWithStack`, `RingBellAt`, `GetShelfHitSlot` i šest funkcija ticka i usklađivanja su obrisani. Znak
(`UseSignAt`) ostaje u svijetu dok korak 10 ne uvede otvaranje prozora iz ponašanja.

**Korak 9: ponašanja i komponente predmeta.** Osnova i podklase predmeta, komponente podataka i desni klik lika po
`useItemOn`, čime `PlaceBlock` od 163 retka postaje tri poziva. `minecraft_data.py` izvozi komponente alata i oružja iz
jara, a predmeti koji nisu Minecraftovi (kositar, bronca, lukovi) dobivaju svoje u `GAME_` dijelu skripte. Pri izvedbi:
skripte su prikovane na Minecraft 1.21.11 (`MINECRAFT_VERSION` u `minecraft_data.py`), jer od 26.1 Minecraft nema
mappingsa. `BlockDump` izvozi komponente `TOOL`, `WEAPON` i `ATTRIBUTE_MODIFIERS`, a `build_block_data.py` ih s klasom
predmeta (`behavior`) pise u `Content/Data/Generated/ItemComponents.json`, i za rucno pisane predmete; lukovi igre i
buzdovan imaju svoje u `GAME_ITEM_COMPONENTS`. Komponente su u `Items/ItemComponents.h` (`FToolComponent` s pravilima
po oznakama blokova, `FItemAttributeModifiers` s Minecraftovim `compute`), a stetu i brzinu napada daju atributi igraca
(1 i 4) s modifikatorima predmeta. Blok vise ne navodi klasu ni razinu alata: kopanje cita oznake `mineable/*` i
`incorrect_for_*_tool` iz `BlockTags.json`, za kositrenu rudu i vapnenac dopunjene u `GAME_TAG_MEMBERS`. Ponasanja
predmeta su `FItemBehavior` u `Items/ItemBehavior.h` (`UseOn`, `Use`, i `StartAttack`/`StopAttack` za buzdovan, sto
nije Minecraftovo) s podklasama sjekire, lopate, kostanog brasna, saca, jajeta, luka, buzdovana i `FBlockItem` za svaki
predmet koji postavlja blok. Skare nemaju vlastitu klasu: rezbarenje bundeve je `PumpkinBlock.useItemOn`, pa je bundeva
dobila ponasanje bloka `Pumpkin`. Kompostiste i tegla presli su u `UseItemOn`/`UseWithoutItem` svojih ponasanja, a
predmet koji blok vrati igracu ide kroz `GiveItemToPlayer`. Desni klik lika je `StartUseItem`: prozor bloka, znak (oba
cekaju korak 10), `AVoxelWorld::UseBlock` (useItemOn bloka, pa useWithoutItem kad blok vrati TRY_WITH_EMPTY_HAND, sve
preskoceno uz Shift i predmet), `UseOn` predmeta i na kraju `Use` u zrak.

**Korak 10: menui i prozori.** Izrada, peć, škrinja i rezač kamena izlaze iz `UInventoryComponent` u podklase menua,
a logika klika iz widgeta u osnovu menua. Stvaranje i otvaranje prozora prelazi iz lika u kontroler, s registrom
ekrana po vrsti menua. Indeksi polja od 46 nadalje ostaju isti, pa se testovi koji ih koriste ne mijenjaju. Pri izvedbi:
osnova je `FContainerMenu` u `Inventory/ContainerMenu.h` (polja igraca i prozora pod jednim indeksom, predmet u ruci,
klik, razdioba povlacenjem, dvoklik skupljanja, Shift+klik kroz `QuickMoveStack` podklase i zatvaranje `Removed`), a
podklase su `FInventoryMenu` i `FCraftingMenu` sa zajednickom mrezom u `FAbstractCraftingMenu`, `FFurnaceMenu`,
`FChestMenu` i `FStonecutterMenu`. Menu do svijeta dolazi kroz `IVoxelLevelAccessor` preko subsystema, a skrinja se
drzi otvorenom od konstruktora menua do zatvaranja, kao Minecraftov `ChestMenu`. `UInventoryComponent` ima samo 36
polja. Widget dobije menu pri otvaranju i salje mu klikove; mjerenje dvoklika i Shift+dvoklik ostali su u widgetu, kao
u `AbstractContainerScreen`. Prozor otvara ponasanje bloka iz `UseWithoutItem` preko sucelja `IMenuOpener` iz konteksta
klika: radni stol i rezac kamena dobili su ponasanja `CraftingTable` i `Stonecutter`, a polje `interaction` i
`EBlockInteraction` su obrisani. Znak je presao u `FSignBlock` (boja u `UseItemOn`, prozor za upis u `UseWithoutItem`).
`AFirstPersonPlayerController` je `IMenuOpener`: drzi registar ekrana po `EMenuType`, ekrane inventara i radnog stola
nalazi po putanji WBP-a (u koraku 11 prelaze u postavke), prebacuje unos i zatvara prozor kad `StillValid` padne ili
igrac ode dalje od 5 blokova. Udaljenost dvostruke skrinje mjeri se od desne polovice, a ne od kliknute. Novi raspored
unity builda otkrio je tri definicije prepisane u dvije datoteke; spojene su (`ComposterFullLevel`,
`VoxelConstants::TouchEpsilon`, smjerovi povijuse u `IsClimbableAt`).

**Korak 11: registri, stvorenja i šteta.** `UBlockRegistry` se dijeli na kataloge i predmemoriju za prikaz, putanje
asseta prelaze u `UDeveloperSettings`. Uvodi se registar vrsta stvorenja iz podataka, a `GetCreatureClass` i podaci
jajeta čitaju iz njega. `TakeDamage(float)` postaje `Hurt` s `DamageSource`. Pri izvedbi: registar je fasada
nad katalozima `FBlockCatalog` (definicije, oznake, veze s predmetima, tegle, bakar), `FItemCatalog` (definicije,
oznake predmeta, kompostiranje), `FSoundCatalog` (sound grupe, zvučni događaji, zvukovi desnog klika i učitani
zvukovi), `FBiomeCatalog`, `FLootTableCatalog` i `FEntityTypeCatalog`. Učitavanje je ostalo u registru, koji je
prijatelj kataloga; česti upiti su metode registra, a cijeli katalog daju `GetBlocks()`, `GetItems()` i ostali.
Kopije `GetAllBlockDefinitions`, `GetItemDefinitionCopy`, `GetAllItemDefinitions`, `GetBlockDefinitionCopy` i
`GetBiomeCopy` su obrisane; nijedan Blueprint ih nije zvao. Ikone, materijal bloka za ruku, materijal slike,
ekstrudirani meshevi i slike strijela su u subsystemu `UItemRenderCache`. Fiksne putanje (klase prozora, font i gumbi
znaka, materijal slike, zvuk pokupljanja, materijal entiteta, attenuation, MPC svjetla, pukotine, tekst znaka,
čestice, pucketanje peći) su u `UMinecraftCloneSettings` (Project Settings > Game > MinecraftClone); kontroler više
nema svojstva klasa ekrana. Putanje po konvenciji imena (`T_Item_<ime>`, sličice prozora, materijali iz
`Blocks.json`) ostale su u kodu. Vrste stvorenja čitaju se iz `Generated/Entities.json` (dimenzije i kategorija iz
jara, piše ih `build_block_data.py`) i `Entities.json` (klasa u igri); jaje nosi samo vrstu, stvorenje svoju vrstu
(`EntityTypeId`), a tablica plijena je `entities/<id>`. `ZombieClass` na svijetu je obrisan, a `MobSpawns` ostaje
popis prirodnog stvaranja. Šteta ide kroz sučelje `IHurtable::Hurt(FDamageSource, iznos)`; izvor ima vrstu
(`player_attack`, `mob_attack`, `arrow`, `generic`), uzrok i izravni entitet. Igrač ima zdravlje i `Hurt`, ali ga
zombi još ne udara i nema smrti (korisnik izabrao; BACKLOG 0j).

**Korak 12: ostatak `AVoxelWorld`.** Nakon koraka 7 i 8 u klasi ostaje jezgra. Dijeli se na zasebne klase u
vlasništvu svijeta: pohrana chunkova i izmjena, streaming, vizuali (ISM, odsječci podzemlja, ploha mora), svjetlo
blokova, čestice i snimač performansi. Prikaz chunka seli iz `FVoxelChunk` u sustav vizuala, pa chunk drži samo
podatke. `AVoxelWorld` ostaje fasada s općim javnim API-jem, a `SetBlockType` postaje kratak koordinator. Zaglavlje
fasade uključuje samo ono što API treba, pa izmjena u jednom sustavu više ne prevodi 55 datoteka. Pri izvedbi: svijet
drži devet sustava. Pohrana je `FVoxelChunkMap` (Minecraftov `ChunkMap`: učitani chunkovi, sačuvani izmijenjeni podaci,
parametri generacije i generacija na workeru), streaming je `FVoxelChunkStreamer` (popisi chunkova za unload, za podatke
i za vizuale po udaljenosti, uz `[PERF]` statistiku izgradnje), svjetlo je `FBlockLightEngine` nad pohranom, a odgođeni
tickovi `FBlockTickScheduler` (Minecraftov `LevelTicks`, s tickovima neučitanih chunkova). Ti su sustavi obične C++
klase iza `TPimplPtr`, pa zaglavlje svijeta njihova zaglavlja ne uključuje. Prikaz chunkova je `UVoxelChunkRenderer`
(ISM instance površine i odsječaka podzemlja po chunku u `FChunkRenderData`, veza pogođene komponente s ćelijom), more je
`UVoxelWaterComponent` (ploha i navigacija mora po chunku, pogled ispod vode, kutija za plivanje; svojstva vode prešla su
sa svijeta na komponentu), čestice su `UBlockParticleComponent` (Minecraftov `ParticleEngine`; odluka koji blok ispušta
čestice ostala je u svijetu kao `animateTick`), a prikaz sadržaja blokova `UBlockEntityRenderDispatcher` s rendererom po
vrsti (`FSignRenderer`, `FShelfRenderer`, `FSpawnerRenderer`, `FChestRenderer`, `FBellRenderer`, `FDecoratedPotRenderer`).
Komponente čuvaju UObjecte, a renderer chunkova i rendereri sadržaja čitaju unutrašnjost svijeta kao prijatelji.
`FVoxelChunk` drži samo podatke. `UnloadChunk` i `SetBlockType` su kratki koordinatori; `SetBlockType` redom zove
sadržaj bloka, podatke, svjetlo, tick postavljanja, prikaz (`UpdateBlockVisual`) i susjede. Ostaju u svijetu: pravila
blokova koja još nisu prešla u ponašanja (koštano brašno, špiljske biljke, stvaratelj, gramofon, znak), dijagnostika
(`[BIOME]`, soak) i snimač performansi kao datoteke `AVoxelWorld`.

**Korak 13: lik.** Ciljanje bloka, obris, postavljanje i desni klik prelaze u komponentu interakcije. Let i penjanje
postaju vlastiti načini kretanja (`MOVE_Custom`) u `UVoxelCharacterMovement`, uključujući odluku o prijelazu. Za
fokusirani blok najprije provjeravamo treba li promocija u actor još ičemu (navigacija, kolizija, testovi
`modeltest` i `torchtest` koji je zovu); ako ne treba, fokus postaje podatak (položaj, vrsta, stranica), a `ABlock` i
promocija nestaju. Na liku ostaju kamera, unos i povezivanje komponenti. Pri izvedbi: promocija nije trebala ničemu
(actor je nosio isti mesh, materijal i koliziju kao instanca, nijedan asset ne koristi klasu), pa su `ABlock`,
`PromoteToActor`, `DemoteToInstance`, `GetBlock` i mapa promoviranih actora obrisani; provjere fokusa u `modeltest`,
`torchtest` i `cubetest` su uklonjene (`modeltest` umjesto toga provjerava instancu dvostruke ploče). Komponenta
interakcije je `UBlockInteractionComponent` u `Player/` (Minecraftovi `GameRenderer.pick`, `startAttack`, `startUseItem`):
blok pod nišanom drži kao `FBlockHitResult`, pomiče obris i cilj kopanja, a uz desni klik preuzela je i lijevu tipku
(buzdovan, udarac stvorenja, početak kopanja), jer Minecraft oboje odlučuje po istom pogotku. Doseg je svojstvo
komponente s Minecraftovih 4.5 bloka, koliko je BP lika ionako postavljao. Tick komponente zove lik, da redoslijed s
kopanjem ostane isti. Let i penjanje su `MOVE_Custom` s `EVoxelMovementMode` (`CreativeFlying`, `Climbing`); `PhysCustom`
pomak radi UE-ovim `PhysFlying`, a brzinu daje `CalcVelocity` kao prije. Komponenta kretanja sama odlučuje o prijelazima
(`UpdateCharacterStateBeforeMovement`: zabranjen let, početak i kraj penjanja; slijetanje i ulazak u more mijenjaju način)
i drži unos skoka, Shifta i sprint (`SetSprinting`, brzina x1.3), pa lik nema zastavica leta, penjanja i sprinta.
Pravila samo za igrača (pod skele, penjanje, kočenje u vodi) uključuje `SetIsPlayer`. Log i `flytest` ime vlastitog
načina pišu po imenu (`GetMovementModeName`).

## Radni popis za korak 1

Ovaj odjeljak je dovoljan da se korak 1 započne bez ostatka razgovora u kojem je plan nastao. Editor mora biti
zatvoren dok se builda i dok se pokreću headless testovi.

Prije ičega pokrećemo puni skup (`bash Scripts/run_headless_tests.sh prije`) i čuvamo završne linije kao referencu;
na kraju koraka isti skup (`bash Scripts/run_headless_tests.sh korak1`) mora dati iste završne linije, osim namjerno
promijenjenih `DEBUG:` linija.

Klase predloška: brišu se `Source/MinecraftClone/MinecraftCloneCharacter.h/.cpp` (s njom i `LogTemplateCharacter`),
`MinecraftCloneGameMode.h/.cpp` i `MinecraftClonePlayerController.h/.cpp`, tri retka `ActiveClassRedirects` u
`[/Script/Engine.Engine]` u `Config/DefaultEngine.ini` i tri Blueprinta iz `Content/ThirdPerson/Blueprints/`. Retci
`ActiveGameNameRedirects` ostaju, jer preko njih rade ostali asseti iz predloška.

Stari inventar i spawn point: brišu se `Voxel/BlockInventoryWidget.h/.cpp`, `Voxel/BlockInventoryItemWidget.h/.cpp`,
`Voxel/EnemySpawnPoint.h/.cpp` i `Voxel/ItemData.h`, a iz `UInventoryComponent` funkcija `GetItemData` i include
`ItemData.h`. Asseti `Content/Blueprints/UI/WBP_BlockInventory`, `WBP_BlockInventoryItem`, `WBP_FullInventory_BACKUP`,
`Content/Blueprints/Enemies/BP_EnemySpawnPoint` i `Content/Blueprints/DT_ItemData` brišu se u editoru, svaki tek nakon
provjere u Reference Vieweru. Brisanje asseta radi korisnik u editoru, nakon što kod bez tih klasa prođe build.

Dijagnostika zombija: timer iz `AEnemyAIController::OnPossess` (od komentara "DEBUG: Test direct MoveTo" do kraja
funkcije) izlazi iz kontrolera. Ispis položaja, načina kretanja i navmesha prelazi u `voxel.zombietest` sa slabim
pokazivačem, bez `MoveToActor`. U CLAUDE.md se opis markera `DEBUG:` u odjeljku Headless Test Run zamjenjuje opisom
gdje se ti podaci sada ispisuju.

Doba dana: `ADayNightCycle` prestaje brojati svoje sekunde i čita `AVoxelWorld::DayTime`, s preslikavanjem faza
opisanim u koraku 1. Prije toga se u editoru provjere vrijednosti u `BP_DayNightCycle`.

Konstante: novo zaglavlje s veličinom bloka (100), pikselima po bloku (16) i trajanjem ticka (1/20 s). Na njega
prelaze `AVoxelWorld::BlockSize` (prestaje biti svojstvo u editoru), `ABlock::BlockSize`, `UCombatLibrary::BlockSizeUU`,
`AFallingBlock::BlockSizeUU`, doslovno `100` za blok u `ItemDrop.cpp`, `MaceComponent.cpp`,
`VoxelCharacterMovement.cpp`, `Zombie.cpp` i `ArrowProjectile.cpp` te konstante ticka u 11 datoteka. `MaceComponent`
zadržava svoj sat od 1/60 s.

Logovi: kategorije po sustavu umjesto `LogTemp` (434 poziva). Tekst poruka se ne mijenja, pa markeri u testovima i
CLAUDE.md vrijede dalje.

CLAUDE.md: redak `ABlock` u tablici klasa opisuje ono što klasa danas radi (prikaz fokusiranog bloka).

## Nastavak rada

Koraci se rade redom, jedan po jedan, i svaki počinje čitanjem ovog plana. Za vrijeme koraka pokreću se samo testovi
koje izabere `Scripts/affected_tests.py`, a puni skup jednom prije commita. Commit se radi samo kad korisnik to traži.

## Što namjerno ne mijenjamo

Buzdovan je stroj stanja sa `switch`em po `EMaceState` i vlastitim satom od 60 Hz. To je doslovni prijenos
Terrarijinog projektila, čiji je kod napisan isto, pa obrazac State ne bi pomogao, a udaljio bi kod od izvora.

Tablica plijena ostaje interpreter sa zatvorenim popisom uvjeta i funkcija. Popis je Minecraftov i mijenja se samo
kad Minecraft doda novu vrstu, a parsira se samo pri učitavanju.

AI ostaje na Behavior Treeju. Prijelaz na Minecraftov `GoalSelector` promijenio bi ponašanje stvorenja, a to nije
refaktoriranje.

Promjena bloka ne ide kroz delegate (vidi Mediator gore). Delegati ostaju za UI, gdje redoslijed nije bitan.

Chunk ostaje niz od 65 536 ćelija bez palete po odsječku. Paleta štedi memoriju, a memorija ovdje nije argument.

Testovi ne prelaze na UE Automation framework. Headless skup, markeri i skripta već rade, a prijenos testova koji
traju sekundama na latentne naredbe frameworka ne donosi novu mogućnost. Zajednička osnova iz koraka 2 kasniji prijelaz
svodi na izmjenu jedne klase.

Model threadinga generacije ostaje kakav je.

## Hoće li nakon toga sve biti po SOLID principima

Ne sasvim, i to je namjerno. Ovako stoji svako načelo nakon svih koraka.

Jedna odgovornost po klasi (SRP) bit će ispunjena za svijet, sat igre, registre, lik, kontroler, inventar, menue,
sadržaj blokova i ponašanja. `AVoxelWorld` i `UBlockRegistry` ostaju fasade, ali bez vlastite logike.

Otvorenost za proširenje (OCP) bit će ispunjena za ponašanja blokova i predmeta, sadržaj blokova, prozore i stvorenja:
novo je nova klasa i jedna registracija. Novi blok i dalje traži novu vrijednost u `EBlockType` i `EItemType`, ali te
enume piše `build_block_data.py`, pa je to podatak, a ne ručna izmjena koda.

Zamjenjivost podklasa (LSP) dobivamo time što svaka podklasa ponašanja, sadržaja i menua poštuje ugovor osnove, kao u
Minecraftu. Uklanja se i jedini današnji prekršaj ove vrste: `TakeDamage(float)` koji skriva funkciju enginea.

Odvajanje sučelja (ISP) bit će ispunjeno djelomično. Ponašanja vide usko sučelje svijeta umjesto 151 javne metode,
inventar više ne nosi menue, a widget ne nosi logiku. Osnova ponašanja bloka ipak imat će desetak virtualnih metoda,
od kojih većina podklasa nadjača dvije ili tri. Strogi ISP rascjepkao bi je na mala sučelja, ali bi se kod time
udaljio od Minecraftove klase `Block` i otežao doslovno prepisivanje iz jara. Ovdje ima prednost pravilo doslovne
replikacije.

Ovisnost o apstrakcijama (DIP) bit će ispunjena za ponašanja blokova i predmeta, koja ovise o sučelju svijeta, i za
menue, koji ne znaju za widgete. UE dijelovi (subsystemi, komponente, `UObject` reference) i dalje ovise o konkretnim
klasama. To je način rada enginea i ne isplati se skrivati ga iza dodatnih sučelja.

Ukratko, kod će biti SOLID tamo gdje se dodaju nove stvari (blokovi, predmeti, prozori, stvorenja), a pragmatičan tamo
gdje bi čisti SOLID išao protiv UE-a ili protiv Minecraftove strukture koju prepisujemo.

## Rizici

Jedan sat igre mijenja redoslijed unutar ticka (danas ga određuje UE, poslije faze po `ServerLevel.tick`). Testovi s
brojem tickova to hvataju; razlika od jednog ticka znači da fazu treba poredati kao u Minecraftu, ne da test treba
olabaviti.

Virtualni poziv po bloku u nasumičnom ticku sporiji je od `switch`a za nekoliko nanosekundi. Uz 3 ćelije po odsječku
po ticku to nije mjerljivo, ali se provjerava `[PERF]` linijama nakon koraka 7.

Komponente predmeta iz jara traže izmjenu `BlockDump.java` i `build_block_data.py`. Vremena kopanja svih alata
provjeravaju `pickaxetest` i `tooltest`, pa razlika u izvezenim brzinama odmah pada.

Brisanje asseta ne smije se osloniti samo na grep, jer Blueprint može upućivati na asset na način koji tekstualna
pretraga ne vidi. Zato korak 1 svaki asset prije brisanja provjerava u Reference Vieweru.

Koraci 7, 8 i 12 diraju većinu datoteka svijeta. Zato idu nakon koraka 2, kad testovi više ne ovise o unutrašnjosti
klase, i u dijelovima.
