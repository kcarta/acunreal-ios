using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace ACE.Server.Entity.Maps
{
    /// <summary>
    /// A named map pin a player placed (AC:Unreal map, Docs/MAPS.md).
    /// </summary>
    public sealed class MapPin
    {
        public uint Id;
        public uint CellId;
        public float X, Y, Z;
        public string Name;
    }

    public enum MapPinSaveResult
    {
        Created,
        Updated,
        UnknownPin,
        TooManyPins,
        Invalid,
    }

    /// <summary>
    /// Per-character map state for the AC:Unreal map: explored dungeon cells (one bitset per landblock)
    /// and the player's own pins. Not thread-safe: callers lock on the instance.
    /// </summary>
    public sealed class CharacterMapData
    {
        public const int MaxBytesPerLandblock = 512;          // 4096 cells: 0x0100 .. 0x10FF
        public const int MaxLandblocks = 2000;
        public const int MaxPins = 200;
        public const int MaxPinNameLength = 64;
        public const ushort FirstIndoorCell = 0x0100;
        public const ushort LastIndoorCell = 0xFFFE;
        public const float MaxCoordinate = 100000f;

        /// <summary>landblockId (0xXXYY0000) → bits; bit i (byte i/8, LSB first) = cell 0xXXYY0100 + i.</summary>
        private readonly SortedDictionary<uint, byte[]> explored = new SortedDictionary<uint, byte[]>();

        private readonly SortedDictionary<uint, MapPin> pins = new SortedDictionary<uint, MapPin>();

        public uint NextPinId { get; private set; } = 1;

        public int LandblockCount => explored.Count;

        public int PinCount => pins.Count;

        public IEnumerable<KeyValuePair<uint, byte[]>> Explored => explored;

        public IEnumerable<MapPin> Pins => pins.Values;

        public static bool IsValidLandblockId(uint landblockId) => (landblockId & 0xFFFF) == 0;

        /// <summary>
        /// ORs explored cells into the landblock's bitset. Out-of-range cell indexes are skipped;
        /// a new landblock beyond <see cref="MaxLandblocks"/> is ignored. Returns true when anything changed.
        /// </summary>
        public bool MergeExplored(uint landblockId, IEnumerable<ushort> cellIndexes)
        {
            if (!IsValidLandblockId(landblockId) || cellIndexes == null)
                return false;

            explored.TryGetValue(landblockId, out var bits);
            var changed = false;

            foreach (var cell in cellIndexes)
            {
                if (cell < FirstIndoorCell || cell > LastIndoorCell)
                    continue;

                var index = cell - FirstIndoorCell;
                var byteIndex = index >> 3;
                if (byteIndex >= MaxBytesPerLandblock)
                    continue;

                if (bits == null)
                {
                    if (explored.Count >= MaxLandblocks)
                        return changed;
                    bits = new byte[byteIndex + 1];
                    explored[landblockId] = bits;
                }
                else if (byteIndex >= bits.Length)
                {
                    Array.Resize(ref bits, byteIndex + 1);
                    explored[landblockId] = bits;
                }

                var mask = (byte)(1 << (index & 7));
                if ((bits[byteIndex] & mask) == 0)
                {
                    bits[byteIndex] |= mask;
                    changed = true;
                }
            }

            return changed;
        }

        /// <summary>ORs a whole bitset (e.g. from a stored file) into a landblock.</summary>
        public bool MergeExploredBits(uint landblockId, byte[] newBits)
        {
            if (!IsValidLandblockId(landblockId) || newBits == null)
                return false;

            var length = Math.Min(newBits.Length, MaxBytesPerLandblock);
            while (length > 0 && newBits[length - 1] == 0)
                length--;
            if (length == 0)
                return false;

            if (!explored.TryGetValue(landblockId, out var bits))
            {
                if (explored.Count >= MaxLandblocks)
                    return false;
                bits = new byte[length];
                explored[landblockId] = bits;
            }
            else if (bits.Length < length)
            {
                Array.Resize(ref bits, length);
                explored[landblockId] = bits;
            }

            var changed = false;
            for (var i = 0; i < length; i++)
            {
                var merged = (byte)(bits[i] | newBits[i]);
                if (merged != bits[i])
                {
                    bits[i] = merged;
                    changed = true;
                }
            }
            return changed;
        }

        public bool IsExplored(uint cellId)
        {
            var cell = cellId & 0xFFFF;
            if (cell < FirstIndoorCell || !explored.TryGetValue(cellId & 0xFFFF0000, out var bits))
                return false;
            var index = (int)(cell - FirstIndoorCell);
            return (index >> 3) < bits.Length && (bits[index >> 3] & (1 << (index & 7))) != 0;
        }

        /// <summary>Trimmed, control characters removed, at most <see cref="MaxPinNameLength"/> characters; null when nothing is left.</summary>
        public static string SanitizePinName(string name)
        {
            if (name == null)
                return null;

            var sb = new StringBuilder(Math.Min(name.Length, 256));
            foreach (var c in name)
                sb.Append(char.IsControl(c) ? ' ' : c);

            var clean = sb.ToString().Trim();
            if (clean.Length > MaxPinNameLength)
                clean = clean.Substring(0, MaxPinNameLength).TrimEnd();

            return clean.Length == 0 ? null : clean;
        }

        public static bool IsValidPinPosition(uint cellId, float x, float y, float z)
        {
            return cellId != 0
                && float.IsFinite(x) && float.IsFinite(y) && float.IsFinite(z)
                && Math.Abs(x) <= MaxCoordinate && Math.Abs(y) <= MaxCoordinate && Math.Abs(z) <= MaxCoordinate;
        }

        /// <summary>Creates (pinId 0) or replaces (pinId of an existing pin) a pin.</summary>
        public MapPinSaveResult SavePin(uint pinId, uint cellId, float x, float y, float z, string name, out MapPin pin)
        {
            pin = null;
            name = SanitizePinName(name);
            if (name == null || !IsValidPinPosition(cellId, x, y, z))
                return MapPinSaveResult.Invalid;

            if (pinId == 0)
            {
                if (pins.Count >= MaxPins || NextPinId == 0)
                    return MapPinSaveResult.TooManyPins;

                pin = new MapPin { Id = NextPinId++, CellId = cellId, X = x, Y = y, Z = z, Name = name };
                pins[pin.Id] = pin;
                return MapPinSaveResult.Created;
            }

            if (!pins.TryGetValue(pinId, out pin))
                return MapPinSaveResult.UnknownPin;

            pin.CellId = cellId;
            pin.X = x;
            pin.Y = y;
            pin.Z = z;
            pin.Name = name;
            return MapPinSaveResult.Updated;
        }

        public bool DeletePin(uint pinId) => pins.Remove(pinId);

        // ---------------------------------------------------------------- JSON storage

        private sealed class FileModel
        {
            [JsonPropertyName("version")] public int Version { get; set; } = 1;
            [JsonPropertyName("characterId")] public uint CharacterId { get; set; }
            [JsonPropertyName("nextPinId")] public uint NextPinId { get; set; }
            /// <summary>"XXYY0000" (hex) → base64 bitset.</summary>
            [JsonPropertyName("explored")] public Dictionary<string, string> Explored { get; set; }
            [JsonPropertyName("pins")] public List<FilePin> Pins { get; set; }
        }

        private sealed class FilePin
        {
            [JsonPropertyName("id")] public uint Id { get; set; }
            [JsonPropertyName("cellId")] public uint CellId { get; set; }
            [JsonPropertyName("x")] public float X { get; set; }
            [JsonPropertyName("y")] public float Y { get; set; }
            [JsonPropertyName("z")] public float Z { get; set; }
            [JsonPropertyName("name")] public string Name { get; set; }
        }

        private static readonly JsonSerializerOptions jsonOptions = new JsonSerializerOptions
        {
            WriteIndented = false,
            NumberHandling = JsonNumberHandling.AllowNamedFloatingPointLiterals,
        };

        public string ToJson(uint characterId)
        {
            var model = new FileModel
            {
                CharacterId = characterId,
                NextPinId = NextPinId,
                Explored = new Dictionary<string, string>(),
                Pins = pins.Values.Select(p => new FilePin { Id = p.Id, CellId = p.CellId, X = p.X, Y = p.Y, Z = p.Z, Name = p.Name }).ToList(),
            };

            foreach (var kvp in explored)
            {
                var length = kvp.Value.Length;
                while (length > 0 && kvp.Value[length - 1] == 0)
                    length--;
                if (length > 0)
                    model.Explored[kvp.Key.ToString("X8")] = Convert.ToBase64String(kvp.Value, 0, length);
            }

            return JsonSerializer.Serialize(model, jsonOptions);
        }

        /// <summary>Parses a stored file, dropping anything invalid. Throws only when the text is not JSON of the expected shape.</summary>
        public static CharacterMapData FromJson(string json)
        {
            var data = new CharacterMapData();
            var model = JsonSerializer.Deserialize<FileModel>(json, jsonOptions);
            if (model == null)
                return data;

            if (model.Explored != null)
            {
                foreach (var kvp in model.Explored)
                {
                    if (kvp.Key == null || kvp.Value == null)
                        continue;
                    var key = kvp.Key.StartsWith("0x", StringComparison.OrdinalIgnoreCase) ? kvp.Key.Substring(2) : kvp.Key;
                    if (!uint.TryParse(key, NumberStyles.HexNumber, CultureInfo.InvariantCulture, out var landblockId))
                        continue;
                    byte[] bits;
                    try { bits = Convert.FromBase64String(kvp.Value); }
                    catch (FormatException) { continue; }
                    data.MergeExploredBits(landblockId, bits);
                }
            }

            uint maxId = 0;
            if (model.Pins != null)
            {
                foreach (var p in model.Pins)
                {
                    if (p == null || p.Id == 0 || data.pins.ContainsKey(p.Id) || data.pins.Count >= MaxPins)
                        continue;
                    var name = SanitizePinName(p.Name);
                    if (name == null || !IsValidPinPosition(p.CellId, p.X, p.Y, p.Z))
                        continue;
                    data.pins[p.Id] = new MapPin { Id = p.Id, CellId = p.CellId, X = p.X, Y = p.Y, Z = p.Z, Name = name };
                    maxId = Math.Max(maxId, p.Id);
                }
            }

            // ids are never reused, even for deleted pins (nextPinId is stored)
            // (0 = ids exhausted: no new pins; practically unreachable)
            data.NextPinId = maxId == uint.MaxValue ? 0u : Math.Max(Math.Max(model.NextPinId, 1u), maxId + 1);
            return data;
        }
    }
}
