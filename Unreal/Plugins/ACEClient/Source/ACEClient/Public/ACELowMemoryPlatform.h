#pragma once
#include "HAL/Platform.h"

// Phones and standalone headsets (Quest, Android phones, iPhone) share the
// reduced streaming and cache budgets. iOS stops apps well below physical RAM
// (about 3.3 GB on an 8 GB iPhone 16), so it needs them as much as Android.
#define ACE_LOW_MEMORY_PLATFORM (PLATFORM_ANDROID || PLATFORM_IOS)
