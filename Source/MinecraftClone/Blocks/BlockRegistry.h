#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "BlockDefinition.h"
#include "BlockStateCache.h"
#include "ItemMeshExtruder.h"
#include "BlockRegistry.generated.h"

class UTexture2D;
class UMaterialInterface;
class USoundBase;
class USoundAttenuation;

/**
 * Centralni registar svih blokova i itema u igri.
 * GameInstanceSubsystem - automatski se kreira i živi kroz cijelu sesiju.
 *
 * Korištenje:
 *   UBlockRegistry* Registry = GetGameInstance()->GetSubsystem<UBlockRegistry>();
 *   FBlockDefinition* Def = Registry->GetBlockDefinition(EBlockType::Dirt);
 */
class FLootTable;

UCLASS()
class MINECRAFTCLONE_API UBlockRegistry : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** Inicijalizacija - registrira sve blokove */
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	// === Block API ===

	/** Dohvati definiciju bloka po tipu (vraća nullptr ako ne postoji) - samo C++ */
	const FBlockDefinition* GetBlockDefinition(EBlockType BlockType) const;

	/** Dohvati definiciju bloka po tipu (Blueprint verzija - vraća kopiju, IsValid() za provjeru) */
	UFUNCTION(Category = "BlockRegistry")
	FBlockDefinition GetBlockDefinitionCopy(EBlockType BlockType) const;

	/** Dohvati definiciju bloka koji se može postaviti iz danog itema - samo C++ */
	const FBlockDefinition* GetBlockForItem(EItemType ItemType) const;

	/** Dohvati tip bloka za item (za placement) - vraća Air ako se ne može postaviti */
	UFUNCTION(Category = "BlockRegistry")
	EBlockType GetBlockTypeForItem(EItemType ItemType) const;

	/** Dohvati sve registrirane blokove */
	UFUNCTION(BlueprintCallable, Category = "BlockRegistry")
	TArray<FBlockDefinition> GetAllBlockDefinitions() const;

	/** Vrijednosti po vrsti i stanju za vruce petlje (BlockStateBase.Cache); gotove nakon Initialize */
	const FBlockStateCache& GetStateCache() const { return StateCache ? *StateCache : FBlockStateCache::GetDefault(); }

	// === Item API ===

	/** Dohvati definiciju itema po tipu (vraća nullptr ako ne postoji) - samo C++ */
	const FItemDefinition* GetItemDefinition(EItemType ItemType) const;

	/** Dohvati definiciju itema po tipu (Blueprint verzija - vraća kopiju, IsValid() za provjeru) */
	UFUNCTION(Category = "BlockRegistry")
	FItemDefinition GetItemDefinitionCopy(EItemType ItemType) const;

	/** Dohvati tip itema koji pada iz bloka - vraća None ako blok ne droppa ništa */
	UFUNCTION(Category = "BlockRegistry")
	EItemType GetItemTypeForBlock(EBlockType BlockType) const;

	/** Provjeri može li se item postaviti kao blok */
	UFUNCTION(Category = "BlockRegistry")
	bool CanItemBePlaced(EItemType ItemType) const;

	/** Dohvati sve registrirane iteme */
	UFUNCTION(BlueprintCallable, Category = "BlockRegistry")
	TArray<FItemDefinition> GetAllItemDefinitions() const;

	/**
	 * Dohvati generiranu ikonu itema (izometrijski sprite bloka iz
	 * Content/Items/Generated, konvencija T_Item_<Display.Block>).
	 * Jedini izvor istine za "koju teksturu prikazati" - koriste ga i
	 * inventory UI i prikaz itema u ruci.
	 * Vraća nullptr ako item nema block prikaz ili tekstura ne postoji.
	 */
	UFUNCTION(Category = "BlockRegistry")
	UTexture2D* GetItemIconTexture(EItemType ItemType);

	/**
	 * Dohvati materijal bloka koji se postavlja iz danog itema - isti MI koji
	 * koristi teren, pa item u ruci izgleda točno kao blok u svijetu.
	 * Vraća nullptr ako item nije placeable blok ili materijal ne postoji.
	 */
	UFUNCTION(Category = "BlockRegistry")
	UMaterialInterface* GetBlockMaterialForItem(EItemType ItemType);

	/**
	 * Master materijal za flat sprite prikaz itema (M_ItemSprite, texture
	 * parametar "SpriteTexture") - koriste ga prikaz u ruci i item drop.
	 * Vraća nullptr (+ Error u logu) ako asset nije izgrađen.
	 */
	UFUNCTION(BlueprintCallable, Category = "BlockRegistry")
	UMaterialInterface* GetItemSpriteMaterial();

	/**
	 * Dohvati ekstrudirani 3D mesh itema (Minecraft stil: tekstura debljine
	 * 1 piksela s bocnim stranicama po rubovima piksela; FItemMeshExtruder).
	 * Samo za iteme s display type "sprite". Vraca nullptr ako item nema
	 * sprite prikaz ili ekstruzija ne uspije - pozivatelj tada koristi flat
	 * quad fallback. Generira se jednom po itemu (cache). Samo C++.
	 */
	const FItemExtrudedMeshData* GetItemExtrudedMesh(EItemType ItemType);

	/**
	 * Slika predmeta u stanju koristenja (Docs/PLAN_Bow.md): luk ima tri slike napinjanja,
	 * /Game/Items/Textures/T_Item_<Display.Texture>_Pulling<Pose> (Minecraftov bow_pulling_0..2).
	 * nullptr ako slike nema (log jednom).
	 */
	UTexture2D* GetItemPoseTexture(EItemType ItemType, int32 Pose);

	/** Ekstrudirani mesh slike predmeta u stanju koristenja; nullptr = flat quad (cache kao GetItemExtrudedMesh) */
	const FItemExtrudedMeshData* GetItemPoseExtrudedMesh(EItemType ItemType, int32 Pose);

	/** Slika strijele u letu ("projectileTexture"): /Game/Items/Textures/T_Projectile_<ime>; nullptr ako je nema */
	UTexture2D* GetProjectileTexture(EItemType ItemType);

	// === Block sound API ===

	/**
	 * Nasumicni sample za dogadaj (hit/break/place) na bloku. Grupa dolazi iz
	 * definicije bloka; blok bez grupe ili grupa koja fali u BlockSounds.json
	 * padaju na Stone uz Error u logu (jednom po tipu bloka) - zvuk nikad ne
	 * nestane. Vraca nullptr samo ako ni Stone grupa nema sampleova.
	 * Assetovi se ucitavaju lijeno i kesiraju. Samo C++.
	 */
	USoundBase* GetRandomBlockSound(EBlockType BlockType, EBlockSoundEvent Event, EBlockSoundGroup GroupOverride = EBlockSoundGroup::None);

	/** Grupa bloka nakon fallbacka (nikad None ako BlockSounds.json postoji) */
	UFUNCTION(Category = "BlockRegistry")
	EBlockSoundGroup GetBlockSoundGroup(EBlockType BlockType) const;

	/** Attenuation za zvukove blokova (/Game/Audio/SA_BlockSounds); nullptr ako asset ne postoji */
	UFUNCTION(BlueprintPure, Category = "BlockRegistry")
	USoundAttenuation* GetBlockSoundAttenuation();

	// === Biome API ===

	/**
	 * Dohvati definiciju bioma po indeksu (indeks = pozicija u Biomes.json,
	 * vraca ga FBiomeGenerator). Indeks izvan raspona vraca prvi biom -
	 * lista nikad nije prazna (fallback bijeli biom ako JSON fali).
	 */
	const FBiomeDefinition& GetBiome(int32 Index) const;

	/** Blueprint verzija - vraca kopiju */
	UFUNCTION(BlueprintPure, Category = "BlockRegistry")
	FBiomeDefinition GetBiomeCopy(int32 Index) const;

	/** Broj registriranih bioma (uvijek >= 1) */
	UFUNCTION(BlueprintPure, Category = "BlockRegistry")
	int32 GetBiomeCount() const;

	/**
	 * Default tint = tint PRVOG bioma u Biomes.json. Koriste ga svi prikazi
	 * itema izvan svijeta (drop, ruka, inventory ikona) - item je apstraktan
	 * i svugdje isti, tek blok u svijetu ima biom. Bijelo za None.
	 */
	UFUNCTION(BlueprintPure, Category = "BlockRegistry")
	FLinearColor GetDefaultBiomeTint(EBiomeTintType TintType) const;

	// === Static Helper ===

	/** Dohvati registry iz bilo kojeg UObject konteksta */
	/** Ima li blok Minecraftovu oznaku (Content/Data/Generated/BlockTags.json: walls, fences, wall_post_override...) */
	bool HasBlockTag(EBlockType BlockType, FName Tag) const;

	/** Blokovi oznake; nullptr ako je igra nema */
	const TSet<EBlockType>* GetBlockTagMembers(FName Tag) const { return BlockTags.Find(Tag); }

	/** Biljka koja stoji na bloku ispod (VegetationBlock i podklase): sadnice, cvijece, trava, dvostruke biljke */
	static bool IsPlantOnGround(EBlockBehavior Behavior);

	/**
	 * VegetationBlock.mayPlaceOn: moze li biljka Def stajati na bloku Below - oznaka dirt (ili placeOnTag)
	 * ili popis placeOn. Isto pravilo koriste AVoxelWorld::CanBlockSurvive i generacija biljaka.
	 */
	bool PlantMayPlaceOn(const FBlockDefinition& Def, EBlockType Below) const;

	/**
	 * Zvuk desnog klika bloka (Generated/BlockUseSounds.json: vrata, poklopac, vrata ograde,
	 * gumb, poluga): slucajni sample Minecraftovog dogadaja s glasnocom i visinom iz sounds.json
	 */
	USoundBase* GetUseSound(EBlockType BlockType, bool bOn, float& OutVolume, float& OutPitch);

	/** Nasumican sample Minecraftovog zvucnog dogadaja (Generated/SoundEvents.json), npr. item.dye.use */
	USoundBase* GetEventSound(FName Event, float& OutVolume, float& OutPitch);

	/** Minecraftova tablica plijena bloka (Content/Data/LootTables); nullptr = blok je nema */
	const FLootTable* GetLootTable(EBlockType BlockType) const;

	/** Tablica plijena desnog klika (Content/Data/LootTables/Harvest/<ime>.json, npr. cave_vine); nullptr = nema je */
	const FLootTable* GetHarvestLootTable(const FString& Name) const;

	/** Vjerojatnost da predmet podigne razinu kompostista (ComposterBlock.COMPOSTABLES); negativno = ne kompostira se */
	float GetCompostChance(EItemType Item) const;

	/** Tegla s biljkom za blok biljke (FlowerPotBlock.POTTED_BY_CONTENT); Air = biljka ne ide u teglu */
	EBlockType GetPottedBlock(EBlockType Plant) const;

	/** WeatheringCopper.getAge: stupanj oksidacije bakrenog bloka (s voskom po inacici bez voska); -1 = nije bakar */
	int32 GetCopperAge(EBlockType Type) const;

	/** Tablica plijena stvorenja po Minecraftovom id-u bez "minecraft:" ("entities/pig", "entities/sheep/white"); nullptr = nema je */
	const FLootTable* GetEntityLootTable(const FString& TableId) const;

	UFUNCTION(BlueprintCallable, Category = "BlockRegistry", meta = (WorldContext = "WorldContextObject"))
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

	/**
	 * Za svaku EBlockType/EItemType vrijednost bez JSON definicije registrira
	 * fallback (defaultna kocka bez materijala = siva) + UE_LOG(Error).
	 * Garantira da registry pokriva cijeli enum pa blok nikad ne nestane iz igre.
	 */
	void RegisterFallbackBlocks();
	void RegisterFallbackItems();

private:
	/** Mapa svih blok definicija */
	UPROPERTY()
	TMap<EBlockType, FBlockDefinition> BlockDefinitions;

	/** Predracunato iz BlockDefinitions na kraju Initialize; na heapu jer ima nizove za sve vrste */
	TUniquePtr<FBlockStateCache> StateCache;

	struct FSoundEventSample
	{
		FSoftObjectPath Asset;
		float Volume = 1.f;
		float Pitch = 1.f;
	};

	/** Sampleovi po Minecraftovom zvucnom dogadaju (Generated/SoundEvents.json) */
	TMap<FName, TArray<FSoundEventSample>> SoundEvents;

	/** Dogadaj ukljucivanja i iskljucivanja po vrsti bloka */
	TMap<EBlockType, TPair<FName, FName>> UseSounds;

	/** Oznake blokova: ime oznake -> vrste */
	TMap<FName, TSet<EBlockType>> BlockTags;
	TMap<FString, TArray<EItemType>> ItemTags;

	/** Tablice plijena po vrsti bloka */
	TMap<EBlockType, TSharedPtr<FLootTable>> LootTables;

	/** Tablice branja (Minecraftov harvest/<ime>, Block.dropFromBlockInteractLootTable) po imenu */
	TMap<FString, TSharedPtr<FLootTable>> HarvestLootTables;

	/** Content/Data/LootTables/Entities: tablice stvorenja po id-u (entities/pig) */
	TMap<FString, TSharedPtr<FLootTable>> EntityLootTables;

	/** Vjerojatnost kompostiranja po predmetu (Generated/Compostables.json) */
	TMap<EItemType, float> CompostChances;

	/** Tegla s biljkom po bloku biljke (obrat FlowerPotBlock.POTTED_BY_CONTENT) */
	TMap<EBlockType, EBlockType> PottedByContent;

	/** Mapa svih item definicija */
	UPROPERTY()
	TMap<EItemType, FItemDefinition> ItemDefinitions;

	/** Lista bioma redoslijedom iz Biomes.json - indeks je identitet bioma */
	UPROPERTY()
	TArray<FBiomeDefinition> BiomeDefinitions;

	/** Cache: Item -> Block mapping za brzi lookup */
	UPROPERTY()
	TMap<EItemType, EBlockType> ItemToBlockMap;

	/** Cache: Block -> Item mapping za brzi lookup */
	UPROPERTY()
	TMap<EBlockType, EItemType> BlockToItemMap;

	/** Cache učitanih ikona - TryLoad se radi jednom po tipu (i nullptr se pamti) */
	UPROPERTY()
	TMap<EItemType, TObjectPtr<UTexture2D>> ItemIconCache;

	/** Cache blok materijala po itemu - TryLoad jednom po tipu (i nullptr se pamti) */
	UPROPERTY()
	TMap<EItemType, TObjectPtr<UMaterialInterface>> ItemBlockMaterialCache;

	/** Cache M_ItemSprite master materijala (bool pamti i neuspjeli load) */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> ItemSpriteMaterial;
	bool bItemSpriteMaterialLoaded = false;

	/** Cache ekstrudiranih mesheva - nullptr pamti i neuspjeh/ne-sprite item */
	TMap<EItemType, TSharedPtr<FItemExtrudedMeshData>> ItemExtrudedMeshCache;

	/** Slike i meshevi stanja koristenja po (predmet, stanje), i slike strijela u letu; nullptr se pamti */
	UPROPERTY()
	TMap<FIntPoint, TObjectPtr<UTexture2D>> ItemPoseTextureCache;
	TMap<FIntPoint, TSharedPtr<FItemExtrudedMeshData>> ItemPoseMeshCache;
	UPROPERTY()
	TMap<EItemType, TObjectPtr<UTexture2D>> ProjectileTextureCache;

	/** Sampleovi po sound grupi (BlockSounds.json) */
	UPROPERTY()
	TMap<EBlockSoundGroup, FBlockSoundSet> BlockSoundSets;

	/** Cache ucitanih zvukova po putanji (upisani nullptr pamti i neuspjeh) */
	UPROPERTY()
	TMap<FName, TObjectPtr<USoundBase>> BlockSoundCache;

	/** Cache attenuation asseta (bool pamti i neuspjeli load) */
	UPROPERTY()
	TObjectPtr<USoundAttenuation> BlockSoundAttenuation;
	bool bBlockSoundAttenuationLoaded = false;

	/** Blokovi za koje je fallback sound grupe vec prijavljen (log jednom) */
	TSet<EBlockType> ReportedSoundFallbacks;
};
