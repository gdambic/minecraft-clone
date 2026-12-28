# Plan: Stargate i drugi svijet

Status: plan, čeka razgovor. Nije implementirano.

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
