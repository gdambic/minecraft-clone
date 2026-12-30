// Ponasanje bloka po Minecraftovoj klasi Block (Docs/PLAN_Refactoring.md, korak 7). Svaka vrsta bloka ima jednu
// instancu, koju registar napravi pri ucitavanju po "behavior" iz Blocks.json (FBlockBehavior::Create). Metode nose
// Minecraftova imena, a podrazumijevano ponasanje osnove je ono iz Block i BlockBehaviour. Instanca nema
// promjenjivo stanje: sve sto se mijenja zivi u celiji ili u sadrzaju bloka.

#pragma once

#include "CoreMinimal.h"
#include "BlockDefinition.h"
#include "BlockEntity.h"
#include "VoxelLevel.h"

class FJsonObject;
class IMenuOpener;
struct FRandomStream;

/** BlockPlaceContext: sto getStateForPlacement zna o postavljanju */
struct FBlockPlaceContext
{
	const IVoxelLevelReader& Level;

	/** Celija u koju se blok postavlja */
	FIntVector Pos;

	/** Kliknuta stranica (normala prema celiji Pos); nula kad nema klika */
	FIntVector ClickedFace;

	/** Smjer pogleda igraca */
	FVector LookDirection;

	/** Tocka pogotka u blokovima (srediste celije P je FVector(P)); prazno kad nije poznata */
	TOptional<FVector> ClickLocation;

	/** Predmet koji se postavlja */
	EItemType Item = EItemType::None;

	/** Igrac drzi Shift (isSecondaryUseActive) */
	bool bSecondaryUse = false;

	/** Predmet zamjenjuje kliknuti blok (replaceClicked), pa je Pos kliknuta celija */
	bool bReplacingClicked = false;

	/** Klik je u gornjoj polovici kliknute celije (clickLocation.y - pos.y > 0.5) */
	bool bClickUpperHalf = false;

	/** getNearestLookingDirections: sest smjerova od najblizeg pogledu, suprotno kliknutoj stranici prvo */
	TArray<FIntVector> NearestLookingDirections;

	/** getHorizontalDirection: vodoravni smjer u kojem igrac gleda */
	FIntVector HorizontalDirection = FIntVector::ZeroValue;

	/**
	 * getRotation: kut pogleda kao Minecraftov yRot, 0 = jug, 90 = zapad. Minecraftov smjer pogleda je
	 * (-sin yRot, cos yRot) u osima x i z, a nase X i Y su njegove x i z
	 */
	float GetRotation() const { return FMath::RadiansToDegrees(FMath::Atan2(-(float)LookDirection.X, (float)LookDirection.Y)); }
};

/** Sto canBeReplaced(context) zna o postavljanju */
struct FBlockReplaceContext
{
	/** Predmet koji se postavlja */
	EItemType Item = EItemType::None;

	/** Igrac drzi Shift (isSecondaryUseActive) */
	bool bSecondaryUse = false;

	/**
	 * replacingClickedOnBlock: pita se kliknuti blok. Minecraftov BlockPlaceContext ga drzi na true dok pita kliknuti
	 * blok, a za susjednu celiju je false
	 */
	bool bReplacingClicked = false;

	/** Kliknuta stranica; nula kad nema klika */
	FIntVector ClickedFace = FIntVector::ZeroValue;

	/** Klik je u gornjoj polovici kliknute celije (clickLocation.y - pos.y > 0.5) */
	bool bClickUpperHalf = false;
};

/** Vrsta i stanje celije (Minecraftov BlockState) */
struct FBlockCellState
{
	EBlockType Type = EBlockType::Air;
	uint16 State = 0;
};

/** Desni klik na blok (useItemOn, useWithoutItem; Minecraftov BlockHitResult) */
struct FBlockUseContext
{
	/** Smjer pogleda igraca */
	FVector LookDirection = FVector::ForwardVector;

	/** Tocka pogotka u blokovima (srediste celije P je FVector(P)); prazno kad nije poznata */
	TOptional<FVector> HitLocation;

	/** Normala stranice pogotka; nula kad nije poznata */
	FVector HitNormal = FVector::ZeroVector;

	/** Igrac koji klika; nullptr u testovima (predmet koji blok vrati tada ispadne na blok) */
	AActor* Player = nullptr;

	/** Tko otvara prozor bloka (Player.openMenu); nullptr = klik bez igraca, prozor se ne otvara */
	IMenuOpener* MenuOpener = nullptr;
};

/** InteractionResult desnog klika predmetom na blok */
enum class EBlockUseResult : uint8
{
	/** Klik je potrosen (SUCCESS, CONSUME) */
	Success,
	/** Blok nista ne radi; klik ide dalje (PASS) */
	Pass,
	/** Blok ne zna za predmet; klik ide dalje kao da je ruka prazna (TRY_WITH_EMPTY_HAND) */
	TryWithEmptyHand,
	/** Klik nije uspio i nista dalje se ne radi (FAIL: jaje bez stvorenja, predmet koji se ne moze postaviti) */
	Fail,
};

/** Ponasanje (EBlockBehavior iz Blocks.json) bloka na Pos; None za zrak */
EBlockBehavior GetBehaviorAt(const IVoxelLevelReader& Level, const FIntVector& Pos);

class MINECRAFTCLONE_API FBlockBehavior
{
public:
	virtual ~FBlockBehavior() = default;

	/** Instanca ponasanja za vrstu "behavior" s parametrima iz unosa Blocks.json (Entry moze biti prazan) */
	static TSharedRef<FBlockBehavior> Create(EBlockBehavior Behavior, const TSharedPtr<FJsonObject>& Entry);

	/** Veze ponasanje s definicijom u registru; registar je zove kad su definicije gotove */
	void Bind(const FBlockDefinition& InDefinition) { Definition = &InDefinition; }

	const FBlockDefinition& GetDefinition() const { return *Definition; }

	/** BlockBehaviour.canSurvive: moze li blok u stanju State opstati na poziciji */
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const { return true; }

	/**
	 * BlockBehaviour.canBeReplaced(context): predmet Item postavljen na celiju ovog bloka zauzme njeno mjesto (trava),
	 * ili ga dopuni kad je to predmet ovog bloka (latice, lisaj, ploca, snijeg)
	 */
	virtual bool CanBeReplaced(uint16 State, const FBlockReplaceContext& Context) const;

	/**
	 * Block.getStateForPlacement: stanje postavljenog bloka; prazno = ne moze se postaviti. Kad na Pos vec stoji ovaj
	 * blok koji predmet dopunjuje (CanBeReplaced), vraca njegovo novo stanje
	 */
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const { return 0; }

	/**
	 * getStateForPlacement koji daje i drugi blok (bambus na podlozi postavi mladicu, vrijeza iznad vrijeze tijelo);
	 * zadano blok ove vrste u stanju iz GetStateForPlacement
	 */
	virtual TOptional<FBlockCellState> GetBlockForPlacement(const FBlockPlaceContext& Context) const;

	/** BlockBehaviour.onPlace: blok je upravo postao ova vrsta (bilo kojim putem: igrac, nacrt, tick) */
	virtual void OnPlace(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const {}

	/** Block.setPlacedBy: nakon postavljanja (vrata postave gornju polovicu) */
	virtual void SetPlacedBy(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const {}

	/**
	 * BlockBehaviour.updateShape: stanje po susjedima (ograda, stepenice), za sve susjede odjednom. Svijet ga zove
	 * nakon postavljanja i kad se susjed promijeni (UpdateConnections). Moze dati i drugu vrstu (polovica vrata
	 * postane vrsta druge polovice) ili zrak (blok se razbije i ispusti plijen)
	 */
	virtual FBlockCellState UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const { return { Definition ? Definition->BlockType : EBlockType::Air, State }; }

	/**
	 * Dio BlockBehaviour.updateShape koji zakazuje tick (lisce, sljunak) kad se promijeni susjed na From; svijet ga
	 * zove iza UpdateShape
	 */
	virtual void OnNeighborChanged(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FIntVector& From) const {}

	/**
	 * Blok bez oslonca se ne razbije odmah kad se promijeni susjed, nego updateShape zakaze tick za jedan tick, a tick
	 * ga razbije (visece mahovina, spiljske vrijeze, bambus, stabljika lista), pa se nizovi ruse blok po blok
	 */
	virtual bool BreaksOnScheduledTick() const { return false; }

	/** BlockBehaviour.tick: odgodeni tick (ScheduleBlockTick) */
	virtual void Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const {}

	/**
	 * BlockBehaviour.randomTick: nasumicni tick, samo za vrste s "randomTicks"; Random je slucajnost tickova svijeta.
	 * Zadano: blok koji oksidira ("weathering" u Blocks.json) ide u sljedeci stupanj (ChangeOverTimeBlock)
	 */
	virtual void RandomTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const;

	/** Smije li blok u ovom stanju oksidirati (vrata samo donjom polovicom, skrinja zatvorena lijevom polovicom) */
	virtual bool CanChangeOverTime(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const { return true; }

	/**
	 * BlockBehaviour.useItemOn: desni klik hrpom InOutHeld iz ruke (prazna hrpa = prazna ruka); blok moze uzeti ili
	 * vratiti predmete u InOutHeld
	 */
	virtual EBlockUseResult UseItemOn(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FInventorySlot& InOutHeld,
		const FBlockUseContext& Context) const { return EBlockUseResult::TryWithEmptyHand; }

	/** BlockBehaviour.useWithoutItem: desni klik; true = klik potrosen */
	virtual bool UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const { return false; }

	/** EntityBlock.newBlockEntity: sadrzaj bloka ove vrste; nullptr = vrsta nema sadrzaj */
	virtual TUniquePtr<FBlockEntity> NewBlockEntity() const { return nullptr; }

	/** Block.animateTick: cestice i zvuk bloka blizu igraca; true = nesto je nastalo */
	virtual bool AnimateTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const { return false; }

protected:
	/** updateShape blokova koji se ruse tickom (BreaksOnScheduledTick): bez oslonca tick za jedan tick */
	void ScheduleTickIfUnsupported(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const;

	/** tick tih blokova: bez oslonca level.destroyBlock(pos, true) */
	void DestroyIfUnsupported(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const;

	const FBlockDefinition* Definition = nullptr;
};
