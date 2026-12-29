# Plan: peć

Status: implementirano 2026-11-29 i izmjereno bez prikaza (`voxel.furnacetest`, 25 provjera).
Izgled peći, prozor, dim i plamičci još nisu pregledani u editoru; vidi točku 6.

Sve što ovdje piše o Minecraftu pročitano je iz jara 1.21.11 (klase
`AbstractFurnaceBlockEntity`, `FuelValues`, `AbstractFurnaceBlock`, `FurnaceBlock`,
`AbstractFurnaceMenu`, `AbstractFurnaceScreen`, `Blocks` i JSON datoteke recepata).

## 1. Što igrač dobiva

Igrač napravi peć, postavi je na tlo, u nju stavi sirovu rudu i ugljen i nakon nekog
vremena iz nje izvadi poluge. Od poluga može napraviti bakrenu, željeznu i zlatnu krampu,
koje danas imaju recept, ali se ne mogu napraviti jer poluga nema.

## 2. Kako će se peć ponašati

### Izrada

Na radnom stolu igrač složi osam kaldrmi u prsten oko praznog srednjeg polja i dobije
jednu peć.

Minecraft dopušta da neki od tih osam komada budu obična kaldrma, a neki kaldrma
dubinskog škriljevca. Naši recepti to danas ne znaju: na jednom mjestu recepta smije biti
samo jedna vrsta predmeta. Zato danas, primjerice, drvenu krampu ne možete napraviti od
dvije hrastove i jedne brezove daske. To ću promijeniti, pa će miješanje raditi i za peć
i za krampe.

### Postavljanje i kopanje

Peć se postavlja kao svaki drugi blok. Strana s otvorom uvijek je okrenuta prema igraču
koji ju je postavio.

Peć se kopa krampom. Drvenom krampom to traje 2,65 sekundi. Kad se razbije, na tlo ispadne
peć i sve što je u tom trenutku bilo u njoj. Može se razbiti i rukom, ali to traje 17,5
sekundi i tada sama peć ne ispadne; ispadne samo ono što je bilo u njoj.

### Prozor peći

Desni klik na peć otvara prozor. U njemu su tri polja: gore lijevo polje za ono što se
tali, ispod njega polje za gorivo, a desno polje u kojem se pojavljuje rezultat. Ispod
toga je igračev inventar, isti kao u prozoru radnog stola.

Primjer. Igrač stavi tri sirova željeza u gornje polje i jedan ugljen u donje. Peć se
upali. Nakon 10 sekundi u desnom polju pojavi se prva željezna poluga, nakon 20 sekundi
druga, nakon 30 sekundi treća. Jedan ugljen gori 80 sekundi, što je dovoljno za osam
predmeta, pa će u ovom primjeru još 50 sekundi gorjeti uprazno.

Između gornjeg i donjeg polja nacrtan je plamičak. Pun je u trenutku kad se gorivo upali
i smanjuje se kako gorivo dogorijeva. Između gornjeg i desnog polja je strelica koja se
puni slijeva nadesno tijekom tih 10 sekundi taljenja jednog predmeta.

U polje za gorivo može se staviti samo ono što gori. U desno polje ne može se staviti
ništa; iz njega se samo uzima.

Shift i klik na predmet u inventaru šalje ga u peć: u gornje polje ako se taj predmet može
taliti, a inače u polje za gorivo ako gori. Shift i klik na predmet u peći vraća ga u
inventar.

### Peć radi i bez igrača

Ruda i gorivo ostaju u peći kad igrač zatvori prozor. Peć nastavlja taliti dok igrač radi
nešto drugo, a poluge ga čekaju u desnom polju.

Peć stane samo ako igrač ode toliko daleko da igra taj dio svijeta izbaci iz memorije.
Kad se igrač vrati, peć nastavlja točno ondje gdje je stala. Tako radi i Minecraft.

Gašenjem igre peć i sve u njoj nestaju, kao što danas nestaje i sve ostalo što je igrač
izgradio, jer igra još ništa ne sprema na disk.

### Pravila gorenja

- Peć pali novi komad goriva samo ako u gornjem polju ima nešto što se može taliti i ako
  u desnom polju ima mjesta. Gorivo koje samo leži u peći se ne troši.
- Komad goriva koji je već upaljen gori do kraja, i onda kad se gornje polje isprazni.
- Ako gorivo nestane usred taljenja, strelica se vraća unatrag, dvostruko brže nego što
  je napredovala. Ako igrač na vrijeme doda gorivo, taljenje nastavlja od mjesta do kojeg
  se strelica vratila.
- Ako igrač predmet u gornjem polju zamijeni drugom vrstom predmeta, strelica kreće
  ispočetka.
- Kad je desno polje puno (64 komada) ili u njemu leži druga vrsta predmeta, peć prestaje
  taliti dok ga igrač ne isprazni.

### Izgled peći koja gori

Dok gori, peć ima drugu sličicu na prednjoj strani: u otvoru se vidi vatra. Svijetli
gotovo kao baklja (jačina 13, baklja ima 14), pa osvjetljava prostor oko sebe. Iz otvora
izlaze dim i plamičci, isti kao kod baklje, i povremeno se čuje pucketanje vatre. Kad
gorivo dogori, sve to prestaje.

### Što se može taliti

- sirovo željezo daje željeznu polugu
- sirovi bakar daje bakrenu polugu
- sirovo zlato daje zlatnu polugu
- kaldrma daje kamen
- kaldrma dubinskog škriljevca daje dubinski škriljevac
- deblo daje drveni ugljen

Drveni ugljen je novi predmet. Gori jednako dugo kao ugljen i od njega se, umjesto od
ugljena, mogu raditi baklje. Tako igrač može doći do baklji i prije nego što nađe ugljen.

### Što gori i koliko

| Gorivo | Gori | Dovoljno za |
|---|---|---|
| ugljen, drveni ugljen | 80 s | 8 predmeta |
| deblo, daske, radni stol | 15 s | 1,5 predmet |
| drvena krampa, drvena sjekira, drveni mač | 10 s | 1 predmet |
| štap, sadnica, vuna | 5 s | pola predmeta |

Baklja ne gori u peći.

## 3. Što iz Minecrafta izostavljam

- **Bodovi iskustva.** U Minecraftu igrač, kad izvadi poluge iz peći, dobije zelene
  kuglice iskustva. Naša igra bodove iskustva nema, pa toga neće biti.
- **Kanta lave kao gorivo.** Kante i lavu nemamo.
- **Visoka peć i dimilica.** To su dva druga bloka, brže inačice peći za rudu i za hranu.
- **Pečeni kotlet.** Sirovi kotlet imamo, ali se kod nas hrana ne može jesti, pa pečeni
  ne bi ničemu služio.

## 4. Redoslijed rada

1. **Blok peći.** Peć se može napraviti, postaviti i iskopati, okrenuta je prema igraču i
   jedan primjerak stoji u izložbi kod početne točke. Još ništa ne tali.
2. **Taljenje.** Peć pamti što je u njoj i tali po pravilima iz točke 2. Prozora još nema,
   pa ovaj korak provjeravam testom bez prikaza.
3. **Prozor peći.** Tri polja, plamičak, strelica i inventar. Prozor slažem u kodu, tako
   da u editoru ne morate ništa ručno crtati.
4. **Vatra u otvoru, svjetlo, dim, plamičci i pucketanje.**

## 5. Provjera

Nova komanda `voxel.furnacetest` bez prikaza provjerava: recept peći, na koju je stranu
peć okrenuta nakon postavljanja, da jedno taljenje traje 10 sekundi, da jedan ugljen
istali točno osam predmeta, sva pravila gorenja iz točke 2, da peć svijetli samo dok
gori, što se smije staviti u koje polje, da pri razbijanju ispadne sve što je u peći i da
peć nastavlja ondje gdje je stala kad igrač ode daleko i vrati se.

Izgled peći, prozor, dim i plamičke pregledavate u editoru.

## 6. Stanje izvedbe

### Blok

Peć je jedna vrsta bloka (`Furnace`) s dva svojstva u stanju bloka, `facing` i `lit`, dakle
osam stanja, kao u Minecraftu. U `Blocks.json` svaka varijanta stanja uz zakret sada može
navesti i `lightLevel` (svjetlo koje blok daje u tom stanju) i `variant` (broj koji bira
izgled). Stanja koja gore imaju `lightLevel` 13 i `variant` 1.

Izgled daje novi materijal `M_VoxelBlock_Front`: obična kocka kojoj je stranica okrenuta
prema −Y prednja i ima dvije sličice, `Front` i `FrontLit`. Koja se crta odlučuje deseti
broj uz instancu bloka (`VariantCustomFloat`), a za blok pod nišanom parametar
`VariantFallback`. Blok ga dobiva poljem `"frontFace": true`. Zakret iz stanja okreće
prednju stranicu na pravu stranu svijeta. Svjetline stranica upisuju se u prostoru
instance, pa se za zakrenuti blok smjer svake stranice prvo zakreće u smjer svijeta.

`AVoxelWorld::SetBlockStateAt` mijenja stanje postojećeg bloka: podatke, svjetlo i izgled.
Njime peć pali i gasi vatru.

### Sadržaj i taljenje

`FFurnaceData` (tri polja i četiri brojača) čuva `AVoxelWorld` u mapi po položaju bloka.
Podaci nastaju pri prvom pristupu, brišu se kad blok nestane, a preživljavaju izlazak
chunka iz memorije. `StepFurnace` je prijepis `AbstractFurnaceBlockEntity.serverTick`;
Sat igre (`UGameClockSubsystem`, faza sadržaja blokova) ga zove 20 puta u sekundi za svaku peć čiji je chunk učitan.

Recepti taljenja su datoteke `smelting_*.json` u `Content/Data/Recipes` (`"type":
"smelting"`), a trajanje gorenja je polje `burnTime` u `Items.json`. Ključ recepta izrade
može biti popis predmeta (`"items": [...]`), pa su recepti koji su prije postojali u dvije
datoteke (daske od hrasta i od breze, obična i dubinska kaldrma) spojeni u jednu.

### Prozor

Polja peći su indeksi 46, 47 i 48 u `UInventoryComponent`, a vrijede samo dok je prozor
otvoren (`OpenFurnace` i `CloseFurnace`). Sva postojeća pravila klikanja zato rade i na
njima; dodana su pravila polja (`CanPlaceInSlot`) i Shift+klik iz inventara u peć.

`UFurnaceScreenWidget` nema WBP: stablo widgeta slaže u C++-u, od `WBP_InventorySlot` i
`WBP_PlayerInventoryPanel`, s istom pločom, razmacima i naslovom kao `WBP_CraftingTable`.
Raspored polja, plamička i strelice je Minecraftov, uvećan na veličinu našeg slota.

### Asseti

Sve uvozi Tools > MinecraftClone > Import Furnace (`Scripts/import_furnace_assets.py`):
teksture bloka, sličicu drvenog ugljena, plamičak i strelicu prozora (siva pozadina
Minecraftovog prozora pretvara se u prozirno), pet zvukova pucketanja te gradi
`M_VoxelBlock_Front`, `MI_Furnace` i ikonu peći. Na ikoni je prednja stranica lijevo.

### Izmjereno

`voxel.furnacetest`, 25 provjera, sve prolaze: recept peći (i s miješanim kamenom),
miješane daske u krampi i radnom stolu, baklja od drvenog ugljena, trajanje 17 goriva,
7 recepata taljenja, smjer pri postavljanju, kopanje (2,65 s krampom, 17,5 s rukom bez
dropa), paljenje (svjetlo 13 u peći i 12 ispred nje), čestice na prednjoj stranici, jedno
taljenje u točno 200 koraka, tri poluge nakon 600, dogorijevanje do 1600. koraka, osam
predmeta po ugljenu, gorivo se ne pali bez ulaza, puno polje rezultata, vraćanje napretka
po dva koraka, pravila polja i Shift+klika, mirovanje dok je chunk izvan memorije,
ispadanje sadržaja i primjerak u izložbi.

Ostali testovi nakon izmjena prolaze: torchtest, particletest, entitylighttest,
pickaxetest, deeptest, cavetest, cracktest, pickuptest i soak (rehash FAIL=0).

### Otvoreno

- Pregled u editoru: izgled peći (je li prednja stranica na pravoj strani i uspravna),
  vatra u otvoru dok gori, prozor (raspored, plamičak, strelica), dim, plamičci i zvuk.
- Odstupanje od Minecrafta: Shift+klik iz peći stavlja predmet prvo u traku, kao i na
  ostalim našim ekranima, a Minecraft rezultat stavlja u traku zdesna, a ulaz i gorivo
  prvo u glavni dio inventara.
- Razbijena puna peć ispusti do 193 zasebna dropa, jer naš drop nosi jedan predmet.
