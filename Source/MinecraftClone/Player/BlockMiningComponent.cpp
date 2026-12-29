#include "BlockMiningComponent.h"
#include "BlockRegistry.h"
#include "BlockSoundLibrary.h"
#include "MinecraftClone.h"
#include "VoxelWorld.h"
#include "Components/AudioComponent.h"
#include "HAL/IConsoleManager.h"
#include "VoxelConstants.h"

namespace
{
	/**
	 * Koliko dulje traje kopanje bloka koji zahtijeva alat kad igrac nema
	 * pravi alat. Minecraft bazno vrijeme je hardness × 1.5 s pravim alatom
	 * i hardness × 5 bez njega - odnos tih faktora.
	 */
	constexpr float WrongToolTimePenalty = 5.0f / 1.5f;

	TAutoConsoleVariable<int32> CVarCrackStage(
		TEXT("voxel.crack.stage"), -1,
		TEXT("Prisilno prikazi fazu pukotine 0..9 na bloku u koji igrac gleda (-1 = iskljuceno)."));
}

UBlockMiningComponent::UBlockMiningComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

int32 UBlockMiningComponent::ProgressToStage(float Progress)
{
	if (Progress <= 0.0f)
	{
		return -1;
	}
	return FMath::Clamp(FMath::FloorToInt(Progress * 10.0f), 0, 9);
}

uint32 UBlockMiningComponent::GetBreakerId() const
{
	// Kad dode multiplayer, ovdje ide PlayerId
	return GetOwner() ? GetOwner()->GetUniqueID() : 0;
}

void UBlockMiningComponent::SetTarget(FIntVector GridPos)
{
	if (bHasTarget && GridPos == TargetPos)
	{
		return;
	}

	ResetProgress();
	bHasTarget = true;
	TargetPos = GridPos;
	UpdateCrack();
}

void UBlockMiningComponent::ClearTarget()
{
	if (!bHasTarget)
	{
		return;
	}

	ResetProgress();
	bHasTarget = false;
	UpdateCrack();
}

void UBlockMiningComponent::StartMining()
{
	bMining = true;
}

void UBlockMiningComponent::StopMining()
{
	bMining = false;
	ResetProgress();
	UpdateCrack();
}

void UBlockMiningComponent::ResetProgress()
{
	Progress = 0.0f;
	ElapsedTime = 0.0f;

	// Sljedeci pocetak kopanja (ili promjena alata) opet zvuci odmah
	HitSoundTimer = 0.0f;
}

float UBlockMiningComponent::GetBreakTime(FIntVector GridPos, EItemType HeldItem, bool* bOutCanHarvest) const
{
	const EBlockType Type = VoxelWorld ? VoxelWorld->GetBlockTypeAt(GridPos) : EBlockType::Air;
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry && Type != EBlockType::Air
		? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def || Def->TimeToDestroy < 0.0f)
	{
		return -1.0f;
	}

	// Minecraft instabreak (baklja): blok puca na prvi udarac bilo cime
	if (Def->TimeToDestroy == 0.0f)
	{
		if (bOutCanHarvest)
		{
			*bOutCanHarvest = true;
		}
		return 0.0f;
	}

	// Player.getDestroySpeed i hasCorrectToolForDrops: brzinu i pravo na plijen daje komponenta alata predmeta
	// (krampe po oznakama mineable i incorrect_for_*_tool, mac i skare paucinu, lisce i vunu), bez nje ruka
	const FItemDefinition* Item = HeldItem != EItemType::None ? Registry->GetItemDefinition(HeldItem) : nullptr;
	const FToolComponent* Tool = Item ? Item->Tool.Get() : nullptr;
	const float MiningSpeed = Tool ? Tool->GetMiningSpeed(Type) : 1.0f;
	const bool bCanHarvest = !Def->bRequiresTool || (Tool && Tool->IsCorrectForDrops(Type));
	if (bOutCanHarvest)
	{
		*bOutCanHarvest = bCanHarvest;
	}
	// Oznaka sword_instantly_mines ima brzinu Float.MAX_VALUE (bambus puca na prvi udarac)
	if (MiningSpeed >= TNumericLimits<float>::Max())
	{
		return 0.0f;
	}

	const float Seconds = Def->TimeToDestroy * (bCanHarvest ? 1.0f : WrongToolTimePenalty)
		/ FMath::Max(MiningSpeed, KINDA_SMALL_NUMBER);

	// Zaokruzi na gore na cijeli tick (vanilla). Epsilon da 1.5 s * 20 ne
	// postane 31 ticka zbog float greske.
	const float Ticks = FMath::CeilToFloat(Seconds / VoxelConstants::TickSeconds - 1e-3f);
	return FMath::Max(Ticks, 1.0f) * VoxelConstants::TickSeconds;
}

bool UBlockMiningComponent::TickMining(float DeltaTime, EItemType HeldItem)
{
	if (!bMining || !bHasTarget || !VoxelWorld)
	{
		UpdateCrack();
		return false;
	}

	if (HeldItem != MiningItem)
	{
		MiningItem = HeldItem;
		ResetProgress();
	}

	bool bCanHarvest = true;
	const float BreakTime = GetBreakTime(TargetPos, HeldItem, &bCanHarvest);
	if (BreakTime < 0.0f)
	{
		UpdateCrack();
		return false;
	}

	ElapsedTime += DeltaTime;

	// Blok od jednog ticka puca odmah, na prvi frame (vanilla instant mining)
	Progress = BreakTime <= VoxelConstants::TickSeconds ? 1.0f : Progress + DeltaTime / BreakTime;

	if (Progress >= 1.0f)
	{
		if (bLogStages)
		{
			UE_LOG(LogMinecraftClone, Log, TEXT("[CRACK] lom t=%.3f (ocekivano %.3f)"), ElapsedTime, BreakTime);
		}

		const FIntVector BrokenPos = TargetPos;
		ResetProgress();
		bHasTarget = false;
		UpdateCrack();

		// Drop samo ako je blok kopan alatom koji ga moze pozeti; sto ispadne ovisi i o alatu (skare)
		VoxelWorld->DestroyBlockAt(BrokenPos, bCanHarvest, HeldItem, /*bByEntity=*/true);
		return true;
	}

	UpdateCrack();
	PlayHitSound(DeltaTime);
	return false;
}

void UBlockMiningComponent::UpdateCrack()
{
	int32 Stage = bHasTarget ? ProgressToStage(Progress) : -1;

	const int32 ForcedStage = CVarCrackStage.GetValueOnGameThread();
	if (bHasTarget && ForcedStage >= 0)
	{
		Stage = FMath::Min(ForcedStage, 9);
	}

	if (Stage == SentStage && (Stage < 0 || TargetPos == SentPos))
	{
		return;
	}

	if (bLogStages && Stage >= 0)
	{
		UE_LOG(LogMinecraftClone, Log, TEXT("[CRACK] blok=%s faza=%d progres=%.3f t=%.3f"),
			*UEnum::GetValueAsString(VoxelWorld ? VoxelWorld->GetBlockTypeAt(TargetPos) : EBlockType::Air),
			Stage, Progress, ElapsedTime);
	}

	SentStage = Stage;
	SentPos = TargetPos;
	if (VoxelWorld)
	{
		VoxelWorld->SetBlockCrack(GetBreakerId(), TargetPos, Stage);
	}
}

void UBlockMiningComponent::PlayHitSound(float DeltaTime)
{
	// Zvuk kopanja: prvi tick odmah, dalje svakih voxel.sound.hitinterval
	// (vanilla 4 ticka). Blok koji je upravo puknuo ne zvuci - njega vec
	// pokriva zvuk loma iz AVoxelWorld::NotifyBlockDestroyed.
	HitSoundTimer -= DeltaTime;
	if (HitSoundTimer > 0.0f)
	{
		return;
	}
	HitSoundTimer = UBlockSoundLibrary::GetHitSoundInterval();

	// Prethodni udarac se gasi - sample na pola pitcha traje do 1.4 s, pa
	// bi se bez toga slozilo 5-7 glasova u jedan drone.
	if (UAudioComponent* Previous = HitSoundComponent.Get())
	{
		Previous->FadeOut(UBlockSoundLibrary::GetHitSoundFadeOut(), 0.0f);
	}

	HitSoundComponent = UBlockSoundLibrary::PlayBlockSound(this, VoxelWorld->GetBlockTypeAt(TargetPos),
		EBlockSoundEvent::Hit,
		VoxelWorld->GridToWorld(TargetPos.X, TargetPos.Y, TargetPos.Z));
}
