// Maps: rooms this character has explored, their own pins, and the server's outdoor places.
// Protocol and decisions: Docs/MAPS.md. The server copy is authoritative for pins; explored
// rooms are a union of the server's set and this device's cache, so a server without the
// feature still gets a working (per-device) map.
#include "ACESession.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/Base64.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace ACEMapProtocol
{
	constexpr uint32 Version = 1;
	constexpr uint32 Hello = 0xAC01, Explored = 0xAC02, PlacesRequest = 0xAC03, PinSave = 0xAC04, PinDelete = 0xAC05;
	constexpr uint32 State = 0xAC81, Places = 0xAC83;
	constexpr int32 MaxBytes = 512, MaxLandblocks = 2000, MaxPins = 200, MaxName = 64, MaxPlaces = 8000;
	constexpr uint32 LocalPinBase = 0x80000000u;

	bool IsIndoor(uint32 CellId) { return (CellId & 0xFFFFu) >= 0x100u && (CellId & 0xFFFFu) != 0xFFFFu; }
	FVector Global(const FACEPosition& P)
	{
		return FVector(((uint32(P.CellId) >> 24) & 0xFF) * 192.0 + P.Location.X, ((uint32(P.CellId) >> 16) & 0xFF) * 192.0 + P.Location.Y, P.Location.Z);
	}
	FString CleanName(const FString& Name) { return Name.TrimStartAndEnd().Left(MaxName); }
}

bool FACESession::IsMapCellExplored(uint32 CellId) const
{
	if (!ACEMapProtocol::IsIndoor(CellId)) return false;
	const uint32 Index = (CellId & 0xFFFFu) - 0x100u;
	if (const TArray<uint8>* Bits = MapExplored.Find(CellId & 0xFFFF0000u))
		return Bits->IsValidIndex(Index / 8) && ((*Bits)[Index / 8] >> (Index % 8)) & 1;
	if (const TSet<uint16>* Pending = MapPendingExplored.Find(CellId & 0xFFFF0000u))
		return Pending->Contains(uint16(CellId & 0xFFFFu));
	return false;
}

FString FACESession::MapCachePath() const
{
	// One file per server, account and character, so two characters never share fog.
	FString Key = FString::Printf(TEXT("%s_%d_%s_%08X"), *Creds.Host, Creds.Port, *Creds.Account, uint32(PlayerGuid));
	for (TCHAR& C : Key) if (!FChar::IsAlnum(C) && C != '_' && C != '-' && C != '.') C = '_';
	return FPaths::ProjectSavedDir() / TEXT("Maps") / (Key + TEXT(".json"));
}

void FACESession::LoadMapCache()
{
	FString Json; TSharedPtr<FJsonObject> Root;
	const FString Path = MapCachePath();
	if (IFileManager::Get().FileSize(*Path) > 4 * 1024 * 1024 || !FFileHelper::LoadFileToString(Json, *Path)
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root) return;
	if (const TSharedPtr<FJsonObject>* Explored; Root->TryGetObjectField(TEXT("explored"), Explored))
		for (const auto& Pair : (*Explored)->Values)
		{
			uint32 Landblock = 0; FString Encoded; TArray<uint8> Bits;
			if (!LexTryParseString(Landblock, *Pair.Key) || !Pair.Value->TryGetString(Encoded) || !FBase64::Decode(Encoded, Bits)) continue;
			if ((Landblock & 0xFFFFu) || Bits.Num() > ACEMapProtocol::MaxBytes || MapExplored.Num() >= ACEMapProtocol::MaxLandblocks) continue;
			MapExplored.Add(Landblock, MoveTemp(Bits));
		}
	if (const TArray<TSharedPtr<FJsonValue>>* Pins; Root->TryGetArrayField(TEXT("pins"), Pins))
		for (const auto& Value : *Pins)
		{
			const TSharedPtr<FJsonObject>* O = nullptr; if (!Value->TryGetObject(O)) continue;
			FACEMapPin Pin; double Id = 0, Cell = 0, X = 0, Y = 0, Z = 0;
			if (!(*O)->TryGetNumberField(TEXT("id"), Id) || !(*O)->TryGetNumberField(TEXT("cell"), Cell) || !(*O)->TryGetStringField(TEXT("name"), Pin.Name)) continue;
			(*O)->TryGetNumberField(TEXT("x"), X); (*O)->TryGetNumberField(TEXT("y"), Y); (*O)->TryGetNumberField(TEXT("z"), Z);
			Pin.Id = uint32(Id); Pin.Position.CellId = int32(uint32(Cell)); Pin.Position.Location = FVector(X, Y, Z); Pin.Name = ACEMapProtocol::CleanName(Pin.Name);
			if (Pin.Name.IsEmpty() || MapPins.Num() >= ACEMapProtocol::MaxPins) continue;
			if (Pin.Id >= ACEMapProtocol::LocalPinBase) MapNextLocalPin = FMath::Max(MapNextLocalPin, Pin.Id + 1);
			MapPins.Add(MoveTemp(Pin));
		}
	++MapRevision;
}

void FACESession::SaveMapCache() const
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>(), Explored = MakeShared<FJsonObject>();
	for (const auto& Pair : MapExplored) Explored->SetStringField(FString::Printf(TEXT("%u"), Pair.Key), FBase64::Encode(Pair.Value));
	Root->SetObjectField(TEXT("explored"), Explored);
	TArray<TSharedPtr<FJsonValue>> Pins;
	for (const FACEMapPin& Pin : MapPins)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetNumberField(TEXT("id"), Pin.Id); O->SetNumberField(TEXT("cell"), uint32(Pin.Position.CellId));
		O->SetNumberField(TEXT("x"), Pin.Position.Location.X); O->SetNumberField(TEXT("y"), Pin.Position.Location.Y); O->SetNumberField(TEXT("z"), Pin.Position.Location.Z);
		O->SetStringField(TEXT("name"), Pin.Name);
		Pins.Add(MakeShared<FJsonValueObject>(O));
	}
	Root->SetArrayField(TEXT("pins"), Pins);
	FString Json; FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Json));
	const FString Path = MapCachePath(), Temp = Path + TEXT(".tmp");
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	if (FFileHelper::SaveStringToFile(Json, *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) IFileManager::Get().Move(*Path, *Temp, true);
}

void FACESession::StartMapSession()
{
	MapExplored.Reset(); MapPendingExplored.Reset(); MapPins.Reset(); MapPlaces.Reset();
	MapDestination = FACEPosition(); MapDestinationName.Reset(); MapLastOutdoor = FACEPosition();
	MapLastCell = 0; MapNextLocalPin = ACEMapProtocol::LocalPinBase; bMapServer = false; bMapPlacesRequested = false; bMapCacheDirty = false;
	LoadMapCache();
	bMapStarted = true;
	FACEBinaryWriter W; W.WriteUInt32(ACEMapProtocol::Version);
	SendGameAction(ACEMapProtocol::Hello, W.GetData(), ACEQueue::WeenieQueue);
	++MapRevision;
}

void FACESession::TickMap()
{
	if (State != EACESessionState::InWorld) { if (bMapStarted && bMapCacheDirty) SaveMapCache(); bMapStarted = false; return; }
	if (!bMapStarted) StartMapSession();
	const double Now = FPlatformTime::Seconds();
	const uint32 Cell = uint32(PlayerPosition.CellId);
	if (Cell && !ACEMapProtocol::IsIndoor(Cell)) MapLastOutdoor = PlayerPosition;
	if (Cell != MapLastCell)
	{
		MapLastCell = Cell;
		if (ACEMapProtocol::IsIndoor(Cell) && !IsMapCellExplored(Cell))
		{
			const uint32 Index = (Cell & 0xFFFFu) - 0x100u, Landblock = Cell & 0xFFFF0000u;
			if (Index / 8 < uint32(ACEMapProtocol::MaxBytes) && (MapExplored.Contains(Landblock) || MapExplored.Num() < ACEMapProtocol::MaxLandblocks))
			{
				TArray<uint8>& Bits = MapExplored.FindOrAdd(Landblock);
				if (Bits.Num() <= int32(Index / 8)) Bits.SetNumZeroed(Index / 8 + 1);
				Bits[Index / 8] |= uint8(1u << (Index % 8));
				MapPendingExplored.FindOrAdd(Landblock).Add(uint16(Cell & 0xFFFFu));
				bMapCacheDirty = true; ++MapRevision;
				// The first room of a new place goes out quickly; later rooms batch.
				MapNextFlush = FMath::Min(MapNextFlush > 0 ? MapNextFlush : Now + 3.0, Now + 3.0);
			}
		}
	}
	if (MapDestination.IsValid())
	{
		const bool bSamePlace = ACEMapProtocol::IsIndoor(MapDestination.CellId) == ACEMapProtocol::IsIndoor(Cell)
			&& (!ACEMapProtocol::IsIndoor(Cell) || (uint32(MapDestination.CellId) & 0xFFFF0000u) == (Cell & 0xFFFF0000u));
		const FVector D = ACEMapProtocol::Global(MapDestination) - ACEMapProtocol::Global(PlayerPosition);
		if (bSamePlace && FVector2D(D.X, D.Y).Size() < 4.0)
		{
			EmitChatMessage(FString::Printf(TEXT("You have arrived%s%s."), MapDestinationName.IsEmpty() ? TEXT("") : TEXT(" at "), *MapDestinationName), TEXT(""), ACEChatMessageType::TransientInfo);
			ClearMapDestination();
		}
	}
	if (MapNextFlush > 0 && Now >= MapNextFlush) FlushMapExplored(false);
	if (bMapCacheDirty && Now >= MapNextCacheSave) { MapNextCacheSave = Now + 10.0; bMapCacheDirty = false; SaveMapCache(); }
}

void FACESession::FlushMapExplored(bool bForce)
{
	MapNextFlush = 0;
	if (!bMapServer && !bForce) { return; } // kept pending until the server answers MapHello
	for (auto& Pair : MapPendingExplored)
	{
		TArray<uint16> Cells = Pair.Value.Array(); Cells.Sort();
		for (int32 Start = 0; Start < Cells.Num(); Start += 256)
		{
			FACEBinaryWriter W; const int32 Count = FMath::Min(256, Cells.Num() - Start);
			W.WriteUInt32(Pair.Key); W.WriteUInt16(uint16(Count));
			for (int32 I = 0; I < Count; ++I) W.WriteUInt16(Cells[Start + I]);
			W.Align();
			SendGameAction(ACEMapProtocol::Explored, W.GetData(), ACEQueue::WeenieQueue);
		}
	}
	MapPendingExplored.Reset();
}

void FACESession::WriteMapPin(FACEBinaryWriter& W, const FACEMapPin& Pin) const
{
	W.WriteUInt32(Pin.Id >= ACEMapProtocol::LocalPinBase ? 0u : Pin.Id); W.WriteUInt32(uint32(Pin.Position.CellId));
	W.WriteFloat(float(Pin.Position.Location.X)); W.WriteFloat(float(Pin.Position.Location.Y)); W.WriteFloat(float(Pin.Position.Location.Z));
	W.WriteString16L(Pin.Name);
}

void FACESession::SaveMapPin(uint32 Id, const FACEPosition& Position, const FString& Name)
{
	FACEMapPin Pin; Pin.Id = Id; Pin.Position = Position; Pin.Name = ACEMapProtocol::CleanName(Name);
	if (Pin.Name.IsEmpty() || !Position.IsValid()) return;
	FACEMapPin* Existing = Id ? MapPins.FindByPredicate([Id](const FACEMapPin& P) { return P.Id == Id; }) : nullptr;
	if (!Existing && MapPins.Num() >= ACEMapProtocol::MaxPins) return;
	if (bMapServer)
	{
		FACEBinaryWriter W; WriteMapPin(W, Pin);
		SendGameAction(ACEMapProtocol::PinSave, W.GetData(), ACEQueue::WeenieQueue);
	}
	// Show it at once; the server's MapState replaces the list with its own ids.
	if (Existing) *Existing = Pin;
	else { Pin.Id = MapNextLocalPin++; MapPins.Add(Pin); }
	bMapCacheDirty = true; MapNextCacheSave = 0; ++MapRevision;
}

void FACESession::DeleteMapPin(uint32 Id)
{
	if (bMapServer && Id < ACEMapProtocol::LocalPinBase) SendGameActionU32(ACEMapProtocol::PinDelete, Id);
	MapPins.RemoveAll([Id](const FACEMapPin& P) { return P.Id == Id; });
	bMapCacheDirty = true; MapNextCacheSave = 0; ++MapRevision;
}

const TArray<FACEMapPlace>& FACESession::GetMapPlaces()
{
	if (!bMapPlacesRequested && bMapServer && State == EACESessionState::InWorld)
	{
		bMapPlacesRequested = true;
		SendGameAction(ACEMapProtocol::PlacesRequest, TArray<uint8>(), ACEQueue::WeenieQueue);
	}
	return MapPlaces;
}

void FACESession::DebugMarkMapCellExplored(uint32 CellId)
{
	if (!ACEMapProtocol::IsIndoor(CellId)) return;
	const uint32 Index = (CellId & 0xFFFFu) - 0x100u;
	if (Index / 8 >= uint32(ACEMapProtocol::MaxBytes)) return;
	TArray<uint8>& Bits = MapExplored.FindOrAdd(CellId & 0xFFFF0000u);
	if (Bits.Num() <= int32(Index / 8)) Bits.SetNumZeroed(Index / 8 + 1);
	Bits[Index / 8] |= uint8(1u << (Index % 8)); ++MapRevision;
}

void FACESession::SetMapDestination(const FACEPosition& Position, const FString& Name)
{
	MapDestination = Position; MapDestinationName = Name.Left(ACEMapProtocol::MaxName); ++MapRevision;
}

void FACESession::ClearMapDestination()
{
	MapDestination = FACEPosition(); MapDestinationName.Reset(); ++MapRevision;
}

bool FACESession::GetMapDestination(FACEPosition& OutPosition, FString& OutName) const
{
	if (!MapDestination.IsValid()) return false;
	OutPosition = MapDestination; OutName = MapDestinationName; return true;
}

void FACESession::HandleMapState(FACEBinaryReader& Reader)
{
	if (!Reader.CanRead(8) || Reader.ReadUInt32() != ACEMapProtocol::Version) return;
	const bool bFirst = !bMapServer;
	bMapServer = true;
	const uint32 Landblocks = Reader.ReadUInt32();
	if (Landblocks > uint32(ACEMapProtocol::MaxLandblocks)) return;
	TMap<uint32, TArray<uint8>> Server;
	for (uint32 L = 0; L < Landblocks; ++L)
	{
		if (!Reader.CanRead(6)) return;
		const uint32 Landblock = Reader.ReadUInt32(); const uint16 Count = Reader.ReadUInt16();
		if (Count > ACEMapProtocol::MaxBytes || !Reader.CanRead(Count)) return;
		TArray<uint8> Bits = Reader.ReadBytes(Count); Reader.Align();
		if (!(Landblock & 0xFFFFu)) Server.Add(Landblock, MoveTemp(Bits));
	}
	if (!Reader.CanRead(4)) return;
	const uint32 PinCount = Reader.ReadUInt32();
	if (PinCount > uint32(ACEMapProtocol::MaxPins)) return;
	TArray<FACEMapPin> Pins;
	for (uint32 I = 0; I < PinCount; ++I)
	{
		if (!Reader.CanRead(20)) return;
		FACEMapPin Pin; Pin.Id = Reader.ReadUInt32(); Pin.Position.CellId = int32(Reader.ReadUInt32());
		const float X = Reader.ReadFloat(), Y = Reader.ReadFloat(), Z = Reader.ReadFloat();
		Pin.Position.Location = FVector(X, Y, Z); Pin.Name = ACEMapProtocol::CleanName(Reader.ReadString16L());
		if (Pin.Id && Pin.Id < ACEMapProtocol::LocalPinBase && !Pin.Name.IsEmpty()) Pins.Add(MoveTemp(Pin));
	}
	// Explored rooms: union. Anything this device knows that the server lacks is sent up.
	for (const auto& Pair : MapExplored)
	{
		const TArray<uint8>* Theirs = Server.Find(Pair.Key);
		for (int32 Byte = 0; Byte < Pair.Value.Num(); ++Byte)
			for (int32 Bit = 0; Bit < 8; ++Bit)
				if ((Pair.Value[Byte] >> Bit) & 1 && !(Theirs && Theirs->IsValidIndex(Byte) && ((*Theirs)[Byte] >> Bit) & 1))
					MapPendingExplored.FindOrAdd(Pair.Key).Add(uint16(0x100 + Byte * 8 + Bit));
	}
	for (auto& Pair : Server)
	{
		TArray<uint8>& Mine = MapExplored.FindOrAdd(Pair.Key);
		if (Mine.Num() < Pair.Value.Num()) Mine.SetNumZeroed(Pair.Value.Num());
		for (int32 Byte = 0; Byte < Pair.Value.Num(); ++Byte) Mine[Byte] |= Pair.Value[Byte];
	}
	// Pins: the server's list wins. Pins made while offline are uploaded once.
	TArray<FACEMapPin> LocalOnly;
	if (bFirst) for (const FACEMapPin& Pin : MapPins) if (Pin.Id >= ACEMapProtocol::LocalPinBase) LocalOnly.Add(Pin);
	MapPins = MoveTemp(Pins);
	for (const FACEMapPin& Pin : LocalOnly)
	{
		FACEBinaryWriter W; WriteMapPin(W, Pin);
		SendGameAction(ACEMapProtocol::PinSave, W.GetData(), ACEQueue::WeenieQueue);
	}
	if (!MapPendingExplored.IsEmpty()) FlushMapExplored(true);
	bMapCacheDirty = true; ++MapRevision;
}

void FACESession::HandleMapPlaces(FACEBinaryReader& Reader)
{
	if (!Reader.CanRead(4)) return;
	const uint32 Count = Reader.ReadUInt32();
	if (Count > uint32(ACEMapProtocol::MaxPlaces)) return;
	TArray<FACEMapPlace> Places; Places.Reserve(Count);
	for (uint32 I = 0; I < Count; ++I)
	{
		if (!Reader.CanRead(20)) break;
		FACEMapPlace Place; Place.Kind = Reader.ReadUInt32(); Place.Position.CellId = int32(Reader.ReadUInt32());
		{ const float X = Reader.ReadFloat(), Y = Reader.ReadFloat(), Z = Reader.ReadFloat(); Place.Position.Location = FVector(X, Y, Z); }
		Place.Name = Reader.ReadString16L().Left(128);
		if (!Reader.CanRead(16)) break;
		Place.Destination.CellId = int32(Reader.ReadUInt32());
		{ const float X = Reader.ReadFloat(), Y = Reader.ReadFloat(), Z = Reader.ReadFloat(); Place.Destination.Location = FVector(X, Y, Z); }
		if ((Place.Kind == 1 || Place.Kind == 2) && Place.Position.IsValid()) Places.Add(MoveTemp(Place));
	}
	MapPlaces = MoveTemp(Places); ++MapRevision;
}
