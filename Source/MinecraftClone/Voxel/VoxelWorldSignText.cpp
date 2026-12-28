// Tekst na znaku (Docs/PLAN_AllBlocks.md, dio 4f2): sadrzaj znaka, desni klik (boja, prozor za
// upis), mesh teksta u svijetu i voxel.signtexttest. Pravila su prepisana iz bytecodea SignBlock,
// SignBlockEntity, DyeItem i AbstractSignRenderer. Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockModel.h"
#include "BlockRegistry.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "MinecraftFont.h"
#include "SignEditState.h"
#include "SignTextActor.h"
#include "TimerManager.h"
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

/**
 * voxel.signtexttest - provjeri tekst na znaku ([SIGNTEXT] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelSignTextTestCmd(
	TEXT("voxel.signtexttest"),
	TEXT("Provjeri tekst na znaku: font, upis, mesh teksta, strane, boju i brisanje."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunSignTextTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunSignTextTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Player || !Registry)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[SIGNTEXT] test: nema igraca ili registryja"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[SIGNTEXT] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const FMinecraftFont& Font = FMinecraftFont::Get();

	// 1. Font: sirine iz ascii.png (zadnji stupac s alfom + 1, izracunato neovisno iz slike), razmak 4,
	//    hrvatska slova iz accented.png (celija 9 x 12, gornji rub 7 - 10 = -3)
	{
		const int32 Hello = Font.GetWidth(TEXT("Hello"));
		const FString Widths = FString::Printf(TEXT("H %d, i %d, l %d, t %d, k %d, ! %d, razmak %d, W %d"),
			Font.GetWidth(TEXT("H")), Font.GetWidth(TEXT("i")), Font.GetWidth(TEXT("l")), Font.GetWidth(TEXT("t")),
			Font.GetWidth(TEXT("k")), Font.GetWidth(TEXT("!")), Font.GetWidth(TEXT(" ")), Font.GetWidth(TEXT("W")));
		const FMinecraftGlyph* Cc = Font.FindGlyph(TEXT('č'));
		const bool bCroatian = Font.HasChar(TEXT('Š')) && Font.HasChar(TEXT('Đ')) && Font.HasChar(TEXT('ž'));
		Check(Hello == 24 && Widths == TEXT("H 6, i 2, l 3, t 4, k 5, ! 2, razmak 4, W 6") && Cc && Cc->Top == -3.f && Cc->Bottom == 9.f && bCroatian,
			FString::Printf(TEXT("font: Hello %d (24), %s; c s kvacicom gornji rub %.0f (-3), donji %.0f (9); ostala hrvatska slova %s"),
				Hello, *Widths, Cc ? Cc->Top : 0.f, Cc ? Cc->Bottom : 0.f, bCroatian ? TEXT("postoje") : TEXT("NEMA")));
	}

	// 2. Upis (TextFieldHelper): redak se prihvati dok je sirok najvise 90 (viseci 60); gore i dolje kruzno
	{
		FSignEditState Edit;
		Edit.Begin({}, 90);
		int32 Accepted = 0;
		for (int32 Index = 0; Index < 20; Index++)
		{
			Accepted += Edit.InsertText(TEXT("W")) ? 1 : 0;
		}
		FSignEditState Hanging;
		Hanging.Begin({}, 60);
		int32 HangingAccepted = 0;
		for (int32 Index = 0; Index < 20; Index++)
		{
			HangingAccepted += Hanging.InsertText(TEXT("W")) ? 1 : 0;
		}
		Edit.PreviousLine();
		const int32 AfterUp = Edit.Line;
		Edit.NextLine();
		Edit.NextLine();
		const int32 AfterTwoDown = Edit.Line;
		Edit.InsertText(TEXT("abc"));
		Edit.MoveLeft();
		Edit.Backspace();
		Edit.InsertText(TEXT("X"));
		Edit.Home();
		Edit.Delete();
		const FString Line1 = Edit.Lines[1];
		const bool bSection = Edit.InsertText(TEXT("§"));
		const bool bUnknown = Edit.InsertText(TEXT("中"));
		const bool bCroatian = Edit.InsertText(TEXT("čš"));
		Check(Accepted == 15 && HangingAccepted == 10 && AfterUp == 3 && AfterTwoDown == 1 && Line1 == TEXT("Xc") && !bSection && !bUnknown && bCroatian,
			FString::Printf(TEXT("upis: W prihvaceno %d (15 do sirine 90), viseci %d (10 do 60); gore s retka 0 -> %d (3), dvaput dolje -> %d (1); abc, lijevo, brisi, X, pocetak, Delete -> %s (Xc); znak odjeljka %s, znak bez slike %s, hrvatska slova %s"),
				Accepted, HangingAccepted, AfterUp, AfterTwoDown, *Line1, bSection ? TEXT("PRIHVACEN") : TEXT("odbijen"),
				bUnknown ? TEXT("PRIHVACEN") : TEXT("odbijen"), bCroatian ? TEXT("prihvacena") : TEXT("ODBIJENA")));
	}

	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 8));
	const FIntVector Up(0, 0, 1);
	TArray<FIntVector> Built;
	const auto Solid = [this, &Built](const FIntVector& Pos)
	{
		PlaceBlockAt(Pos, EBlockType::Stone);
		Built.AddUnique(Pos);
	};
	const FBlockDefinition* OakSign = Registry->GetBlockDefinition(EBlockType::OakSign);

	// 3. Mesh teksta: stojeci znak okrenut prema igracu sjeverno od njega (rotation 8). Prednji tekst je
	//    na z 0.5 - 0.0467 bloka (TEXT_OFFSET zakrenut za 180), straznji zrcalno; vrh prvog retka je na
	//    y 0.5 + 0.3333 + 20 / 96 bloka; redak pocinje na -sirina / 2 (Hello: -12), zakretom na x 8 + 12 / 6
	const FIntVector Pos = Base + Up;
	Solid(Base);
	PlaceItemAt(Pos, EItemType::OakSign, Up, FVector(0.0, 0.95, -0.3));
	SetSignText(Pos, true, { TEXT("Hello"), TEXT(""), TEXT("i i"), TEXT("") });
	SetSignText(Pos, false, { TEXT("W"), TEXT(""), TEXT(""), TEXT("") });
	SyncSignTexts();
	{
		const ASignTextActor* Actor = GetSignTextActor(Pos);
		const FSignData* Sign = GetSignData(Pos, false);
		TArray<FBlockModelQuad> Front, Back;
		if (OakSign && Sign)
		{
			BuildSignTextQuads(*OakSign, GetBlockStateAt(Pos), Sign->Front, true, Front);
			BuildSignTextQuads(*OakSign, GetBlockStateAt(Pos), Sign->Back, false, Back);
		}
		FBox FrontBox(ForceInit), HelloBox(ForceInit);
		for (int32 Index = 0; Index < Front.Num(); Index++)
		{
			for (const FVector3f& P : Front[Index].Positions)
			{
				FrontBox += FVector(P);
				if (Index < 5)
				{
					HelloBox += FVector(P);
				}
			}
		}
		const float BackZ = Back.Num() > 0 ? Back[0].Positions[0].Z : 0.f;
		Check(Actor && Actor->GlyphCount == 8 && Front.Num() == 7 && Back.Num() == 1
			&& FMath::IsNearlyEqual((float)FrontBox.Min.Z, 7.2533f, 0.01f) && FMath::IsNearlyEqual((float)FrontBox.Max.Z, 7.2533f, 0.01f)
			&& FMath::IsNearlyEqual(BackZ, 8.7467f, 0.01f) && FMath::IsNearlyEqual((float)HelloBox.Max.Y, 16.6667f, 0.01f)
			&& FMath::IsNearlyEqual((float)HelloBox.Max.X, 10.f, 0.01f),
			FString::Printf(TEXT("mesh: slova %d (8), prednjih %d (7), straznjih %d (1); prednja z %.4f (7.2533), straznja %.4f (8.7467); vrh prvog retka %.4f px (16.6667), pocetak Hello %.4f px (10: -24 / 2 u fontu, zakrenuto)"),
				Actor ? Actor->GlyphCount : -1, Front.Num(), Back.Num(), FrontBox.Min.Z, BackZ, HelloBox.Max.Y, HelloBox.Max.X));
	}

	// 4. Strana prema igracu (isFacingFrontText) i boja (DyeItem): crvena na prednji tekst, tamnija za 0.4;
	//    ista boja ponovno ne djeluje (otvara upis), na praznu straznju stranu takoder ne
	{
		const FVector North = GridToWorld(Pos.X, Pos.Y - 3, Pos.Z);
		const FVector South = GridToWorld(Pos.X, Pos.Y + 3, Pos.Z);
		const bool bFrontFromNorth = IsFacingFrontText(Pos, North);
		const bool bFrontFromSouth = IsFacingFrontText(Pos, South);
		bool bSide = false;
		const ESignUse First = UseSignAt(Pos, EItemType::RedDye, North, bSide);
		const ESignUse Again = UseSignAt(Pos, EItemType::RedDye, North, bSide);
		SetSignText(Pos, false, { TEXT(""), TEXT(""), TEXT(""), TEXT("") });
		const ESignUse OnEmptyBack = UseSignAt(Pos, EItemType::BlueDye, South, bSide);
		const FSignData* Sign = GetSignData(Pos, false);
		const FColor Dark = Sign ? Sign->Front.GetRenderColor() : FColor::Black;
		SyncSignTexts();
		const ASignTextActor* Actor = GetSignTextActor(Pos);
		Check(bFrontFromNorth && !bFrontFromSouth && First == ESignUse::Applied && Again == ESignUse::OpenEditor && OnEmptyBack == ESignUse::OpenEditor
			&& Sign && Sign->Front.Color == 0xFF0000 && Sign->Back.Color == 0 && Dark == FColor(102, 0, 0) && Actor && Actor->GlyphCount == 7,
			FString::Printf(TEXT("strana: sa sjevera %s (prednja), s juga %s (straznja); crvena boja %s, ponovno %s, plava na praznu straznju %s; boja 0x%06X, tamna (%d,%d,%d) (102,0,0); slova nakon brisanja straznje %d (7)"),
				bFrontFromNorth ? TEXT("prednja") : TEXT("straznja"), bFrontFromSouth ? TEXT("prednja") : TEXT("straznja"),
				First == ESignUse::Applied ? TEXT("primljena") : TEXT("NIJE"), Again == ESignUse::Applied ? TEXT("PRIMLJENA") : TEXT("otvara upis"),
				OnEmptyBack == ESignUse::Applied ? TEXT("PRIMLJENA") : TEXT("otvara upis"), Sign ? Sign->Front.Color : 0, Dark.R, Dark.G, Dark.B,
				Actor ? Actor->GlyphCount : -1));
	}

	// 5. Zidni viseci znak: redak 9 piksela, tekst 0.073 bloka od sredine ploce; lom brise tekst
	{
		const FIntVector Wall = Base + FIntVector(4, 0, 1);
		Solid(Wall);
		const FIntVector Hanging = Wall + FIntVector(1, 0, 0);
		PlaceItemAt(Hanging, EItemType::OakHangingSign, FIntVector(1, 0, 0), FVector(-0.9, -0.2, -0.3));
		SetSignText(Hanging, true, { TEXT("i"), TEXT("i"), TEXT(""), TEXT("") });
		const FBlockDefinition* Def = Registry->GetBlockDefinition(GetBlockTypeAt(Hanging));
		TArray<FBlockModelQuad> Quads;
		if (Def && GetSignData(Hanging, false))
		{
			BuildSignTextQuads(*Def, GetBlockStateAt(Hanging), GetSignData(Hanging, false)->Front, true, Quads);
		}
		const float Step = Quads.Num() == 2 ? Quads[0].Positions[0].Y - Quads[1].Positions[0].Y : 0.f;
		const float Offset = Quads.Num() > 0 ? FMath::Abs(Quads[0].Positions[0].Z - 8.f) : 0.f;
		SyncSignTexts();
		const bool bHadActor = GetSignTextActor(Hanging) != nullptr;
		DestroyBlockAt(Hanging, false);
		SyncSignTexts();
		const bool bActorGone = GetSignTextActor(Hanging) == nullptr && !BlockEntities.Contains(Hanging);
		const float ExpectedStep = 9.f * 16.f * 0.0140625f;
		Check(Def && Def->Sign.LineHeight == 9 && Def->Sign.MaxWidth == 60 && FMath::IsNearlyEqual(Step, ExpectedStep, 0.01f)
			&& FMath::IsNearlyEqual(Offset, 16.f * 0.073f, 0.01f) && bHadActor && bActorGone,
			FString::Printf(TEXT("viseci: redak %d (9), sirina %d (60), razmak redaka %.4f px (%.4f), od sredine ploce %.4f px (%.4f); tekst %s, nakon loma %s"),
				Def ? Def->Sign.LineHeight : -1, Def ? Def->Sign.MaxWidth : -1, Step, ExpectedStep, Offset, 16.f * 0.073f,
				bHadActor ? TEXT("postoji") : TEXT("NEMA"), bActorGone ? TEXT("obrisan") : TEXT("OSTAO")));
	}

	DestroyBlockAt(Pos, false);
	for (const FIntVector& BuiltPos : Built)
	{
		DestroyBlockAt(BuiltPos, false);
	}
	SyncSignTexts();

	UE_LOG(LogVoxelBlocks, Log, TEXT("[SIGNTEXT] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 1.0f;
}
