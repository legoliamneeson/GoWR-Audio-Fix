#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

void AudioLogger_Init(HMODULE selfModule);
void AudioLogger_Shutdown();
