// The battle royale's part of the HUD: the ring, the way down, and what there is to find.

#include "BWHud.h"
#include "BWDraw.h"
#include "BWGameState.h"
#include "BWPlayerCharacter.h"
#include "BWPlayerController.h"
#include "BWRoyale.h"
#include "Engine/World.h"

using namespace BWColour;

FString SBWHud::Ordinal(int32 Number)
{
	const int32 Tens = Number % 100;
	const int32 Ones = Number % 10;
	const TCHAR* End = Tens >= 11 && Tens <= 13 ? TEXT("TH") : Ones == 1 ? TEXT("ST") : Ones == 2 ? TEXT("ND") : Ones == 3 ? TEXT("RD") : TEXT("TH");
	return FString::Printf(TEXT("%d%s"), Number, End);
}

static FString Clockwise(float Seconds)
{
	const int32 Left = FMath::CeilToInt(FMath::Max(0.f, Seconds));
	return FString::Printf(TEXT("%d:%02d"), Left / 60, Left % 60);
}

void SBWHud::PaintRing(FBWDraw& D, const ABWRing& Ring, TFunctionRef<FVector2D(const FVector2D&)> At, const FVector2D& Near, double Reach, float Thick)
{
	auto Circle = [&](const FVector2D& Middle, double Radius, const FLinearColor& Ink, float Line)
	{
		if (Radius < 30.0 || FMath::Abs(FVector2D::Distance(Middle, Near) - Radius) > Reach) { return; }
		// Enough sides to look round from close to, and only the ones on show.
		const int32 Sides = FMath::Clamp((int32)(Radius * 0.011), 64, 420);
		auto Rim = [&](int32 i) { return Middle + FVector2D(FMath::Cos(UE_DOUBLE_TWO_PI * i / Sides), FMath::Sin(UE_DOUBLE_TWO_PI * i / Sides)) * Radius; };
		FVector2D From = Rim(0);
		for (int32 i = 1; i <= Sides; ++i)
		{
			const FVector2D To = Rim(i);
			if (FMath::Min(FVector2D::Distance(From, Near), FVector2D::Distance(To, Near)) < Reach * 1.5) { D.Line(At(From), At(To), Ink, Line); }
			From = To;
		}
	};
	const FBWRingStep& Step = Ring.GetStep();
	Circle(FVector2D(FVector(Step.To)), Step.ToRadius, FLinearColor(1.f, 1.f, 1.f, 0.9f), Thick * 0.75f);
	Circle(FVector2D(Ring.GetMiddle()), Ring.GetRadius(), Accent, Thick);
}

void SBWHud::PaintRoyale(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWGameState* Mode = ABWGameState::Get(&Player);
	const ABWPlayerCharacter* Fighter = Player.GetFighter();
	const ABWPlayerState* Mine = Player.GetPlayerState<ABWPlayerState>();
	const ABWRing* Ring = Mode->GetRing();
	const float X = D.Left + 58.f;
	D.Gradient(X - 58.f, 886.f, 460.f, 150.f, FLinearColor(0.f, 0.f, 0.f, 0.5f), FLinearColor(0.f, 0.f, 0.f, 0.f), true);
	const int32 Left = Mode->CountLeft();
	D.Text(FString::Printf(TEXT("%d LEFT"), Left), X, 892.f, 42.f, Left <= 3 ? Accent : White);
	if (Mine) { D.Text(FString::Printf(TEXT("%d %s"), Mine->Kills, Mine->Kills == 1 ? TEXT("KILL") : TEXT("KILLS")), X + 150.f, 904.f, 26.f, White); }

	const FVector Here = Fighter ? Fighter->GetActorLocation() : Player.PlayerCameraManager->GetCameraLocation();
	if (Ring && Mode->IsPlaying())
	{
		const bool bMoving = Ring->IsMoving();
		const bool bFine = Ring->WillCover(Here);
		D.Text(FString::Printf(TEXT("%s %s"), bMoving ? TEXT("RING CLOSING") : TEXT("RING MOVES IN"), *Clockwise(Ring->GetCountdown())), X, 944.f, 25.f, bMoving ? Danger : Ring->GetCountdown() < 15.f ? Accent : White);
		const float Short = ((float)FVector::Dist2D(Here, FVector(Ring->GetStep().To)) - Ring->GetStep().ToRadius) * 0.01f;
		if (Fighter && !Fighter->IsDropping()) { D.Text(bFine ? FString(TEXT("You are inside the next circle")) : FString::Printf(TEXT("%.0f m to the next circle"), FMath::Max(1.f, Short)), X, 974.f, 21.f, bFine ? Dim : Accent, 0.f, false); }
	}
	if (!Fighter) { return; }

	// Armour, a plate at a time.
	const int32 Plates = FMath::RoundToInt(ABWCharacter::MostArmour / ABWCharacter::PlateStops);
	for (int32 i = 0; i < Plates; ++i)
	{
		const float Full = FMath::Clamp(Fighter->GetArmour() / ABWCharacter::PlateStops - i, 0.f, 1.f);
		D.Rect(X + i * 78.f, 1008.f, 72.f, 12.f, FLinearColor(0.f, 0.f, 0.f, 0.5f));
		D.Rect(X + i * 78.f, 1008.f, 72.f, 12.f, FLinearColor(1.f, 1.f, 1.f, 0.10f));
		if (Full > 0.f) { D.Rect(X + i * 78.f, 1008.f, 72.f * Full, 12.f, Ours()); }
	}

	const float Middle = D.Width * 0.5f;
	if (Fighter->IsDropping())
	{
		const ABWPlane* Plane = Mode->GetPlane();
		const TCHAR* Key = Player.IsUsingGamepad() ? TEXT("A") : TEXT("SPACE");
		if (Fighter->GetDrop() == EBWDrop::Aboard)
		{
			const bool bOpen = Plane && Plane->IsOpen() && Mode->IsPlaying();
			if (bOpen) { D.Text(FString::Printf(TEXT("%s  JUMP"), Key), Middle, 760.f, 40.f, White, 0.5f); }
			if (Mode->IsPlaying()) { D.Text(Player.IsUsingGamepad() ? TEXT("VIEW  MAP") : TEXT("M  MAP"), Middle, 812.f, 22.f, Dim, 0.5f, false); }
			return;
		}
		const bool bChute = Fighter->GetDrop() == EBWDrop::Chute;
		D.Text(FString::Printf(TEXT("%.0f M"), Fighter->GetFall() * 0.01f), Middle, 742.f, 52.f, White, 0.5f);
		if (bChute) { D.Text(TEXT("Steer for a roof, a street or somebody's head"), Middle, 804.f, 22.f, Dim, 0.5f, false); }
		else
		{
			D.Text(FString::Printf(TEXT("%s  PARACHUTE"), Key), Middle, 804.f, 30.f, White, 0.5f);
			D.Text(FString::Printf(TEXT("It opens by itself at %.0f m. Look down to fall faster"), ABWCharacter::OpensAt * 0.01f), Middle, 844.f, 21.f, Dim, 0.5f, false);
		}
		return;
	}

	// Left behind: the colour goes out of everything, and it says which way is back.
	const float Outside = Ring && Mode->IsPlaying() ? Ring->GetDistance(Here) : -1.f;
	if (Outside <= 0.f) { return; }
	const float Pulse = 0.5f + 0.5f * FMath::Sin((float)Player.GetWorld()->GetRealTimeSeconds() * 5.f);
	const FLinearColor Edge(0.95f, 0.30f, 0.02f, 0.30f + 0.12f * Pulse);
	const FLinearColor None(0.95f, 0.30f, 0.02f, 0.f);
	D.Rect(0.f, 0.f, D.Width, 1080.f, FLinearColor(0.30f, 0.08f, 0.f, 0.16f));
	D.Gradient(0.f, 0.f, D.Width, 260.f, Edge, None, false);
	D.Gradient(0.f, 820.f, D.Width, 260.f, None, Edge, false);
	D.Gradient(0.f, 0.f, 300.f, 1080.f, Edge, None, true);
	D.Gradient(D.Width - 300.f, 0.f, 300.f, 1080.f, None, Edge, true);
	D.Text(TEXT("OUTSIDE THE RING"), Middle, 204.f, 40.f, Danger, 0.5f);
	D.Text(FString::Printf(TEXT("%.0f m to get back in"), FMath::Max(1.f, Outside * 0.01f)), Middle, 250.f, 26.f, White, 0.5f, false);
	const float Turn = FMath::DegreesToRadians(FRotator::NormalizeAxis((float)((Ring->GetMiddle() - Here).Rotation().Yaw - Player.PlayerCameraManager->GetCameraRotation().Yaw)) - 90.f);
	const FVector2D Way(FMath::Cos(Turn), FMath::Sin(Turn));
	const FVector2D Side(-Way.Y, Way.X);
	const FVector2D Tip = FVector2D(Middle, 318.0) + Way * 24.0;
	D.Triangles({ Tip, Tip - Way * 30.0 + Side * 15.0, Tip - Way * 30.0 - Side * 15.0 }, { Accent });
}

void SBWHud::PaintLoot(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWPlayerCharacter* Me = Player.GetFighter();
	const ABWGameState* Mode = ABWGameState::Get(&Player);
	const FBWHudFeed& Feed = Player.GetFeed();
	if (!Me || Me->IsDropping() || Me->IsScopedIn()) { return; }
	const FVector Eye = Player.PlayerCameraManager->GetCameraLocation();
	for (const ABWLoot* Thing : Mode->GetLoot())
	{
		if (!Thing || Thing->IsTaken() || FVector::DistSquared(Thing->GetActorLocation(), Eye) > FMath::Square(900.0)) { continue; }
		FVector2D At;
		float Metres = 0.f;
		if (!Place(D, Player, Thing->GetActorLocation() + FVector(0.f, 0.f, 34.f), At, Metres)) { continue; }
		const float Fade = FMath::GetMappedRangeValueClamped(FVector2D(4.f, 9.f), FVector2D(0.9f, 0.f), Metres);
		const bool bMine = Thing == Feed.Loot.Get();
		D.Text(Thing->GetLabel(), (float)At.X, (float)At.Y - 12.f, bMine ? 21.f : 18.f, FLinearColor(1.f, 1.f, 1.f, bMine ? 1.f : Fade), 0.5f, bMine);
	}
	if (const ABWLoot* Gun = Feed.Loot.Get(); Gun && Feed.Use == EBWUse::None)
	{
		const TCHAR* Key = Player.IsUsingGamepad() ? TEXT("D-PAD UP") : TEXT("F");
		const bool bHave = Me->Has(Gun->GetGun());
		D.Text(FString::Printf(TEXT("%s  %s %s"), Key, bHave ? TEXT("ROUNDS FOR THE") : TEXT("TAKE THE"), *Gun->GetLabel().ToUpper()), D.Width * 0.5f, 664.f, 27.f, White, 0.5f);
		// It is two guns and the pistol. Say what would be left behind.
		if (!bHave && Me->GetGuns().Num() > 2)
		{
			const EBWWeapon Old = Me->GetWeapon() == EBWWeapon::Pistol ? Me->GetGuns()[0] : Me->GetWeapon();
			D.Text(FString::Printf(TEXT("and leave the %s"), FBWData::Weapon(Old).DisplayName), D.Width * 0.5f, 698.f, 21.f, Dim, 0.5f, false);
		}
	}
	const float Ago = (float)(Player.GetWorld()->GetRealTimeSeconds() - Feed.FoundTime);
	if (Ago < 1.8f) { D.Text(TEXT("+ ") + Feed.Found, D.Right - 58.f, 894.f - Ago * 10.f, 24.f, FLinearColor(White.R, White.G, White.B, FMath::Clamp((1.8f - Ago) * 2.f, 0.f, 1.f)), 1.f); }

	// What else you have on you, over the rounds for what is in your hands.
	float Y = 1040.f;
	int32 Number = 1;
	FString Line;
	for (const EBWWeapon Gun : Me->GetGuns()) { Line += FString::Printf(TEXT("%s%d  %s"), Number > 1 ? TEXT("      ") : TEXT(""), Number, FBWData::Weapon(Gun).DisplayName), ++Number; }
	if (!Me->IsRiding()) { D.Text(Line, D.Right - 58.f, Y, 18.f, Dim, 1.f, false); }
}
