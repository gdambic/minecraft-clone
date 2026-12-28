// voxel.sndtest: zvukovi blokova ([SND] u logu, Docs/PLAN_BlockSounds.md). Ispise koju sound grupu i koje sampleove
// koristi svaki blok (ili samo trazeni) i odsvira hit + break kod igraca. Headless run bez zvuka i dalje provjeri da
// nijedan blok ne pada na fallback i da svi assetovi postoje, pa se sam ugasi.
// Primjer: UnrealEditor-Cmd.exe ... -ExecCmds="voxel.sndtest"

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockRegistry.h"
#include "BlockSoundLibrary.h"
#include "FirstPersonCharacter.h"
#include "MinecraftClone.h"
#include "Sound/SoundBase.h"
#include "VoxelWorld.h"

class FBlockSoundTest : public FVoxelTest
{
public:
	FBlockSoundTest() : FVoxelTest(TEXT("[SND]"), LogVoxelData) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FBlockSoundTest> GBlockSoundTestCommand(
	TEXT("voxel.sndtest"),
	TEXT("Provjeri zvukove blokova: [BlockType] ili bez argumenta za sve."));

float FBlockSoundTest::Run(const TArray<FString>& Args)
{
	UWorld* World = VoxelWorld->GetWorld();
	UBlockRegistry* BlockRegistry = Registry.Get();
	if (!World || !BlockRegistry)
	{
		UE_LOG(LogVoxelData, Error, TEXT("[SND] nema svijeta ili registryja"));
		return 0.f;
	}

	const UEnum* BlockEnum = StaticEnum<EBlockType>();
	const UEnum* GroupEnum = StaticEnum<EBlockSoundGroup>();
	const FString Filter = Args.Num() > 0 ? Args[0] : FString();

	FVector PlayLocation = FVector::ZeroVector;
	if (const APawn* Pawn = Player.Get())
	{
		PlayLocation = Pawn->GetActorLocation();
	}

	int32 Checked = 0;
	int32 Missing = 0;

	// -1: zadnji unos enuma je _MAX koji nije pravi blok
	for (int32 Index = 0; Index < BlockEnum->NumEnums() - 1; ++Index)
	{
		const EBlockType BlockType = (EBlockType)BlockEnum->GetValueByIndex(Index);
		const FString Name = BlockEnum->GetNameStringByIndex(Index);

		if (BlockType == EBlockType::Air || (!Filter.IsEmpty() && !Name.Equals(Filter, ESearchCase::IgnoreCase)))
		{
			continue;
		}

		++Checked;
		const EBlockSoundGroup Group = BlockRegistry->GetBlockSoundGroup(BlockType);
		USoundBase* Hit = BlockRegistry->GetRandomBlockSound(BlockType, EBlockSoundEvent::Hit);
		USoundBase* Break = BlockRegistry->GetRandomBlockSound(BlockType, EBlockSoundEvent::Break);

		UE_LOG(LogVoxelData, Log, TEXT("[SND] %s grupa=%s hit=%s break=%s"),
			*Name, *GroupEnum->GetNameStringByValue((int64)Group),
			Hit ? *Hit->GetName() : TEXT("NEMA"),
			Break ? *Break->GetName() : TEXT("NEMA"));

		if (!Hit || !Break)
		{
			++Missing;
			continue;
		}

		UBlockSoundLibrary::PlayBlockSound(World, BlockType, EBlockSoundEvent::Hit, PlayLocation);
		UBlockSoundLibrary::PlayBlockSound(World, BlockType, EBlockSoundEvent::Break, PlayLocation);
	}

	UE_LOG(LogVoxelData, Log, TEXT("[SND] GOTOVO: provjereno=%d, bez zvuka=%d"), Checked, Missing);
	return 0.f;
}

#endif
