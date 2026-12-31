#pragma once

#include "CoreMinimal.h"
#include "Framework/Application/IInputProcessor.h"
#include "InputCoreTypes.h"

class APlayerController;
class UFGInteractWidget;

/**
 * Closes the destination window with Escape or the interact key.
 *
 * It sees keys before the UI does, so it works whichever part of the window has focus.
 */
class FHypertubeDestinationCloseKeys : public IInputProcessor
{
public:
	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}
	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override;
	virtual bool HandleKeyUpEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override;

private:
	/** Returns null unless the destination window is the top window. */
	static UFGInteractWidget* FindOpenWindow(const APlayerController* Player);

	static FKey GetInteractKey(const APlayerController* Player);

	/** The key that closed the window, until it is released. */
	FKey ClosingKey;
};
