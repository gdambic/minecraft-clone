// Prikaz aktivnih vrata Stargatea (Docs/PLAN_Stargate.md, cetvrti korak): chevroni se zakljucavaju jedan po jedan,
// iz otvora izleti kawoosh i vrati se, pa ostaje horizont dogadaja; pri gasenju se horizont uvuce prema sredini.
// Actor nema vlastiti tick: vrijeme mu daje UStargateComponent iz ticka svijeta (Advance), a stvara ga i brise ista
// komponenta. Bez kolizije, pa ne smeta nisanu ni kretanju.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "StargateEffectActor.generated.h"

class AVoxelWorld;
class UStaticMeshComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;

enum class EStargatePhase : uint8
{
	/** Chevroni se zakljucavaju */
	Dialing,
	/** Nestabilni vrtlog izlazi iz otvora i vraca se; horizont vec postoji */
	Kawoosh,
	/** Ustaljen horizont: kroz vrata se moze proci */
	Established,
	/** Horizont se uvlaci prema sredini, zatim actor nestaje */
	Closing,
	/** Gasenje je zavrseno; komponenta brise actor */
	Closed
};

UCLASS(NotBlueprintable)
class MINECRAFTCLONE_API AStargateEffectActor : public AActor
{
	GENERATED_BODY()

public:
	AStargateEffectActor();

	/** Broj chevrona na obodu */
	static constexpr int32 ChevronCount = 7;

	/** Razmak izmedu zakljucavanja dvaju chevrona; prvi se zakljuca jedan razmak nakon aktivacije */
	static constexpr float ChevronInterval = 0.5f;

	/** Od zadnjeg chevrona do kawoosha */
	static constexpr float KawooshDelay = 0.5f;

	/** Trajanje kawoosha: izlazak do najvece dubine pa povratak */
	static constexpr float KawooshDuration = 1.2f;

	/** Dio trajanja kawoosha u kojem vrtlog izlazi (ostatak je povratak) */
	static constexpr float KawooshOutFraction = 0.35f;

	/** Najveca dubina kawoosha ispred ravnine horizonta, u UU */
	static constexpr float KawooshMaxDepth = 300.f;

	/** Trajanje uvlacenja horizonta pri gasenju */
	static constexpr float ClosingDuration = 0.6f;

	/** Pocetak kawoosha i ustaljenog horizonta od aktivacije */
	static constexpr float KawooshStart = ChevronCount * ChevronInterval + KawooshDelay;
	static constexpr float EstablishedStart = KawooshStart + KawooshDuration;

	/**
	 * Polozaj chevrona Index (0 = prvi koji se zakljuca) u ravnini prstena: Side uz prsten (u smjeru Lateral vrata) i
	 * Up. Redom gornji kut, sredina strane, donji kut s jedne strane, pa s druge, a gornji srednji posljednji
	 */
	static FIntPoint GetChevronOffset(int32 Index);

	/** Faza vrata koja se biraju i broj zakljucanih chevrona T sekundi nakon aktivacije */
	static EStargatePhase GetDialPhaseAt(float T, int32& OutLitChevrons);

	/** Dubina kawoosha (UU) T sekundi nakon njegova pocetka; 0 izvan trajanja */
	static float GetKawooshDepthAt(float T);

	/**
	 * Postavi prikaz za vrata sa sredistem Center i osi Normal. bDial = vrata se upravo biraju (chevroni, kawoosh);
	 * inace je horizont odmah ustaljen (dolazna vrata). FrontSign (+1/-1) = strana prema kojoj izlazi kawoosh
	 */
	void Init(AVoxelWorld* InWorld, const FIntVector& Center, const FIntVector& Normal, bool bDial, int32 FrontSign);

	/** Vrijeme od zadnjeg poziva; iz ticka svijeta */
	void Advance(float DeltaSeconds);

	/** Ugasi vrata: horizont se uvuce, a vrata koja se jos biraju nestanu odmah */
	void Close();

	EStargatePhase GetPhase() const { return Phase; }
	bool IsOpen() const { return Phase == EStargatePhase::Established; }
	int32 GetLitChevrons() const { return LitChevrons; }
	float GetElapsed() const { return Elapsed; }
	float GetKawooshDepth() const { return KawooshDepth; }
	int32 GetFrontSign() const { return FrontSign; }

	/** Mjerilo horizonta (1 = cijeli otvor 3x3, 0 = uvucen); 0 i dok horizont jos ne postoji */
	float GetHorizonScale() const;

	/** Je li prikaz potpun (mesh i materijal horizonta, kawoosha i chevrona); false = asseti nisu uvezeni */
	bool HasVisuals() const;

private:
	void SetPhase(EStargatePhase NewPhase);
	void UpdateVisuals();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;

	/** Ravnina horizonta u otvoru 3x3 */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Horizon;

	/** Vrtlog: kugla rastegnuta prema naprijed */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Kawoosh;

	/** Plavi odsjaj horizonta na okolinu */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> HorizonLight;

	/** Narancasti sjaj preko bloka chevrona i njegovo svjetlo */
	UPROPERTY(VisibleAnywhere)
	TArray<TObjectPtr<UStaticMeshComponent>> Chevrons;

	UPROPERTY(VisibleAnywhere)
	TArray<TObjectPtr<UPointLightComponent>> ChevronLights;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> KawooshMaterial;

	TWeakObjectPtr<AVoxelWorld> VoxelWorld;
	FIntVector GateCenter = FIntVector::ZeroValue;
	FIntVector GateNormal = FIntVector(1, 0, 0);
	EStargatePhase Phase = EStargatePhase::Established;
	int32 LitChevrons = 0;
	int32 FrontSign = 1;
	float Elapsed = 0.f;
	float ClosingElapsed = 0.f;
	float KawooshDepth = 0.f;
};
