#include "Mobile/ACEMobileSafeArea.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

FMargin ACEMobileSafeArea::InsetsPixels()
{
#if PLATFORM_IOS
    return QueryIOS();
#else
    static const FMargin Mock=[]()
    {
        FString Value;
        if(!FParse::Value(FCommandLine::Get(),TEXT("ACEMockSafeArea="),Value,false))return FMargin(0); // false: keep the commas
        TArray<FString> Parts;Value.ParseIntoArray(Parts,TEXT(","));
        if(Parts.Num()!=4)return FMargin(0);
        return FMargin(FCString::Atof(*Parts[0]),FCString::Atof(*Parts[1]),FCString::Atof(*Parts[2]),FCString::Atof(*Parts[3]));
    }();
    return Mock;
#endif
}
