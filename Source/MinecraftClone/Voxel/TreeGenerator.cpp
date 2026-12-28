#include "TreeGenerator.h"
#include "VoxelWorld.h"
#include "Block.h"
#include "MinecraftClone.h"

void FTreeGenerator::GenerateTree(AVoxelWorld* World, FIntVector BasePosition, ETreeType TreeType)
{
	if (!World)
	{
		return;
	}

	switch (TreeType)
	{
	case ETreeType::Oak:
		GenerateOakTree(World, BasePosition);
		break;
	case ETreeType::Birch:
		GenerateBirchTree(World, BasePosition);
		break;
	}
}

void FTreeGenerator::GenerateOakTree(AVoxelWorld* World, FIntVector BasePosition)
{
	// Oak: 4-6 blokova deblo
	int32 TrunkHeight = FMath::RandRange(4, 6);

	// Provjeri može li se postaviti
	if (!CanPlaceTreeAt(World, BasePosition, TrunkHeight))
	{
		return;
	}

	// Generiraj deblo
	for (int32 Z = 0; Z < TrunkHeight; Z++)
	{
		FIntVector LogPos = BasePosition + FIntVector(0, 0, Z);
		const bool bPlaced = World->PlaceBlockAt(LogPos, EBlockType::OakLog);
		if (!bPlaced)
		{
			UE_LOG(LogVoxelGen, Warning, TEXT("TreeGenerator: Failed to place OakLog at (%d, %d, %d)"),
				LogPos.X, LogPos.Y, LogPos.Z);
		}
	}

	// Generiraj krošnju
	// Donja 2 sloja krošnje (5x5 bez kutova)
	FIntVector CanopyCenter = BasePosition + FIntVector(0, 0, TrunkHeight - 2);
	GenerateCanopy(World, CanopyCenter, EBlockType::OakLeaves, 2);
	GenerateCanopy(World, CanopyCenter + FIntVector(0, 0, 1), EBlockType::OakLeaves, 2);

	// Gornja 2 sloja (manji radius)
	GenerateCanopy(World, CanopyCenter + FIntVector(0, 0, 2), EBlockType::OakLeaves, 1);
	GenerateCanopy(World, CanopyCenter + FIntVector(0, 0, 3), EBlockType::OakLeaves, 1);
}

void FTreeGenerator::GenerateBirchTree(AVoxelWorld* World, FIntVector BasePosition)
{
	// Birch: 5-7 blokova deblo
	int32 TrunkHeight = FMath::RandRange(5, 7);

	if (!CanPlaceTreeAt(World, BasePosition, TrunkHeight))
	{
		return;
	}

	// Generiraj deblo
	for (int32 Z = 0; Z < TrunkHeight; Z++)
	{
		FIntVector LogPos = BasePosition + FIntVector(0, 0, Z);
		World->PlaceBlockAt(LogPos, EBlockType::BirchLog);
	}

	// Generiraj krošnju (slično kao oak)
	FIntVector CanopyCenter = BasePosition + FIntVector(0, 0, TrunkHeight - 2);
	GenerateCanopy(World, CanopyCenter, EBlockType::BirchLeaves, 2);
	GenerateCanopy(World, CanopyCenter + FIntVector(0, 0, 1), EBlockType::BirchLeaves, 2);
	GenerateCanopy(World, CanopyCenter + FIntVector(0, 0, 2), EBlockType::BirchLeaves, 1);
	GenerateCanopy(World, CanopyCenter + FIntVector(0, 0, 3), EBlockType::BirchLeaves, 1);
}

void FTreeGenerator::GenerateCanopy(AVoxelWorld* World, FIntVector CenterPosition, EBlockType LeafType, int32 Radius)
{
	for (int32 X = -Radius; X <= Radius; X++)
	{
		for (int32 Y = -Radius; Y <= Radius; Y++)
		{
			// Preskoči kutove za 5x5 krošnju (kad je Radius=2)
			if (Radius == 2 && FMath::Abs(X) == 2 && FMath::Abs(Y) == 2)
			{
				continue;
			}

			FIntVector LeafPos = CenterPosition + FIntVector(X, Y, 0);

			// Ne prepiši postojeće logove (provjera u podacima)
			if (World->GetBlockTypeAt(LeafPos) != EBlockType::Air)
			{
				continue;
			}

			World->PlaceBlockAt(LeafPos, LeafType);
		}
	}
}

bool FTreeGenerator::CanPlaceTreeAt(AVoxelWorld* World, FIntVector Position, int32 TrunkHeight)
{
	if (!World)
	{
		return false;
	}

	// Provjeri ima li tla ispod (u podacima - radi i za zakopane blokove)
	if (World->GetBlockTypeAt(Position - FIntVector(0, 0, 1)) == EBlockType::Air)
	{
		return false;
	}

	// Prostor iznad površine nije spawnan kao blok, pa je to OK
	// Ne trebamo provjeravati je li prostor slobodan jer iznad površine nema blokova

	return true;
}
