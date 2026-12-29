#include "BlockStateCache.h"
#include "BlockBehavior.h"

namespace
{
	/** Ponasanje vrste bez definicije (zrak, tablice prije registryja): osnova bez ikakvih pravila */
	const FBlockBehavior& GetDefaultBehavior()
	{
		static const TSharedRef<FBlockBehavior> Default = FBlockBehavior::Create(EBlockBehavior::None, nullptr);
		return *Default;
	}
}

FBlockStateCache::FBlockStateCache()
{
	for (int32 Type = 0; Type < VoxelGrid::MaxBlockTypes; Type++)
	{
		bFullCube[Type] = Type != (int32)EBlockType::Air;
		bBlocksLight[Type] = Type != (int32)EBlockType::Air;
		Emission[Type] = 0;
		bStateTransform[Type] = false;
		Behavior[Type] = EBlockBehavior::None;
		Behaviors[Type] = &GetDefaultBehavior();
		bRandomTicks[Type] = false;
	}
}

void FBlockStateCache::Build(const TMap<EBlockType, FBlockDefinition>& Definitions)
{
	for (const TPair<EBlockType, FBlockDefinition>& Pair : Definitions)
	{
		const FBlockDefinition& Def = Pair.Value;
		const uint16 TypeIndex = (uint16)Def.BlockType;
		checkf(TypeIndex < VoxelGrid::MaxBlockTypes, TEXT("EBlockType %d ne stane u tablice po vrsti (MaxBlockTypes)"), (int32)TypeIndex);
		bFullCube[TypeIndex] = Def.bFullCube;
		bBlocksLight[TypeIndex] = Def.bBlocksLight;
		Emission[TypeIndex] = (uint8)FMath::Clamp(Def.LightLevel, 0, 15);
		// Stanje zakrece model ili je model pomaknut po polozaju (biljke, OffsetType)
		bStateTransform[TypeIndex] = Def.StateYaw.Num() > 0 || Def.OffsetType != 0;
		StateEmission[TypeIndex] = Def.StateLightLevel;
		StateVariant[TypeIndex] = Def.StateVariant;
		StateRotation[TypeIndex].Reset();
		for (const FTransform& StateTransform : Def.StateTransform)
		{
			StateRotation[TypeIndex].Add(StateTransform.GetRotation());
		}
		StateModel[TypeIndex] = Def.StateModel;
		Behavior[TypeIndex] = Def.Behavior;
		Behaviors[TypeIndex] = &Def.GetBehavior();
		bRandomTicks[TypeIndex] = Def.bRandomTicks;
		bAnyRandomTicks |= Def.bRandomTicks;
	}
}

const FBlockStateCache& FBlockStateCache::GetDefault()
{
	static const TUniquePtr<FBlockStateCache> Default = MakeUnique<FBlockStateCache>();
	return *Default;
}
