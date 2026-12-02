using ACE.Server.Managers;

namespace ACE.Server.Network.GameAction.Actions
{
    /// <summary>
    /// AC:Unreal map (Docs/MAPS.md): MapPinSave (create or replace a pin); answers with MapState.
    /// </summary>
    public static class GameActionMapPinSave
    {
        [GameAction(GameActionType.MapPinSave)]
        public static void Handle(ClientMessage message, Session session)
        {
            MapManager.HandlePinSave(session, MapManager.ReadPayload(message));
        }
    }
}
