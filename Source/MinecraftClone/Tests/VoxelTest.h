// Osnova headless testova (Docs/PLAN_Refactoring.md, korak 2): Template Method. Osnova broji provjere, ispisuje
// "[OZNAKA] ... -> OK" i zavrsnu liniju "[OZNAKA] test GOTOVO: neuspjelih provjera N", registrira konzolnu komandu i
// u headless runu ugasi proces kad test zavrsi; test daje samo korake (Run). Ispis u logu je isti kao prije osnove,
// pa Scripts/run_headless_tests.sh i markeri iz CLAUDE.md vrijede i dalje. Testovi se ne prevode u Shippingu.

#pragma once

#include "CoreMinimal.h"
#include "ItemType.h"

#if !UE_BUILD_SHIPPING

#include "HAL/IConsoleManager.h"
#include "Logging/LogCategory.h"
#include "UObject/WeakObjectPtrTemplates.h"

class AVoxelWorld;
class AFirstPersonCharacter;
class AFirstPersonPlayerController;
class UBlockRegistry;
struct FInventorySlot;

class FVoxelTest : public TSharedFromThis<FVoxelTest>
{
public:
	FVoxelTest(const TCHAR* InTag, const FLogCategoryBase& InCategory);
	virtual ~FVoxelTest() = default;

	/** Pokrene test na svijetu iz konzolne komande i u headless runu zakaze gasenje procesa */
	static void RunCommand(const TSharedRef<FVoxelTest>& Test, const TArray<FString>& Args, UWorld* World, float QuitDelay);

protected:
	/**
	 * Koraci testa. Vrati koliko sekundi test jos traje nakon povratka (0 = gotov odmah); test koji traje dalje
	 * nastavlja kroz Schedule i sam zove Finish.
	 */
	virtual float Run(const TArray<FString>& Args) = 0;

	/** "[OZNAKA] <What> -> OK" ili "-> FAIL"; neuspjeh se broji */
	void Check(bool bOk, const FString& What);

	/** "[OZNAKA] <Text>" */
	void Log(const FString& Text) const;
	void Warn(const FString& Text) const;

	/** "[OZNAKA] test GOTOVO: neuspjelih provjera N -> OK" ili "-> FAIL" */
	void Finish() const;

	/**
	 * Item.useOn jednog predmeta Item na blok Pos, kao desni klik kad ga blok ne potrosi (sjekira, lopata, sace, jaje).
	 * true = klik je potrosen (i FAIL jajeta); OutHeld = hrpa od jednog predmeta nakon klika
	 */
	bool ItemUseOn(const FIntVector& Pos, EItemType Item, const FIntVector& Face = FIntVector::ZeroValue,
		const FVector& Look = FVector::ForwardVector, FInventorySlot* OutHeld = nullptr);

	/** BlockBehaviour.useItemOn bloka na Pos s jednim predmetom Item u ruci (skare na bundevi); true = SUCCESS */
	bool BlockUseItemOn(const FIntVector& Pos, EItemType Item, const FIntVector& Face, const FVector& Look);

	/** Igrac desnim klikom praznom rukom na blok na Pos (useItemOn, pa useWithoutItem); prozor otvara njegov kontroler */
	bool PlayerUseBlock(const FIntVector& Pos);

	/** Kontroler igraca (prozori) */
	AFirstPersonPlayerController* GetPlayerController() const;

	/** Pozove Fn nakon Delay sekundi ako svijet jos postoji; test zivi dok se ne izvrsi zadnji zakazani poziv */
	void Schedule(float Delay, TFunction<void()> Fn);

	TWeakObjectPtr<AVoxelWorld> VoxelWorld;
	TWeakObjectPtr<AFirstPersonCharacter> Player;
	TWeakObjectPtr<UBlockRegistry> Registry;
	int32 Failures = 0;

private:
	const TCHAR* Tag;
	const FLogCategoryBase& Category;
};

/** Konzolna komanda testa: static TVoxelTestCommand<FBellTest> GBellTestCommand(TEXT("voxel.belltest"), TEXT("...")); */
template <typename TTest>
class TVoxelTestCommand
{
public:
	/** QuitDelay: sekundi nakon trajanja testa do gasenja headless procesa */
	TVoxelTestCommand(const TCHAR* Name, const TCHAR* Help, float QuitDelay = 2.0f)
		: Command(Name, Help, FConsoleCommandWithWorldAndArgsDelegate::CreateLambda(
			[QuitDelay](const TArray<FString>& Args, UWorld* World)
			{
				FVoxelTest::RunCommand(MakeShared<TTest>(), Args, World, QuitDelay);
			}))
	{
	}

private:
	FAutoConsoleCommandWithWorldAndArgs Command;
};

#endif
