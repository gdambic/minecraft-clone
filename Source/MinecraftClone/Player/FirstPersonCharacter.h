#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "BlockType.h"
#include "ItemType.h"
#include "InventoryComponent.h"
#include "DamageSource.h"
#include "FirstPersonCharacter.generated.h"

class UCameraComponent;
class UStaticMeshComponent;
class UProceduralMeshComponent;
class UInputAction;
class ABlock;
class AVoxelWorld;
class UInventoryComponent;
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

/** Tipka koju test drzi umjesto igraca (SimulateInput) */
enum class ESimulatedInput : uint8
{
	Jump,
	Descend,      // Shift
	Sprint,       // Ctrl
	Use,          // desna tipka
	MoveForward   // W
};

/**
 * A basic first person character (without visible arms)
 */
UCLASS(abstract)
class MINECRAFTCLONE_API AFirstPersonCharacter : public ACharacter, public IHurtable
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

	/** Zdravlje igraca (Player: max_health 20). Jos ga nista ne skida i nema smrti ni ponovnog radanja (Docs/BACKLOG.md) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health")
	float MaxHealth = 20.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Health")
	float Health = 20.0f;

	/** Nepovredivost nakon pogotka (LivingEntity.invulnerableTime 20, steta prolazi nakon 10 tickova = 0.5 s) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health")
	float HurtImmunityTime = 0.5f;

	/** LivingEntity.hurtServer: skine zdravlje, ali ne ispod nule; smrti jos nema, pa vraca false */
	virtual bool Hurt(const FDamageSource& Source, float Amount) override;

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

	/** E: otvara inventar ili zatvara otvoreni prozor (prozore vodi kontroler) */
	UFUNCTION(BlueprintCallable, Category = "UI")
	void ToggleInventory();

	/** Vraća InventoryComponent */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	UInventoryComponent* GetInventoryComponent() const { return InventoryComponent; }

	/** Testovi: pritisni ili pusti tipku kao da je igrac drzi */
	void SimulateInput(ESimulatedInput Input, bool bPressed);

	/** Leti li igrac (Minecraft let, Docs/PLAN_Flying.md) */
	UFUNCTION(BlueprintCallable, Category = "Movement")
	bool IsCreativeFlying() const { return bIsFlying; }

	/** Komponenta kopanja (snimka performansi cita kopa li lik) */
	UBlockMiningComponent* GetMiningComponent() const { return MiningComponent; }

	/** Luk (Docs/PLAN_Bow.md) */
	UBowComponent* GetBowComponent() const { return BowComponent; }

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

	/** Registar blokova i predmeta: dohvaca se jednom, u BeginPlay */
	UPROPERTY(Transient)
	TObjectPtr<class UBlockRegistry> Registry;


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

	/** Kretanje koje zadaje SimulateInput (Right, Forward); primjenjuje se u Ticku */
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

	/**
	 * Steta i trajanje punjenja udarca predmetom u ruci (Player.getAttackStrengthDelay: 20 / attack_speed tickova);
	 * prazna ruka ima osnovne atribute igraca
	 */
	void GetEquippedAttack(float& OutDamage, float& OutCooldown) const;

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

	/** Desni klik (Minecraft.startUseItem): klik na blok pod nisanom, a kad ga nista ne potrosi Item.use (luk) */
	void StartUseItem();

	/**
	 * Desni klik na blok pod nisanom (ServerPlayerGameMode.useItemOn): prozor bloka, useItemOn i useWithoutItem bloka,
	 * pa Item.useOn predmeta u ruci. true = klik je potrosen
	 */
	bool UseItemOnFocusedBlock();

	/** Desna tipka: StartUseItem */
	void OnInteractPressed();

	/** Predmet koji je preuzeo lijevu tipku (buzdovan); None = napad je kopanje ili udarac */
	EItemType AttackingItem = EItemType::None;

	/** Pustena desna tipka: luk ispali strijelu */
	void OnInteractReleased();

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

private:
	/** Vrijeme zadnjeg pogotka (prozor nepovredivosti) */
	float LastHurtTime = -1000.0f;
};
