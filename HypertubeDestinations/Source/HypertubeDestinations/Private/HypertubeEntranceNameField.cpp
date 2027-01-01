#include "HypertubeEntranceNameField.h"

#include "HypertubeDestinationTypes.h"
#include "Widgets/Input/SEditableText.h"

namespace
{
/** Takes keyboard focus only from a click. Otherwise the game focuses it when the window opens. */
class SHypertubeNameEditableText : public SEditableText
{
public:
	FSimpleDelegate OnNameFocusLost;

	virtual bool SupportsKeyboardFocus() const override
	{
		return bClicked && SEditableText::SupportsKeyboardFocus();
	}

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
	{
		bClicked = true;
		return SEditableText::OnMouseButtonDown(MyGeometry, MouseEvent);
	}

	virtual void OnFocusLost(const FFocusEvent& FocusEvent) override
	{
		SEditableText::OnFocusLost(FocusEvent);
		// The focus comes back when the player returns to the game's window.
		if (FocusEvent.GetCause() != EFocusCause::WindowActivate)
		{
			bClicked = false;
			OnNameFocusLost.ExecuteIfBound();
		}
	}

private:
	bool bClicked = false;
};
}

void UHypertubeEntranceNameField::SetEntranceName(const FString& Name)
{
	CurrentName = Name;
	if (!HasKeyboardFocus())
	{
		ShowLatestName();
	}
}

void UHypertubeEntranceNameField::HandleRenameResult(bool bSuccess)
{
	if (PendingNames.IsEmpty())
	{
		return;
	}
	if (bSuccess)
	{
		CurrentName = PendingNames[0];
	}
	PendingNames.RemoveAt(0);
	if (!HasKeyboardFocus())
	{
		ShowLatestName();
	}
}

void UHypertubeEntranceNameField::CancelEditing()
{
	ShowLatestName();
}

TSharedRef<SWidget> UHypertubeEntranceNameField::RebuildWidget()
{
	const TSharedRef<SHypertubeNameEditableText> Field = SNew(SHypertubeNameEditableText)
		.Style(&WidgetStyle)
		.MinDesiredWidth(GetMinimumDesiredWidth())
		.ClearKeyboardFocusOnCommit(true)
		.OnTextCommitted(FOnTextCommitted::CreateUObject(this, &UHypertubeEntranceNameField::HandleCommitted));
	Field->OnNameFocusLost.BindUObject(this, &UHypertubeEntranceNameField::ShowLatestName);
	MyEditableText = Field;
	return Field;
}

void UHypertubeEntranceNameField::HandleCommitted(const FText& NewText, ETextCommit::Type CommitMethod)
{
	if (CommitMethod != ETextCommit::OnEnter && CommitMethod != ETextCommit::OnUserMovedFocus)
	{
		return;
	}

	const FString NewName = NewText.ToString().TrimStartAndEnd().Left(HypertubeDestinationMaxNameLength).TrimEnd();
	if (!NewName.IsEmpty() && NewName != GetLatestName())
	{
		PendingNames.Add(NewName);
		OnNameEntered.Broadcast(NewName);
	}
	ShowLatestName();
}

const FString& UHypertubeEntranceNameField::GetLatestName() const
{
	return PendingNames.IsEmpty() ? CurrentName : PendingNames.Last();
}

void UHypertubeEntranceNameField::ShowLatestName()
{
	// The hint shows when there is no name yet.
	const FString& Name = GetLatestName();
	const FText NewText = Name == HypertubeDestinationDefaultName ? FText::GetEmpty() : FText::FromString(Name);
	SetText(NewText);
	// SetText does nothing if only the typed text is different.
	if (MyEditableText.IsValid())
	{
		MyEditableText->SetText(NewText);
	}
}
