// SPDX-License-Identifier: MPL-2.0
#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Components/ActorComponent.h"
#include "BriefingSubsystem.generated.h"


// Dynamic replicated component on the owning player's controller. No world
// markers, save records, public HTTP endpoint or global broadcast.
UCLASS(Transient, NotBlueprintable)
class UBriefingLink final : public UActorComponent
{
    GENERATED_BODY()
public:
    UBriefingLink();
    UFUNCTION(Server, Reliable)
    void ServerRead(int32 Serial, int32 Range, bool Visible, const FString& Item, const FString& Route,
                    uint32 Track, const FString& TrackItem, bool Output);
    UFUNCTION(Client, Reliable)
    void ClientPart(int32 Serial, int32 Offset, int32 Size, int32 Raw, const TArray<uint8>& Data);
    TArray<uint8> Bytes;
    int32 Ticket=0,Cursor=0,RawSize=0;
    double Earliest=0;
    int32 Pending=0,Span=60;
    bool Open=false,Made=false;
    uint32 Follow=0;
    FString Selected,SelectedRoute,FollowItem;
    void FlushPart();
};

class AActor;
struct FBriefingState;

// Inventory delegates have no sender parameter. Each machine owns a separate
// receiver so that a recipe change can never re-label already queued events.
UCLASS(Transient)
class UBriefingTap final : public UObject
{
    GENERATED_BODY()
public:
    TWeakPtr<FBriefingState> Owner;
    uint32 DeviceId=0;
    TAtomic<UClass*> Route{nullptr};
    UFUNCTION()
    void RecipeChanged(UClass* Recipe);
    UFUNCTION()
    void Output(UClass* Item,int32 Amount,UObject* Source);
    UFUNCTION()
    void Input(UClass* Item,int32 Amount,UObject* Destination);
};
struct FBriefingState;

// One collector per play world. No actor or property is serialized into a save.
UCLASS(Transient)
class UBriefingSubsystem final : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;

private:
    UFUNCTION()
    void TrackBuilding(AActor* Building);
    UFUNCTION()
    void ForgetBuilding(AActor* Building);
    void BindInventories(AActor* Building);
    void RefreshReport();
    void HideReport();

    friend class UBriefingLink;
    void CollectReport(struct FBriefData& Data, bool ForGuest);
    void ServePeers();
    void RefreshRemote();
    TSharedPtr<FBriefingState> State;
};
