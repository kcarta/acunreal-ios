using System;
using System.Collections.Concurrent;
using System.IO;
using System.Text;
using System.Text.Json;
using System.Threading;

using log4net;

namespace ACE.Server.Entity.Maps
{
    /// <summary>
    /// Per-character map files (one JSON file per character id in <see cref="DirectoryPath"/>), cached in memory.
    /// Changes are saved by a background timer after <see cref="SaveDelay"/> without further changes
    /// (at the latest <see cref="MaxSaveDelay"/> after the first unsaved change), with an atomic replace
    /// (write a temp file, then move it over the old one). Clean entries idle for <see cref="IdleEviction"/> are dropped.
    /// </summary>
    public sealed class MapStore : IDisposable
    {
        private static readonly ILog log = LogManager.GetLogger(System.Reflection.MethodBase.GetCurrentMethod().DeclaringType);

        private sealed class Entry
        {
            public readonly CharacterMapData Data;
            public readonly object FileLock = new object();
            public bool Dirty;
            public bool Evicted;
            public DateTime FirstDirtyUtc;
            public DateTime LastChangeUtc;
            public DateTime LastAccessUtc;

            public Entry(CharacterMapData data) { Data = data; LastAccessUtc = DateTime.UtcNow; }
        }

        private readonly ConcurrentDictionary<uint, Entry> entries = new ConcurrentDictionary<uint, Entry>();
        private readonly object loadLock = new object();
        private Timer timer;
        private int flushing;

        public string DirectoryPath { get; }

        public TimeSpan SaveDelay { get; set; } = TimeSpan.FromSeconds(3);
        public TimeSpan MaxSaveDelay { get; set; } = TimeSpan.FromSeconds(15);
        public TimeSpan IdleEviction { get; set; } = TimeSpan.FromMinutes(30);

        public MapStore(string directoryPath)
        {
            DirectoryPath = directoryPath;
        }

        public string PathFor(uint characterId) => Path.Combine(DirectoryPath, $"{characterId}.json");

        public int CachedCount => entries.Count;

        public void StartAutoFlush(TimeSpan? period = null)
        {
            var p = period ?? TimeSpan.FromSeconds(1);
            timer ??= new Timer(_ => FlushDue(), null, p, p);
        }

        /// <summary>
        /// Runs <paramref name="action"/> with the character's map data locked. The action returns true when it changed
        /// the data, which schedules a save. Loads the character's file on first use.
        /// </summary>
        public void Access(uint characterId, Func<CharacterMapData, bool> action)
        {
            while (true)
            {
                var entry = GetOrLoad(characterId);
                lock (entry.Data)
                {
                    if (entry.Evicted)
                        continue;

                    var now = DateTime.UtcNow;
                    entry.LastAccessUtc = now;
                    if (action(entry.Data))
                    {
                        if (!entry.Dirty)
                            entry.FirstDirtyUtc = now;
                        entry.Dirty = true;
                        entry.LastChangeUtc = now;
                    }
                    return;
                }
            }
        }

        private Entry GetOrLoad(uint characterId)
        {
            if (entries.TryGetValue(characterId, out var entry))
                return entry;

            lock (loadLock)
            {
                if (entries.TryGetValue(characterId, out entry))
                    return entry;

                entry = new Entry(Load(characterId));
                entries[characterId] = entry;
                return entry;
            }
        }

        private CharacterMapData Load(uint characterId)
        {
            var path = PathFor(characterId);
            if (!File.Exists(path))
                return new CharacterMapData();

            // An I/O error propagates (the caller logs it, the next access retries) so a file that exists is never replaced by an empty map.
            var json = File.ReadAllText(path, Encoding.UTF8);
            try
            {
                return CharacterMapData.FromJson(json);
            }
            catch (Exception ex) when (ex is JsonException || ex is NotSupportedException || ex is ArgumentException)
            {
                var aside = $"{path}.corrupt-{DateTime.UtcNow:yyyyMMddHHmmss}";
                log.Warn($"[MAPS] {path} is not a valid map file ({ex.Message}); moved to {aside}, starting an empty map");
                try { File.Move(path, aside, true); }
                catch (Exception moveEx) { log.Warn($"[MAPS] could not move {path} aside: {moveEx.Message}"); }
                return new CharacterMapData();
            }
        }

        /// <summary>Saves entries whose debounce period has passed and evicts idle clean ones. Called by the timer.</summary>
        public void FlushDue()
        {
            if (Interlocked.Exchange(ref flushing, 1) == 1)
                return;
            try
            {
                var now = DateTime.UtcNow;
                foreach (var kvp in entries)
                {
                    var entry = kvp.Value;
                    bool due, idle;
                    lock (entry.Data)
                    {
                        due = entry.Dirty && (now - entry.LastChangeUtc >= SaveDelay || now - entry.FirstDirtyUtc >= MaxSaveDelay);
                        idle = !entry.Dirty && now - entry.LastAccessUtc >= IdleEviction;
                    }

                    if (due)
                        Save(kvp.Key, entry);
                    else if (idle)
                        TryEvict(kvp.Key, entry, now);
                }
            }
            catch (Exception ex)
            {
                log.Error("[MAPS] flush failed", ex);
            }
            finally
            {
                Volatile.Write(ref flushing, 0);
            }
        }

        private void TryEvict(uint characterId, Entry entry, DateTime now)
        {
            lock (loadLock)
            {
                lock (entry.Data)
                {
                    if (entry.Dirty || now - entry.LastAccessUtc < IdleEviction)
                        return;
                    entry.Evicted = true;
                    entries.TryRemove(characterId, out _);
                }
            }
        }

        /// <summary>Saves every unsaved entry now (shutdown, tests).</summary>
        public void FlushAll()
        {
            foreach (var kvp in entries)
                Save(kvp.Key, kvp.Value);
        }

        private bool Save(uint characterId, Entry entry)
        {
            lock (entry.FileLock)
            {
                string json;
                lock (entry.Data)
                {
                    if (!entry.Dirty)
                        return true;
                    json = entry.Data.ToJson(characterId);
                    entry.Dirty = false;
                }

                var path = PathFor(characterId);
                var temp = path + ".tmp";
                try
                {
                    Directory.CreateDirectory(DirectoryPath);
                    var bytes = new UTF8Encoding(false).GetBytes(json);
                    using (var stream = new FileStream(temp, FileMode.Create, FileAccess.Write, FileShare.None))
                    {
                        stream.Write(bytes, 0, bytes.Length);
                        stream.Flush(true);
                    }
                    File.Move(temp, path, true);
                    return true;
                }
                catch (Exception ex)
                {
                    log.Error($"[MAPS] could not save {path}: {ex.Message}");
                    lock (entry.Data)
                    {
                        if (!entry.Dirty)
                            entry.FirstDirtyUtc = DateTime.UtcNow;
                        entry.Dirty = true;
                        entry.LastChangeUtc = DateTime.UtcNow;
                    }
                    return false;
                }
            }
        }

        public void Dispose()
        {
            timer?.Dispose();
            timer = null;
            FlushAll();
        }
    }
}
