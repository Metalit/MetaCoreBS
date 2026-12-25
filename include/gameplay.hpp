#pragma once

namespace GlobalNamespace {
    class MultiplayerLocalActivePlayerFacade;
}

namespace MetaCore::Internals {
    void InitializeForPlayer(GlobalNamespace::MultiplayerLocalActivePlayerFacade* localPlayer);
}
