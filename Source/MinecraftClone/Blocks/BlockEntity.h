// Sadrzaj bloka po Minecraftovoj klasi BlockEntity i njezinim podklasama (Docs/PLAN_Refactoring.md, korak 8): osnova
// drzi vrstu bloka, a podklasa polja svoje vrste. Sadrzaj pravi ponasanje bloka (FBlockBehavior::NewBlockEntity, kao
// EntityBlock.newBlockEntity), a cuva ga AVoxelWorld po polozaju bloka.

#pragma once

#include "CoreMinimal.h"
#include "BlockType.h"
#include "ItemStack.h"

class IVoxelLevelAccessor;
class IVoxelLevelReader;
struct FRandomStream;
enum class ECookingRecipeType : uint8;

/**
 * Jedna strana znaka (Minecraftov SignText): cetiri retka, boja teksta (DyeColor.textColor,
 * zadano crna) i svijetli li tekst (tinta koja svijetli; igra je jos nema).
 */
struct FSignText
{
	static constexpr int32 NumLines = 4;

	FString Lines[NumLines];

	/** DyeColor.getTextColor boje teksta, 0xRRGGBB; crna je 0 */
	uint32 Color = 0;

	bool bGlowing = false;

	/** SignText.hasMessage: ima li ijedan redak teksta */
	bool HasMessage() const
	{
		for (const FString& Line : Lines)
		{
			if (!Line.IsEmpty())
			{
				return true;
			}
		}
		return false;
	}

	/** AbstractSignRenderer.getDarkColor: crna svijetleca je -988212, inace boja * 0.4 po kanalu (ARGB.scaleRGB) */
	FColor GetDarkColor() const
	{
		if (Color == 0 && bGlowing)
		{
			return FColor(0xF0, 0xEB, 0xCC);
		}
		return FColor((uint8)((float)((Color >> 16) & 0xFF) * 0.4f), (uint8)((float)((Color >> 8) & 0xFF) * 0.4f),
			(uint8)((float)(Color & 0xFF) * 0.4f));
	}

	/** Boja kojom se tekst crta: svijetleci u svojoj boji, ostali tamniji (renderSignText) */
	FColor GetRenderColor() const
	{
		return bGlowing ? FColor((uint8)(Color >> 16), (uint8)(Color >> 8), (uint8)Color) : GetDarkColor();
	}
};

/**
 * Stvaratelj (BaseSpawner u SpawnerBlockEntity): vrsta stvorenja i brojaci, sa zadanim vrijednostima iz
 * konstruktora BaseSpawner. Minecraftov stvaratelj ima popis vrsta s tezinama (spawnPotentials); jaje
 * zadaje jednu vrstu, pa je ovdje samo sljedeca (nextSpawnData). None = prazan stvaratelj, ne stvara nista.
 */
struct FSpawnerData
{
	/** Vrsta stvorenja (sheep, zombie) */
	FName Entity;

	/** Tickova do sljedeceg pokusaja (serverTick); -1 = odmah izracunaj novo kasnjenje */
	int32 SpawnDelay = 20;

	/**
	 * Isto kasnjenje kako ga vidi klijent (clientTick): broji se samo dok je igrac blizu, a dogadaj 1 iz
	 * delay() ga vrati na MinSpawnDelay. Po njemu se vrti stvorenje u kavezu (1000 / (kasnjenje + 200)).
	 */
	int32 ClientSpawnDelay = 20;

	int32 MinSpawnDelay = 200;
	int32 MaxSpawnDelay = 800;
	int32 SpawnCount = 4;
	int32 MaxNearbyEntities = 6;
	int32 RequiredPlayerRange = 16;
	int32 SpawnRange = 4;

	/** Kut stvorenja u kavezu (stupnjevi / 10; renderer crta spin * 10) i kut iz prethodnog ticka */
	double Spin = 0.0;
	double OSpin = 0.0;

	/** BaseSpawner.serverTick: kad je igrac blizu, nakon kasnjenja pokusa stvoriti SpawnCount stvorenja oko Pos */
	void ServerTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, bool bNearPlayer);

	/** BaseSpawner.clientTick: cestice i vrtnja stvorenja u kavezu dok je igrac blizu */
	void ClientTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, bool bNearPlayer);

	/** BaseSpawner.delay: novo kasnjenje izmedu MinSpawnDelay i MaxSpawnDelay */
	void Delay(FRandomStream& Random);
};

/** Podklasa sadrzaja; CastBlockEntity po njoj provjerava vrstu (UE se prevodi bez RTTI-ja) */
enum class EBlockEntityKind : uint8
{
	Container,
	Chest,
	Barrel,
	Furnace,
	Jukebox,
	DecoratedPot,
	Sign,
	Spawner,
	Bell,
};

/**
 * Sadrzaj bloka (Minecraft BlockEntity): ono sto blok nosi uz vrstu i stanje.
 * Pripada bloku u svijetu, ne igracu - cuva ga AVoxelWorld po polozaju bloka.
 * Nastaje pri prvom pristupu za vrstu cije ga ponasanje pravi (NewBlockEntity),
 * prezivi unload chunka i nestaje kad na tom mjestu vise nije ta vrsta bloka.
 */
struct FBlockEntity
{
	explicit FBlockEntity(EBlockEntityKind InKind) : Kind(InKind) {}
	virtual ~FBlockEntity() = default;

	EBlockEntityKind GetKind() const { return Kind; }

	/** Ima li sadrzaj polja (BaseContainerBlockEntity) */
	virtual bool IsContainer() const { return false; }

	/**
	 * BlockEntityTicker: jedan tick (1/20 s) u fazi sadrzaja blokova, dok je chunk u memoriji; false = vrsta nema
	 * ticker
	 */
	virtual bool Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos) { return false; }

	/** BlockEntity.preRemoveSideEffects: blok je razbijen, sadrzaj ispada (Containers.dropContents) */
	virtual void PreRemoveSideEffects(IVoxelLevelAccessor& Level, const FIntVector& Pos) {}

	/** BlockEntity.setRemoved: sadrzaj je uklonjen (blok razbijen ili zamijenjen), zvuk koji pusta stane */
	virtual void SetRemoved(IVoxelLevelAccessor& Level, const FIntVector& Pos) {}

	/** BlockEntity.setChanged: sadrzaj se promijenio, prikaz (predmeti na polici, tekst znaka) se gradi iznova */
	void SetChanged(IVoxelLevelAccessor& Level, const FIntVector& Pos);

	/** Vrsta bloka kojoj sadrzaj pripada */
	EBlockType Type = EBlockType::Air;

private:
	EBlockEntityKind Kind;
};

/** Sadrzaj trazene podklase ili nullptr (T::ClassOf provjerava vrstu) */
template <typename T>
T* CastBlockEntity(FBlockEntity* Entity)
{
	return Entity && T::ClassOf(*Entity) ? static_cast<T*>(Entity) : nullptr;
}

template <typename T>
const T* CastBlockEntity(const FBlockEntity* Entity)
{
	return Entity && T::ClassOf(*Entity) ? static_cast<const T*>(Entity) : nullptr;
}

/** Sadrzaj s poljima (BaseContainerBlockEntity): skrinja, bacva, polica i podklase ispod */
struct FContainerBlockEntity : FBlockEntity
{
	explicit FContainerBlockEntity(int32 NumSlots, EBlockEntityKind InKind = EBlockEntityKind::Container)
		: FBlockEntity(InKind)
	{
		Slots.SetNum(NumSlots);
	}

	static bool ClassOf(const FBlockEntity& Entity) { return Entity.IsContainer(); }

	virtual bool IsContainer() const override { return true; }

	/** Containers.dropContents: sve iz svih polja ispada na mjestu bloka */
	virtual void PreRemoveSideEffects(IVoxelLevelAccessor& Level, const FIntVector& Pos) override;

	/**
	 * BaseContainerBlockEntity.startOpen i stopOpen preko ContainerOpenersCounter: igrac otvara ili zatvara prozor;
	 * prvo otvaranje zove OnOpen, zadnje zatvaranje OnClose
	 */
	void StartOpen(IVoxelLevelAccessor& Level, const FIntVector& Pos);
	void StopOpen(IVoxelLevelAccessor& Level, const FIntVector& Pos);

	/** Drzi li ga barem jedan igrac otvorenim (ContainerOpenersCounter.getOpenerCount > 0) */
	bool IsOpen() const { return OpenCount > 0; }

	/** Polja spremnika (BaseContainerBlockEntity.items); pri lomu bloka ispadnu (Containers.dropContents) */
	TArray<FInventorySlot> Slots;

protected:
	/** ContainerOpenersCounter.onOpen i onClose (zvuk, poklopac, svojstvo open) */
	virtual void OnOpen(IVoxelLevelAccessor& Level, const FIntVector& Pos) {}
	virtual void OnClose(IVoxelLevelAccessor& Level, const FIntVector& Pos) {}

	/** Broj igraca koji ga drze otvorenim */
	int32 OpenCount = 0;
};

/**
 * Skrinja (ChestBlockEntity): polja, broj igraca koji je drze otvorenom i poklopac (ChestLidController). Podignut
 * poklopac crta zaseban actor, a blok je tada u stanju lid=open (nije Minecraftovo)
 */
struct FChestBlockEntity : FContainerBlockEntity
{
	explicit FChestBlockEntity(int32 NumSlots) : FContainerBlockEntity(NumSlots, EBlockEntityKind::Chest) {}

	static bool ClassOf(const FBlockEntity& Entity) { return Entity.GetKind() == EBlockEntityKind::Chest; }

	/** ChestBlockEntity.lidAnimateTick: poklopac se pomakne za 0.1 prema otvorenom ili zatvorenom; stanje lid ga prati */
	virtual bool Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos) override;

	/** Chunk je otisao ili je blok uklonjen: nitko je ne drzi otvorenom, poklopac je spusten */
	virtual void SetRemoved(IVoxelLevelAccessor& Level, const FIntVector& Pos) override;

	/** Otvorenost poklopca u ovom i prethodnom ticku, 0..1 */
	float Openness = 0.f;
	float PrevOpenness = 0.f;

	/** ChestLidController.shouldBeOpen */
	bool bShouldBeOpen = false;

protected:
	virtual void OnOpen(IVoxelLevelAccessor& Level, const FIntVector& Pos) override;
	virtual void OnClose(IVoxelLevelAccessor& Level, const FIntVector& Pos) override;

private:
	/** ChestBlockEntity.playSound: lijeva polovica ne svira, desna svira izmedu obje polovice */
	void PlaySound(IVoxelLevelAccessor& Level, const FIntVector& Pos, bool bOpen) const;
};

/** Bacva (BarrelBlockEntity): otvorena ima svojstvo open i zvuk na prednjoj stranici */
struct FBarrelBlockEntity : FContainerBlockEntity
{
	explicit FBarrelBlockEntity(int32 NumSlots) : FContainerBlockEntity(NumSlots, EBlockEntityKind::Barrel) {}

	static bool ClassOf(const FBlockEntity& Entity) { return Entity.GetKind() == EBlockEntityKind::Barrel; }

protected:
	virtual void OnOpen(IVoxelLevelAccessor& Level, const FIntVector& Pos) override;
	virtual void OnClose(IVoxelLevelAccessor& Level, const FIntVector& Pos) override;

private:
	/** BarrelBlockEntity.updateBlockState i playSound */
	void SetOpen(IVoxelLevelAccessor& Level, const FIntVector& Pos, bool bOpen) const;
};

/**
 * Pec (AbstractFurnaceBlockEntity): tri polja i brojaci u tickovima (1/20 s) (Docs/PLAN_Furnace.md)
 */
struct FFurnaceBlockEntity : FContainerBlockEntity
{
	static constexpr int32 SlotInput = 0;    // ono sto se tali
	static constexpr int32 SlotFuel = 1;     // gorivo
	static constexpr int32 SlotResult = 2;   // rezultat
	static constexpr int32 NumSlots = 3;

	/** Trajanje taljenja kad recept ne kaze drukcije (BURN_TIME_STANDARD) */
	static constexpr int32 DefaultCookingTime = 200;

	FFurnaceBlockEntity() : FContainerBlockEntity(NumSlots, EBlockEntityKind::Furnace) {}

	static bool ClassOf(const FBlockEntity& Entity) { return Entity.GetKind() == EBlockEntityKind::Furnace; }

	/** Koliko jos gori upaljeni komad goriva */
	int32 LitTimeRemaining = 0;

	/** Koliko je upaljeni komad goriva gorio ukupno (za plamicak u prozoru) */
	int32 LitTotalTime = 0;

	/** Dokle je stiglo taljenje predmeta na ulazu */
	int32 CookingTimer = 0;

	/** Koliko taljenje tog predmeta traje */
	int32 CookingTotalTime = DefaultCookingTime;

	bool IsLit() const { return LitTimeRemaining > 0; }

	/** AbstractFurnaceBlockEntity.serverTick: gorivo, taljenje i svojstvo lit bloka */
	virtual bool Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos) override;

	/**
	 * AbstractFurnaceBlockEntity.setItem za ulaz: novo trajanje po receptu predmeta na ulazu (200 ako recepta nema),
	 * napredak na nulu
	 */
	void ResetCooking(const IVoxelLevelReader& Level, const FIntVector& Pos);

	/** Vrsta recepata koje pec na Pos prima (smelting, blasting, smoking) */
	static ECookingRecipeType GetRecipeType(const IVoxelLevelReader& Level, const FIntVector& Pos);

	/** AbstractFurnaceBlockEntity.getBurnDuration: tickovi gorenja predmeta (Items.json "burnTime"), 0 = nije gorivo */
	static int32 GetFuelBurnTime(const IVoxelLevelReader& Level, EItemType Item);

	/** Udio preostalog goriva, 0..1 (AbstractFurnaceMenu.getLitProgress) */
	float GetLitProgress() const
	{
		const int32 Total = LitTotalTime == 0 ? DefaultCookingTime : LitTotalTime;
		return FMath::Clamp((float)LitTimeRemaining / (float)Total, 0.f, 1.f);
	}

	/** Udio obavljenog taljenja, 0..1 (AbstractFurnaceMenu.getBurnProgress) */
	float GetBurnProgress() const
	{
		return CookingTimer != 0 && CookingTotalTime != 0
			? FMath::Clamp((float)CookingTimer / (float)CookingTotalTime, 0.f, 1.f) : 0.f;
	}
};

/**
 * Gramofon (JukeboxBlockEntity i JukeboxSongPlayer): ploca u polju 0, svira li pjesma i koliko tickova od pocetka.
 * Pjesma traje lengthInTicks + 20 tickova, pa stane; ploca ostaje unutra (has_record).
 */
struct FJukeboxBlockEntity : FContainerBlockEntity
{
	FJukeboxBlockEntity() : FContainerBlockEntity(1, EBlockEntityKind::Jukebox) {}

	static bool ClassOf(const FBlockEntity& Entity) { return Entity.GetKind() == EBlockEntityKind::Jukebox; }

	/** JukeboxSongPlayer.tick: nota svakih 20 tickova, pjesma stane kad je odsvirana */
	virtual bool Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos) override;

	/** popOutTheItem pri lomu: samo ploca iskoci, polja se ne prosipaju */
	virtual void PreRemoveSideEffects(IVoxelLevelAccessor& Level, const FIntVector& Pos) override;

	/** JukeboxBlockEntity.setRemoved: zvuk pjesme stane */
	virtual void SetRemoved(IVoxelLevelAccessor& Level, const FIntVector& Pos) override;

	/** JukeboxBlockEntity.setTheItem s plocom u polju 0: pjesma krene od nule, has_record, natpis "Now Playing" */
	void StartSong(IVoxelLevelAccessor& Level, const FIntVector& Pos);

	/** JukeboxSongPlayer.stop: pjesma stane, ploca ostaje unutra */
	void StopSong(IVoxelLevelAccessor& Level, const FIntVector& Pos);

	/** JukeboxBlockEntity.popOutTheItem: ploca iskoci iznad gramofona, has_record se ugasi */
	void PopOutTheItem(IVoxelLevelAccessor& Level, const FIntVector& Pos);

	bool bSongPlaying = false;
	int64 SongTicks = 0;

private:
	/** Mjesto ploce koja iskoci (Vec3.atLowerCornerWithOffset(pos, 0.5, 1.01, 0.5).offsetRandomXZ(random, 0.7)) */
	static FVector GetPopOutPosition(IVoxelLevelAccessor& Level, const FIntVector& Pos);
};

/** Ukrasna posuda (DecoratedPotBlockEntity): jedna hrpa i ljuljanje (wobble) */
struct FDecoratedPotBlockEntity : FContainerBlockEntity
{
	FDecoratedPotBlockEntity() : FContainerBlockEntity(1, EBlockEntityKind::DecoratedPot) {}

	static bool ClassOf(const FBlockEntity& Entity) { return Entity.GetKind() == EBlockEntityKind::DecoratedPot; }

	/** Vrste ljuljanja (DecoratedPotBlockEntity.WobbleStyle) i njihovo trajanje u tickovima */
	static constexpr int32 WobblePositive = 0;
	static constexpr int32 WobbleNegative = 1;
	static constexpr int32 WobbleDurations[2] = { 7, 10 };

	/** DecoratedPotBlockEntity.wobble (blockEvent -> triggerEvent): posuda se zaljulja od ovog ticka */
	void Wobble(IVoxelLevelAccessor& Level, const FIntVector& Pos, int32 Style);

	/** Tick svijeta pocetka ljuljanja i vrsta (-1 = nema) */
	int64 WobbleStartTick = 0;
	int32 WobbleStyle = -1;
};

/** Tekst znaka (SignBlockEntity): prednja i straznja strana i vosak, koji zabrani mijenjanje */
struct FSignBlockEntity : FBlockEntity
{
	FSignBlockEntity() : FBlockEntity(EBlockEntityKind::Sign) {}

	static bool ClassOf(const FBlockEntity& Entity) { return Entity.GetKind() == EBlockEntityKind::Sign; }

	FSignText Front;
	FSignText Back;
	bool bWaxed = false;

	FSignText& GetText(bool bFront) { return bFront ? Front : Back; }
	const FSignText& GetText(bool bFront) const { return bFront ? Front : Back; }
};

/**
 * Zvono (BellBlockEntity): ljuljanje nakon udarca. Dok traje, blok je u stanju shaking=true (okvir bez tijela, nije
 * Minecraftovo), a tijelo crta zaseban actor
 */
struct FBellBlockEntity : FBlockEntity
{
	/** BellBlockEntity.DURATION: ljuljanje traje 50 tickova */
	static constexpr int32 Duration = 50;

	FBellBlockEntity() : FBlockEntity(EBlockEntityKind::Bell) {}

	static bool ClassOf(const FBlockEntity& Entity) { return Entity.GetKind() == EBlockEntityKind::Bell; }

	/** BellBlockEntity.tick: ticks raste dok se ljulja, na 50 ljuljanje stane */
	virtual bool Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos) override;

	/** Chunk je otisao ili je blok uklonjen: zvono se vrati u mirovanje */
	virtual void SetRemoved(IVoxelLevelAccessor& Level, const FIntVector& Pos) override;

	/** BellBlockEntity.onHit i triggerEvent: smjer udarca, ljuljanje iznova od nule */
	void OnHit(IVoxelLevelAccessor& Level, const FIntVector& Pos, const FIntVector& Direction);

	int32 Ticks = 0;
	bool bShaking = false;

	/** Stranica udarca (clickDirection) */
	FIntVector ClickDirection = FIntVector::ZeroValue;

private:
	/** Stanje shaking bloka prati ljuljanje */
	static void SetShakingState(IVoxelLevelAccessor& Level, const FIntVector& Pos, bool bShaking);
};

/** Stvaratelj (SpawnerBlockEntity): drzi BaseSpawner */
struct FSpawnerBlockEntity : FBlockEntity
{
	FSpawnerBlockEntity() : FBlockEntity(EBlockEntityKind::Spawner) {}

	static bool ClassOf(const FBlockEntity& Entity) { return Entity.GetKind() == EBlockEntityKind::Spawner; }

	/** SpawnerBlock.getTicker: serverTick i clientTick jedan za drugim (Minecraft ih tika na posluzitelju i klijentu) */
	virtual bool Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos) override;

	FSpawnerData Spawner;
};
