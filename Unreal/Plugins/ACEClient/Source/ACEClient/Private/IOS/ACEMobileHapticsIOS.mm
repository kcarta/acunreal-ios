#include "Mobile/ACEMobileKit.h"
#import <UIKit/UIKit.h>

// Taptic Engine feedback. UIKit generators must be used on the main thread.
void ACEMobileKit::Haptic(EHaptic Kind)
{
    dispatch_async(dispatch_get_main_queue(),^{
        switch(Kind)
        {
        case EHaptic::Light:{UIImpactFeedbackGenerator* G=[[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleLight];[G impactOccurred];[G release];break;}
        case EHaptic::Medium:{UIImpactFeedbackGenerator* G=[[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleMedium];[G impactOccurred];[G release];break;}
        case EHaptic::Heavy:{UIImpactFeedbackGenerator* G=[[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleHeavy];[G impactOccurred];[G release];break;}
        case EHaptic::Selection:{UISelectionFeedbackGenerator* G=[[UISelectionFeedbackGenerator alloc] init];[G selectionChanged];[G release];break;}
        default:
        {
            UINotificationFeedbackGenerator* G=[[UINotificationFeedbackGenerator alloc] init];
            [G notificationOccurred:Kind==EHaptic::Success?UINotificationFeedbackTypeSuccess:Kind==EHaptic::Warning?UINotificationFeedbackTypeWarning:UINotificationFeedbackTypeError];
            [G release];break;
        }
        }
    });
}
