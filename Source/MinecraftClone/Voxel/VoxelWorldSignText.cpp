// Tekst na znaku (Docs/PLAN_AllBlocks.md, dio 4f2): sadrzaj znaka, desni klik (boja, prozor za
// upis) i mesh teksta u svijetu; test je u Tests/SignTextTest.cpp. Pravila su prepisana iz bytecodea SignBlock,
// SignBlockEntity, DyeItem i AbstractSignRenderer. Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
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

namespace
{
	const TCHAR* GSignTextMaterialPath = TEXT("/Game/Blocks/Materials/M_SignText.M_SignText");

	/** Zakret oko Minecraftove osi y (gore), desno pravilo kao Axis.YP.rotationDegrees */
	FVector3f RotateMcY(const FVector3f& V, float Degrees)
	{
		const float Rad = FMath::DegreesToRadians(Degrees);
		const float C = FMath::Cos(Rad);
		const float S = FMath::Sin(Rad);
		return FVector3f(V.X * C + V.Z * S, V.Y, -V.X * S + V.Z * C);
	}
}

FSignData* AVoxelWorld::GetSignData(const FIntVector& Pos, bool bCreate)
{
	if (!IsSignBehavior(BehaviorByType[(uint16)GetBlockTypeAt(Pos)]))
	{
		return nullptr;
	}
	FBlockEntity* Entity = GetBlockEntity(Pos, bCreate);
	return Entity ? &Entity->Sign : nullptr;
}

bool AVoxelWorld::IsFacingFrontText(const FIntVector& Pos, const FVector& PlayerLocation)
{
	// SignBlockEntity.isFacingFrontText: kut od sredista znaka do igraca (atan2(dz, dx) - 90) je
	// najvise 90 stupnjeva od zakreta znaka. Srediste je getSignHitboxCenterPosition: za zidni
	// znak srediste obrisa, za ostale sredina celije. Minecraftove osi x i z su nase X i Y.
	const EBlockType Type = GetBlockTypeAt(Pos);
	const uint16 State = GetBlockStateAt(Pos);
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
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
	FSignData* Sign = GetSignData(Pos);
	if (!Sign)
	{
		return ESignUse::Pass;
	}
	bOutFront = IsFacingFrontText(Pos, PlayerLocation);

	// SignBlock.useItemOn: predmet koji djeluje na znak (SignApplicator; boja je DyeItem). Boja se
	// primi samo na stranu s tekstom i samo ako je drukcija (SignText.setColor vraca isti tekst,
	// pa updateText ne javlja promjenu). Inace TRY_WITH_EMPTY_HAND: klik ide dalje kao bez predmeta.
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FItemDefinition* ItemDef = Registry && Item != EItemType::None ? Registry->GetItemDefinition(Item) : nullptr;
	if (ItemDef && ItemDef->SignTextColor >= 0 && !Sign->bWaxed)
	{
		FSignText& Text = Sign->GetText(bOutFront);
		if (Text.HasMessage() && Text.Color != (uint32)ItemDef->SignTextColor)
		{
			Text.Color = (uint32)ItemDef->SignTextColor;
			Sign->Revision++;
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
	FSignData* Sign = GetSignData(Pos);
	if (!Sign || Sign->bWaxed)
	{
		return false;
	}
	FSignText& Text = Sign->GetText(bFront);
	for (int32 Line = 0; Line < FSignText::NumLines; Line++)
	{
		Text.Lines[Line] = Lines.IsValidIndex(Line) ? Lines[Line] : FString();
	}
	Sign->Revision++;
	return true;
}

ASignTextActor* AVoxelWorld::GetSignTextActor(const FIntVector& Pos) const
{
	const TObjectPtr<ASignTextActor>* Actor = SignTextActors.Find(Pos);
	return Actor && IsValid(*Actor) ? Actor->Get() : nullptr;
}

void AVoxelWorld::BuildSignTextQuads(const FBlockDefinition& Def, uint16 State, const FSignText& Text, bool bFront, TArray<FBlockModelQuad>& Out) const
{
	// AbstractSignRenderer.renderSignText: translateSign (pomak, zakret -getYRotationDegrees,
	// pomak), za straznju stranu pola kruga, pa translate(TEXT_OFFSET) i scale(s, -s, s).
	// Redak i: x = -sirina / 2, y = i * visina retka - 4 * visina retka / 2 (cijeli brojevi).
	const FSignTextParams& Params = Def.Sign;
	const float Yaw = Def.GetStateBakedYaw(State);
	const float S = Params.TextScale;
	const auto ToCell = [&](float X, float Y)
	{
		FVector3f P = FVector3f(X * S, -Y * S, 0.f) + Params.TextOffset;
		if (!bFront)
		{
			P = RotateMcY(P, 180.f);
		}
		P = RotateMcY(P + Params.RenderOffset, -Yaw) + Params.RenderOrigin;
		return P * 16.f;
	};
	const FVector3f Normal = RotateMcY(RotateMcY(FVector3f(0.f, 0.f, 1.f), bFront ? 0.f : 180.f), -Yaw);

	const FMinecraftFont& Font = FMinecraftFont::Get();
	const FColor Color = Text.GetRenderColor();
	const int32 Half = 4 * Params.LineHeight / 2;
	for (int32 Line = 0; Line < FSignText::NumLines; Line++)
	{
		const FString& String = Text.Lines[Line];
		float Pen = (float)(-Font.GetWidth(String) / 2);
		const float Y = (float)(Line * Params.LineHeight - Half);
		for (const TCHAR Char : String)
		{
			if (const FMinecraftGlyph* Glyph = Font.FindGlyph(Char))
			{
				FBlockModelQuad Quad;
				Quad.Positions[0] = ToCell(Pen, Y + Glyph->Top);
				Quad.Positions[1] = ToCell(Pen + Glyph->Right, Y + Glyph->Top);
				Quad.Positions[2] = ToCell(Pen + Glyph->Right, Y + Glyph->Bottom);
				Quad.Positions[3] = ToCell(Pen, Y + Glyph->Bottom);
				Quad.UVs[0] = Glyph->UV;
				Quad.UVs[1] = Glyph->UV + FVector2f(Glyph->CellSize.X, 0.f);
				Quad.UVs[2] = Glyph->UV + Glyph->CellSize;
				Quad.UVs[3] = Glyph->UV + FVector2f(0.f, Glyph->CellSize.Y);
				Quad.Normal = Normal;
				Quad.Color = Color;
				Out.Add(Quad);
			}
			Pen += Font.GetAdvance(Char);
		}
	}
}

void AVoxelWorld::SyncSignTexts()
{
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Registry)
	{
		return;
	}
	const auto ShouldShow = [this](const FIntVector& Pos, const FBlockEntity* Entity)
	{
		const FVoxelChunk* Chunk = FindChunk(GridToChunk(Pos));
		const EBlockType Type = GetBlockTypeAt(Pos);
		return Chunk && Chunk->bVisualsBuilt && Entity && Entity->Type == Type && IsSignBehavior(BehaviorByType[(uint16)Type])
			&& (Entity->Sign.Front.HasMessage() || Entity->Sign.Back.HasMessage());
	};
	const auto Rebuild = [this, Registry](ASignTextActor* Actor, const FIntVector& Pos, const FBlockEntity& Entity)
	{
		const EBlockType Type = GetBlockTypeAt(Pos);
		const uint16 State = GetBlockStateAt(Pos);
		const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
		FBlockModel Model;
		Model.TextureSize = FMinecraftFont::Get().GetAtlasSize();
		if (Def && Def->Sign.bValid)
		{
			BuildSignTextQuads(*Def, State, Entity.Sign.Front, true, Model.Quads);
			BuildSignTextQuads(*Def, State, Entity.Sign.Back, false, Model.Quads);
		}
		static TWeakObjectPtr<UMaterialInterface> Material;
		if (!Material.IsValid())
		{
			Material = LoadObject<UMaterialInterface>(nullptr, GSignTextMaterialPath);
			if (!Material.IsValid())
			{
				UE_LOG(LogVoxelBlocks, Error, TEXT("SignText: nema %s - pokreni Tools > MinecraftClone > Import Block Textures"), GSignTextMaterialPath);
			}
		}
		UStaticMesh* Mesh = Model.Quads.Num() > 0
			? BlockModel::BuildStaticMesh(Actor, TEXT("SignText"), Model, Material.Get(), FBox(FVector(-1.f), FVector(1.f)), BlockSize)
			: nullptr;
		Actor->SetTextMesh(Mesh);
		Actor->GlyphCount = Model.Quads.Num();
		Actor->BuiltRevision = Entity.Sign.Revision;
		Actor->BuiltState = State;
	};

	for (auto It = SignTextActors.CreateIterator(); It; ++It)
	{
		const FBlockEntity* Entity = BlockEntities.Find(It.Key());
		ASignTextActor* Actor = It.Value();
		if (!IsValid(Actor) || !ShouldShow(It.Key(), Entity))
		{
			if (IsValid(Actor))
			{
				Actor->Destroy();
			}
			It.RemoveCurrent();
			continue;
		}
		if (Actor->BuiltRevision != Entity->Sign.Revision || Actor->BuiltState != GetBlockStateAt(It.Key()))
		{
			Rebuild(Actor, It.Key(), *Entity);
		}
	}

	for (const TPair<FIntVector, FBlockEntity>& Pair : BlockEntities)
	{
		if (SignTextActors.Contains(Pair.Key) || !ShouldShow(Pair.Key, &Pair.Value))
		{
			continue;
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ASignTextActor* Actor = GetWorld()->SpawnActor<ASignTextActor>(ASignTextActor::StaticClass(),
			FTransform(GridToWorld(Pair.Key.X, Pair.Key.Y, Pair.Key.Z)), Params);
		if (Actor)
		{
			Rebuild(Actor, Pair.Key, Pair.Value);
			SignTextActors.Add(Pair.Key, Actor);
		}
	}
}
