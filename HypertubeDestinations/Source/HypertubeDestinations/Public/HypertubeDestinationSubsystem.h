#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "FGSaveInterface.h"
#include "HypertubeDestinationTypes.h"
#include "Subsystem/ModSubsystem.h"
#include "HypertubeDestinationSubsystem.generated.h"

class AFGCharacterPlayer;
class AFGBuildablePipeHyperJunction;
class AFGPipeHyperStart;
class FHypertubeDestinationOverlay;
class UFGPipeConnectionComponentBase;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FHypertubeDestinationsChanged);

UCLASS(Blueprintable)
class HYPERTUBEDESTINATIONS_API AHypertubeDestinationSubsystem : public AModSubsystem, public IFGSaveInterface
{
	GENERATED_BODY()

public:
	AHypertubeDestinationSubsystem();

	static AHypertubeDestinationSubsystem* Get(const UObject* WorldContext);

	UFUNCTION(BlueprintPure, Category = "Hypertube Destinations", meta = (WorldContext = "WorldContext"))
	static AHypertubeDestinationSubsystem* GetHypertubeDestinationSubsystem(const UObject* WorldContext);

	UFUNCTION(BlueprintCallable, Category = "Hypertube Destinations")
	FGuid RegisterEntrance(AFGPipeHyperStart* Entrance);

	UFUNCTION(BlueprintCallable, Category = "Hypertube Destinations")
	void MarkEntranceUnavailable(AFGPipeHyperStart* Entrance);

	UFUNCTION(BlueprintCallable, Category = "Hypertube Destinations")
	bool RemoveEntrance(AFGPipeHyperStart* Entrance);

	UFUNCTION(BlueprintCallable, Category = "Hypertube Destinations")
	bool SetDestinationName(AFGCharacterPlayer* Player, AFGPipeHyperStart* Entrance, const FString& NewName);

	UFUNCTION(BlueprintPure, Category = "Hypertube Destinations")
	TArray<FHypertubeDestinationRecord> GetAvailableDestinations() const;

	UFUNCTION(BlueprintPure, Category = "Hypertube Destinations")
	TArray<FHypertubeDestinationRecord> GetReachableDestinations(AFGCharacterPlayer* Player, AFGPipeHyperStart* Source) const;

	UFUNCTION(BlueprintPure, Category = "Hypertube Destinations")
	TArray<FHypertubeDestinationOption> GetReachableDestinationOptions(AFGCharacterPlayer* Player, AFGPipeHyperStart* Source) const;

	UFUNCTION(BlueprintPure, Category = "Hypertube Destinations")
	bool GetDestinationForEntrance(AFGPipeHyperStart* Entrance, FHypertubeDestinationRecord& OutDestination) const;

	/** Where the player's next ride from this entrance goes. Invalid without a selection. Server only. */
	FGuid GetSelectedDestination(AFGCharacterPlayer* Player, AFGPipeHyperStart* Source) const;

	bool SelectDestination(AFGCharacterPlayer* Player, AFGPipeHyperStart* Source, AFGPipeHyperStart* Destination);
	bool SelectDestinationById(AFGCharacterPlayer* Player, AFGPipeHyperStart* Source, const FGuid& DestinationId);
	bool PrepareJunctionRoute(AFGCharacterPlayer* Player, AFGBuildablePipeHyperJunction* Junction, UFGPipeConnectionComponentBase* IncomingConnection, UFGPipeConnectionComponentBase*& OutgoingConnection);
	bool TryRouteJunctionExit(AFGCharacterPlayer* Player, AFGBuildablePipeHyperJunction* Junction, UFGPipeConnectionComponentBase* VanillaExit, UFGPipeConnectionComponentBase*& OutExit);
	/** Selects the planned exit at the next junction, so that the junction shows it. Does not change the route. */
	void ShowPlannedExit(AFGCharacterPlayer* Player);
	/** Call this when the player enters the tube. Plans the route of the selected or last trip from this entrance. */
	void PlanRide(AFGCharacterPlayer* Player, AFGPipeHyperStart* Entrance);
	/** Call this when the player is in the tube. */
	void StartRide(AFGCharacterPlayer* Player, AFGPipeHyperStart* Entrance);
	/** Call this when the player comes out of the tube by themselves. Remembers the trip if the route ended here. */
	void FinishRide(AFGCharacterPlayer* Player, AFGPipeHyperStart* Entrance);
	const FHypertubeRoutePlan* GetActiveRoute(AFGCharacterPlayer* Player) const;
	void ClearActiveRoute(AFGCharacterPlayer* Player);
	/** Cancels the destination that the player selected in this entrance's network. Keeps the last trip. */
	void ClearSelection(AFGCharacterPlayer* Player, AFGPipeHyperStart* Entrance);

	UPROPERTY(BlueprintAssignable, Category = "Hypertube Destinations")
	FHypertubeDestinationsChanged OnDestinationsChanged;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual void PostLoadGame_Implementation(int32 SaveVersion, int32 GameVersion) override;
	virtual void GatherDependencies_Implementation(TArray<UObject*>& OutDependentObjects) override;
	virtual bool ShouldSave_Implementation() const override;
	virtual bool NeedTransform_Implementation() override;

protected:
	virtual void Init() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UFUNCTION()
	void OnRep_Destinations();

	UFUNCTION()
	void OnPossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

	TArray<FHypertubeSelection> GetSelections(AFGCharacterPlayer* Player) const;
	/** Call this after a change to the trips, so that the players see it. */
	void SendSelections();

	/** A selected trip, or the last one, which the player can repeat from both ends. */
	struct FTrip
	{
		FGuid SourceId;
		FGuid DestinationId;
		bool bBothWays = false;
	};

	/** Replaces the player's other trip in this entrance's network. */
	void SetTrip(AFGCharacterPlayer* Player, const AFGPipeHyperStart* Entrance, const FTrip& Trip);
	void RemoveTrips(AFGCharacterPlayer* Player, const AFGPipeHyperStart* Entrance, bool bOnlySelected = false);
	/** Cancels the trips from and to a removed entrance. */
	void CancelTrips(AFGPipeHyperStart* Entrance);

	FHypertubeDestinationRecord* FindMutableDestination(AFGPipeHyperStart* Entrance);
	const FHypertubeDestinationRecord* FindDestination(AFGPipeHyperStart* Entrance) const;
	const FHypertubeDestinationRecord* FindDestination(const FGuid& DestinationId) const;

	UPROPERTY(SaveGame, ReplicatedUsing = OnRep_Destinations)
	TArray<FHypertubeDestinationRecord> Destinations;

	/** The routes of the players who are in a tube. */
	TMap<TWeakObjectPtr<AFGCharacterPlayer>, FHypertubeRoutePlan> ActiveRoutes;

	/** One trip for each network, newest first. */
	TMap<TWeakObjectPtr<AFGCharacterPlayer>, TArray<FTrip>> Trips;

	TSharedPtr<FHypertubeDestinationOverlay> Overlay;
	FTSTicker::FDelegateHandle OverlayTicker;

	bool bSelectingExit = false;
};
