#include "HypertubeDestinationSubsystem.h"

#include "Buildables/FGBuildablePipeHyperJunction.h"
#include "Buildables/FGPipeHyperStart.h"
#include "Engine/World.h"
#include "FGCharacterMovementComponent.h"
#include "FGCharacterPlayer.h"
#include "FGPipeConnectionComponent.h"
#include "FGPlayerController.h"
#include "HypertubeDestinationOverlay.h"
#include "HypertubeDestinationRCO.h"
#include "HypertubeRoutePlanner.h"
#include "Net/UnrealNetwork.h"
#include "Subsystem/SubsystemActorManager.h"

namespace
{
/** Returns everything that the tubes connect to this entrance, in any direction. */
TSet<const AActor*> FindNetwork(const AFGPipeHyperStart* Entrance)
{
	TSet<const AActor*> Network = {Entrance};
	TArray<const AActor*> Open = {Entrance};
	while (Open.Num() > 0)
	{
		const TInlineComponentArray<UFGPipeConnectionComponentBase*> Connections(Open.Pop());
		for (const UFGPipeConnectionComponentBase* Connection : Connections)
		{
			const UFGPipeConnectionComponentBase* Other = Connection->GetConnection();
			if (IsValid(Other) && IsValid(Other->GetOwner()) && !Network.Contains(Other->GetOwner()))
			{
				Network.Add(Other->GetOwner());
				Open.Add(Other->GetOwner());
			}
		}
	}
	return Network;
}
}

AHypertubeDestinationSubsystem::AHypertubeDestinationSubsystem()
{
	ReplicationPolicy = ESubsystemReplicationPolicy::SpawnOnServer_Replicate;
}

void AHypertubeDestinationSubsystem::Init()
{
	Super::Init();
}

void AHypertubeDestinationSubsystem::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() != NM_DedicatedServer)
	{
		// Unlike a timer, this also runs while the game is paused.
		Overlay = MakeShared<FHypertubeDestinationOverlay>();
		OverlayTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float) {
			Overlay->Update(GetWorld());
			return true;
		}), 0.1f);
	}
}

void AHypertubeDestinationSubsystem::EndPlay(const EEndPlayReason::Type Reason)
{
	FTSTicker::GetCoreTicker().RemoveTicker(OverlayTicker);
	Super::EndPlay(Reason);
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

	CancelTrips(Entrance);
}

bool AHypertubeDestinationSubsystem::RemoveEntrance(AFGPipeHyperStart* Entrance)
{
	if (!HasAuthority() || !IsValid(Entrance))
	{
		return false;
	}

	CancelTrips(Entrance);
	const int32 RemovedCount = Destinations.RemoveAll([Entrance](const FHypertubeDestinationRecord& Record)
	{
		return Record.Entrance == Entrance;
	});

	if (RemovedCount > 0)
	{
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
	const FGuid SelectedId = GetSelectedDestination(Player, Source);
	TArray<FHypertubeDestinationOption> Result;
	for (const FHypertubeDestinationRecord& Record : GetReachableDestinations(Player, Source))
	{
		FHypertubeDestinationOption& Option = Result.AddDefaulted_GetRef();
		Option.DestinationId = Record.DestinationId;
		Option.DisplayName = Record.DisplayName;
		Option.bIsSelected = Record.DestinationId == SelectedId;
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

FGuid AHypertubeDestinationSubsystem::GetSelectedDestination(AFGCharacterPlayer* Player, AFGPipeHyperStart* Source) const
{
	const TArray<FTrip>* PlayerTrips = Trips.Find(Player);
	const FHypertubeDestinationRecord* SourceRecord = FindDestination(Source);
	if (PlayerTrips == nullptr || SourceRecord == nullptr)
	{
		return {};
	}

	for (const FTrip& Trip : *PlayerTrips)
	{
		if (Trip.SourceId == SourceRecord->DestinationId)
		{
			return Trip.DestinationId;
		}
		if (Trip.bBothWays && Trip.DestinationId == SourceRecord->DestinationId)
		{
			return Trip.SourceId;
		}
	}
	return {};
}

bool AHypertubeDestinationSubsystem::SelectDestination(AFGCharacterPlayer* Player, AFGPipeHyperStart* Source, AFGPipeHyperStart* Destination)
{
	const FHypertubeDestinationRecord* SourceRecord = FindDestination(Source);
	const FHypertubeDestinationRecord* DestinationRecord = FindDestination(Destination);
	FHypertubeRoutePlan Route;
	if (!HasAuthority() || !IsValid(Player) || SourceRecord == nullptr || DestinationRecord == nullptr || !UHypertubeRoutePlanner::FindRoute(Player, Source, Destination, Route))
	{
		return false;
	}

	SetTrip(Player, Source, {SourceRecord->DestinationId, DestinationRecord->DestinationId});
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

	if (!Route->Decisions.IsValidIndex(Route->CurrentDecisionIndex))
	{
		ClearActiveRoute(Player);
		return false;
	}

	const FHypertubeRouteDecision& Decision = Route->Decisions[Route->CurrentDecisionIndex];
	if (Decision.Junction != Junction || Decision.IncomingConnection != IncomingConnection || !IsValid(Decision.OutgoingConnection.Get()))
	{
		if (Route->LastRoutedJunction.Get() == Junction)
		{
			ClearActiveRoute(Player);
		}
		return false;
	}

	// A tube can go back into the same junction. Forget the last exit, or the exit hook uses it again.
	Route->LastRoutedJunction = nullptr;
	Route->LastRoutedExit = nullptr;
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

		ClearActiveRoute(Player);
		return false;
	}

	if (!Route->Decisions.IsValidIndex(Route->CurrentDecisionIndex))
	{
		ClearActiveRoute(Player);
		return false;
	}

	const FHypertubeRouteDecision& Decision = Route->Decisions[Route->CurrentDecisionIndex];
	if (Decision.Junction != Junction)
	{
		ClearActiveRoute(Player);
		return false;
	}

	if (!IsValid(Decision.OutgoingConnection.Get()))
	{
		ClearActiveRoute(Player);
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
	if (Route == nullptr || !Route->Decisions.IsValidIndex(Route->CurrentDecisionIndex))
	{
		return;
	}

	const FHypertubeRouteDecision Decision = Route->Decisions[Route->CurrentDecisionIndex];
	const UFGCharacterMovementComponent* MovementComponent = Cast<UFGCharacterMovementComponent>(Player->GetCharacterMovement());
	// Check this first, because the planned junction can be gone. The game also ignores a selection for any other junction.
	if (!IsValid(MovementComponent) || MovementComponent->GetPendingHyperJunction().mConnectionEnteredThrough != Decision.IncomingConnection)
	{
		return;
	}

	const FFGPipeHyperConnectionHistoryEntry Selected = Player->GetPendingHyperJunctionOutputConnection();
	const bool bAlreadySelected = Selected.ConnectionEnteredThrough == Decision.IncomingConnection && Selected.PickedOutputConnection == Decision.OutgoingConnection;
	if (!bAlreadySelected && IsValid(Decision.IncomingConnection.Get()) && IsValid(Decision.OutgoingConnection.Get()))
	{
		TGuardValue<bool> Guard(bSelectingExit, true);
		Player->Server_UpdateHyperJunctionOutputConnection(Decision.IncomingConnection.Get(), Decision.OutgoingConnection.Get());
	}
}

void AHypertubeDestinationSubsystem::SetTrip(AFGCharacterPlayer* Player, const AFGPipeHyperStart* Entrance, const FTrip& Trip)
{
	RemoveTrips(Player, Entrance);
	Trips.FindOrAdd(Player).Insert(Trip, 0);
	SendSelections();
}

void AHypertubeDestinationSubsystem::RemoveTrips(AFGCharacterPlayer* Player, const AFGPipeHyperStart* Entrance, bool bOnlySelected)
{
	TArray<FTrip>* PlayerTrips = Trips.Find(Player);
	if (PlayerTrips == nullptr || PlayerTrips->IsEmpty())
	{
		return;
	}

	const TSet<const AActor*> Network = FindNetwork(Entrance);
	auto IsInNetwork = [this, &Network](const FGuid& Id)
	{
		const FHypertubeDestinationRecord* Record = FindDestination(Id);
		return Record != nullptr && Network.Contains(Record->Entrance.Get());
	};
	PlayerTrips->RemoveAll([&IsInNetwork, bOnlySelected](const FTrip& Trip)
	{
		return !(bOnlySelected && Trip.bBothWays) && (IsInNetwork(Trip.SourceId) || IsInNetwork(Trip.DestinationId));
	});
	SendSelections();
}

void AHypertubeDestinationSubsystem::CancelTrips(AFGPipeHyperStart* Entrance)
{
	const FHypertubeDestinationRecord* Record = FindDestination(Entrance);
	if (Record == nullptr)
	{
		return;
	}

	const FGuid Id = Record->DestinationId;
	for (auto& [Player, PlayerTrips] : Trips)
	{
		PlayerTrips.RemoveAll([&Id](const FTrip& Trip) { return Trip.SourceId == Id || Trip.DestinationId == Id; });
	}
	for (auto It = ActiveRoutes.CreateIterator(); It; ++It)
	{
		if (It->Value.DestinationId == Id)
		{
			It.RemoveCurrent();
		}
	}
	SendSelections();
}

void AHypertubeDestinationSubsystem::PlanRide(AFGCharacterPlayer* Player, AFGPipeHyperStart* Entrance)
{
	ActiveRoutes.Remove(Player);

	const FHypertubeDestinationRecord* SourceRecord = FindDestination(Entrance);
	const FHypertubeDestinationRecord* DestinationRecord = FindDestination(GetSelectedDestination(Player, Entrance));
	FHypertubeRoutePlan Route;
	if (SourceRecord == nullptr || DestinationRecord == nullptr || !UHypertubeRoutePlanner::FindRoute(Player, Entrance, DestinationRecord->Entrance.Get(), Route))
	{
		return;
	}

	Route.SourceId = SourceRecord->DestinationId;
	Route.DestinationId = DestinationRecord->DestinationId;
	ActiveRoutes.Add(Player, MoveTemp(Route));
}

void AHypertubeDestinationSubsystem::StartRide(AFGCharacterPlayer* Player, AFGPipeHyperStart* Entrance)
{
	RemoveTrips(Player, Entrance);
}

void AHypertubeDestinationSubsystem::FinishRide(AFGCharacterPlayer* Player, AFGPipeHyperStart* Entrance)
{
	const FHypertubeRoutePlan* Route = ActiveRoutes.Find(Player);
	const FHypertubeDestinationRecord* EntranceRecord = FindDestination(Entrance);
	if (Route == nullptr || EntranceRecord == nullptr || Route->CurrentDecisionIndex != Route->Decisions.Num() || Route->DestinationId != EntranceRecord->DestinationId)
	{
		return;
	}

	SetTrip(Player, Entrance, {Route->SourceId, Route->DestinationId, true});
}

const FHypertubeRoutePlan* AHypertubeDestinationSubsystem::GetActiveRoute(AFGCharacterPlayer* Player) const
{
	return ActiveRoutes.Find(Player);
}

void AHypertubeDestinationSubsystem::ClearActiveRoute(AFGCharacterPlayer* Player)
{
	ActiveRoutes.Remove(Player);
}

TArray<FHypertubeSelection> AHypertubeDestinationSubsystem::GetSelections(AFGCharacterPlayer* Player) const
{
	TArray<FHypertubeSelection> Selections;
	if (const TArray<FTrip>* PlayerTrips = IsValid(Player) ? Trips.Find(Player) : nullptr)
	{
		for (const FTrip& Trip : *PlayerTrips)
		{
			Selections.Add({Trip.SourceId, Trip.DestinationId});
			if (Trip.bBothWays)
			{
				Selections.Add({Trip.DestinationId, Trip.SourceId});
			}
		}
	}
	return Selections;
}

void AHypertubeDestinationSubsystem::SendSelections()
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		AFGPlayerController* Controller = Cast<AFGPlayerController>(It->Get());
		UHypertubeDestinationRCO* RCO = IsValid(Controller) ? Controller->GetRemoteCallObjectOfClass<UHypertubeDestinationRCO>() : nullptr;
		if (RCO != nullptr)
		{
			// A new character has no selection.
			Controller->OnPossessedPawnChanged.AddUniqueDynamic(this, &AHypertubeDestinationSubsystem::OnPossessedPawnChanged);
			RCO->SetSelections(GetSelections(Cast<AFGCharacterPlayer>(Controller->GetControlledCharacter())));
		}
	}
}

void AHypertubeDestinationSubsystem::OnPossessedPawnChanged(APawn*, APawn*)
{
	SendSelections();
}

void AHypertubeDestinationSubsystem::ClearSelection(AFGCharacterPlayer* Player, AFGPipeHyperStart* Entrance)
{
	RemoveTrips(Player, Entrance, true);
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
