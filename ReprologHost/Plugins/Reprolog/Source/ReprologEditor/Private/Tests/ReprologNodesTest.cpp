// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "K2Node_Reprolog.h"

#include "Editor.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "GameFramework/Actor.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Event.h"
#include "Kismet/KismetStringLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/AutomationTest.h"
#include "ReprologNodeLibrary.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	struct FReprologLogCapture final : public FOutputDevice
	{
		TArray<FString> Lines;

		FReprologLogCapture() { GLog->AddOutputDevice(this); }
		virtual ~FReprologLogCapture() override { GLog->RemoveOutputDevice(this); }
		virtual void Serialize(const TCHAR* Text, ELogVerbosity::Type Verbosity, const FName& Category) override
		{
			if (Category == TEXT("LogReprolog"))
			{
				Lines.Add(Text);
			}
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologNodesTest, "Reprolog.Nodes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReprologNodesTest::RunTest(const FString& Parameters)
{
	// BeginPlay -> Reprolog Event -> Reprolog Context -> Reprolog Context with the same value.
	UBlueprint* Blueprint = FKismetEditorUtilities::CreateBlueprint(AActor::StaticClass(), GetTransientPackage(), MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), TEXT("BP_ReprologNodesTest")), BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
	UEdGraph* Graph = FBlueprintEditorUtils::FindEventGraph(Blueprint);
	Graph->Nodes.Empty();
	FGraphNodeCreator<UK2Node_Event> EventCreator(*Graph);
	UK2Node_Event* BeginPlay = EventCreator.CreateNode();
	BeginPlay->EventReference.SetExternalMember(TEXT("ReceiveBeginPlay"), AActor::StaticClass());
	BeginPlay->bOverrideFunction = true;
	EventCreator.Finalize();

	UEdGraphPin* Previous = BeginPlay->FindPinChecked(UEdGraphSchema_K2::PN_Then);
	const auto Append = [&Previous](UK2Node_Reprolog* Node, const TCHAR* NamePin, const TCHAR* Name, const TCHAR* Value)
	{
		Node->FindPinChecked(FName(NamePin))->DefaultValue = Name;
		Node->FindPinChecked(FName(TEXT("Value")))->DefaultValue = Value;
		Previous->MakeLinkTo(Node->GetExecPin());
		Previous = Node->FindPinChecked(UEdGraphSchema_K2::PN_Then);
	};
	FGraphNodeCreator<UK2Node_ReprologEvent> NodeCreator(*Graph);
	UK2Node_ReprologEvent* EventNode = NodeCreator.CreateNode();
	NodeCreator.Finalize();
	Append(EventNode, TEXT("Name"), TEXT("Boss started"), TEXT("phase \"1\""));
	for (int32 Index = 0; Index < 2; ++Index)
	{
		FGraphNodeCreator<UK2Node_ReprologContext> ContextCreator(*Graph);
		UK2Node_ReprologContext* ContextNode = ContextCreator.CreateNode();
		ContextCreator.Finalize();
		Append(ContextNode, TEXT("Key"), TEXT("Quest"), TEXT("3"));
	}
	// A node without a name is reported.
	UEdGraphPin* NamePin = EventNode->FindPinChecked(FName(TEXT("Name")));
	NamePin->DefaultValue.Reset();
	AddExpectedMessagePlain(TEXT("is empty in"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	TestEqual(TEXT("Empty name is a warning"), static_cast<int32>(Blueprint->Status), static_cast<int32>(BS_UpToDateWithWarnings));

	// A connected pin is not empty.
	FGraphNodeCreator<UK2Node_CallFunction> SourceCreator(*Graph);
	UK2Node_CallFunction* Source = SourceCreator.CreateNode();
	Source->SetFromFunction(UKismetStringLibrary::StaticClass()->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UKismetStringLibrary, Concat_StrStr)));
	SourceCreator.Finalize();
	Source->GetReturnValuePin()->MakeLinkTo(NamePin);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	TestEqual(TEXT("Connected name compiles"), static_cast<int32>(Blueprint->Status), static_cast<int32>(BS_UpToDate));
	NamePin->BreakAllPinLinks();

	NamePin->DefaultValue = TEXT("Boss started");
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	TestEqual(TEXT("Blueprint compiles"), static_cast<int32>(Blueprint->Status), static_cast<int32>(BS_UpToDate));

	UReprologNodeLibrary::ClearContexts();
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	if (AActor* Actor = World->SpawnActor<AActor>(Blueprint->GeneratedClass))
	{
		FReprologLogCapture Capture;
		Actor->DispatchBeginPlay();
		GLog->Flush();
		TestEqual(TEXT("Lines"), FString::Join(Capture.Lines, TEXT(" / ")), FString(TEXT("Event: Boss started = phase \"1\" / Context: Quest = 3")));
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	UReprologNodeLibrary::ClearContexts();

	// The console command that packaged builds use gives back the same text.
	const FString Text = TEXT("a|b \"c\" 100% %22 //d\te\\ 'f'");
	FString Encoded = Text;
	for (const TPair<const TCHAR*, const TCHAR*>& Escape : UReprologNodeLibrary::GetCommandEscapes())
	{
		Encoded.ReplaceInline(Escape.Key, Escape.Value, ESearchCase::CaseSensitive);
	}
	FReprologLogCapture Capture;
	GEngine->Exec(nullptr, *FString::Printf(TEXT("Reprolog.Event =%s ="), *Encoded));
	GLog->Flush();
	TestEqual(TEXT("Command round trip"), FString::Join(Capture.Lines, TEXT(" / ")), FString::Printf(TEXT("Event: %s = "), *Text));
	return true;
}

#endif
