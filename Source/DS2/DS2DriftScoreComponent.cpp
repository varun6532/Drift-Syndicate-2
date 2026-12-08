#include "DS2DriftScoreComponent.h"

#include "Components/PrimitiveComponent.h"
#include "DS2PlayerState.h"
#include "DS2RaceGameState.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

UDS2DriftScoreComponent::UDS2DriftScoreComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics; // read velocity after DriftMaster's physics step
	SetIsReplicatedByDefault(false); // server-only; results replicate through PlayerState
}

float UDS2DriftScoreComponent::ComputeSlipAngleDeg(const FVector& Forward, const FVector& Velocity)
{
	const FVector F = FVector(Forward.X, Forward.Y, 0.0).GetSafeNormal();
	const FVector V = FVector(Velocity.X, Velocity.Y, 0.0).GetSafeNormal();
	if (F.IsNearlyZero() || V.IsNearlyZero())
	{
		return 0.0f;
	}
	return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(F, V), -1.0, 1.0)));
}

ADS2PlayerState* UDS2DriftScoreComponent::GetOwnerPlayerState() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	return Pawn ? Pawn->GetPlayerState<ADS2PlayerState>() : nullptr;
}

bool UDS2DriftScoreComponent::IsScoringAllowed() const
{
	const ADS2RaceGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADS2RaceGameState>() : nullptr;
	if (!GS) return false;
	const ADS2PlayerState* PS = GetOwnerPlayerState();
	if (PS && PS->HasFinishedRace()) return false;
	return GS->GetRacePhase() == EDS2RacePhase::Racing || GS->GetRacePhase() == EDS2RacePhase::FreeDrive;
}

void UDS2DriftScoreComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	AActor* Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority())
	{
		return;
	}
	ADS2PlayerState* PS = GetOwnerPlayerState();
	const UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(Owner->GetRootComponent());
	if (!PS || !Body)
	{
		return;
	}

	if (!IsScoringAllowed())
	{
		if (bInDrift || PendingPoints > 0.0f)
		{
			bInDrift = false; PendingPoints = 0.0f; Multiplier = 1.0f; Combo = 0;
			PS->AuthSetDriftLive(false, 0, 1.0f, 0);
		}
		return;
	}

	const FVector Velocity = Body->GetComponentVelocity();
	const float SpeedKmh = static_cast<float>(Velocity.Size2D() * 0.036); // cm/s -> km/h
	const float Slip = ComputeSlipAngleDeg(Owner->GetActorForwardVector(), Velocity);

	// Speed history for crash detection
	SampleAccumulator += DeltaTime;
	bool bCrashed = false;
	if (SampleAccumulator >= 0.125f)
	{
		SampleAccumulator = 0.0f;
		SpeedHistory[2] = SpeedHistory[1];
		SpeedHistory[1] = SpeedHistory[0];
		SpeedHistory[0] = SpeedKmh;
		const float Before = SpeedHistory[2];
		bCrashed = Before > MinSpeedKmh && SpeedKmh < Before * (1.0f - CrashSpeedLossRatio);
	}
	const bool bSpun = Slip > MaxSlipDeg && SpeedKmh > MinSpeedKmh * 0.5f;
	const bool bDriftCondition = SpeedKmh >= MinSpeedKmh && Slip >= MinSlipDeg && Slip <= MaxSlipDeg;

	TimeSinceBank += DeltaTime;

	if (bInDrift && (bCrashed || bSpun))
	{
		LoseCombo(PS);
		return;
	}

	if (bDriftCondition)
	{
		if (!bInDrift)
		{
			bInDrift = true;
			if (TimeSinceBank <= ChainWindowSeconds && Combo > 0)
			{
				Multiplier = FMath::Min(MaxMultiplier, Multiplier + MultiplierStep);
			}
			else
			{
				Multiplier = 1.0f;
				Combo = 0;
			}
		}
		TimeSinceDriftCondition = 0.0f;
		PendingPoints += Slip * SpeedKmh * PointsPerDegKmhSecond * DeltaTime;
	}
	else if (bInDrift)
	{
		TimeSinceDriftCondition += DeltaTime;
		if (TimeSinceDriftCondition >= EndGraceSeconds)
		{
			Bank(PS);
			return;
		}
	}
	else if (TimeSinceBank > ChainWindowSeconds && (Combo != 0 || Multiplier != 1.0f))
	{
		Combo = 0;
		Multiplier = 1.0f;
	}

	PS->AuthSetDriftLive(bInDrift, FMath::RoundToInt(PendingPoints), Multiplier, Combo);
}

void UDS2DriftScoreComponent::Bank(ADS2PlayerState* PS)
{
	const int32 Points = FMath::RoundToInt(PendingPoints * Multiplier);
	bInDrift = false;
	PendingPoints = 0.0f;
	TimeSinceBank = 0.0f;
	if (Points > 0)
	{
		++Combo;
		PS->AuthPushDriftEvent(EDS2DriftEventType::Banked, Points);
	}
	PS->AuthSetDriftLive(false, 0, Multiplier, Combo);
}

void UDS2DriftScoreComponent::LoseCombo(ADS2PlayerState* PS)
{
	const int32 Lost = FMath::RoundToInt(PendingPoints * Multiplier);
	bInDrift = false;
	PendingPoints = 0.0f;
	Multiplier = 1.0f;
	Combo = 0;
	TimeSinceBank = 1000.0f;
	PS->AuthPushDriftEvent(EDS2DriftEventType::ComboLost, Lost);
	PS->AuthSetDriftLive(false, 0, 1.0f, 0);
}
