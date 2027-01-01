#pragma once

#include "CoreMinimal.h"

class UBorder;
class UFGGameUI;
class URichTextBlock;

/** Shows the local player's destination below the game's prompt while they look at an entrance. */
class FHypertubeDestinationOverlay
{
public:
	void Update(const UWorld* World);

private:
	/** Returns the destination to show. Empty if there is none, with the reason for the log. */
	static FString FindDestination(const UWorld* World, UFGGameUI*& OutGameUI, FString& OutReason);

	bool AddToHUD(UFGGameUI* GameUI);

	TWeakObjectPtr<UFGGameUI> OwnerUI;
	TWeakObjectPtr<UBorder> Box;
	TWeakObjectPtr<URichTextBlock> Text;
	FString ShownName;
	FString LastLog;
};
