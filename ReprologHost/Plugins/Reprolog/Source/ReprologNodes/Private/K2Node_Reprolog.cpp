// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "K2Node_Reprolog.h"

#include "BlueprintActionDatabaseRegistrar.h"
#include "BlueprintNodeSpawner.h"
#include "EdGraphSchema_K2.h"
#include "K2Node_CallFunction.h"
#include "Kismet/KismetStringLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/CompilerResultsLog.h"
#include "KismetCompiler.h"
#include "ReprologNodeLibrary.h"
#include "ReprologSettings.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(K2Node_Reprolog)

#define LOCTEXT_NAMESPACE "ReprologNodes"

namespace
{
	const FName ValuePinName(TEXT("Value"));

	UK2Node_CallFunction* SpawnCall(FKismetCompilerContext& CompilerContext, UEdGraph* SourceGraph, UK2Node* SourceNode, UClass* Class, FName FunctionName)
	{
		UK2Node_CallFunction* Call = CompilerContext.SpawnIntermediateNode<UK2Node_CallFunction>(SourceNode, SourceGraph);
		Call->SetFromFunction(Class->FindFunctionByName(FunctionName));
		Call->AllocateDefaultPins();
		return Call;
	}
}

void UK2Node_Reprolog::AllocateDefaultPins()
{
	CreatePin(EGPD_Input, UEdGraphSchema_K2::PC_Exec, UEdGraphSchema_K2::PN_Execute);
	CreatePin(EGPD_Output, UEdGraphSchema_K2::PC_Exec, UEdGraphSchema_K2::PN_Then);
	// No output data pins: the node can be missing in cooked builds.
	CreatePin(EGPD_Input, UEdGraphSchema_K2::PC_String, GetNamePinName());
	CreatePin(EGPD_Input, UEdGraphSchema_K2::PC_String, ValuePinName);
	Super::AllocateDefaultPins();
}

FLinearColor UK2Node_Reprolog::GetNodeTitleColor() const
{
	return FLinearColor(0.05f, 0.35f, 0.45f);
}

FText UK2Node_Reprolog::GetMenuCategory() const
{
	return LOCTEXT("MenuCategory", "Reprolog");
}

void UK2Node_Reprolog::GetMenuActions(FBlueprintActionDatabaseRegistrar& ActionRegistrar) const
{
	if (ActionRegistrar.IsOpenForRegistration(GetClass()))
	{
		ActionRegistrar.AddBlueprintAction(GetClass(), UBlueprintNodeSpawner::Create(GetClass()));
	}
}

void UK2Node_Reprolog::EarlyValidation(FCompilerResultsLog& MessageLog) const
{
	Super::EarlyValidation(MessageLog);
	const UEdGraphPin* NamePin = FindPin(GetNamePinName());
	if (NamePin && NamePin->LinkedTo.IsEmpty() && NamePin->DefaultValue.IsEmpty())
	{
		MessageLog.Warning(*LOCTEXT("EmptyName", "@@ is empty in @@.").ToString(), NamePin, this);
	}
}

void UK2Node_Reprolog::ExpandNode(FKismetCompilerContext& CompilerContext, UEdGraph* SourceGraph)
{
	Super::ExpandNode(CompilerContext, SourceGraph);

	// The cook command does not know whether the build will be Shipping, so every cooked build is treated the same.
	// A console command needs a world, which Blueprints without GetWorld cannot give.
	if (!IsRunningCookCommandlet())
	{
		ExpandToFunction(CompilerContext, SourceGraph);
	}
	else if (GetDefault<UReprologSettings>()->bKeepNodesInCookedBuilds && FBlueprintEditorUtils::ImplementsGetWorld(GetBlueprint()))
	{
		ExpandToConsoleCommand(CompilerContext, SourceGraph);
	}
	else
	{
		const TArray<UEdGraphPin*> Sources = GetExecPin()->LinkedTo;
		const TArray<UEdGraphPin*> Targets = FindPinChecked(UEdGraphSchema_K2::PN_Then)->LinkedTo;
		for (UEdGraphPin* Source : Sources)
		{
			for (UEdGraphPin* Target : Targets)
			{
				Source->MakeLinkTo(Target);
			}
		}
	}
	BreakAllNodeLinks();
}

void UK2Node_Reprolog::ExpandToFunction(FKismetCompilerContext& CompilerContext, UEdGraph* SourceGraph)
{
	UK2Node_CallFunction* Call = SpawnCall(CompilerContext, SourceGraph, this, UReprologNodeLibrary::StaticClass(), GetFunctionName());
	CompilerContext.MovePinLinksToIntermediate(*GetExecPin(), *Call->GetExecPin());
	CompilerContext.MovePinLinksToIntermediate(*FindPinChecked(UEdGraphSchema_K2::PN_Then), *Call->GetThenPin());
	CompilerContext.MovePinLinksToIntermediate(*FindPinChecked(GetNamePinName()), *Call->FindPinChecked(GetNamePinName()));
	CompilerContext.MovePinLinksToIntermediate(*FindPinChecked(ValuePinName), *Call->FindPinChecked(ValuePinName));
}

void UK2Node_Reprolog::ExpandToConsoleCommand(FKismetCompilerContext& CompilerContext, UEdGraph* SourceGraph)
{
	const UEdGraphSchema_K2* Schema = CompilerContext.GetSchema();
	UK2Node_CallFunction* Execute = SpawnCall(CompilerContext, SourceGraph, this, UKismetSystemLibrary::StaticClass(), GET_FUNCTION_NAME_CHECKED(UKismetSystemLibrary, ExecuteConsoleCommand));
	CompilerContext.MovePinLinksToIntermediate(*GetExecPin(), *Execute->GetExecPin());
	CompilerContext.MovePinLinksToIntermediate(*FindPinChecked(UEdGraphSchema_K2::PN_Then), *Execute->GetThenPin());

	// Builds: Command =name =value. Text known now is put in Literal, and pins with links are joined at run time.
	FString Literal = FString(GetConsoleCommand()) + TEXT(" =");
	UEdGraphPin* Joined = nullptr;
	const auto Join = [&](UEdGraphPin* Right)
	{
		UK2Node_CallFunction* Concat = SpawnCall(CompilerContext, SourceGraph, this, UKismetStringLibrary::StaticClass(), GET_FUNCTION_NAME_CHECKED(UKismetStringLibrary, Concat_StrStr));
		UEdGraphPin* Left = Concat->FindPinChecked(TEXT("A"));
		if (Joined)
		{
			Schema->TryCreateConnection(Joined, Left);
		}
		if (Right)
		{
			if (!Joined)
			{
				Left->DefaultValue = Literal;
				Literal.Reset();
			}
			Schema->TryCreateConnection(Right, Concat->FindPinChecked(TEXT("B")));
		}
		else
		{
			Concat->FindPinChecked(TEXT("B"))->DefaultValue = Literal;
			Literal.Reset();
		}
		Joined = Concat->GetReturnValuePin();
	};
	const auto AddArgument = [&](FName PinName)
	{
		UEdGraphPin* Pin = FindPinChecked(PinName);
		if (Pin->LinkedTo.IsEmpty())
		{
			FString Text = Pin->DefaultValue;
			for (const TPair<const TCHAR*, const TCHAR*>& Escape : UReprologNodeLibrary::GetCommandEscapes())
			{
				Text.ReplaceInline(Escape.Key, Escape.Value, ESearchCase::CaseSensitive);
			}
			Literal += Text;
			return;
		}
		UEdGraphPin* Encoded = nullptr;
		for (const TPair<const TCHAR*, const TCHAR*>& Escape : UReprologNodeLibrary::GetCommandEscapes())
		{
			UK2Node_CallFunction* Replace = SpawnCall(CompilerContext, SourceGraph, this, UKismetStringLibrary::StaticClass(), GET_FUNCTION_NAME_CHECKED(UKismetStringLibrary, Replace));
			UEdGraphPin* Source = Replace->FindPinChecked(TEXT("SourceString"));
			if (Encoded)
			{
				Schema->TryCreateConnection(Encoded, Source);
			}
			else
			{
				CompilerContext.MovePinLinksToIntermediate(*Pin, *Source);
			}
			Replace->FindPinChecked(TEXT("From"))->DefaultValue = Escape.Key;
			Replace->FindPinChecked(TEXT("To"))->DefaultValue = Escape.Value;
			Encoded = Replace->GetReturnValuePin();
		}
		if (Joined)
		{
			Join(nullptr);
		}
		Join(Encoded);
	};

	AddArgument(GetNamePinName());
	Literal += TEXT(" =");
	AddArgument(ValuePinName);

	UEdGraphPin* Command = Execute->FindPinChecked(TEXT("Command"));
	if (Joined)
	{
		if (!Literal.IsEmpty())
		{
			Join(nullptr);
		}
		Schema->TryCreateConnection(Joined, Command);
	}
	else
	{
		Command->DefaultValue = Literal;
	}
}

FText UK2Node_ReprologEvent::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	return LOCTEXT("EventTitle", "Reprolog Event");
}

FText UK2Node_ReprologEvent::GetTooltipText() const
{
	return LOCTEXT("EventTooltip", "Writes an event with a name and an optional value to the Reprolog record and the output log.\nDo not pass text typed by the player.\nRemoved from packaged builds unless Keep Nodes In Cooked Builds is on in the project settings.");
}

FName UK2Node_ReprologEvent::GetNamePinName() const { return TEXT("Name"); }
FName UK2Node_ReprologEvent::GetFunctionName() const { return GET_FUNCTION_NAME_CHECKED(UReprologNodeLibrary, RecordEvent); }
const TCHAR* UK2Node_ReprologEvent::GetConsoleCommand() const { return TEXT("Reprolog.Event"); }

FText UK2Node_ReprologContext::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	return LOCTEXT("ContextTitle", "Reprolog Context");
}

FText UK2Node_ReprologContext::GetTooltipText() const
{
	return LOCTEXT("ContextTooltip", "Sets a named value that stays valid until it is set again, such as the current quest.\nDo not pass text typed by the player.\nRemoved from packaged builds unless Keep Nodes In Cooked Builds is on in the project settings.");
}

FName UK2Node_ReprologContext::GetNamePinName() const { return TEXT("Key"); }
FName UK2Node_ReprologContext::GetFunctionName() const { return GET_FUNCTION_NAME_CHECKED(UReprologNodeLibrary, SetContext); }
const TCHAR* UK2Node_ReprologContext::GetConsoleCommand() const { return TEXT("Reprolog.Context"); }

#undef LOCTEXT_NAMESPACE
