#pragma once
#include "CoreMinimal.h"
#include "Layout/Margin.h"

/** Device safe-area insets (Dynamic Island, home indicator) in pixels.
 *  UE 5.8 reads them from the app delegate's window, which is nil under the UIScene
 *  lifecycle that iOS 27 requires, so SSafeZone always got zero. This reads the
 *  active UIWindowScene instead. Elsewhere, -ACEMockSafeArea=L,T,R,B (pixels)
 *  simulates a phone for the Mac preview. */
namespace ACEMobileSafeArea
{
    ACECLIENT_API FMargin InsetsPixels();
#if PLATFORM_IOS
    /** Implemented in Private/IOS/ACEMobileSafeAreaIOS.mm. */
    FMargin QueryIOS();
#endif
}
