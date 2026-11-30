#pragma once

#include "CoreMinimal.h"

/**
 * Upis teksta na znak, bez crtanja (AbstractSignEditScreen i TextFieldHelper; provjereno u
 * bytecodeu). Cetiri retka, kursor u trenutnom retku; redak se prihvati samo ako mu sirina
 * u Minecraftovom fontu ne prelazi MaxWidth (SignBlockEntity.getMaxTextLineWidth).
 * Gore prelazi na prethodni redak, dolje i Enter na sljedeci, oba kruzno, s kursorom na kraju.
 */
struct MINECRAFTCLONE_API FSignEditState
{
	static constexpr int32 NumLines = 4;

	FString Lines[NumLines];
	int32 Line = 0;
	int32 Cursor = 0;
	int32 MaxWidth = 90;

	void Begin(const TArray<FString>& InLines, int32 InMaxWidth);
	TArray<FString> GetLines() const;

	/** SharedConstants.isAllowedChatCharacter i znak koji font ima */
	static bool IsAllowedChar(TCHAR Char);

	/** TextFieldHelper.insertText: dopusteni znakovi na mjesto kursora, ako redak ostane dovoljno uzak */
	bool InsertText(const FString& Text);

	void Backspace();
	void Delete();
	void MoveLeft();
	void MoveRight();
	void Home();
	void End();

	/** Gore: (redak - 1) & 3; dolje i Enter: (redak + 1) & 3; kursor na kraj retka */
	void PreviousLine();
	void NextLine();
};
