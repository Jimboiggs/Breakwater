#include "BWPlayerController.h"
#include "Breakwater.h"
#include "BWAssets.h"
#include "BWCareer.h"
#include "BWEffects.h"
#include "BWGameMode.h"
#include "BWHud.h"
#include "BWMenu.h"
#include "BWOnline.h"
#include "BWPlayerCharacter.h"
#include "BWQuad.h"
#include "BWReplay.h"
#include "BWRoyale.h"
#include "BWSettings.h"
#include "BWSpeedTest.h"
#include "BWStory.h"
#include "BWWeather.h"
#include "BWYard.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Framework/Application/SlateApplication.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/PackageName.h"

ABWPlayerController::ABWPlayerController()
{
	bAutoManageActiveCameraTarget = false;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void ABWPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (IsAway()) { return; }

	FBWOnline::Watch();
	bArrived = true;
	if (IsGuest())
	{
		// The host's idea of what we are looking at would only get in the way.
		if (PlayerCameraManager) { PlayerCameraManager->bClientSimulatingViewTarget = true; }
		ServerArrive(FBWOnline::MyName());
		ABWEffects::Get(this);
	}
	else if (PlayerState) { PlayerState->SetPlayerName(GetNetMode() == NM_Standalone ? FString(TEXT("You")) : FBWOnline::MyName()); }
	if (UBWSettings* Settings = UBWSettings::Get())
	{
		if (!Settings->bDetected)
		{
			Settings->DetectPreset();
			Settings->SaveSettings();
		}
		Settings->ApplyDisplay();
		Settings->ApplyLook();
		Settings->ApplyVolume(this);
	}

	FreeCamera = GetWorld()->SpawnActor<ACameraActor>();
	Replay = GetWorld()->SpawnActor<ABWReplay>();
	Weather = GetWorld()->SpawnActor<ABWWeather>();
	if (FreeCamera)
	{
		FreeCamera->GetCameraComponent()->SetConstraintAspectRatio(false);
		SetViewTarget(FreeCamera);
	}

	if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
	{
		Hud = SNew(SBWHud).Owner(this);
		Menu = SNew(SBWMenu).Owner(this);
		Viewport->AddViewportWidgetContent(Hud.ToSharedRef(), 5);
		Viewport->AddViewportWidgetContent(Menu.ToSharedRef(), 10);
	}
	UBWSettings* Settings = UBWSettings::Get();
	if (IsGuest()) { ShowMenu((int32)EBWMenuPage::Waiting); }
	else if (Settings && Settings->bStartOnLoad)
	{
		// We came here from the menu on another map, so go straight in.
		Settings->bStartOnLoad = false;
		bAutoStart = true;
		ShowMenu((int32)EBWMenuPage::Loading);
	}
	else { ShowMenu((int32)EBWMenuPage::Main); }
}

void ABWPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	Test.Reset();
	if (!IsAway()) { KeepCareer(); }
	if (UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
	{
		if (Hud) { Viewport->RemoveViewportWidgetContent(Hud.ToSharedRef()); }
		if (Menu) { Viewport->RemoveViewportWidgetContent(Menu.ToSharedRef()); }
	}
	Hud.Reset();
	Menu.Reset();
	Super::EndPlay(Reason);
}

// ---------------------------------------------------------------- input

void ABWPlayerController::BuildInput()
{
	// Actions and bindings are made here rather than as assets, so every control is visible in one place.
	auto Make = [this](const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* Action = NewObject<UInputAction>(this, Name);
		Action->ValueType = Type;
		Actions.Add(Action);
		return Action;
	};
	MoveAction = Make(TEXT("Move"), EInputActionValueType::Axis2D);
	MouseAction = Make(TEXT("LookMouse"), EInputActionValueType::Axis2D);
	PadLookAction = Make(TEXT("LookPad"), EInputActionValueType::Axis2D);
	FireAction = Make(TEXT("Fire"), EInputActionValueType::Boolean);
	AimAction = Make(TEXT("Aim"), EInputActionValueType::Boolean);
	SprintAction = Make(TEXT("Sprint"), EInputActionValueType::Boolean);
	SprintToggleAction = Make(TEXT("SprintToggle"), EInputActionValueType::Boolean);
	JumpAction = Make(TEXT("Jump"), EInputActionValueType::Boolean);
	CrouchAction = Make(TEXT("Crouch"), EInputActionValueType::Boolean);
	ReloadAction = Make(TEXT("Reload"), EInputActionValueType::Boolean);
	InteractAction = Make(TEXT("Interact"), EInputActionValueType::Boolean);
	PingAction = Make(TEXT("Ping"), EInputActionValueType::Boolean);
	MeleeAction = Make(TEXT("Melee"), EInputActionValueType::Boolean);
	for (int32 i = 0; i < (int32)EBWReward::Count; ++i) { RewardActions.Add(Make(*FString::Printf(TEXT("Reward%d"), i + 1), EInputActionValueType::Boolean)); }
	for (int32 i = 0; i < 4; ++i) { TuneActions.Add(Make(*FString::Printf(TEXT("Tune%d"), i + 1), EInputActionValueType::Boolean)); }
	NextAction = Make(TEXT("NextWeapon"), EInputActionValueType::Boolean);
	GrenadeAction = Make(TEXT("Grenade"), EInputActionValueType::Boolean);
	TacticalAction = Make(TEXT("Tactical"), EInputActionValueType::Boolean);
	for (int32 i = 0; i < BWGuns::Choice; ++i) { PickActions.Add(Make(*FString::Printf(TEXT("Weapon%d"), i + 1), EInputActionValueType::Boolean)); }
	ScoreAction = Make(TEXT("Scoreboard"), EInputActionValueType::Boolean);
	MapAction = Make(TEXT("Map"), EInputActionValueType::Boolean);
	ViewAction = Make(TEXT("View"), EInputActionValueType::Boolean);
	PauseAction = Make(TEXT("Pause"), EInputActionValueType::Boolean);

	Context = NewObject<UInputMappingContext>(this, TEXT("Controls"));
	auto Negate = [this] { return NewObject<UInputModifierNegate>(Context); };
	auto Swizzle = [this] { return NewObject<UInputModifierSwizzleAxis>(Context); };		// default order moves X into Y

	Context->MapKey(MoveAction, EKeys::W).Modifiers = { Swizzle() };
	Context->MapKey(MoveAction, EKeys::S).Modifiers = { Negate(), Swizzle() };
	Context->MapKey(MoveAction, EKeys::D);
	Context->MapKey(MoveAction, EKeys::A).Modifiers = { Negate() };
	Context->MapKey(MoveAction, EKeys::Up).Modifiers = { Swizzle() };
	Context->MapKey(MoveAction, EKeys::Down).Modifiers = { Negate(), Swizzle() };
	Context->MapKey(MoveAction, EKeys::Right);
	Context->MapKey(MoveAction, EKeys::Left).Modifiers = { Negate() };
	Context->MapKey(MoveAction, EKeys::Gamepad_Left2D);

	Context->MapKey(MouseAction, EKeys::Mouse2D);
	Context->MapKey(PadLookAction, EKeys::Gamepad_Right2D);

	Context->MapKey(FireAction, EKeys::LeftMouseButton);
	Context->MapKey(FireAction, EKeys::Gamepad_RightTrigger);
	Context->MapKey(AimAction, EKeys::RightMouseButton);
	Context->MapKey(AimAction, EKeys::Gamepad_LeftTrigger);
	Context->MapKey(SprintAction, EKeys::LeftShift);
	Context->MapKey(SprintToggleAction, EKeys::Gamepad_LeftThumbstick);
	Context->MapKey(JumpAction, EKeys::SpaceBar);
	Context->MapKey(JumpAction, EKeys::Gamepad_FaceButton_Bottom);
	Context->MapKey(CrouchAction, EKeys::C);
	Context->MapKey(CrouchAction, EKeys::LeftControl);
	Context->MapKey(CrouchAction, EKeys::Gamepad_FaceButton_Right);
	Context->MapKey(ReloadAction, EKeys::R);
	Context->MapKey(ReloadAction, EKeys::Gamepad_FaceButton_Left);
	Context->MapKey(MeleeAction, EKeys::MiddleMouseButton);
	Context->MapKey(MeleeAction, EKeys::Gamepad_RightThumbstick);
	const FKey Calls[] = { EKeys::Z, EKeys::X, EKeys::V };
	const FKey PadCalls[] = { EKeys::Gamepad_DPad_Right, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_DPad_Down };
	static_assert(UE_ARRAY_COUNT(Calls) == (int32)EBWReward::Count && UE_ARRAY_COUNT(PadCalls) == (int32)EBWReward::Count, "one key for each reward");
	for (int32 i = 0; i < RewardActions.Num(); ++i)
	{
		Context->MapKey(RewardActions[i], Calls[i]);
		Context->MapKey(RewardActions[i], PadCalls[i]);
	}
	const FKey Tunes[] = { EKeys::LeftBracket, EKeys::RightBracket, EKeys::Hyphen, EKeys::Equals };		// firing range only
	for (int32 i = 0; i < TuneActions.Num(); ++i) { Context->MapKey(TuneActions[i], Tunes[i]); }
	Context->MapKey(InteractAction, EKeys::F);
	Context->MapKey(InteractAction, EKeys::Gamepad_DPad_Up);
	Context->MapKey(PingAction, EKeys::T);		// on a controller it is the interact button, when there is nothing to interact with
	Context->MapKey(NextAction, EKeys::Q);
	Context->MapKey(NextAction, EKeys::MouseScrollDown);
	Context->MapKey(NextAction, EKeys::MouseScrollUp);
	Context->MapKey(NextAction, EKeys::Gamepad_FaceButton_Top);
	Context->MapKey(GrenadeAction, EKeys::G);
	Context->MapKey(GrenadeAction, EKeys::Gamepad_RightShoulder);
	Context->MapKey(TacticalAction, EKeys::E);
	Context->MapKey(TacticalAction, EKeys::Gamepad_LeftShoulder);
	const FKey Digits[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine, EKeys::Zero };
	static_assert(UE_ARRAY_COUNT(Digits) == BWGuns::Choice, "one number key for each gun");
	for (int32 i = 0; i < PickActions.Num(); ++i) { Context->MapKey(PickActions[i], Digits[i]); }
	Context->MapKey(ScoreAction, EKeys::Tab);
	Context->MapKey(MapAction, EKeys::M);
	Context->MapKey(ViewAction, EKeys::Gamepad_Special_Left);		// tap for the map, hold for the scoreboard
	Context->MapKey(PauseAction, EKeys::Escape);
	Context->MapKey(PauseAction, EKeys::P);
	Context->MapKey(PauseAction, EKeys::Gamepad_Special_Right);
}

void ABWPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (!Context) { BuildInput(); }
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer())) { Subsystem->AddMappingContext(Context, 0); }

	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(InputComponent);
	if (!Input) { return; }
	Input->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ABWPlayerController::OnMove);
	Input->BindAction(MouseAction, ETriggerEvent::Triggered, this, &ABWPlayerController::OnLookMouse);
	Input->BindAction(PadLookAction, ETriggerEvent::Triggered, this, &ABWPlayerController::OnLookPad);
	for (ETriggerEvent Event : { ETriggerEvent::Started, ETriggerEvent::Completed })
	{
		Input->BindAction(FireAction, Event, this, &ABWPlayerController::OnFire);
		Input->BindAction(AimAction, Event, this, &ABWPlayerController::OnAim);
		Input->BindAction(SprintAction, Event, this, &ABWPlayerController::OnSprint);
		Input->BindAction(ScoreAction, Event, this, &ABWPlayerController::OnScoreboard);
		Input->BindAction(ViewAction, Event, this, &ABWPlayerController::OnView);
		Input->BindAction(InteractAction, Event, this, &ABWPlayerController::OnInteract);
		Input->BindAction(GrenadeAction, Event, this, &ABWPlayerController::OnGear, (int32)BWSlot::Lethal);
		Input->BindAction(TacticalAction, Event, this, &ABWPlayerController::OnGear, (int32)BWSlot::Tactical);
	}
	Input->BindAction(SprintToggleAction, ETriggerEvent::Started, this, &ABWPlayerController::OnSprintToggle);
	Input->BindAction(JumpAction, ETriggerEvent::Started, this, &ABWPlayerController::OnJump);
	Input->BindAction(CrouchAction, ETriggerEvent::Started, this, &ABWPlayerController::OnCrouch);
	Input->BindAction(ReloadAction, ETriggerEvent::Started, this, &ABWPlayerController::OnReload);
	Input->BindAction(PingAction, ETriggerEvent::Started, this, &ABWPlayerController::OnPingPressed);
	Input->BindAction(MeleeAction, ETriggerEvent::Started, this, &ABWPlayerController::OnMelee);
	for (int32 i = 0; i < RewardActions.Num(); ++i) { Input->BindAction(RewardActions[i], ETriggerEvent::Started, this, &ABWPlayerController::OnReward, i); }
	for (int32 i = 0; i < TuneActions.Num(); ++i) { Input->BindAction(TuneActions[i], ETriggerEvent::Started, this, &ABWPlayerController::OnTune, i); }
	Input->BindAction(NextAction, ETriggerEvent::Started, this, &ABWPlayerController::OnNextWeapon);
	for (int32 i = 0; i < PickActions.Num(); ++i) { Input->BindAction(PickActions[i], ETriggerEvent::Started, this, &ABWPlayerController::OnPickWeapon, i); }
	Input->BindAction(MapAction, ETriggerEvent::Started, this, &ABWPlayerController::OnMap);
	Input->BindAction(PauseAction, ETriggerEvent::Started, this, &ABWPlayerController::OpenPause);
}

ABWPlayerCharacter* ABWPlayerController::GetFighter() const
{
	ABWPlayerCharacter* Fighter = Cast<ABWPlayerCharacter>(GetPawn());
	return Fighter && Fighter->IsAlive() ? Fighter : nullptr;
}

bool ABWPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	// Remember which device was touched last, so prompts and aim assist follow it.
	if (Params.Key.IsGamepadKey())
	{
		if (!Params.Key.IsAnalog() || FMath::Abs(Params.AmountDepressed) > 0.3f) { bGamepad = true; }
	}
	else if (!Params.Key.IsAnalog() || FMath::Abs(Params.AmountDepressed) > 1.f) { bGamepad = false; }
	return Super::InputKey(Params);
}

void ABWPlayerController::OnMove(const FInputActionValue& Value)
{
	const FVector2D Stick = Value.Get<FVector2D>();
	const ABWGameState* Mode = ABWGameState::Get(this);
	ABWPlayerCharacter* Fighter = GetFighter();
	if (!Fighter || !Mode || !Mode->IsPlaying() || Fighter->IsSeated()) { return; }
	if (bGamepad && Stick.Size() < 0.2f) { return; }
	const FRotator Facing(0.f, GetControlRotation().Yaw, 0.f);
	Fighter->AddMovementInput(Facing.Vector(), Stick.Y);
	Fighter->AddMovementInput(FRotationMatrix(Facing).GetUnitAxis(EAxis::Y), Stick.X);
	if (bGamepad && Stick.Y < 0.4f && Fighter->WantsSprint()) { Fighter->SetWantsSprint(false); }		// easing off the stick ends a toggled sprint
}

void ABWPlayerController::ApplyLook(float Yaw, float Pitch)
{
	const UBWSettings* Settings = UBWSettings::Get();
	ABWPlayerCharacter* Fighter = GetFighter();
	if (Settings && !Fighter && Watched.IsValid())
	{
		// Looking round whoever you are watching.
		FRotator Round = GetControlRotation();
		Round.Yaw += Yaw;
		Round.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Round.Pitch) + (Settings->bInvertLook ? -Pitch : Pitch), -60.f, 45.f);
		SetControlRotation(Round);
		if (FMath::Abs(Yaw) + FMath::Abs(Pitch) > 0.02f) { LastLookTime = GetWorld()->GetTimeSeconds(); }
		return;
	}
	if (!Fighter || !Settings) { return; }
	if (Feed.bPointing)
	{
		MovePointer(Yaw, Pitch);
		return;
	}
	if (Settings->bInvertLook) { Pitch = -Pitch; }
	if (FMath::Abs(Yaw) + FMath::Abs(Pitch) > 0.02f) { LastLookTime = GetWorld()->GetTimeSeconds(); }
	// Slow the view with the zoom so the same hand movement covers the same distance on screen.
	const float Zoom = FMath::Tan(FMath::DegreesToRadians(Fighter->GetCurrentFOV() * 0.5f)) / FMath::Tan(FMath::DegreesToRadians(Settings->FieldOfView * 0.5f));
	const float Scale = FMath::Lerp(1.f, Zoom * Settings->AimSensitivity, Fighter->GetAimAlpha()) * (1.f - 0.6f * Fighter->GetStun());
	Yaw *= Scale;
	Pitch *= Scale;
	FRotator View = GetControlRotation();
	View.Yaw += Yaw;
	View.Pitch = FMath::Clamp(FRotator::NormalizeAxis(View.Pitch) + Pitch, Fighter->IsRiding() ? -55.f : -86.f, Fighter->IsRiding() ? 20.f : 86.f);
	SetControlRotation(View);
	Fighter->AddLook(Yaw, Pitch);
}

void ABWPlayerController::OnLookMouse(const FInputActionValue& Value)
{
	const FVector2D Delta = Value.Get<FVector2D>();
	const float Sensitivity = UBWSettings::Get() ? UBWSettings::Get()->MouseSensitivity : 1.f;
	ApplyLook(Delta.X * 0.07f * Sensitivity * 2.5f * 0.4f, Delta.Y * 0.07f * Sensitivity * 2.5f * 0.4f);
}

void ABWPlayerController::OnLookPad(const FInputActionValue& Value)
{
	PadLook = Value.Get<FVector2D>();
}

float ABWPlayerController::AimAssistScale(FVector2D& OutPull, float DeltaTime)
{
	OutPull = FVector2D::ZeroVector;
	const UBWSettings* Settings = UBWSettings::Get();
	const ABWPlayerCharacter* Me = GetFighter();
	const ABWGameState* Mode = ABWGameState::Get(this);
	if (!Settings || !Settings->bAimAssist || !Me || !Mode || Me->IsRiding()) { return 1.f; }

	const FVector Eye = PlayerCameraManager->GetCameraLocation();
	const FRotator View = GetControlRotation();
	const ABWCharacter* Best = nullptr;
	float BestAngle = 100.f;
	float BestCone = 1.f;
	for (const ABWCharacter* Other : Mode->GetFighters())
	{
		if (!Other || !Other->IsEnemyOf(Me) || !Other->IsAlive()) { continue; }
		const FVector To = Other->GetChestLocation() - Eye;
		const float Distance = To.Size();
		if (Distance > 4500.f) { continue; }
		const float Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(View.Vector().Dot(To / FMath::Max(Distance, 1.f)), -1.f, 1.f)));
		const float Cone = FMath::RadiansToDegrees(FMath::Atan(75.f / FMath::Max(Distance, 100.f))) + 1.4f;
		if (Angle > Cone || Angle > BestAngle) { continue; }
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, Other->GetChestLocation(), ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(BWAssist), false, Me)) && Hit.GetActor() != Other) { continue; }
		if (Mode->IsSmokeBetween(Eye, Other->GetChestLocation())) { continue; }		// it can't see through smoke either
		Best = Other;
		BestAngle = Angle;
		BestCone = Cone;
	}
	if (!Best) { return 1.f; }

	const float Strength = 1.f - FMath::Square(BestAngle / BestCone);
	// Follow a fraction of the target's own sideways motion, only while the player is doing something with the sticks.
	const FVector To = Best->GetChestLocation() - Eye;
	const FVector Relative = Best->GetVelocity() - Me->GetVelocity();
	const FRotator Now = To.Rotation();
	const FRotator Soon = (To + Relative * DeltaTime).Rotation();
	const FRotator Shift = (Soon - Now).GetNormalized();
	if (PadLook.Size() > 0.15f || Me->GetVelocity().Size2D() > 60.f) { OutPull = FVector2D(Shift.Yaw, Shift.Pitch) * 0.45f * Strength; }
	return FMath::Lerp(1.f, Me->GetAimAlpha() > 0.5f ? 0.48f : 0.62f, Strength);
}

void ABWPlayerController::OnFire(const FInputActionValue& Value)
{
	const ABWGameState* Mode = ABWGameState::Get(this);
	if (Feed.bPointing)
	{
		if (Value.Get<bool>()) { StopPointing(true); }
		return;
	}
	if (Value.Get<bool>()) { Feed.bMap = false; }		// fighting puts the map away
	if (Value.Get<bool>() && !GetFighter() && Feed.bDead && !IsWatchingReplay()) { Watch(1); }
	if (ABWPlayerCharacter* Fighter = GetFighter()) { Fighter->SetTrigger(Value.Get<bool>() && Mode && Mode->IsPlaying() && !Fighter->IsRiding()); }
}

void ABWPlayerController::OnAim(const FInputActionValue& Value)
{
	const UBWSettings* Settings = UBWSettings::Get();
	const bool bPressed = Value.Get<bool>();
	if (bPressed && Feed.bPointing)
	{
		StopPointing(false);
		return;
	}
	if (bPressed) { Feed.bMap = false; }
	if (bPressed && !GetFighter() && Feed.bDead && !IsWatchingReplay()) { Watch(-1); }
	if (Settings && Settings->bToggleAim && !bGamepad)
	{
		if (bPressed) { bAimHeld = !bAimHeld; }
	}
	else { bAimHeld = bPressed; }
	if (ABWPlayerCharacter* Fighter = GetFighter(); Fighter && !Fighter->IsRiding())
	{
		Fighter->SetAiming(bAimHeld);
		if (bAimHeld)
		{
			if (bGamepad) { Fighter->SetWantsSprint(false); }
			if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->Play2D(this, Assets->AimIn, 0.35f); }
		}
	}
}

void ABWPlayerController::OnSprint(const FInputActionValue& Value)
{
	if (ABWPlayerCharacter* Fighter = GetFighter())
	{
		if (Value.Get<bool>() && Fighter->IsCrouched() && !Fighter->IsSliding()) { Fighter->PressCrouch(); }
		Fighter->SetWantsSprint(Value.Get<bool>());
	}
}

void ABWPlayerController::OnSprintToggle()
{
	if (ABWPlayerCharacter* Fighter = GetFighter())
	{
		if (Fighter->IsCrouched() && !Fighter->IsSliding()) { Fighter->PressCrouch(); }
		Fighter->SetWantsSprint(!Fighter->WantsSprint());
	}
}

void ABWPlayerController::OnJump()
{
	const ABWGameState* Mode = ABWGameState::Get(this);
	if (IsWatchingReplay() || bReplayDue)
	{
		StopReplay(true);
		return;
	}
	if (ABWPlayerCharacter* Fighter = GetFighter())
	{
		if (Mode && Mode->IsPlaying() && Fighter->IsDropping()) { Fighter->PullCord(); }
		else if (Mode && Mode->IsPlaying()) { Fighter->PressJump(); }
	}
}

void ABWPlayerController::OnCrouch()
{
	if (ABWPlayerCharacter* Fighter = GetFighter())
	{
		if (Fighter->IsRiding()) { OnInteract(FInputActionValue(true)); }
		else if (Fighter->IsAboard()) { Fighter->GetQuad()->TakeWheel(Fighter); }
		else { Fighter->PressCrouch(); }
	}
}

bool ABWPlayerController::IsWatchingReplay() const
{
	return Replay && Replay->IsShowing();
}

void ABWPlayerController::FindUse()
{
	const ABWPlayerCharacter* Fighter = GetFighter();
	const ABWGameState* Mode = ABWGameState::Get(this);
	Feed.Use = EBWUse::None;
	Feed.UseWhom = nullptr;
	if (!Fighter || !Mode || !Mode->IsPlaying()) { return; }
	if (Fighter->IsUsing())
	{
		Feed.Use = Fighter->GetUse();
		Feed.UseWhom = const_cast<ABWCharacter*>(Fighter->GetHelping());
		return;
	}
	if (Fighter->CanUse(EBWUse::Plant, nullptr)) { Feed.Use = EBWUse::Plant; }
	else if (Fighter->CanUse(EBWUse::Defuse, nullptr)) { Feed.Use = EBWUse::Defuse; }
	else if (Mode->Is(EBWMode::Survival))
	{
		float Best = TNumericLimits<float>::Max();
		for (ABWCharacter* Mate : Mode->GetFighters())
		{
			if (!Mate || !Fighter->CanUse(EBWUse::Revive, Mate)) { continue; }
			const float Off = (float)FVector::Dist(Mate->GetActorLocation(), Fighter->GetActorLocation());
			if (Off >= Best) { continue; }
			Best = Off;
			Feed.Use = EBWUse::Revive;
			Feed.UseWhom = Mate;
		}
	}
}

void ABWPlayerController::OnInteract(const FInputActionValue& Value)
{
	const ABWGameState* Mode = ABWGameState::Get(this);
	ABWPlayerCharacter* Fighter = GetFighter();
	if (!Value.Get<bool>())
	{
		if (bUseHeld && Fighter) { Fighter->AskToUse(EBWUse::None, nullptr); }
		bUseHeld = false;
		return;
	}
	if (!Fighter || !Mode || !Mode->IsPlaying()) { return; }
	if (Fighter->IsDropping())
	{
		Fighter->PullCord();
		return;
	}
	if (Fighter->IsDown())
	{
		if (bGamepad) { OnPingPressed(); }
		return;
	}
	if (ABWQuad* Quad = Fighter->GetQuad())
	{
		const bool bDrove = Fighter->IsRiding();
		Quad->Alight(Fighter);
		if (!bDrove) { return; }
		SetControlRotation(FRotator(0.f, GetControlRotation().Yaw, 0.f));
		Fighter->SetAiming(bAimHeld);
	}
	else if (const ABWStory* Story = Mode->GetStory(); Story && Story->CanUse()) {}		// the button is busy, see ABWStory::Tick
	else if (Feed.Use != EBWUse::None)
	{
		bUseHeld = true;
		Fighter->AskToUse(Feed.Use, Feed.UseWhom.Get());
	}
	else if (ABWLoot* Thing = Feed.Loot.Get()) { Fighter->AskFor(Thing); }
	else if (ABWQuad* Near = QuadInReach.Get())
	{
		Near->Mount(Fighter);
	}
	else if (bGamepad) { OnPingPressed(); }
}

void ABWPlayerController::OnFound(const FString& Name)
{
	Feed.Found = Name.ToUpper();
	Feed.FoundTime = GetWorld()->GetRealTimeSeconds();
	Rumble(0.25f, 0.08f);
}

void ABWPlayerController::FindLoot()
{
	Feed.Loot = nullptr;
	ABWPlayerCharacter* Fighter = GetFighter();
	const ABWGameState* Mode = ABWGameState::Get(this);
	if (!Fighter || !Mode || !Mode->IsPlaying() || !Mode->Is(EBWMode::Royale) || Fighter->IsBusy() || Fighter->IsSeated()) { return; }
	const bool bGrab = GetWorld()->GetTimeSeconds() >= NextGrab;
	const FVector Feet = Fighter->GetActorLocation() - FVector(0.f, 0.f, 88.f);
	const FVector Look = GetControlRotation().Vector();
	float Best = TNumericLimits<float>::Max();
	for (ABWLoot* Thing : Mode->GetLoot())
	{
		if (!Thing || Thing->IsTaken()) { continue; }
		const FVector To = Thing->GetActorLocation() - Feet;
		if (To.SizeSquared2D() > FMath::Square(ABWLoot::Reach) || FMath::Abs(To.Z) > 130.0) { continue; }
		if (Thing->GetKind() != EBWLoot::Gun)
		{
			if (!bGrab || To.Size2D() > ABWLoot::Underfoot || !Fighter->Wants(*Thing)) { continue; }
			NextGrab = GetWorld()->GetTimeSeconds() + 0.15f;		// one at a time, and long enough for the host to hear about it
			Fighter->AskFor(Thing);
			if (IsGuest()) { Thing->Take(); }		// gone from here, whatever the host says
			break;
		}
		// The one you are looking at, or the one you are standing on.
		const float Off = (float)To.Size2D() * (1.6f - (float)(Thing->GetActorLocation() - Fighter->GetEyeLocation()).GetSafeNormal().Dot(Look));
		if (Off >= Best) { continue; }
		Best = Off;
		Feed.Loot = Thing;
	}
}

// ---------------------------------------------------------------- pointing things out

void ABWPlayerController::OnPingPressed()
{
	const ABWGameState* Mode = ABWGameState::Get(this);
	const ABWPlayerCharacter* Fighter = GetFighter();
	const float Now = GetWorld()->GetTimeSeconds();
	if (!Fighter || !Mode || !Mode->IsPlaying() || Mode->IsStory() || !PlayerCameraManager) { return; }
	// Three at once, and then one every couple of seconds.
	if (Now > NextPing) { PingsLeft = FMath::Min(3, PingsLeft + 1 + FMath::FloorToInt32((Now - NextPing) / 2.f)); }
	if (PingsLeft <= 0) { return; }
	--PingsLeft;
	NextPing = Now + 2.f;

	const FVector Eye = PlayerCameraManager->GetCameraLocation();
	const FVector Ahead = PlayerCameraManager->GetCameraRotation().Vector();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWPing), false, Fighter);
	if (Fighter->GetQuad()) { Params.AddIgnoredActor(Fighter->GetQuad()); }
	// Somebody you can see, close to the middle of the view, comes before the wall behind them.
	ABWCharacter* Who = nullptr;
	float Best = 0.f;
	for (ABWCharacter* Other : Mode->GetFighters())
	{
		if (!Other || !Other->IsAlive() || !Other->IsEnemyOf(Fighter)) { continue; }
		const FVector To = Other->GetChestLocation() - Eye;
		const float Distance = FMath::Max(1.f, (float)To.Size());
		const float Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp((float)Ahead.Dot(To / Distance), -1.f, 1.f)));
		const float Room = 1.6f + FMath::RadiansToDegrees(FMath::Atan(70.f / Distance));
		if (Off > Room || (Who && Off > Best) || Mode->IsSmokeBetween(Eye, Other->GetChestLocation())) { continue; }
		FHitResult Block;
		if (GetWorld()->LineTraceSingleByObjectType(Block, Eye, Other->GetChestLocation(), FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic)), Params)) { continue; }
		Who = Other;
		Best = Off;
	}
	FVector At = Who ? Who->GetActorLocation() : FVector(Eye + Ahead * 12000.f);
	FHitResult Hit;
	if (!Who)
	{
		if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, At, ECC_Visibility, Params)) { return; }		// the sky
		At = Hit.ImpactPoint;
	}
	if (HasAuthority()) { ServerPing_Implementation(At, Who); }
	else { ServerPing(At, Who); }
}

void ABWPlayerController::ServerPing_Implementation(FVector_NetQuantize At, ABWCharacter* Who)
{
	ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	if (Mode && !At.ContainsNaN()) { Mode->ReportPing(this, At, Who); }
}

void ABWPlayerController::ClientPing_Implementation(FVector_NetQuantize At, ABWCharacter* Who, const FString& By) { OnPing(At, Who, By); }

void ABWPlayerController::OnPing(const FVector& At, ABWCharacter* Who, const FString& By)
{
	if (IsAway())
	{
		ClientPing(At, Who, By);
		return;
	}
	Feed.Pings.RemoveAll([&](const FBWPing& P) { return P.By == By || (Who && P.Who.Get() == Who); });		// one each
	FBWPing& New = Feed.Pings.AddDefaulted_GetRef();
	New.At = At;
	New.Who = Who;
	New.bEnemy = Who != nullptr;
	New.By = By;
	New.Time = GetWorld()->GetRealTimeSeconds();
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->Play2D(this, Assets->Ping, 0.55f, Who ? 0.82f : 1.f); }
}

// ---------------------------------------------------------------- once you are out of it

void ABWPlayerController::StopReplay(bool bTell)
{
	if (Replay && Replay->IsShowing())
	{
		Replay->End();
		DeathTime = 1.4f;		// back to where you fell, already turned round
	}
	bReplayDue = false;
	if (!bTell) { return; }
	if (HasAuthority()) { ServerReady_Implementation(); }
	else { ServerReady(); }
}

void ABWPlayerController::ServerReady_Implementation()
{
	if (ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>()) { Mode->ReportReady(this); }
}

void ABWPlayerController::Watch(int32 Way)
{
	const ABWGameState* Mode = ABWGameState::Get(this);
	const ABWPlayerState* Mine = GetPlayerState<ABWPlayerState>();
	if (!Mode || !Mine) { return; }
	TArray<ABWCharacter*> Able;
	for (ABWCharacter* Who : Mode->GetFighters())
	{
		// Your own side only: anything else would be a way of telling your friends where they are. With one life and no sides, it is only watching.
		if (Who && Who->IsAlive() && !Who->IsDropping() && (Mode->Is(EBWMode::Royale) || (Mine->Team != BWTeam::None && Who->Team == Mine->Team))) { Able.Add(Who); }
	}
	if (!Able.Num())
	{
		Watched = nullptr;
		return;
	}
	// People before bots.
	Able.StableSort([](const ABWCharacter& A, const ABWCharacter& B) { return A.IsPlayerControlled() && !B.IsPlayerControlled(); });
	const int32 Here = Able.IndexOfByKey(Watched.Get());
	const int32 Killer = Mode->Is(EBWMode::Royale) ? FMath::Max(0, Able.IndexOfByKey(KillerPawn.Get())) : 0;		// whoever did it, if they are still about
	Watched = Able[Here == INDEX_NONE ? Killer : (Here + Way + Able.Num()) % Able.Num()];
	SetControlRotation(FRotator(-8.f, Watched->GetActorRotation().Yaw, 0.f));
	LastLookTime = -10.f;
	WatchDistance = 260.f;
}

void ABWPlayerController::UpdateWatching(float DeltaTime)
{
	const ABWCharacter* Who = Watched.Get();
	if (!Who || !Who->IsAlive())
	{
		Watch(1);
		Who = Watched.Get();
		if (!Who)
		{
			UpdateDeathCamera(DeltaTime);
			return;
		}
	}
	// Behind them, turning as they turn unless you are looking about yourself.
	FRotator View = GetControlRotation();
	if (GetWorld()->GetTimeSeconds() - LastLookTime > 1.2f)
	{
		View.Yaw += FRotator::NormalizeAxis((float)Who->GetActorRotation().Yaw - View.Yaw) * (1.f - FMath::Exp(-4.f * DeltaTime));
		View.Pitch = FMath::FInterpTo(FRotator::NormalizeAxis(View.Pitch), FMath::Clamp(Who->GetAimPitch(), -40.f, 25.f) - 6.f, DeltaTime, 3.f);
		SetControlRotation(View);
	}
	const FVector Focus = Who->GetActorLocation() + FVector(0.f, 0.f, 62.f);
	FHitResult Hit;
	const float Wanted = Who->IsSeated() ? 560.f : 260.f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWWatch), false, Who);
	if (Who->GetQuad()) { Params.AddIgnoredActor(Who->GetQuad()); }
	const FVector Back = Focus - View.Vector() * Wanted + FRotationMatrix(View).GetUnitAxis(EAxis::Y) * 34.f;
	const bool bBlocked = GetWorld()->SweepSingleByObjectType(Hit, Focus, Back, FQuat::Identity, FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic)), FCollisionShape::MakeSphere(14.f), Params);
	const float Room = bBlocked ? FMath::Max(40.f, Wanted * Hit.Time) : Wanted;
	WatchDistance = Room < WatchDistance ? Room : FMath::FInterpTo(WatchDistance, Room, DeltaTime, 4.f);
	SetFreeCamera(FMath::Lerp(Focus, Back, WatchDistance / Wanted), View, 85.f);
}

void ABWPlayerController::OnMounted(ABWQuad* Quad)
{
	SetControlRotation(FRotator(-13.f, Quad->GetActorRotation().Yaw, 0.f));
	LastLookTime = -10.f;
}

void ABWPlayerController::DriveQuad(float DeltaTime)
{
	ABWPlayerCharacter* Fighter = GetFighter();
	const ABWGameState* Mode = ABWGameState::Get(this);
	QuadInReach = nullptr;
	if (!Fighter || !Mode) { return; }
	ABWQuad* Quad = Fighter->GetQuad();
	if (!Quad)
	{
		float Best = TNumericLimits<float>::Max();
		for (ABWQuad* Other : Mode->GetQuads())
		{
			if (!Other || (!Other->CanMount(Fighter) && !Other->CanBoard(Fighter))) { continue; }
			const FVector To = Other->GetActorLocation() - Fighter->GetActorLocation();
			if (To.Size2D() < Best && (To.GetSafeNormal2D().Dot(FRotator(0.f, GetControlRotation().Yaw, 0.f).Vector()) > 0.2f || To.Size2D() < 120.f))
			{
				Best = To.Size2D();
				QuadInReach = Other;
			}
		}
		return;
	}
	if (!Fighter->IsRiding()) { return; }		// somebody else has the wheel

	// Read directly rather than through actions: throttle wants the trigger's travel, not just pressed or not.
	auto Held = [this](const FKey& Key) { return IsInputKeyDown(Key) ? 1.f : 0.f; };
	float Throttle = FMath::Max(Held(EKeys::W), Held(EKeys::Up)) - FMath::Max(Held(EKeys::S), Held(EKeys::Down));
	float Steer = FMath::Max(Held(EKeys::D), Held(EKeys::Right)) - FMath::Max(Held(EKeys::A), Held(EKeys::Left));
	if (bGamepad)
	{
		Throttle += GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis) - GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis);
		const float Stick = GetInputAnalogKeyState(EKeys::Gamepad_LeftX);
		const float Size = FMath::Clamp((FMath::Abs(Stick) - 0.14f) / 0.82f, 0.f, 1.f);
		Steer += FMath::Sign(Stick) * FMath::Pow(Size, 1.4f);
	}
	const bool bHandbrake = IsInputKeyDown(EKeys::SpaceBar) || IsInputKeyDown(EKeys::Gamepad_FaceButton_Bottom);
	if (Mode->IsPlaying()) { Quad->SetControls(Throttle, Steer, bHandbrake); }

	// The camera swings back behind the bike once you stop looking around.
	const float Quiet = GetWorld()->GetTimeSeconds() - LastLookTime;
	if (Quiet > 0.7f && Quad->GetSpeed() > 120.f)
	{
		FRotator View = GetControlRotation();
		const float Pull = FMath::Clamp((Quiet - 0.7f) * 1.5f, 0.f, 1.f) * 3.4f;
		const float Behind = FRotator::NormalizeAxis(Quad->GetActorRotation().Yaw - View.Yaw);
		View.Yaw += Behind * (1.f - FMath::Exp(-Pull * DeltaTime));
		View.Pitch = FMath::FInterpTo(FRotator::NormalizeAxis(View.Pitch), -12.f, DeltaTime, Pull * 0.6f);
		SetControlRotation(View);
	}
}

void ABWPlayerController::OnReload()
{
	if (ABWPlayerCharacter* Fighter = GetFighter()) { Fighter->StartReload(); }
}

void ABWPlayerController::SwitchWeapon(EBWWeapon Weapon)
{
	ABWPlayerCharacter* Fighter = GetFighter();
	const ABWGameState* Mode = ABWGameState::Get(this);
	if (!Fighter || Fighter->GetWeapon() == Weapon || Fighter->IsEquipping() || Fighter->IsThrowing() || Fighter->IsClimbing() || Fighter->IsBusy() || (Mode && Mode->GetOptions().HasFixedGun(Fighter->Team))) { return; }
	Fighter->EquipWeapon(Weapon);
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->Play2D(this, Assets->AimIn, 0.6f, 0.8f); }
}

void ABWPlayerController::OnNextWeapon()
{
	if (Feed.bMap)
	{
		// With the map up, the wheel zooms it in and out, and the button goes round.
		if (WasInputKeyJustPressed(EKeys::MouseScrollUp)) { Feed.MapZoom = FMath::Min(Feed.MapZoom + 1, 2); }
		else if (WasInputKeyJustPressed(EKeys::MouseScrollDown)) { Feed.MapZoom = FMath::Max(Feed.MapZoom - 1, 0); }
		else { Feed.MapZoom = (Feed.MapZoom + 1) % 3; }
		return;
	}
	const UBWSettings* Settings = UBWSettings::Get();
	const ABWPlayerCharacter* Fighter = GetFighter();
	if (Fighter && Fighter->HasFoundGuns())
	{
		StepWeapon(WasInputKeyJustPressed(EKeys::MouseScrollUp) ? -1 : 1);
		return;
	}
	if (Fighter && IsPlayingRange())
	{
		// Every gun is on the table.
		SwitchWeapon((EBWWeapon)(((int32)Fighter->GetWeapon() + (WasInputKeyJustPressed(EKeys::MouseScrollUp) ? BWGuns::Choice - 1 : 1)) % BWGuns::Choice));
		return;
	}
	if (Fighter && Settings) { SwitchWeapon(Fighter->GetWeapon() == Settings->Loadout ? Settings->Sidearm : Settings->Loadout); }
}

void ABWPlayerController::StepWeapon(int32 Way)
{
	const ABWPlayerCharacter* Fighter = GetFighter();
	const TArray<EBWWeapon> Guns = Fighter ? Fighter->GetGuns() : TArray<EBWWeapon>();
	if (Guns.Num()) { SwitchWeapon(Guns[(FMath::Max(0, Guns.IndexOfByKey(Fighter->GetWeapon())) + Way + Guns.Num()) % Guns.Num()]); }
}

void ABWPlayerController::OnPickWeapon(int32 Slot)
{
	UBWSettings* Settings = UBWSettings::Get();
	const ABWPlayerCharacter* Fighter = GetFighter();
	if (Fighter && Fighter->HasFoundGuns())
	{
		// 1, 2 and 3 are the ones you have, in the order the screen shows them.
		const TArray<EBWWeapon> Guns = Fighter->GetGuns();
		if (Guns.IsValidIndex(Slot)) { SwitchWeapon(Guns[Slot]); }
		return;
	}
	const EBWWeapon Wanted = (EBWWeapon)Slot;
	const ABWGameState* Mode = ABWGameState::Get(this);
	if (!Settings || !Fighter || Fighter->IsEquipping() || Fighter->IsThrowing() || Fighter->IsClimbing() || Fighter->IsBusy() || (Mode && Mode->GetOptions().HasFixedGun(Fighter->Team))) { return; }
	if (IsPlayingRange())
	{
		SwitchWeapon(Wanted);
		return;
	}
	// You carry two. Asking for a third puts it in place of the one in your hands.
	if (Wanted != Settings->Loadout && Wanted != Settings->Sidearm)
	{
		(Fighter->GetWeapon() == Settings->Sidearm ? Settings->Sidearm : Settings->Loadout) = Wanted;
		if (ABWPlayerState* State = GetPlayerState<ABWPlayerState>()) { State->Weapon = Settings->Loadout; }
	}
	SwitchWeapon(Wanted);
}

void ABWPlayerController::ApplyLoadout()
{
	const UBWSettings* Settings = UBWSettings::Get();
	ABWPlayerCharacter* Fighter = GetFighter();
	const ABWGameState* Mode = ABWGameState::Get(this);
	if (!Settings || (Mode && (Mode->IsGunGame() || Mode->Is(EBWMode::Royale)))) { return; }
	if (Fighter && (Fighter->IsDown() || Mode->GetOptions().HasFixedGun(Fighter->Team))) { return; }
	if (Fighter) { Fighter->SetGear(Settings->Lethal, Settings->Tactical, false); }
	if (ABWPlayerState* State = GetPlayerState<ABWPlayerState>()) { State->Weapon = Settings->Loadout; }
	if (Fighter && Fighter->GetWeapon() != Settings->Loadout && Fighter->GetWeapon() != Settings->Sidearm) { SwitchWeapon(Settings->Loadout); }
}

void ABWPlayerController::OnGear(const FInputActionValue& Value, int32 Slot)
{
	const ABWGameState* Mode = ABWGameState::Get(this);
	ABWPlayerCharacter* Fighter = GetFighter();
	if (!Fighter) { return; }
	if (!Value.Get<bool>()) { Fighter->ReleaseGear(Slot); }
	else if (Mode && Mode->IsPlaying()) { Fighter->PressGear(Slot); }
}

void ABWPlayerController::OnScoreboard(const FInputActionValue& Value)
{
	Feed.bScoreboard = Value.Get<bool>();
}

void ABWPlayerController::OnMap()
{
	const ABWGameState* Mode = ABWGameState::Get(this);
	if (!Mode || Mode->GetPhase() == EBWMatchPhase::Menu || Mode->GetPhase() == EBWMatchPhase::Finished) { return; }
	if (Feed.bPointing)
	{
		StopPointing(false);
		return;
	}
	Feed.bMap = !Feed.bMap;
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->Play2D(this, Feed.bMap ? Assets->MenuSelect : Assets->MenuMove, 0.4f); }
}

void ABWPlayerController::OnMelee()
{
	if (ABWPlayerCharacter* Fighter = GetFighter(); Fighter && !Feed.bPointing) { Fighter->PressMelee(); }
}

bool ABWPlayerController::IsPlayingRange() const
{
	const ABWGameState* Mode = ABWGameState::Get(this);
	return Mode && Mode->IsRange() && Mode->IsPlaying();
}

void ABWPlayerController::OnReward(int32 Which)
{
	const ABWGameState* Mode = ABWGameState::Get(this);
	const ABWPlayerState* State = GetPlayerState<ABWPlayerState>();
	const ABWPlayerCharacter* Fighter = GetFighter();
	if (IsPlayingRange() && bGamepad)
	{
		// There is nothing to call in here, so the pad tunes the sticks instead.
		if (Which == 2) { Feed.TuneRow = 1 - Feed.TuneRow; }
		else { OnTune(Feed.TuneRow * 2 + (Which == 0 ? 1 : 0)); }
		return;
	}
	if (!Mode || !State || !Fighter || !Mode->IsPlaying() || !Mode->HasRewards()) { return; }
	const EBWReward Reward = (EBWReward)Which;
	if (Feed.bPointing)
	{
		StopPointing(false);
		return;
	}
	if (State->Held[Which] <= 0) { return; }
	if (Reward != EBWReward::Airstrike)
	{
		CallReward(Reward, Fighter->GetActorLocation());
		return;
	}
	if (Mode->GetStrike())
	{
		Notify(TEXT("WAIT FOR THE LAST ONE"), FString(), EBWTone::Plain);
		return;
	}
	// Up comes the map, with the pointer on whatever you are looking at.
	Feed.bMap = true;
	Feed.bPointing = true;
	Feed.MapZoom = 0;
	const FVector Eye = PlayerCameraManager->GetCameraLocation();
	const FVector Ahead = GetControlRotation().Vector();
	FHitResult Hit;
	const FVector Far = Eye + Ahead * 9000.f;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Eye, Far, ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(BWPoint), false, Fighter));
	Feed.Pointer = FVector2D(bHit ? Hit.ImpactPoint : FVector(Eye + Ahead.GetSafeNormal2D() * 2500.f));
	MovePointer(0.f, 0.f);
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->Play2D(this, Assets->MenuSelect, 0.5f); }
}

void ABWPlayerController::MovePointer(float X, float Y)
{
	const ABWYard* Yard = ABWYard::Get(this);
	if (!Yard) { return; }
	const FVector2D Half = Yard->HalfExtent;
	const bool bTurn = Half.Y > Half.X * 1.15f;			// the same rule the map is drawn by
	const float Speed = (float)FMath::Max(Half.X, Half.Y) / 38.f;		// a quick flick crosses the map
	const FVector2D Screen(X * Speed, -Y * Speed);
	Feed.Pointer += bTurn ? FVector2D(Screen.Y, -Screen.X) : Screen;
	Feed.Pointer.X = FMath::Clamp(Feed.Pointer.X, -Half.X, Half.X);
	Feed.Pointer.Y = FMath::Clamp(Feed.Pointer.Y, -Half.Y, Half.Y);
}

void ABWPlayerController::StopPointing(bool bCall)
{
	if (!Feed.bPointing) { return; }
	Feed.bPointing = false;
	Feed.bMap = false;
	const UBWAssets* Assets = UBWAssets::Get(this);
	if (!bCall)
	{
		if (Assets) { Assets->Play2D(this, Assets->MenuMove, 0.4f); }
		return;
	}
	if (const ABWPlayerCharacter* Fighter = GetFighter()) { CallReward(EBWReward::Airstrike, FVector(Feed.Pointer.X, Feed.Pointer.Y, Fighter->GetActorLocation().Z)); }
}

void ABWPlayerController::CallReward(EBWReward Reward, const FVector& Target)
{
	if (ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>()) { Mode->CallReward(this, Reward, Target); }
	else { ServerCallReward(Reward, Target); }
}

void ABWPlayerController::ServerCallReward_Implementation(EBWReward Reward, FVector_NetQuantize Target)
{
	if (Reward < EBWReward::Count && !Target.ContainsNaN()) { CallReward(Reward, Target); }
}

void ABWPlayerController::OnTune(int32 Which)
{
	UBWSettings* Settings = UBWSettings::Get();
	if (!Settings || !IsPlayingRange()) { return; }
	const float Way = Which % 2 ? 1.f : -1.f;
	const bool bAim = Which >= 2;
	float& Number = bAim ? Settings->AimSensitivity : bGamepad ? Settings->PadSensitivity : Settings->MouseSensitivity;
	const float At = Number + Way * 0.02f;
	const float Step = At < 1.99f ? 0.05f : At < 4.99f ? 0.1f : 0.5f;
	Number = FMath::Clamp(FMath::RoundToFloat((Number + Way * Step) / Step) * Step, bAim || bGamepad ? 0.3f : 0.1f, bAim ? 2.f : bGamepad ? 3.f : 20.f);
	Settings->SaveSettings();
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->Play2D(this, Assets->MenuMove, 0.4f); }
}

void ABWPlayerController::Notify(const FString& Line, const FString& Sub, EBWTone Tone, EBWCue Cue)
{
	if (IsAway())
	{
		ClientNotice(Line, Sub, Tone, Cue);
		return;
	}
	const UBWAssets* Assets = UBWAssets::Get(this);
	if (Assets && Cue == EBWCue::Radio) { Assets->Play2D(this, Assets->RandomOf(Assets->Radio), 0.5f); }
	else if (Assets && Cue != EBWCue::None) { Assets->Play2D(this, Cue == EBWCue::Taken ? Assets->PointTaken : Assets->PointLost, 0.6f); }
	FBWNotice& New = Feed.Notices.AddDefaulted_GetRef();
	New.Line = Line;
	New.Sub = Sub;
	New.Tone = Tone;
	New.Time = GetWorld()->GetRealTimeSeconds();
	if (Feed.Notices.Num() > 3) { Feed.Notices.RemoveAt(0); }
}

void ABWPlayerController::OnRewardEarned(EBWReward Reward)
{
	if (IsAway())
	{
		ClientRewardEarned(Reward);
		return;
	}
	static const TCHAR* const Keys[] = { TEXT("Z"), TEXT("X"), TEXT("V") };
	static const TCHAR* const PadKeys[] = { TEXT("D-PAD RIGHT"), TEXT("D-PAD LEFT"), TEXT("D-PAD DOWN") };
	Notify(FString::Printf(TEXT("%s READY"), FBWData::Reward(Reward).Name), FString::Printf(TEXT("%s to use it"), bGamepad ? PadKeys[(int32)Reward] : Keys[(int32)Reward]), EBWTone::Good);
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->Play2D(this, Assets->Earned, 0.7f); }
}

void ABWPlayerController::OnSweep()
{
	if (IsAway())
	{
		ClientSweep();
		return;
	}
	const ABWGameState* Mode = ABWGameState::Get(this);
	const ABWPlayerCharacter* Fighter = GetFighter();
	if (!Mode || !Fighter) { return; }
	const double Now = GetWorld()->GetRealTimeSeconds();
	for (ABWCharacter* Other : Mode->GetFighters())
	{
		if (!Other || !Other->IsAlive() || !Other->IsEnemyOf(Fighter)) { continue; }
		FBWRadarBlip* Known = Feed.Blips.FindByPredicate([Other](const FBWRadarBlip& B) { return B.Who.Get() == Other; });
		if (Known) { Known->Time = Now; }
		else { Feed.Blips.Add({ Other, Now }); }
	}
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->Play2D(this, Assets->UavPing, 0.25f); }
}

void ABWPlayerController::OnGunUp(int32 Rung)
{
	if (IsAway())
	{
		ClientGunUp(Rung);
		return;
	}
	const TArray<EBWWeapon>& Guns = FBWData::Ladder();
	if (Rung < Guns.Num()) { Notify(FBWData::Weapon(Guns[Rung]).DisplayName, FString::Printf(TEXT("Gun %d of %d"), Rung + 1, Guns.Num() + 1), EBWTone::Good); }
	else { Notify(TEXT("LAST ONE, AND NO ROUNDS"), bGamepad ? TEXT("Finish it up close: click the right stick") : TEXT("Finish it up close: click the mouse wheel"), EBWTone::Good); }
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->Play2D(this, Assets->Earned, 0.5f, 1.1f); }
}

void ABWPlayerController::OnPlateHit(float Damage, float Range, bool bHead, bool bDown)
{
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (Now - Feed.PlateTime > 0.001) { ++Feed.PlateHits; }		// a shotgun's pellets are one shot
	Feed.PlateDamage = Damage;
	Feed.PlateRange = Range;
	Feed.bPlateHead = bHead;
	Feed.PlateTime = Now;
	Feed.PlatesDown += bDown ? 1 : 0;
	Feed.LastHit = Now;
	Feed.bLastHitHead = bHead;
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->Play2D(this, Assets->HitMarker, 0.45f, bHead ? 1.15f : 1.f); }
}

void ABWPlayerController::OnView(const FInputActionValue& Value)
{
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (Value.Get<bool>())
	{
		ViewPressed = Now;
		return;
	}
	if (ViewPressed >= 0.0 && !Feed.bScoreboard) { OnMap(); }
	ViewPressed = -1.0;
	Feed.bScoreboard = false;
}

void ABWPlayerController::Rumble(float Strength, float Seconds)
{
	const UBWSettings* Settings = UBWSettings::Get();
	if (bGamepad && Settings && Settings->bVibration)
	{
		FLatentActionInfo Info;
		Info.CallbackTarget = this;
		Info.UUID = 7001;
		PlayDynamicForceFeedback(FMath::Clamp(Strength, 0.f, 1.f), Seconds, true, true, true, true, EDynamicForceFeedbackAction::Start, Info);
	}
}

// ---------------------------------------------------------------- per frame

void ABWPlayerController::PlayerTick(float DeltaTime)
{
	BW_TIME(PlayerTick);
	Super::PlayerTick(DeltaTime);
	if (Menu) { Menu->Update(); }
	const ABWGameState* Mode = ABWGameState::Get(this);
	if (!Mode) { return; }
	if (Mode->GetPhase() != SeenPhase)
	{
		SeenPhase = Mode->GetPhase();
		OnPhaseChanged(SeenPhase);
	}
	if (TravelIn > 0 && --TravelIn == 0)
	{
		Travel();
		return;
	}
	if (bAutoStart)
	{
		bAutoStart = false;
		StartMatch();
		return;
	}
	if (!IsPaused()) { DriveQuad(DeltaTime); }
	FindUse();
	FindLoot();
	if (bUseHeld && Feed.Use == EBWUse::None) { bUseHeld = false; }
	if (ViewPressed >= 0.0 && GetWorld()->GetRealTimeSeconds() - ViewPressed > 0.25 && !Mode->IsStory()) { Feed.bScoreboard = true; }		// held: the scoreboard

	// Right stick: dead zone, a curve that is gentle near the middle, and a little extra speed when held at the edge.
	if (GetFighter() && !IsPaused())
	{
		FVector2D Pull;
		const float Assist = bGamepad ? AimAssistScale(Pull, DeltaTime) : 1.f;
		const float Size = PadLook.Size();
		if (Size > 0.14f)
		{
			const float Amount = FMath::Pow(FMath::Clamp((Size - 0.14f) / 0.82f, 0.f, 1.f), 1.9f);
			PadRamp = Size > 0.94f ? FMath::Min(PadRamp + DeltaTime * 2.6f, 1.f) : 0.f;
			const float Sensitivity = UBWSettings::Get() ? UBWSettings::Get()->PadSensitivity : 1.f;
			const FVector2D Direction = PadLook / Size;
			const float YawRate = FMath::Lerp(165.f, 265.f, PadRamp) * Sensitivity;
			ApplyLook(Direction.X * Amount * YawRate * Assist * DeltaTime, Direction.Y * Amount * 118.f * Sensitivity * Assist * DeltaTime);
		}
		else { PadRamp = 0.f; }
		if (bGamepad && !Pull.IsNearlyZero())
		{
			SetControlRotation(GetControlRotation() + FRotator(Pull.Y, Pull.X, 0.f));
		}
	}
	PadLook = FVector2D::ZeroVector;

	const double Now = GetWorld()->GetRealTimeSeconds();
	Feed.Kills.RemoveAll([Now](const FBWKillEntry& K) { return Now - K.Time > 6.0; });
	Feed.Hurts.RemoveAll([Now](const FBWDamageMark& H) { return Now - H.Time > 1.6; });
	Feed.Pings.RemoveAll([Now](const FBWPing& P) { return Now - P.Time > P.Lasts() || (P.bEnemy && (!P.Who.IsValid() || !P.Who->IsAlive())); });
	Feed.Notices.RemoveAll([Now](const FBWNotice& N) { return Now - N.Time > 3.6; });
	if (Feed.bPointing && !GetFighter()) { StopPointing(false); }		// shot while reading the map
	Feed.Blips.RemoveAll([Now](const FBWRadarBlip& B) { return !B.Who.IsValid() || Now - B.Time > 2.2; });

	if (Test)
	{
		if (!Test->Tick())
		{
			Test.Reset();
			QuitToMenu();
			if (Menu) { Menu->Jump(EBWMenuPage::Speed); }
			return;
		}
		FVector Location;
		FRotator Rotation;
		Test->GetView(Location, Rotation);
		SetFreeCamera(Location, Rotation, 80.f);
	}
	else if (Mode->GetPhase() == EBWMatchPhase::Menu) { UpdateMenuCamera(DeltaTime); }
	else if (Feed.bDead && !GetFighter())
	{
		if (IsWatchingReplay())
		{
			FVector Location = PlayerCameraManager->GetCameraLocation();
			FRotator Rotation = PlayerCameraManager->GetCameraRotation();
			float FOV = 80.f;
			Replay->GetView(Location, Rotation, FOV);
			SetFreeCamera(Location, Rotation, FOV);
			bReplayDue = false;
			bWasShowing = true;
		}
		else if (bWasShowing)
		{
			bWasShowing = false;
			StopReplay(true);		// that was all of it
		}
		else if (bReplayDue && DeathTime > 1.f)
		{
			bReplayDue = false;
			if (Replay && Replay->CanShow(KillerPawn.Get(), DeadBody.Get())) { Replay->Begin(this, KillerPawn.Get(), DeadBody.Get()); }
			if (!IsWatchingReplay()) { StopReplay(true); }
		}
		else if (!bReplayDue && DeathTime > 1.8f && (Feed.bOut || GetRespawnRemaining() > 3.f) && (Mode->IsTeamGame() || Mode->Is(EBWMode::Royale)) && !Mode->IsStory()) { UpdateWatching(DeltaTime); }
		else { UpdateDeathCamera(DeltaTime); }
	}
	else if (ABWPlayerCharacter* Fighter = GetFighter())
	{
		if (GetViewTarget() != Fighter)
		{
			SetViewTarget(Fighter);
			StopReplay(false);
			bWasShowing = false;
			Watched = nullptr;
			Feed.bDead = Feed.bOut = false;
			Feed.Hurts.Reset();
			Fighter->SetAiming(bAimHeld);
		}
	}
	else if (IsOnline()) { UpdateMenuCamera(DeltaTime); }		// just arrived, and not in yet
}

void ABWPlayerController::SetFreeCamera(const FVector& Location, const FRotator& Rotation, float FOV)
{
	if (!FreeCamera) { return; }
	FreeCamera->SetActorLocationAndRotation(Location, Rotation);
	FreeCamera->GetCameraComponent()->SetFieldOfView(FOV);
	if (GetViewTarget() != FreeCamera) { SetViewTarget(FreeCamera); }
}

void ABWPlayerController::UpdateMenuCamera(float DeltaTime)
{
	if (const ABWYard* Yard = ABWYard::Get(this))
	{
		const float T = GetWorld()->GetRealTimeSeconds();
		const FTransform& View = Yard->MenuCamera;
		// It drifts from side to side, as far as there is room to. Drift into a closed container and the whole picture is black.
		const FVector Side = View.GetRotation().GetRightVector();
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BWMenuCamera), false);
		Params.MobilityType = EQueryMobilityType::Static;
		auto Clear = [&](double Reach)
		{
			FHitResult Hit;
			const bool bHit = GetWorld()->SweepSingleByChannel(Hit, View.GetLocation(), View.GetLocation() + Side * Reach, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(10.f), Params);
			return bHit ? (double)Hit.Distance : FMath::Abs(Reach);
		};
		const double Most = Clear(55.0);
		const double Least = -Clear(-55.0);
		const FVector Drift = Side * FMath::Lerp(Least, Most, 0.5 + 0.5 * FMath::Sin(T * 0.11f)) + View.GetRotation().GetUpVector() * (FMath::Sin(T * 0.17f) * 14.f);
		SetFreeCamera(View.GetLocation() + Drift, View.Rotator() + FRotator(FMath::Sin(T * 0.21f) * 0.5f, FMath::Sin(T * 0.13f) * 1.8f, 0.f), 68.f);
	}
}

void ABWPlayerController::UpdateDeathCamera(float DeltaTime)
{
	DeathTime += DeltaTime;
	FVector Focus = DeathView;
	if (DeadBody.IsValid()) { Focus = DeadBody->GetMesh()->GetBoneLocation(TEXT("spine_02")); }
	const FVector Killer = KillerPawn.IsValid() ? KillerPawn->GetChestLocation() : Focus + GetControlRotation().Vector() * 500.f;
	// Rise behind the body, then turn to whoever did it.
	const FVector Back = (Focus - Killer).GetSafeNormal2D();
	const FVector Wanted = Focus + Back * 230.f + FVector(0.f, 0.f, 150.f);
	FHitResult Hit;
	FVector Location = Wanted;
	if (GetWorld()->SweepSingleByChannel(Hit, Focus + FVector(0.f, 0.f, 45.f), Wanted, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(16.f))) { Location = Hit.Location; }
	const FVector Current = FreeCamera ? FreeCamera->GetActorLocation() : Location;
	const FRotator Look = (FMath::Lerp(Focus, Killer, FMath::Clamp((DeathTime - 0.5f) * 1.6f, 0.f, 0.85f)) - Location).Rotation();
	const FRotator CurrentLook = FreeCamera ? FreeCamera->GetActorRotation() : Look;
	SetFreeCamera(FMath::VInterpTo(Current, Location, DeltaTime, 3.5f), FMath::RInterpTo(CurrentLook, Look, DeltaTime, 4.5f), 80.f);
}

// ---------------------------------------------------------------- match events

void ABWPlayerController::OnPhaseChanged(EBWMatchPhase Phase)
{
	if (Phase == EBWMatchPhase::Finished)
	{
		LetGoOfEverything();
		ShowMenu((int32)EBWMenuPage::Results);
	}
	else if (Phase == EBWMatchPhase::Playing)
	{
		const ABWGameState* Match = ABWGameState::Get(this);
		// Another round of the same match carries on from the last.
		if (Match && Match->GetOptions().bTest) { PlayedFrom = 0.f; }
		else if (PlayedFrom <= 0.f || !Match || Match->GetRound().Number <= 1)
		{
			PlayedFrom = GetWorld()->GetTimeSeconds();
			MyStreak = 0;
		}
	}
	if (!IsGuest()) { return; }
	// The host's own buttons see to the rest on the host. Everybody else follows along.
	if (Phase == EBWMatchPhase::Menu)
	{
		LetGoOfEverything();
		Feed = FBWHudFeed();
		ShowMenu((int32)EBWMenuPage::Waiting);
	}
	else if (Phase == EBWMatchPhase::Countdown || Phase == EBWMatchPhase::Playing)
	{
		if (Phase == EBWMatchPhase::Countdown)
		{
			Feed = FBWHudFeed();
			if (ABWEffects* Effects = ABWEffects::Get(this)) { Effects->ClearDecals(); }
		}
		if (Menu && bMenuOpen && Menu->IsHolding()) { HideMenu(); }
	}
}

void ABWPlayerController::LetGoOfEverything()
{
	FlushPressedKeys();
	bAimHeld = false;
	if (ABWPlayerCharacter* Fighter = GetFighter())
	{
		Fighter->SetTrigger(false);
		Fighter->SetAiming(false);
		Fighter->SetWantsSprint(false);
	}
	ViewPressed = -1.0;
	bUseHeld = false;
	StopReplay(false);
	bWasShowing = false;
	Feed.bScoreboard = false;
	Feed.bMap = false;
	Feed.bPointing = false;
}

void ABWPlayerController::KeepCareer()
{
	const ABWGameState* Match = ABWGameState::Get(this);
	UBWCareer& Career = UBWCareer::Get();
	if (PlayedFrom > 0.f && Match && !Match->IsRange()) { Career.AddTime(FMath::Max(0.f, (float)GetWorld()->GetTimeSeconds() - PlayedFrom)); }
	PlayedFrom = 0.f;
	Career.Save();
}

void ABWPlayerController::OnFinished(int32 InResult)
{
	if (IsAway())
	{
		ClientFinished(InResult);
		return;
	}
	Result = InResult;
	const ABWGameState* Match = ABWGameState::Get(this);
	if (Match && Match->Is(EBWMode::Survival)) { UBWCareer::Get().AddWave(Match->GetRound().Number); }
	if (Match && !Match->IsStory() && !Match->IsRange()) { UBWCareer::Get().AddMatch(FName(*UGameplayStatics::GetCurrentLevelName(this, true)), Result); }
	KeepCareer();
}

void ABWPlayerController::OnCapture()
{
	if (IsAway()) { ClientCapture(); }
	else { UBWCareer::Get().AddCapture(); }
}

void ABWPlayerController::ServerArrive_Implementation(const FString& Name)
{
	if (bArrived || !PlayerState) { return; }
	bArrived = true;
	PlayerState->SetPlayerName(FBWOnline::Unused(GetWorld(), FBWOnline::CleanName(Name)));
	if (ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>()) { Mode->Admit(this); }
}

void ABWPlayerController::ClientLandedHit_Implementation(bool bKilled, bool bHeadshot) { OnLandedHit(bKilled, bHeadshot); }
void ABWPlayerController::ClientKillReported_Implementation(const ABWPlayerState* Killer, const ABWPlayerState* Victim, EBWWeapon Weapon, bool bHeadshot, EBWCause Cause) { OnKillReported(Killer, Victim, Weapon, bHeadshot, Cause); }
void ABWPlayerController::ClientKilledBy_Implementation(ABWCharacter* Killer, ABWCharacter* Body, float Wait) { OnKilledBy(Killer, Body, Wait); }
void ABWPlayerController::ClientFinished_Implementation(int32 InResult) { OnFinished(InResult); }
void ABWPlayerController::ClientNotice_Implementation(const FString& Line, const FString& Sub, EBWTone Tone, EBWCue Cue) { Notify(Line, Sub, Tone, Cue); }
void ABWPlayerController::ClientRewardEarned_Implementation(EBWReward Reward) { OnRewardEarned(Reward); }
void ABWPlayerController::ClientSweep_Implementation() { OnSweep(); }
void ABWPlayerController::ClientGunUp_Implementation(int32 Rung) { OnGunUp(Rung); }
void ABWPlayerController::ClientCapture_Implementation() { OnCapture(); }

float ABWPlayerController::GetRespawnRemaining() const
{
	const ABWGameState* Match = ABWGameState::Get(this);
	if (const ABWStory* Story = Match ? Match->GetStory() : nullptr) { return Story->GetRetryIn(); }
	return FMath::Max(0.f, (float)(Feed.BackAt - GetWorld()->GetTimeSeconds()));
}

void ABWPlayerController::OnLandedHit(bool bKilled, bool bHeadshot)
{
	if (IsAway())
	{
		ClientLandedHit(bKilled, bHeadshot);
		return;
	}
	const double Now = GetWorld()->GetRealTimeSeconds();
	Feed.LastHit = Now;
	Feed.bLastHitHead = bHeadshot;
	if (bKilled) { Feed.LastKill = Now; }
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->Play2D(this, bKilled ? Assets->KillMarker : Assets->HitMarker, bKilled ? 0.9f : 0.6f, bHeadshot ? 1.15f : 1.f); }
}

void ABWPlayerController::OnKillReported(const ABWPlayerState* Killer, const ABWPlayerState* Victim, EBWWeapon Weapon, bool bHeadshot, EBWCause Cause)
{
	if (IsAway())
	{
		ClientKillReported(Killer, Victim, Weapon, bHeadshot, Cause);
		return;
	}
	const ABWGameState* Match = ABWGameState::Get(this);
	const bool bCounts = Match && !Match->IsRange();		// towards the career numbers
	const FName Here(*UGameplayStatics::GetCurrentLevelName(this, true));
	FBWKillEntry& Entry = Feed.Kills.AddDefaulted_GetRef();
	Entry.Killer = Killer ? Killer->GetPlayerName() : FString();
	Entry.Victim = Victim ? Victim->GetPlayerName() : FString();
	Entry.Weapon = Weapon;
	Entry.bHeadshot = bHeadshot;
	Entry.bPlayerKiller = Killer && Killer == PlayerState;
	Entry.bPlayerVictim = Victim && Victim == PlayerState;
	Entry.KillerTeam = Killer ? Killer->Team : BWTeam::None;
	Entry.VictimTeam = Victim ? Victim->Team : BWTeam::None;
	Entry.Cause = Cause;
	Entry.Time = GetWorld()->GetRealTimeSeconds();
	if (Entry.bPlayerKiller)
	{
		Feed.LastVictim = Entry.Victim;
		Feed.LastKillCause = Cause;
		++MyStreak;
		if (bCounts) { UBWCareer::Get().AddKill(Here, Weapon, Cause, bHeadshot, MyStreak); }
	}
	if (Entry.bPlayerVictim)
	{
		Feed.KilledBy = Entry.Killer;
		Feed.KilledWith = Weapon;
		Feed.bKilledByHead = bHeadshot;
		Feed.bKilledBySelf = !Killer;
		Feed.KilledCause = Cause;
		MyStreak = 0;
		if (bCounts) { UBWCareer::Get().AddDeath(Here); }
	}
	if (Feed.Kills.Num() > 6) { Feed.Kills.RemoveAt(0); }
}

void ABWPlayerController::OnKilledBy(ABWCharacter* Killer, ABWCharacter* Body, float Wait)
{
	if (IsAway())
	{
		ClientKilledBy(Killer, Body, Wait);
		return;
	}
	const UBWSettings* Settings = UBWSettings::Get();
	const ABWGameState* Match = ABWGameState::Get(this);
	Feed.bDead = true;
	Feed.bOut = Wait < 0.f;
	Feed.BackAt = GetWorld()->GetTimeSeconds() + FMath::Max(0.f, Wait);
	Feed.bScoreboard = false;
	bUseHeld = false;
	KillerPawn = Killer;
	DeadBody = Body;
	Watched = nullptr;
	DeathTime = Body ? 0.f : 10.f;		// only just arrived, and nothing to look back at
	DeathView = Body ? Body->GetActorLocation() : PlayerCameraManager->GetCameraLocation();
	// A replay makes sense for anything somebody did to you by hand.
	const bool bByHand = Feed.KilledCause == EBWCause::Bullet || Feed.KilledCause == EBWCause::Melee || Feed.KilledCause == EBWCause::Knife || Feed.KilledCause == EBWCause::Grenade || Feed.KilledCause == EBWCause::Semtex || Feed.KilledCause == EBWCause::Rocket;
	bReplayDue = Settings && Settings->bKillCam && Match && !Match->IsStory() && !Match->IsRange() && Killer && Body && Killer != Body && bByHand;
	bWasShowing = false;
	if (!bReplayDue) { StopReplay(true); }
	if (FreeCamera) { FreeCamera->SetActorLocationAndRotation(PlayerCameraManager->GetCameraLocation(), PlayerCameraManager->GetCameraRotation()); }
	Rumble(0.9f, 0.35f);
}

void ABWPlayerController::OnGunfire(ABWCharacter* Source, bool bSuppressed)
{
	const ABWCharacter* Me = GetFighter();
	if (bSuppressed || !Source || Source == GetPawn() || (Me && !Source->IsEnemyOf(Me))) { return; }
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (FBWRadarBlip* Known = Feed.Blips.FindByPredicate([Source](const FBWRadarBlip& B) { return B.Who.Get() == Source; })) { Known->Time = Now; }
	else { Feed.Blips.Add({ Source, Now }); }
}

void ABWPlayerController::OnBulletPath(ABWCharacter* Shooter, const FVector& From, const FVector& To)
{
	if (!Shooter || Shooter->GetController() == this || !PlayerCameraManager) { return; }
	const FVector Ear = PlayerCameraManager->GetCameraLocation();
	const FVector Closest = FMath::ClosestPointOnSegment(Ear, From, To);
	if (FVector::Dist(Closest, Ear) > 170.f || FVector::Dist(From, Ear) < 500.f) { return; }
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->PlayAt(this, Assets->RandomOf(Assets->Whiz), Closest, 0.8f); }
}

void ABWPlayerController::OnHurt(const FVector& From)
{
	Feed.Hurts.Add({ From, GetWorld()->GetRealTimeSeconds() });
}

void ABWPlayerController::OnBlast(const FVector& At, float Scale)
{
	ABWPlayerCharacter* Fighter = GetFighter();
	if (!Fighter) { return; }
	const float Distance = FVector::Dist(Fighter->GetActorLocation(), At);
	const float Near = FMath::Square(FMath::GetMappedRangeValueClamped(FVector2D(250.f * Scale, 2800.f * Scale), FVector2D(1.f, 0.f), Distance));
	if (Near < 0.01f) { return; }
	Fighter->AddShake(Near);
	Rumble(Near, 0.15f + 0.45f * Near);
}

// ---------------------------------------------------------------- menus

void ABWPlayerController::ShowMenu(int32 Page)
{
	if (!Menu) { return; }
	bMenuOpen = true;
	Menu->Open((EBWMenuPage)Page);
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Menu);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);
	SetShowMouseCursor(true);
}

void ABWPlayerController::HideMenu()
{
	bMenuOpen = false;
	if (Menu) { Menu->Close(); }
	SetInputMode(FInputModeGameOnly());
	SetShowMouseCursor(false);
	FlushPressedKeys();
	bAimHeld = false;
}

int32 ABWPlayerController::GetCurrentMap() const
{
	const FString Here = UGameplayStatics::GetCurrentLevelName(this, true);
	return FBWData::Maps().IndexOfByPredicate([&Here](const FBWMapInfo& M) { return Here == M.Level; });
}

bool ABWPlayerController::IsMapBuilt(int32 Index)
{
	return FPackageName::DoesPackageExist(FString(TEXT("/Game/Maps/")) + FBWData::Map(Index).Level);
}

void ABWPlayerController::StartMatch()
{
	UBWSettings* Choice = UBWSettings::Get();
	if (IsGuest()) { return; }		// that is for the host to do
	const bool bTesting = Choice && Choice->bTestNext && GetNetMode() == NM_Standalone;
	const EBWMode Wanted = !Choice || bTesting ? EBWMode::FreeForAll : Choice->Mode;
	if (Choice && (bOpenDoor || IsOnline()) && !FBWOnline::CanPlay(Choice->Mode)) { Choice->Mode = EBWMode::FreeForAll; }
	if (Choice && Wanted == EBWMode::Story)
	{
		const int32 Where = FBWStoryBook::MapOf(Choice->Mission);
		if (Where != INDEX_NONE) { Choice->Map = Where; }
	}
	else if (Choice)
	{
		// The range and the battle royale have places of their own. The frame rate test goes anywhere people fight.
		if (bTesting) { Choice->Map = FBWData::Map(Choice->Map).bRange ? 0 : Choice->Map; }
		else { Choice->PickMode(Wanted); }
	}
	const bool bOpening = bOpenDoor && GetNetMode() == NM_Standalone;		// friends can only come in as a map loads
	if (Choice && (GetCurrentMap() != Choice->Map || bOpening) && TravelIn == 0)
	{
		if (IsMapBuilt(Choice->Map))
		{
			// Draw the loading page, then go. The match starts by itself on the other side.
			SetPause(false);
			Choice->bStartOnLoad = true;
			Choice->SaveSettings();
			ShowMenu((int32)EBWMenuPage::Loading);
			TravelIn = 4;
			return;
		}
		// Not built yet, so make do with where we are and what can be played here.
		Choice->Map = FMath::Max(0, GetCurrentMap());
		const FBWMapInfo& Here = FBWData::Map(Choice->Map);
		if (!bTesting && !FBWData::Fits(Choice->Map, Choice->Mode)) { Choice->Mode = Here.bRange ? EBWMode::Range : Here.bRoyale ? EBWMode::Royale : EBWMode::FreeForAll; }
		bOpenDoor = false;
	}
	SetPause(false);
	HideMenu();
	StopReplay(false);
	bWasShowing = false;
	Feed = FBWHudFeed();
	const UBWSettings* Settings = UBWSettings::Get();
	ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	if (!Settings || !Mode) { return; }
	if (ABWPlayerState* State = GetPlayerState<ABWPlayerState>()) { State->Weapon = Settings->Loadout; }
	FBWMatchOptions Options;
	Options.Mode = bTesting ? EBWMode::FreeForAll : Settings->Mode;
	Options.bTest = bTesting;
	const bool bBig = FBWData::Map(Settings->Map).bBig;
	Options.BotCount = bBig ? Settings->BigBotCount : Settings->BotCount;
	Options.TeamSize = bBig ? Settings->BigTeamSize : Settings->TeamSize;
	switch (Settings->Mode)
	{
	case EBWMode::TeamDeathmatch: Options.ScoreLimit = Settings->TeamScoreLimit; break;
	case EBWMode::Domination: Options.ScoreLimit = Settings->PointScoreLimit; break;
	case EBWMode::Hardpoint: Options.ScoreLimit = Settings->ZoneScoreLimit; break;
	case EBWMode::Search: Options.ScoreLimit = Settings->RoundLimit; break;
	case EBWMode::Survival: Options.TeamSize = Settings->SquadSize; break;
	case EBWMode::Royale: Options.BotCount = bTesting ? Options.BotCount : Settings->RoyaleBots; break;
	default: Options.ScoreLimit = Settings->ScoreLimit; break;
	}
	Options.Sky = Settings->Mode == EBWMode::Story || Settings->Mode == EBWMode::Range ? EBWSky::Usual : Settings->Sky;
	Options.bRewards = Settings->bRewards;
	Options.bRoof = FBWData::Map(Settings->Map).bRoof;
	Options.Difficulty = Settings->Difficulty;
	Options.Mission = Settings->Mission;
	Options.bSplit = GetNetMode() != NM_Standalone && Settings->bSplitFriends;
	Mode->StartMatch(Options);
	if (bTesting)
	{
		Choice->bTestNext = false;
		Test = MakeShared<FBWSpeedTest>(*this, Choice->bTestDetail);
		return;
	}
	if (GetNetMode() == NM_ListenServer)
	{
		const TArray<FBWOnline::FDoor> Doors = FBWOnline::Doors(GetWorld());
		if (Doors.Num()) { Notify(FString::Printf(TEXT("FRIENDS CAN JOIN AT %s"), *Doors[0].Address), TEXT("The pause menu has this too"), EBWTone::Good); }
		else { Notify(TEXT("NO NETWORK"), TEXT("Friends can't reach this PC until it is on one"), EBWTone::Bad); }
	}
	else if (!FBWOnline::News.IsEmpty()) { Notify(TEXT("NOT OPEN TO FRIENDS"), FBWOnline::News, EBWTone::Bad); }
}

// ---------------------------------------------------------------- playing with friends

void ABWPlayerController::Travel()
{
	const FString Place = FString(TEXT("/Game/Maps/")) + FBWData::Map(UBWSettings::Get()->Map).Level;
	if (GetNetMode() == NM_ListenServer) { GetWorld()->ServerTravel(Place + TEXT("?listen")); }		// and everybody comes along
	else { UGameplayStatics::OpenLevel(this, FName(*Place), true, bOpenDoor ? FString(TEXT("listen")) : FString()); }
}

void ABWPlayerController::HostMatch()
{
	FBWOnline::News.Reset();
	bOpenDoor = true;
	StartMatch();
}

void ABWPlayerController::StopHosting()
{
	if (GetNetMode() != NM_ListenServer) { return; }
	UGameplayStatics::OpenLevel(this, FName(*(FString(TEXT("/Game/Maps/")) + UGameplayStatics::GetCurrentLevelName(this, true))));
}

void ABWPlayerController::JoinMatch()
{
	UBWSettings* Settings = UBWSettings::Get();
	FString Where;
	if (!Settings || !FBWOnline::ReadAddress(Settings->JoinAddress, Where))
	{
		FBWOnline::News = TEXT("That address doesn't look right. It should be something like 192.168.1.20");
		return;
	}
	Settings->SaveSettings();
	FBWOnline::News.Reset();
	JoinStarted = FPlatformTime::Seconds();
	ShowMenu((int32)EBWMenuPage::Joining);
	ClientTravel(Where, TRAVEL_Absolute);
}

void ABWPlayerController::StopJoining(const FString& Why)
{
	if (GEngine) { GEngine->CancelPending(GetWorld()); }
	FBWOnline::News = Why;
	ShowMenu((int32)EBWMenuPage::Main);
	if (Menu) { Menu->Jump(EBWMenuPage::Online); }
}

void ABWPlayerController::LeaveMatch()
{
	const UBWSettings* Settings = UBWSettings::Get();
	const int32 Where = Settings && IsMapBuilt(Settings->Map) ? Settings->Map : FMath::Max(0, GetCurrentMap());
	ShowMenu((int32)EBWMenuPage::Loading);
	UGameplayStatics::OpenLevel(this, FName(*(FString(TEXT("/Game/Maps/")) + FBWData::Map(Where).Level)));
}

void ABWPlayerController::PreClientTravel(const FString& PendingURL, ETravelType TravelType, bool bIsSeamlessTravel)
{
	Super::PreClientTravel(PendingURL, TravelType, bIsSeamlessTravel);
	if (!IsGuest()) { return; }
	// The host is changing maps, and we go with them.
	JoinStarted = FPlatformTime::Seconds();
	ShowMenu((int32)EBWMenuPage::Joining);
}

// ---------------------------------------------------------------- pausing

void ABWPlayerController::StartTest(bool bDetailed)
{
	UBWSettings* Settings = UBWSettings::Get();
	if (!Settings || IsOnline()) { return; }
	Settings->bTestNext = true;
	Settings->bTestDetail = bDetailed;
	StartMatch();
}

void ABWPlayerController::OpenPause()
{
	const ABWGameState* Mode = ABWGameState::Get(this);
	if (Test)
	{
		QuitToMenu();		// seen enough
		return;
	}
	if (bMenuOpen || !Mode || Mode->GetPhase() == EBWMatchPhase::Menu || Mode->GetPhase() == EBWMatchPhase::Finished) { return; }
	if (Feed.bMap)
	{
		Feed.bPointing = false;
		Feed.bMap = false;		// the first press only puts the map away
		return;
	}
	ViewPressed = -1.0;
	Feed.bScoreboard = false;
	if (!IsOnline()) { SetPause(true); }
	else { LetGoOfEverything(); }		// the match goes on without you
	ShowMenu((int32)EBWMenuPage::Pause);
}

void ABWPlayerController::Resume()
{
	SetPause(false);
	HideMenu();
	ApplyLoadout();
}

void ABWPlayerController::RetryStory()
{
	SetPause(false);
	HideMenu();
	Feed = FBWHudFeed();
	const ABWGameState* Mode = ABWGameState::Get(this);
	if (ABWStory* Story = Mode ? Mode->GetStory() : nullptr) { Story->Retry(); }
}

void ABWPlayerController::NextMission()
{
	UBWSettings* Settings = UBWSettings::Get();
	if (!Settings) { return; }
	Settings->Mission = FMath::Clamp(Settings->Mission + 1, 0, FMath::Max(0, FBWStoryBook::Get().Missions.Num() - 1));
	Settings->SaveSettings();
	StartMatch();
}

void ABWPlayerController::QuitToMenu()
{
	SetPause(false);
	if (IsGuest())
	{
		LeaveMatch();
		return;
	}
	Test.Reset();
	KeepCareer();
	StopReplay(false);
	bWasShowing = false;
	Feed = FBWHudFeed();
	if (ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>()) { Mode->ReturnToMenu(); }
	ShowMenu((int32)EBWMenuPage::Main);
}
