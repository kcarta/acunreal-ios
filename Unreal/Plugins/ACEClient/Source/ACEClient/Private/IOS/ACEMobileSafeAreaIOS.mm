#include "Mobile/ACEMobileSafeArea.h"
#include "HAL/PlatformTime.h"
#import <UIKit/UIKit.h>
#include <atomic>

// The game thread must never wait for the main thread (rotation and app events can
// block it), so the insets are refreshed asynchronously and read from a cache.
namespace
{
std::atomic<float> CachedL{0},CachedT{0},CachedR{0},CachedB{0};
double LastRequest=-100;
}
FMargin ACEMobileSafeArea::QueryIOS()
{
    const double Now=FPlatformTime::Seconds();
    if(Now-LastRequest>1.0)
    {
        LastRequest=Now;
        dispatch_async(dispatch_get_main_queue(),^{
            for(UIScene* Scene in [UIApplication sharedApplication].connectedScenes)
            {
                if(![Scene isKindOfClass:[UIWindowScene class]])continue;
                for(UIWindow* Window in ((UIWindowScene*)Scene).windows)
                {
                    const UIEdgeInsets In=Window.safeAreaInsets;const CGFloat Scale=Window.screen.nativeScale;
                    CachedL=In.left*Scale;CachedT=In.top*Scale;CachedR=In.right*Scale;CachedB=In.bottom*Scale;
                    return;
                }
            }
        });
    }
    return FMargin(CachedL.load(),CachedT.load(),CachedR.load(),CachedB.load());
}
