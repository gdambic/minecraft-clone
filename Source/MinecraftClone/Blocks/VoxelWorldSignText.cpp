// Tekst na znaku (Docs/PLAN_AllBlocks.md, dio 4f2): sadrzaj znaka, desni klik (boja, prozor za
// upis) i mesh teksta u svijetu; test je u Tests/SignTextTest.cpp. Pravila su prepisana iz bytecodea SignBlock,
// SignBlockEntity, DyeItem i AbstractSignRenderer. Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "VoxelChunkRenderer.h"
#include "MinecraftCloneSettings.h"
#include "BlockModel.h"
#include "BlockRegistry.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "MinecraftFont.h"
#include "SignTextActor.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

FSignBlockEntity* AVoxelWorld::GetSignData(const FIntVector& Pos, bool bCreate)
{
	return CastBlockEntity<FSignBlockEntity>(GetBlockEntity(Pos, bCreate));
}

bool AVoxelWorld::IsFacingFrontText(const FIntVector& Pos, const FVector& PlayerLocation)
{
	// SignBlockEntity.isFacingFrontText: kut od sredista znaka do igraca (atan2(dz, dx) - 90) je
	// najvise 90 stupnjeva od zakreta znaka. Srediste je getSignHitboxCenterPosition: za zidni
	// znak srediste obrisa, za ostale sredina celije. Minecraftove osi x i z su nase X i Y.
	const EBlockType Type = GetBlockTypeAt(Pos);
	const uint16 State = GetBlockStateAt(Pos);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return true;
	}
	FVector Center = GridToWorld(Pos.X, Pos.Y, Pos.Z);
	if (Def->Behavior == EBlockBehavior::WallSign)
	{
		Center += GetBlockOutlineBox(Type, State).GetCenter();
	}
	const double DX = PlayerLocation.X - Center.X;
	const double DZ = PlayerLocation.Y - Center.Y;
	const float Toward = (float)FMath::RadiansToDegrees(FMath::Atan2(DZ, DX)) - 90.f;
	// Mth.degreesDifferenceAbs: |wrapDegrees(b - a)|
	return FMath::Abs(FMath::UnwindDegrees(Toward - Def->GetStateBakedYaw(State))) <= 90.f;
}

ESignUse AVoxelWorld::UseSignAt(const FIntVector& Pos, EItemType Item, const FVector& PlayerLocation, bool& bOutFront)
{
	FSignBlockEntity* Sign = GetSignData(Pos);
	if (!Sign)
	{
		return ESignUse::Pass;
	}
	bOutFront = IsFacingFrontText(Pos, PlayerLocation);

	// SignBlock.useItemOn: predmet koji djeluje na znak (SignApplicator; boja je DyeItem). Boja se
	// primi samo na stranu s tekstom i samo ako je drukcija (SignText.setColor vraca isti tekst,
	// pa updateText ne javlja promjenu). Inace TRY_WITH_EMPTY_HAND: klik ide dalje kao bez predmeta.
	const FItemDefinition* ItemDef = Registry && Item != EItemType::None ? Registry->GetItemDefinition(Item) : nullptr;
	if (ItemDef && ItemDef->SignTextColor >= 0 && !Sign->bWaxed)
	{
		FSignText& Text = Sign->GetText(bOutFront);
		if (Text.HasMessage() && Text.Color != (uint32)ItemDef->SignTextColor)
		{
			Text.Color = (uint32)ItemDef->SignTextColor;
			Sign->SetChanged(*this, Pos);
			// DyeItem.tryApplyToSign: SoundEvents.DYE_USE, glasnoca i visina 1
			float Volume = 1.f;
			float Pitch = 1.f;
			if (USoundBase* Sound = Registry->GetEventSound(TEXT("item.dye.use"), Volume, Pitch))
			{
				UGameplayStatics::PlaySoundAtLocation(this, Sound, GridToWorld(Pos.X, Pos.Y, Pos.Z), Volume, Pitch);
			}
			return ESignUse::Applied;
		}
	}

	// SignBlock.useWithoutItem: znak s voskom se ne mijenja (Minecraft svira zvuk neuspjeha, kojeg
	// igra jos nema), inace se otvara prozor za upis strane okrenute igracu
	return Sign->bWaxed ? ESignUse::Pass : ESignUse::OpenEditor;
}

bool AVoxelWorld::SetSignText(const FIntVector& Pos, bool bFront, const TArray<FString>& Lines)
{
	FSignBlockEntity* Sign = GetSignData(Pos);
	if (!Sign || Sign->bWaxed)
	{
		return false;
	}
	FSignText& Text = Sign->GetText(bFront);
	for (int32 Line = 0; Line < FSignText::NumLines; Line++)
	{
		Text.Lines[Line] = Lines.IsValidIndex(Line) ? Lines[Line] : FString();
	}
	Sign->SetChanged(*this, Pos);
	return true;
}

