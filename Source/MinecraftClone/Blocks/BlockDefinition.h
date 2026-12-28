#pragma once

#include "CoreMinimal.h"
#include "BlockType.h"
#include "ItemType.h"
#include "BiomeDefinition.h"
#include "ToolData.h"
#include "BlockSoundTypes.h"
#include "BlockModel.h"
#include "CraftingRecipe.h"
#include "BlockStateProperties.h"
#include "BlockDefinition.generated.h"

/**
 * Vrsta interakcije bloka na desni klik (JSON polje "interaction").
 * None = blok nije interaktivan, desni klik postavlja blok iz ruke.
 */
UENUM(BlueprintType)
enum class EBlockInteraction : uint8
{
	None,
	CraftingTable,
	Furnace,
	Container,  // Skrinja i bacva: prozor s poljima sadrzaja bloka (ContainerScreen)
	Stonecutter // Rezac kamena: prozor s receptima za predmet u ulazu (StonecutterScreen)
};

/**
 * Ponasanje bloka (JSON "behavior"): pravila postavljanja i opstanka koja u
 * Minecraftu nosi klasa bloka. None = obican blok bez uvjeta.
 */
UENUM(BlueprintType)
enum class EBlockBehavior : uint8
{
	None,
	Torch,      // TorchBlock: treba cvrstu gornju stranicu bloka ispod sebe
	WallTorch,  // WallTorchBlock: treba cvrstu stranicu bloka iza sebe (svojstvo facing)
	Furnace,    // AbstractFurnaceBlock: prednja stranica gleda prema igracu koji ga postavlja; dok gori ispusta dim i plamen
	RedstoneTorch,      // Oslonac kao Torch, bez plamena i dima
	RedstoneWallTorch,  // Oslonac kao WallTorch, bez plamena i dima
	FaceAttached,       // FaceAttachedHorizontalDirectionalBlock (gumb, poluga): svojstva face (floor/wall/ceiling) i facing; treba cvrstu stranicu bloka na koji je pricvrscen
	WallSign,           // WallSignBlock: treba cvrstu tvar (isSolid, oznaka legacy_solid) iza sebe (svojstvo facing)
	Slab,               // SlabBlock: svojstvo type (bottom/top/double); bez uvjeta opstanka
	Falling,            // FallingBlock (sljunak, pijesak): bez oslonca ispod sebe pada nakon 2 ticka
	Lever,              // LeverBlock: oslonac i postavljanje kao FaceAttached; desni klik prebacuje svojstvo powered
	Button,             // ButtonBlock: oslonac i postavljanje kao FaceAttached; desni klik ga pritisne, vraca se sam nakon PressTicks
	Pillar,             // RotatedPillarBlock (deblo, kost): svojstvo axis po osi kliknute stranice
	Facing,             // GlazedTerracottaBlock: svojstvo facing suprotno od vodoravnog smjera pogleda igraca
	Carpet,             // CarpetBlock: opstaje dok ispod nije zrak
	Fence,              // FenceBlock: north/east/south/west po susjedima (updateShape)
	Wall,               // WallBlock: strane none/low/tall i stup up po susjedima i bloku iznad
	Pane,               // IronBarsBlock (resetke, staklena ploca): north/east/south/west po susjedima
	Stairs,             // StairBlock: facing po pogledu, half po kliku, shape po susjednim stepenicama
	Door,               // DoorBlock: dva bloka (half), hinge po susjedima, desni klik otvara (openByHand)
	Trapdoor,           // TrapDoorBlock: facing i half po kliknutoj stranici, desni klik otvara (openByHand)
	FenceGate,          // FenceGateBlock: otvara se prema igracu, in_wall izmedu zidova
	Ladder,             // LadderBlock: na cvrstoj stranici bloka iza sebe; penjalica (oznaka climbable)
	StandingSign,       // StandingSignBlock: rotation (16 smjerova) po pogledu, na cvrstoj tvari ispod sebe (isSolid)
	CeilingHangingSign, // CeilingHangingSignBlock: rotation i attached, visi o sredini donje stranice bloka iznad
	WallHangingSign,    // WallHangingSignBlock: greda uz blok ili viseci znak lijevo ili desno; ne otpada
	Scaffolding,        // ScaffoldingBlock: distance do oslonca (0-7) i bottom; na 7 pada ili se lomi; kolizija po liku
	SnowLayer,          // SnowLayerBlock: layers 1-8, slaze se klikom snijegom, topi se uz svjetlo blokova iznad 11
	DirtPath,           // DirtPathBlock: nastaje lopatom; pod cvrstom tvari postane zemlja
	Leaves,             // LeavesBlock: distance do debla (1-7) po susjedima, persistent kad ga postavi igrac; na 7 istrune u nasumicnom ticku
	Vegetation,         // VegetationBlock (sadnica, azaleja): stoji na bloku s oznakom dirt (ili PlaceOn); bez oslonca otpada
	MangrovePropagule,  // MangrovePropaguleBlock: kao Vegetation (i na glini); viseca (hanging) treba lisce mangrove iznad
	DoublePlant,        // DoublePlantBlock: donja polovica kao Vegetation, gornja na donjoj; predmet postavlja obje, polovice nestaju zajedno
	Eyeblossom,         // EyeblossomBlock: cvijet koji se otvara i zatvara po dobu dana (nasumicni tick, val prema susjedima)
	HugeMushroom,       // HugeMushroomBlock: stranica (north ... down) postaje false kad je do nje isti blok i takva ostaje
	MangroveRoots,      // MangroveRootsBlock: ploha na rubu bloka se ne crta uz isti blok ili punu kocku (svojstva stranica)
	FlowerBed,          // FlowerBedBlock (latice, divlje cvijece): do cetiri komada (flower_amount) i facing; stoji kao Vegetation
	LeafLitter,         // LeafLitterBlock: do cetiri komada (segment_amount) i facing; na cvrstoj gornjoj stranici bloka ispod
	MossyCarpet,        // MossyCarpetBlock (blijedi mahovinasti tepih): bottom i stranice none/low/tall po susjedima
	Multiface,          // MultifaceBlock (svjetlucavi lisaj): stranice down ... east na punim stranicama susjeda
	Vine,               // VineBlock: stranice up i vodoravne na susjedu ili povijusi iznad; penjalica, siri se nasumicnim tickom
	HangingRoots,       // HangingRootsBlock: visi s cvrste donje stranice bloka iznad
	HangingMoss,        // HangingMossBlock: visi s pune stranice bloka iznad ili s iste mahovine; tip na dnu niza
	SporeBlossom,       // SporeBlossomBlock: visi sa sredine donje stranice bloka iznad; ispusta spore
	Cocoa,              // CocoaBlock: na deblu prasume u smjeru facing; age 0-2 raste nasumicnim tickom
	CaveVines,          // CaveVinesBlock (vrh): visi s donje stranice bloka iznad ili s vrijeze; raste prema dolje, bobice svijetle
	CaveVinesPlant,     // CaveVinesPlantBlock (tijelo): kao vrh; bez vrijeze ispod sebe postaje vrh
	Bamboo,             // BambooStalkBlock: stabljika na oznaci bamboo_plantable_on; age, leaves i stage; raste samo brasnom
	BambooSapling,      // BambooSaplingBlock: mladica; postaje bambus kad je iznad bambus
	BigDripleaf,        // BigDripleafBlock: list na stabljici; nagne se (tilt) kad lik stane na njega
	BigDripleafStem,    // BigDripleafStemBlock: stabljika izmedu podloge i lista
	Chest,              // ChestBlock: facing prema igracu, type single/left/right po susjednoj skrinji; lid = poklopac podignut (nije Minecraftovo)
	Barrel,             // BarrelBlock: facing (6 smjerova) suprotno od pogleda, open dok je prozor otvoren
	Composter,          // ComposterBlock: level 0-8 puni se predmetima (Compostables.json), na 8 daje kostano brasno
	FlowerPot,          // FlowerPotBlock: prazna tegla prima biljku desnim klikom (PottedPlant), puna je vraca
	Shelf,              // ShelfBlock: tri polja; desni klik zamijeni hrpu iz ruke s poljem pod nisanom (bez struje)
	Jukebox,            // JukeboxBlock: ploca iz ruke ide unutra i svira (has_record), klik bez ploce je izbaci
	DecoratedPot,       // DecoratedPotBlock: jedna hrpa ulazi komad po komad i posuda se zaljulja; alat je razbije (cracked)
	Spawner,            // SpawnerBlock: stvara stvorenja po BaseSpawner; vrstu mu zadaje jaje za stvaranje
	Lantern,            // LanternBlock: stoji na sredini gornje stranice bloka ispod ili visi (hanging) sa sredine donje stranice bloka iznad
	AmethystCluster,    // AmethystClusterBlock (pupoljak i grozd ametista): facing = kliknuta stranica, na cvrstoj stranici bloka iza sebe
	Slime,              // SlimeBlock: odbije lika koji padne na njega (bez Shifta) i uspori onoga koji hoda po njemu (UVoxelCharacterMovement)
	Cobweb,             // WebBlock: lik u njemu se krece pomakom pomnozenim s (0.25, 0.05, 0.25), brzina mu se svaki tick ponisti
	Bell,               // BellBlock: pod, strop, jedan ili dva zida; desni klik po pravoj strani zazvoni i zaljulja tijelo (shaking, nije Minecraftovo)
	Skull,              // SkullBlock (glava moba): rotation (16 smjerova) prema igracu; bez uvjeta opstanka
	WallSkull           // WallSkullBlock: facing od prvog vodoravnog susjeda koji nije zamjenjiv; ne otpada kad ga nestane
};

/**
 * Blokovi kojima updateShape bez oslonca samo zakaze tick za jedan tick, a tick ih razbije (destroyBlock): viseca
 * mahovina, spiljske vrijeze (GrowingPlantBlock), bambus i stabljika velikog kapljicastog lista. Zato se nizovi
 * rusi blok po blok, tick po tick.
 */
inline bool BreaksOnScheduledTick(EBlockBehavior Behavior)
{
	return Behavior == EBlockBehavior::HangingMoss || Behavior == EBlockBehavior::CaveVines || Behavior == EBlockBehavior::CaveVinesPlant
		|| Behavior == EBlockBehavior::Bamboo || Behavior == EBlockBehavior::BigDripleafStem;
}

/** Znakovi (Minecraftov SignBlock): imaju tekst s dvije strane */
inline bool IsSignBehavior(EBlockBehavior Behavior)
{
	return Behavior == EBlockBehavior::StandingSign || Behavior == EBlockBehavior::WallSign
		|| Behavior == EBlockBehavior::CeilingHangingSign || Behavior == EBlockBehavior::WallHangingSign;
}

/**
 * Tekst znaka (JSON "sign", Docs/PLAN_AllBlocks.md, dio 4f2). Minecraftove osi (y gore), jedinica
 * je blok. Tekst se crta kao u AbstractSignRenderer: pomak RenderOrigin, zakret stanja, pomak
 * RenderOffset, za straznju stranu jos pola kruga, pa TextOffset i mjerilo (s, -s, s).
 */
struct FSignTextParams
{
	bool bValid = false;

	/** Visina retka i najveca sirina retka u pikselima fonta (SignBlockEntity 10 i 90, viseci 9 i 60) */
	int32 LineHeight = 10;
	int32 MaxWidth = 90;

	FVector3f RenderOrigin = FVector3f(0.5f);
	FVector3f RenderOffset = FVector3f::ZeroVector;
	FVector3f TextOffset = FVector3f::ZeroVector;
	float TextScale = 1.f / 96.f;

	/** Naslov prozora za upis (en_us.json sign.edit / hanging_sign.edit) */
	FString EditTitle;

	/** Viseci znak u prozoru crta sliku iz textures/gui/hanging_signs; obicni crta model */
	FString GuiTexture;
};

/** Sto kostano brasno radi s blokom (JSON "bonemeal" "type"; Minecraftov BonemealableBlock po klasi) */
enum class EBoneMealType : uint8
{
	None,
	Grass,   // GrassBlock: niska trava i cvijece oko bloka
	Grow,    // blok postaje Block (TallGrassBlock, ShortDryGrassBlock)
	Spread,  // Block na slobodnog vodoravnog susjeda (BushBlock, TallDryGrassBlock)
	Drop,    // ispusti svoj predmet (TallFlowerBlock)
	Below,   // Block ispod, ako je ondje zrak (MangroveLeavesBlock, RootedDirtBlock)
	Age,     // viseca sadnica mangrove odraste za jedan (MangrovePropaguleBlock)
	Feature,     // VegetationPatchFeature iznad bloka (BonemealableFeaturePlacerBlock: mahovina)
	Segment,     // komad vise, na cetiri ispusti svoj predmet (FlowerBedBlock)
	Multiface,   // MultifaceSpreader.spreadFromRandomFaceTowardRandomDirection (GlowLichenBlock)
	HangingMoss, // nova mahovina ispod vrha niza (HangingMossBlock)
	MossyCarpet, // tepih sa stranicama na bloku iznad (MossyCarpetBlock.createTopperWithSideChance)
	Cocoa,           // kakao odraste za jedan (CocoaBlock)
	CaveVines,       // vrijeza dobije bobice (CaveVinesBlock, CaveVinesPlantBlock)
	Bamboo,          // bambus naraste za 1-2 bloka (BambooStalkBlock)
	BambooSapling,   // iznad mladice nastane bambus (BambooSaplingBlock)
	BigDripleaf,     // veliki kapljicasti list naraste za blok (BigDripleafBlock)
	BigDripleafStem, // list na vrhu stabljike naraste za blok (BigDripleafStemBlock)
	SmallDripleaf    // mali list postane veliki nasumicne visine (SmallDripleafBlock)
};

/** Biljka koju feature postavlja, s tezinom (weighted_state_provider) */
struct FBoneMealVegetation
{
	EBlockType Block = EBlockType::Air;   // Air = blok kojeg igra jos nema: izvuce se, ali se nista ne postavi
	TMap<FString, FString> Properties;
	int32 Weight = 1;
};

/** VegetationPatchConfiguration (configured_feature iz jara, povrsina floor) */
struct FBoneMealFeature
{
	EBlockType Ground = EBlockType::Air;
	FString ReplaceableTag;
	FIntPoint Depth = FIntPoint(1, 1);          // IntProvider: najmanje, najvise
	float ExtraBottomBlockChance = 0.f;
	float ExtraEdgeColumnChance = 0.f;
	int32 VerticalRange = 0;
	FIntPoint XZRadius = FIntPoint(1, 1);
	float VegetationChance = 0.f;
	TArray<FBoneMealVegetation> Vegetation;
};

/** Pravilo kostanog brasna bloka (JSON "bonemeal", Docs/PLAN_AllBlocks.md, dio 6c) */
struct FBoneMealRule
{
	EBoneMealType Type = EBoneMealType::None;

	/** Blok koji brasno stvara (Grow, Spread, Below); Air = blok kojeg igra jos nema, pravilo ne vrijedi */
	EBlockType Block = EBlockType::Air;

	/** Svojstva stanja stvorenog bloka (viseca sadnica mangrove: hanging=true) */
	TMap<FString, FString> Properties;

	/** Feature: podloga i vegetacija (mahovina) */
	FBoneMealFeature Feature;
};

/** Blokovi pricvrsceni na stranicu susjeda (Minecraftov FaceAttachedHorizontalDirectionalBlock) */
inline bool IsFaceAttachedBehavior(EBlockBehavior Behavior)
{
	return Behavior == EBlockBehavior::FaceAttached || Behavior == EBlockBehavior::Lever || Behavior == EBlockBehavior::Button;
}

/**
 * Svojstvo stanja jednog bloka (JSON "properties"), npr. facing s vrijednostima
 * north/south/west/east. Stanje je broj u mjesovitoj bazi: vrijednost svojstva je
 * (State / Multiplier) % Values.Num(), redom vrijednosti iz JSON-a.
 */
struct FBlockStateProperty
{
	FString Name;
	TArray<FString> Values;

	/** Ruka svojstva (BlockStateProperties); nullptr ako je nema (greska pri ucitavanju) */
	const FBlockProperty* Property = nullptr;
	int32 Multiplier = 1;

	/** Indeks vrijednosti u ruci po indeksu u Values, i obrnuto (INDEX_NONE = blok tu vrijednost nema) */
	TArray<int8> ToPropertyIndex;
	TArray<int8> FromPropertyIndex;

	int32 GetLocalIndex(uint16 State) const { return (State / Multiplier) % Values.Num(); }
	uint16 WithLocalIndex(uint16 State, int32 Index) const { return (uint16)(State + (Index - GetLocalIndex(State)) * Multiplier); }
};

/** Strane svijeta za svojstvo "facing": north = -Y, south = +Y, west = -X, east = +X (kao Minecraft uz z -> Y). */
namespace BlockFacing
{
	inline FIntVector DirectionFromName(const FString& Name)
	{
		if (Name == TEXT("north")) { return FIntVector(0, -1, 0); }
		if (Name == TEXT("south")) { return FIntVector(0, 1, 0); }
		if (Name == TEXT("west")) { return FIntVector(-1, 0, 0); }
		if (Name == TEXT("east")) { return FIntVector(1, 0, 0); }
		if (Name == TEXT("up")) { return FIntVector(0, 0, 1); }
		if (Name == TEXT("down")) { return FIntVector(0, 0, -1); }
		return FIntVector::ZeroValue;
	}

	inline const TCHAR* NameFromDirection(const FIntVector& Dir)
	{
		if (Dir == FIntVector(0, -1, 0)) { return TEXT("north"); }
		if (Dir == FIntVector(0, 1, 0)) { return TEXT("south"); }
		if (Dir == FIntVector(-1, 0, 0)) { return TEXT("west"); }
		if (Dir == FIntVector(1, 0, 0)) { return TEXT("east"); }
		if (Dir == FIntVector(0, 0, 1)) { return TEXT("up"); }
		if (Dir == FIntVector(0, 0, -1)) { return TEXT("down"); }
		return TEXT("");
	}

	/** Direction.getClockWise gledano odozgo: north -> east -> south -> west */
	inline FIntVector ClockWise(const FIntVector& Direction)
	{
		return FIntVector(-Direction.Y, Direction.X, 0);
	}

	/** Direction.getCounterClockWise gledano odozgo: north -> west -> south -> east */
	inline FIntVector CounterClockWise(const FIntVector& Direction)
	{
		return FIntVector(Direction.Y, -Direction.X, 0);
	}
}

/**
 * Definicija bloka - sadrži sve podatke potrebne za spawn i ponašanje bloka.
 * Registrira se u UBlockRegistry.
 */
USTRUCT(BlueprintType)
struct MINECRAFTCLONE_API FBlockDefinition
{
	GENERATED_BODY()

	/** Tip bloka */
	UPROPERTY(EditAnywhere, Category = "Block")
	EBlockType BlockType = EBlockType::Air;

	/**
	 * Predmet bloka za UBlockRegistry::GetItemTypeForBlock. Pri lomu ispada ono sto kaze
	 * Minecraftova tablica plijena (Content/Data/LootTables, LootTable.h); samo blok
	 * bez tablice (Limestone) ispusti jedan komad ovog predmeta.
	 */
	UPROPERTY(EditAnywhere, Category = "Block")
	EItemType DropItemType = EItemType::None;

	/** Item iz kojeg se može postaviti ovaj blok (None = ne može se postaviti) */
	UPROPERTY(EditAnywhere, Category = "Block")
	EItemType PlaceableFromItem = EItemType::None;

	/**
	 * Vrijeme potrebno za uništenje bloka golom rukom (sekunde). Kao u Minecraftu:
	 * 0 = puca trenutno (baklja), negativno = ne može se iskopati (Bedrock).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Block")
	float TimeToDestroy = 1.5f;

	/**
	 * Klasa alata koja ubrzava kopanje ovog bloka (JSON "toolClass":
	 * "axe"/"pickaxe"/"shovel"). None = nijedan alat ne pomaže.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Block")
	EToolClass ToolClass = EToolClass::None;

	/**
	 * Zahtijeva li blok pravi alat za drop (Minecraft "canHarvest", JSON
	 * "requiresTool"). Bez njega kopanje traje 5/1.5 puta dulje i blok se
	 * razbije bez dropa.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Block")
	bool bRequiresTool = false;

	/**
	 * Najmanja razina alata koja ostavlja drop (JSON "requiredToolTier":
	 * "Stone"/"Iron"/"Diamond"); vrijedi samo uz "requiresTool". None = bilo
	 * koji alat prave klase.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Block")
	EToolTier RequiredToolTier = EToolTier::None;

	/**
	 * Sound grupa bloka (JSON "soundGroup": "stone"/"wood"/"gravel"/"grass"/
	 * "basalt"). None = blok nema vlastite zvukove i dobiva Stone fallback.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Block")
	EBlockSoundGroup SoundGroup = EBlockSoundGroup::None;

	/** Ime bloka za prikaz */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Block")
	FText DisplayName;

	/** Putanja do static mesh asseta */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Block")
	FSoftObjectPath Mesh;

	/** Putanja do materijala */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Block")
	FSoftObjectPath Material;

	/** Boja li se blok po biomu i kojim tintom (JSON "biomeTint": "grass"/"foliage") */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Block")
	EBiomeTintType BiomeTint = EBiomeTintType::None;

	/** Interakcija na desni klik (None = blok nije interaktivan) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Block")
	EBlockInteraction Interaction = EBlockInteraction::None;

	// === Svojstva bloka po Minecraftu (Docs/PLAN_Torches.md) ===

	/** Razina svjetla koju blok daje svojoj celiji, 0..15 (JSON "lightLevel"; baklja 14) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Block", meta = (ClampMin = "0", ClampMax = "15"))
	int32 LightLevel = 0;

	/** Pravila postavljanja i opstanka (JSON "behavior") */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Block")
	EBlockBehavior Behavior = EBlockBehavior::None;

	/**
	 * Ima li blok koliziju (JSON "collision", default true). Blok bez kolizije
	 * nije puna kocka: ne sakriva stranice susjeda, propusta igraca i mobove i
	 * pogada ga samo zraka nisana.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Block")
	bool bHasCollision = true;

	/**
	 * Ispunjava li blok cijelu celiju (JSON "fullCube", default = "collision").
	 * Puna kocka sakriva stranice susjeda. Ploca ima koliziju, ali nije puna kocka.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Block")
	bool bFullCube = true;

	/** Zaustavlja li blok svjetlo blokova (JSON "blocksLight", default true; lisce i baklja false) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Block")
	bool bBlocksLight = true;

	/** Jesu li stranice bloka cvrst oslonac za baklju i slicno (JSON "sturdy", default true; lisce false) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Block")
	bool bSturdy = true;

	/**
	 * Reagira li blok na nasumicni tick (JSON "randomTicks", Minecraftov
	 * isRandomlyTicking): svijet ga povremeno izabere i pusti da napravi korak
	 */
	bool bRandomTicks = false;

	/** Koliko tickova gumb ostaje pritisnut (JSON "pressTicks"; kameni 20, drveni 30) */
	int32 PressTicks = 20;

	/** Trenje bloka (JSON "friction", Minecraftov BlockBehaviour.friction): zadano 0.6, sluz 0.8, led 0.98 */
	float Friction = 0.6f;

	/** Broj polja sadrzaja bloka (JSON "containerSize", FBlockEntity); 0 = blok nema sadrzaj. Pec 3. */
	int32 ContainerSize = 0;

	/**
	 * Recepti koje pec prima (JSON "recipeType": smelting, blasting, smoking; AbstractFurnaceBlockEntity.recipeType).
	 * Visokoj peci i dimilici gorivo gori upola krace (getBurnDuration / 2).
	 */
	ECookingRecipeType FurnaceRecipeType = ECookingRecipeType::Smelting;

	/** Tekst znaka (JSON "sign"); bValid samo za znakove */
	FSignTextParams Sign;

	/**
	 * Zakret stanja u stupnjevima koji je registry unaprijed ugradio u model (varijanta s "shape",
	 * znak), pa StateYaw za to stanje ostaje 0. Tekst znaka se crta istim zakretom.
	 */
	TArray<float> StateBakedYaw;

	/**
	 * Gornja stranica drzi baklju u sredini (JSON "supportsCenter", Minecraftov
	 * SupportType.CENTER): zid, ograda, staklena ploca. Puna stranica (sturdy) to ukljucuje.
	 */
	bool bSupportsCenter = false;

	/**
	 * Block.canSupportCenter po stanju (JSON "centerSupport": kljuc stanja -> "du"), kad se mijenja sa stanjem:
	 * bit 0 = sredina donje stranice, bit 1 = gornje. Stojeci fenjer drzi odozdo, viseci nista; lanac samo po osi y.
	 * Prazno = po vrsti (puna stranica, bSupportsCenter gore, oznaka center_support_down dolje).
	 */
	TArray<uint8> StateCenterSupport;

	/**
	 * Minecraftova kolizija po stanju (JSON "collision": kljuc stanja -> kutije u pikselima),
	 * u prostoru modela stanja (bez zakreta stanja), u jedinicama bloka (-0.5..0.5).
	 * Prazno polje = blok koristi kutiju oko modela; prazan popis stanja = stanje je prolazno
	 * (otvorena vrata ograde). Ograda i zid su visoki 1.5 bloka, stepenice dvije kutije.
	 */
	TArray<TArray<FBox>> StateCollision;

	/** Otvara li ga desni klik (JSON "openByHand", BlockSetType.canOpenByHand); zeljezna vrata ne */
	bool bOpenByHand = true;

	/** Blok u koji ga sjekira pretvori desnim klikom (JSON "strippedBlock", AxeItem.STRIPPABLES); Air = nijedan */
	EBlockType StrippedBlock = EBlockType::Air;

	/** Blok u koji ga skare izrezbare desnim klikom (JSON "shearsCarve", PumpkinBlock.useItemOn); Air = nijedan */
	EBlockType ShearsCarveBlock = EBlockType::Air;

	/**
	 * Bakar (JSON "weathering", ChangeOverTimeBlock): stupanj oksidacije 0-3 (WeatheringCopper.WeatherState),
	 * -1 = blok ne oksidira (i s voskom). Chance = getChanceModifier (neoksidirani 0.75, ostali 1).
	 */
	int8 WeatheringAge = -1;
	float WeatheringChance = 1.f;

	/** Sljedeci stupanj oksidacije (WeatheringCopper.NEXT_BY_BLOCK); Air = posljednji ili ne oksidira */
	EBlockType WeatheringNext = EBlockType::Air;

	/** Prethodni stupanj (PREVIOUS_BY_BLOCK, obrnuta NEXT_BY_BLOCK): u njega ga sjekira ostruze */
	EBlockType WeatheringPrevious = EBlockType::Air;

	/** Inacica s voskom (JSON "waxedBlock", HoneycombItem.WAXABLES); Air = sace na njega ne djeluje */
	EBlockType WaxedBlock = EBlockType::Air;

	/** Inacica bez voska (HoneycombItem.WAX_OFF_BY_BLOCK, obrnuta WAXABLES): u nju sjekira skine vosak */
	EBlockType UnwaxedBlock = EBlockType::Air;

	/** Cestica plamena baklje (JSON "flameParticle", TorchBlock.flameParticle); None = obicni plamen */
	FName FlameParticle;

	/** Biljka u tegli (JSON "pottedPlant", FlowerPotBlock.potted); Air = prazna tegla ili blok nije tegla */
	EBlockType PottedPlant = EBlockType::Air;

	/** Predmeti koji blok razbiju u krhotine (JSON "shatterTools", oznaka breaks_decorated_pots); ukrasna posuda */
	TArray<EItemType> ShatterTools;

	/** Zvuk razbijenog stanja (JSON "crackedSoundGroup", DecoratedPotBlock.getSoundType uz cracked=true); None = isti */
	EBlockSoundGroup CrackedSoundGroup = EBlockSoundGroup::None;

	/** Kostano brasno (JSON "bonemeal"); Type None = blok ne reagira na brasno */
	FBoneMealRule BoneMeal;

	/** Biljka stoji i na ovim blokovima, uz oznaku dirt (JSON "placeOn"; azaleja i sadnica mangrove na glini) */
	TArray<EBlockType> PlaceOn;

	/** Biljka stoji na ovoj oznaci umjesto na oznaci dirt (JSON "placeOnTag"; suha vegetacija na pijesku i terakoti) */
	FString PlaceOnTag;

	/**
	 * Minecraftov canBeReplaced (JSON "replaceable"; niska trava, mrtvi grm): predmet postavljen na blok ili
	 * kraj njega zauzme njegovo mjesto, osim predmeta tog istog bloka
	 */
	bool bReplaceable = false;

	/**
	 * Nasumicni pomak modela po polozaju (JSON "offset", Minecraftov OffsetType): 0 = bez, 1 = XZ, 2 = XYZ.
	 * Najveci pomak u blokovima (maxHorizontalOffset 0.25, maxVerticalOffset 0.2). AVoxelWorld::GetBlockOffset.
	 */
	uint8 OffsetType = 0;
	float MaxHorizontalOffset = 0.25f;
	float MaxVerticalOffset = 0.2f;

	/** Obris prati pomak (JSON "shapeOffset"; cvijet), inace ostaje na sredini celije (trava) */
	bool bShapeOffset = false;

	/** Svojstva stanja (JSON "properties"); prazno = blok ima jedno stanje */
	TArray<FBlockStateProperty> StateProperties;

	/** Zakret modela oko okomite osi po stanju, u stupnjevima (JSON "variants" -> "yaw"); prazno = bez zakreta */
	TArray<float> StateYaw;

	/**
	 * Cijeli polozaj modela po stanju, kao u Minecraftovom blockstates JSON-u:
	 * zakret oko osi x (JSON "variants" -> "x": gumb na zidu 90, na stropu 180),
	 * zatim oko okomite osi ("yaw"), zatim pomak ("offset" u Minecraftovim
	 * pikselima: gornja ploca [0, 8, 0]). Pomak je spremljen u nasim osima i u
	 * jedinici "blok". Prazno = bez varijanti.
	 */
	TArray<FTransform> StateTransform;

	/** Razina svjetla po stanju (JSON "variants" -> "lightLevel"; pec koja gori 13); prazno = LightLevel u svim stanjima */
	TArray<uint8> StateLightLevel;

	/**
	 * Inacica izgleda po stanju (JSON "variants" -> "variant"): broj koji materijal
	 * bloka dobije uz instancu i njime bira slicicu (pec koja gori = 1). Prazno = 0.
	 */
	TArray<float> StateVariant;

	/**
	 * Obris za ciljanje za stanje bez zakreta (JSON "shape": x1, y1, z1, x2, y2, z2
	 * u Minecraftovim pikselima). Spremljen u nasim osima i u jedinici "blok":
	 * celija je kocka od -0.5 do 0.5.
	 */
	bool bHasShape = false;
	FBox Shape = FBox(ForceInit);

	/**
	 * Obris po stanju (JSON "stateShapes": kljuc stanja -> x1, y1, z1, x2, y2, z2 u Minecraftovim
	 * pikselima), za blokove slozene iz dijelova (latice, lisaj, povijusa). Iste osi i jedinica kao
	 * Shape; stanje bez obrisa ima nevaljanu kutiju.
	 */
	TArray<FBox> StateShapes;

	/** Indeks u Models po imenu iz JSON "models" (poklopac skrinje "single_lid" ne koristi nijedno stanje) */
	TMap<FString, int32> ModelIndexByName;

	/**
	 * Tocka oko koje se okrece poklopac skrinje (JSON "chestLidPivot", pomak dijela lid u ChestModel),
	 * u Minecraftovim pikselima celije; samo za ponasanje Chest
	 */
	FVector3f ChestLidPivot = FVector3f::ZeroVector;

	/**
	 * Tocka oko koje se ljulja tijelo zvona (JSON "bellPivot", pomak dijela bell_body u BellModel),
	 * u Minecraftovim pikselima celije; samo za ponasanje Bell
	 */
	FVector3f BellPivot = FVector3f::ZeroVector;

	/** Model bloka koji nije kocka (JSON "model"); nullptr = Mesh. Isto sto i Models[0]. */
	TSharedPtr<const FBlockModel> Model;

	/**
	 * Svi modeli bloka, kao u Minecraftovom blockstates JSON-u: "model" je prvi,
	 * slijede imenovani iz "models", pa modeli slozeni iz dijelova ("multipart":
	 * po jedan za svaku razlicitu kombinaciju dijelova). Prazno = Mesh.
	 */
	TArray<TSharedPtr<const FBlockModel>> Models;

	/** Indeks u Models po stanju (JSON "variants" -> "model", "multipart"); prazno = svako stanje koristi model 0 */
	TArray<uint16> StateModel;

	/** Model koji blok ima u stanju State */
	int32 GetStateModel(uint16 State) const
	{
		return StateModel.IsValidIndex(State) ? StateModel[State] : 0;
	}

	/** Broj stanja = umnozak broja vrijednosti svih svojstava (najmanje 1) */
	int32 GetNumStates() const
	{
		int32 Count = 1;
		for (const FBlockStateProperty& Property : StateProperties)
		{
			Count *= FMath::Max(Property.Values.Num(), 1);
		}
		return Count;
	}

	/** Svojstvo bloka s rukom Property; nullptr ako ga blok nema */
	const FBlockStateProperty* FindStateProperty(const FBlockProperty& Property) const
	{
		for (const FBlockStateProperty& Slot : StateProperties)
		{
			if (Slot.Property == &Property)
			{
				return &Slot;
			}
		}
		return nullptr;
	}

	/** Svojstvo bloka po imenu (ucitavanje: kljucevi varijanti, nacrti, konfiguracija); nullptr ako ga nema */
	const FBlockStateProperty* FindStatePropertyByName(const FString& Name) const
	{
		return StateProperties.FindByPredicate([&Name](const FBlockStateProperty& Slot) { return Slot.Name == Name; });
	}

	/** StateHolder.hasProperty */
	bool HasProperty(const FBlockProperty& Property) const
	{
		return FindStateProperty(Property) != nullptr;
	}

	/** StateHolder.getValue: vrijednost svojstva u stanju. Blok bez svojstva je greska (ensure) i vraca prvu vrijednost ruke. */
	template<typename T>
	T GetValue(uint16 State, const TBlockProperty<T>& Property) const
	{
		const FBlockStateProperty* Slot = FindStateProperty(Property);
		if (!ensureMsgf(Slot, TEXT("Blok %d nema svojstvo %s"), (int32)BlockType, *Property.GetName()))
		{
			return Property.FromIndex(0);
		}
		return Property.FromIndex(Slot->ToPropertyIndex[Slot->GetLocalIndex(State)]);
	}

	/** StateHolder.getOptionalValue: vrijednost svojstva ili nista ako ga blok nema */
	template<typename T>
	TOptional<T> GetOptionalValue(uint16 State, const TBlockProperty<T>& Property) const
	{
		const FBlockStateProperty* Slot = FindStateProperty(Property);
		return Slot ? TOptional<T>(Property.FromIndex(Slot->ToPropertyIndex[Slot->GetLocalIndex(State)])) : TOptional<T>();
	}

	/**
	 * StateHolder.setValue: stanje jednako State, osim sto svojstvo ima vrijednost Value.
	 * Vrijednost koju blok nema (gore za vodoravni facing) vraca State; blok bez svojstva je greska (ensure).
	 */
	template<typename T>
	uint16 SetValue(uint16 State, const TBlockProperty<T>& Property, const T& Value) const
	{
		const FBlockStateProperty* Slot = FindStateProperty(Property);
		if (!ensureMsgf(Slot, TEXT("Blok %d nema svojstvo %s"), (int32)BlockType, *Property.GetName()))
		{
			return State;
		}
		const int32 PropertyIndex = Property.ToIndex(Value);
		const int32 Local = Slot->FromPropertyIndex.IsValidIndex(PropertyIndex) ? Slot->FromPropertyIndex[PropertyIndex] : INDEX_NONE;
		return Local == INDEX_NONE ? State : Slot->WithLocalIndex(State, Local);
	}

	/** Ima li blok vrijednost Value svojstva Property (Property.getPossibleValues) */
	template<typename T>
	bool AllowsValue(const TBlockProperty<T>& Property, const T& Value) const
	{
		const FBlockStateProperty* Slot = FindStateProperty(Property);
		const int32 PropertyIndex = Property.ToIndex(Value);
		return Slot && Slot->FromPropertyIndex.IsValidIndex(PropertyIndex) && Slot->FromPropertyIndex[PropertyIndex] != INDEX_NONE;
	}

	/** Ime vrijednosti svojstva Name u stanju (ucitavanje i ispis); prazno ako svojstvo ne postoji */
	FString GetValueName(uint16 State, const FString& Name) const
	{
		const FBlockStateProperty* Slot = FindStatePropertyByName(Name);
		return Slot ? Slot->Values[Slot->GetLocalIndex(State)] : FString();
	}

	/** Ime vrijednosti svojstva u stanju, kao u JSON-u (ispis); prazno ako blok nema svojstvo */
	template<typename T>
	FString GetValueName(uint16 State, const TBlockProperty<T>& Property) const
	{
		const TOptional<T> Value = GetOptionalValue(State, Property);
		return Value.IsSet() ? BlockStateProperties::GetValueName(Property, Value.GetValue()) : FString();
	}

	/** Stanje jednako State, osim sto svojstvo Name ima vrijednost Value (ucitavanje). Nepoznato svojstvo ili vrijednost vraca State. */
	uint16 SetValueByName(uint16 State, const FString& Name, const FString& Value) const
	{
		const FBlockStateProperty* Slot = FindStatePropertyByName(Name);
		const int32 Local = Slot ? Slot->Values.IndexOfByKey(Value) : INDEX_NONE;
		return Local == INDEX_NONE ? State : Slot->WithLocalIndex(State, Local);
	}

	/** Block.withPropertiesOf: zadano stanje ovog bloka sa svim svojstvima koja ima i From u stanju State */
	uint16 WithPropertiesOf(const FBlockDefinition& From, uint16 State) const
	{
		uint16 Result = 0;
		for (const FBlockStateProperty& Slot : StateProperties)
		{
			const FBlockStateProperty* FromSlot = Slot.Property ? From.FindStateProperty(*Slot.Property) : nullptr;
			if (FromSlot)
			{
				const int32 Local = Slot.FromPropertyIndex[FromSlot->ToPropertyIndex[FromSlot->GetLocalIndex(State)]];
				Result = Local == INDEX_NONE ? Result : Slot.WithLocalIndex(Result, Local);
			}
		}
		return Result;
	}

	/** Zakret stanja ugraden u model (znak: getYRotationDegrees), 0 ako ga nema */
	float GetStateBakedYaw(uint16 State) const
	{
		return StateBakedYaw.IsValidIndex(State) ? StateBakedYaw[State] : 0.f;
	}

	/** Zakret modela za stanje (0 ako blok nema varijante) */
	float GetStateYaw(uint16 State) const
	{
		return StateYaw.IsValidIndex(State) ? StateYaw[State] : 0.f;
	}

	/** Polozaj modela za stanje u lokalnom prostoru bloka; pomak pomnozen s BlockSize */
	FTransform GetStateTransform(uint16 State, float BlockSize) const
	{
		if (!StateTransform.IsValidIndex(State))
		{
			return FTransform::Identity;
		}
		FTransform Result = StateTransform[State];
		Result.SetLocation(Result.GetLocation() * BlockSize);
		return Result;
	}

	/** Razina svjetla koju blok daje u stanju State */
	int32 GetStateLightLevel(uint16 State) const
	{
		return StateLightLevel.IsValidIndex(State) ? StateLightLevel[State] : LightLevel;
	}

	/** Inacica izgleda za stanje (0 ako blok ima jedan izgled) */
	float GetStateVariant(uint16 State) const
	{
		return StateVariant.IsValidIndex(State) ? StateVariant[State] : 0.f;
	}

	/** Smjer u koji blok gleda (svojstvo "facing"); nula ako ga nema */
	FIntVector GetFacing(uint16 State) const
	{
		return GetOptionalValue(State, BlockStateProperties::Facing).Get(FIntVector::ZeroValue);
	}

	/** Je li definicija validna */
	bool IsValid() const { return BlockType != EBlockType::Air; }
};

class UStaticMesh;
class UMaterialInterface;

/**
 * Razrijeseni asseti bloka - gotovi pointeri dobiveni jednim TryLoad-om po assetu.
 * Cache-ira se u AVoxelWorld (BuildBlockAssetCache) da se izbjegne TryLoad po svakom bloku.
 */
USTRUCT()
struct MINECRAFTCLONE_API FBlockAssets
{
	GENERATED_BODY()

	UPROPERTY()
	UStaticMesh* Mesh = nullptr;

	UPROPERTY()
	UMaterialInterface* Material = nullptr;

	/**
	 * Mesh po modelu bloka (FBlockDefinition::Models); [0] je Mesh. Ostali
	 * nastaju kad zatrebaju (AVoxelWorld::GetModelMesh), nullptr = jos nije izgraden.
	 */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMesh>> ModelMeshes;
};

/**
 * Nacin prikaza itema u inventory/hotbar UI-ju i u ruci (JSON polje "display").
 * type "block": ikona je generirana izometrijska kocka bloka Block -
 * ucitava se po konvenciji /Game/Items/Generated/T_Item_<Block>
 * (generira je Tools > MinecraftClone > Generate Items Sprites).
 * type "sprite": rucno nacrtana flat tekstura itema (mac, alat, hrana) -
 * ucitava se po konvenciji /Game/Items/Textures/T_Item_<Texture>.
 * type "none": nema ikone (transparent placeholder).
 */
USTRUCT(BlueprintType)
struct MINECRAFTCLONE_API FItemDisplayDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	FString Type = TEXT("none");

	/** Ime bloka (EBlockType vrijednost) ciji se izgled prikazuje, za type "block" */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	FString Block;

	/** Ime teksture (bez T_Item_ prefiksa), za type "sprite" */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	FString Texture;
};

/**
 * Pjesma ploce za gramofon (JSON "jukeboxSong"; JukeboxPlayable -> data/minecraft/jukebox_song):
 * dogadaj zvuka, trajanje, izlaz komparatora, opis i natpis "Now Playing: %s" (record.nowPlaying).
 */
USTRUCT()
struct MINECRAFTCLONE_API FJukeboxSongDefinition
{
	GENERATED_BODY()

	/** Dogadaj zvuka bez "minecraft:" (music_disc.13); None = predmet nije ploca */
	UPROPERTY()
	FName SoundEvent;

	UPROPERTY()
	float LengthInSeconds = 0.f;

	UPROPERTY()
	int32 ComparatorOutput = 0;

	UPROPERTY()
	FString Description;

	UPROPERTY()
	FString NowPlaying;

	bool IsValid() const { return !SoundEvent.IsNone(); }

	/** JukeboxSong.lengthInTicks: Mth.ceil(lengthInSeconds * 20) */
	int32 LengthInTicks() const { return FMath::CeilToInt(LengthInSeconds * 20.f); }
};

/**
 * Jaje za stvaranje (JSON "spawnEgg"; SpawnEggItem s komponentom ENTITY_DATA): vrsta stvorenja bez
 * "minecraft:" i njegove dimenzije u blokovima (EntityType.getWidth/getHeight), kojima stvaratelj
 * provjerava mjesto i broji stvorenja oko sebe. Friendly = MobCategory.isFriendly.
 */
USTRUCT()
struct MINECRAFTCLONE_API FSpawnEggDefinition
{
	GENERATED_BODY()

	/** Vrsta stvorenja (sheep, zombie); None = predmet nije jaje */
	UPROPERTY()
	FName Entity;

	UPROPERTY()
	float Width = 0.f;

	UPROPERTY()
	float Height = 0.f;

	/** Cita ga BlockRegistry (JsonObjectToUStruct trazi "bFriendly") */
	bool bFriendly = true;

	bool IsValid() const { return !Entity.IsNone(); }
};

/**
 * Definicija itema - sadrži podatke za item drop vizuale i UI.
 * Registrira se u UBlockRegistry.
 */
USTRUCT(BlueprintType)
struct MINECRAFTCLONE_API FItemDefinition
{
	GENERATED_BODY()

	/** Tip itema */
	UPROPERTY(EditAnywhere, Category = "Item")
	EItemType ItemType = EItemType::None;

	/** Ime itema za prikaz */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	FText DisplayName;

	/** Putanja do static mesh asseta (mini verzija za drop) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	FSoftObjectPath Mesh;

	/** Putanja do materijala */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	FSoftObjectPath Material;

	/** Maksimalan stack size (64 = default Minecraft stil) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	int32 MaxStackSize = 64;

	/** Nacin prikaza u UI (JSON polje "display") */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	FItemDisplayDefinition Display;

	/**
	 * Zidna inacica bloka koji predmet postavlja (JSON "wallBlock"; Minecraft
	 * StandingAndWallBlockItem). Air = predmet postavlja samo jedan blok.
	 */
	UPROPERTY(EditAnywhere, Category = "Item")
	EBlockType WallBlock = EBlockType::Air;

	/**
	 * Koliko tickova (1/20 s) predmet gori kao gorivo u peci (JSON "burnTime";
	 * Minecraft FuelValues: ugljen 1600, daske 300, stap 100). 0 = nije gorivo.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	int32 BurnTime = 0;

	/**
	 * Boja teksta koju predmet daje znaku (JSON "signTextColor"; DyeItem kao SignApplicator,
	 * DyeColor.textColor 0xRRGGBB). -1 = predmet ne boji znak.
	 */
	UPROPERTY(EditAnywhere, Category = "Item")
	int32 SignTextColor = -1;

	/** Pjesma ploce (JSON "jukeboxSong"); nevaljana = predmet ne ide u gramofon */
	UPROPERTY()
	FJukeboxSongDefinition JukeboxSong;

	/** Jaje za stvaranje (JSON "spawnEgg"); nevaljano = predmet nije jaje */
	UPROPERTY()
	FSpawnEggDefinition SpawnEgg;

	/** Predmet bez izvora u igri (JSON "showcase"; kost, sace): lezi u izlozbi kod spawna */
	bool bShowcase = false;

	/**
	 * Luk (JSON "bowPower", Docs/PLAN_Bow.md): brzina hica punim lukom u blokovima po ticku.
	 * Minecraftov BowItem ima 3; nasi lukovi se razlikuju samo po ovom broju. 0 = nije luk.
	 */
	UPROPERTY()
	float BowPower = 0.f;

	/** Strijela (JSON "arrowDamage"): osnovna steta, AbstractArrow.baseDamage (obicna 2). 0 = nije strijela */
	UPROPERTY()
	float ArrowDamage = 0.f;

	/** Slika strijele u letu (JSON "projectileTexture"): /Game/Items/Textures/T_Projectile_<ime>, 32x32 */
	UPROPERTY()
	FString ProjectileTexture;

	/** Je li definicija validna */
	bool IsValid() const { return ItemType != EItemType::None; }
};
