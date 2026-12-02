// Mac interface (Docs/macOS/DESIGN.md): sizing in points, key labels, and a HUD that
// keeps its groups apart at common Mac window sizes.
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Mobile/ACEMobileSettings.h"
#include "Mobile/ACEMobileKit.h"
#include "Mobile/ACEMobileWidget.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Layout/SBox.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACEMobileDesktopSizeTest,"ACE.Mobile.Desktop.Size",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::ClientContext|EAutomationTestFlags::EngineFilter)
bool FACEMobileDesktopSizeTest::RunTest(const FString&)
{
    // 1440x900 pt, at 1x and on a Retina display (2x pixels): the same 1440-unit-high HUD.
    TestTrue(TEXT("1x window: 1.6 units per point"),ACEMobile::DesktopLogicalSize({1440,900},{1440,900},1.f,1.f).Equals(FVector2D(2304,1440),.01));
    TestTrue(TEXT("Retina window: same physical size"),ACEMobile::DesktopLogicalSize({1440,900},{2880,1800},2.f,1.f).Equals(FVector2D(2304,1440),.01));
    // UMG may scale the widget: logical size follows the window's points, keeping the aspect.
    TestTrue(TEXT("Widget DPI scaling doesn't change the HUD size"),ACEMobile::DesktopLogicalSize({1728,1080},{1440,900},1.f,1.f).Equals(FVector2D(2304,1440),.01));
    // Larger interface sizes mean fewer units on screen (everything draws bigger).
    TestTrue(TEXT("Large interface"),FMath::IsNearlyEqual(ACEMobile::DesktopLogicalSize({1440,900},{1440,900},1.f,1.2f).Y,1200.0,.01));
    // Apple's 640x360 minimum window still gets a usable layout.
    TestTrue(TEXT("Small windows keep a minimum layout height"),FMath::IsNearlyEqual(ACEMobile::DesktopLogicalSize({640,360},{640,360},1.f,1.f).Y,720.0,.01));
    TestTrue(TEXT("Degenerate geometry falls back"),ACEMobile::DesktopLogicalSize({0,0},{0,0},1.f,1.f).Equals(FVector2D(1600,900),.01));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACEMobileDesktopKeysTest,"ACE.Mobile.Desktop.KeyLabels",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::ClientContext|EAutomationTestFlags::EngineFilter)
bool FACEMobileDesktopKeysTest::RunTest(const FString&)
{
    // The bundled fonts lack the modifier symbols; labels spell them out.
    TestEqual(TEXT("Command"),ACEMobileKit::KeyGlyphs(TEXT("⌘W")),FString(TEXT("Cmd-W")));
    TestEqual(TEXT("Chord"),ACEMobileKit::KeyGlyphs(TEXT("⌃⌘S")),FString(TEXT("Ctrl-Cmd-S")));
    TestEqual(TEXT("Option"),ACEMobileKit::KeyGlyphs(TEXT("⌥1")),FString(TEXT("Option-1")));
    TestEqual(TEXT("A modifier alone stays a word"),ACEMobileKit::KeyGlyphs(TEXT("Walk ⇧")),FString(TEXT("Walk Shift")));
    TestEqual(TEXT("Help tag"),ACEMobileKit::KeyGlyphs(TEXT("Closes this window  ⌘W")),FString(TEXT("Closes this window  Cmd-W")));
    TestEqual(TEXT("Plain text is unchanged"),ACEMobileKit::KeyGlyphs(TEXT("Inventory")),FString(TEXT("Inventory")));
    if(ACEMobile::IsDesktopUI())
    {
        TestEqual(TEXT("Touch wording becomes pointer wording"),ACEMobileKit::PointerWording(TEXT("Tap an item for its card. Long-press to use it.")),
            FString(TEXT("Click an item for its card. Right-click to use it.")));
        TestEqual(TEXT("Words containing tap are kept"),ACEMobileKit::PointerWording(TEXT("Tapestry")),FString(TEXT("Tapestry")));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACEMobileDesktopLayoutTest,"ACE.Mobile.Desktop.HUDLayout",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::ClientContext|EAutomationTestFlags::EngineFilter)
bool FACEMobileDesktopLayoutTest::RunTest(const FString&)
{
    auto* W=NewObject<UACEMobileWidget>();
    auto Overlaps=[](const FSlateRect& A,const FSlateRect& B){return A.Left<B.Right && B.Left<A.Right && A.Top<B.Bottom && B.Top<A.Bottom;};
    // Window sizes in points: Apple's 1280x720 start, MacBook Air, 16:9 and 4:3 displays, the minimum.
    for(const FVector2D Points:{FVector2D(1280,720),FVector2D(1470,956),FVector2D(1920,1080),FVector2D(1024,768),FVector2D(640,360)})
    {
        W->ViewSize=ACEMobile::DesktopLogicalSize(Points,Points,1.f,1.f);
        const FSlateRect Screen(0,0,W->ViewSize.X,W->ViewSize.Y);
        const FString Where=FString::Printf(TEXT(" at %.0fx%.0f pt"),Points.X,Points.Y);
        const FSlateRect Chat=W->DesktopChatRect(),Vitals=W->DesktopVitalsRect(),Target=W->DesktopTargetRect();
        const FSlateRect Stance=W->DesktopStanceRect(),First=W->DesktopSlotRect(0),Last=W->DesktopSlotRect(W->DesktopSlotCount()-1);
        const FSlateRect Bar(Stance.Left,First.Top,Last.Right,Last.Bottom);
        const FVector2D RC=W->DesktopRadarCenter();const float RR=W->DesktopRadarRadius();
        const FSlateRect Radar(RC.X-RR,RC.Y-RR,RC.X+RR,RC.Y+RR);
        const FSlateRect Tools(W->DesktopToolRect(0).Left,W->DesktopToolRect(0).Top,W->DesktopToolRect(W->DesktopToolbar().Num()-1).Right,W->DesktopToolRect(0).Bottom);
        for(const FSlateRect& R:{Chat,Vitals,Target,Bar,Radar,Tools})
            TestTrue(TEXT("HUD groups stay on screen")+Where,R.Left>=0 && R.Top>=0 && R.Right<=Screen.Right && R.Bottom<=Screen.Bottom);
        TestFalse(TEXT("Chat clears the action bar")+Where,Overlaps(Chat,Bar));
        TestFalse(TEXT("Chat clears the vitals and buffs")+Where,Overlaps(Chat,FSlateRect(Vitals.Left,Vitals.Top,Vitals.Right,Vitals.Bottom+80)));
        TestFalse(TEXT("Target clears the vitals")+Where,Overlaps(Target,Vitals));
        TestFalse(TEXT("Target clears the radar")+Where,Overlaps(Target,Radar));
        TestFalse(TEXT("Toolbar sits under the radar")+Where,Overlaps(Tools,Radar));
        TestTrue(TEXT("Action slots are at least a 28 pt click target")+Where,First.GetSize().Y/ACEMobile::DesktopUnitsPerPoint>=28.f);
    }
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACEMobileSteadyWrapTest,"ACE.Mobile.Desktop.SteadyWrap",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::ClientContext|EAutomationTestFlags::EngineFilter)
bool FACEMobileSteadyWrapTest::RunTest(const FString&)
{
    // A rebuilt wrap box lays out at its last width on its first frame (no one-frame jump):
    // five 100x20 cells in a 600-wide box are one row, not five.
    auto Make=[](FName Id)
    {
        auto W=ACEMobileKit::WrapBox(Id);
        for(int32 I=0;I<5;++I)W->AddSlot()[SNew(SBox).WidthOverride(100).HeightOverride(20)];
        return W;
    };
    const FName Id(TEXT("SteadyWrapTest"));
    auto First=Make(Id);
    First->SlatePrepass(1.f);
    TestTrue(TEXT("A never-seen box starts at Slate's 100 px default"),First->GetDesiredSize().Y>=99.f);
    First->Tick(FGeometry::MakeRoot(FVector2D(600,200),FSlateLayoutTransform()),0,0);
    auto Rebuilt=Make(Id);
    Rebuilt->SlatePrepass(1.f);
    TestEqual(TEXT("A rebuilt box starts at its last width"),(float)Rebuilt->GetDesiredSize().Y,20.f);
    return true;
}
#endif
