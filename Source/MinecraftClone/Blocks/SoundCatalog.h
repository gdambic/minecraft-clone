#pragma once

#include "CoreMinimal.h"
#include "BlockType.h"
#include "BlockSoundTypes.h"
#include "SoundCatalog.generated.h"

class USoundBase;
class USoundAttenuation;
struct FBlockDefinition;

/**
 * Katalog zvukova: sampleovi po sound grupi bloka (BlockSounds.json), Minecraftovi zvucni dogadaji
 * (Generated/SoundEvents.json) i dogadaji desnog klika po bloku (Generated/BlockUseSounds.json).
 * Sami zvukovi ucitavaju se kad prvi put zatrebaju i pamte se, i neuspjeh.
 */
USTRUCT()
struct MINECRAFTCLONE_API FSoundCatalog
{
	GENERATED_BODY()

	friend class UBlockRegistry;

	/** Grupa bloka nakon fallbacka: grupa koje nema (ili blok bez grupe) zvuci kao Stone */
	EBlockSoundGroup GetBlockSoundGroup(const FBlockDefinition* Def) const;

	/** Nasumicni sample dogadaja na bloku; GroupOverride = grupa stanja (razbijena ukrasna posuda) */
	USoundBase* GetRandomBlockSound(EBlockType Type, const FBlockDefinition* Def, EBlockSoundEvent Event, EBlockSoundGroup GroupOverride);

	/** Zvuk desnog klika bloka (vrata, poklopac, gumb, poluga) s glasnocom i visinom iz sounds.json */
	USoundBase* GetUseSound(EBlockType Type, bool bOn, float& OutVolume, float& OutPitch);

	/** Nasumican sample Minecraftovog zvucnog dogadaja, npr. item.dye.use */
	USoundBase* GetEventSound(FName Event, float& OutVolume, float& OutPitch);

	/** Prostorni pad zvukova blokova; nullptr ako asset ne postoji */
	USoundAttenuation* GetBlockSoundAttenuation();

	int32 GetGroupCount() const { return BlockSoundSets.Num(); }

private:
	USoundBase* LoadCached(const FSoftObjectPath& Path);

	struct FSoundEventSample
	{
		FSoftObjectPath Asset;
		float Volume = 1.f;
		float Pitch = 1.f;
	};

	UPROPERTY()
	TMap<EBlockSoundGroup, FBlockSoundSet> BlockSoundSets;

	/** Sampleovi po Minecraftovom zvucnom dogadaju */
	TMap<FName, TArray<FSoundEventSample>> SoundEvents;

	/** Dogadaj ukljucivanja i iskljucivanja po vrsti bloka */
	TMap<EBlockType, TPair<FName, FName>> UseSounds;

	/** Ucitani zvukovi po putanji (upisani nullptr pamti i neuspjeh) */
	UPROPERTY()
	TMap<FName, TObjectPtr<USoundBase>> LoadedSounds;

	UPROPERTY()
	TObjectPtr<USoundAttenuation> BlockSoundAttenuation;
	bool bBlockSoundAttenuationLoaded = false;

	/** Blokovi za koje je fallback sound grupe vec prijavljen (log jednom) */
	TSet<EBlockType> ReportedSoundFallbacks;
};
