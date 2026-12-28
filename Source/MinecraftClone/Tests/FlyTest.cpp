// voxel.flytest: let ([FLY] u logu, Docs/PLAN_Flying.md) - dvostruki skok, dizanje, lebdenje, let i sprint-let,
// klizanje nakon pustanja, 20 s sprint-leta uz provjeru streaminga, slijetanje Shiftom i prekid leta u moru.
// Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "FirstPersonCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "MinecraftClone.h"
#include "VoxelWorld.h"

using namespace VoxelGrid;

class FFlyTest : public FVoxelTest
{
public:
	FFlyTest() : FVoxelTest(TEXT("[FLY]"), LogVoxelWorld) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;

private:
	/** Zakazi pritisak tipki igraca u trenutku At */
	void Input(float At, TFunction<void(AFirstPersonCharacter&)> Fn);

	/** Dvostruki Space u trenutku At (pali ili gasi let); drugi pritisak ostaje drzan */
	void DoubleTap(float At);

	// Izmjerene vrijednosti za presudu na kraju testa
	bool bToggledOn = false;
	float UpSpeed = 0.f;
	float HoverVZ = 0.f;
	float FlySpeed = 0.f;
	float SprintSpeed = 0.f;
	float GlideRatio = 0.f;
	int32 StreamSamples = 0;
	int32 StreamMissing = 0;
	int32 MaxUnbuilt = 0;
	float LandedAt = -1.f;
	bool bWaterSwimming = false;
};

static TVoxelTestCommand<FFlyTest> GFlyTestCommand(
	TEXT("voxel.flytest"),
	TEXT("Izmjeri let: dvostruki skok, brzine leta, streaming, slijetanje, more."));

void FFlyTest::Input(float At, TFunction<void(AFirstPersonCharacter&)> Fn)
{
	Schedule(At, [this, Fn = MoveTemp(Fn)]() { if (AFirstPersonCharacter* P = Player.Get()) { Fn(*P); } });
}

void FFlyTest::DoubleTap(float At)
{
	Input(At, [](AFirstPersonCharacter& P) { P.SimulateInput(ESimulatedInput::Jump, true); });
	Input(At + 0.05f, [](AFirstPersonCharacter& P) { P.SimulateInput(ESimulatedInput::Jump, false); });
	Input(At + 0.15f, [](AFirstPersonCharacter& P) { P.SimulateInput(ESimulatedInput::Jump, true); });
}

float FFlyTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	if (!Player.IsValid())
	{
		Warn(TEXT("test: nema igraca"));
		return 0.f;
	}

	// Faze (s): 2 dvostruki skok i dizanje 4 s, 6.15 lebdi, 7 naprijed, 10
	// sprint, 13 pusti (klizanje), 15-35 sprint-let preko chunkova, 35.5 iznad
	// kopna, 37.5 Shift do tla, 57 ponovno let iznad mora, 60.3 Shift u more
	constexpr float EndAt = 65.f;
	DoubleTap(2.0f);
	Schedule(2.25f, [this]()
	{
		if (AFirstPersonCharacter* P = Player.Get())
		{
			bToggledOn = P->IsCreativeFlying();
		}
	});
	Schedule(4.1f, [this]() { if (ACharacter* P = Player.Get()) { UpSpeed = P->GetVelocity().Z; } });
	Input(6.15f, [](AFirstPersonCharacter& P) { P.SimulateInput(ESimulatedInput::Jump, false); });
	Schedule(6.65f, [this]() { if (ACharacter* P = Player.Get()) { HoverVZ = P->GetVelocity().Z; } });
	Input(7.0f, [](AFirstPersonCharacter& P) { P.SimulateInput(ESimulatedInput::MoveForward, true); });
	Schedule(10.0f, [this]() { if (ACharacter* P = Player.Get()) { FlySpeed = P->GetVelocity().Size2D(); } });
	Input(10.01f, [](AFirstPersonCharacter& P) { P.SimulateInput(ESimulatedInput::Sprint, true); });
	Schedule(13.0f, [this]() { if (ACharacter* P = Player.Get()) { SprintSpeed = P->GetVelocity().Size2D(); } });
	Input(13.01f, [](AFirstPersonCharacter& P) { P.SimulateInput(ESimulatedInput::Sprint, false); P.SimulateInput(ESimulatedInput::MoveForward, false); });
	// Vanilla 0.91^(20*0.53 s) = 0.37 brzine
	Schedule(13.54f, [this]()
	{
		if (ACharacter* P = Player.Get())
		{
			GlideRatio = SprintSpeed > 0.f ? P->GetVelocity().Size2D() / SprintSpeed : 0.f;
		}
	});

	// Streaming: chunk ispod igraca mora imati vizuale, a nedovrseni chunkovi
	// u VisualRadius pokazuju koliko generacija kasni za letom
	Input(15.0f, [](AFirstPersonCharacter& P) { P.SimulateInput(ESimulatedInput::MoveForward, true); P.SimulateInput(ESimulatedInput::Sprint, true); });
	for (int32 S = 1; S <= 20; ++S)
	{
		Schedule(15.0f + S, [this, World, S]()
		{
			ACharacter* P = Player.Get();
			if (!P)
			{
				return;
			}
			const int32 VisualRadius = World->VisualRadius;
			const FIntPoint Center = GridToChunk(World->WorldToGrid(P->GetActorLocation()));
			const FVoxelChunk* Under = World->FindChunk(Center);
			const bool bUnderBuilt = Under && Under->bVisualsBuilt;
			int32 Unbuilt = 0;
			for (int32 DY = -VisualRadius; DY <= VisualRadius; ++DY)
			{
				for (int32 DX = -VisualRadius; DX <= VisualRadius; ++DX)
				{
					const FVoxelChunk* C = World->FindChunk(Center + FIntPoint(DX, DY));
					Unbuilt += (C && C->bVisualsBuilt) ? 0 : 1;
				}
			}
			StreamSamples++;
			StreamMissing += bUnderBuilt ? 0 : 1;
			MaxUnbuilt = FMath::Max(MaxUnbuilt, Unbuilt);
			Log(FString::Printf(TEXT("stream t=%2d s chunk (%d,%d) ispod: %s, nedovrseno u radijusu %d: %d od %d, vXY=%.0f Z=%.0f"),
				S, Center.X, Center.Y, bUnderBuilt ? TEXT("gotov") : TEXT("NEMA"), VisualRadius, Unbuilt,
				FMath::Square(2 * VisualRadius + 1), P->GetVelocity().Size2D(), P->GetActorLocation().Z));
		});
	}
	Input(35.0f, [](AFirstPersonCharacter& P) { P.SimulateInput(ESimulatedInput::Sprint, false); P.SimulateInput(ESimulatedInput::MoveForward, false); });

	// Slijetanje: iznad najblizeg kopna 20 blokova, pa Shift do dodira tla
	Schedule(35.5f, [this, World]()
	{
		ACharacter* P = Player.Get();
		FIntPoint Land;
		const FIntVector Grid = P ? World->WorldToGrid(P->GetActorLocation()) : FIntVector::ZeroValue;
		if (P && World->FindNearestLandColumn(FIntPoint(Grid.X, Grid.Y), Land))
		{
			P->SetActorLocation(World->GridToWorld(Land.X, Land.Y, World->GetTerrainHeightAt(Land.X, Land.Y) + 20) + FVector(50.f, 50.f, 0.f),
				false, nullptr, ETeleportType::TeleportPhysics);
			P->GetCharacterMovement()->Velocity = FVector::ZeroVector;
			Log(FString::Printf(TEXT("iznad kopna (%d,%d), teren Z=%d"), Land.X, Land.Y, World->GetTerrainHeightAt(Land.X, Land.Y)));
		}
	});
	Input(37.5f, [](AFirstPersonCharacter& P) { P.SimulateInput(ESimulatedInput::Descend, true); });
	for (float T = 37.75f; T <= 56.5f; T += 0.25f)
	{
		Schedule(T, [this, T]()
		{
			AFirstPersonCharacter* P = Player.Get();
			if (P && LandedAt < 0.f && !P->IsCreativeFlying() && P->GetCharacterMovement()->IsMovingOnGround())
			{
				LandedAt = T - 37.5f;
				Log(FString::Printf(TEXT("sletio nakon %.2f s Shifta, Z=%.0f"), LandedAt, P->GetActorLocation().Z));
			}
		});
	}
	Input(56.5f, [](AFirstPersonCharacter& P) { P.SimulateInput(ESimulatedInput::Descend, false); });

	// More: let pa Shift u vodu - UE prebaci u plivanje, let se gasi
	DoubleTap(57.0f);
	Schedule(57.3f, [this, World]()
	{
		AFirstPersonCharacter* P = Player.Get();
		if (!P)
		{
			return;
		}
		P->SimulateInput(ESimulatedInput::Jump, false);
		FIntPoint Sea;
		const FIntVector Grid = World->WorldToGrid(P->GetActorLocation());
		if (World->FindNearestSeaColumn(FIntPoint(Grid.X, Grid.Y), 4, Sea))
		{
			P->SetActorLocation(World->GridToWorld(Sea.X, Sea.Y, World->SeaLevel + 3) + FVector(50.f, 50.f, 0.f),
				false, nullptr, ETeleportType::TeleportPhysics);
			P->GetCharacterMovement()->Velocity = FVector::ZeroVector;
			Log(FString::Printf(TEXT("iznad mora (%d,%d), let=%s"), Sea.X, Sea.Y, P->IsCreativeFlying() ? TEXT("da") : TEXT("NE")));
		}
	});
	Input(60.3f, [](AFirstPersonCharacter& P) { P.SimulateInput(ESimulatedInput::Descend, true); });
	Schedule(64.3f, [this]()
	{
		if (AFirstPersonCharacter* P = Player.Get())
		{
			bWaterSwimming = P->GetCharacterMovement()->IsSwimming() && !P->IsCreativeFlying();
			P->SimulateInput(ESimulatedInput::Descend, false);
		}
	});

	for (float T = 2.0f; T < EndAt; T += 0.25f)
	{
		if (T > 15.0f && T < 35.0f)
		{
			continue;  // streaming faza ima vlastite linije
		}
		Schedule(T + 0.01f, [this, T]()
		{
			AFirstPersonCharacter* P = Player.Get();
			if (!P)
			{
				return;
			}
			const UCharacterMovementComponent* M = P->GetCharacterMovement();
			Log(FString::Printf(TEXT("t=%5.2f mod=%-9s let=%-2s vXY=%6.0f vZ=%6.0f Z=%6.0f"),
				T, *StaticEnum<EMovementMode>()->GetNameStringByValue(M->MovementMode).RightChop(5),
				P->IsCreativeFlying() ? TEXT("da") : TEXT("ne"), M->Velocity.Size2D(), M->Velocity.Z, P->GetActorLocation().Z));
		});
	}

	Schedule(EndAt, [this]()
	{
		auto Near = [](float Value, float Expected) { return FMath::Abs(Value - Expected) <= Expected * 0.05f; };
		const bool bOk = bToggledOn && Near(UpSpeed, 750.f) && FMath::Abs(HoverVZ) < 20.f
			&& Near(FlySpeed, 1088.9f) && Near(SprintSpeed, 2177.8f)
			&& GlideRatio > 0.32f && GlideRatio < 0.42f
			&& StreamMissing == 0 && LandedAt >= 0.f && bWaterSwimming;
		const FString Landed = LandedAt >= 0.f ? FString::Printf(TEXT("%.2f s"), LandedAt) : FString(TEXT("NE"));
		Log(FString::Printf(TEXT("test GOTOVO: dvostruki skok=%s, dizanje=%.0f (750), lebdenje vZ=%.0f, let=%.0f (1089), sprint=%.0f (2178), klizanje 0.53 s=%.2f (0.37), chunk ispod bez vizuala %d od %d (najvise nedovrsenih %d), slijetanje=%s, more=%s -> %s"),
			bToggledOn ? TEXT("da") : TEXT("NE"), UpSpeed, HoverVZ, FlySpeed, SprintSpeed, GlideRatio,
			StreamMissing, StreamSamples, MaxUnbuilt, *Landed,
			bWaterSwimming ? TEXT("pliva, let ugasen") : TEXT("NE"), bOk ? TEXT("OK") : TEXT("FAIL")));
	});
	return EndAt;
}

#endif
