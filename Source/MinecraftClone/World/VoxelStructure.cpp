#include "VoxelStructure.h"
#include "BlockRegistry.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "VoxelWorld.h"

namespace
{
	/** "svojstvo=vrijednost[,svojstvo=vrijednost]" -> indeks stanja; false ako blok nema to svojstvo ili vrijednost */
	bool ParseBlockState(const FBlockDefinition& Def, const FString& Text, uint16& OutState)
	{
		OutState = 0;
		TArray<FString> Parts;
		Text.ParseIntoArray(Parts, TEXT(","));
		for (const FString& Part : Parts)
		{
			FString Name, Value;
			if (!Part.Split(TEXT("="), &Name, &Value) || Def.GetStatePropertyValue(0, Name).IsEmpty())
			{
				return false;
			}
			OutState = Def.WithStatePropertyValue(OutState, Name, Value);
			if (Def.GetStatePropertyValue(OutState, Name) != Value)
			{
				return false;
			}
		}
		return true;
	}
}

int32 FVoxelStructure::NumBlocks() const
{
	int32 Count = 0;
	for (const TArray<FStructureBlock>& Layer : Layers)
	{
		Count += Layer.Num();
	}
	return Count;
}

FString VoxelStructure::Directory()
{
	return FPaths::ProjectContentDir() / TEXT("Data/Structures");
}

FString VoxelStructure::DescribeBlock(const UBlockRegistry* Registry, EBlockType Type, uint16 State)
{
	FString Text = StaticEnum<EBlockType>()->GetNameStringByValue((int64)Type);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (Def)
	{
		FString Properties;
		for (const FBlockStateProperty& Property : Def->StateProperties)
		{
			Properties += (Properties.IsEmpty() ? TEXT("") : TEXT(",")) + Property.Name + TEXT("=") + Def->GetStatePropertyValue(State, Property.Name);
		}
		if (!Properties.IsEmpty())
		{
			Text += TEXT("[") + Properties + TEXT("]");
		}
	}
	return Text;
}

bool VoxelStructure::Load(const UBlockRegistry* Registry, const FString& Name, FVoxelStructure& Out, FString& OutError)
{
	const FString Path = Directory() / (Name + TEXT(".json"));
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutError = FString::Printf(TEXT("ne mogu ucitati %s"), *Path);
		return false;
	}
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutError = FString::Printf(TEXT("neispravan JSON u %s"), *Path);
		return false;
	}

	Out.DisplayName = Name;
	Root->TryGetStringField(TEXT("name"), Out.DisplayName);

	const TArray<TSharedPtr<FJsonValue>>* Size = nullptr;
	if (!Root->TryGetArrayField(TEXT("size"), Size) || Size->Num() != 3)
	{
		OutError = TEXT("'size' treba tri broja");
		return false;
	}
	Out.Size = FIntVector((int32)(*Size)[0]->AsNumber(), (int32)(*Size)[1]->AsNumber(), (int32)(*Size)[2]->AsNumber());

	const TArray<TSharedPtr<FJsonValue>>* Palette = nullptr;
	if (!Root->TryGetArrayField(TEXT("palette"), Palette) || Palette->Num() == 0)
	{
		OutError = TEXT("nema 'palette'");
		return false;
	}
	TArray<FStructureBlock> PaletteBlocks;
	for (const TSharedPtr<FJsonValue>& Value : *Palette)
	{
		const TSharedPtr<FJsonObject>* Entry = nullptr;
		FString BlockName;
		if (!Value.IsValid() || !Value->TryGetObject(Entry) || !(*Entry)->TryGetStringField(TEXT("block"), BlockName))
		{
			OutError = TEXT("unos palete nema 'block'");
			return false;
		}
		const int64 TypeValue = StaticEnum<EBlockType>()->GetValueByNameString(BlockName);
		const FBlockDefinition* Def = TypeValue != INDEX_NONE ? Registry->GetBlockDefinition((EBlockType)TypeValue) : nullptr;
		if (!Def)
		{
			OutError = FString::Printf(TEXT("nepoznat blok '%s'"), *BlockName);
			return false;
		}
		FStructureBlock Block;
		Block.Type = Def->BlockType;
		FString StateText;
		if ((*Entry)->TryGetStringField(TEXT("state"), StateText) && !ParseBlockState(*Def, StateText, Block.State))
		{
			OutError = FString::Printf(TEXT("blok '%s' nema stanje '%s'"), *BlockName, *StateText);
			return false;
		}
		PaletteBlocks.Add(Block);
	}

	const TArray<TSharedPtr<FJsonValue>>* Layers = nullptr;
	if (!Root->TryGetArrayField(TEXT("layers"), Layers) || Layers->Num() != Out.Size.Z)
	{
		OutError = FString::Printf(TEXT("'layers' treba %d slojeva (visina iz 'size')"), Out.Size.Z);
		return false;
	}
	for (int32 Z = 0; Z < Layers->Num(); Z++)
	{
		TArray<FStructureBlock>& Layer = Out.Layers.AddDefaulted_GetRef();
		for (const TSharedPtr<FJsonValue>& Value : (*Layers)[Z]->AsArray())
		{
			const TArray<TSharedPtr<FJsonValue>>* Cell = nullptr;
			if (!Value.IsValid() || !Value->TryGetArray(Cell) || Cell->Num() != 3)
			{
				OutError = FString::Printf(TEXT("sloj %d: blok treba [x, y, indeks u paleti]"), Z + 1);
				return false;
			}
			const int32 X = (int32)(*Cell)[0]->AsNumber();
			const int32 Y = (int32)(*Cell)[1]->AsNumber();
			const int32 Index = (int32)(*Cell)[2]->AsNumber();
			if (X < 0 || X >= Out.Size.X || Y < 0 || Y >= Out.Size.Y || !PaletteBlocks.IsValidIndex(Index))
			{
				OutError = FString::Printf(TEXT("sloj %d: blok [%d, %d, %d] je izvan gradevine ili palete"), Z + 1, X, Y, Index);
				return false;
			}
			FStructureBlock Block = PaletteBlocks[Index];
			Block.Offset = FIntVector(X, Y, Z);
			Layer.Add(Block);
		}
	}
	return true;
}

int32 VoxelStructure::PlaceLayer(AVoxelWorld* World, const UBlockRegistry* Registry, const FIntVector& Origin,
	const TArray<FStructureBlock>& Layer, TArray<FStructureBlock>& Waiting)
{
	int32 Placed = 0;
	for (int32 Pass = 0; Pass < 2; Pass++)
	{
		for (const FStructureBlock& Block : Layer)
		{
			const FBlockDefinition* Def = Registry->GetBlockDefinition(Block.Type);
			const bool bFullCube = Def && Def->bFullCube;
			if (bFullCube != (Pass == 0))
			{
				continue;
			}
			if (World->PlaceBlockAt(Origin + Block.Offset, Block.Type, Block.State))
			{
				Placed++;
			}
			else
			{
				Waiting.Add(Block);
			}
		}
	}

	// Sve dok se nesto postavlja: novi blok moze biti oslonac sljedecem
	bool bProgress = true;
	while (bProgress)
	{
		bProgress = false;
		for (int32 Index = Waiting.Num() - 1; Index >= 0; Index--)
		{
			if (World->PlaceBlockAt(Origin + Waiting[Index].Offset, Waiting[Index].Type, Waiting[Index].State))
			{
				Waiting.RemoveAt(Index);
				Placed++;
				bProgress = true;
			}
		}
	}
	return Placed;
}
