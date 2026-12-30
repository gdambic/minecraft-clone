// voxel.signtexttest: tekst na znaku (Docs/PLAN_AllBlocks.md, dio 4f2) - font, upis, mesh teksta, strane, boja i brisanje
// ([SIGNTEXT] u logu). Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockModel.h"
#include "BlockRegistry.h"
#include "FirstPersonCharacter.h"
#include "MinecraftClone.h"
#include "MinecraftFont.h"
#include "SignEditState.h"
#include "SignTextActor.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"
#include "BlockEntityRenderers.h"

using namespace VoxelGrid;

class FSignTextTest : public FVoxelTest
{
public:
	FSignTextTest() : FVoxelTest(TEXT("[SIGNTEXT]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FSignTextTest> GSignTextTestCommand(
	TEXT("voxel.signtexttest"),
	TEXT("Provjeri tekst na znaku: font, upis, mesh teksta, strane, boju i brisanje."));

float FSignTextTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	if (!Player.IsValid() || !Registry.IsValid())
	{
		Warn(TEXT("test: nema igraca ili registryja"));
		return 0.f;
	}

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

	const FIntVector PlayerGrid = World->WorldToGridPublic(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 8));
	const FIntVector Up(0, 0, 1);
	TArray<FIntVector> Built;
	const auto Solid = [World, &Built](const FIntVector& Pos)
	{
		World->PlaceBlockAt(Pos, EBlockType::Stone);
		Built.AddUnique(Pos);
	};
	const FBlockDefinition* OakSign = Registry->GetBlockDefinition(EBlockType::OakSign);

	// 3. Mesh teksta: stojeci znak okrenut prema igracu sjeverno od njega (rotation 8). Prednji tekst je
	//    na z 0.5 - 0.0467 bloka (TEXT_OFFSET zakrenut za 180), straznji zrcalno; vrh prvog retka je na
	//    y 0.5 + 0.3333 + 20 / 96 bloka; redak pocinje na -sirina / 2 (Hello: -12), zakretom na x 8 + 12 / 6
	const FIntVector Pos = Base + Up;
	Solid(Base);
	World->PlaceItemAt(Pos, EItemType::OakSign, Up, FVector(0.0, 0.95, -0.3));
	World->SetSignText(Pos, true, { TEXT("Hello"), TEXT(""), TEXT("i i"), TEXT("") });
	World->SetSignText(Pos, false, { TEXT("W"), TEXT(""), TEXT(""), TEXT("") });
	World->UpdateBlockEntityDisplays();
	{
		const ASignTextActor* Actor = World->BlockEntityRenderers->GetSigns().GetActor(Pos);
		const FSignBlockEntity* Sign = World->GetSignData(Pos, false);
		TArray<FBlockModelQuad> Front, Back;
		if (OakSign && Sign)
		{
			FSignRenderer::BuildTextQuads(*OakSign, World->GetBlockStateAt(Pos), Sign->Front, true, Front);
			FSignRenderer::BuildTextQuads(*OakSign, World->GetBlockStateAt(Pos), Sign->Back, false, Back);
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
		const FVector North = World->GridToWorld(Pos.X, Pos.Y - 3, Pos.Z);
		const FVector South = World->GridToWorld(Pos.X, Pos.Y + 3, Pos.Z);
		const bool bFrontFromNorth = World->IsFacingFrontText(Pos, North);
		const bool bFrontFromSouth = World->IsFacingFrontText(Pos, South);
		bool bSide = false;
		const ESignUse First = World->UseSignAt(Pos, EItemType::RedDye, North, bSide);
		const ESignUse Again = World->UseSignAt(Pos, EItemType::RedDye, North, bSide);
		World->SetSignText(Pos, false, { TEXT(""), TEXT(""), TEXT(""), TEXT("") });
		const ESignUse OnEmptyBack = World->UseSignAt(Pos, EItemType::BlueDye, South, bSide);
		const FSignBlockEntity* Sign = World->GetSignData(Pos, false);
		const FColor Dark = Sign ? Sign->Front.GetRenderColor() : FColor::Black;
		World->UpdateBlockEntityDisplays();
		const ASignTextActor* Actor = World->BlockEntityRenderers->GetSigns().GetActor(Pos);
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
		World->PlaceItemAt(Hanging, EItemType::OakHangingSign, FIntVector(1, 0, 0), FVector(-0.9, -0.2, -0.3));
		World->SetSignText(Hanging, true, { TEXT("i"), TEXT("i"), TEXT(""), TEXT("") });
		const FBlockDefinition* Def = Registry->GetBlockDefinition(World->GetBlockTypeAt(Hanging));
		TArray<FBlockModelQuad> Quads;
		if (Def && World->GetSignData(Hanging, false))
		{
			FSignRenderer::BuildTextQuads(*Def, World->GetBlockStateAt(Hanging), World->GetSignData(Hanging, false)->Front, true, Quads);
		}
		const float Step = Quads.Num() == 2 ? Quads[0].Positions[0].Y - Quads[1].Positions[0].Y : 0.f;
		const float Offset = Quads.Num() > 0 ? FMath::Abs(Quads[0].Positions[0].Z - 8.f) : 0.f;
		World->UpdateBlockEntityDisplays();
		const bool bHadActor = World->BlockEntityRenderers->GetSigns().GetActor(Hanging) != nullptr;
		World->DestroyBlockAt(Hanging, false);
		World->UpdateBlockEntityDisplays();
		const bool bActorGone = World->BlockEntityRenderers->GetSigns().GetActor(Hanging) == nullptr && !World->BlockEntities.Contains(Hanging);
		const float ExpectedStep = 9.f * 16.f * 0.0140625f;
		Check(Def && Def->Sign.LineHeight == 9 && Def->Sign.MaxWidth == 60 && FMath::IsNearlyEqual(Step, ExpectedStep, 0.01f)
			&& FMath::IsNearlyEqual(Offset, 16.f * 0.073f, 0.01f) && bHadActor && bActorGone,
			FString::Printf(TEXT("viseci: redak %d (9), sirina %d (60), razmak redaka %.4f px (%.4f), od sredine ploce %.4f px (%.4f); tekst %s, nakon loma %s"),
				Def ? Def->Sign.LineHeight : -1, Def ? Def->Sign.MaxWidth : -1, Step, ExpectedStep, Offset, 16.f * 0.073f,
				bHadActor ? TEXT("postoji") : TEXT("NEMA"), bActorGone ? TEXT("obrisan") : TEXT("OSTAO")));
	}

	World->DestroyBlockAt(Pos, false);
	for (const FIntVector& BuiltPos : Built)
	{
		World->DestroyBlockAt(BuiltPos, false);
	}
	World->UpdateBlockEntityDisplays();

	Finish();
	return 1.0f;
}

#endif
