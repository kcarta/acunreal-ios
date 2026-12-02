using System;
using System.Buffers.Binary;
using System.Collections.Generic;
using System.IO;
using System.Text;

namespace ACE.Server.Entity.Maps
{
    public enum MapPlaceKind : uint
    {
        Portal = 1,
        Lifestone = 2,
    }

    public sealed class MapPlace
    {
        public MapPlaceKind Kind;
        public uint CellId;
        public float X, Y, Z;
        public string Name;
        public uint DestCellId;
        public float DestX, DestY, DestZ;
    }

    /// <summary>
    /// Wire format of the AC:Unreal map messages (Docs/MAPS.md). Parsers never throw: a malformed
    /// payload returns false. Writers align relative to the start of the payload they write.
    /// </summary>
    public static class MapProtocol
    {
        public const uint ProtocolVersion = 1;
        public const int MaxExploredPerMessage = 256;
        public const int MaxPlaces = 8000;

        /// <summary>Upper bound on bytes we read from one map GameAction (a pin save with a maximal String16L).</summary>
        public const int MaxPayloadBytes = 20 + 2 + ushort.MaxValue + 4;

        private static Encoding Windows1252
        {
            get
            {
                try { return Encoding.GetEncoding(1252); }
                catch (Exception)
                {
                    Encoding.RegisterProvider(CodePagesEncodingProvider.Instance);
                    return Encoding.GetEncoding(1252);
                }
            }
        }

        // ---------------------------------------------------------------- C2S

        /// <summary>0xAC01 MapHello: u32 protocolVersion.</summary>
        public static bool TryParseHello(ReadOnlySpan<byte> payload, out uint protocolVersion)
        {
            protocolVersion = 0;
            if (payload.Length < 4)
                return false;
            protocolVersion = BinaryPrimitives.ReadUInt32LittleEndian(payload);
            return protocolVersion >= 1;
        }

        /// <summary>0xAC02 MapExplored: u32 landblockId, u16 count (1..256), u16 cellIndex[count], Align4.</summary>
        public static bool TryParseExplored(ReadOnlySpan<byte> payload, out uint landblockId, out ushort[] cellIndexes)
        {
            landblockId = 0;
            cellIndexes = null;
            if (payload.Length < 6)
                return false;

            landblockId = BinaryPrimitives.ReadUInt32LittleEndian(payload);
            int count = BinaryPrimitives.ReadUInt16LittleEndian(payload.Slice(4));
            if (!CharacterMapData.IsValidLandblockId(landblockId) || count < 1 || count > MaxExploredPerMessage)
                return false;
            if (payload.Length < 6 + count * 2)
                return false;

            cellIndexes = new ushort[count];
            for (var i = 0; i < count; i++)
                cellIndexes[i] = BinaryPrimitives.ReadUInt16LittleEndian(payload.Slice(6 + i * 2));
            // trailing Align4 padding (or anything after it) is not checked
            return true;
        }

        /// <summary>0xAC04 MapPinSave: u32 pinId, u32 cellId, f32 x, y, z, String16L name.</summary>
        public static bool TryParsePinSave(ReadOnlySpan<byte> payload, out uint pinId, out uint cellId, out float x, out float y, out float z, out string name)
        {
            pinId = cellId = 0;
            x = y = z = 0;
            name = null;
            if (payload.Length < 22)
                return false;

            pinId = BinaryPrimitives.ReadUInt32LittleEndian(payload);
            cellId = BinaryPrimitives.ReadUInt32LittleEndian(payload.Slice(4));
            x = BinaryPrimitives.ReadSingleLittleEndian(payload.Slice(8));
            y = BinaryPrimitives.ReadSingleLittleEndian(payload.Slice(12));
            z = BinaryPrimitives.ReadSingleLittleEndian(payload.Slice(16));
            return TryReadString16L(payload, 20, out name, out _);
        }

        /// <summary>0xAC05 MapPinDelete: u32 pinId.</summary>
        public static bool TryParsePinDelete(ReadOnlySpan<byte> payload, out uint pinId)
        {
            pinId = 0;
            if (payload.Length < 4)
                return false;
            pinId = BinaryPrimitives.ReadUInt32LittleEndian(payload);
            return pinId != 0;
        }

        /// <summary>u16 length + Windows-1252 bytes; the pad (to a multiple of 4 including the length) may be missing at the very end.</summary>
        public static bool TryReadString16L(ReadOnlySpan<byte> payload, int offset, out string value, out int next)
        {
            value = null;
            next = offset;
            if (offset < 0 || payload.Length - offset < 2)
                return false;
            int length = BinaryPrimitives.ReadUInt16LittleEndian(payload.Slice(offset));
            if (payload.Length - offset - 2 < length)
                return false;
            value = length == 0 ? string.Empty : Windows1252.GetString(payload.Slice(offset + 2, length));
            next = Math.Min(payload.Length, offset + Align4(2 + length));
            return true;
        }

        // ---------------------------------------------------------------- S2C

        /// <summary>0xAC81 MapState payload.</summary>
        public static void WriteMapState(BinaryWriter writer, CharacterMapData data)
        {
            var start = writer.BaseStream.Position;

            writer.Write(ProtocolVersion);

            var landblocks = new List<KeyValuePair<uint, byte[]>>();
            foreach (var kvp in data.Explored)
            {
                if (TrimmedLength(kvp.Value) > 0)
                    landblocks.Add(kvp);
            }

            writer.Write((uint)landblocks.Count);
            foreach (var kvp in landblocks)
            {
                var length = Math.Min(TrimmedLength(kvp.Value), CharacterMapData.MaxBytesPerLandblock);
                writer.Write(kvp.Key);
                writer.Write((ushort)length);
                writer.Write(kvp.Value, 0, length);
                Pad(writer, start);
            }

            var pins = new List<MapPin>(data.Pins);
            writer.Write((uint)pins.Count);
            foreach (var pin in pins)
            {
                writer.Write(pin.Id);
                writer.Write(pin.CellId);
                writer.Write(pin.X);
                writer.Write(pin.Y);
                writer.Write(pin.Z);
                WriteString16L(writer, pin.Name);
            }
        }

        /// <summary>0xAC83 MapPlaces payload (at most <see cref="MaxPlaces"/> entries).</summary>
        public static void WriteMapPlaces(BinaryWriter writer, IReadOnlyList<MapPlace> places)
        {
            var count = Math.Min(places?.Count ?? 0, MaxPlaces);
            writer.Write((uint)count);
            for (var i = 0; i < count; i++)
            {
                var p = places[i];
                writer.Write((uint)p.Kind);
                writer.Write(p.CellId);
                writer.Write(p.X);
                writer.Write(p.Y);
                writer.Write(p.Z);
                WriteString16L(writer, p.Name);
                writer.Write(p.DestCellId);
                writer.Write(p.DestX);
                writer.Write(p.DestY);
                writer.Write(p.DestZ);
            }
        }

        /// <summary>Same layout as ACE's WriteString16L (u16 length, 1252 bytes, pad so 2+length is a multiple of 4).</summary>
        public static void WriteString16L(BinaryWriter writer, string value)
        {
            var bytes = Windows1252.GetBytes(value ?? string.Empty);
            var length = Math.Min(bytes.Length, ushort.MaxValue);
            writer.Write((ushort)length);
            writer.Write(bytes, 0, length);
            var pad = Align4(2 + length) - (2 + length);
            for (var i = 0; i < pad; i++)
                writer.Write((byte)0);
        }

        private static void Pad(BinaryWriter writer, long start)
        {
            while (((writer.BaseStream.Position - start) & 3) != 0)
                writer.Write((byte)0);
        }

        private static int Align4(int length) => (length + 3) & ~3;

        private static int TrimmedLength(byte[] bits)
        {
            if (bits == null)
                return 0;
            var length = bits.Length;
            while (length > 0 && bits[length - 1] == 0)
                length--;
            return length;
        }
    }
}
