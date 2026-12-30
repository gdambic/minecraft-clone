#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "ContainerMenu.h"
#include "FirstPersonPlayerController.generated.h"

class UInputMappingContext;
class UInventoryScreenWidget;
class USignEditScreenWidget;

/** Delegate koji se broadcasta kada se otvori/zatvori neki prozor */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnInventoryToggled, bool, bIsOpen);

/**
 * Kontroler igraca: mapiranje unosa i prozori (Docs/PLAN_Refactoring.md, korak 10). Ponasanje bloka na desni klik
 * otvori menu kroz IMenuOpener (Minecraftov Player.openMenu), a kontroler mu nade ekran u registru po vrsti menua
 * (MenuScreens.register), prebaci unos na UI i zatvara prozor kad blok nestane ili igrac ode predaleko.
 */
UCLASS(abstract)
class MINECRAFTCLONE_API AFirstPersonPlayerController : public APlayerController, public IMenuOpener
{
	GENERATED_BODY()

public:
	AFirstPersonPlayerController();

	/** Swap između gameplay i inventory input modea */
	UFUNCTION(BlueprintCallable, Category = "Input")
	void SetInventoryInputMode(bool bInventoryMode);

	// ==================== Prozori ====================

	virtual UInventoryComponent* GetMenuInventory() const override;
	virtual void OpenMenu(const TSharedRef<FContainerMenu>& InMenu) override;
	virtual void OpenTextEdit(const FIntVector& Pos, bool bFront) override;

	/** E: otvori inventar, ili zatvori otvoreni prozor */
	void ToggleInventory();

	/** Zatvori otvoreni prozor (closeContainer): predmet iz ruke i polja prozora natrag igracu, znak spremi tekst */
	UFUNCTION(BlueprintCallable, Category = "UI")
	void CloseMenu();

	/** Je li otvoren ikoji prozor (i prozor znaka) */
	bool IsScreenOpen() const { return Menu.IsValid() || SignEditScreen != nullptr; }

	/** Menu otvorenog prozora (nullptr kad nijedan nije otvoren ili je otvoren znak) */
	FContainerMenu* GetMenu() const { return Menu.Get(); }

	/** Ekran za vrstu menua (nullptr ako nije registriran) */
	UInventoryScreenWidget* GetScreen(EMenuType Type) const;

	/** MenuScreens.register: ekran za vrstu menua; stvara se jednom, skriven dok se prozor ne otvori */
	void RegisterScreen(EMenuType Type, TSubclassOf<UInventoryScreenWidget> ScreenClass);

	/** Event koji se poziva kada se otvori/zatvori prozor */
	UPROPERTY(BlueprintAssignable, Category = "UI")
	FOnInventoryToggled OnInventoryToggled;

protected:
	/** Input Mapping Contexts (gameplay) */
	UPROPERTY(EditAnywhere, Category = "Input|Input Mappings")
	TArray<UInputMappingContext*> DefaultMappingContexts;

	/** Inventory Input Mapping Contexts (aktivni dok je inventory otvoren) */
	UPROPERTY(EditAnywhere, Category = "Input|Input Mappings")
	TArray<UInputMappingContext*> InventoryMappingContexts;

	/** Udaljenost od bloka nakon koje se prozor bloka automatski zatvara */
	UPROPERTY(EditAnywhere, Category = "UI")
	float ScreenAutoCloseDistance = 500.0f;

	/** Gameplay initialization */
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PlayerTick(float DeltaTime) override;

	/** Input mapping context setup */
	virtual void SetupInputComponent() override;

private:
	TSharedPtr<FContainerMenu> Menu;

	/** Ekrani po vrsti menua (indeks = EMenuType) */
	UPROPERTY()
	TArray<TObjectPtr<UInventoryScreenWidget>> Screens;

	/** Prozor za upis teksta na znak; stvara se pri otvaranju, brise pri zatvaranju */
	UPROPERTY()
	TObjectPtr<USignEditScreenWidget> SignEditScreen;

	FIntVector SignPos = FIntVector::ZeroValue;

	/** Kursor, IMC i nacin unosa za otvaranje i zatvaranje prozora */
	void ApplyScreenInputMode(bool bUIMode);

	/** stillValid: blok prozora nestao ili igrac predaleko -> zatvori */
	void TickOpenScreenSafety();
};
