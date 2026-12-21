// level.* commands (read-only): the actors of the open level with their labels, tags, folders and transforms; one
// actor's components and instances; and the ground under a list of points. Added for the world generator's audit
// (2026-10-30, procedural world audit): the server had no way to see the level, only Blueprints and widgets.
#include "CommandHelpers.h"
#include "Core/AgentCommandRegistry.h"

#include "Editor.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "CollisionQueryParams.h"

namespace
{
	UWorld* LevelWorld()
	{
		if (!GEditor)
		{
			return nullptr;
		}
		// The level being edited, or the one playing in the editor when there is one.
		if (GEditor->PlayWorld != nullptr)
		{
			return GEditor->PlayWorld;
		}
		return GEditor->GetEditorWorldContext().World();
	}

	TSharedRef<FJsonObject> TransformJson(const FTransform& Transform)
	{
		TSharedRef<FJsonObject> Json = AgentJson::Obj();
		const FVector L = Transform.GetLocation();
		const FRotator R = Transform.Rotator();
		const FVector S = Transform.GetScale3D();
		AgentJson::SetStringArray(*Json, TEXT("location"), { FString::SanitizeFloat(L.X), FString::SanitizeFloat(L.Y), FString::SanitizeFloat(L.Z) });
		AgentJson::SetStringArray(*Json, TEXT("rotation"), { FString::SanitizeFloat(R.Pitch), FString::SanitizeFloat(R.Yaw), FString::SanitizeFloat(R.Roll) });
		AgentJson::SetStringArray(*Json, TEXT("scale"), { FString::SanitizeFloat(S.X), FString::SanitizeFloat(S.Y), FString::SanitizeFloat(S.Z) });
		return Json;
	}

	TArray<FString> TagsOf(const AActor& Actor)
	{
		TArray<FString> Out;
		for (const FName& Tag : Actor.Tags)
		{
			Out.Add(Tag.ToString());
		}
		return Out;
	}

	AActor* FindActor(UWorld* World, const FString& Spec)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->GetActorLabel().Equals(Spec, ESearchCase::IgnoreCase) || It->GetName().Equals(Spec, ESearchCase::IgnoreCase) || It->GetPathName() == Spec)
			{
				return *It;
			}
		}
		return nullptr;
	}

	/** level.actors: filters class (substring of the class name), label (substring), tag (exact), folder (prefix) and
	 *  box [minX, minY, maxX, maxY] in cm; limit (default 200) and offset page the result. */
	FAgentResult Cmd_LevelActors(const FJsonObject& Params, FAgentContext& Context)
	{
		UWorld* World = LevelWorld();
		if (World == nullptr)
		{
			return FAgentResult::Error(AgentErrors::Internal, TEXT("No level is open."));
		}
		const FString ClassFilter = AgentJson::GetString(Params, TEXT("class"));
		const FString LabelFilter = AgentJson::GetString(Params, TEXT("label"));
		const FString TagFilter = AgentJson::GetString(Params, TEXT("tag"));
		const FString FolderFilter = AgentJson::GetString(Params, TEXT("folder"));
		const TArray<TSharedPtr<FJsonValue>>* Box = AgentJson::GetArray(Params, TEXT("box"));
		const int32 Limit = FMath::Clamp(AgentJson::GetInt(Params, TEXT("limit"), 200), 1, 5000);
		const int32 Offset = FMath::Max(0, AgentJson::GetInt(Params, TEXT("offset"), 0));
		const bool bTransforms = AgentJson::GetBool(Params, TEXT("transforms"), true);
		TArray<TSharedPtr<FJsonObject>> Rows;
		int32 Matched = 0;
		TMap<FString, int32> ByClass;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Actor = *It;
			if (Actor == nullptr || Actor->IsPendingKillPending())
			{
				continue;
			}
			const FString ClassName = Actor->GetClass()->GetName();
			if (!ClassFilter.IsEmpty() && !ClassName.Contains(ClassFilter))
			{
				continue;
			}
			const FString Label = Actor->GetActorLabel();
			if (!LabelFilter.IsEmpty() && !Label.Contains(LabelFilter))
			{
				continue;
			}
			if (!TagFilter.IsEmpty() && !Actor->Tags.Contains(FName(*TagFilter)))
			{
				continue;
			}
			const FString Folder = Actor->GetFolderPath().ToString();
			if (!FolderFilter.IsEmpty() && !Folder.StartsWith(FolderFilter))
			{
				continue;
			}
			const FVector Location = Actor->GetActorLocation();
			if (Box != nullptr && Box->Num() >= 4)
			{
				const double MinX = (*Box)[0]->AsNumber();
				const double MinY = (*Box)[1]->AsNumber();
				const double MaxX = (*Box)[2]->AsNumber();
				const double MaxY = (*Box)[3]->AsNumber();
				if (Location.X < MinX || Location.X > MaxX || Location.Y < MinY || Location.Y > MaxY)
				{
					continue;
				}
			}
			++Matched;
			ByClass.FindOrAdd(ClassName)++;
			if (Matched <= Offset || Rows.Num() >= Limit)
			{
				continue;
			}
			TSharedRef<FJsonObject> Row = AgentJson::Obj();
			Row->SetStringField(TEXT("label"), Label);
			Row->SetStringField(TEXT("name"), Actor->GetName());
			Row->SetStringField(TEXT("class"), ClassName);
			if (!Folder.IsEmpty())
			{
				Row->SetStringField(TEXT("folder"), Folder);
			}
			AgentJson::SetStringArray(*Row, TEXT("tags"), TagsOf(*Actor));
			if (bTransforms)
			{
				Row->SetObjectField(TEXT("transform"), TransformJson(Actor->GetActorTransform()));
			}
			Rows.Add(Row);
		}
		TSharedRef<FJsonObject> Json = AgentJson::Obj();
		Json->SetStringField(TEXT("level"), World->GetMapName());
		Json->SetNumberField(TEXT("matched"), Matched);
		Json->SetNumberField(TEXT("offset"), Offset);
		Json->SetNumberField(TEXT("returned"), Rows.Num());
		TSharedRef<FJsonObject> Classes = AgentJson::Obj();
		for (const TPair<FString, int32>& Pair : ByClass)
		{
			Classes->SetNumberField(Pair.Key, Pair.Value);
		}
		Json->SetObjectField(TEXT("byClass"), Classes);
		AgentJson::SetObjectArray(*Json, TEXT("actors"), Rows);
		return FAgentResult::Ok(Json);
	}

	/** level.inspect_actor: one actor by label or name: its components (class, attach parent, mobility, mesh and
	 *  materials, instance count for instanced meshes) and tags. */
	FAgentResult Cmd_LevelInspectActor(const FJsonObject& Params, FAgentContext& Context)
	{
		UWorld* World = LevelWorld();
		if (World == nullptr)
		{
			return FAgentResult::Error(AgentErrors::Internal, TEXT("No level is open."));
		}
		FString Spec;
		FAgentResult Error;
		if (!AgentCmd::RequireString(Params, TEXT("actor"), Spec, Error))
		{
			return Error;
		}
		AActor* Actor = FindActor(World, Spec);
		if (Actor == nullptr)
		{
			return FAgentResult::NotFound(FString::Printf(TEXT("No actor labelled or named '%s' in %s."), *Spec, *World->GetMapName()));
		}
		TSharedRef<FJsonObject> Json = AgentJson::Obj();
		Json->SetStringField(TEXT("label"), Actor->GetActorLabel());
		Json->SetStringField(TEXT("name"), Actor->GetName());
		Json->SetStringField(TEXT("class"), Actor->GetClass()->GetPathName());
		Json->SetStringField(TEXT("folder"), Actor->GetFolderPath().ToString());
		AgentJson::SetStringArray(*Json, TEXT("tags"), TagsOf(*Actor));
		Json->SetObjectField(TEXT("transform"), TransformJson(Actor->GetActorTransform()));
		Json->SetStringField(TEXT("attachedTo"), Actor->GetAttachParentActor() ? Actor->GetAttachParentActor()->GetActorLabel() : FString());
		TArray<AActor*> Children;
		Actor->GetAttachedActors(Children);
		Json->SetNumberField(TEXT("attachedActors"), Children.Num());
		TArray<TSharedPtr<FJsonObject>> Components;
		int32 Instances = 0;
		for (UActorComponent* Component : Actor->GetComponents())
		{
			if (Component == nullptr)
			{
				continue;
			}
			TSharedRef<FJsonObject> Row = AgentJson::Obj();
			Row->SetStringField(TEXT("name"), Component->GetName());
			Row->SetStringField(TEXT("class"), Component->GetClass()->GetName());
			if (const USceneComponent* Scene = Cast<USceneComponent>(Component))
			{
				Row->SetStringField(TEXT("parent"), Scene->GetAttachParent() ? Scene->GetAttachParent()->GetName() : FString());
				Row->SetStringField(TEXT("mobility"), Scene->Mobility == EComponentMobility::Static ? TEXT("Static") : Scene->Mobility == EComponentMobility::Stationary ? TEXT("Stationary") : TEXT("Movable"));
			}
			if (const UStaticMeshComponent* MeshComponent = Cast<UStaticMeshComponent>(Component))
			{
				Row->SetStringField(TEXT("mesh"), MeshComponent->GetStaticMesh() ? MeshComponent->GetStaticMesh()->GetPathName() : FString());
				TArray<FString> Materials;
				for (int32 Slot = 0; Slot < MeshComponent->GetNumMaterials(); ++Slot)
				{
					Materials.Add(MeshComponent->GetMaterial(Slot) ? MeshComponent->GetMaterial(Slot)->GetPathName() : FString());
				}
				AgentJson::SetStringArray(*Row, TEXT("materials"), Materials);
			}
			if (const UInstancedStaticMeshComponent* Instanced = Cast<UInstancedStaticMeshComponent>(Component))
			{
				Row->SetNumberField(TEXT("instances"), Instanced->GetInstanceCount());
				Instances += Instanced->GetInstanceCount();
			}
			Components.Add(Row);
		}
		Json->SetNumberField(TEXT("instances"), Instances);
		AgentJson::SetObjectArray(*Json, TEXT("components"), Components);
		return FAgentResult::Ok(Json);
	}

	/** level.ground: for each [x, y] (cm), a trace straight down: the ground's height, its normal and what was hit. */
	FAgentResult Cmd_LevelGround(const FJsonObject& Params, FAgentContext& Context)
	{
		UWorld* World = LevelWorld();
		if (World == nullptr)
		{
			return FAgentResult::Error(AgentErrors::Internal, TEXT("No level is open."));
		}
		const TArray<TSharedPtr<FJsonValue>>* Points = AgentJson::GetArray(Params, TEXT("points"));
		if (Points == nullptr || Points->Num() == 0)
		{
			return FAgentResult::BadRequest(TEXT("Give points: [[x, y], ...] in cm."));
		}
		const double Top = AgentJson::GetNumber(Params, TEXT("top"), 100000.0);
		const double Bottom = AgentJson::GetNumber(Params, TEXT("bottom"), -100000.0);
		TArray<TSharedPtr<FJsonObject>> Rows;
		for (const TSharedPtr<FJsonValue>& Value : *Points)
		{
			const TArray<TSharedPtr<FJsonValue>>* Pair = nullptr;
			if (!Value.IsValid() || !Value->TryGetArray(Pair) || Pair == nullptr || Pair->Num() < 2)
			{
				continue;
			}
			const double X = (*Pair)[0]->AsNumber();
			const double Y = (*Pair)[1]->AsNumber();
			FHitResult Hit;
			FCollisionQueryParams Query(SCENE_QUERY_STAT(ClaudeLevelGround), /*bTraceComplex*/ true);
			const bool bHit = World->LineTraceSingleByChannel(Hit, FVector(X, Y, Top), FVector(X, Y, Bottom), ECC_WorldStatic, Query);
			TSharedRef<FJsonObject> Row = AgentJson::Obj();
			Row->SetNumberField(TEXT("x"), X);
			Row->SetNumberField(TEXT("y"), Y);
			Row->SetBoolField(TEXT("hit"), bHit);
			if (bHit)
			{
				Row->SetNumberField(TEXT("z"), Hit.ImpactPoint.Z);
				Row->SetNumberField(TEXT("slopeDeg"), FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Hit.ImpactNormal.Z, -1.0, 1.0))));
				Row->SetStringField(TEXT("actor"), Hit.GetActor() ? Hit.GetActor()->GetActorLabel() : FString());
				Row->SetStringField(TEXT("component"), Hit.GetComponent() ? Hit.GetComponent()->GetClass()->GetName() : FString());
			}
			Rows.Add(Row);
		}
		TSharedRef<FJsonObject> Json = AgentJson::Obj();
		Json->SetStringField(TEXT("level"), World->GetMapName());
		AgentJson::SetObjectArray(*Json, TEXT("points"), Rows);
		return FAgentResult::Ok(Json);
	}
}

void RegisterLevelCommands(FAgentCommandRegistry& Registry)
{
	Registry.Register(TEXT("level.actors"), TEXT("List the open level's actors with label, class, folder, tags and transform; filters class, label, tag, folder, box; paged."), false, &Cmd_LevelActors);
	Registry.Register(TEXT("level.inspect_actor"), TEXT("One actor of the open level by label or name: components, attachments, meshes, materials, instance counts."), false, &Cmd_LevelInspectActor);
	Registry.Register(TEXT("level.ground"), TEXT("The ground under points of the open level: height, slope and what was hit, by a trace down."), false, &Cmd_LevelGround);
}
