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
class UInventoryComponent;
class UFirstPersonArmComponent;
class UBlockOutlineComponent;
class UBlockMiningComponent;
class UBlockInteractionComponent;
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
 * Lik igraca: kamera, unos i povezivanje komponenti. Ciljanje bloka, obris, napad i desni klik su u
 * UBlockInteractionComponent, kopanje u UBlockMiningComponent, let, penjanje i sprint u UVoxelCharacterMovement.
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

	/** Blok pod nisanom, obris, napad i desni klik */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	UBlockInteractionComponent* InteractionComponent;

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

	/** Index trenutno selektiranog itema u listi */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	int32 SelectedItemIndex;

	/** Polje inventara odabranog predmeta (traka je u poljima 27-35) */
	int32 GetSelectedSlotIndex() const { return UInventoryComponent::HotbarStartIndex + SelectedItemIndex; }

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

	/** Kretanje lika (let, penjanje, sprint, unos skoka i Shifta) */
	UVoxelCharacterMovement* GetVoxelMovement() const;

	/** Leti li igrac (Minecraft let, Docs/PLAN_Flying.md) */
	UFUNCTION(BlueprintCallable, Category = "Movement")
	bool IsCreativeFlying() const;

	/** Ukljuci/iskljuci let; ukljucivanje trazi voxel.fly.allow 1 i da igrac ne pliva */
	void SetCreativeFlying(bool bFly);

	/** Trci li igrac (uvjet za sprint-hit knockback) */
	bool IsSprinting() const;

	/** Prekini sprint (sprint-hit, napinjanje luka) */
	void StopSprint();

	/** Drzi li igrac Shift (Minecraftov isSecondaryUseActive: predmet u ruci preskace desni klik bloka) */
	bool IsSecondaryUseActive() const;

	/** Komponenta kopanja (snimka performansi cita kopa li lik) */
	UBlockMiningComponent* GetMiningComponent() const { return MiningComponent; }

	/** Blok pod nisanom, napad i desni klik */
	UBlockInteractionComponent* GetInteractionComponent() const { return InteractionComponent; }

	/** Obrub bloka pod nisanom */
	UBlockOutlineComponent* GetBlockOutlineComponent() const { return BlockOutlineComponent; }

	/** Ruka: zamah i zvuk pogotka */
	UFirstPersonArmComponent* GetFirstPersonArmComponent() const { return FirstPersonArmComponent; }

	/** Luk (Docs/PLAN_Bow.md) */
	UBowComponent* GetBowComponent() const { return BowComponent; }

protected:
	virtual void BeginPlay() override;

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

	/** Glatko FOV prema x1.1 u letu (vanilla: pola razlike po ticku) */
	void UpdateFlyFieldOfView(float DeltaTime);

	void StartSprint();

	/** Lijeva tipka: komponenta interakcije */
	void StartAttack();
	void StopAttack();

	/** Desna tipka: komponenta interakcije */
	void OnInteractPressed();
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
	/** Registar blokova i predmeta: dohvaca se jednom, u BeginPlay */
	UPROPERTY(Transient)
	TObjectPtr<class UBlockRegistry> Registry;

	/** Vrijeme zadnjeg pogotka (prozor nepovredivosti) */
	float LastHurtTime = -1000.0f;
};
