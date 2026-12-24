// <wtl> HorizontalJetpack: hold Left Shift while the jetpack is firing to thrust along WASD. Author: watchthelight
// Keeps the build folder path out of the DLL (check messages embed __FILE__).
#line 4 "HorizontalJetpackModule.cpp"
#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"
#include "Curves/CurveFloat.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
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
		UE_LOG(LogHorizontalJetpack, Display, TEXT("Horizontal Jetpack 1.4.0 loaded: MaxSpeed %.0f cm/s, Acceleration %.0f cm/s2"), MaxSpeed, Acceleration);
	}

	virtual void ShutdownModule() override { FWorldDelegates::OnWorldPreActorTick.Remove(TickHandle); RestoreFallLimit(); }

private:
	// Speeds are in Unreal units: 100 = 1 metre per second.
	// 0 = no limit: the player keeps accelerating for as long as the jetpack fires.
	float MaxSpeed = 0.f;
	float Acceleration = 2000.f;
	// Climb rate while the jetpack fires without Shift. 0 = the game's own climb limit and terminal velocity.
	float VerticalAcceleration = 2000.f;
	bool bClimbing = false;
	bool bClimbingDown = false;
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
	// One flight of one player: the downward speed when the jetpack last fired, and the curve that stands in for the game's.
	struct FFall { double SpeedAtFire = 0.0; TStrongObjectPtr<UCurveFloat> Curve; TWeakObjectPtr<UCurveFloat> Previous; float Damage = 0.f; float GameDamage = 0.f; bool bDived = false; bool bSlide = false; bool bLanded = false; double LandedAt = 0.0; };
	TMap<TWeakObjectPtr<ACharacter>, FFall> Falls;
	struct FRemoteFlight { double LastFlying = 0.0; bool bAcceptedBefore = false; bool bIgnoredBefore = false; };
	TMap<TWeakObjectPtr<UCharacterMovementComponent>, FRemoteFlight> RemoteFlights;
	bool bLoggedFuels = false;

	void LoadConfig()
	{
		IFileManager& Files = IFileManager::Get();
		if (!Files.FileExists(*ConfigPath))
		{
			FFileHelper::SaveStringToFile(TEXT("; Horizontal Jetpack. 100 = 1 m/s. Acceleration is for packaged liquid biofuel; other fuels scale from it by their thrust. MaxSpeed=0 means no speed limit. Changes apply within two seconds, no restart needed.\r\nMaxSpeed=0\r\nAcceleration=2000\r\n; Climb acceleration with Space alone. 0 = the game's own climb limit and terminal velocity.\r\nVerticalAcceleration=2000\r\n"), *ConfigPath);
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
			if (Movement) { UpdateFallDamage(Character, Movement->bWantsToCrouch); }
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

	// Firing the jetpack resets the fall. The game takes damage from the landing speed, so while a player who has fired is
	// in the air its damage curve is replaced by a flat one: the damage for the speed gained since the jetpack last fired.
	// A dive (firing with C) does not reset the fall, so it hurts, unless it ends in a slide: crouch held and enough speed
	// along the ground. The game takes the damage before the slide starts, so the slide has to be predicted.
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
			if (Fall && FPlatformTime::Seconds() - Fall->LandedAt > 0.1)
			{
				if (Fall->GameDamage > 0.f) { UE_LOG(LogHorizontalJetpack, Display, TEXT("Landed: fall damage %.0f, without the mod %.0f, dived %d, slide expected %d, sliding %d"), Fall->Damage, Fall->GameDamage, Fall->bDived, Fall->bSlide, IsSliding(Character)); }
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
				Fall->Previous = Cast<UCurveFloat>(Override->GetObjectPropertyValue_InContainer(Character));
				Fall->Curve.Reset(NewObject<UCurveFloat>(GetTransientPackage()));
				Override->SetObjectPropertyValue_InContainer(Character, Fall->Curve.Get());
			}
			if (!bDown) { Fall->SpeedAtFire = Down; }
			Fall->bDived = bDown;
		}
		if (!Fall) { return; }
		// Slower than at the last firing (a bounce, a climb): the fall starts again from here.
		Fall->SpeedAtFire = FMath::Min(Fall->SpeedAtFire, Down);
		const UCurveFloat* Game = Fall->Previous.IsValid() ? Fall->Previous.Get() : Cast<UCurveFloat>(Default->GetObjectPropertyValue_InContainer(Character));
		if (!Game) { return; }
		Fall->bSlide = Fall->bDived && (bDown || Movement->bWantsToCrouch) && Movement->Velocity.Size2D() >= 600.0;
		Fall->Damage = Fall->bSlide ? 0.f : DamageAt(Game, Down - Fall->SpeedAtFire);
		Fall->GameDamage = DamageAt(Game, Down);
		Fall->Curve->FloatCurve.Reset();
		Fall->Curve->FloatCurve.AddKey(0.f, Fall->Damage);
	}

	void RestoreFallLimit()
	{
		if (APhysicsVolume* Volume = FallVolume.Get()) { Volume->TerminalVelocity = FallVolumeLimit; }
		FallVolume.Reset();
	}

	// Vertical movement of the local player: no terminal velocity while airborne with a jetpack, and no climb limit
	// while it fires without Shift. With Shift the game's own climb is kept, so the player can fly level.
	void UpdateVertical(const ACharacter* Character, UCharacterMovementComponent* Movement, bool bShift, bool bDown, float DeltaSeconds)
	{
		const UObject* Worn = Movement->IsFalling() ? FindJetpack(Character, false) : nullptr;
		APhysicsVolume* Volume = Worn && VerticalAcceleration > 0.f ? Movement->GetPhysicsVolume() : nullptr;
		if (FallVolume.Get() != Volume)
		{
			RestoreFallLimit();
			if (Volume) { FallVolume = Volume; FallVolumeLimit = Volume->TerminalVelocity; Volume->TerminalVelocity = 1.0e6f; }
		}
		const double Vertical = Movement->Velocity.Z;
		if (Worn) { FallPeak = FMath::Min(FallPeak, Vertical); }
		else
		{
			if (ClimbPeak > 500.0 || FallPeak < -3000.0) { UE_LOG(LogHorizontalJetpack, Display, TEXT("Flight: fastest climb %.0f, fastest fall %.0f cm/s"), ClimbPeak, -FallPeak); }
			ClimbPeak = FallPeak = 0.0;
		}
		if (!Worn || (!bDown && (bShift || VerticalAcceleration <= 0.f)) || !FindJetpack(Character, true)) { bClimbing = false; ClimbPeak = FMath::Max(ClimbPeak, Worn ? Vertical : 0.0); return; }

		// The game damps the climb each frame, so continue from the speed set last frame. A large drop means the
		// player hit something: start again from the real speed.
		const double Sign = bDown ? -1.0 : 1.0;
		const double Rate = VerticalAcceleration > 0.f ? VerticalAcceleration : Acceleration;
		const bool bBlocked = !bClimbing || bClimbingDown != bDown || Sign * (ClimbVelocity - Vertical) > FMath::Max(500.0, FMath::Abs(ClimbVelocity) * 0.25);
		const double Next = (bBlocked ? Vertical : ClimbVelocity) + Sign * Rate * CurrentFuelScale(Worn).Acceleration * FMath::Min(DeltaSeconds, 0.1f);
		// C pushes down against the jetpack's own lift, which the game has already added to the speed.
		ClimbVelocity = bDown ? FMath::Min(Vertical, Next) : FMath::Max(Vertical, Next);
		bClimbingDown = bDown;
		bClimbing = true;
		Movement->Velocity.Z = ClimbVelocity;
		ClimbPeak = FMath::Max(ClimbPeak, ClimbVelocity);
	}

	void OnTick(UWorld* World, ELevelTick TickType, float DeltaSeconds)
	{
		if (!World || !World->IsGameWorld() || TickType == LEVELTICK_PauseTick || DeltaSeconds <= 0.f) { return; }
		for (auto It = Falls.CreateIterator(); It; ++It) { if (!It.Key().IsValid()) { It.RemoveCurrent(); } }
		if (World->GetNetMode() == NM_ListenServer) { AcceptRemoteFlight(World); }

		const double Now = FPlatformTime::Seconds();
		if (Now >= NextConfigCheck) { NextConfigCheck = Now + 2.0; LoadConfig(); }

		APlayerController* Controller = GEngine ? GEngine->GetFirstLocalPlayerController(World) : nullptr;
		ACharacter* Character = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
		UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
		if (!Movement) { bBoosting = bClimbing = false; RestoreFallLimit(); return; }
		UpdateVertical(Character, Movement, Controller->IsInputKeyDown(EKeys::LeftShift), Controller->IsInputKeyDown(EKeys::C), DeltaSeconds);
		UpdateFallDamage(Character, Controller->IsInputKeyDown(EKeys::C));

		const float Speed = static_cast<float>(Movement->Velocity.Size2D());
		const UObject* JetPack = Movement->IsFalling() && Controller->IsInputKeyDown(EKeys::LeftShift) ? FindJetpack(Character, true) : nullptr;
		if (!JetPack) { EndBoost(Speed); return; }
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
