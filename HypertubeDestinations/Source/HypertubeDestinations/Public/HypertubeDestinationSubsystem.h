#pragma once

#include "CoreMinimal.h"
#include "FGSaveInterface.h"
#include "HypertubeDestinationTypes.h"
#include "Subsystem/ModSubsystem.h"
#include "HypertubeDestinationSubsystem.generated.h"

class AFGCharacterPlayer;
class AFGBuildablePipeHyperJunction;
class AFGPipeHyperStart;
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

	bool SelectDestination(AFGCharacterPlayer* Player, AFGPipeHyperStart* Source, AFGPipeHyperStart* Destination);
	bool SelectDestinationById(AFGCharacterPlayer* Player, AFGPipeHyperStart* Source, const FGuid& DestinationId);
	bool PrepareJunctionRoute(AFGCharacterPlayer* Player, AFGBuildablePipeHyperJunction* Junction, UFGPipeConnectionComponentBase* IncomingConnection, UFGPipeConnectionComponentBase*& OutgoingConnection);
	bool TryRouteJunctionExit(AFGCharacterPlayer* Player, AFGBuildablePipeHyperJunction* Junction, UFGPipeConnectionComponentBase* VanillaExit, UFGPipeConnectionComponentBase*& OutExit);
	/** Selects the planned exit at the next junction, so that the junction shows it. Does not change the route. */
	void ShowPlannedExit(AFGCharacterPlayer* Player);
	/** Plans a route to the other end of the player's last trip if they enter the tube at one of its ends. Returns true if it planned a route. */
	bool PlanRepeatTrip(AFGCharacterPlayer* Player, AFGPipeHyperStart* Entrance);
	/** Call this when the player is in the tube. */
	void StartRide(AFGCharacterPlayer* Player, AFGPipeHyperStart* Entrance);
	/** Call this when the player comes out of the tube by themselves. Remembers the trip if the route ended here. */
	void FinishRide(AFGCharacterPlayer* Player, AFGPipeHyperStart* Entrance);
	const FHypertubeRoutePlan* GetActiveRoute(AFGCharacterPlayer* Player) const;
	void ClearActiveRoute(AFGCharacterPlayer* Player);

	UPROPERTY(BlueprintAssignable, Category = "Hypertube Destinations")
	FHypertubeDestinationsChanged OnDestinationsChanged;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual void PostLoadGame_Implementation(int32 SaveVersion, int32 GameVersion) override;
	virtual void GatherDependencies_Implementation(TArray<UObject*>& OutDependentObjects) override;
	virtual bool ShouldSave_Implementation() const override;
	virtual bool NeedTransform_Implementation() override;

protected:
	virtual void Init() override;

private:
	UFUNCTION()
	void OnRep_Destinations();

	bool PlanRoute(AFGCharacterPlayer* Player, AFGPipeHyperStart* Source, AFGPipeHyperStart* Destination);
	/** Invalid if the last trip did not start or end at this entrance. */
	FGuid GetOtherEndOfLastTrip(AFGCharacterPlayer* Player, AFGPipeHyperStart* Entrance) const;

	FHypertubeDestinationRecord* FindMutableDestination(AFGPipeHyperStart* Entrance);
	const FHypertubeDestinationRecord* FindDestination(AFGPipeHyperStart* Entrance) const;
	const FHypertubeDestinationRecord* FindDestination(const FGuid& DestinationId) const;

	UPROPERTY(SaveGame, ReplicatedUsing = OnRep_Destinations)
	TArray<FHypertubeDestinationRecord> Destinations;

	TMap<TWeakObjectPtr<AFGCharacterPlayer>, FHypertubeRoutePlan> ActiveRoutes;

	struct FTrip
	{
		FGuid SourceId;
		FGuid DestinationId;
	};
	TMap<TWeakObjectPtr<AFGCharacterPlayer>, FTrip> LastTrips;

	int32 TopologyRevision = 0;
	bool bSelectingExit = false;
};
