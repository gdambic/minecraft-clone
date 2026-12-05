# Luk i strijele

Plan za luk i strijele po Minecraftu 1.21.11. Brojke su pročitane iz jara (klase `BowItem`,
`ProjectileWeaponItem`, `AbstractArrow`, `Projectile`, `AbstractClientPlayer`, `UseEffects`, `Items`)
i iz JSON datoteka u njemu (model predmeta, recepti). Mjesta gdje odstupamo od Minecrafta navedena su
izričito.

## Kako to radi u Minecraftu

Igrač drži desnu tipku dok drži luk. Luk se napinje sve dok se tipka ne pusti, najdulje 72000 tickova.
Ako igrač nema nijednu strijelu, luk se uopće ne napne. Strijelu Minecraft uzima iz druge ruke, a ako je
ondje nema, iz prvog polja inventara u kojem je strijela.

Kad igrač pusti tipku, jačina hica računa se iz vremena napinjanja: t je broj tickova podijeljen s 20,
jačina je (t² + 2t) / 3, a najviše 1. To znači da je luk pun nakon 20 tickova, odnosno jedne sekunde.
Hitac slabiji od 0.1 (kraće od tri ticka) se ne ispali i strijela se ne troši. Strijela kreće iz visine
očiju umanjene za 0.1 bloka, brzinom od jačina × 3 bloka po ticku, dakle punim lukom 60 blokova u
sekundi. Smjeru se dodaje malo rasipanje (po svakoj osi trokutasta razdioba širine 0.0172275) i brzina
samog igrača. Pun luk ispali kritičnu strijelu. Hitac troši jednu strijelu. Zvuk je `entity.arrow.shoot`,
visine 1 / (slučajno × 0.4 + 1.2) + jačina × 0.5.

Dok igrač napinje luk, kreće se petinom brzine i ne može sprintati, a vidno polje se suzi: za udio
napetosti f (tickovi / 20, najviše 1) vidno polje se množi s 1 − f² × 0.15. Slika luka u ruci ima četiri
stanja: luk u mirovanju, pa napinjanje 0 od početka, napinjanje 1 od 13. ticka i napinjanje 2 od 18.
ticka (pragovi 0.65 i 0.9 trajanja u sekundama).

Strijela je zasebno stvorenje veličine pola bloka. Svaki tick na nju djeluje gravitacija od 0.05 bloka
po ticku, a brzina se množi s 0.99 u zraku i s 0.6 u vodi. Put od trenutne točke do sljedeće provjerava
se zrakom protiv blokova i stvorenja, pa strijela ne može proletjeti kroz tanki zid ni kroz zombija.
Strijela se ne može zabiti u onoga tko ju je ispalio dok ga nije napustila.

Kad pogodi stvorenje, šteta je brzina strijele u trenutku pogotka (blokova po ticku) pomnožena s
osnovnom štetom strijele, koja je za običnu strijelu 2, i zaokružena naviše. Kritična strijela tome doda
slučajan broj od 0 do šteta/2 + 1. Pun luk zato daje 6 do 10 štete. Pogođeno stvorenje dobije običan
odbačaj, a strijela nestane. Ako je stvorenje nepovredivo (upravo je udareno), strijela se odbije
unatrag desetinom brzine (`ProjectileDeflection.REVERSE` množi brzinu s −0.5, a strijela još s 0.2).

Kad pogodi blok, strijela se zabije: pomakne se 0.05 bloka natrag po putu, zatrese se 7 tickova i
ostane u bloku. Zvuk pogotka je `entity.arrow.hit`, visine 1.2 / (slučajno × 0.2 + 0.9). Ako blok u
kojem je zabijena nestane, strijela padne s malom slučajnom brzinom. Zabijena strijela nestane nakon
1200 tickova (jedne minute). Igrač koji je dotakne dok je zabijena i više se ne trese pokupi je natrag
u inventar.

Recepti su luk od tri štapa i tri konca te četiri strijele od kremena, štapa i pera.

## Što mi radimo drukčije

Minecraft ima samo drveni luk. Mi drvenog luka nemamo, nego imamo tri: kositreni, brončani i zlatni.
Lukovi se razlikuju samo po jačini kojom odapnu strijelu, odnosno po najvećoj brzini hica. Ta brzina je
jedini broj koji luk navodi u `Items.json`; vrijeme napinjanja (20 tickova) i sve ostalo je Minecraftovo
i isto za sva tri luka. Prijedlog brzina je 3.0 bloka po ticku za kositreni (Minecraftov luk), 3.5 za
brončani i 4.0 za zlatni. Budući da se šteta računa iz brzine u trenutku pogotka, brži luk sam po sebi
daje veću štetu (pun hitac iz blizine 6, 7 i 8 prije kritičnog dodatka) i dalje dobacuje, a strijela
koja je dugo letjela i usporila pogodi slabije. To je Minecraftova formula, ništa ne dodajemo.

Vrsta strijele utječe na štetu kroz osnovnu štetu, koja u Minecraftu postoji upravo za to: šteta je
brzina × osnovna šteta. Svaka vrsta strijele navodi svoju osnovnu štetu u `Items.json`. Za sada postoji
samo obična strijela s osnovnom štetom 2. Kasnije vrste dobit će svoj unos, svoju teksturu i svoj učinak,
a luk će ispaliti prvu strijelu bilo koje vrste koju nađe u inventaru.

Nemamo drugu ruku, pa se strijela uzima samo iz inventara, Minecraftovim redom: prvo traka predmeta,
pa ostatak inventara.

Lukovi nemaju trajnost. U Minecraftu luk ima 384 boda trajnosti i svaki hitac troši jedan; to
izostavljamo i trajnost ne uvodimo.

Pera nema jer nema kokoši. Pero dodajemo kao predmet s Minecraftovom teksturom, a dok kokoši ne postoje,
pero, lukovi i strijele leže u izložbi kod spawna, kao što leže krampe i alati.

Minecraft crta strijele zabodene u tijelo igrača. To preskačemo jer igrača vidimo samo iz prvog lica.

## Kositar i bronca

Kositar i bronca nisu u Minecraftu, pa ih dodajemo po uzoru na bakar, koji je najsličniji. Kositrena
ruda dolazi u dvije inačice, u kamenu i u deepslateu, kao sve rude. Iskopana daje sirovi kositar, a
sirovi kositar se u peći i visokoj peći tali u kositrenu polugu, kao sirovi bakar. Kositrena ruda dobiva
svoj unos u `features` u `Underground.json`, a prijedlog je raspored bakra (16 pokušaja po chunku,
nakupine veličine 10, visine od −79 do 49 s najviše rude u sredini), samo s manje pokušaja, njih 10, da
kositar bude rjeđi od bakra. Tablica plijena kositrene rude je kao u željezne: jedan sirovi kositar, a
treba barem kamena krampa.

Bronca nema rudu jer je slitina. Brončana poluga nastaje u radnom stolu od tri bakrene i jedne kositrene
poluge, a recept daje četiri brončane poluge (bezoblični recept).

Recepti lukova slijede Minecraftov uzorak luka, samo umjesto štapova stoje poluge materijala: tri
poluge i tri konca. Strijela ima Minecraftov recept.

Recepti se u ovoj igri ne pišu rukom, jer mapu `Content/Data/Recipes` cijelu prepisuje
`build_block_data.py`. Zato recepte za kositar, broncu, lukove i taljenje kositra dodajemo u tu skriptu
kao popis vlastitih recepata koji nisu iz jara, a skripta ih zapiše uz ostale.

## Teksture

Svaki luk ima četiri slike od 16×16 piksela (u mirovanju i tri stanja napinjanja), obična strijela
jednu sliku od 16×16 za ikonu i jednu od 32×32 za strijelu u letu (Minecraftov raspored teksture modela
strijele). Kositar i bronca imaju slike za kositrenu rudu i njezinu deepslate inačicu (16×16, tekstura
bloka), sirovi kositar, kositrenu polugu i brončanu polugu (16×16, ikone predmeta).

Sve slike leže kao obični PNG-ovi u mapi `Resources/Textures/Custom/`: `tin_bow.png`,
`tin_bow_pulling_0.png` do `_2` (isto za `bronze_bow` i `golden_bow`), `arrow.png` (ikona),
`arrow_projectile.png` (strijela u letu, 32×32), `feather.png`, `tin_ore.png`, `deepslate_tin_ore.png`,
`raw_tin.png`, `tin_ingot.png` i `bronze_ingot.png`. Te datoteke korisnik kasnije zamijeni svojima.

Privremene slike napravi `python Scripts/make_custom_textures.py`. Strijela i pero su Minecraftove teksture iz jara. Lukovi su
Minecraftov luk kojem su pikseli drva prebojani u boju materijala, dok konac ostaje isti. Kositar i
bronca su Minecraftove teksture bakra (ruda, sirovi bakar, poluga) prebojane u sivobijelu boju kositra,
odnosno tamnožutu boju bronce. Skripta nikad ne pregazi PNG koji već postoji, pa korisnikove slike
ostaju. Uvoz u editoru (Tools > MinecraftClone > Import Custom Textures) iz tih PNG-ova napravi
teksture, materijale blokova i ikone predmeta s istim pixel-art postavkama kao ostali blokovi i
predmeti. Zamjena teksture je onda: prepisati PNG, pokrenuti uvoz.

## Kako to ostvarujemo

Desni klik s lukom u ruci više ne postavlja i ne koristi blokove, nego počinje napinjanje, a puštanje
tipke ispaljuje strijelu. Lik dok napinje usporava i ne sprinta, a kamera sužava vidno polje. Luk u ruci
koristi postojeći prikaz ekstrudiranog predmeta i mijenja sliku po stanju napinjanja. Minecraftov
položaj luka u ruci i pomak pri napinjanju pročitat ćemo iz modela predmeta i iz `ItemInHandRenderer`
prije nego što ga napišemo.

Strijela je novi actor koji se pomiče u koracima od 20 tickova u sekundi, kao padajući blok i buzdovan.
Blokove pogađa kroz postojeće obrise kolizije iz `Blocks.json` (staklena ploča, ograda i ploča imaju
pravi oblik), a stvorenja kroz njihove kapsule. Štetu daje kroz postojeću funkciju štete stvorenja i
odbačaj kroz `UCombatLibrary`, pa vrijedi i postojeći prozor nepovredivosti od pola sekunde. Model
strijele u letu je Minecraftov model iz klase `ArrowModel` s teksturom od 32×32 i prima svjetlo baklje
kao ostala stvorenja. Zabijene strijele postoje samo dok je njihov chunk učitan.

## Redoslijed

Prvo kositar i bronca: blokovi rude, predmeti, nakupine u `Underground.json`, tablica plijena, taljenje
i recept bronce. Zatim lukovi, strijela i pero u `Items.json`, njihovi recepti i privremene teksture s
uvozom. Zatim napinjanje i hitac: unos, izračun jačine, potrošnja strijele, zvuk, usporavanje, vidno
polje i slika luka u ruci. Zatim strijela u letu: gravitacija, otpor zraka i vode, pogodak bloka i
stvorenja, zabijanje, nestanak i pokupljanje. Na kraju izložba kod spawna i testovi.

## Provjera

Headless test `voxel.bowtest` ispali strijele iz svakog luka za razna vremena napinjanja i usporedi
jačinu, brzinu, domet i štetu s Minecraftovom formulom i brzinom luka, provjeri da bez strijela nema
hica, da hitac kraći od tri ticka ne troši strijelu, da strijela zastane u bloku i nestane nakon 1200
tickova, da je igrač pokupi, da padne kad se blok ispod nje razbije, da usporava u vodi i da se odbije od
nepovredivog stvorenja. Provjeri i recepte lukova, strijele i bronce te taljenje sirovog kositra. Na kraju
ispiše `[BOW] test GOTOVO: neuspjelih provjera 0 -> OK`.

Kositrenu rudu u svijetu provjerava postojeći `voxel.cavetest`, koji broji blokove svakog tipa po
chunku, pa u ispisu mora biti i kositrena ruda u obje inačice. Izgled luka u ruci i strijele u letu
ostaje za ručni test u editoru.

## Stanje (2026-12-05)

Sve iz plana je napisano i `voxel.bowtest` prolazi s 0 neuspjelih provjera. Kositrena ruda u svijetu se
pojavljuje (`voxel.cavetest`: oko 50 blokova po chunku, bakra oko 77), a `voxel.loottest` i `voxel.tooltest`
i dalje prolaze.

Odstupanja od Minecrafta koja su ostala. Strijela igrača ne može pogoditi igrača, jer igrač nema zdravlje,
pa su mete samo stvorenja. Pomak luka u ruci pri napinjanju je Minecraftov (`ItemInHandRenderer`, slučaj
BOW), ali je primijenjen na naš prikaz ruke, koji nije Minecraftov; brojke su u svojstvima `BowUseTranslation`
i `BowUseRotation` komponente ruke i mogu se štimati u editoru. Istezanje luka po osi pogleda (`scale(1, 1,
1 + f * 0.2)`) se ne primjenjuje. Kad se otvori prozor dok se luk napinje, luk se opusti bez hica.
Kritična strijela u Minecraftu ostavlja trag čestica; toga još nema.

Izgled luka u ruci i strijele u letu treba pogledati u editoru.

