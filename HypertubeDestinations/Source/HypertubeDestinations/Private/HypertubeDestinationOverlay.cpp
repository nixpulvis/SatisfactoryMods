#include "HypertubeDestinationOverlay.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Buildables/FGPipeHyperStart.h"
#include "Components/Border.h"
#include "Components/RichTextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "FGCharacterMovementComponent.h"
#include "FGCharacterPlayer.h"
#include "FGHUD.h"
#include "FGPlayerController.h"
#include "HypertubeDestinationRCO.h"
#include "UI/FGGameUI.h"

#define LOCTEXT_NAMESPACE "FHypertubeDestinationsModule"

DEFINE_LOG_CATEGORY_STATIC(LogHypertubeDestinations, Log, All);

void FHypertubeDestinationOverlay::Update(const UWorld* World)
{
	UFGGameUI* GameUI = nullptr;
	FString Reason;
	FString Name = FindDestination(World, GameUI, Reason);
	if (!Name.IsEmpty() && !AddToHUD(GameUI))
	{
		Reason = TEXT("no place in the HUD");
		Name.Empty();
	}

	if (UBorder* CurrentBox = Box.Get())
	{
		if (!Name.IsEmpty() && Name != ShownName)
		{
			// The game's text uses these characters for styles.
			const FString Escaped = Name.Replace(TEXT("&"), TEXT("&amp;")).Replace(TEXT("<"), TEXT("&lt;")).Replace(TEXT(">"), TEXT("&gt;"));
			Text->SetText(FText::Format(LOCTEXT("OverlayDestination", "Destination: <Bold>{0}</>"), FText::FromString(Escaped)));
			ShownName = Name;
		}
		CurrentBox->SetVisibility(Name.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}

	const FString Log = Name.IsEmpty() ? TEXT("hidden, ") + Reason : TEXT("shows ") + Name;
	if (Log != LastLog)
	{
		UE_LOG(LogHypertubeDestinations, Log, TEXT("Destination text: %s"), *Log);
		LastLog = Log;
	}
}

FString FHypertubeDestinationOverlay::FindDestination(const UWorld* World, UFGGameUI*& OutGameUI, FString& OutReason)
{
	AFGPlayerController* Controller = World != nullptr ? Cast<AFGPlayerController>(World->GetFirstPlayerController()) : nullptr;
	const AFGHUD* HUD = IsValid(Controller) && Controller->IsLocalController() ? Cast<AFGHUD>(Controller->GetHUD()) : nullptr;
	OutGameUI = HUD != nullptr ? HUD->GetGameUI() : nullptr;
	// In a vehicle, the pawn is the vehicle.
	const AFGCharacterPlayer* Player = IsValid(OutGameUI) ? Cast<AFGCharacterPlayer>(Controller->GetPawn()) : nullptr;
	if (!IsValid(Player))
	{
		OutReason = TEXT("no HUD or player");
		return {};
	}

	const UFGCharacterMovementComponent* Movement = Cast<UFGCharacterMovementComponent>(Player->GetCharacterMovement());
	if (OutGameUI->HasActiveInteractWidget() || OutGameUI->IsPauseMenuOpen() || Player->IsBuildGunEquipped() || (Movement != nullptr && Movement->IsInHyperPipe()))
	{
		OutReason = TEXT("a window, the build gun or a ride");
		return {};
	}

	const AFGPipeHyperStart* Entrance = Cast<AFGPipeHyperStart>(Player->GetBestUsableActor());
	if (!IsValid(Entrance))
	{
		OutReason = TEXT("not looking at an entrance");
		return {};
	}

	const UHypertubeDestinationRCO* RCO = Controller->GetRemoteCallObjectOfClass<UHypertubeDestinationRCO>();
	OutReason = RCO != nullptr ? TEXT("no destination from ") + Entrance->GetName() : TEXT("no player state");
	return RCO != nullptr ? RCO->GetSelectedDestinationName(Entrance) : FString();
}

bool FHypertubeDestinationOverlay::AddToHUD(UFGGameUI* GameUI)
{
	if (OwnerUI == GameUI && Box.IsValid() && Text.IsValid())
	{
		return true;
	}

	const UUserWidget* Prompt = GameUI->WidgetTree != nullptr ? Cast<UUserWidget>(GameUI->WidgetTree->FindWidget(TEXT("mPlayerInteractionMessages"))) : nullptr;
	UVerticalBox* Parent = Prompt != nullptr ? Cast<UVerticalBox>(Prompt->GetParent()) : nullptr;
	const URichTextBlock* PromptText = Parent != nullptr && Prompt->WidgetTree != nullptr ? Cast<URichTextBlock>(Prompt->WidgetTree->FindWidget(TEXT("mInteractionText_Right"))) : nullptr;
	if (PromptText == nullptr)
	{
		return false;
	}

	// The same look as the prompt.
	UBorder* NewBox = GameUI->WidgetTree->ConstructWidget<UBorder>();
	URichTextBlock* NewText = GameUI->WidgetTree->ConstructWidget<URichTextBlock>();
	NewText->SetTextStyleSet(PromptText->GetTextStyleSet());
	NewText->SetDefaultTextStyle(PromptText->GetCurrentDefaultTextStyle());
	NewBox->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.49f));
	NewBox->SetPadding(FMargin(10.0f, 8.0f, 10.0f, 10.0f));
	NewBox->SetContent(NewText);
	UVerticalBoxSlot* Slot = Parent->AddChildToVerticalBox(NewBox);
	Slot->SetPadding(FMargin(3.0f));
	Slot->SetHorizontalAlignment(HAlign_Center);

	OwnerUI = GameUI;
	Box = NewBox;
	Text = NewText;
	ShownName.Empty();
	UE_LOG(LogHypertubeDestinations, Log, TEXT("Destination text: added to the HUD"));
	return true;
}

#undef LOCTEXT_NAMESPACE
