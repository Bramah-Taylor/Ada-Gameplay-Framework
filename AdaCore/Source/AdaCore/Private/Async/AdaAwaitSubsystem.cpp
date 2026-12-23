// Copyright Matt Bramah-Taylor, 2025. All Rights Reserved.

#include "Async/AdaAwaitSubsystem.h"

#include "Debug/AdaAssertionMacros.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AdaAwaitSubsystem)

DEFINE_LOG_CATEGORY(LogAdaAwaitSubsystem);

UAdaAwaitSubsystem* UAdaAwaitSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* const World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::Assert);
	A_ENSURE_RET(IsValid(World), nullptr);
	
	return UGameInstance::GetSubsystem<UAdaAwaitSubsystem>(World->GetGameInstance());
}

bool UAdaAwaitSubsystem::HasConditionBeenMet(const FGameplayTag ConditionTag) const
{
	return SatisfiedConditions.HasTagExact(ConditionTag);
}

bool UAdaAwaitSubsystem::HaveAllConditionsBeenMet(const FGameplayTagContainer& Conditions) const
{
	return SatisfiedConditions.HasAllExact(Conditions);
}

void UAdaAwaitSubsystem::UnregisterListener(FAdaAwaitListenerHandle& ListenerHandle)
{
	if (!ListenerHandle.IsValid())
	{
		UE_LOG(LogAdaAwaitSubsystem, Error, TEXT("%hs: Attempting to unregister invalid handle."), __FUNCTION__);
		return;
	}
	
	FListenerList* const ListenerList = ListenerMap.Find(ListenerHandle.ConditionTag);
	
	// Invalid listeners, nothing to unregister.
	if (ListenerList == nullptr)
	{
		return;
	}
	
	int32 MatchIndex = ListenerList->Listeners.IndexOfByPredicate([ID = ListenerHandle.HandleID](const FListenerData& Other) { return Other.HandleID == ID; });
	if (MatchIndex != INDEX_NONE)
	{
		ListenerList->Listeners.RemoveAt(MatchIndex);
	}
	
	if (ListenerList->Listeners.IsEmpty())
	{
		ListenerMap.Remove(ListenerHandle.ConditionTag);
	}
	
	ListenerHandle.ConditionTag = FGameplayTag::EmptyTag;
}

void UAdaAwaitSubsystem::NotifyConditionMet(const FGameplayTag ConditionTag)
{
	A_ENSURE_RET(!SatisfiedConditions.HasTagExact(ConditionTag), void());
	
	SatisfiedConditions.AddTag(ConditionTag);
	
	// A callback can register or unregister anything, so take one listener at a time and look the list up again after each. This always ends,
	// because a met condition can't gain listeners.
	while (FListenerList* const ListenerList = ListenerMap.Find(ConditionTag))
	{
		const FListenerData Listener = MoveTemp(ListenerList->Listeners[0]);
		ListenerList->Listeners.RemoveAt(0);

		// Empty lists are never left in the map.
		if (ListenerList->Listeners.IsEmpty())
		{
			ListenerMap.Remove(ConditionTag);
		}

		Listener.Callback();
	}

	// Taken out of the map, as meeting a dependent condition calls its listeners, which can register more. This comes after our own listeners,
	// so they can still add sub-conditions to a dependent condition before it's met.
	FGameplayTagContainer DependentConditions;
	PrimaryConditionMap.RemoveAndCopyValue(ConditionTag, DependentConditions);

	for (const FGameplayTag& DependentTag : DependentConditions)
	{
		FGameplayTagContainer* const DependentSubConditions = SubConditionMap.Find(DependentTag);
		A_ENSURE_RET(DependentSubConditions != nullptr, void());

		DependentSubConditions->RemoveTag(ConditionTag);

		if (DependentSubConditions->IsEmpty())
		{
			NotifyConditionMet(DependentTag);
		}
	}
}

void UAdaAwaitSubsystem::RegisterSubCondition(const FGameplayTag ConditionTag, const FGameplayTag SubConditionTag)
{
	RegisterSubConditions(ConditionTag, SubConditionTag.GetSingleTagContainer());
}

void UAdaAwaitSubsystem::RegisterSubConditions(const FGameplayTag ConditionTag, const FGameplayTagContainer& SubConditions)
{
	if (SatisfiedConditions.HasTagExact(ConditionTag))
	{
		UE_LOG(LogAdaAwaitSubsystem, Error, TEXT("%hs: Attempting to register subconditions for condition %s, which has already succeeded."), __FUNCTION__, *ConditionTag.ToString());
		return;
	}
	
	// Only these are stored: a met sub-condition is never notified again, so it would never be checked off.
	FGameplayTagContainer UnmetSubConditions;
	for (const FGameplayTag& DependencyTag : SubConditions)
	{
		if (SatisfiedConditions.HasTagExact(DependencyTag))
		{
			continue;
		}
		
		UnmetSubConditions.AddTag(DependencyTag);
		
		if (FGameplayTagContainer* Dependencies = PrimaryConditionMap.Find(DependencyTag))
		{
			Dependencies->AddTag(ConditionTag);
		}
		else
		{
			PrimaryConditionMap.Add(DependencyTag, ConditionTag.GetSingleTagContainer());
		}
	}
	
	if (UnmetSubConditions.IsEmpty())
	{
		UE_LOG(LogAdaAwaitSubsystem, Error, TEXT("%hs: All subconditions for condition %s have already succeeded prior to registration."), __FUNCTION__, *ConditionTag.ToString());
		return;
	}
	
	if (FGameplayTagContainer* ExistingSubConditions = SubConditionMap.Find(ConditionTag))
	{
		ExistingSubConditions->AppendTags(UnmetSubConditions);
	}
	else
	{
		SubConditionMap.Add(ConditionTag, MoveTemp(UnmetSubConditions));
	}
}

FAdaAwaitListenerHandle UAdaAwaitSubsystem::RegisterListener(const FGameplayTag ConditionTag, TFunction<void()>&& Callback)
{
	if (SatisfiedConditions.HasTagExact(ConditionTag))
	{
		Callback();
		return FAdaAwaitListenerHandle();
	}
	
	FListenerList& ListenerList = ListenerMap.FindOrAdd(ConditionTag);
	FListenerData& ListenerData = ListenerList.Listeners.AddDefaulted_GetRef();
	ListenerData.Callback = Callback;
	ListenerData.HandleID = ++LatestHandleID;
	
	FAdaAwaitListenerHandle Handle;
	Handle.HandleID = ListenerData.HandleID;
	Handle.ConditionTag = ConditionTag;
	
	return Handle;
}