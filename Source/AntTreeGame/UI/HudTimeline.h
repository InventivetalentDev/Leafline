#pragma once

#include "CoreMinimal.h"

/**
 * D (voters' first five minutes): a log of what the HUD shows, for the hint timeline. Each draw site of a hint, a large
 * prompt, the mid-screen banners, the bottom prompt line and the full screens calls Note() with an id and its text every
 * frame it draws; BeginFrame() (at the top of DrawHUD) compares the last frame with the one before and logs
 *   HUD on: <id> "<text>" | also: <ids on screen>
 *   HUD off: <id> after <s> s
 * Display only; nothing reads it back.
 */
namespace LeafHudLog
{
	void Note(const TCHAR* Id, const FString& Text);
	void BeginFrame();
}
