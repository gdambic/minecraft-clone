// Ponasanje predmeta po Minecraftovoj klasi Item (Docs/PLAN_Refactoring.md, korak 9). Svaka vrsta predmeta ima jednu
// instancu, koju registar napravi pri ucitavanju po "behavior" iz Generated/ItemComponents.json (klasa predmeta u
// jaru: AxeItem -> Axe) ili po tome postavlja li predmet blok (BlockItem). Instanca nema promjenjivo stanje; svijet
// vidi kroz IVoxelLevelAccessor, a lik kroz AActor (luk i buzdovan zovu svoje komponente na liku).

#pragma once

#include "CoreMinimal.h"
#include "BlockBehavior.h"

class AActor;
struct FInventorySlot;

/** UseOnContext: desni klik predmetom na blok */
struct FItemUseOnContext
{
	/** Kliknuti blok */
	FIntVector ClickedPos = FIntVector::ZeroValue;

	/** Kliknuta stranica (normala prema igracu) */
	FIntVector ClickedFace = FIntVector::ZeroValue;

	/** Tocka pogotka u blokovima (srediste celije P je FVector(P)); prazno kad nije poznata */
	TOptional<FVector> ClickLocation;

	/** Smjer pogleda igraca */
	FVector LookDirection = FVector::ForwardVector;

	/** Igrac drzi Shift (isSecondaryUseActive) */
	bool bSecondaryUse = false;

	/** Igrac koji klika; nullptr u testovima koji zovu predmet izravno */
	AActor* Player = nullptr;
};

class MINECRAFTCLONE_API FItemBehavior
{
public:
	virtual ~FItemBehavior() = default;

	/** Instanca ponasanja za "behavior" iz podataka; None = osnova, bBlockItem = predmet postavlja blok */
	static TSharedRef<FItemBehavior> Create(FName Behavior, bool bBlockItem);

	/**
	 * Item.useOn: desni klik hrpom Held na blok, nakon sto ga blok nije potrosio. Predmet sam smanji hrpu kad se
	 * potrosi (ItemStack.shrink). Pass = nista se nije dogodilo i klik ide dalje (Use).
	 */
	virtual EBlockUseResult UseOn(IVoxelLevelAccessor& Level, const FItemUseOnContext& Context, FInventorySlot& Held) const
	{
		return EBlockUseResult::Pass;
	}

	/** Item.use: desni klik u zrak ili klik koji ni blok ni UseOn nije potrosio; true = klik potrosen */
	virtual bool Use(AActor& Player, FInventorySlot& Held) const { return false; }

	/**
	 * Lijeva tipka (nije Minecraftovo): predmet koji napada sam, bez kopanja i udarca rukom (Terrarijin cep,
	 * noMelee). true = predmet je preuzeo napad
	 */
	virtual bool StartAttack(AActor& Player) const { return false; }

	/** Lijeva tipka pustena; samo za predmete kojima StartAttack vraca true */
	virtual void StopAttack(AActor& Player) const {}
};
