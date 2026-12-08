/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Use the model setters' retained default map in MTA's actual Reset
 ****************************************************************************/
#include "CGameObjectGroupResetDE.h"

namespace mta::game_de
{
    void CGameObjectGroupResetDE::RestoreObjectModelGroups()
    {
        // A separate facade-local map could acknowledge a reset while leaving
        // the real modified metadata and its first defaults unaccounted for.
        RequirePreparedServiceBinding("restore object model properties groups");
        RequireNativeWrite(NativeWrites().RestoreAllModelObjectPropertiesGroups(), "restore object model properties groups");
        RequirePreparedServiceBinding("restore object model properties groups");
    }

    void CGameObjectGroupResetDE::RestoreDefaultObjectGroupProperties()
    {
        // Model group assignments and the physics values shared by those groups
        // have separate saved defaults. Reset must drain both in SDK order.
        RequirePreparedServiceBinding("restore default object group properties");
        RequireNativeWrite(NativeWrites().RestoreAllObjectGroupProperties(), "restore default object group properties");
        RequirePreparedServiceBinding("restore default object group properties");
    }
}
