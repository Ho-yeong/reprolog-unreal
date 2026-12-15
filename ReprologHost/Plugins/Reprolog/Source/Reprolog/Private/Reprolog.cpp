// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "Reprolog.h"

#define LOCTEXT_NAMESPACE "FReprologModule"

void FReprologModule::StartupModule()
{
	// This code will execute after your module is loaded into memory; the exact timing is specified in the .uplugin file per-module
}

void FReprologModule::ShutdownModule()
{
	// This function may be called during shutdown to clean up your module.  For modules that support dynamic reloading,
	// we call this function before unloading the module.
}

#undef LOCTEXT_NAMESPACE
	
IMPLEMENT_MODULE(FReprologModule, Reprolog)