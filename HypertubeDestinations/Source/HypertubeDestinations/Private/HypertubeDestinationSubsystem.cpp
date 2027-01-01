#include "HypertubeDestinationSubsystem.h"

#include "Buildables/FGBuildablePipeHyperJunction.h"
#include "Buildables/FGPipeHyperStart.h"
#include "Engine/World.h"
#include "FGCharacterMovementComponent.h"
#include "FGCharacterPlayer.h"
#include "FGPipeConnectionComponent.h"
#include "HypertubeRoutePlanner.h"
#include "Net/UnrealNetwork.h"
#include "Subsystem/SubsystemActorManager.h"

namespace
{
	constexpr int32 HypertubeDestinationMaxNameLength = 64;
	const TCHAR* HypertubeDestinationDefaultName = TEXT("Unnamed Hypertube Entrance");
}

AHypertubeDestinationSubsystem::AHypertubeDestinationSubsystem()
{
	ReplicationPolicy = ESubsystemReplicationPolicy::SpawnOnServer_Replicate;
}

void AHypertubeDestinationSubsystem::Init()
{
	Super::Init();
}

AHypertubeDestinationSubsystem* AHypertubeDestinationSubsystem::Get(const UObject* WorldContext)
{
	if (!IsValid(WorldContext) || !IsValid(WorldContext->GetWorld()))
	{
		return nullptr;
	}

	if (USubsystemActorManager* Manager = WorldContext->GetWorld()->GetSubsystem<USubsystemActorManager>())
	{
		return Manager->GetSubsystemActor<AHypertubeDestinationSubsystem>();
	}

	return nullptr;
}

AHypertubeDestinationSubsystem* AHypertubeDestinationSubsystem::GetHypertubeDestinationSubsystem(const UObject* WorldContext)
{
	return Get(WorldContext);
}

FGuid AHypertubeDestinationSubsystem::RegisterEntrance(AFGPipeHyperStart* Entrance)
{
	if (!HasAuthority() || !IsValid(Entrance))
	{
		return {};
	}

	if (FHypertubeDestinationRecord* Existing = FindMutableDestination(Entrance))
	{
		return Existing->DestinationId;
	}

	FHypertubeDestinationRecord& Record = Destinations.AddDefaulted_GetRef();
	Record.DestinationId = FGuid::NewGuid();
	Record.DisplayName = HypertubeDestinationDefaultName;
	Record.Entrance = Entrance;
	ForceNetUpdate();
	OnDestinationsChanged.Broadcast();
	return Record.DestinationId;
}

void AHypertubeDestinationSubsystem::MarkEntranceUnavailable(AFGPipeHyperStart* Entrance)
{
	if (!HasAuthority() || !IsValid(Entrance))
	{
		return;
	}

	++TopologyRevision;
	ActiveRoutes.Empty();
}

bool AHypertubeDestinationSubsystem::RemoveEntrance(AFGPipeHyperStart* Entrance)
{
	if (!HasAuthority() || !IsValid(Entrance))
	{
		return false;
	}

	const int32 RemovedCount = Destinations.RemoveAll([Entrance](const FHypertubeDestinationRecord& Record)
	{
		return Record.Entrance == Entrance;
	});

	if (RemovedCount > 0)
	{
		++TopologyRevision;
		ActiveRoutes.Empty();
		ForceNetUpdate();
		OnDestinationsChanged.Broadcast();
	}
	return RemovedCount > 0;
}

bool AHypertubeDestinationSubsystem::SetDestinationName(AFGCharacterPlayer* Player, AFGPipeHyperStart* Entrance, const FString& NewName)
{
	if (!HasAuthority() || !IsValid(Player) || !IsValid(Entrance))
	{
		return false;
	}

	FString SanitizedName = NewName.TrimStartAndEnd().Left(HypertubeDestinationMaxNameLength);
	if (SanitizedName.IsEmpty())
	{
		return false;
	}

	const TArray<FHypertubeDestinationRecord> ReachableDestinations = GetReachableDestinations(Player, Entrance);
	const bool bNameTaken = ReachableDestinations.ContainsByPredicate([&SanitizedName](const FHypertubeDestinationRecord& ExistingRecord)
	{
		return ExistingRecord.DisplayName.Equals(SanitizedName, ESearchCase::IgnoreCase);
	});
	if (bNameTaken)
	{
		return false;
	}

	FHypertubeDestinationRecord* Record = FindMutableDestination(Entrance);
	if (Record == nullptr)
	{
		RegisterEntrance(Entrance);
		Record = FindMutableDestination(Entrance);
	}

	if (Record == nullptr || Record->DisplayName == SanitizedName)
	{
		return Record != nullptr;
	}

	Record->DisplayName = MoveTemp(SanitizedName);
	ForceNetUpdate();
	OnDestinationsChanged.Broadcast();
	return true;
}

TArray<FHypertubeDestinationRecord> AHypertubeDestinationSubsystem::GetAvailableDestinations() const
{
	TArray<FHypertubeDestinationRecord> Result;
	for (const FHypertubeDestinationRecord& Record : Destinations)
	{
		if (Record.DestinationId.IsValid() && IsValid(Record.Entrance.Get()))
		{
			Result.Add(Record);
		}
	}

	Result.Sort([](const FHypertubeDestinationRecord& Left, const FHypertubeDestinationRecord& Right)
	{
		return Left.DisplayName < Right.DisplayName;
	});
	return Result;
}

TArray<FHypertubeDestinationRecord> AHypertubeDestinationSubsystem::GetReachableDestinations(AFGCharacterPlayer* Player, AFGPipeHyperStart* Source) const
{
	TArray<FHypertubeDestinationRecord> Result;
	if (!IsValid(Player) || !IsValid(Source))
	{
		return Result;
	}

	for (const FHypertubeDestinationRecord& Record : Destinations)
	{
		AFGPipeHyperStart* Destination = Record.Entrance.Get();
		if (!Record.DestinationId.IsValid() || !IsValid(Destination) || Destination == Source)
		{
			continue;
		}

		FHypertubeRoutePlan Route;
		if (UHypertubeRoutePlanner::FindRoute(Player, Source, Destination, Route))
		{
			Result.Add(Record);
		}
	}

	Result.Sort([](const FHypertubeDestinationRecord& Left, const FHypertubeDestinationRecord& Right)
	{
		return Left.DisplayName < Right.DisplayName;
	});
	return Result;
}

TArray<FHypertubeDestinationOption> AHypertubeDestinationSubsystem::GetReachableDestinationOptions(AFGCharacterPlayer* Player, AFGPipeHyperStart* Source) const
{
	TArray<FHypertubeDestinationOption> Result;
	for (const FHypertubeDestinationRecord& Record : GetReachableDestinations(Player, Source))
	{
		FHypertubeDestinationOption& Option = Result.AddDefaulted_GetRef();
		Option.DestinationId = Record.DestinationId;
		Option.DisplayName = Record.DisplayName;
	}
	return Result;
}

bool AHypertubeDestinationSubsystem::GetDestinationForEntrance(AFGPipeHyperStart* Entrance, FHypertubeDestinationRecord& OutDestination) const
{
	if (const FHypertubeDestinationRecord* Record = FindDestination(Entrance))
	{
		OutDestination = *Record;
		return true;
	}
	return false;
}

bool AHypertubeDestinationSubsystem::SelectDestination(AFGCharacterPlayer* Player, AFGPipeHyperStart* Source, AFGPipeHyperStart* Destination)
{
	if (!PlanRoute(Player, Source, Destination))
	{
		return false;
	}

	LastTrips.Remove(Player);
	return true;
}

bool AHypertubeDestinationSubsystem::PlanRoute(AFGCharacterPlayer* Player, AFGPipeHyperStart* Source, AFGPipeHyperStart* Destination)
{
	if (!HasAuthority() || !IsValid(Player))
	{
		return false;
	}

	const FHypertubeDestinationRecord* SourceRecord = FindDestination(Source);
	const FHypertubeDestinationRecord* DestinationRecord = FindDestination(Destination);
	if (SourceRecord == nullptr || DestinationRecord == nullptr)
	{
		return false;
	}

	FHypertubeRoutePlan Route;
	if (!UHypertubeRoutePlanner::FindRoute(Player, Source, Destination, Route))
	{
		return false;
	}

	Route.SourceId = SourceRecord->DestinationId;
	Route.DestinationId = DestinationRecord->DestinationId;
	Route.TopologyRevision = TopologyRevision;
	FHypertubeRoutePlan& StoredRoute = ActiveRoutes.FindOrAdd(Player);
	StoredRoute = MoveTemp(Route);
	return true;
}

bool AHypertubeDestinationSubsystem::SelectDestinationById(AFGCharacterPlayer* Player, AFGPipeHyperStart* Source, const FGuid& DestinationId)
{
	const FHypertubeDestinationRecord* DestinationRecord = FindDestination(DestinationId);
	if (DestinationRecord == nullptr)
	{
		return false;
	}
	return SelectDestination(Player, Source, DestinationRecord->Entrance.Get());
}

bool AHypertubeDestinationSubsystem::PrepareJunctionRoute(AFGCharacterPlayer* Player, AFGBuildablePipeHyperJunction* Junction, UFGPipeConnectionComponentBase* IncomingConnection,
														  UFGPipeConnectionComponentBase*& OutgoingConnection)
{
	OutgoingConnection = nullptr;
	if (!HasAuthority() || !IsValid(Player) || !IsValid(Junction) || !IsValid(IncomingConnection))
	{
		return false;
	}

	FHypertubeRoutePlan* Route = ActiveRoutes.Find(Player);
	if (Route == nullptr)
	{
		return false;
	}

	if (Route->TopologyRevision != TopologyRevision || !Route->Decisions.IsValidIndex(Route->CurrentDecisionIndex))
	{
		ActiveRoutes.Remove(Player);
		return false;
	}

	const FHypertubeRouteDecision& Decision = Route->Decisions[Route->CurrentDecisionIndex];
	if (Decision.Junction != Junction || Decision.IncomingConnection != IncomingConnection || !IsValid(Decision.OutgoingConnection.Get()))
	{
		if (Route->LastRoutedJunction.Get() == Junction)
		{
			ActiveRoutes.Remove(Player);
		}
		return false;
	}

	OutgoingConnection = Decision.OutgoingConnection.Get();
	return true;
}

bool AHypertubeDestinationSubsystem::TryRouteJunctionExit(AFGCharacterPlayer* Player, AFGBuildablePipeHyperJunction* Junction, UFGPipeConnectionComponentBase* VanillaExit, UFGPipeConnectionComponentBase*& OutExit)
{
	OutExit = VanillaExit;
	if (!HasAuthority() || !IsValid(Player) || !IsValid(Junction))
	{
		return false;
	}

	FHypertubeRoutePlan* Route = ActiveRoutes.Find(Player);
	if (Route == nullptr)
	{
		return false;
	}

	if (Route->LastRoutedJunction.Get() == Junction)
	{
		if (IsValid(Route->LastRoutedExit.Get()))
		{
			OutExit = Route->LastRoutedExit.Get();
			return true;
		}

		ActiveRoutes.Remove(Player);
		return false;
	}

	if (Route->TopologyRevision != TopologyRevision || !Route->Decisions.IsValidIndex(Route->CurrentDecisionIndex))
	{
		ActiveRoutes.Remove(Player);
		return false;
	}

	const FHypertubeRouteDecision& Decision = Route->Decisions[Route->CurrentDecisionIndex];
	if (Decision.Junction != Junction)
	{
		ActiveRoutes.Remove(Player);
		return false;
	}

	if (!IsValid(Decision.OutgoingConnection.Get()))
	{
		ActiveRoutes.Remove(Player);
		return false;
	}

	OutExit = Decision.OutgoingConnection;
	Route->LastRoutedJunction = Junction;
	Route->LastRoutedExit = OutExit;
	++Route->CurrentDecisionIndex;
	return true;
}

void AHypertubeDestinationSubsystem::ShowPlannedExit(AFGCharacterPlayer* Player)
{
	// Selecting an exit makes the game update the next junction again.
	if (bSelectingExit || !HasAuthority() || !IsValid(Player))
	{
		return;
	}

	const FHypertubeRoutePlan* Route = ActiveRoutes.Find(Player);
	if (Route == nullptr || Route->TopologyRevision != TopologyRevision || !Route->Decisions.IsValidIndex(Route->CurrentDecisionIndex))
	{
		return;
	}

	const FHypertubeRouteDecision Decision = Route->Decisions[Route->CurrentDecisionIndex];
	const FFGPipeHyperConnectionHistoryEntry Selected = Player->GetPendingHyperJunctionOutputConnection();
	const bool bAlreadySelected = Selected.ConnectionEnteredThrough == Decision.IncomingConnection && Selected.PickedOutputConnection == Decision.OutgoingConnection;
	const UFGCharacterMovementComponent* MovementComponent = Cast<UFGCharacterMovementComponent>(Player->GetCharacterMovement());
	if (bAlreadySelected || !IsValid(MovementComponent) || !IsValid(Decision.IncomingConnection.Get()) || !IsValid(Decision.OutgoingConnection.Get()))
	{
		return;
	}

	// The game ignores a selection for any other junction.
	if (MovementComponent->GetPendingHyperJunction().mConnectionEnteredThrough == Decision.IncomingConnection)
	{
		TGuardValue<bool> Guard(bSelectingExit, true);
		Player->Server_UpdateHyperJunctionOutputConnection(Decision.IncomingConnection.Get(), Decision.OutgoingConnection.Get());
	}
}

FGuid AHypertubeDestinationSubsystem::GetOtherEndOfLastTrip(AFGCharacterPlayer* Player, AFGPipeHyperStart* Entrance) const
{
	const FTrip* Trip = LastTrips.Find(Player);
	const FHypertubeDestinationRecord* EntranceRecord = FindDestination(Entrance);
	if (Trip == nullptr || EntranceRecord == nullptr)
	{
		return {};
	}

	if (Trip->SourceId == EntranceRecord->DestinationId)
	{
		return Trip->DestinationId;
	}
	return Trip->DestinationId == EntranceRecord->DestinationId ? Trip->SourceId : FGuid();
}

bool AHypertubeDestinationSubsystem::PlanRepeatTrip(AFGCharacterPlayer* Player, AFGPipeHyperStart* Entrance)
{
	if (ActiveRoutes.Contains(Player))
	{
		return false;
	}

	const FHypertubeDestinationRecord* DestinationRecord = FindDestination(GetOtherEndOfLastTrip(Player, Entrance));
	return DestinationRecord != nullptr && PlanRoute(Player, Entrance, DestinationRecord->Entrance.Get());
}

void AHypertubeDestinationSubsystem::StartRide(AFGCharacterPlayer* Player, AFGPipeHyperStart* Entrance)
{
	LastTrips.Remove(Player);

	if (FHypertubeRoutePlan* Route = ActiveRoutes.Find(Player))
	{
		const FHypertubeDestinationRecord* EntranceRecord = FindDestination(Entrance);
		Route->bStarted = EntranceRecord != nullptr && Route->SourceId == EntranceRecord->DestinationId;
	}
}

void AHypertubeDestinationSubsystem::FinishRide(AFGCharacterPlayer* Player, AFGPipeHyperStart* Entrance)
{
	const FHypertubeRoutePlan* Route = ActiveRoutes.Find(Player);
	const FHypertubeDestinationRecord* EntranceRecord = FindDestination(Entrance);
	if (Route == nullptr || EntranceRecord == nullptr || !Route->bStarted || Route->CurrentDecisionIndex != Route->Decisions.Num() || Route->DestinationId != EntranceRecord->DestinationId)
	{
		return;
	}

	LastTrips.Add(Player, {Route->SourceId, Route->DestinationId});
}

const FHypertubeRoutePlan* AHypertubeDestinationSubsystem::GetActiveRoute(AFGCharacterPlayer* Player) const
{
	return ActiveRoutes.Find(Player);
}

void AHypertubeDestinationSubsystem::ClearActiveRoute(AFGCharacterPlayer* Player)
{
	ActiveRoutes.Remove(Player);
}

void AHypertubeDestinationSubsystem::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AHypertubeDestinationSubsystem, Destinations);
}

void AHypertubeDestinationSubsystem::PostLoadGame_Implementation(int32, int32)
{
	Destinations.RemoveAll([](const FHypertubeDestinationRecord& Record)
	{
		return !Record.DestinationId.IsValid();
	});
}

void AHypertubeDestinationSubsystem::GatherDependencies_Implementation(TArray<UObject*>& OutDependentObjects)
{
	for (const FHypertubeDestinationRecord& Record : Destinations)
	{
		if (IsValid(Record.Entrance.Get()))
		{
			OutDependentObjects.Add(Record.Entrance);
		}
	}
}

bool AHypertubeDestinationSubsystem::ShouldSave_Implementation() const
{
	return HasAuthority();
}

bool AHypertubeDestinationSubsystem::NeedTransform_Implementation()
{
	return false;
}

void AHypertubeDestinationSubsystem::OnRep_Destinations()
{
	OnDestinationsChanged.Broadcast();
}

FHypertubeDestinationRecord* AHypertubeDestinationSubsystem::FindMutableDestination(AFGPipeHyperStart* Entrance)
{
	return Destinations.FindByPredicate([Entrance](const FHypertubeDestinationRecord& Record)
	{
		return Record.Entrance == Entrance;
	});
}

const FHypertubeDestinationRecord* AHypertubeDestinationSubsystem::FindDestination(AFGPipeHyperStart* Entrance) const
{
	return Destinations.FindByPredicate([Entrance](const FHypertubeDestinationRecord& Record)
	{
		return Record.Entrance == Entrance;
	});
}

const FHypertubeDestinationRecord* AHypertubeDestinationSubsystem::FindDestination(const FGuid& DestinationId) const
{
	return Destinations.FindByPredicate([&DestinationId](const FHypertubeDestinationRecord& Record)
	{
		return Record.DestinationId == DestinationId;
	});
}
