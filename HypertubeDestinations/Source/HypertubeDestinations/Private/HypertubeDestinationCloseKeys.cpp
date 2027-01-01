#include "HypertubeDestinationCloseKeys.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "FGHUD.h"
#include "FGInputSettings.h"
#include "FGPlayerInput.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "GameplayTagContainer.h"
#include "HypertubeEntranceNameField.h"
#include "InputAction.h"
#include "UI/FGGameUI.h"
#include "UI/FGInteractWidget.h"
#include "UObject/SoftObjectPath.h"

bool FHypertubeDestinationCloseKeys::HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (InKeyEvent.IsRepeat())
	{
		// Holding the key that closed the window must not open it again.
		return ClosingKey.IsValid() && Key == ClosingKey;
	}
	ClosingKey = FKey();

	const UWorld* World = GEngine != nullptr && GEngine->GameViewport != nullptr ? GEngine->GameViewport->GetWorld() : nullptr;
	const APlayerController* Player = World != nullptr ? World->GetFirstPlayerController() : nullptr;
	UFGInteractWidget* Window = FindOpenWindow(Player);
	if (Window == nullptr)
	{
		return false;
	}

	if (Key != EKeys::Escape)
	{
		// The interact key must still type its letter in the name field.
		const TSharedPtr<SWidget> Focused = SlateApp.GetUserFocusedWidget(InKeyEvent.GetUserIndex());
		const bool bTyping = Focused.IsValid() && Focused->GetTypeAsString().Contains(TEXT("EditableText"));
		if (bTyping || Key != GetInteractKey(Player))
		{
			return false;
		}
	}

	// Closing the window must not save a half-typed name.
	if (UHypertubeEntranceNameField* NameField = Cast<UHypertubeEntranceNameField>(Window->GetWidgetFromName(TEXT("EntranceName"))))
	{
		NameField->CancelEditing();
	}

	ClosingKey = Key;
	// The window's close button calls this too.
	Window->OnEscapePressed();
	return true;
}

bool FHypertubeDestinationCloseKeys::HandleKeyUpEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == ClosingKey)
	{
		ClosingKey = FKey();
	}
	return false;
}

UFGInteractWidget* FHypertubeDestinationCloseKeys::FindOpenWindow(const APlayerController* Player)
{
	const AFGHUD* Hud = Player != nullptr ? Cast<AFGHUD>(Player->GetHUD()) : nullptr;
	UFGGameUI* GameUI = Hud != nullptr ? Hud->GetGameUI() : nullptr;
	if (GameUI == nullptr || !GameUI->HasActiveInteractWidget())
	{
		return nullptr;
	}

	static const FSoftClassPath WindowClassPath(TEXT("/HypertubeDestinations/Widget_HD_Destination.Widget_HD_Destination_C"));
	const UClass* WindowClass = WindowClassPath.ResolveClass();
	UFGInteractWidget* Top = GameUI->GetInteractWidgetStack().Last();
	return WindowClass != nullptr && IsValid(Top) && Top->IsA(WindowClass) ? Top : nullptr;
}

FKey FHypertubeDestinationCloseKeys::GetInteractKey(const APlayerController* Player)
{
	const UFGPlayerInput* Input = Cast<UFGPlayerInput>(Player->PlayerInput);
	const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(TEXT("Input.PlayerActions.Use"), false);
	const UInputAction* Action = Tag.IsValid() ? UFGInputSettings::Get()->GetInputActionForTag(Tag).LoadSynchronous() : nullptr;
	FKey Key;
	TArray<FKey> ModifierKeys;
	if (Input != nullptr && Action != nullptr && Input->GetCurrentMappingForInputAction(Action, Key, &ModifierKeys, NAME_None, nullptr) && Key.IsValid())
	{
		return Key;
	}
	return EKeys::E;
}
