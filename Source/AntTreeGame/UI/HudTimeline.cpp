#include "UI/HudTimeline.h"
#include "AntTreeGame.h"
#include "HAL/PlatformTime.h"

namespace
{
	struct FShown
	{
		FString Text;
		double Since = 0.0;
	};
	TMap<FString, FString> GCur;  // noted this frame
	TMap<FString, FShown> GShown; // on screen as of the last frame compared
}

void LeafHudLog::Note(const TCHAR* Id, const FString& Text)
{
	GCur.Add(Id, Text);
}

void LeafHudLog::BeginFrame()
{
	const double Now = FPlatformTime::Seconds();
	TArray<FString> Gone;
	for (const TPair<FString, FShown>& S : GShown)
	{
		const FString* T = GCur.Find(S.Key);
		if (!T || *T != S.Value.Text) Gone.Add(S.Key);
	}
	for (const FString& Id : Gone)
	{
		const FShown S = GShown.FindAndRemoveChecked(Id);
		if (!GCur.Contains(Id)) UE_LOG(LogLeafline, Log, TEXT("HUD off: %s after %.1f s"), *Id, Now - S.Since);
	}
	for (const TPair<FString, FString>& C : GCur)
	{
		if (GShown.Contains(C.Key)) continue;
		FString Also;
		for (const TPair<FString, FString>& O : GCur)
		{
			if (O.Key != C.Key && O.Key != TEXT("prompt")) Also += (Also.IsEmpty() ? TEXT("") : TEXT(", ")) + O.Key;
		}
		UE_LOG(LogLeafline, Log, TEXT("HUD on: %s \"%s\"%s%s"), *C.Key, *C.Value, Also.IsEmpty() ? TEXT("") : TEXT(" | also: "), *Also);
		GShown.Add(C.Key, { C.Value, Now });
	}
	GCur.Reset();
}
