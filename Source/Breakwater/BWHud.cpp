#include "BWHud.h"
#include "BWDraw.h"
#include "BWGameMode.h"
#include "BWPlayerCharacter.h"
#include "BWPlayerController.h"
#include "BWSettings.h"
#include "BWYard.h"
#include "Engine/World.h"
#include "Misc/App.h"

using namespace BWColour;

void SBWHud::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;
	SetVisibility(EVisibility::HitTestInvisible);
	SetCanTick(false);
	ForceVolatile(true);
}

int32 SBWHud::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const ABWPlayerController* Player = Owner.Get();
	const ABWGameMode* Mode = Player && Player->GetWorld() ? Player->GetWorld()->GetAuthGameMode<ABWGameMode>() : nullptr;
	if (!Mode) { return LayerId; }

	FBWDraw D(AllottedGeometry, OutDrawElements, LayerId);
	const UBWSettings* Settings = UBWSettings::Get();
	if (Settings && Settings->bShowFps)
	{
		SmoothedFrame = FMath::Lerp(SmoothedFrame, (float)FApp::GetDeltaTime(), 0.06f);
		D.Text(FString::Printf(TEXT("%.0f FPS   %.1f MS"), 1.f / FMath::Max(SmoothedFrame, 0.0001f), SmoothedFrame * 1000.f), D.Width - 24.f, 12.f, 17.f, Dim, 1.f, false);
	}
	if (Mode->GetPhase() == EBWMatchPhase::Menu || Mode->GetPhase() == EBWMatchPhase::Finished) { return LayerId + 1; }

	const ABWPlayerCharacter* Fighter = Player->GetFighter();
	if (Fighter)
	{
		PaintVitals(D, *Player);
		++LayerId;
		if (Fighter->IsScopedIn()) { PaintScope(D); }
		++LayerId;
		PaintCrosshair(D, *Player);
		PaintAmmo(D, *Player);
	}
	++LayerId;
	PaintRadar(D, *Player);
	++LayerId;
	PaintScore(D, *Player);
	PaintFeed(D, *Player);
	if (Player->GetFeed().bDead && !Fighter) { PaintDeath(D, *Player); }

	if (Mode->GetPhase() == EBWMatchPhase::Countdown)
	{
		D.Text(TEXT("FREE-FOR-ALL"), D.Width * 0.5f, 296.f, 54.f, White, 0.5f);
		D.Text(FString::Printf(TEXT("First to %d eliminations"), Mode->GetOptions().ScoreLimit), D.Width * 0.5f, 366.f, 25.f, Dim, 0.5f, false);
		D.Text(FString::FromInt(FMath::CeilToInt(Mode->GetCountdown())), D.Width * 0.5f, 410.f, 92.f, Accent, 0.5f);
	}
	if (Player->GetFeed().bScoreboard)
	{
		++LayerId;
		const float W = 860.f;
		D.Rect(0.f, 0.f, D.Width, 1080.f, FLinearColor(0.f, 0.f, 0.f, 0.45f));
		++LayerId;
		PaintStandings(D, *Player, (D.Width - W) * 0.5f, 250.f, W);
	}
	return LayerId + 1;
}

void SBWHud::PaintVitals(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWPlayerCharacter* Fighter = Player.GetFighter();
	// No health bar: the edges close in as you take damage and clear as you recover.
	const float Hurt = FMath::Clamp(1.f - Fighter->GetHealthFraction(), 0.f, 1.f);
	const float Edge = FMath::Clamp(Hurt * 0.85f + Fighter->GetDamageFlash() * 0.35f, 0.f, 0.95f);
	if (Edge > 0.02f)
	{
		const float Pulse = Hurt > 0.6f ? 0.88f + 0.12f * FMath::Sin((float)Player.GetWorld()->GetRealTimeSeconds() * 7.f) : 1.f;
		const FLinearColor In(0.16f, 0.004f, 0.002f, Edge * Pulse * 0.92f);
		const FLinearColor None(0.16f, 0.004f, 0.002f, 0.f);
		const float Depth = 170.f + 230.f * Hurt;
		D.Gradient(0.f, 0.f, D.Width, Depth * 0.8f, In, None, false);
		D.Gradient(0.f, 1080.f - Depth * 0.8f, D.Width, Depth * 0.8f, None, In, false);
		D.Gradient(0.f, 0.f, Depth * 1.25f, 1080.f, In, None, true);
		D.Gradient(D.Width - Depth * 1.25f, 0.f, Depth * 1.25f, 1080.f, None, In, true);
	}

	// Arcs that point at whoever is shooting you.
	const double Now = Player.GetWorld()->GetRealTimeSeconds();
	const FVector2D Centre(D.Width * 0.5f, 540.f);
	for (const FBWDamageMark& Mark : Player.GetFeed().Hurts)
	{
		const FVector To = Mark.From - Player.PlayerCameraManager->GetCameraLocation();
		const float Relative = FMath::DegreesToRadians(FRotator::NormalizeAxis(To.Rotation().Yaw - Player.PlayerCameraManager->GetCameraRotation().Yaw));
		const float Fade = 1.f - FMath::Clamp((float)(Now - Mark.Time) / 1.6f, 0.f, 1.f);
		TArray<FVector2D> Points;
		TArray<FLinearColor> Colours;
		const int32 Segments = 12;
		for (int32 i = 0; i < Segments; ++i)
		{
			auto At = [&](float T, float Radius)
			{
				const float A = Relative + (T - 0.5f) * 0.62f - UE_HALF_PI;
				return Centre + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Radius;
			};
			auto Shade = [&](float T) { return FLinearColor(0.95f, 0.12f, 0.05f, Fade * 0.9f * FMath::Sin(T * UE_PI)); };
			const float T0 = (float)i / Segments;
			const float T1 = (float)(i + 1) / Segments;
			Points.Append({ At(T0, 205.f), At(T1, 205.f), At(T1, 222.f), At(T0, 205.f), At(T1, 222.f), At(T0, 222.f) });
			Colours.Append({ Shade(T0), Shade(T1), Shade(T1), Shade(T0), Shade(T1), Shade(T0) });
		}
		D.Triangles(Points, Colours);
	}
}

void SBWHud::PaintCrosshair(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWPlayerCharacter* Fighter = Player.GetFighter();
	const FVector2D C(D.Width * 0.5f, 540.f);
	const float Hide = FMath::Clamp(1.f - Fighter->GetAimAlpha() * 2.2f, 0.f, 1.f) * (Fighter->IsSprinting() ? 0.f : 1.f) * (Fighter->IsReloading() ? 0.35f : 1.f);
	if (Hide > 0.02f)
	{
		// The gap is the real spread: shots land inside the lines.
		const float Pixels = FMath::Tan(FMath::DegreesToRadians(Fighter->GetSpread())) / FMath::Tan(FMath::DegreesToRadians(Fighter->GetCurrentFOV() * 0.5f)) * D.Width * 0.5f;
		const float Gap = FMath::Clamp(Pixels, 5.f, 160.f);
		const FLinearColor Ink(0.94f, 0.95f, 0.94f, 0.88f * Hide);
		const FLinearColor Outline(0.f, 0.f, 0.f, 0.38f * Hide);
		auto Bar = [&](float X, float Y, float W, float H)
		{
			D.Rect(C.X + X - 1.f, C.Y + Y - 1.f, W + 2.f, H + 2.f, Outline);
			D.Rect(C.X + X, C.Y + Y, W, H, Ink);
		};
		Bar(-Gap - 13.f, -1.f, 13.f, 2.f);
		Bar(Gap, -1.f, 13.f, 2.f);
		Bar(-1.f, -Gap - 13.f, 2.f, 13.f);
		Bar(-1.f, Gap, 2.f, 13.f);
	}

	const FBWHudFeed& Feed = Player.GetFeed();
	const double Now = Player.GetWorld()->GetRealTimeSeconds();
	const float Kill = 1.f - FMath::Clamp((float)(Now - Feed.LastKill) / 0.55f, 0.f, 1.f);
	const float Hit = 1.f - FMath::Clamp((float)(Now - Feed.LastHit) / 0.22f, 0.f, 1.f);
	const float Mark = FMath::Max(Kill, Hit);
	if (Mark > 0.f)
	{
		const FLinearColor Ink = Kill > 0.f ? FLinearColor(0.95f, 0.10f, 0.05f, Mark) : Feed.bLastHitHead ? FLinearColor(1.f, 0.72f, 0.18f, Mark) : FLinearColor(1.f, 1.f, 1.f, Mark);
		const float In = 9.f + (1.f - Mark) * 5.f + Kill * 4.f;
		const float Length = Kill > 0.f ? 17.f : 12.f;
		for (const FVector2D& Way : { FVector2D(1.0, 1.0), FVector2D(-1.0, 1.0), FVector2D(1.0, -1.0), FVector2D(-1.0, -1.0) }) { D.Line(C + Way * In, C + Way * (In + Length), Ink, Kill > 0.f ? 3.2f : 2.2f); }
	}

	const float Banner = 1.f - FMath::Clamp(((float)(Now - Feed.LastKill) - 1.3f) / 0.5f, 0.f, 1.f);
	if (Now - Feed.LastKill < 1.8 && !Feed.LastVictim.IsEmpty())
	{
		D.Text(TEXT("ELIMINATED"), C.X, 652.f, 21.f, FLinearColor(Danger.R, Danger.G, Danger.B, Banner), 0.5f);
		D.Text(Feed.LastVictim.ToUpper(), C.X, 676.f, 35.f, FLinearColor(1.f, 1.f, 1.f, Banner), 0.5f);
		if (Feed.bLastHitHead) { D.Text(TEXT("HEADSHOT"), C.X, 720.f, 19.f, FLinearColor(1.f, 0.72f, 0.18f, Banner), 0.5f); }
	}
}

void SBWHud::PaintScope(FBWDraw& D) const
{
	const FVector2D C(D.Width * 0.5f, 540.f);
	const float R = 455.f;
	const float Far = D.Width;
	TArray<FVector2D> Points;
	TArray<FLinearColor> Colours;
	const FLinearColor Black(0.f, 0.f, 0.f, 1.f);
	const FLinearColor Clear(0.f, 0.f, 0.f, 0.f);
	const int32 Segments = 96;
	auto Ring = [&](float A, float B, const FLinearColor& Inner, const FLinearColor& Outer)
	{
		for (int32 i = 0; i < Segments; ++i)
		{
			const float A0 = UE_TWO_PI * i / Segments;
			const float A1 = UE_TWO_PI * (i + 1) / Segments;
			const FVector2D U(FMath::Cos(A0), FMath::Sin(A0));
			const FVector2D V(FMath::Cos(A1), FMath::Sin(A1));
			Points.Append({ C + U * A, C + V * A, C + V * B, C + U * A, C + V * B, C + U * B });
			Colours.Append({ Inner, Inner, Outer, Inner, Outer, Outer });
		}
	};
	Ring(R * 0.80f, R, Clear, FLinearColor(0.f, 0.f, 0.f, 0.94f));
	Ring(R, Far, Black, Black);
	D.Triangles(Points, Colours);

	const FLinearColor Ink(0.01f, 0.01f, 0.01f, 0.92f);
	D.Rect(C.X - R, C.Y - 0.9f, R - 26.f, 1.8f, Ink);
	D.Rect(C.X + 26.f, C.Y - 0.9f, R - 26.f, 1.8f, Ink);
	D.Rect(C.X - 0.9f, C.Y + 26.f, 1.8f, R - 26.f, Ink);
	D.Rect(C.X - R, C.Y - 3.f, R * 0.45f, 6.f, Ink);
	D.Rect(C.X + R * 0.55f, C.Y - 3.f, R * 0.45f, 6.f, Ink);
	D.Rect(C.X - 3.f, C.Y + R * 0.55f, 6.f, R * 0.45f, Ink);
	for (int32 i = 1; i <= 4; ++i)
	{
		const float S = i * 46.f;
		D.Rect(C.X - S - 0.8f, C.Y - 6.f, 1.6f, 12.f, Ink);
		D.Rect(C.X + S - 0.8f, C.Y - 6.f, 1.6f, 12.f, Ink);
		D.Rect(C.X - 6.f, C.Y + S - 0.8f, 12.f, 1.6f, Ink);
	}
	D.Rect(C.X - 1.8f, C.Y - 1.8f, 3.6f, 3.6f, FLinearColor(1.f, 0.05f, 0.02f, 1.f));
}

void SBWHud::PaintAmmo(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWPlayerCharacter* Fighter = Player.GetFighter();
	const FBWWeaponSpec& Spec = Fighter->GetSpec();
	const float Right = D.Width - 58.f;
	const int32 Ammo = Fighter->GetAmmo();
	const bool bLow = Ammo <= Spec.MagazineSize / 4;
	D.Gradient(Right - 340.f, 934.f, 398.f, 96.f, FLinearColor(0.f, 0.f, 0.f, 0.f), FLinearColor(0.f, 0.f, 0.f, 0.5f), true);
	D.Text(FString::Printf(TEXT("%d"), Fighter->GetReserve()), Right, 962.f, 31.f, Dim, 1.f, false);
	D.Text(FString::Printf(TEXT("%d"), Ammo), Right - 74.f, 930.f, 70.f, bLow ? Danger : White, 1.f);
	D.Text(Spec.DisplayName, Right, 1010.f, 20.f, Dim, 1.f, false);

	// One tick per round.
	const float W = 172.f;
	const float Each = W / Spec.MagazineSize;
	for (int32 i = 0; i < Spec.MagazineSize; ++i) { D.Rect(Right - 74.f - 118.f - W + i * Each, 976.f, FMath::Max(1.2f, Each - 1.8f), 15.f, i < Ammo ? (bLow ? Danger : White) : FLinearColor(1.f, 1.f, 1.f, 0.14f)); }

	if (Fighter->IsReloading())
	{
		const float BarW = 180.f;
		D.Rect(D.Width * 0.5f - BarW * 0.5f, 606.f, BarW, 4.f, FLinearColor(0.f, 0.f, 0.f, 0.5f));
		D.Rect(D.Width * 0.5f - BarW * 0.5f, 606.f, BarW * Fighter->GetReloadAlpha(), 4.f, White);
	}
	else if (bLow && Fighter->GetReserve() > 0)
	{
		D.Text(Player.IsUsingGamepad() ? TEXT("X  RELOAD") : TEXT("R  RELOAD"), D.Width * 0.5f, 596.f, 23.f, White, 0.5f);
	}
}

void SBWHud::PaintScore(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWGameMode* Mode = Player.GetWorld()->GetAuthGameMode<ABWGameMode>();
	const TArray<ABWPlayerState*> Table = Mode->GetStandings();
	if (!Table.Num()) { return; }
	const ABWPlayerState* Mine = Player.GetPlayerState<ABWPlayerState>();
	const int32 Rank = Table.IndexOfByPredicate([Mine](const ABWPlayerState* S) { return S == Mine; });
	const ABWPlayerState* Rival = Rank == 0 && Table.Num() > 1 ? Table[1] : Table[0];
	const int32 Limit = FMath::Max(1, Mode->GetOptions().ScoreLimit);

	const float X = 58.f;
	const int32 Left = FMath::CeilToInt(Mode->GetTimeRemaining());
	D.Gradient(X - 58.f, 924.f, 400.f, 108.f, FLinearColor(0.f, 0.f, 0.f, 0.5f), FLinearColor(0.f, 0.f, 0.f, 0.f), true);
	D.Text(FString::Printf(TEXT("%d:%02d"), Left / 60, Left % 60), X, 930.f, 31.f, Left <= 30 && Mode->IsPlaying() ? Danger : White);
	static const TCHAR* Places[] = { TEXT("1ST"), TEXT("2ND"), TEXT("3RD") };
	D.Text(Rank >= 0 && Rank < 3 ? FString(Places[Rank]) : FString::Printf(TEXT("%dTH"), Rank + 1), X + 86.f, 930.f, 31.f, Rank == 0 ? Accent : White);

	auto Bar = [&](float Y, const FString& Name, int32 Kills, const FLinearColor& Ink)
	{
		D.Rect(X, Y, 232.f, 22.f, FLinearColor(0.f, 0.f, 0.f, 0.45f));
		D.Rect(X, Y, 232.f * FMath::Clamp((float)Kills / Limit, 0.f, 1.f), 22.f, FLinearColor(Ink.R, Ink.G, Ink.B, 0.72f));
		D.Text(Name.ToUpper(), X + 7.f, Y - 1.f, 17.f, White, 0.f, false);
		D.Text(FString::FromInt(Kills), X + 246.f, Y - 6.f, 25.f, White);
	};
	Bar(972.f, TEXT("You"), Mine ? Mine->Kills : 0, Friendly * 0.6f);
	if (Rival && Rival != Mine) { Bar(1000.f, Rival->GetPlayerName(), Rival->Kills, Danger * 0.8f); }
}

void SBWHud::PaintRadar(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWYard* Yard = ABWYard::Get(&Player);
	const APawn* Me = Player.GetPawn();
	if (!Yard || !Me || !Player.GetFighter()) { return; }

	const float Size = 236.f;
	const FVector2D Corner(58.f, 48.f);
	const FVector2D Centre = Corner + FVector2D(Size * 0.5f);
	const float Zoom = Size / 3600.f;		// 36 m across
	const float Yaw = FMath::DegreesToRadians(Player.GetControlRotation().Yaw);
	const FVector2D Forward(FMath::Cos(Yaw), FMath::Sin(Yaw));
	const FVector2D Side(-Forward.Y, Forward.X);
	const FVector2D Here(Me->GetActorLocation());
	auto ToRadar = [&](const FVector2D& World)
	{
		const FVector2D Delta = World - Here;
		return Centre + FVector2D(FVector2D::DotProduct(Delta, Side), -FVector2D::DotProduct(Delta, Forward)) * Zoom;
	};

	D.Rect(Corner.X, Corner.Y, Size, Size, FLinearColor(0.012f, 0.016f, 0.018f, 0.66f));
	++D.Layer;
	const FPaintGeometry Window = D.Box(Corner.X, Corner.Y, Size, Size);
	D.Out.PushClip(FSlateClippingZone(Window));

	TArray<FVector2D> Points;
	TArray<FLinearColor> Colours;
	for (const FBWMapBlock& B : Yard->Blocks)
	{
		if (FVector2D::Distance(B.Centre, Here) > 3400.f) { continue; }
		const float A = FMath::DegreesToRadians(B.Yaw);
		const FVector2D U = FVector2D(FMath::Cos(A), FMath::Sin(A)) * B.HalfSize.X;
		const FVector2D V = FVector2D(-FMath::Sin(A), FMath::Cos(A)) * B.HalfSize.Y;
		const FVector2D P0 = ToRadar(B.Centre - U - V);
		const FVector2D P1 = ToRadar(B.Centre + U - V);
		const FVector2D P2 = ToRadar(B.Centre + U + V);
		const FVector2D P3 = ToRadar(B.Centre - U + V);
		Points.Append({ P0, P1, P2, P0, P2, P3 });
		const FLinearColor Ink = B.bTall ? FLinearColor(0.42f, 0.45f, 0.46f, 0.85f) : FLinearColor(0.24f, 0.26f, 0.27f, 0.8f);
		for (int32 i = 0; i < 6; ++i) { Colours.Add(Ink); }
	}
	if (Points.Num()) { D.Triangles(Points, Colours); }
	++D.Layer;

	const double Now = Player.GetWorld()->GetRealTimeSeconds();
	for (const FBWRadarBlip& Blip : Player.GetFeed().Blips)
	{
		const ABWCharacter* Who = Blip.Who.Get();
		if (!Who || !Who->IsAlive()) { continue; }
		FVector2D At = ToRadar(FVector2D(Who->GetActorLocation()));
		At.X = FMath::Clamp(At.X, Corner.X + 5.f, Corner.X + Size - 5.f);
		At.Y = FMath::Clamp(At.Y, Corner.Y + 5.f, Corner.Y + Size - 5.f);
		const float Fade = 1.f - FMath::Clamp((float)(Now - Blip.Time) / 2.2f, 0.f, 1.f);
		D.Rect(At.X - 4.5f, At.Y - 4.5f, 9.f, 9.f, FLinearColor(Danger.R, Danger.G, Danger.B, Fade));
	}
	D.Triangles({ Centre + FVector2D(0.0, -9.0), Centre + FVector2D(7.0, 8.0), Centre + FVector2D(-7.0, 8.0) }, { Friendly });
	D.Out.PopClip();

	// North tick on the frame.
	D.Rect(Corner.X, Corner.Y + Size, Size, 2.f, FLinearColor(Accent.R, Accent.G, Accent.B, 0.8f));
}

void SBWHud::PaintFeed(FBWDraw& D, const ABWPlayerController& Player) const
{
	const double Now = Player.GetWorld()->GetRealTimeSeconds();
	float Y = 54.f;
	const TArray<FBWKillEntry>& Kills = Player.GetFeed().Kills;
	for (int32 i = Kills.Num() - 1; i >= 0; --i)
	{
		const FBWKillEntry& K = Kills[i];
		const float Fade = 1.f - FMath::Clamp((float)(Now - K.Time) - 5.f, 0.f, 1.f);
		const FString Gun = FString::Printf(TEXT("  [%s%s]  "), FBWData::Weapon(K.Weapon).AssetName, K.bHeadshot ? TEXT(" HEAD") : TEXT(""));
		const float Size = 21.f;
		const float WV = (float)D.Measure(K.Victim, Size).X;
		const float WG = (float)D.Measure(Gun, Size * 0.86f, false).X;
		const float WK = (float)D.Measure(K.Killer, Size).X;
		const float Right = D.Width - 58.f;
		const FLinearColor Mine(Friendly.R, Friendly.G, Friendly.B, Fade);
		const FLinearColor Other(White.R, White.G, White.B, Fade * 0.9f);
		D.Rect(Right - WV - WG - WK - 14.f, Y - 1.f, WV + WG + WK + 24.f, 29.f, FLinearColor(0.f, 0.f, 0.f, (K.bPlayerKiller || K.bPlayerVictim ? 0.62f : 0.34f) * Fade));
		D.Text(K.Victim, Right, Y, Size, K.bPlayerVictim ? Mine : Other, 1.f);
		D.Text(Gun, Right - WV, Y + 2.f, Size * 0.86f, FLinearColor(Dim.R, Dim.G, Dim.B, Fade), 1.f, false);
		D.Text(K.Killer, Right - WV - WG, Y, Size, K.bPlayerKiller ? Mine : Other, 1.f);
		Y += 33.f;
	}
}

void SBWHud::PaintDeath(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWGameMode* Mode = Player.GetWorld()->GetAuthGameMode<ABWGameMode>();
	const FBWHudFeed& Feed = Player.GetFeed();
	D.Gradient(0.f, 760.f, D.Width, 320.f, FLinearColor(0.f, 0.f, 0.f, 0.f), FLinearColor(0.f, 0.f, 0.f, 0.72f), false);
	D.Text(TEXT("ELIMINATED BY"), D.Width * 0.5f, 806.f, 22.f, Danger, 0.5f);
	D.Text(Feed.KilledBy.IsEmpty() ? FString(TEXT("THE YARD")) : Feed.KilledBy.ToUpper(), D.Width * 0.5f, 828.f, 50.f, White, 0.5f);
	D.Text(FString::Printf(TEXT("%s%s"), FBWData::Weapon(Feed.KilledWith).DisplayName, Feed.bKilledByHead ? TEXT("  /  HEADSHOT") : TEXT("")), D.Width * 0.5f, 890.f, 21.f, Dim, 0.5f, false);
	const float Wait = Mode->GetRespawnRemaining(&Player);
	D.Text(FString::Printf(TEXT("Back in %.1f"), Wait), D.Width * 0.5f, 926.f, 25.f, White, 0.5f, false);
	const float Full = FMath::Max(0.1f, Mode->GetOptions().RespawnDelay);
	D.Rect(D.Width * 0.5f - 130.f, 966.f, 260.f, 3.f, FLinearColor(1.f, 1.f, 1.f, 0.16f));
	D.Rect(D.Width * 0.5f - 130.f, 966.f, 260.f * FMath::Clamp(1.f - Wait / Full, 0.f, 1.f), 3.f, Accent);
}

void SBWHud::PaintStandings(FBWDraw& D, const ABWPlayerController& Player, float X, float Y, float W)
{
	const ABWGameMode* Mode = Player.GetWorld()->GetAuthGameMode<ABWGameMode>();
	if (!Mode) { return; }
	const float ColK = X + W - 330.f;
	const float ColD = X + W - 230.f;
	const float ColR = X + W - 130.f;
	const float ColS = X + W - 26.f;
	D.Text(TEXT("OPERATOR"), X + 64.f, Y, 18.f, Dim, 0.f, false);
	D.Text(TEXT("KILLS"), ColK, Y, 18.f, Dim, 1.f, false);
	D.Text(TEXT("DEATHS"), ColD, Y, 18.f, Dim, 1.f, false);
	D.Text(TEXT("K/D"), ColR, Y, 18.f, Dim, 1.f, false);
	D.Text(TEXT("STREAK"), ColS, Y, 18.f, Dim, 1.f, false);
	Y += 30.f;
	int32 Rank = 0;
	for (const ABWPlayerState* S : Mode->GetStandings())
	{
		++Rank;
		const bool bMe = S == Player.GetPlayerState<ABWPlayerState>();
		D.Rect(X, Y, W, 42.f, bMe ? FLinearColor(Friendly.R * 0.22f, Friendly.G * 0.22f, Friendly.B * 0.22f, 0.86f) : FLinearColor(0.012f, 0.014f, 0.016f, Rank % 2 ? 0.80f : 0.66f));
		if (bMe) { D.Rect(X, Y, 4.f, 42.f, Friendly); }
		D.Text(FString::FromInt(Rank), X + 38.f, Y + 7.f, 24.f, Rank == 1 ? Accent : Dim, 1.f);
		D.Text(S->GetPlayerName(), X + 64.f, Y + 7.f, 24.f, White);
		D.Text(FString::FromInt(S->Kills), ColK, Y + 7.f, 24.f, White, 1.f);
		D.Text(FString::FromInt(S->Deaths), ColD, Y + 7.f, 24.f, White, 1.f, false);
		D.Text(FString::Printf(TEXT("%.2f"), S->Deaths ? (float)S->Kills / S->Deaths : (float)S->Kills), ColR, Y + 7.f, 24.f, White, 1.f, false);
		D.Text(FString::FromInt(S->BestStreak), ColS, Y + 7.f, 24.f, White, 1.f, false);
		Y += 44.f;
	}
}
