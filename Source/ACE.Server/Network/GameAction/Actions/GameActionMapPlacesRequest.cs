using ACE.Server.Managers;

namespace ACE.Server.Network.GameAction.Actions
{
    /// <summary>
    /// AC:Unreal map (Docs/MAPS.md): MapPlacesRequest; answers with MapPlaces.
    /// </summary>
    public static class GameActionMapPlacesRequest
    {
        [GameAction(GameActionType.MapPlacesRequest)]
        public static void Handle(ClientMessage message, Session session)
        {
            MapManager.HandlePlacesRequest(session, MapManager.ReadPayload(message));
        }
    }
}
