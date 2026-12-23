// Copyright Matt Bramah-Taylor, 2025. All Rights Reserved.

#pragma once

#include "Subsystems/GameInstanceSubsystem.h"
#include "UObject/Class.h"
#include "UObject/ObjectKey.h"
#include "AdaMessagingSubsystem.generated.h"

class AActor;
class UAdaMessagingSubsystem;

USTRUCT(BlueprintType)
struct FAdaMessageListenerHandle
{
	GENERATED_BODY()

	friend UAdaMessagingSubsystem;

public:
	FAdaMessageListenerHandle() {}

	bool IsValid() const { return ID != 0 && Channel != NAME_None; }

private:
	UPROPERTY(Transient)
	FName Channel = NAME_None;

	// The actor whose messages we're listening for. Unset when listening for messages from anyone.
	FObjectKey ActorKey;

	UPROPERTY(Transient)
	int32 ID = 0;

	FAdaMessageListenerHandle(const FName InChannel, const FObjectKey InActorKey, const int32 InID) : Channel(InChannel), ActorKey(InActorKey), ID(InID) {}
};

DECLARE_LOG_CATEGORY_EXTERN(LogAdaMessagingSubsystem, Log, All);

// Simple messaging system derived from Lyra's gameplay message router.
// Message broadcasters and listeners explicitly register to a specific message type instead of a gameplay tag channel as this gives us type safety
// and simplifies usage of the API while also making the internals of the class cleaner.
UCLASS()
class ADACORE_API UAdaMessagingSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

	friend struct FAdaMessageListenerHandle;
	
public:

	/// @brief	Get the current instance of the messaging subsystem.
	/// @return The message subsystem for the game instance associated with the world of the specified object.
	UFUNCTION(BlueprintCallable)
	static UAdaMessagingSubsystem* Get(const UObject* WorldContextObject);

	// Begin UGameInstanceSubsystem overrides.
	virtual void Deinitialize() override;
	// End UGameInstanceSubsystem overrides.

	/// @brief	Broadcast a message of the specified type.
	/// @param	Message			The message to send to listeners.
	/// @param	OwningActor		Optional param which will limit the broadcast of this message to listeners who are listening only for this specific actor.
	/// @note	Callbacks can safely register and unregister listeners and broadcast messages. A listener registered during a broadcast first
	///			hears the next one.
	template <typename FMessageStructType>
	void BroadcastMessage(const FMessageStructType& Message, const AActor* const OwningActor = nullptr)
	{
		const UScriptStruct* StructType = TBaseStructure<FMessageStructType>::Get();
		BroadcastMessageInternal(StructType, &Message, OwningActor);
	}

	/// @brief	Register a callback to receive specific messages
	/// @param	Callback		Function to call with the message when someone broadcasts it.
	/// @param	Actor			Optional parameter for if we want to listen to events broadcast by a specific actor only.
	/// @return	A handle that can be used to unregister this listener.
	template <typename FMessageStructType>
	FAdaMessageListenerHandle RegisterListener(TFunction<void(const FMessageStructType&)>&& Callback, const AActor* const Actor = nullptr)
	{
		auto ThunkCallback = [InnerCallback = MoveTemp(Callback)](const UScriptStruct* SenderStructType, const void* SenderPayload)
		{
			InnerCallback(*static_cast<const FMessageStructType*>(SenderPayload));
		};

		const UScriptStruct* StructType = TBaseStructure<FMessageStructType>::Get();
		return RegisterListenerInternal(ThunkCallback, StructType, Actor);
	}

	/// @brief	Register to receive messages of a specified type and handle it with a specified member function.
	///			Executes a weak object validity check to ensure the object registering the function still exists before triggering the callback.
	/// @param	Object			The object instance to call the function on.
	/// @param	Function		Member function to call with the message when someone broadcasts it.
	/// @param	Actor			Optional parameter for if we want to listen to events broadcast by a specific actor only.
	/// @return A handle that can be used to unregister this listener.
	template <typename FMessageStructType, typename TOwner = UObject>
	FAdaMessageListenerHandle RegisterListener(TOwner* Object, void(TOwner::* Function)(const FMessageStructType&), const AActor* const Actor = nullptr)
	{
		TWeakObjectPtr<TOwner> WeakObject(Object);
		return RegisterListener<FMessageStructType>([WeakObject, Function](const FMessageStructType& Payload)
			{
				if (TOwner* StrongObject = WeakObject.Get())
				{
					(StrongObject->*Function)(Payload);
				}
			}, Actor);
	}

	/// @brief	Remove a message listener previously registered by RegisterListener.
	/// @param	Handle			The handle returned by RegisterListener, which is invalid afterwards.
	/// @note	An unregistered listener is never called, even if its message is being broadcast at the time.
	void UnregisterListener(FAdaMessageListenerHandle& Handle);

protected:
	/// @brief	Broadcast a message on the specified channel.
	/// @param Message			The message to send.
	UFUNCTION(BlueprintCallable, CustomThunk, Category = Messaging, Meta = (CustomStructureParam = "Message", AllowAbstract = "false", DisplayName = "Broadcast Message"))
	void K2_BroadcastMessage(const int32& Message, const AActor* const Actor = nullptr);

	DECLARE_FUNCTION(execK2_BroadcastMessage);

private:
	// Internal helper for broadcasting a message.
	void BroadcastMessageInternal(const UScriptStruct* StructType, const void* MessageBytes, const AActor* const OwningActor = nullptr);

	// Internal helper for registering a message listener.
	FAdaMessageListenerHandle RegisterListenerInternal(TFunction<void(const UScriptStruct*, const void*)>&& Callback, const UScriptStruct* StructType, const AActor* const Actor = nullptr);

	void UnregisterListenerInternal(const FName Channel, const FObjectKey ActorKey, const int32 HandleID);

private:
	struct FMessageListenerData
	{
		// Callback for when a message has been received.
		TFunction<void(const UScriptStruct*, const void*)> ReceivedCallback;

		int32 HandleID = 0;
	};

	// List of all entries for a given channel.
	struct FChannelListenerList
	{
		TArray<FMessageListenerData> Listeners;
	};

	// An unset actor key means the listeners for messages from anyone.
	const FChannelListenerList* FindListenerList(const FName Channel, const FObjectKey ActorKey) const;
	bool IsListenerRegistered(const FName Channel, const FObjectKey ActorKey, const int32 HandleID) const;

	// Shared by every list, so that a handle can only ever match its own listener.
	int32 LatestHandleID = 0;

	// We still use 'channels' internally using script struct FNames for safe struct type identification.
	using TListenerMap = TMap<FName, FChannelListenerList>;
	TListenerMap ListenerMap;

	TMap<FObjectKey, TListenerMap> ActorChannels;
};