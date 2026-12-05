#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "BlockType.h"
#include "ItemType.h"
#include "WeaponData.h"
#include "InventoryComponent.h"
#include "FirstPersonCharacter.generated.h"

class UCameraComponent;
class UStaticMeshComponent;
class UProceduralMeshComponent;
class UInputAction;
class ABlock;
class AVoxelWorld;
class UInventoryComponent;
class UInventoryScreenWidget;
class USignEditScreenWidget;
class ACreatureBase;
class UFirstPersonArmComponent;
class UBlockOutlineComponent;
class UBlockMiningComponent;
class UMaceComponent;
class UBowComponent;
class UVoxelCharacterMovement;
struct FInputActionValue;

/** Delegate koji se broadcasta kada se promijeni odabrani item */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSelectedItemChanged, int32, NewIndex, EItemType, NewItemType);

/** Delegate koji se broadcasta kada se otvori/zatvori neki inventory UI ekran */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnInventoryToggled, bool, bIsOpen);

/** Koji je UI ekran trenutno otvoren (tocno jedan moze biti otvoren) */
UENUM(BlueprintType)
enum class EOpenScreen : uint8
{
	None,
	Inventory,
	CraftingTable,
	Furnace,
	SignEdit,     // prozor za upis teksta na znak (USignEditScreenWidget, nije ekran inventara)
	Container,    // skrinja ili bacva (UContainerScreenWidget)
	Stonecutter   // rezac kamena (UStonecutterScreenWidget)
};

/**
 * A basic first person character (without visible arms)
 */
UCLASS(abstract)
class MINECRAFTCLONE_API AFirstPersonCharacter : public ACharacter
{
	GENERATED_BODY()

	/** First person camera */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	UCameraComponent* FirstPersonCameraComponent;

	/** Inventory component */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	UInventoryComponent* InventoryComponent;

	/** First person arm component for hand visualization and swing animation */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	UFirstPersonArmComponent* FirstPersonArmComponent;

	/**
	 * Meshevi ruke - native komponente (kao i kamera) da prežive PIE izmjene
	 * svojstava koje uništavaju runtime-kreirane komponente. Konfigurira ih
	 * i njima upravlja UFirstPersonArmComponent.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	UStaticMeshComponent* ArmMeshComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	UStaticMeshComponent* HeldItemMeshComponent;

	/** Ekstrudirani sprite itema (mac, alat...) - proceduralni mesh iz teksture */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	UProceduralMeshComponent* HeldSpriteMeshComponent;

	/**
	 * Obrub bloka u koji igrac gleda. Ima apsolutni transform - stoji na bloku
	 * u svijetu, ne vuce se za igracem.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	UBlockOutlineComponent* BlockOutlineComponent;

	/** Kopanje bloka u koji igrac gleda: progres, alat, zvuk i pukotine */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	UBlockMiningComponent* MiningComponent;

	/** Mace: kugla na lancu koja se vrti, baca i vraca (Terraria flail) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	UMaceComponent* MaceComponent;

	/** Luk: napinjanje desnom tipkom i hitac strijele (Docs/PLAN_Bow.md) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	UBowComponent* BowComponent;

protected:
	/** Jump Input Action */
	UPROPERTY(EditAnywhere, Category = "Input")
	UInputAction* JumpAction;

	/** Move Input Action */
	UPROPERTY(EditAnywhere, Category = "Input")
	UInputAction* MoveAction;

	/** Look Input Action */
	UPROPERTY(EditAnywhere, Category = "Input")
	UInputAction* LookAction;

	/** Mouse Look Input Action */
	UPROPERTY(EditAnywhere, Category = "Input")
	UInputAction* MouseLookAction;

	/** Attack/Destroy Input Action */
	UPROPERTY(EditAnywhere, Category = "Input")
	UInputAction* AttackAction;

	/** Interact/Place Block Input Action */
	UPROPERTY(EditAnywhere, Category = "Input")
	UInputAction* InteractAction;

	/** Scroll Input Action for inventory selection */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	UInputAction* ScrollAction;

	/** Toggle Inventory Input Action (E tipka) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	UInputAction* ToggleInventoryAction;

	/**
	 * Sprint Input Action (Shift). Nije obavezan: ako nije postavljen, C++ veze
	 * Shift direktno (legacy BindKey) da sprint radi i bez novog IA/IMC asseta.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	UInputAction* SprintAction;

public:
	/** Zamjenjuje movement komponentu s UVoxelCharacterMovement (Minecraft let) */
	AFirstPersonCharacter(const FObjectInitializer& ObjectInitializer);

	virtual void Tick(float DeltaTime) override;

	/** U vodi iskljucuje dodatno kocenje bez inputa (vidi .cpp) */
	virtual void OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode = 0) override;

	/** Doseg za interakciju s blokovima (u UE units) - postavlja se u BP */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Block Interaction")
	float BlockInteractionRange;

	/** Index trenutno selektiranog itema u listi */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	int32 SelectedItemIndex;

	/** Vraća trenutno selektirani tip itema */
	UFUNCTION(Category = "Inventory")
	EItemType GetSelectedItemType() const;

	/** Vraća trenutno selektirani tip bloka (konvertira iz ItemType) */
	UFUNCTION(Category = "Inventory")
	EBlockType GetSelectedBlockType() const;

	/** Event koji se poziva kada se promijeni odabrani item */
	UPROPERTY(BlueprintAssignable, Category = "Inventory")
	FOnSelectedItemChanged OnSelectedItemChanged;

	/** Event koji se poziva kada se otvori/zatvori inventory UI (bilo koji ekran) */
	UPROPERTY(BlueprintAssignable, Category = "UI")
	FOnInventoryToggled OnInventoryToggled;

	/** Je li neki UI ekran trenutno otvoren (sinkroniziran s CurrentOpenScreen, radi BP kompatibilnosti) */
	UPROPERTY(BlueprintReadWrite, Category = "UI")
	bool bIsInventoryOpen = false;

	/**
	 * Klase ekrana - postavljaju se u BP_FirstPersonCharacter Class Defaults.
	 * Ekrane kreira i vidljivoscu upravlja C++ (OpenScreen/CloseCurrentScreen);
	 * BP vise ne radi CreateWidget za njih.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UInventoryScreenWidget> InventoryScreenClass;

	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UInventoryScreenWidget> CraftingTableScreenClass;

	/** Trenutno otvoreni UI ekran */
	UPROPERTY(BlueprintReadOnly, Category = "UI")
	EOpenScreen CurrentOpenScreen = EOpenScreen::None;

	/** Toggle inventory prikaz (E tipka): otvara inventar ili zatvara trenutno otvoreni ekran */
	UFUNCTION(BlueprintCallable, Category = "UI")
	void ToggleInventory();

	/** Otvori zadani ekran (zatvara prethodni ako je neki otvoren) */
	UFUNCTION(BlueprintCallable, Category = "UI")
	void OpenScreen(EOpenScreen Screen);

	/** Zatvori trenutno otvoreni ekran (vraca held item i crafting grid u inventar) */
	UFUNCTION(BlueprintCallable, Category = "UI")
	void CloseCurrentScreen();

	/** Trenutno otvoreni ekran */
	EOpenScreen GetOpenScreen() const { return CurrentOpenScreen; }

	/**
	 * Desni klik na skrinju ili bacvu na Pos (ChestBlock/BarrelBlock.useWithoutItem): otvori prozor
	 * spremnika. Blokirana skrinja ne otvara nista, ali klik je potrosen. False ako na Pos nije spremnik.
	 */
	bool OpenContainerAt(const FIntVector& Pos);

	/** Desni klik na rezac kamena na Pos (StonecutterBlock.useWithoutItem): otvori njegov prozor. False ako na Pos nije rezac. */
	bool OpenStonecutterAt(const FIntVector& Pos);

	/**
	 * Desni klik predmetom iz odabranog polja na kompostiste ili teglu na Pos (AVoxelWorld::UseBlockWithItem):
	 * potroseni predmet ode iz ruke, a biljka iz tegle ide u inventar (Player.addItem, a sto ne stane ispadne).
	 * True = klik je potrosen.
	 */
	bool UseBlockWithHeldItem(const FIntVector& Pos);

	/** Prozor rezaca kamena (za testove) */
	UInventoryScreenWidget* GetStonecutterScreen() const { return StonecutterScreen; }

	/** Vraća InventoryComponent */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	UInventoryComponent* GetInventoryComponent() const { return InventoryComponent; }

	/** Testovi (voxel.swimtest): pritisni ili pusti skok kao da je igrac drzi tipku */
	void SetJumpInputForTest(bool bPressed) { bPressed ? DoJumpStart() : DoJumpEnd(); }

	/** Testovi (voxel.flytest): Shift, Ctrl i WASD kao da ih igrac drzi */
	void SetDescendInputForTest(bool bPressed) { bPressed ? StartDescend() : StopDescend(); }
	void SetSprintInputForTest(bool bPressed) { bPressed ? StartSprint() : StopSprint(); }
	void SetMoveInputForTest(FVector2D RightForward) { TestMoveInput = RightForward; }

	/** Leti li igrac (Minecraft let, Docs/PLAN_Flying.md) */
	UFUNCTION(BlueprintCallable, Category = "Movement")
	bool IsCreativeFlying() const { return bIsFlying; }

	/** Komponenta kopanja (snimka performansi cita kopa li lik) */
	UBlockMiningComponent* GetMiningComponent() const { return MiningComponent; }

	/** Luk (Docs/PLAN_Bow.md) */
	UBowComponent* GetBowComponent() const { return BowComponent; }

	/** Testovi (voxel.bowtest): desna tipka kao da je igrac pritisne ili pusti */
	void SetUseInputForTest(bool bPressed) { bPressed ? OnInteractPressed() : OnInteractReleased(); }

	/** Ukljuci/iskljuci let; ukljucivanje trazi voxel.fly.allow 1 i da igrac ne pliva */
	void SetCreativeFlying(bool bFly);

protected:
	virtual void BeginPlay() override;

	/** Blok u koji igrač trenutno gleda */
	UPROPERTY(BlueprintReadOnly, Category = "Block Interaction")
	ABlock* CurrentlyLookedAtBlock;

	/** Normala pogođene plohe */
	UPROPERTY(BlueprintReadOnly, Category = "Block Interaction")
	FVector CurrentHitNormal;

	/** Tocka pogotka zrake nisana na bloku (svijet); ploca po njoj bira gornju ili donju polovicu */
	FVector CurrentHitLocation = FVector::ZeroVector;

	/** Referenca na VoxelWorld (pronađe se automatski) */
	UPROPERTY(BlueprintReadOnly, Category = "Block Interaction")
	AVoxelWorld* VoxelWorld;


	// === MELEE COMBAT ===

	/** Range for melee attacks (3 blocks = 300 UU) */
	UPROPERTY(EditDefaultsOnly, Category = "Combat")
	float MeleeRange = 300.0f;

	/** Time of last attack for cooldown tracking */
	float LastAttackTime = 0.0f;

	// === SPRINT ===

	/** Mnozitelj brzine hoda tijekom sprinta (vanilla 1.3x) */
	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	float SprintSpeedMultiplier = 1.3f;

	/** Trci li igrac (uvjet za sprint-hit knockback) */
	UPROPERTY(BlueprintReadOnly, Category = "Movement")
	bool bIsSprinting = false;

	/** Drzi li se tipka skoka - u vodi znaci plivanje prema gore (Tick), u letu dizanje */
	bool bJumpHeld = false;

	// === LETENJE (Docs/PLAN_Flying.md) ===

	/** Leti li igrac; ukljucuje se dvostrukim skokom, gasi dvostrukim skokom, tlom ili vodom */
	bool bIsFlying = false;

	/** Drzi li se Shift - u letu spustanje (kasnije sneak na tlu) */
	bool bDescendHeld = false;

	/** Vrijeme prvog pritiska skoka koji jos ceka drugi (vanilla prozor 7 tickova) */
	double LastJumpPressTime = -1.0;

	/** Vanilla jumpTriggerTime: 7 tickova = 0.35 s izmedu dva pritiska skoka */
	static constexpr double FlyToggleWindow = 0.35;

	/** FOV kamere bez leta (BeginPlay) i trenutni mnozitelj (vanilla x1.1 u letu) */
	float BaseFieldOfView = 0.0f;
	float FieldOfViewModifier = 1.0f;

	/** Kretanje koje zadaje voxel.flytest (Right, Forward); primjenjuje se u Ticku */
	FVector2D TestMoveInput = FVector2D::ZeroVector;

	void StartDescend();
	void StopDescend();

	/** Penjanje (LivingEntity.onClimbable): na ljestvama kretanje racuna UVoxelCharacterMovement */
	void UpdateClimbing();

	/** Posalji skok/Shift/sprint komponenti kretanja (racuna brzinu leta) */
	void SyncFlyInput();

	/** Glatko FOV prema x1.1 u letu (vanilla: pola razlike po ticku) */
	void UpdateFlyFieldOfView(float DeltaTime);

	/** MaxWalkSpeed prije sprinta - vraca se na njega pri prekidu */
	float BaseWalkSpeed = 0.0f;

	void StartSprint();
	void StopSprint();

	/** Perform raycast to find creature in melee range */
	ACreatureBase* MeleeTrace() const;

	/** Execute melee attack on target creature */
	void PerformMeleeAttack();

	/** Get weapon data for currently equipped item */
	FWeaponData GetEquippedWeaponData() const;

	/** Calculate damage multiplier based on cooldown progress (Minecraft formula) */
	float CalculateDamageMultiplier(float CooldownProgress) const;

	/** Raycast za detekciju bloka */
	void UpdateBlockLookAt();

	/**
	 * Grid pozicija na kojoj stoji obrub. Vodi se po poziciji, a ne po ABlock
	 * pointeru, pa obrub ne ovisi o tome je li promocija u actor uspjela.
	 * Sentinel OutlineHiddenPos znaci da je obrub ugasen.
	 */
	static const FIntVector OutlineHiddenPos;
	FIntVector OutlineGridPos = OutlineHiddenPos;

	/** Premjesti obrub na blok i upali ga; no-op ako je vec tamo. */
	void ShowBlockOutline(FIntVector GridPos, EBlockType Type);

	/** Ugasi obrub (pogled ne drzi nijedan blok). */
	void HideBlockOutline();

	/** Attack input handlers */
	void StartAttack();
	void StopAttack();

	/** Place block on looked-at face */
	void PlaceBlock();

	/** Desna tipka: s lukom u ruci napinjanje (nakon interakcije s blokom), inace PlaceBlock */
	void OnInteractPressed();

	/** Pustena desna tipka: luk ispali strijelu */
	void OnInteractReleased();

	/** Pokusaj interakciju s fokusiranim blokom (desni klik). Vraca true ako je interakcija potrosila input. */
	bool TryInteractWithFocusedBlock();

	/** Zajednicki kursor/IMC/input-mode setup za otvaranje/zatvaranje ekrana */
	void ApplyScreenInputMode(bool bUIMode);

	/** Auto-close provjere dok je blok ekran otvoren (stol unisten / igrac predaleko) */
	void TickOpenScreenSafety();

	/** Grid pozicija bloka (radni stol ili pec) nad kojim je ekran otvoren */
	FIntVector OpenCraftingTablePos = FIntVector::ZeroValue;

	/** Instance ekrana (kreirane u BeginPlay iz *ScreenClass, skrivene dok se ne otvore) */
	UPROPERTY()
	TObjectPtr<UInventoryScreenWidget> InventoryScreen;

	UPROPERTY()
	TObjectPtr<UInventoryScreenWidget> CraftingTableScreen;

	/** Prozor peci nema WBP: UFurnaceScreenWidget se slaze u C++-u */
	UPROPERTY()
	TObjectPtr<UInventoryScreenWidget> FurnaceScreen;

	/** Prozor skrinje i bacve (UContainerScreenWidget, takoder bez WBP-a) */
	UPROPERTY()
	TObjectPtr<UInventoryScreenWidget> ContainerScreen;

	/** Prozor rezaca kamena (UStonecutterScreenWidget, bez WBP-a) */
	UPROPERTY()
	TObjectPtr<UInventoryScreenWidget> StonecutterScreen;

	/** Blokovi otvorenog spremnika i njihova vrsta (za zatvaranje i provjeru da jos postoje) */
	TArray<FIntVector> OpenContainerPositions;
	EBlockType OpenContainerType = EBlockType::Air;

	/** Prozor za upis teksta na znak; stvara se pri otvaranju, brise pri zatvaranju */
	UPROPERTY()
	TObjectPtr<USignEditScreenWidget> SignEditScreen;

	/** Otvori prozor za upis teksta na stranu znaka na Pos (SignBlock.openTextEdit) */
	void OpenSignEditor(const FIntVector& Pos, bool bFront);

	/** Kreiraj i pripremi instancu ekrana (CreateWidget + AddToViewport + Init) */
	UInventoryScreenWidget* CreateScreen(TSubclassOf<UInventoryScreenWidget> ScreenClass);

	/** Widget trenutno otvorenog ekrana (nullptr ako nista nije otvoreno) */
	UInventoryScreenWidget* GetScreenWidget(EOpenScreen Screen) const;

	/** Udaljenost od stola nakon koje se blok ekran automatski zatvara */
	UPROPERTY(EditAnywhere, Category = "Block Interaction")
	float ScreenAutoCloseDistance = 500.0f;

	/** Scroll inventory selection */
	void ScrollInventory(const FInputActionValue& Value);

	/**
	 * Handler za promjenu sadržaja slota - osvježi prikaz itema u ruci ako je
	 * promijenjen odabrani hotbar slot (npr. postavljen zadnji blok iz ruke,
	 * pickup u odabrani prazan slot, drag-drop u inventoryju).
	 */
	UFUNCTION()
	void OnInventorySlotChanged(int32 SlotIndex, FInventorySlot NewSlot);

	/**
	 * Stvori startni WoodenSword drop 2 bloka desno od igrača.
	 * Poziva se timerom malo nakon BeginPlay - teren se generira u
	 * VoxelWorld::BeginPlay pa u characterovom BeginPlay još ne postoji,
	 * a drop treba tlo na koje će pasti.
	 */
	void SpawnStartingItemDrops();

protected:
	/** Called from Input Actions for movement input */
	void MoveInput(const FInputActionValue& Value);

	/** Called from Input Actions for looking input */
	void LookInput(const FInputActionValue& Value);

	/** Handles aim inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category = "Input")
	virtual void DoAim(float Yaw, float Pitch);

	/** Handles move inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category = "Input")
	virtual void DoMove(float Right, float Forward);

	/** Handles jump start inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category = "Input")
	virtual void DoJumpStart();

	/** Handles jump end inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category = "Input")
	virtual void DoJumpEnd();

protected:
	/** Set up input action bindings */
	virtual void SetupPlayerInputComponent(UInputComponent* InputComponent) override;

public:
	/** Returns first person camera component */
	UCameraComponent* GetFirstPersonCameraComponent() const { return FirstPersonCameraComponent; }

	/** Meshevi ruke (native komponente kojima upravlja UFirstPersonArmComponent) */
	UStaticMeshComponent* GetArmMeshComponent() const { return ArmMeshComponent; }
	UStaticMeshComponent* GetHeldItemMeshComponent() const { return HeldItemMeshComponent; }
	UProceduralMeshComponent* GetHeldSpriteMeshComponent() const { return HeldSpriteMeshComponent; }
};
