// Sucelja svijeta po Minecraftovim LevelReader i LevelAccessor (Docs/PLAN_Refactoring.md, korak 5). Ponasanja
// blokova i predmeta ovise o njima, ne o AVoxelWorld i njegovom cijelom javnom API-ju. Implementira ih AVoxelWorld,
// a dohvaca UVoxelWorldSubsystem::GetLevel.

#pragma once

#include "CoreMinimal.h"
#include "BlockType.h"
#include "ItemType.h"
#include "Math/RandomStream.h"

class AActor;
struct FBlockEntity;
struct FEntityTypeDefinition;
class UBlockRegistry;
class UCraftingRecipeRegistry;

/**
 * Vrste cestica blokova (AddParticle): plamen, dim (i oblak prasine ukrasne posude, iste slicice), iskra kostanog
 * brasna, spora koja pada, spora u zraku (cvijet spora) i nota gramofona
 */
constexpr int32 NumBlockParticleKinds = 8;
constexpr int32 FlameParticleKind = 0;
constexpr int32 SmokeParticleKind = 1;
constexpr int32 SporeFallParticleKind = 3;
constexpr int32 SporeAirParticleKind = 4;
constexpr int32 NoteParticleKind = 5;
/** Vosak i struganje bakra (GlowParticle, slicica glow) */
constexpr int32 GlowParticleKind = 6;
/** Plamen bakrene baklje (copper_fire_flame): gibanje kao plamen (vrsta 0), druga slicica */
constexpr int32 CopperFlameParticleKind = 7;

/** Cestice na stranicama bakrenog bloka (LevelEventHandler 3003, 3004, 3005: WAX_ON, WAX_OFF, SCRAPE) */
/** Ishod desnog klika na znak (SignBlock.useItemOn i useWithoutItem) */
enum class ESignUse : uint8
{
	Pass,        // klik nije za znak (nije znak, ili je tekst zakljucan voskom)
	Applied,     // predmet je djelovao na tekst (boja); trosi se jedan
	OpenEditor   // otvori prozor za upis za stranu bOutFront
};

enum class ECopperParticle : uint8
{
	WaxOn,
	WaxOff,
	Scrape
};

/** Citanje svijeta (LevelReader): vrsta, stanje i svjetlo celije */
class IVoxelLevelReader
{
public:
	virtual ~IVoxelLevelReader() = default;

	/** Vrsta bloka; Air ako chunk nije ucitan ili je celija prazna */
	virtual EBlockType GetBlockTypeAt(FIntVector GridPosition) const = 0;

	/** Indeks stanja unutar vrste bloka; 0 ako chunk nije ucitan ili blok nema svojstava */
	virtual uint16 GetBlockStateAt(FIntVector GridPosition) const = 0;

	/** Razina svjetla blokova u celiji, 0..15 */
	virtual int32 GetBlockLightAt(FIntVector GridPosition) const = 0;

	/** Z najviseg cvrstog generiranog bloka stupca (X,Y) */
	virtual int32 GetGroundHeightAt(int32 X, int32 Y) const = 0;

	/** Je li stranica Face bloka na poziciji cvrst oslonac (BlockState.isFaceSturdy); zrak i lisce nisu */
	virtual bool IsFaceSturdy(FIntVector GridPosition, FIntVector Face) const = 0;

	/** Block.canSupportCenter: drzi li sredina gornje (bTop) ili donje stranice bloka na poziciji baklju ili fenjer */
	virtual bool CanSupportCenter(const FIntVector& GridPosition, bool bTop) const = 0;

	/** Registar blokova i predmeta; nullptr izvan igre */
	virtual UBlockRegistry* GetRegistry() const = 0;

	/** Block.isFaceFull(getCollisionShape, Face): kolizija bloka na Pos pokriva cijelu stranicu Face */
	virtual bool IsCollisionFaceFull(const FIntVector& Pos, const FIntVector& Face) const = 0;

	/** Block.isCollisionShapeFullBlock: kolizija bloka na Pos je puna kocka */
	virtual bool IsCollisionFullBlock(const FIntVector& Pos) const = 0;

	/** Level.getGameTime: tickova od pocetka igre */
	virtual int64 GetGameTime() const = 0;

	/** LevelAccessor.getRandom: slucajnost tickova svijeta */
	virtual FRandomStream& GetRandom() const = 0;

	/** Je li spremnik na Pos otvoren (ContainerOpenersCounter: barem jedan igrac ga drzi otvorenim) */
	virtual bool IsContainerOpen(const FIntVector& Pos) const = 0;

	/**
	 * Blokovi spremnika na Pos redom kojim slijede njihova polja (ChestBlock.combine: dvostruka skrinja, prvo desna
	 * polovica). False = nije spremnik ili je skrinja blokirana.
	 */
	virtual bool GetContainerPositions(const FIntVector& Pos, TArray<FIntVector>& OutPositions) const = 0;

	/** Level.getDayTime: doba dana u tickovima (24000 po danu) */
	virtual int64 GetDayTime() const = 0;

	/** BlockState.canBeReplaced(context): predmet Item postavljen na Pos zauzme mjesto bloka koji je ondje (trava) */
	virtual bool IsReplaceableFor(const FIntVector& Pos, EItemType Item, bool bSecondaryUse = false) const = 0;

	/** Recepti izrade i taljenja (RecipeManager); nullptr izvan igre */
	virtual const UCraftingRecipeRegistry* GetRecipes() const = 0;

	/** Vrsta stvorenja (EntityType: sirina, visina, pasivno); nullptr ako je igra ne poznaje */
	virtual const FEntityTypeDefinition* GetEntityType(FName Entity) const = 0;

	/** Ima li igra klasu stvorenja te vrste (EntityType.by) */
	virtual bool HasCreatureClass(FName Entity) const = 0;

	/** Level.hasNearbyAlivePlayer: stopala igraca blize od Range blokova tocki Center (u blokovima mreze) */
	virtual bool HasNearbyAlivePlayer(const FVector& Center, double Range) const = 0;

	/** Slucajnost stvaratelja (stvaranje i kasnjenje) */
	virtual FRandomStream& GetSpawnerRandom() const = 0;

	/** Slucajnost klijenta (cestice, mjesto predmeta koji iskoci) */
	virtual FRandomStream& GetParticleRandom() const = 0;

	/** Slucajnost kompostista (Minecraftov level.random); test je postavlja za ponovljive brojke */
	virtual FRandomStream& GetComposterRandom() const = 0;
};

/** Pisanje svijeta (LevelAccessor): promjena bloka i stanja, odgodeni tick, sadrzaj bloka */
class IVoxelLevelAccessor : public IVoxelLevelReader
{
public:
	/** Postavi vrstu i stanje celije bez provjere oslonca */
	virtual void SetBlockType(int32 X, int32 Y, int32 Z, EBlockType NewType, uint16 NewState = 0) = 0;

	/** Postavi blok ako je celija slobodna, chunk ucitan i blok tu moze opstati */
	virtual bool PlaceBlockAt(FIntVector GridPosition, EBlockType Type, uint16 State = 0) = 0;

	/** Promijeni stanje postojeceg bloka; false ako se nista nije promijenilo */
	virtual bool SetBlockStateAt(FIntVector GridPosition, uint16 NewState) = 0;

	/** Unisti blok; ispadne plijen za predmet Tool ako je bDropItems */
	virtual void DestroyBlockAt(FIntVector Pos, bool bDropItems = true, EItemType Tool = EItemType::None, bool bByEntity = false) = 0;

	/** Odgodeni tick bloka za DelayTicks tickova */
	virtual void ScheduleBlockTick(const FIntVector& Pos, int32 DelayTicks) = 0;

	/** Sadrzaj bloka (BlockEntity); nullptr ako ga vrsta nema ili chunk nije ucitan */
	virtual FBlockEntity* GetBlockEntity(FIntVector GridPosition, bool bCreate = true) = 0;

	/** Promjena bloka na Pos javlja se susjedima: koji ne moze opstati se razbije, ostali dobiju updateShape */
	virtual void NotifyNeighborsChanged(const FIntVector& Pos) = 0;

	/** Minecraftov zvucni dogadaj (Generated/SoundEvents.json) u sredini bloka; Volume i Pitch mnoze sounds.json */
	virtual void PlayEventSoundAt(const FIntVector& Pos, FName Event, float Volume = 1.f, float Pitch = 1.f) = 0;

	/** Level.playLocalSound bloka (animateTick): dogadaj s prigusenjem zvukova blokova, bez brojaca testova */
	virtual void PlayLocalSoundAt(const FIntVector& Pos, FName Event) = 0;

	/** Pucketanje upaljene peci (zvukovi iz Import Furnace) */
	virtual void PlayFurnaceCrackle(const FIntVector& Pos) = 0;

	/** FallingBlockEntity.fall: blok na Pos postane entitet koji pada, a celija zrak */
	virtual void StartFalling(const FIntVector& Pos) = 0;

	/** Block.popResource: Count komada predmeta ispadne na mjestu bloka */
	virtual void PopResource(const FIntVector& Pos, EItemType Item, int32 Count) = 0;

	/**
	 * Zvuk desnog klika bloka (otvaranje ili ukljucivanje kad je bOn) iz Generated/BlockUseSounds.json, u sredini bloka
	 * pomaknutoj za Offset blokova
	 */
	virtual void PlayUseSound(const FIntVector& Pos, EBlockType Type, bool bOn, float Volume, float Pitch, const FVector& Offset = FVector::ZeroVector) = 0;

	/** Broj zivih cestica vrste Kind (ParticleLimit) */
	virtual int32 GetParticleCount(int32 Kind) const = 0;

	/**
	 * Cestica (Level.addParticle) na poziciji u blokovima; Velocity je Minecraftov xa, ya, za (nota gramofona u xa
	 * nosi boju, kao NoteParticle)
	 */
	virtual void AddParticle(int32 Kind, const FVector& Position, const FVector& Velocity = FVector::ZeroVector) = 0;

	/** Oblak prasine (DUST_PLUME, DustPlumeParticle) na poziciji u blokovima */
	virtual void AddDustPlumeParticle(const FVector& Position) = 0;

	/** Predmet (ItemEntity) na poziciji u blokovima mreze */
	virtual void SpawnItemAt(const FVector& Position, EItemType Item) = 0;

	/** Level.noCollision: kutija (u blokovima mreze) ne sijece koliziju nijednog bloka; dodir ploha nije sudar */
	virtual bool NoCollision(const FBox& Box) = 0;

	/** Mob.checkSpawnObstruction: stvorenje sa stopalima na Feet i kutijom Box nije u moru i ne sijece nijedno bice */
	virtual bool IsSpawnUnobstructed(const FVector& Feet, const FBox& Box) = 0;

	/** Level.getEntities(type, box): broj stvorenja vrste Entity cija kutija sijece Box */
	virtual int32 CountCreatures(FName Entity, const FBox& Box) = 0;

	/** Level.addFreshEntity: stvorenje vrste Entity sa stopalima na Feet i Minecraftovim kutom McYaw */
	virtual bool SpawnCreature(FName Entity, const FVector& Feet, float McYaw) = 0;

	/** levelEvent 2004 (dim i plamen oko stvaratelja na Pos) i Mob.spawnAnim stvorenja sa stopalima na Feet */
	virtual void PlaySpawnerSpawnEffects(const FIntVector& Pos, const FVector& Feet, FName Entity) = 0;

	/** levelEvent 1010 (LevelEventHandler.playJukeboxSong): pjesma ploce Record na Pos i natpis "Now Playing" */
	virtual void PlayJukeboxSong(const FIntVector& Pos, EItemType Record) = 0;

	/** levelEvent 1011 (LevelEventHandler.stopJukeboxSong): zvuk pjesme na Pos stane */
	virtual void StopJukeboxSong(const FIntVector& Pos) = 0;

	/** Level.blockEntityChanged: sadrzaj na Pos se promijenio, prikaz mu se gradi iznova */
	virtual void BlockEntityChanged(const FIntVector& Pos) = 0;

	/**
	 * Kolizijske kutije bloka na Pos u blokovima, u koordinatama mreze (celija X ide od X - 0.5 do X + 0.5);
	 * prolazan blok ne daje nista
	 */
	virtual void GetCellCollisionBoxes(const FIntVector& Pos, TArray<FBox>& Out) = 0;

	/** ParticleUtils.spawnParticlesOnBlockFaces: 3-5 cestica voska ili struganja na svakoj stranici bloka */
	virtual void SpawnCopperParticles(const FIntVector& Pos, ECopperParticle Kind) = 0;

	/**
	 * Kostano brasno na blok (BoneMealItem.growCrop): blok s pravilom "bonemeal" naraste, cestice i zvuk su dogadaj
	 * 1505. true = brasno se potrosilo
	 */
	virtual bool ApplyBoneMeal(FIntVector Pos) = 0;

	/**
	 * BlockItem.place: predmet Item kliknut na stranicu ClickedFace bloka Clicked postavi svoj blok (BlockPlaceContext:
	 * na kliknuti blok ako ga zamijeni, inace do stranice). ClickLocation je tocka pogotka u blokovima. true = postavljen
	 */
	/** levelEvent 1500 (ComposterBlock.handleFill): zvuk punjenja kompostista na Pos i deset iskri iznad sadrzaja */
	virtual void PlayComposterFill(const FIntVector& Pos, bool bSuccess) = 0;

	/**
	 * Player.addItem, a ako ne stane Player.drop: predmet Item ide igracu Player. Bez igraca (testovi) predmet ispadne
	 * na blok Pos i zapamti se kao zadnji dani
	 */
	virtual void GiveItemToPlayer(AActor* Player, EItemType Item, const FIntVector& Pos) = 0;

	virtual bool PlaceItem(const FIntVector& Clicked, const FIntVector& ClickedFace, EItemType Item, const FVector& LookDirection,
		const TOptional<FVector>& ClickLocation, bool bSecondaryUse) = 0;

	/**
	 * Desni klik na znak na Pos s predmetom Item (None = prazna ruka) igraca na PlayerLocation: boja na tekst strane
	 * okrenute igracu, ili prozor za upis te strane (bOutFront)
	 */
	virtual ESignUse UseSignAt(const FIntVector& Pos, EItemType Item, const FVector& PlayerLocation, bool& bOutFront) = 0;
};
