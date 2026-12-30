// Prikaz sadrzaja blokova u svijetu po Minecraftovim BlockEntityRenderer klasama (Docs/PLAN_Refactoring.md korak 12):
// tekst znaka, predmeti na polici, stvorenje u stvaratelju, poklopac skrinje, tijelo zvona i ljuljanje ukrasne posude.
// Sadrzaj zivi u AVoxelWorld (FBlockEntity); renderer od njega gradi actore i meshe kad se sadrzaj promijeni i animira
// ih izmedu dva ticka. Dispecer (Minecraftov BlockEntityRenderDispatcher) drzi sve renderere i popis promijenjenih celija.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BlockEntity.h"
#include "BlockType.h"
#include "BlockEntityRenderers.generated.h"

class AVoxelWorld;
class ABlockPartActor;
class AShelfItemsActor;
class ASignTextActor;
class ASpawnerDisplayActor;
class UStaticMesh;
struct FBlockAssets;
struct FBlockDefinition;
struct FBlockModelQuad;
struct FSignText;

/** Prikaz sadrzaja jedne vrste bloka */
class MINECRAFTCLONE_API FBlockEntityRenderer
{
public:
	explicit FBlockEntityRenderer(AVoxelWorld& InWorld) : World(InWorld) {}
	virtual ~FBlockEntityRenderer() = default;

	/** Sadrzaj ili blok na Pos se promijenio (ili je chunk dobio vizuale): stvori, osvjezi ili ukloni prikaz */
	virtual void Refresh(const FIntVector& Pos) = 0;

	/** Svaki frame: gibanje izmedu dva ticka (Partial 0..1) */
	virtual void Animate(float Partial) {}

	/** Meshevi koje renderer drzi u memoriji */
	virtual void AddReferencedObjects(FReferenceCollector& Collector) {}

protected:
	template <typename T>
	T* FindEntity(const FIntVector& Pos) const { return CastBlockEntity<T>(FindEntityBase(Pos)); }
	FBlockEntity* FindEntityBase(const FIntVector& Pos) const;

	/** Ima li chunk celije vizuale (prikaz sadrzaja postoji samo uz njih) */
	bool HasVisuals(const FIntVector& Pos) const;

	const FBlockAssets* FindAssets(EBlockType Type) const;
	FTransform GetInstanceTransform(const FIntVector& Pos, EBlockType Type, uint16 State) const;
	void SetVisualTransform(const FIntVector& Pos, const FTransform& Transform) const;

	AVoxelWorld& World;
};

/** SignRenderer i HangingSignRenderer: tekst obje strane znaka kao mesh */
class MINECRAFTCLONE_API FSignRenderer : public FBlockEntityRenderer
{
public:
	using FBlockEntityRenderer::FBlockEntityRenderer;
	virtual void Refresh(const FIntVector& Pos) override;

	ASignTextActor* GetActor(const FIntVector& Pos) const;

	/** Plohe slova jedne strane znaka u koordinatama modela (AbstractSignRenderer.renderSignText) */
	static void BuildTextQuads(const FBlockDefinition& Def, uint16 State, const FSignText& Text, bool bFront, TArray<FBlockModelQuad>& Out);

private:
	TMap<FIntVector, TObjectPtr<ASignTextActor>> Actors;
};

/** ShelfRenderer: predmeti u tri polja police */
class MINECRAFTCLONE_API FShelfRenderer : public FBlockEntityRenderer
{
public:
	using FBlockEntityRenderer::FBlockEntityRenderer;
	virtual void Refresh(const FIntVector& Pos) override;

	AShelfItemsActor* GetActor(const FIntVector& Pos) const { return Actors.FindRef(Pos); }

private:
	TMap<FIntVector, TObjectPtr<AShelfItemsActor>> Actors;
};

/** SpawnerRenderer: stvorenje koje se vrti u kavezu */
class MINECRAFTCLONE_API FSpawnerRenderer : public FBlockEntityRenderer
{
public:
	using FBlockEntityRenderer::FBlockEntityRenderer;
	virtual void Refresh(const FIntVector& Pos) override;
	virtual void Animate(float Partial) override;

	ASpawnerDisplayActor* GetActor(const FIntVector& Pos) const { return Actors.FindRef(Pos); }

private:
	TMap<FIntVector, TObjectPtr<ASpawnerDisplayActor>> Actors;
};

/** ChestRenderer: podignut poklopac skrinje (stanje lid=open) kao zaseban actor oko sarke */
class MINECRAFTCLONE_API FChestRenderer : public FBlockEntityRenderer
{
public:
	using FBlockEntityRenderer::FBlockEntityRenderer;
	virtual void Refresh(const FIntVector& Pos) override;
	virtual void Animate(float Partial) override;
	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;

	ABlockPartActor* GetActor(const FIntVector& Pos) const;

private:
	TMap<FIntVector, TWeakObjectPtr<ABlockPartActor>> Actors;

	/** Mesh poklopca po vrsti skrinje i polovici (jednostruka, lijeva, desna), u prostoru sarke */
	TMap<FName, TObjectPtr<UStaticMesh>> Meshes;
};

/**
 * BellRenderer: tijelo zvona dok se ljulja (shaking=true, nije Minecraftovo) kao zaseban actor oko tocke ljuljanja;
 * mirno tijelo je dio modela bloka
 */
class MINECRAFTCLONE_API FBellRenderer : public FBlockEntityRenderer
{
public:
	using FBlockEntityRenderer::FBlockEntityRenderer;
	virtual void Refresh(const FIntVector& Pos) override;
	virtual void Animate(float Partial) override;
	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;

	ABlockPartActor* GetActor(const FIntVector& Pos) const;

private:
	TMap<FIntVector, TWeakObjectPtr<ABlockPartActor>> Actors;

	/** Mesh tijela po vrsti zvona, u prostoru tocke ljuljanja */
	TMap<EBlockType, TObjectPtr<UStaticMesh>> Meshes;
};

/** DecoratedPotRenderer: ljuljanje posude zakretom njene instance */
class MINECRAFTCLONE_API FDecoratedPotRenderer : public FBlockEntityRenderer
{
public:
	using FBlockEntityRenderer::FBlockEntityRenderer;
	virtual void Refresh(const FIntVector& Pos) override;
	virtual void Animate(float Partial) override;

	bool IsWobbling(const FIntVector& Pos) const { return Wobbling.Contains(Pos); }

private:
	TSet<FIntVector> Wobbling;
};

/** Svi rendereri sadrzaja i celije ciji se prikaz treba osvjeziti */
UCLASS()
class MINECRAFTCLONE_API UBlockEntityRenderDispatcher : public UActorComponent
{
	GENERATED_BODY()

public:
	UBlockEntityRenderDispatcher();

	virtual void InitializeComponent() override;
	static void AddReferencedObjects(UObject* InThis, FReferenceCollector& Collector);

	/** Prikaz sadrzaja na Pos treba osvjeziti (sadrzaj, vrsta ili stanje bloka se promijenilo) */
	void MarkDirty(const FIntVector& Pos) { Dirty.Add(Pos); }

	/** Osvjezi prikaz promijenjenih celija (redom znak, polica, stvaratelj, skrinja, zvono, posuda), pa animiraj sve */
	void Update(float Partial);

	/** Samo animacija (Partial 0..1) */
	void Animate(float Partial);

	FSignRenderer& GetSigns() const { return *Signs; }
	FShelfRenderer& GetShelves() const { return *Shelves; }
	FSpawnerRenderer& GetSpawners() const { return *Spawners; }
	FChestRenderer& GetChests() const { return *Chests; }
	FBellRenderer& GetBells() const { return *Bells; }
	FDecoratedPotRenderer& GetPots() const { return *Pots; }

private:
	TSet<FIntVector> Dirty;

	TUniquePtr<FSignRenderer> Signs;
	TUniquePtr<FShelfRenderer> Shelves;
	TUniquePtr<FSpawnerRenderer> Spawners;
	TUniquePtr<FChestRenderer> Chests;
	TUniquePtr<FBellRenderer> Bells;
	TUniquePtr<FDecoratedPotRenderer> Pots;

	/** Redom kojim se osvjezavaju i animiraju */
	TArray<FBlockEntityRenderer*> Renderers;
};
