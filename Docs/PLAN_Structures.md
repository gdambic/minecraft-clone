# Građevine po nacrtu s Grabcrafta

Stanje: implementirano za Green ATV; čeka pregled u editoru.

## Što igra može

Građevina sa stranice grabcraft.com prenosi se u igru u dva koraka. Prvo
`python Scripts/grabcraft_import.py <adresa stranice>` skine nacrt i zapiše ga u
`Content/Data/Structures/<ime>.json`. Zatim konzolna komanda `voxel.build <ime>`
složi građevinu tri bloka ispred igrača, sloj po sloj odozdo prema gore, jedan
sloj svakih pola sekunde. `voxel.build <ime> instant` je složi odjednom, a
`voxel.build` bez imena ispiše dostupne nacrte.

## Odakle podaci

Stranica nacrt ne crta iz slika. Dohvaća JSON po broju građevine s adrese
`assets.grabcraft.com/files/products/3dmodel/<broj>.json`, a broj se čita iz
HTML-a stranice. U tom JSON-u je svaki blok posebno: sloj, položaj u sloju i ime
sa stanjem u slobodnom tekstu, na primjer `Stone Button (Facing East, Inactive)`.

Osi su Minecraftove, pa se x prepisuje u naš X, z u naš Y, a sloj u visinu.
Smjer u imenu je smjer u koji blok gleda, dakle od bloka na kojem visi. To je
provjereno na Green ATV-u: gumb `Facing East` stoji istočno od vune koja ga nosi.

Imena su iz vremena prije Minecrafta 1.13, pa ih skripta prevodi tablicom `RULES`.
`Stone Slab` je današnji `smooth_stone_slab`, a `Wall Sign` hrastov zidni znak.
Ime koje tablica ne poznaje je greška: skripta ispiše sva nepoznata imena i ne
zapiše ništa. Nacrt se nikad ne slaže napola.

Kod stranice poznaje i drugi oblik JSON-a, u kojem su blokovi pod ključem
`render_object`. Skripta ga čita, ali na takvoj građevini još nije isprobana.

## Nova građevina traži nove blokove

Kad skripta prijavi nepoznato ime, blok treba dodati u igru ovim redom: vrijednost
na kraj enuma u `BlockType.h` (i `ItemType.h` ako se blok može nositi), unos u
`Blocks.json` i `Items.json`, redak u tablicama skripte
`Scripts/import_structure_blocks.py` koja teksture vadi iz jara, i redak u `RULES`.
Uvoz tekstura pokreće Tools > MinecraftClone > Import Structure Blocks.

## Blokovi koji nisu kocke

Ploča, gumb, poluga, znak i redstone baklja koriste postojeći sustav modela iz
plana baklji, proširen na tri mjesta.

Stanje bloka sada nosi cijeli položaj modela, kao Minecraftov `blockstates` JSON:
zakret oko osi x (`"x"`), zatim oko okomite osi (`"yaw"`), zatim pomak
(`"offset"` u pikselima). Gumb na zidu je isti model kao gumb na podu, zakrenut za
90 stupnjeva. Gornja ploča je donja ploča podignuta za osam piksela. Varijante
gumba i poluge prepisane su iz jara.

Tekstura modela smije biti šira od 16 piksela (`"textureSize": [32, 16]`). Model
koji u Minecraftu koristi dvije teksture dobiva ih složene jednu do druge u jednu
sliku, a UV u `Blocks.json` već računa s tim pomakom. Tako poluga ima kamen i
ručku u jednom materijalu.

Svojstvo `"fullCube"` odvaja pitanje sakriva li blok susjedne stranice od pitanja
ima li koliziju. Ploča ima koliziju, ali nije puna kocka.

## Pravila oslonca

Gumb i poluga trebaju čvrstu stranicu bloka na koji su pričvršćeni: ispod, iznad
ili iza sebe, ovisno o svojstvu `face` (Minecraftov
`FaceAttachedHorizontalDirectionalBlock`). Zidni znak traži samo da blok iza njega
ima koliziju, pa drži i na ploči, kao u Minecraftu. Redstone baklja ima oslonac
kao obična baklja, ali nema plamen ni dim i svijetli razinom 7.

Pri gradnji se u svakom sloju prvo postave pune kocke, pa ostali blokovi. Blok
kojem oslonac još ne postoji čeka i pokušava ponovno nakon svakog sloja.

## Što je pojednostavljeno

Blokovi su ukrasni. Gumb se ne može pritisnuti, poluga povući, redstone ne
postoji. Zato poluga i gumb imaju samo stanje `powered=false`, a redstone baklja
samo upaljeno.

Blok ima jedan model za sva stanja. Dvostruka ploča zato ne postoji, a gornja
ploča na bokovima ima isti dio teksture kao donja.

Zidni znak Minecraft crta iz koda, a ne iz JSON modela. Ploča znaka složena je
prema obrisu bloka i rasporedu teksture `entity/signs/oak.png`. Znak nema tekst i
ne postoji stojeća inačica.

Igrač ploču postavlja kao gornju samo klikom na donju stranicu bloka. Minecraft
to radi i za klik u gornju polovicu bočne stranice.

Ikone gumba i ploče su izrez iz teksture bloka, jer ih Minecraft crta kao 3D
model. Vuna u bojama i ploča nemaju recept, jer boje i glatki kamen ne postoje.

## Provjera

`voxel.buildtest [ime]` (default `green-atv`) provjeri da svaki blok nacrta ima
mesh i materijal, da obris svakog bloka koji visi na susjedu dodiruje stranicu
ćelije prema osloncu, te da nakon gradnje svaki blok stoji na svom mjestu u svom
stanju, odmah i nakon dvije sekunde. Prolaz je
`[BUILD] test GOTOVO: neuspjelih provjera 0 -> OK`.
