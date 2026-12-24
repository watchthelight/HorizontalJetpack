// <wtl> HorizontalJetpack: fly with the jetpack: Space up, C down, both to hover, Shift + WASD sideways. Author: watchthelight
// Keeps the build folder path out of the DLL (check messages embed __FILE__).
#line 4 "HorizontalJetpackModule.cpp"
#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"
#include "Curves/CurveFloat.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PhysicsVolume.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogHorizontalJetpack, Log, All);

class FHorizontalJetpackModule final : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		ConfigPath = FPaths::ProjectDir() / TEXT("Configs/HorizontalJetpack.ini");
		LoadConfig();
		TickHandle = FWorldDelegates::OnWorldPreActorTick.AddRaw(this, &FHorizontalJetpackModule::OnTick);
		UE_LOG(LogHorizontalJetpack, Display, TEXT("Horizontal Jetpack 1.7.0 loaded: MaxSpeed %.0f cm/s, Acceleration %.0f cm/s2"), MaxSpeed, Acceleration);
	}

	virtual void ShutdownModule() override { FWorldDelegates::OnWorldPreActorTick.Remove(TickHandle); RestoreFallLimit(); }

private:
	// Speeds are in Unreal units: 100 = 1 metre per second.
	// 0 = no limit: the player keeps accelerating for as long as the jetpack fires.
	float MaxSpeed = 0.f;
	float Acceleration = 2000.f;
	// Climb rate with Space. 0 = the game's own climb limit and terminal velocity.
	float VerticalAcceleration = 2000.f;
	enum class EVertical : uint8 { None, Up, Down, Hover, Coast };
	EVertical LastMode = EVertical::None;
	double HoverHeight = 0.0;
	bool bHoverHeight = false;
	// Flying starts when the player fires the jetpack with Space, or presses Shift + C in the air, and lasts until they land.
	bool bFlying = false;
	double LastPress = 0.0;
	TWeakObjectPtr<const UObject> PressJetpack;
	TWeakObjectPtr<const UInputAction> PressAction;
	double ClimbVelocity = 0.0;
	double ClimbPeak = 0.0;
	double FallPeak = 0.0;
	TWeakObjectPtr<APhysicsVolume> FallVolume;
	float FallVolumeLimit = 0.f;
	FString ConfigPath;
	FDateTime ConfigStamp = FDateTime::MinValue();
	double NextConfigCheck = 0.0;
	FDelegateHandle TickHandle;
	bool bBoosting = false;
	bool bWarnedReflection = false;
	double BoostStart = 0.0;
	float BoostStartSpeed = 0.f;
	float BoostPeakSpeed = 0.f;
	float BoostAngle = 0.f;
	FString BoostFuel;
	// One flight of one player: the landing speeds, and the damage curve that stands in for the game's.
	struct FFall { TStrongObjectPtr<UCurveFloat> Curve; TWeakObjectPtr<UCurveFloat> Previous; float Damage = 0.f; float GameDamage = 0.f; bool bDived = false; bool bSlide = false; bool bLanded = false; bool bCarried = false; double BaseBefore = 0.0; double LandedAt = 0.0; double Down = 0.0; double Along = 0.0; double Highest = 0.0; double Drop = 0.0; };
	// A landing less than 10 m below the highest point of the flight never hurts, so hops between slides are safe. Above
	// that, 5 m/s of the landing speed is forgiven.
	static constexpr double SafeDrop = 1000.0;
	static constexpr double ForgivenSpeed = 500.0;
	TMap<TWeakObjectPtr<ACharacter>, FFall> Falls;
	struct FRemoteFlight { double LastFlying = 0.0; bool bAcceptedBefore = false; bool bIgnoredBefore = false; };
	TMap<TWeakObjectPtr<UCharacterMovementComponent>, FRemoteFlight> RemoteFlights;
	bool bLoggedFuels = false;
	// Fuel of one jetpack at the last frame, to give back part of what hovering burned.
	static constexpr float HoverFuelShare = 0.25f;
	struct FTank { float Fuel = 0.f; bool bHovered = false; float Used = 0.f; float Saved = 0.f; double SampleTime = 0.0; double SampleHeight = 0.0; bool bLevel = false; };
	TMap<TWeakObjectPtr<const UObject>, FTank> Tanks;

	void LoadConfig()
	{
		IFileManager& Files = IFileManager::Get();
		if (!Files.FileExists(*ConfigPath))
		{
			FFileHelper::SaveStringToFile(TEXT("; Horizontal Jetpack. 100 = 1 m/s. Acceleration is for packaged liquid biofuel; other fuels scale from it by their thrust. MaxSpeed=0 means no speed limit. Changes apply within two seconds, no restart needed.\r\nMaxSpeed=0\r\nAcceleration=2000\r\n; Climb acceleration with Space. 0 = the game's own climb limit and terminal velocity.\r\nVerticalAcceleration=2000\r\n"), *ConfigPath);
		}
		const FDateTime Stamp = Files.GetTimeStamp(*ConfigPath);
		if (Stamp == ConfigStamp) { return; }
		ConfigStamp = Stamp;
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *ConfigPath)) { return; }
		float Value = 0.f;
		if (FParse::Value(*Text, TEXT("\nMaxSpeed="), Value) && FMath::IsFinite(Value)) { MaxSpeed = FMath::Max(Value, 0.f); }
		if (FParse::Value(*Text, TEXT("\nVerticalAcceleration="), Value) && FMath::IsFinite(Value)) { VerticalAcceleration = FMath::Clamp(Value, 0.f, 50000.f); }
		if (FParse::Value(*Text, TEXT("\nAcceleration="), Value) && FMath::IsFinite(Value)) { Acceleration = FMath::Clamp(Value, 0.f, 50000.f); }
		UE_LOG(LogHorizontalJetpack, Display, TEXT("Config: MaxSpeed %.0f, Acceleration %.0f, VerticalAcceleration %.0f"), MaxSpeed, Acceleration, VerticalAcceleration);
	}

	struct FFuelScale { float Acceleration = 1.f; FString Name = TEXT("unknown fuel"); };

	// The game's own thrust power for a fuel, relative to packaged liquid biofuel (5000).
	static FFuelScale ReadFuelScale(const UObject* Fuel)
	{
		FFuelScale Scale;
		if (!IsValid(Fuel)) { return Scale; }
		Scale.Name = Fuel->GetName();
		const FFloatProperty* Thrust = FindFProperty<FFloatProperty>(Fuel->GetClass(), TEXT("mThrustPower"));
		if (Thrust) { Scale.Acceleration = FMath::Clamp(Thrust->GetPropertyValue_InContainer(Fuel) / 5000.f, 0.1f, 5.f); }
		return Scale;
	}

	// Scale of the fuel in the tank right now. The first call logs every fuel the jetpack knows.
	FFuelScale CurrentFuelScale(const UObject* JetPack)
	{
		const FArrayProperty* Fuels = FindFProperty<FArrayProperty>(JetPack->GetClass(), TEXT("mAllowedFuelTypes"));
		const FObjectPropertyBase* Inner = Fuels ? CastField<FObjectPropertyBase>(Fuels->Inner) : nullptr;
		const FIntProperty* Current = FindFProperty<FIntProperty>(JetPack->GetClass(), TEXT("mCurrentFuelType"));
		if (!Inner || !Current)
		{
			if (!bLoggedFuels) { bLoggedFuels = true; UE_LOG(LogHorizontalJetpack, Error, TEXT("Fuel fields not found; every fuel uses the base values.")); }
			return FFuelScale();
		}
		FScriptArrayHelper Array(Fuels, Fuels->ContainerPtrToValuePtr<void>(JetPack));
		if (!bLoggedFuels)
		{
			bLoggedFuels = true;
			for (int32 i = 0; i < Array.Num(); ++i)
			{
				const FFuelScale Scale = ReadFuelScale(Inner->GetObjectPropertyValue(Array.GetRawPtr(i)));
				UE_LOG(LogHorizontalJetpack, Display, TEXT("Fuel %d %s: Acceleration %.0f"), i, *Scale.Name, Acceleration * Scale.Acceleration);
			}
		}
		const int32 Index = Current->GetPropertyValue_InContainer(JetPack);
		return Array.IsValidIndex(Index) ? ReadFuelScale(Inner->GetObjectPropertyValue(Array.GetRawPtr(Index))) : FFuelScale();
	}

	// The equipped jetpack, otherwise null. With bOnlyFiring, only while it is firing.
	const UObject* FindJetpack(const ACharacter* Character, bool bOnlyFiring)
	{
		static const FName EquipmentsName(TEXT("mActiveEquipments"));
		static const FName ThrustingName(TEXT("mIsThrusting"));
		const FArrayProperty* Equipments = FindFProperty<FArrayProperty>(Character->GetClass(), EquipmentsName);
		const FObjectPropertyBase* Inner = Equipments ? CastField<FObjectPropertyBase>(Equipments->Inner) : nullptr;
		UClass* JetPackClass = FindObject<UClass>(nullptr, TEXT("/Script/FactoryGame.FGJetPack"));
		const FBoolProperty* Thrusting = JetPackClass ? FindFProperty<FBoolProperty>(JetPackClass, ThrustingName) : nullptr;
		if (!Inner || !Thrusting)
		{
			if (!bWarnedReflection)
			{
				bWarnedReflection = true;
				UE_LOG(LogHorizontalJetpack, Error, TEXT("Jetpack fields not found on %s. A game update probably renamed them; HorizontalJetpack does nothing."), *Character->GetClass()->GetName());
			}
			return nullptr;
		}
		FScriptArrayHelper Array(Equipments, Equipments->ContainerPtrToValuePtr<void>(Character));
		for (int32 i = 0; i < Array.Num(); ++i)
		{
			const UObject* Item = Inner->GetObjectPropertyValue(Array.GetRawPtr(i));
			if (IsValid(Item) && Item->IsA(JetPackClass) && (!bOnlyFiring || Thrusting->GetPropertyValue_InContainer(Item))) { return Item; }
		}
		return nullptr;
	}

	void EndBoost(float Speed)
	{
		if (!bBoosting) { return; }
		bBoosting = false;
		UE_LOG(LogHorizontalJetpack, Display, TEXT("Boost %.2f s: %.0f -> peak %.0f, end %.0f cm/s, direction %.0f deg from view, %s"), FPlatformTime::Seconds() - BoostStart, BoostStartSpeed, BoostPeakSpeed, Speed, BoostAngle, *BoostFuel);
	}

	// Host side for joined players. Their own game does the push, which the host's simulation does not know about and
	// would pull back. So the host takes a joined player's position while they fly with a jetpack, and until one second
	// after they land. A joined player without this mod flies exactly as before.
	void AcceptRemoteFlight(UWorld* World)
	{
		const double Now = FPlatformTime::Seconds();
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* Player = It->Get();
			ACharacter* Character = Player && !Player->IsLocalController() ? Cast<ACharacter>(Player->GetPawn()) : nullptr;
			UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
			if (Movement) { UpdateFallDamage(Character, Movement->bWantsToCrouch); UpdateRemoteHover(Character, Now); }
			if (Movement && Movement->IsFalling() && FindJetpack(Character, false))
			{
				if (!RemoteFlights.Contains(Movement))
				{
					RemoteFlights.Add(Movement, FRemoteFlight{ Now, Movement->bServerAcceptClientAuthoritativePosition != 0, Movement->bIgnoreClientMovementErrorChecksAndCorrection != 0 });
					Movement->bServerAcceptClientAuthoritativePosition = true;
					Movement->bIgnoreClientMovementErrorChecksAndCorrection = true;
				}
				RemoteFlights[Movement].LastFlying = Now;
			}
		}
		for (auto It = RemoteFlights.CreateIterator(); It; ++It)
		{
			UCharacterMovementComponent* Movement = It.Key().Get();
			if (Movement && Now - It.Value().LastFlying < 1.0) { continue; }
			if (Movement)
			{
				Movement->bServerAcceptClientAuthoritativePosition = It.Value().bAcceptedBefore;
				Movement->bIgnoreClientMovementErrorChecksAndCorrection = It.Value().bIgnoredBefore;
			}
			It.RemoveCurrent();
		}
	}

	static float DamageAt(const UCurveFloat* Curve, double Speed)
	{
		// The curve may be keyed on positive or negative speed; the unused side is flat.
		return FMath::Max(Curve->GetFloatValue(static_cast<float>(Speed)), Curve->GetFloatValue(static_cast<float>(-Speed)));
	}

	// 1 or 0, or -1 if the game no longer has the function.
	static int32 IsSliding(ACharacter* Character)
	{
		static const FName Name(TEXT("IsSliding"));
		UFunction* Function = Character->FindFunction(Name);
		struct { bool bResult = false; } Params;
		if (!Function || Function->ParmsSize != sizeof(Params)) { return -1; }
		Character->ProcessEvent(Function, &Params);
		return Params.bResult ? 1 : 0;
	}

	// The jetpack saves the player only by slowing them down: the damage is the game's own for the real landing speed,
	// a little softened (see SafeDrop and ForgivenSpeed). The one exception is a shallow landing that turns into a slide. The game takes the damage before the slide starts, so the slide
	// is predicted, and a flat damage curve stands in for the game's while a player who has fired is in the air.
	void UpdateFallDamage(ACharacter* Character, bool bDown)
	{
		static const FName DefaultName(TEXT("mFallDamageCurve"));
		static const FName OverrideName(TEXT("mFallDamageCurveOverride"));
		const FObjectPropertyBase* Default = FindFProperty<FObjectPropertyBase>(Character->GetClass(), DefaultName);
		const FObjectPropertyBase* Override = FindFProperty<FObjectPropertyBase>(Character->GetClass(), OverrideName);
		const UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
		if (!Default || !Override || !Movement) { return; }

		FFall* Fall = Falls.Find(Character);
		if (!Movement->IsFalling() || !FindJetpack(Character, false))
		{
			if (Fall && !Fall->bLanded)
			{
				Fall->bLanded = true;
				Fall->LandedAt = FPlatformTime::Seconds();
				if (Override->GetObjectPropertyValue_InContainer(Character) == Fall->Curve.Get()) { Override->SetObjectPropertyValue_InContainer(Character, Fall->Previous.Get()); }
			}
			if (Fall && FPlatformTime::Seconds() - Fall->LandedAt > 0.3)
			{
				if (Fall->GameDamage > 0.f) { UE_LOG(LogHorizontalJetpack, Display, TEXT("Landed: fall damage %.0f, without the mod %.0f, dived %d, slide expected %d, sliding %d, down %.0f, along %.0f cm/s, game speed at landing %.0f, drop %.0f cm"), Fall->Damage, Fall->GameDamage, Fall->bDived, Fall->bSlide, IsSliding(Character), Fall->Down, Fall->Along, Fall->BaseBefore, Fall->Drop); }
				Falls.Remove(Character);
			}
			return;
		}
		if (Fall && Fall->bLanded) { Falls.Remove(Character); Fall = nullptr; }
		const double Down = FMath::Max(0.0, -Movement->Velocity.Z);
		if (FindJetpack(Character, true))
		{
			if (!Fall)
			{
				Fall = &Falls.Add(Character);
				Fall->Highest = Character->GetActorLocation().Z;
				Fall->Previous = Cast<UCurveFloat>(Override->GetObjectPropertyValue_InContainer(Character));
				Fall->Curve.Reset(NewObject<UCurveFloat>(GetTransientPackage()));
				Override->SetObjectPropertyValue_InContainer(Character, Fall->Curve.Get());
			}
			Fall->bDived = bDown;
		}
		if (!Fall) { return; }
		Fall->Highest = FMath::Max(Fall->Highest, Character->GetActorLocation().Z);
		Fall->Drop = Fall->Highest - Character->GetActorLocation().Z;
		const UCurveFloat* Game = Fall->Previous.IsValid() ? Fall->Previous.Get() : Cast<UCurveFloat>(Default->GetObjectPropertyValue_InContainer(Character));
		if (!Game) { return; }
		// Steeper than about 63 degrees is a crash, not a slide.
		const double Along = Movement->Velocity.Size2D();
		Fall->bSlide = (bDown || Movement->bWantsToCrouch) && Along >= 600.0 && Along >= Down * 0.5;
		Fall->Down = Down;
		Fall->Along = Along;
		Fall->Damage = Fall->bSlide || Fall->Drop < SafeDrop ? 0.f : DamageAt(Game, FMath::Max(0.0, Down - ForgivenSpeed));
		Fall->GameDamage = DamageAt(Game, Down);
		Fall->Curve->FloatCurve.Reset();
		Fall->Curve->FloatCurve.AddKey(0.f, Fall->Damage);
	}

	// Hovering costs a quarter of the fuel. The game takes fuel from mCurrentFuel each frame, on the host only, so the host
	// puts three quarters of the last frame's burn back. An empty tank is left alone: that is when the game refills it.
	void UpdateHoverFuel(const UObject* Worn, bool bHovering)
	{
		static const FName FuelName(TEXT("mCurrentFuel"));
		const AActor* Item = Cast<AActor>(Worn);
		const FFloatProperty* Property = Item && Item->HasAuthority() ? FindFProperty<FFloatProperty>(Worn->GetClass(), FuelName) : nullptr;
		if (!Property) { return; }
		void* Address = Property->ContainerPtrToValuePtr<void>(const_cast<UObject*>(Worn));
		float Fuel = Property->GetPropertyValue(Address);
		FTank& Tank = Tanks.FindOrAdd(Worn);
		if (Tank.bHovered && Fuel > 0.f && Fuel < Tank.Fuel)
		{
			const float Burned = Tank.Fuel - Fuel;
			Fuel += Burned * (1.f - HoverFuelShare);
			Property->SetPropertyValue(Address, Fuel);
			Tank.Used += Burned * HoverFuelShare;
			Tank.Saved += Burned * (1.f - HoverFuelShare);
		}
		if (!bHovering && Tank.Saved > 0.f)
		{
			UE_LOG(LogHorizontalJetpack, Display, TEXT("Hover used %.3f of a tank, normal cost %.3f"), Tank.Used, Tank.Used + Tank.Saved);
			Tank.Used = Tank.Saved = 0.f;
		}
		Tank.Fuel = Fuel;
		Tank.bHovered = bHovering;
	}

	// The host cannot see a joined player's keys. Firing while the height stays the same (under 1.5 m/s) is hovering.
	void UpdateRemoteHover(const ACharacter* Character, double Now)
	{
		const UObject* Worn = FindJetpack(Character, false);
		if (!Worn) { return; }
		FTank& Tank = Tanks.FindOrAdd(Worn);
		const double Height = Character->GetActorLocation().Z;
		if (Now - Tank.SampleTime >= 0.25)
		{
			Tank.bLevel = Now - Tank.SampleTime < 1.0 && FMath::Abs(Height - Tank.SampleHeight) < 150.0 * (Now - Tank.SampleTime);
			Tank.SampleTime = Now;
			Tank.SampleHeight = Height;
		}
		UpdateHoverFuel(Worn, Tank.bLevel && FindJetpack(Character, true));
	}

	// Firing presses the jump action, which cancels the crouch, and the game starts a slide only from its own record of the
	// speed (mBaseVelocity). So keep the crouch while C is held, and hand the landing speed over once.
	static void StartSlide(UCharacterMovementComponent* Movement, FFall* Fall, bool bCrouch, bool bDiving)
	{
		if (!bCrouch) { return; }
		if (bDiving) { Movement->bWantsToCrouch = true; }
		if (!Fall || !Fall->bLanded || !Fall->bSlide) { return; }
		Movement->bWantsToCrouch = true;
		if (Fall->bCarried) { return; }
		Fall->bCarried = true;
		static const FName BaseName(TEXT("mBaseVelocity"));
		const FStructProperty* Base = FindFProperty<FStructProperty>(Movement->GetClass(), BaseName);
		if (!Base || Base->Struct != TBaseStructure<FVector>::Get()) { return; }
		FVector& Speed = *Base->ContainerPtrToValuePtr<FVector>(Movement);
		Fall->BaseBefore = Speed.Size2D();
		const FVector Direction = (Movement->Velocity.Size2D() > 1.0 ? Movement->Velocity : Speed).GetSafeNormal2D();
		if (Fall->BaseBefore < Fall->Along && !Direction.IsNearlyZero())
		{
			Speed.X = Direction.X * Fall->Along;
			Speed.Y = Direction.Y * Fall->Along;
			Movement->Velocity.X = Speed.X;
			Movement->Velocity.Y = Speed.Y;
		}
	}

	void RestoreFallLimit()
	{
		if (APhysicsVolume* Volume = FallVolume.Get()) { Volume->TerminalVelocity = FallVolumeLimit; }
		FallVolume.Reset();
	}

	// Fires the jetpack without Space: presses the input action the jetpack itself listens to, for this frame. The game then
	// handles fuel, effects and the other players as it does for a real key.
	void PressThrust(const APlayerController* Controller, const ACharacter* Character, const UObject* Worn)
	{
		if (PressJetpack.Get() != Worn || !PressAction.IsValid())
		{
			PressJetpack = Worn;
			PressAction.Reset();
			const AActor* Item = Cast<AActor>(Worn);
			for (const UInputComponent* Input : { Item ? Item->InputComponent.Get() : nullptr, Character->InputComponent.Get(), Controller->InputComponent.Get() })
			{
				const UEnhancedInputComponent* Enhanced = Cast<UEnhancedInputComponent>(Input);
				if (!Enhanced || PressAction.IsValid()) { continue; }
				for (const TUniquePtr<FEnhancedInputActionEventBinding>& Binding : Enhanced->GetActionEventBindings())
				{
					if (!Binding || !Binding->GetAction() || !Binding->IsBoundToObject(Worn)) { continue; }
					const FString Name = Binding->GetAction()->GetName();
					if (Name.Contains(TEXT("Jump")) || Name.Contains(TEXT("Thrust")) || Name.Contains(TEXT("Jet"))) { PressAction = Binding->GetAction(); break; }
				}
			}
			const bool bFound = PressAction.IsValid();
			if (!bFound) { PressAction = FindObject<UInputAction>(nullptr, TEXT("/Game/FactoryGame/Inputs/Player/Movement/IA_Jump.IA_Jump")); }
			UE_LOG(LogHorizontalJetpack, Display, TEXT("Thrust action: %s (%s)"), PressAction.IsValid() ? *PressAction->GetName() : TEXT("none"), bFound ? TEXT("bound by the jetpack") : TEXT("fallback"));
		}
		UEnhancedInputLocalPlayerSubsystem* Input = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Controller->GetLocalPlayer());
		if (Input && PressAction.IsValid())
		{
			Input->InjectInputForAction(PressAction.Get(), FInputActionValue(true), {}, {});
			LastPress = FPlatformTime::Seconds();
		}
	}

	// Vertical movement of the local player. There is no terminal velocity while airborne with a jetpack. While it fires,
	// the mode decides the vertical speed, and the lift the game adds each frame is dropped.
	void UpdateVertical(const ACharacter* Character, UCharacterMovementComponent* Movement, EVertical Mode, float DeltaSeconds)
	{
		const UObject* Worn = Movement->IsFalling() ? FindJetpack(Character, false) : nullptr;
		APhysicsVolume* Volume = Worn && VerticalAcceleration > 0.f ? Movement->GetPhysicsVolume() : nullptr;
		if (FallVolume.Get() != Volume)
		{
			RestoreFallLimit();
			if (Volume) { FallVolume = Volume; FallVolumeLimit = Volume->TerminalVelocity; Volume->TerminalVelocity = 1.0e6f; }
		}
		const double Vertical = Movement->Velocity.Z;
		if (Worn) { FallPeak = FMath::Min(FallPeak, Vertical); ClimbPeak = FMath::Max(ClimbPeak, Vertical); }
		else
		{
			if (ClimbPeak > 500.0 || FallPeak < -3000.0) { UE_LOG(LogHorizontalJetpack, Display, TEXT("Flight: fastest climb %.0f, fastest fall %.0f cm/s"), ClimbPeak, -FallPeak); }
			ClimbPeak = FallPeak = 0.0;
		}
		if (!Worn || (Mode == EVertical::Up && VerticalAcceleration <= 0.f) || !FindJetpack(Character, true)) { Mode = EVertical::None; }
		if (Mode != EVertical::Hover) { bHoverHeight = false; }
		if (Mode != LastMode && Mode != EVertical::None)
		{
			static const TCHAR* Names[] = { TEXT("none"), TEXT("up"), TEXT("down"), TEXT("hover"), TEXT("sideways only") };
			UE_LOG(LogHorizontalJetpack, Display, TEXT("Thrust %s, vertical speed %.0f cm/s, height %.0f"), Names[static_cast<uint8>(Mode)], Vertical, Character->GetActorLocation().Z);
		}
		const EVertical Previous = LastMode;
		LastMode = Mode;
		if (Mode == EVertical::None) { return; }

		const double Delta = FMath::Min(DeltaSeconds, 0.1f);
		const double Step = (VerticalAcceleration > 0.f ? VerticalAcceleration : Acceleration) * CurrentFuelScale(Worn).Acceleration * Delta;
		// Continue from the speed set last frame, because the game changes it in between. A large difference means the
		// player hit something: start again from the real speed.
		const double Limit = FMath::Max(500.0, FMath::Abs(ClimbVelocity) * 0.25);
		const bool bBlocked = Previous == EVertical::None || (Mode == EVertical::Up ? ClimbVelocity - Vertical > Limit : Mode == EVertical::Down ? Vertical - ClimbVelocity > Limit : FMath::Abs(Vertical - ClimbVelocity) > Limit);
		const double From = bBlocked ? Vertical : ClimbVelocity;
		switch (Mode)
		{
		case EVertical::Up: ClimbVelocity = FMath::Max(Vertical, From + Step); break;
		case EVertical::Down: ClimbVelocity = FMath::Min(Vertical, From - Step); break;
		case EVertical::Coast: ClimbVelocity = From + Movement->GetGravityZ() * Delta; break;
		default:
		{
			// Hover: brake to a stop at twice the climb rate, then hold that height.
			const double Height = Character->GetActorLocation().Z;
			ClimbVelocity = From > 0.0 ? FMath::Max(0.0, From - 2.0 * Step) : FMath::Min(0.0, From + 2.0 * Step);
			if (bHoverHeight && FMath::Abs(HoverHeight - Height) > 100.0) { bHoverHeight = false; }
			if (!bHoverHeight && FMath::Abs(ClimbVelocity) < 1.0) { bHoverHeight = true; HoverHeight = Height; }
			if (bHoverHeight) { ClimbVelocity = 0.0; Movement->Velocity.Z = (HoverHeight - Height) * 5.0; return; }
		}
		}
		Movement->Velocity.Z = ClimbVelocity;
	}

	void OnTick(UWorld* World, ELevelTick TickType, float DeltaSeconds)
	{
		if (!World || !World->IsGameWorld() || TickType == LEVELTICK_PauseTick || DeltaSeconds <= 0.f) { return; }
		for (auto It = Falls.CreateIterator(); It; ++It) { if (!It.Key().IsValid()) { It.RemoveCurrent(); } }
		for (auto It = Tanks.CreateIterator(); It; ++It) { if (!It.Key().IsValid()) { It.RemoveCurrent(); } }
		if (World->GetNetMode() == NM_ListenServer) { AcceptRemoteFlight(World); }

		const double Now = FPlatformTime::Seconds();
		if (Now >= NextConfigCheck) { NextConfigCheck = Now + 2.0; LoadConfig(); }

		APlayerController* Controller = GEngine ? GEngine->GetFirstLocalPlayerController(World) : nullptr;
		ACharacter* Character = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
		UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
		if (!Movement) { bBoosting = bFlying = false; LastMode = EVertical::None; RestoreFallLimit(); return; }
		const bool bSpace = Controller->IsInputKeyDown(EKeys::SpaceBar);
		const bool bC = Controller->IsInputKeyDown(EKeys::C);
		const bool bSideways = Controller->IsInputKeyDown(EKeys::LeftShift);
		const UObject* Worn = Movement->IsFalling() ? FindJetpack(Character, false) : nullptr;
		const UObject* JetPack = Worn ? FindJetpack(Character, true) : nullptr;
		if (!Worn) { bFlying = false; }
		// Shift + C starts it too, for hops between slides. Shift alone does not, because it is also the sprint key.
		else if (JetPack || (bC && bSideways)) { bFlying = true; }
		if (bFlying && !bSpace && (bC || bSideways)) { PressThrust(Controller, Character, Worn); }

		// Firing with none of our keys and without our press means the jump key is not Space: treat it as Space.
		const bool bUp = bSpace || Now - LastPress > 0.2;
		const EVertical Mode = !JetPack ? EVertical::None : bUp ? (bC ? EVertical::Hover : EVertical::Up) : bC ? EVertical::Down : EVertical::Coast;
		UpdateVertical(Character, Movement, Mode, DeltaSeconds);
		if (const UObject* Tank = FindJetpack(Character, false)) { UpdateHoverFuel(Tank, Mode == EVertical::Hover); }
		UpdateFallDamage(Character, bC && !bUp);
		StartSlide(Movement, Falls.Find(Character), bC && !bSpace, Mode == EVertical::Down);

		const float Speed = static_cast<float>(Movement->Velocity.Size2D());
		if (!JetPack || !bSideways) { EndBoost(Speed); return; }
		const FFuelScale Fuel = CurrentFuelScale(JetPack);

		// WASD, relative to the view (the component's acceleration is the movement input). No key held: push where the camera looks.
		FVector Direction = Movement->GetCurrentAcceleration().GetSafeNormal2D();
		if (Direction.IsNearlyZero()) { Direction = FRotator(0.f, Controller->GetControlRotation().Yaw, 0.f).Vector(); }

		FVector Horizontal(Movement->Velocity.X, Movement->Velocity.Y, 0.0);
		const double Before = Horizontal.Size();
		Horizontal += Direction * Acceleration * Fuel.Acceleration * FMath::Min(DeltaSeconds, 0.1f);
		// Optional limit from the config. It never slows the player down: speed above it is kept, only turned.
		if (MaxSpeed > 0.f) { Horizontal = Horizontal.GetClampedToMaxSize(FMath::Max<double>(MaxSpeed, Before)); }
		Movement->Velocity.X = Horizontal.X;
		Movement->Velocity.Y = Horizontal.Y;

		if (!bBoosting) { bBoosting = true; BoostStart = Now; BoostStartSpeed = Speed; BoostPeakSpeed = Speed; }
		BoostFuel = Fuel.Name;
		// Angle between the view and the push, for the log: 0 forward, 90 right, 180 back, -90 left.
		BoostAngle = static_cast<float>(FRotator::NormalizeAxis(Direction.Rotation().Yaw - Controller->GetControlRotation().Yaw));
		BoostPeakSpeed = FMath::Max(BoostPeakSpeed, Speed);
	}
};

IMPLEMENT_MODULE(FHorizontalJetpackModule, HorizontalJetpack)
