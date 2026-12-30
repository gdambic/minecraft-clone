#include "SoundCatalog.h"
#include "MinecraftCloneSettings.h"
#include "BlockDefinition.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "MinecraftClone.h"

EBlockSoundGroup FSoundCatalog::GetBlockSoundGroup(const FBlockDefinition* Def) const
{
	const EBlockSoundGroup Group = Def ? Def->SoundGroup : EBlockSoundGroup::None;

	// Blok bez grupe (ili s grupom koje nema u JSON-u) zvuci kao kamen -
	// radije kriv zvuk nego tisina, ista logika kao sivi fallback blok.
	return BlockSoundSets.Contains(Group) ? Group : EBlockSoundGroup::Stone;
}

USoundBase* FSoundCatalog::GetRandomBlockSound(EBlockType Type, const FBlockDefinition* Def, EBlockSoundEvent Event, EBlockSoundGroup GroupOverride)
{
	// Zvuk po stanju (razbijena ukrasna posuda): grupa stanja umjesto grupe bloka
	const EBlockSoundGroup Group = GroupOverride != EBlockSoundGroup::None && BlockSoundSets.Contains(GroupOverride)
		? GroupOverride : GetBlockSoundGroup(Def);

	if ((!Def || (Def->SoundGroup != Group && Group != GroupOverride)) && !ReportedSoundFallbacks.Contains(Type))
	{
		ReportedSoundFallbacks.Add(Type);
		UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: blok '%s' nema sound grupu - koristim Stone"),
			*StaticEnum<EBlockType>()->GetNameStringByValue((int64)Type));
	}

	const FBlockSoundSet* Set = BlockSoundSets.Find(Group);
	if (!Set)
	{
		return nullptr;
	}

	const TArray<FSoftObjectPath>& Paths = Set->GetSounds(Event);
	if (Paths.Num() == 0)
	{
		return nullptr;
	}
	return LoadCached(Paths[FMath::RandRange(0, Paths.Num() - 1)]);
}

USoundBase* FSoundCatalog::GetUseSound(EBlockType Type, bool bOn, float& OutVolume, float& OutPitch)
{
	const TPair<FName, FName>* Events = UseSounds.Find(Type);
	return Events ? GetEventSound(bOn ? Events->Key : Events->Value, OutVolume, OutPitch) : nullptr;
}

USoundBase* FSoundCatalog::GetEventSound(FName Event, float& OutVolume, float& OutPitch)
{
	const TArray<FSoundEventSample>* Samples = SoundEvents.Find(Event);
	if (!Samples || Samples->Num() == 0)
	{
		return nullptr;
	}
	const FSoundEventSample& Sample = (*Samples)[FMath::RandRange(0, Samples->Num() - 1)];
	OutVolume = Sample.Volume;
	OutPitch = Sample.Pitch;
	return LoadCached(Sample.Asset);
}

USoundAttenuation* FSoundCatalog::GetBlockSoundAttenuation()
{
	if (!bBlockSoundAttenuationLoaded)
	{
		bBlockSoundAttenuationLoaded = true;
		const TSoftObjectPtr<USoundAttenuation>& Asset = GetDefault<UMinecraftCloneSettings>()->BlockSoundAttenuation;
		BlockSoundAttenuation = Asset.LoadSynchronous();
		if (!BlockSoundAttenuation)
		{
			UE_LOG(LogVoxelData, Warning, TEXT("BlockRegistry: nema %s - zvukovi blokova bit ce bez prostornog pada"), *Asset.ToString());
		}
	}
	return BlockSoundAttenuation;
}

USoundBase* FSoundCatalog::LoadCached(const FSoftObjectPath& Path)
{
	const FName CacheKey(*Path.ToString());
	if (const TObjectPtr<USoundBase>* Cached = LoadedSounds.Find(CacheKey))
	{
		return *Cached;
	}
	USoundBase* Sound = Cast<USoundBase>(Path.TryLoad());
	if (!Sound)
	{
		UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: zvuk ne postoji na %s"), *Path.ToString());
	}
	LoadedSounds.Add(CacheKey, Sound);
	return Sound;
}
