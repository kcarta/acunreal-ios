using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;

using log4net;
using Microsoft.EntityFrameworkCore;

using ACE.Database.Models.World;
using ACE.Entity.Enum;
using ACE.Entity.Enum.Properties;
using ACE.Server.Entity.Actions;
using ACE.Server.Entity.Maps;
using ACE.Server.Network;
using ACE.Server.Network.GameEvent.Events;

namespace ACE.Server.Managers
{
    /// <summary>
    /// Server half of the AC:Unreal map (Docs/MAPS.md): per-character explored dungeon cells and pins
    /// (JSON files in Data/Maps next to the server binary), and the cached list of outdoor portals and lifestones.
    /// Gated by the server property acunreal_map_sync (default true): when off, the map actions are ignored
    /// and the client keeps its local copy, as on a stock server.
    /// </summary>
    public static class MapManager
    {
        private static readonly ILog log = LogManager.GetLogger(System.Reflection.MethodBase.GetCurrentMethod().DeclaringType);

        public static bool Enabled => PropertyManager.GetBool("acunreal_map_sync", true).Item;

        public static string DataDirectory => Path.Combine(AppContext.BaseDirectory, "Data", "Maps");

        private static readonly Lazy<MapStore> store = new Lazy<MapStore>(() =>
        {
            var s = new MapStore(DataDirectory);
            s.StartAutoFlush();
            AppDomain.CurrentDomain.ProcessExit += (sender, e) => s.FlushAll();
            log.Info($"[MAPS] map storage in {s.DirectoryPath}");
            return s;
        }, LazyThreadSafetyMode.ExecutionAndPublication);

        /// <summary>Saves all unsaved map data (server shutdown).</summary>
        public static void Shutdown()
        {
            if (store.IsValueCreated)
                store.Value.Dispose();
        }

        /// <summary>The rest of a GameAction after the action type, capped at <see cref="MapProtocol.MaxPayloadBytes"/>.</summary>
        public static byte[] ReadPayload(ClientMessage message)
        {
            var remaining = message.Data.Length - message.Data.Position;
            if (remaining <= 0)
                return Array.Empty<byte>();
            return message.Payload.ReadBytes((int)Math.Min(remaining, MapProtocol.MaxPayloadBytes));
        }

        // ---------------------------------------------------------------- actions

        public static void HandleHello(Session session, byte[] payload)
        {
            if (!Enabled || !MapProtocol.TryParseHello(payload, out _))
                return;

            Access(session, data =>
            {
                session.Network.EnqueueSend(new GameEventMapState(session, data));
                return false;
            });
        }

        public static void HandleExplored(Session session, byte[] payload)
        {
            if (!Enabled || !MapProtocol.TryParseExplored(payload, out var landblockId, out var cells))
                return;

            Access(session, data => data.MergeExplored(landblockId, cells));
        }

        public static void HandlePinSave(Session session, byte[] payload)
        {
            if (!Enabled || !MapProtocol.TryParsePinSave(payload, out var pinId, out var cellId, out var x, out var y, out var z, out var name))
                return;

            Access(session, data =>
            {
                var result = data.SavePin(pinId, cellId, x, y, z, name, out _);
                // rejected saves (unknown pin, 200 pins, empty name) still get the current state so the client can resync
                session.Network.EnqueueSend(new GameEventMapState(session, data));
                return result == MapPinSaveResult.Created || result == MapPinSaveResult.Updated;
            });
        }

        public static void HandlePinDelete(Session session, byte[] payload)
        {
            if (!Enabled || !MapProtocol.TryParsePinDelete(payload, out var pinId))
                return;

            Access(session, data =>
            {
                var removed = data.DeletePin(pinId);
                session.Network.EnqueueSend(new GameEventMapState(session, data));
                return removed;
            });
        }

        private static readonly ConcurrentDictionary<uint, DateTime> lastPlacesRequest = new ConcurrentDictionary<uint, DateTime>();
        private static readonly TimeSpan placesRequestInterval = TimeSpan.FromSeconds(5);

        public static void HandlePlacesRequest(Session session, byte[] payload)
        {
            if (!Enabled || session.Player == null)
                return;

            // the reply is large (about 1400 places); a client asking repeatedly gets one reply per interval
            var characterId = session.Player.Guid.Full;
            var now = DateTime.UtcNow;
            if (lastPlacesRequest.TryGetValue(characterId, out var last) && now - last < placesRequestInterval)
                return;
            lastPlacesRequest[characterId] = now;

            var task = GetPlacesAsync();
            if (task.Status == TaskStatus.RanToCompletion)
            {
                session.Network.EnqueueSend(new GameEventMapPlaces(session, task.Result));
                return;
            }

            // first request: the query runs off the world thread; the reply is sent from the world thread
            task.ContinueWith(t =>
            {
                if (t.Status != TaskStatus.RanToCompletion)
                    return;
                WorldManager.EnqueueAction(new ActionEventDelegate(() =>
                {
                    if (session.Player != null && session.Player.Guid.Full == characterId)
                        session.Network.EnqueueSend(new GameEventMapPlaces(session, t.Result));
                }));
            }, TaskScheduler.Default);
        }

        private static void Access(Session session, Func<CharacterMapData, bool> action)
        {
            var player = session.Player;
            if (player == null)
                return;
            try
            {
                store.Value.Access(player.Guid.Full, action);
            }
            catch (Exception ex)
            {
                // e.g. the character's file could not be read; nothing is overwritten, the next message retries
                log.Error($"[MAPS] map data for {player.Name} (0x{player.Guid.Full:X8}) unavailable: {ex.Message}");
            }
        }

        // ---------------------------------------------------------------- places

        private static readonly object placesLock = new object();
        private static Task<IReadOnlyList<MapPlace>> placesTask;

        /// <summary>Builds the place list once (in the background) and caches it; a failed build is retried on the next request.</summary>
        public static Task<IReadOnlyList<MapPlace>> GetPlacesAsync()
        {
            lock (placesLock)
            {
                if (placesTask == null || placesTask.IsFaulted || placesTask.IsCanceled)
                {
                    placesTask = Task.Run(() =>
                    {
                        try
                        {
                            var started = DateTime.UtcNow;
                            var places = BuildPlaces();
                            log.Info($"[MAPS] {places.Count} map places (portals, lifestones) loaded in {(DateTime.UtcNow - started).TotalMilliseconds:N0} ms");
                            return places;
                        }
                        catch (Exception ex)
                        {
                            log.Error("[MAPS] could not load map places from the world database", ex);
                            throw;
                        }
                    });
                }
                return placesTask;
            }
        }

        /// <summary>
        /// Outdoor (cell low word &lt; 0x0100) landblock instances whose weenie is a Portal or a LifeStone,
        /// with the weenie's name and, for portals, its Destination position. Sorted by kind, cell; at most 8000.
        /// </summary>
        public static IReadOnlyList<MapPlace> BuildPlaces()
        {
            using var context = new WorldDbContext();
            context.ChangeTracker.QueryTrackingBehavior = QueryTrackingBehavior.NoTracking;

            var portalType = (int)WeenieType.Portal;
            var lifestoneType = (int)WeenieType.LifeStone;

            var instances = (from i in context.LandblockInstance
                             join w in context.Weenie on i.WeenieClassId equals w.ClassId
                             where w.Type == portalType || w.Type == lifestoneType
                             select new { i.Guid, i.ObjCellId, i.OriginX, i.OriginY, i.OriginZ, w.ClassId, w.ClassName, w.Type })
                            .ToList()
                            .Where(r => (r.ObjCellId & 0xFFFF) < 0x0100)
                            .ToList();

            var classIds = instances.Select(r => r.ClassId).Distinct().ToList();

            var nameType = (ushort)PropertyString.Name;
            var names = context.WeeniePropertiesString
                .Where(s => s.Type == nameType && classIds.Contains(s.ObjectId))
                .Select(s => new { s.ObjectId, s.Value })
                .ToList()
                .GroupBy(s => s.ObjectId)
                .ToDictionary(g => g.Key, g => g.First().Value);

            var destinationType = (ushort)PositionType.Destination;
            var destinations = context.WeeniePropertiesPosition
                .Where(p => p.PositionType == destinationType && classIds.Contains(p.ObjectId))
                .ToList()
                .GroupBy(p => p.ObjectId)
                .ToDictionary(g => g.Key, g => g.First());

            var places = new List<MapPlace>(instances.Count);
            foreach (var r in instances.OrderBy(r => r.Type == portalType ? 0 : 1).ThenBy(r => r.ObjCellId).ThenBy(r => r.Guid))
            {
                var isPortal = r.Type == portalType;
                if (!names.TryGetValue(r.ClassId, out var name) || string.IsNullOrWhiteSpace(name))
                    name = isPortal ? "Portal" : "Life Stone";

                var place = new MapPlace
                {
                    Kind = isPortal ? MapPlaceKind.Portal : MapPlaceKind.Lifestone,
                    CellId = OutdoorCellId(r.ObjCellId, r.OriginX, r.OriginY),
                    X = r.OriginX,
                    Y = r.OriginY,
                    Z = r.OriginZ,
                    Name = name.Trim(),
                };

                if (isPortal && destinations.TryGetValue(r.ClassId, out var dest) && dest.ObjCellId != 0)
                {
                    place.DestCellId = dest.ObjCellId;
                    place.DestX = dest.OriginX;
                    place.DestY = dest.OriginY;
                    place.DestZ = dest.OriginZ;
                }

                places.Add(place);
                if (places.Count >= MapProtocol.MaxPlaces)
                {
                    log.Warn($"[MAPS] more than {MapProtocol.MaxPlaces} map places; the rest are left out");
                    break;
                }
            }

            return places;
        }

        /// <summary>
        /// Most outdoor landblock instances are stored with cell 0xXXYY0000 (ACE finds the cell when it loads them);
        /// the map gets the real outdoor cell (0x0001-0x0040, 8x8 cells of 24 m) computed from the position.
        /// </summary>
        public static uint OutdoorCellId(uint cellId, float x, float y)
        {
            if ((cellId & 0xFFFF) != 0)
                return cellId;
            var cx = float.IsFinite(x) ? Math.Clamp((int)Math.Floor(x / 24f), 0, 7) : 0;
            var cy = float.IsFinite(y) ? Math.Clamp((int)Math.Floor(y / 24f), 0, 7) : 0;
            return (cellId & 0xFFFF0000) | (uint)(cx * 8 + cy + 1);
        }
    }
}
