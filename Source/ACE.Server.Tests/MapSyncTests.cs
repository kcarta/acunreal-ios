using System;
using System.Buffers.Binary;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;

using ACE.Server.Entity.Maps;
using ACE.Server.Network.GameAction;
using ACE.Server.Network.GameEvent;
using Microsoft.VisualStudio.TestTools.UnitTesting;

namespace ACE.Server.Tests
{
    [TestClass]
    public class MapSyncTests
    {
        [ClassInitialize]
        public static void Init(TestContext _) => Encoding.RegisterProvider(CodePagesEncodingProvider.Instance);

        private static byte[] ExploredPayload(uint landblockId, params ushort[] cells)
        {
            using var ms = new MemoryStream();
            using var w = new BinaryWriter(ms);
            w.Write(landblockId);
            w.Write((ushort)cells.Length);
            foreach (var c in cells) w.Write(c);
            while (ms.Length % 4 != 0) w.Write((byte)0);
            return ms.ToArray();
        }

        private static byte[] PinSavePayload(uint pinId, uint cellId, float x, float y, float z, string name)
        {
            using var ms = new MemoryStream();
            using var w = new BinaryWriter(ms);
            w.Write(pinId); w.Write(cellId); w.Write(x); w.Write(y); w.Write(z);
            MapProtocol.WriteString16L(w, name);
            return ms.ToArray();
        }

        [TestMethod]
        public void OpcodesMatchSpecAndHaveHandlers()
        {
            Assert.AreEqual(0xAC01, (int)GameActionType.MapHello);
            Assert.AreEqual(0xAC02, (int)GameActionType.MapExplored);
            Assert.AreEqual(0xAC03, (int)GameActionType.MapPlacesRequest);
            Assert.AreEqual(0xAC04, (int)GameActionType.MapPinSave);
            Assert.AreEqual(0xAC05, (int)GameActionType.MapPinDelete);
            Assert.AreEqual(0xAC81, (int)GameEventType.MapState);
            Assert.AreEqual(0xAC83, (int)GameEventType.MapPlaces);

            var handled = typeof(GameActionAttribute).Assembly.GetTypes()
                .SelectMany(t => t.GetMethods())
                .SelectMany(m => m.GetCustomAttributes<GameActionAttribute>())
                .Select(a => a.Opcode)
                .ToHashSet();
            foreach (var op in new[] { GameActionType.MapHello, GameActionType.MapExplored, GameActionType.MapPlacesRequest, GameActionType.MapPinSave, GameActionType.MapPinDelete })
                Assert.IsTrue(handled.Contains(op), op.ToString());
        }

        [TestMethod]
        public void ExploredPayloadParsesAndRejectsMalformed()
        {
            Assert.IsTrue(MapProtocol.TryParseExplored(ExploredPayload(0x01D90000, 0x0100, 0x0123), out var lb, out var cells));
            Assert.AreEqual(0x01D90000u, lb);
            CollectionAssert.AreEqual(new ushort[] { 0x0100, 0x0123 }, cells);

            // without the trailing Align4 is still fine
            var p = ExploredPayload(0x01D90000, 0x0100);
            Assert.IsTrue(MapProtocol.TryParseExplored(p.AsSpan(0, 8), out _, out _));

            Assert.IsFalse(MapProtocol.TryParseExplored(ExploredPayload(0x01D90000), out _, out _), "count 0");
            Assert.IsFalse(MapProtocol.TryParseExplored(ExploredPayload(0x01D90000, Enumerable.Repeat((ushort)0x0100, 257).ToArray()), out _, out _), "count 257");
            Assert.IsTrue(MapProtocol.TryParseExplored(ExploredPayload(0x01D90000, Enumerable.Repeat((ushort)0x0100, 256).ToArray()), out _, out _), "count 256");
            Assert.IsFalse(MapProtocol.TryParseExplored(ExploredPayload(0x01D90123, 0x0100), out _, out _), "landblock with a cell");
            Assert.IsFalse(MapProtocol.TryParseExplored(ExploredPayload(0x01D90000, 0x0100, 0x0101).AsSpan(0, 9), out _, out _), "truncated");
            Assert.IsFalse(MapProtocol.TryParseExplored(Array.Empty<byte>(), out _, out _));
            Assert.IsFalse(MapProtocol.TryParseExplored(new byte[] { 1, 2, 3 }, out _, out _));
        }

        [TestMethod]
        public void ExploredBitsMergeLsbFirstAndStayInLimits()
        {
            var data = new CharacterMapData();
            Assert.IsTrue(data.MergeExplored(0x01D90000, new ushort[] { 0x0100, 0x0109, 0x10FF, 0x1100, 0x00FF, 0xFFFF }));
            var bits = data.Explored.Single().Value;
            Assert.AreEqual(512, bits.Length);
            Assert.AreEqual(0x01, bits[0]);
            Assert.AreEqual(0x02, bits[1]);
            Assert.AreEqual(0x80, bits[511]);
            Assert.IsTrue(data.IsExplored(0x01D90100));
            Assert.IsTrue(data.IsExplored(0x01D90109));
            Assert.IsFalse(data.IsExplored(0x01D90101));
            Assert.IsFalse(data.IsExplored(0x01D91100));

            Assert.IsFalse(data.MergeExplored(0x01D90000, new ushort[] { 0x0100 }), "already set");
            Assert.IsFalse(data.MergeExplored(0x01D90000, new ushort[] { 0x1100, 0x0050 }), "only out-of-range cells");

            for (uint i = 0; data.LandblockCount < CharacterMapData.MaxLandblocks; i++)
                data.MergeExplored((0x0100u + i) << 16, new ushort[] { 0x0100 });
            Assert.IsFalse(data.MergeExplored(0xFE000000, new ushort[] { 0x0100 }), "landblock limit");
            Assert.AreEqual(CharacterMapData.MaxLandblocks, data.LandblockCount);
            Assert.IsTrue(data.MergeExplored(0x01D90000, new ushort[] { 0x0101 }), "existing landblock still merges");
        }

        [TestMethod]
        public void PinsGetStableServerIdsAndValidatedNames()
        {
            var data = new CharacterMapData();
            Assert.AreEqual(MapPinSaveResult.Created, data.SavePin(0, 0xA9B40017, 1, 2, 3, "  Home  ", out var a));
            Assert.AreEqual(MapPinSaveResult.Created, data.SavePin(0, 0xA9B40017, 1, 2, 3, "Shop", out var b));
            Assert.AreEqual(1u, a.Id);
            Assert.AreEqual(2u, b.Id);
            Assert.AreEqual("Home", a.Name);

            Assert.AreEqual(MapPinSaveResult.Updated, data.SavePin(1, 0x01D90105, 4, 5, 6, "Home 2", out var a2));
            Assert.AreEqual(1u, a2.Id);
            Assert.AreEqual(0x01D90105u, data.Pins.First().CellId);
            Assert.AreEqual(MapPinSaveResult.UnknownPin, data.SavePin(99, 0x01D90105, 4, 5, 6, "x", out _));
            Assert.AreEqual(MapPinSaveResult.Invalid, data.SavePin(0, 0x01D90105, 4, 5, 6, "   ", out _));
            Assert.AreEqual(MapPinSaveResult.Invalid, data.SavePin(0, 0x01D90105, float.NaN, 5, 6, "nan", out _));
            Assert.AreEqual(MapPinSaveResult.Invalid, data.SavePin(0, 0, 4, 5, 6, "no cell", out _));
            Assert.AreEqual(MapPinSaveResult.Created, data.SavePin(0, 0x01D90105, 4, 5, 6, new string('n', 100), out var longName));
            Assert.AreEqual(64, longName.Name.Length);

            Assert.IsTrue(data.DeletePin(2));
            Assert.IsFalse(data.DeletePin(2));
            Assert.AreEqual(MapPinSaveResult.Created, data.SavePin(0, 0xA9B40017, 1, 2, 3, "next", out var c));
            Assert.AreEqual(4u, c.Id, "ids are not reused");

            while (data.PinCount < CharacterMapData.MaxPins)
                Assert.AreEqual(MapPinSaveResult.Created, data.SavePin(0, 0xA9B40017, 1, 2, 3, "p", out _));
            Assert.AreEqual(MapPinSaveResult.TooManyPins, data.SavePin(0, 0xA9B40017, 1, 2, 3, "one too many", out _));
        }

        [TestMethod]
        public void PinSaveAndDeletePayloadsParse()
        {
            Assert.IsTrue(MapProtocol.TryParsePinSave(PinSavePayload(7, 0xA9B40017, 1.5f, -2, 3, "Café"), out var id, out var cell, out var x, out var y, out var z, out var name));
            Assert.AreEqual(7u, id);
            Assert.AreEqual(0xA9B40017u, cell);
            Assert.AreEqual(1.5f, x);
            Assert.AreEqual(-2f, y);
            Assert.AreEqual(3f, z);
            Assert.AreEqual("Café", name);

            var full = PinSavePayload(0, 0xA9B40017, 1, 2, 3, "Name");
            Assert.IsFalse(MapProtocol.TryParsePinSave(full.AsSpan(0, 23), out _, out _, out _, out _, out _, out _), "string cut short");
            Assert.IsFalse(MapProtocol.TryParsePinSave(full.AsSpan(0, 20), out _, out _, out _, out _, out _, out _), "no string");
            Assert.IsTrue(MapProtocol.TryParsePinSave(full.AsSpan(0, 26), out _, out _, out _, out _, out _, out _), "pad may be missing");

            Assert.IsTrue(MapProtocol.TryParsePinDelete(new byte[] { 5, 0, 0, 0 }, out var del));
            Assert.AreEqual(5u, del);
            Assert.IsFalse(MapProtocol.TryParsePinDelete(new byte[] { 0, 0, 0, 0 }, out _));
            Assert.IsFalse(MapProtocol.TryParsePinDelete(new byte[] { 5, 0 }, out _));

            Assert.IsTrue(MapProtocol.TryParseHello(new byte[] { 1, 0, 0, 0 }, out var v));
            Assert.AreEqual(1u, v);
            Assert.IsFalse(MapProtocol.TryParseHello(new byte[] { 0, 0, 0, 0 }, out _));
            Assert.IsFalse(MapProtocol.TryParseHello(new byte[] { 1 }, out _));
        }

        /// <summary>Reads MapState exactly as Docs/MAPS.md describes it.</summary>
        private static (Dictionary<uint, byte[]> lbs, List<(uint id, uint cell, float x, float y, float z, string name)> pins) ReadMapState(byte[] payload)
        {
            var buf = payload;
            var o = 0;
            uint U32() { var v = BinaryPrimitives.ReadUInt32LittleEndian(buf.AsSpan(o)); o += 4; return v; }
            float F32() { var v = BinaryPrimitives.ReadSingleLittleEndian(buf.AsSpan(o)); o += 4; return v; }
            var span = buf.AsSpan();

            Assert.AreEqual(1u, U32());
            var lbs = new Dictionary<uint, byte[]>();
            var lbCount = U32();
            for (var i = 0; i < lbCount; i++)
            {
                var lb = U32();
                int n = BinaryPrimitives.ReadUInt16LittleEndian(span.Slice(o)); o += 2;
                Assert.IsTrue(n <= 512);
                lbs[lb] = span.Slice(o, n).ToArray(); o += n;
                o = (o + 3) & ~3;
            }
            var pins = new List<(uint, uint, float, float, float, string)>();
            var pinCount = U32();
            for (var i = 0; i < pinCount; i++)
            {
                var id = U32(); var cell = U32(); var x = F32(); var y = F32(); var z = F32();
                Assert.IsTrue(MapProtocol.TryReadString16L(span, o, out var name, out o));
                pins.Add((id, cell, x, y, z, name));
            }
            Assert.AreEqual(payload.Length, o, "no trailing bytes");
            return (lbs, pins);
        }

        [TestMethod]
        public void MapStateLayoutMatchesSpec()
        {
            var data = new CharacterMapData();
            data.MergeExplored(0x01D90000, new ushort[] { 0x0100, 0x0112 });   // 3 bytes → padded
            data.MergeExplored(0x00070000, new ushort[] { 0x0107 });           // 1 byte
            data.SavePin(0, 0xA9B40017, 10.5f, 20, 30, "Home", out _);
            data.SavePin(0, 0x01D90105, 1, 2, 3, "Ab", out _);

            using var ms = new MemoryStream();
            using (var w = new BinaryWriter(ms, Encoding.UTF8, true))
            {
                w.Write(0xDEADBEEFu); w.Write((ushort)0); // unaligned prefix: padding must be relative to the payload start
                MapProtocol.WriteMapState(w, data);
            }
            var payload = ms.ToArray().AsSpan(6).ToArray();
            var (lbs, pins) = ReadMapState(payload);

            CollectionAssert.AreEqual(new uint[] { 0x00070000, 0x01D90000 }, lbs.Keys.ToArray());
            CollectionAssert.AreEqual(new byte[] { 0x80 }, lbs[0x00070000]);
            CollectionAssert.AreEqual(new byte[] { 0x01, 0x00, 0x04 }, lbs[0x01D90000]);
            Assert.AreEqual(2, pins.Count);
            Assert.AreEqual((1u, 0xA9B40017u, 10.5f, 20f, 30f, "Home"), pins[0]);
            Assert.AreEqual((2u, 0x01D90105u, 1f, 2f, 3f, "Ab"), pins[1]);

            // empty state
            using var ms2 = new MemoryStream();
            using (var w = new BinaryWriter(ms2, Encoding.UTF8, true))
                MapProtocol.WriteMapState(w, new CharacterMapData());
            CollectionAssert.AreEqual(new byte[] { 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }, ms2.ToArray());
        }

        [TestMethod]
        public void MapPlacesLayoutMatchesSpec()
        {
            var places = new List<MapPlace>
            {
                new MapPlace { Kind = MapPlaceKind.Portal, CellId = 0xA9B4001C, X = 1, Y = 2, Z = 3, Name = "Portal to Town Network", DestCellId = 0x00070145, DestX = 4, DestY = 5, DestZ = 6 },
                new MapPlace { Kind = MapPlaceKind.Lifestone, CellId = 0xC6A90022, X = 7, Y = 8, Z = 9, Name = "Life Stone" },
            };
            using var ms = new MemoryStream();
            using (var w = new BinaryWriter(ms, Encoding.UTF8, true))
                MapProtocol.WriteMapPlaces(w, places);
            var buf = ms.ToArray();
            var o = 0;
            uint U32() { var v = BinaryPrimitives.ReadUInt32LittleEndian(buf.AsSpan(o)); o += 4; return v; }
            float F32() { var v = BinaryPrimitives.ReadSingleLittleEndian(buf.AsSpan(o)); o += 4; return v; }
            var span = buf.AsSpan();

            Assert.AreEqual(2u, U32());
            foreach (var p in places)
            {
                Assert.AreEqual((uint)p.Kind, U32());
                Assert.AreEqual(p.CellId, U32());
                Assert.AreEqual(p.X, F32()); Assert.AreEqual(p.Y, F32()); Assert.AreEqual(p.Z, F32());
                Assert.AreEqual(0, o % 4);
                Assert.IsTrue(MapProtocol.TryReadString16L(span, o, out var name, out o));
                Assert.AreEqual(p.Name, name);
                Assert.AreEqual(p.DestCellId, U32());
                Assert.AreEqual(p.DestX, F32()); Assert.AreEqual(p.DestY, F32()); Assert.AreEqual(p.DestZ, F32());
            }
            Assert.AreEqual(span.Length, o);
        }

        [TestMethod]
        public void PlacesStoredWithoutACellGetTheirOutdoorCell()
        {
            Assert.AreEqual(0xA9B40001u, ACE.Server.Managers.MapManager.OutdoorCellId(0xA9B40000, 0.5f, 0.5f));
            Assert.AreEqual(0xA9B40040u, ACE.Server.Managers.MapManager.OutdoorCellId(0xA9B40000, 191.9f, 191.9f));
            Assert.AreEqual(0xA9B40040u, ACE.Server.Managers.MapManager.OutdoorCellId(0xA9B40000, 192f, 200f));
            Assert.AreEqual(0xA9B4001Au, ACE.Server.Managers.MapManager.OutdoorCellId(0xA9B40000, 3 * 24 + 1, 24 + 1));
            Assert.AreEqual(0xA9B40017u, ACE.Server.Managers.MapManager.OutdoorCellId(0xA9B40017, 0, 0), "a real cell is kept");
        }

        [TestMethod]
        public void JsonRoundTripKeepsBitsPinsAndNextId()
        {
            var data = new CharacterMapData();
            data.MergeExplored(0x01D90000, new ushort[] { 0x0100, 0x0200, 0x10FF });
            data.SavePin(0, 0xA9B40017, 1, 2, 3, "One", out _);
            data.SavePin(0, 0xA9B40017, 4, 5, 6, "Two", out _);
            data.DeletePin(2);

            var copy = CharacterMapData.FromJson(data.ToJson(0x50000001));
            CollectionAssert.AreEqual(data.Explored.Single().Value, copy.Explored.Single().Value);
            Assert.AreEqual(1, copy.PinCount);
            Assert.AreEqual("One", copy.Pins.Single().Name);
            Assert.AreEqual(3u, copy.NextPinId);

            // junk in a file is dropped, not fatal
            var junk = "{\"version\":1,\"nextPinId\":0,\"explored\":{\"zz\":\"AQ==\",\"01D90123\":\"AQ==\",\"0x00070000\":\"!!\",\"00080000\":\"AQ==\"},"
                + "\"pins\":[{\"id\":0,\"cellId\":1,\"name\":\"a\"},{\"id\":5,\"cellId\":0,\"name\":\"b\"},{\"id\":6,\"cellId\":1,\"name\":\"  \"},{\"id\":9,\"cellId\":1,\"x\":1,\"name\":\"ok\"},null]}";
            var j = CharacterMapData.FromJson(junk);
            Assert.AreEqual(0x00080000u, j.Explored.Single().Key);
            Assert.AreEqual(9u, j.Pins.Single().Id);
            Assert.AreEqual(10u, j.NextPinId);
        }

        [TestMethod]
        public void StoreSavesAtomicallyAndReloads()
        {
            var dir = Path.Combine(Path.GetTempPath(), "ace-map-tests-" + Guid.NewGuid().ToString("N"));
            try
            {
                var store = new MapStore(dir) { SaveDelay = TimeSpan.Zero };
                store.Access(0x50000001, d => d.MergeExplored(0x01D90000, new ushort[] { 0x0105 }));
                store.Access(0x50000001, d => d.SavePin(0, 0x01D90105, 1, 2, 3, "Here", out _) == MapPinSaveResult.Created);
                store.Access(0x50000002, d => false);   // read-only access writes nothing
                store.FlushDue();

                Assert.IsTrue(File.Exists(store.PathFor(0x50000001)));
                Assert.IsFalse(File.Exists(store.PathFor(0x50000002)));
                Assert.AreEqual(0, Directory.GetFiles(dir, "*.tmp").Length);

                var reloaded = new MapStore(dir);
                reloaded.Access(0x50000001, d =>
                {
                    Assert.IsTrue(d.IsExplored(0x01D90105));
                    Assert.AreEqual("Here", d.Pins.Single().Name);
                    return false;
                });

                // a corrupt file is moved aside, the character starts with an empty map
                File.WriteAllText(store.PathFor(0x50000003), "{ not json");
                var s3 = new MapStore(dir);
                s3.Access(0x50000003, d => { Assert.AreEqual(0, d.LandblockCount); return false; });
                Assert.AreEqual(1, Directory.GetFiles(dir, "1342177283.json.corrupt-*").Length);

                // idle clean entries are evicted and reload on next access
                var s4 = new MapStore(dir) { IdleEviction = TimeSpan.Zero };
                s4.Access(0x50000001, d => false);
                s4.FlushDue();
                Assert.AreEqual(0, s4.CachedCount);
                s4.Access(0x50000001, d => { Assert.AreEqual(1, d.PinCount); return false; });
            }
            finally
            {
                if (Directory.Exists(dir))
                    Directory.Delete(dir, true);
            }
        }
    }
}
