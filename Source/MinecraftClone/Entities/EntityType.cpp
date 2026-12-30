#include "EntityType.h"
#include "CreatureBase.h"
#include "MinecraftClone.h"

TSubclassOf<ACreatureBase> FEntityTypeCatalog::GetCreatureClass(FName Id) const
{
	const FEntityTypeDefinition* Type = Find(Id);
	if (!Type || Type->Class.IsNull())
	{
		return nullptr;
	}
	UClass* Class = Type->Class.LoadSynchronous();
	if (!Class)
	{
		UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: klasa stvorenja %s ne postoji na %s"), *Id.ToString(), *Type->Class.ToString());
	}
	return Class;
}
