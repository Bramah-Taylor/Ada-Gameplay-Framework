// Copyright Matt Bramah-Taylor, 2025. All Rights Reserved.

#include "Messaging/AdaMessagingSubsystem.h"

#include "Debug/AdaAssertionMacros.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AdaMessagingSubsystem)

DEFINE_LOG_CATEGORY(LogAdaMessagingSubsystem);

UAdaMessagingSubsystem* UAdaMessagingSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* const World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::Assert);
	A_ENSURE_RET(IsValid(World), nullptr);
	
	return UGameInstance::GetSubsystem<UAdaMessagingSubsystem>(World->GetGameInstance());
}

void UAdaMessagingSubsystem::Deinitialize()
{
	ListenerMap.Reset();
	ActorChannels.Reset();

	Super::Deinitialize();
}

void UAdaMessagingSubsystem::BroadcastMessageInternal(const UScriptStruct* StructType, const void* MessageBytes, const AActor* const Actor)
{
	const FName Channel = FName(StructType->GetStructCPPName());
	const FObjectKey ActorKey = IsValid(Actor) ? FObjectKey(Actor) : FObjectKey();

	// Broadcast the message
	if (const FChannelListenerList* const List = FindListenerList(Channel, ActorKey))
	{
		// Copy in case listeners are added or removed while handling callbacks
		const TArray<FMessageListenerData> ListenerArray(List->Listeners);

		for (const FMessageListenerData& Listener : ListenerArray)
		{
			// An earlier callback may have unregistered this one
			if (IsListenerRegistered(Channel, ActorKey, Listener.HandleID))
			{
				Listener.ReceivedCallback(StructType, MessageBytes);
			}
		}
	}
}

void UAdaMessagingSubsystem::K2_BroadcastMessage(const int32& Message, const AActor* const Actor)
{
	// This will never be called, the exec version below will be hit instead
	checkNoEntry();
}

DEFINE_FUNCTION(UAdaMessagingSubsystem::execK2_BroadcastMessage)
{
	Stack.MostRecentPropertyAddress = nullptr;
	Stack.StepCompiledIn<FStructProperty>(nullptr);
	const void* const MessagePtr = Stack.MostRecentPropertyAddress;
	const FStructProperty* const StructProp = CastField<FStructProperty>(Stack.MostRecentProperty);

	P_GET_OBJECT(AActor, Actor);

	P_FINISH;

	if (A_ENSURE((StructProp != nullptr) && (StructProp->Struct != nullptr) && (MessagePtr != nullptr)))
	{
		P_THIS->BroadcastMessageInternal(StructProp->Struct, MessagePtr, Actor);
	}
}

FAdaMessageListenerHandle UAdaMessagingSubsystem::RegisterListenerInternal(TFunction<void(const UScriptStruct*, const void*)>&& Callback, const UScriptStruct* StructType, const AActor* const Actor)
{
	const FName Channel = FName(StructType->GetStructCPPName());

	const FObjectKey ActorKey = IsValid(Actor) ? FObjectKey(Actor) : FObjectKey();
	TListenerMap& RelevantListenerMap = (ActorKey == FObjectKey()) ? ListenerMap : ActorChannels.FindOrAdd(ActorKey);

	FChannelListenerList& List = RelevantListenerMap.FindOrAdd(Channel);

	FMessageListenerData& Entry = List.Listeners.AddDefaulted_GetRef();
	Entry.ReceivedCallback = MoveTemp(Callback);
	Entry.HandleID = ++LatestHandleID;

	return FAdaMessageListenerHandle(Channel, ActorKey, Entry.HandleID);
}

void UAdaMessagingSubsystem::UnregisterListener(FAdaMessageListenerHandle& Handle)
{
	if (Handle.IsValid())
	{
		UnregisterListenerInternal(Handle.Channel, Handle.ActorKey, Handle.ID);

		Handle = FAdaMessageListenerHandle();
	}
	else
	{
		UE_LOG(LogAdaMessagingSubsystem, Warning, TEXT("Trying to unregister an invalid handle."));
	}
}

void UAdaMessagingSubsystem::UnregisterListenerInternal(const FName Channel, const FObjectKey ActorKey, const int32 HandleID)
{
	const bool bIsActorListener = (ActorKey != FObjectKey());

	TListenerMap* const RelevantListenerMap = bIsActorListener ? ActorChannels.Find(ActorKey) : &ListenerMap;
	if (RelevantListenerMap == nullptr)
	{
		return;
	}

	if (FChannelListenerList* const ChannelListeners = RelevantListenerMap->Find(Channel))
	{
		const int32 MatchIndex = ChannelListeners->Listeners.IndexOfByPredicate([HandleID](const FMessageListenerData& Other) { return Other.HandleID == HandleID; });
		if (MatchIndex != INDEX_NONE)
		{
			ChannelListeners->Listeners.RemoveAt(MatchIndex);
		}

		if (ChannelListeners->Listeners.IsEmpty())
		{
			RelevantListenerMap->Remove(Channel);
		}
	}

	if (bIsActorListener && RelevantListenerMap->IsEmpty())
	{
		ActorChannels.Remove(ActorKey);
	}
}

const UAdaMessagingSubsystem::FChannelListenerList* UAdaMessagingSubsystem::FindListenerList(const FName Channel, const FObjectKey ActorKey) const
{
	const TListenerMap* const RelevantListenerMap = (ActorKey == FObjectKey()) ? &ListenerMap : ActorChannels.Find(ActorKey);
	return (RelevantListenerMap != nullptr) ? RelevantListenerMap->Find(Channel) : nullptr;
}

bool UAdaMessagingSubsystem::IsListenerRegistered(const FName Channel, const FObjectKey ActorKey, const int32 HandleID) const
{
	const FChannelListenerList* const List = FindListenerList(Channel, ActorKey);
	return (List != nullptr) && List->Listeners.ContainsByPredicate([HandleID](const FMessageListenerData& Other) { return Other.HandleID == HandleID; });
}