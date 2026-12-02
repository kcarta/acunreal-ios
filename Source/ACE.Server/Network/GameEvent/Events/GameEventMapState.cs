using ACE.Server.Entity.Maps;

namespace ACE.Server.Network.GameEvent.Events
{
    /// <summary>
    /// AC:Unreal map: the character's explored dungeon cells and pins (Docs/MAPS.md, 0xAC81).
    /// Build it while holding the lock on <paramref name="data"/>.
    /// </summary>
    public class GameEventMapState : GameEventMessage
    {
        public GameEventMapState(Session session, CharacterMapData data)
            : base(GameEventType.MapState, GameMessageGroup.UIQueue, session, 64 + data.LandblockCount * 80 + data.PinCount * 40)
        {
            MapProtocol.WriteMapState(Writer, data);
        }
    }
}
