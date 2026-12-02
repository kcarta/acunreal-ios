using ACE.Server.Managers;

namespace ACE.Server.Network.GameAction.Actions
{
    /// <summary>
    /// AC:Unreal map (Docs/MAPS.md): MapHello (u32 protocolVersion); answers with MapState.
    /// </summary>
    public static class GameActionMapHello
    {
        [GameAction(GameActionType.MapHello)]
        public static void Handle(ClientMessage message, Session session)
        {
            MapManager.HandleHello(session, MapManager.ReadPayload(message));
        }
    }
}
