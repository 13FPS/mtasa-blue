// Drive the shipping enter/exit edge detector with the same pad as the ped tests.
namespace vehicle_entry_test
{
    struct CClientVehicle
    {
    };
    struct CClientPlayer
    {
        int             entries{}, exits{};
        bool            occupied{};
        CClientVehicle  vehicle;
        CClientVehicle* GetOccupiedVehicle() { return occupied ? &vehicle : nullptr; }
        void            EnterVehicle(void*, bool)
        {
            ++entries;
            occupied = true;
        }
        void ExitVehicle()
        {
            ++exits;
            occupied = false;
        }
    };

    struct SBindableGTAControl
    {
        bool bState{};
    };
    struct KeyBinds
    {
        SBindableGTAControl  aim;
        KeyBinds*            GetKeyBinds() { return this; }
        SBindableGTAControl* GetBindableFromControl(const char* name) { return std::strcmp(name, "aim_weapon") == 0 ? &aim : nullptr; }
    };
    inline KeyBinds  keys;
    inline KeyBinds* g_pCore = &keys;
    struct CClientGame
    {
        CClientPlayer* m_pLocalPlayer{};
#include "VehicleEdgeMember.generated.inl"
        void DoVehicleInKeyCheck();
    };
#include "VehicleEntry.generated.inl"
}

void TestVehicleEntryInput(const std::string& name)
{
    using namespace vehicle_entry_test;
    vehicle_entry_test::CClientPlayer player, replacement;
    vehicle_entry_test::CClientGame   session{&player};
    CPad                              pad;
    game.pad = &pad;
    pad.current.ButtonTriangle = 128;
    auto pulse = [&] { session.DoVehicleInKeyCheck(); };
    if (name == "vehicle-held-gap")
    {
        pulse();
        game.pad = nullptr;
        pulse();
        game.pad = &pad;
        pad.refuseCurrentRead = true;
        pulse();
        pad.refuseCurrentRead = false;
        pulse();
        if (player.entries != 1 || player.exits)
            throw std::runtime_error("a held key repeated after a missing or refused frame");
        pad.current.ButtonTriangle = 0;
        pulse();
        pad.current.ButtonTriangle = 128;
        pulse();
        if (player.exits != 1)
            throw std::runtime_error("next confirmed key press did not exit the vehicle");
    }
    else if (name == "vehicle-session-edge")
    {
        pulse();
        vehicle_entry_test::CClientGame other{&replacement};
        other.DoVehicleInKeyCheck();
        if (replacement.entries != 1 || player.entries != 1)
            throw std::runtime_error("one session consumed the next session's first key press");
    }
    else if (name == "vehicle-aim")
    {
        keys.aim.bState = true;
        pulse();
        keys.aim.bState = false;
        pulse();
        if (player.entries || player.exits)
            throw std::runtime_error("aim suppression replayed the held vehicle key");
        pad.current.ButtonTriangle = 0;
        pulse();
        pad.current.ButtonTriangle = 128;
        pulse();
        if (player.entries != 1)
            throw std::runtime_error("vehicle entry did not resume on a fresh press");
    }
    else if (name == "vehicle-player-transfer")
    {
        pad.onReadCurrent = [&] { session.m_pLocalPlayer = &replacement; };
        pulse();
        if (player.entries || replacement.entries)
            throw std::runtime_error("an input read crossed player ownership");
        pad.onReadCurrent = {};
        pulse();
        if (replacement.entries != 1)
            throw std::runtime_error("new local player missed its first input");
    }
    else if (name == "vehicle-late-pad")
    {
        session.m_pLocalPlayer = nullptr;
        pulse();
        session.m_pLocalPlayer = &player;
        game.pad = nullptr;
        pulse();
        if (player.entries || pad.currentReads)
            throw std::runtime_error("vehicle input ran before both player and pad existed");
        game.pad = &pad;
        pulse();
        if (player.entries != 1)
            throw std::runtime_error("a late pad could not enter a vehicle");
    }
    else
        throw std::runtime_error("unexpected vehicle input scenario");
}
