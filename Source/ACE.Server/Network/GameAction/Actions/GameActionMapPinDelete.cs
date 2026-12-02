using ACE.Server.Managers;

namespace ACE.Server.Network.GameAction.Actions
{
    /// <summary>
    /// AC:Unreal map (Docs/MAPS.md): MapPinDelete; answers with MapState.
    /// </summary>
    public static class GameActionMapPinDelete
    {
        [GameAction(GameActionType.MapPinDelete)]
        public static void Handle(ClientMessage message, Session session)
        {
            MapManager.HandlePinDelete(session, MapManager.ReadPayload(message));
        }
    }
}
