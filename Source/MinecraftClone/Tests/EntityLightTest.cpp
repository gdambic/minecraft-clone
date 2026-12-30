// voxel.entitylighttest: svjetlo baklje na stvorenjima, dropovima i igracu ([ENTITYLIGHT] u logu, Docs/PLAN_Torches.md) -
// uz baklju materijal nosi svjetlinu celije, bez nje nulu. Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockLightReceiverComponent.h"
#include "Components/MeshComponent.h"
#include "FirstPersonCharacter.h"
#include "ItemDrop.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "MinecraftClone.h"
#include "MobBase.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"
#include "Zombie.h"

using namespace VoxelGrid;

class FEntityLightTest : public FVoxelTest
{
public:
	FEntityLightTest() : FVoxelTest(TEXT("[ENTITYLIGHT]"), LogVoxelWorld) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FEntityLightTest> GEntityLightTestCommand(
	TEXT("voxel.entitylighttest"),
	TEXT("Provjeri da stvorenja, dropovi i igrac dobivaju svjetlinu mjesta na kojem su."));

float FEntityLightTest::Run(const TArray<FString>& Args)
{
	/**
	 * Razina svjetla -> svjetlina, kao Minecraftov lightmap.fsh: get_brightness
	 * (level / (4 - 3 * level)) puta BlockFactor 1.5 iz LightTexture
	 */
	const auto LightLevelToBrightness = [](int32 Level)
	{
		const float Normalized = FMath::Clamp(Level, 0, 15) / 15.f;
		return 1.5f * Normalized / (4.f - 3.f * Normalized);
	};

	AVoxelWorld* World = VoxelWorld.Get();
	AFirstPersonCharacter* Character = Player.Get();
	if (!Character)
	{
		Warn(TEXT("test: nema igraca"));
		return 0.f;
	}

	// Poligon visoko nad igracem: kamen i na njemu baklja
	const FIntVector PlayerGrid = World->WorldToGridPublic(Character->GetActorLocation());
	const FIntVector Stone(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 12));
	const FIntVector Torch = Stone + FIntVector(0, 0, 1);
	World->PlaceBlockAt(Stone, EBlockType::Stone);
	const bool bTorch = World->PlaceItemAt(Torch, EItemType::Torch, FIntVector(0, 0, 1), FVector(0.f, 0.f, -1.f));
	Check(bTorch && World->GetBlockLightAt(Torch) == 14, FString::Printf(TEXT("poligon: baklja na (%d,%d,%d), svjetlo %d (14)"), Torch.X, Torch.Y, Torch.Z, World->GetBlockLightAt(Torch)));

	// Stvorenja i dropovi uz baklju: svaki u svojoj celiji, na razlicitoj udaljenosti
	struct FSubject
	{
		FString Name;
		AActor* Actor = nullptr;
	};
	TArray<FSubject> Subjects;
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const auto LocationOf = [World, Torch](int32 DX, int32 DY) { return World->GridToWorld(Torch.X + DX, Torch.Y + DY, Torch.Z); };

	Subjects.Add({ TEXT("drop Coal (slicica)"), AItemDrop::SpawnItemDrop(World, EItemType::Coal, LocationOf(1, 0)) });
	Subjects.Add({ TEXT("drop Dirt (blok)"), AItemDrop::SpawnItemDrop(World, EItemType::Dirt, LocationOf(-2, 0)) });
	if (const TSubclassOf<ACreatureBase> ZombieClass = World->GetCreatureClass(TEXT("zombie")))
	{
		Subjects.Add({ TEXT("zombi"), World->GetWorld()->SpawnActor<AZombie>(ZombieClass, LocationOf(0, 3), FRotator::ZeroRotator, SpawnParams) });
	}
	for (const FMobSpawnEntry& Entry : World->MobSpawns)
	{
		if (Entry.MobClass)
		{
			Subjects.Add({ Entry.MobClass->GetName(), World->GetWorld()->SpawnActor<AMobBase>(Entry.MobClass, LocationOf(0, -4), FRotator::ZeroRotator, SpawnParams) });
		}
	}

	const auto ReadMaterialLight = [](const AActor* Actor)
	{
		// Najveca vrijednost parametra svjetla u materijalima actora (-1 = nijedan ga nema)
		float Value = -1.f;
		TInlineComponentArray<UMeshComponent*> Meshes(Actor);
		for (const UMeshComponent* Mesh : Meshes)
		{
			for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); Slot++)
			{
				FLinearColor Light;
				const UMaterialInterface* Material = Mesh->GetMaterial(Slot);
				if (Material && Material->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("LightFallbackPos")), Light))
				{
					Value = FMath::Max(Value, Light.R);
				}
			}
		}
		return Value;
	};

	for (int32 Pass = 0; Pass < 2; Pass++)
	{
		// Prvi prolaz uz baklju, drugi nakon sto je baklja uklonjena
		if (Pass == 1)
		{
			World->DestroyBlockAt(Torch, /*bDropItems=*/false);
		}
		for (const FSubject& Subject : Subjects)
		{
			UBlockLightReceiverComponent* Receiver = Subject.Actor ? Subject.Actor->FindComponentByClass<UBlockLightReceiverComponent>() : nullptr;
			if (!Receiver)
			{
				Check(false, FString::Printf(TEXT("%s: %s"), *Subject.Name, Subject.Actor ? TEXT("nema komponentu svjetla") : TEXT("nije stvoren")));
				continue;
			}
			Receiver->UpdateNow();

			// Ocekivana svjetlina: razina celije u kojoj su oci pawna, odnosno srediste dropa
			const APawn* Pawn = Cast<APawn>(Subject.Actor);
			const FVector Probe = Pawn ? Pawn->GetPawnViewLocation() : Subject.Actor->GetActorLocation();
			const FVector Rel = (Probe - World->GetActorLocation()) / VoxelConstants::BlockSize;
			const int32 Level = World->GetBlockLightAt(FIntVector(FMath::RoundToInt(Rel.X), FMath::RoundToInt(Rel.Y), FMath::RoundToInt(Rel.Z)));
			const float Expected = LightLevelToBrightness(Level);
			const float InMaterial = ReadMaterialLight(Subject.Actor);
			const bool bLevelOk = Pass == 0 ? Level >= 9 : Level == 0;
			Check(bLevelOk && FMath::IsNearlyEqual(Receiver->GetBrightness(), Expected, 0.001f) && FMath::IsNearlyEqual(InMaterial, Expected, 0.001f)
				&& Receiver->GetLitMaterialCount() > 0,
				FString::Printf(TEXT("%s %s: razina mjesta %d, svjetlina %.3f, u materijalu %.3f (ocekivano %.3f), materijala sa svjetlom %d, bez %d"),
					*Subject.Name, Pass == 0 ? TEXT("uz baklju") : TEXT("bez baklje"), Level, Receiver->GetBrightness(), InMaterial, Expected,
					Receiver->GetLitMaterialCount(), Receiver->GetUnlitMaterialCount()));
		}
	}

	// Igrac: ruka i ono sto drzi moraju imati materijal koji prima svjetlo
	if (UBlockLightReceiverComponent* Receiver = Character->FindComponentByClass<UBlockLightReceiverComponent>())
	{
		Receiver->UpdateNow();

		// Popis materijala po meshu, da se vidi sto na igracu ne prima svjetlo
		TInlineComponentArray<UMeshComponent*> PlayerMeshes(Character);
		for (const UMeshComponent* Mesh : PlayerMeshes)
		{
			for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); Slot++)
			{
				FLinearColor Light;
				UMaterialInterface* Material = Mesh->GetMaterial(Slot);
				const bool bLit = Material && Material->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("LightFallbackPos")), Light);
				Log(FString::Printf(TEXT("igrac: %s [%d] %s, %s, %s"), *Mesh->GetName(), Slot,
					Material ? *Material->GetBaseMaterial()->GetName() : TEXT("bez materijala"),
					Mesh->IsVisible() ? TEXT("vidljiv") : TEXT("skriven"), bLit ? TEXT("prima svjetlo") : TEXT("NE prima svjetlo")));
			}
		}
		Check(Receiver->GetLitMaterialCount() > 0,
			FString::Printf(TEXT("igrac: materijala sa svjetlom %d, bez %d, svjetlina %.3f"),
				Receiver->GetLitMaterialCount(), Receiver->GetUnlitMaterialCount(), Receiver->GetBrightness()));
	}
	else
	{
		Check(false, TEXT("igrac: nema komponentu svjetla"));
	}

	for (const FSubject& Subject : Subjects)
	{
		if (Subject.Actor)
		{
			Subject.Actor->Destroy();
		}
	}
	World->DestroyBlockAt(Stone, /*bDropItems=*/false);

	Finish();
	return 1.0f;
}

#endif
