// Hrpa predmeta u jednom polju (Minecraftov ItemStack): vrsta i kolicina. Nose je polja igraca, otvorenog spremnika
// i sadrzaja bloka (BlockEntity.h).

#pragma once

#include "CoreMinimal.h"
#include "ItemType.h"
#include "ItemStack.generated.h"

/** Hrpa u jednom polju inventara (ItemStack); prazno polje ima vrstu None ili kolicinu 0 */
USTRUCT(BlueprintType)
struct FInventorySlot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Inventory")
	EItemType ItemType = EItemType::None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory")
	int32 Quantity = 0;

	bool IsEmpty() const { return ItemType == EItemType::None || Quantity <= 0; }

	void Clear()
	{
		ItemType = EItemType::None;
		Quantity = 0;
	}

	/** ItemStack.shrink: oduzmi Count predmeta; prazna hrpa postane prazno polje */
	void Shrink(int32 Count = 1)
	{
		Quantity -= Count;
		if (Quantity <= 0)
		{
			Clear();
		}
	}
};
