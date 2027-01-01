#pragma once
// Part of the Windows SDK that MinGW doesn't have; WebView2.h needs it.
typedef struct EventRegistrationToken { __int64 value; } EventRegistrationToken;
