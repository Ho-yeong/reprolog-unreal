// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "K2Node.h"

#include "K2Node_Reprolog.generated.h"

class UK2Node_CallFunction;

/**
 * Base of the Reprolog nodes. In the editor a node calls the plugin. In a cooked build it is removed, or, when the
 * project settings keep it, becomes an engine console command call. Cooked Blueprints never refer to plugin code,
 * because the plugin is not part of Shipping builds.
 */
UCLASS(Abstract)
class REPROLOGNODES_API UK2Node_Reprolog : public UK2Node
{
	GENERATED_BODY()

public:
	virtual void AllocateDefaultPins() override;
	virtual FLinearColor GetNodeTitleColor() const override;
	virtual FText GetMenuCategory() const override;
	virtual void GetMenuActions(FBlueprintActionDatabaseRegistrar& ActionRegistrar) const override;
	virtual void EarlyValidation(FCompilerResultsLog& MessageLog) const override;
	virtual void ExpandNode(FKismetCompilerContext& CompilerContext, UEdGraph* SourceGraph) override;

protected:
	/** Name of the first pin. The second is always Value. */
	virtual FName GetNamePinName() const PURE_VIRTUAL(UK2Node_Reprolog::GetNamePinName, return NAME_None;);
	virtual FName GetFunctionName() const PURE_VIRTUAL(UK2Node_Reprolog::GetFunctionName, return NAME_None;);
	virtual const TCHAR* GetConsoleCommand() const PURE_VIRTUAL(UK2Node_Reprolog::GetConsoleCommand, return TEXT(""););

private:
	void ExpandToFunction(FKismetCompilerContext& CompilerContext, UEdGraph* SourceGraph);
	void ExpandToConsoleCommand(FKismetCompilerContext& CompilerContext, UEdGraph* SourceGraph);
};

/** Writes an event with a name and an optional value to the Reprolog record. Do not pass text typed by the player. */
UCLASS()
class REPROLOGNODES_API UK2Node_ReprologEvent : public UK2Node_Reprolog
{
	GENERATED_BODY()

public:
	virtual FText GetNodeTitle(ENodeTitleType::Type TitleType) const override;
	virtual FText GetTooltipText() const override;

protected:
	virtual FName GetNamePinName() const override;
	virtual FName GetFunctionName() const override;
	virtual const TCHAR* GetConsoleCommand() const override;
};

/** Sets a named value that stays valid until it is set again, such as the current quest. Do not pass text typed by the player. */
UCLASS()
class REPROLOGNODES_API UK2Node_ReprologContext : public UK2Node_Reprolog
{
	GENERATED_BODY()

public:
	virtual FText GetNodeTitle(ENodeTitleType::Type TitleType) const override;
	virtual FText GetTooltipText() const override;

protected:
	virtual FName GetNamePinName() const override;
	virtual FName GetFunctionName() const override;
	virtual const TCHAR* GetConsoleCommand() const override;
};
