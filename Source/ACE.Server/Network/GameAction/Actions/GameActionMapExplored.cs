using ACE.Server.Managers;

namespace ACE.Server.Network.GameAction.Actions
{
    /// <summary>
    /// AC:Unreal map (Docs/MAPS.md): MapExplored (dungeon cells the player stood in); no reply.
    /// </summary>
    public static class GameActionMapExplored
    {
        [GameAction(GameActionType.MapExplored)]
        public static void Handle(ClientMessage message, Session session)
        {
            MapManager.HandleExplored(session, MapManager.ReadPayload(message));
        }
    }
}
