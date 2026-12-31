#include "HypertubeRoutePlanner.h"

#include "Algo/Reverse.h"
#include "Buildables/FGBuildablePipeHyper.h"
#include "Buildables/FGBuildablePipeHyperJunction.h"
#include "Buildables/FGPipeHyperStart.h"
#include "FGPipeConnectionComponent.h"
#include "FGPipeHyperInterface.h"

namespace
{
struct FSearchNode
{
	TObjectPtr<UFGPipeConnectionComponentBase> EnteredConnection = nullptr;
	int32 ParentIndex = INDEX_NONE;
	FHypertubeRouteDecision Decision;
	/** Total length of the route up to this node, in centimeters. */
	float Cost = 0.0f;
};

/** Returns the length of the path through one part of the network, in centimeters. */
float GetTravelLength(const AActor* PipeActor, const UFGPipeConnectionComponentBase* Entry, const UFGPipeConnectionComponentBase* Exit)
{
	if (const AFGBuildablePipeHyper* Pipe = Cast<AFGBuildablePipeHyper>(PipeActor))
	{
		return Pipe->GetLength();
	}
	// Junctions, boosters, and wall parts are short. The straight distance between their ends is sufficient.
	return FVector::Dist(Entry->GetConnectorLocation(), Exit->GetConnectorLocation());
}

bool IsDestinationConnection(const UFGPipeConnectionComponentBase* Connection, const AFGPipeHyperStart* Destination)
{
	return IsValid(Connection) && IsValid(Destination) && (Connection == Destination->mConnection0 || Connection->GetOwner() == Destination);
}
}

bool UHypertubeRoutePlanner::FindRoute(AFGCharacterPlayer* Player, AFGPipeHyperStart* Source, AFGPipeHyperStart* Destination, FHypertubeRoutePlan& OutRoute)
{
	OutRoute = {};

	if (!Player || !IsValid(Source) || !IsValid(Destination) || Source == Destination || !IsValid(Source->mConnection0.Get()) || !IsValid(Destination->mConnection0.Get()))
	{
		return false;
	}

	UFGPipeConnectionComponentBase* FirstConnection = Source->mConnection0->GetConnection();
	if (!IsValid(FirstConnection))
	{
		return false;
	}

	TArray<FSearchNode> SearchNodes;
	SearchNodes.Reserve(64);
	SearchNodes.Add({FirstConnection, INDEX_NONE, {}});

	// This is the Dijkstra algorithm. The heap gives the node with the lowest cost first.
	TArray<int32> OpenNodes;
	auto HasLowerCost = [&SearchNodes](int32 Left, int32 Right)
	{
		return SearchNodes[Left].Cost < SearchNodes[Right].Cost;
	};
	OpenNodes.HeapPush(0, HasLowerCost);

	TSet<TObjectPtr<UFGPipeConnectionComponentBase>> Visited;

	int32 FoundNodeIndex = INDEX_NONE;
	while (OpenNodes.Num() > 0)
	{
		int32 NodeIndex = INDEX_NONE;
		OpenNodes.HeapPop(NodeIndex, HasLowerCost);

		// Copy these values. When the code adds a node, the array can move in memory.
		UFGPipeConnectionComponentBase* EnteredConnection = SearchNodes[NodeIndex].EnteredConnection;
		const float CurrentCost = SearchNodes[NodeIndex].Cost;

		if (NodeIndex != 0 && IsDestinationConnection(EnteredConnection, Destination))
		{
			FoundNodeIndex = NodeIndex;
			break;
		}

		if (!IsValid(EnteredConnection) || Visited.Contains(EnteredConnection))
		{
			continue;
		}
		Visited.Add(EnteredConnection);

		AActor* PipeActor = EnteredConnection->GetOwner();
		IFGPipeHyperInterface* HyperInterface = Cast<IFGPipeHyperInterface>(PipeActor);
		if (HyperInterface == nullptr)
		{
			continue;
		}

		const TArray<TPair<UFGPipeConnectionComponentBase*, float>> PossibleConnections = HyperInterface->GetPossibleConnectionsToTransitionThrough(Player, EnteredConnection);
		for (const TPair<UFGPipeConnectionComponentBase*, float>& PossibleConnection : PossibleConnections)
		{
			UFGPipeConnectionComponentBase* OutgoingConnection = PossibleConnection.Key;
			UFGPipeConnectionComponentBase* NextEnteredConnection = nullptr;
			if (IsValid(OutgoingConnection))
			{
				NextEnteredConnection = OutgoingConnection->GetConnection();
			}
			if (!IsValid(NextEnteredConnection) || Visited.Contains(NextEnteredConnection))
			{
				continue;
			}

			FSearchNode NextNode;
			NextNode.EnteredConnection = NextEnteredConnection;
			NextNode.ParentIndex = NodeIndex;
			NextNode.Cost = CurrentCost + GetTravelLength(PipeActor, EnteredConnection, OutgoingConnection);
			if (AFGBuildablePipeHyperJunction* Junction = Cast<AFGBuildablePipeHyperJunction>(PipeActor))
			{
				NextNode.Decision = {Junction, EnteredConnection, OutgoingConnection};
			}
			OpenNodes.HeapPush(SearchNodes.Add(MoveTemp(NextNode)), HasLowerCost);
		}
	}

	if (FoundNodeIndex == INDEX_NONE)
	{
		return false;
	}

	TArray<FHypertubeRouteDecision> ReverseDecisions;
	for (int32 NodeIndex = FoundNodeIndex; NodeIndex != INDEX_NONE; NodeIndex = SearchNodes[NodeIndex].ParentIndex)
	{
		const FHypertubeRouteDecision& Decision = SearchNodes[NodeIndex].Decision;
		if (IsValid(Decision.Junction.Get()))
		{
			ReverseDecisions.Add(Decision);
		}
	}

	Algo::Reverse(ReverseDecisions);
	OutRoute.Decisions = MoveTemp(ReverseDecisions);
	return true;
}
