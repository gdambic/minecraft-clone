// voxel.pickuptest: pickup dropa ([PICKUP] u logu). Spawna Dirt drop 0.8 bloka ispred igraca (u pickup zoni) i jedan
// 2 bloka ispred (izvan nje). Ocekivano: blizi "[PICKUP] ... pokupljen nakon 0.50 s" i "let gotov nakon 0.150 s", dalji
// nikad. Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "FirstPersonCharacter.h"
#include "ItemDrop.h"
#include "MinecraftClone.h"

class FPickupTest : public FVoxelTest
{
public:
	FPickupTest() : FVoxelTest(TEXT("[PICKUP]"), LogMinecraftClone) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FPickupTest> GPickupTestCommand(
	TEXT("voxel.pickuptest"),
	TEXT("Spawnaj drop u pickup zoni igraca i jedan izvan nje te ispisi kada je pokupljen"),
	3.0f);

float FPickupTest::Run(const TArray<FString>& Args)
{
	// Svijet treba vremena za generaciju i doskok igraca
	constexpr float Delay = 5.0f;
	Schedule(Delay, [this]()
	{
		ACharacter* P = Player.Get();
		if (!P)
		{
			Warn(TEXT("test: nema igraca"));
			return;
		}

		const FVector Forward = P->GetActorForwardVector().GetSafeNormal2D();
		AItemDrop::SpawnItemDrop(P, EItemType::Dirt, P->GetActorLocation() + Forward * 80.0f);
		AItemDrop::SpawnItemDrop(P, EItemType::Stone, P->GetActorLocation() + Forward * 200.0f);
		Log(TEXT("test: Dirt na 80, Stone na 200 ispred igraca"));
	});
	return Delay;
}

#endif
