#pragma once

#include "CoreMinimal.h"
#include "UI/FGEditableText.h"
#include "HypertubeEntranceNameField.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHypertubeEntranceNameEntered, const FString&, NewName);

/**
 * Shows the name of an entrance. Click it to edit the name.
 *
 * Enter or a click elsewhere saves the name. Only a click gives it keyboard focus, so the window's keys work until then.
 */
UCLASS()
class HYPERTUBEDESTINATIONS_API UHypertubeEntranceNameField : public UFGEditableText
{
	GENERATED_BODY()

public:
	/** Shows this name, but does not replace text that the player is typing. */
	UFUNCTION(BlueprintCallable, Category = "Hypertube Destinations")
	void SetEntranceName(const FString& Name);

	/** Call this with the server's answer to each entered name. */
	UFUNCTION(BlueprintCallable, Category = "Hypertube Destinations")
	void HandleRenameResult(bool bSuccess);

	/** Drops the typed text, for when the window closes. */
	void CancelEditing();

	/** The new name is trimmed, not empty and not the current name. */
	UPROPERTY(BlueprintAssignable, Category = "Hypertube Destinations")
	FHypertubeEntranceNameEntered OnNameEntered;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	void HandleCommitted(const FText& NewText, ETextCommit::Type CommitMethod);

	/** The last name that was sent to the server, or else the current one. */
	const FString& GetLatestName() const;
	void ShowLatestName();

	FString CurrentName;

	/** Names that were sent, oldest first. */
	TArray<FString> PendingNames;
};
