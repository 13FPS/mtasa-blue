/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Read a transition pose and its field of view from one camera update
 *****************************************************************************/
#pragma once

class CMatrix;

// Separate interface so older camera providers retain their SDK vtables.
class CCameraTransitionView
{
public:
    // An inactive or incomplete sample leaves both outputs untouched.
    virtual bool TryGetTransitionView(CMatrix& matrix, float& fov) const = 0;

protected:
    ~CCameraTransitionView() = default;
};
