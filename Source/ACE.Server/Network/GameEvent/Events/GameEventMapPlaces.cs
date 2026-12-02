using System.Collections.Generic;

using ACE.Server.Entity.Maps;

namespace ACE.Server.Network.GameEvent.Events
{
    /// <summary>
    /// AC:Unreal map: outdoor portals (with destinations) and lifestones from the world database (Docs/MAPS.md, 0xAC83).
    /// </summary>
    public class GameEventMapPlaces : GameEventMessage
    {
        public GameEventMapPlaces(Session session, IReadOnlyList<MapPlace> places)
            : base(GameEventType.MapPlaces, GameMessageGroup.UIQueue, session, 4 + (places?.Count ?? 0) * 64)
        {
            MapProtocol.WriteMapPlaces(Writer, places);
        }
    }
}
