#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "BlockCatalog.h"
#include "ItemCatalog.h"
#include "BiomeCatalog.h"
#include "SoundCatalog.h"
#include "LootTableCatalog.h"
#include "EntityType.h"
#include "BlockStateCache.h"
#include "BlockRegistry.generated.h"

class USoundBase;
class USoundAttenuation;

class FLootTable;

/**
 * Podaci igre iz Content/Data (GameInstanceSubsystem, zivi kroz cijelu sesiju). Ucitava ih i drzi u zasebnim
 * katalozima - blokovi, predmeti, zvukovi, biomi, tablice plijena - a ostatku igre je fasada nad njima: cesti
 * upiti su metode registra, a cijeli katalog daje GetBlocks(), GetItems()... Asseti za prikaz predmeta su u
 * UItemRenderCache.
 *
 *   const FBlockDefinition* Def = UBlockRegistry::Get(this)->GetBlockDefinition(EBlockType::Dirt);
 */

UCLASS()
class MINECRAFTCLONE_API UBlockRegistry : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** Ucitava sve podatke igre iz Content/Data i slaze kataloge */
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	// === Katalozi ===

	const FBlockCatalog& GetBlocks() const { return Blocks; }
	const FItemCatalog& GetItems() const { return Items; }
	const FBiomeCatalog& GetBiomes() const { return Biomes; }
	const FLootTableCatalog& GetLootTables() const { return LootTables; }
	const FEntityTypeCatalog& GetEntityTypes() const { return EntityTypes; }
	FSoundCatalog& GetSounds() { return Sounds; }

	/** Vrijednosti po vrsti i stanju za vruce petlje (BlockStateBase.Cache); gotove nakon Initialize */
	const FBlockStateCache& GetStateCache() const { return StateCache ? *StateCache : FBlockStateCache::GetDefault(); }

	// === Blokovi ===

	/** Definicija bloka; nullptr ako je nema */
	const FBlockDefinition* GetBlockDefinition(EBlockType BlockType) const { return Blocks.Find(BlockType); }

	/** Blok koji predmet postavlja; nullptr ako predmet ne postavlja blok */
	const FBlockDefinition* GetBlockForItem(EItemType ItemType) const { return Blocks.FindForItem(ItemType); }

	/** Vrsta bloka koju predmet postavlja; Air ako se ne moze postaviti */
	EBlockType GetBlockTypeForItem(EItemType ItemType) const { return Blocks.GetBlockTypeForItem(ItemType); }

	/** Ima li blok Minecraftovu oznaku (Content/Data/Generated/BlockTags.json: walls, fences, wall_post_override...) */
	bool HasBlockTag(EBlockType BlockType, FName Tag) const { return Blocks.HasTag(BlockType, Tag); }

	/** Blokovi oznake; nullptr ako je igra nema */
	const TSet<EBlockType>* GetBlockTagMembers(FName Tag) const { return Blocks.GetTagMembers(Tag); }

	/** Biljka koja stoji na bloku ispod (VegetationBlock i podklase): sadnice, cvijece, trava, dvostruke biljke */
	static bool IsPlantOnGround(EBlockBehavior Behavior);

	/**
	 * VegetationBlock.mayPlaceOn: moze li biljka Def stajati na bloku Below - oznaka dirt (ili placeOnTag)
	 * ili popis placeOn. Isto pravilo koriste AVoxelWorld::CanBlockSurvive i generacija biljaka.
	 */
	bool PlantMayPlaceOn(const FBlockDefinition& Def, EBlockType Below) const;

	/** Tegla s biljkom za blok biljke (FlowerPotBlock.POTTED_BY_CONTENT); Air = biljka ne ide u teglu */
	EBlockType GetPottedBlock(EBlockType Plant) const { return Blocks.GetPottedBlock(Plant); }

	/** WeatheringCopper.getAge: stupanj oksidacije bakrenog bloka (s voskom po inacici bez voska); -1 = nije bakar */
	int32 GetCopperAge(EBlockType Type) const { return Blocks.GetCopperAge(Type); }

	// === Predmeti ===

	/** Definicija predmeta; nullptr ako je nema */
	const FItemDefinition* GetItemDefinition(EItemType ItemType) const { return Items.Find(ItemType); }

	/** Predmet koji blok daje kad nema tablicu plijena; None ako ga nema */
	EItemType GetItemTypeForBlock(EBlockType BlockType) const { return Blocks.GetItemTypeForBlock(BlockType); }

	/** Postavlja li predmet blok */
	bool CanItemBePlaced(EItemType ItemType) const { return Blocks.CanItemBePlaced(ItemType); }

	/** Vjerojatnost da predmet podigne razinu kompostista (ComposterBlock.COMPOSTABLES); negativno = ne kompostira se */
	float GetCompostChance(EItemType Item) const { return Items.GetCompostChance(Item); }

	// === Zvukovi ===

	/**
	 * Nasumicni sample za dogadaj (hit/break/place) na bloku. Blok bez grupe ili grupa koja fali u
	 * BlockSounds.json padaju na Stone uz Error u logu (jednom po vrsti) - zvuk nikad ne nestane.
	 */
	USoundBase* GetRandomBlockSound(EBlockType BlockType, EBlockSoundEvent Event, EBlockSoundGroup GroupOverride = EBlockSoundGroup::None)
	{
		return Sounds.GetRandomBlockSound(BlockType, GetBlockDefinition(BlockType), Event, GroupOverride);
	}

	/** Grupa bloka nakon fallbacka (nikad None ako BlockSounds.json postoji) */
	EBlockSoundGroup GetBlockSoundGroup(EBlockType BlockType) const { return Sounds.GetBlockSoundGroup(GetBlockDefinition(BlockType)); }

	/** Attenuation za zvukove blokova (/Game/Audio/SA_BlockSounds); nullptr ako asset ne postoji */
	USoundAttenuation* GetBlockSoundAttenuation() { return Sounds.GetBlockSoundAttenuation(); }

	/**
	 * Zvuk desnog klika bloka (Generated/BlockUseSounds.json: vrata, poklopac, vrata ograde,
	 * gumb, poluga): slucajni sample Minecraftovog dogadaja s glasnocom i visinom iz sounds.json
	 */
	USoundBase* GetUseSound(EBlockType BlockType, bool bOn, float& OutVolume, float& OutPitch) { return Sounds.GetUseSound(BlockType, bOn, OutVolume, OutPitch); }

	/** Nasumican sample Minecraftovog zvucnog dogadaja (Generated/SoundEvents.json), npr. item.dye.use */
	USoundBase* GetEventSound(FName Event, float& OutVolume, float& OutPitch) { return Sounds.GetEventSound(Event, OutVolume, OutPitch); }

	// === Biomi ===

	/** Biom po indeksu iz Biomes.json; indeks izvan raspona vraca prvi biom (popis nikad nije prazan) */
	const FBiomeDefinition& GetBiome(int32 Index) const { return Biomes.Get(Index); }

	/** Broj registriranih bioma (uvijek >= 1) */
	int32 GetBiomeCount() const { return Biomes.Num(); }

	/** Tint prvog bioma za prikaz predmeta izvan svijeta (drop, ruka, ikona); bijelo za None */
	FLinearColor GetDefaultBiomeTint(EBiomeTintType TintType) const { return Biomes.GetDefaultTint(TintType); }

	// === Tablice plijena ===

	/** Minecraftova tablica plijena bloka (Content/Data/LootTables); nullptr = blok je nema */
	const FLootTable* GetLootTable(EBlockType BlockType) const { return LootTables.GetBlockTable(BlockType); }

	/** Tablica plijena desnog klika (Content/Data/LootTables/Harvest/<ime>.json, npr. cave_vine); nullptr = nema je */
	const FLootTable* GetHarvestLootTable(const FString& Name) const { return LootTables.GetHarvestTable(Name); }

	/** Tablica plijena stvorenja po Minecraftovom id-u bez "minecraft:" ("entities/pig", "entities/sheep/white"); nullptr = nema je */
	const FLootTable* GetEntityLootTable(const FString& TableId) const { return LootTables.GetEntityTable(TableId); }

	// === Stvorenja ===

	/** Vrsta stvorenja po Minecraftovom id-u (sheep, zombie); nullptr = igra je ne poznaje */
	const FEntityTypeDefinition* GetEntityType(FName Id) const { return EntityTypes.Find(Id); }

	/** Registar iz bilo kojeg UObject konteksta */
	static UBlockRegistry* Get(const UObject* WorldContextObject);

protected:
	/** Registriraj blok definiciju */
	void RegisterBlock(const FBlockDefinition& Definition);

	/** Registriraj item definiciju */
	void RegisterItem(const FItemDefinition& Definition);

	/** Učitaj definicije iz Content/Data/Blocks.json odnosno Items.json */
	void LoadBlocksFromJson();
	void LoadItemsFromJson();

	/**
	 * Učitaj sampleove zvukova po grupi iz Content/Data/BlockSounds.json.
	 * Datoteka koja fali ostavlja mapu praznom - blokovi tada nemaju zvuk, ali
	 * igra radi (svaki poziv samo vrati nullptr).
	 */
	void LoadBlockSoundsFromJson();

	/**
	 * Učitaj biome iz Content/Data/Biomes.json. Ako datoteka fali ili je
	 * prazna, registrira jedan fallback biom s bijelim tintom (= današnji
	 * izgled) + UE_LOG(Error) - lista bioma nikad nije prazna.
	 */
	void LoadBiomesFromJson();

	/** Content/Data/LootTables/<id bloka>.json; datoteku pise Scripts/build_loot_tables.py iz jara */
	void LoadLootTablesFromJson();

	/** Content/Data/Generated/BlockTags.json (pise ga Scripts/build_block_data.py) */
	void LoadBlockTagsFromJson();
	/** Content/Data/Generated/ItemTags.json: oznake predmeta za tablice plijena (match_tool "#oznaka") */
	void LoadItemTagsFromJson();

	/** Generated/ItemComponents.json: alat, oruzje i modifikatori atributa (nakon oznaka blokova, pravila alata ih citaju) */
	void LoadItemComponentsFromJson();

	/** Generated/SoundEvents.json i BlockUseSounds.json */
	void LoadUseSoundsFromJson();

	/** Generated/Compostables.json (ComposterBlock.COMPOSTABLES) */
	void LoadCompostablesFromJson();

	/** Generated/Entities.json (EntityType iz jara) i Entities.json (klasa stvorenja u igri) */
	void LoadEntityTypesFromJson();

	/**
	 * Za svaku EBlockType/EItemType vrijednost bez JSON definicije registrira
	 * fallback (defaultna kocka bez materijala = siva) + UE_LOG(Error).
	 * Garantira da registry pokriva cijeli enum pa blok nikad ne nestane iz igre.
	 */
	void RegisterFallbackBlocks();
	void RegisterFallbackItems();

private:
	UPROPERTY()
	FBlockCatalog Blocks;

	UPROPERTY()
	FItemCatalog Items;

	UPROPERTY()
	FBiomeCatalog Biomes;

	UPROPERTY()
	FSoundCatalog Sounds;

	FLootTableCatalog LootTables;

	UPROPERTY()
	FEntityTypeCatalog EntityTypes;

	/** Predracunato iz definicija blokova na kraju Initialize; na heapu jer ima nizove za sve vrste */
	TUniquePtr<FBlockStateCache> StateCache;
};
