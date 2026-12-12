/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Keep DE rail queries on a generation-qualified track provider
 ****************************************************************************/
#include "CWorldSessionDE.h"
#include "NativeWorldRailAccess.h"
#include <cmath>
#include <limits>
#include <stdexcept>

namespace mta::game_de
{
    namespace
    {
        constexpr float RailDistanceScale = 3.33333334f;
        constexpr float InitialClosestDistance = 99999.898f;

        bool IsFinite(const CVector& value) noexcept
        {
            return std::isfinite(value.fX) && std::isfinite(value.fY) && std::isfinite(value.fZ);
        }
    }

    void CWorldSessionDE::FindWorldPositionForRailTrackPosition(float railTrackPosition, int trackId, CVector* outPosition)
    {
        if (!outPosition)
            throw std::invalid_argument("DE world rail-position query requires an output position");
        const float inputDistance = railTrackPosition;
        const int   inputTrack = trackId;
        if (!std::isfinite(inputDistance) || inputTrack < 0 || inputTrack >= static_cast<int>(NativeWorldRailTrackSnapshot::TrackCount))
            throw std::invalid_argument("DE world rail-position query requires a finite distance and valid track");

        // The native query may dispatch callbacks. Preserve caller output until
        // the exact session has been revalidated, and poison the candidate so
        // an owner that acknowledges without publishing a value is rejected.
        const float invalid = std::numeric_limits<float>::quiet_NaN();
        CVector     candidate(invalid, invalid, invalid);
        auto        operation = BeginOperation();
        auto&       owner = operation.Owner<NativeWorldRailAccess>();
        operation.Check(owner.FindWorldPositionForRailTrackPosition(operation.Generation(), inputDistance, inputTrack, candidate),
                        "FindWorldPositionForRailTrackPosition");
        if (!IsFinite(candidate))
            throw std::runtime_error("DE world rail-position provider returned a non-finite position");
        operation.Validate();
        *outPosition = candidate;
    }

    int CWorldSessionDE::FindClosestRailTrackNode(const CVector& position, uchar& outTrackId, float& outRailDistance)
    {
        const CVector inputPosition = position;
        const auto    requestedTrack = outTrackId;
        if (!IsFinite(inputPosition))
            throw std::invalid_argument("DE world closest-rail query requires a finite position");

        auto                                                operation = BeginOperation();
        auto&                                               owner = operation.Owner<NativeWorldRailAccess>();
        std::shared_ptr<const NativeWorldRailTrackSnapshot> snapshot;
        operation.Check(owner.ReadWorldRailTrackSnapshot(operation.Generation(), snapshot), "ReadWorldRailTrackSnapshot");
        if (!snapshot)
            throw std::runtime_error("DE world rail provider returned no track snapshot");

        // Match Classic: an out-of-range requested ID means search all four
        // stock tracks; the caller's ID and distance change only on a hit.
        const bool searchAll = requestedTrack >= NativeWorldRailTrackSnapshot::TrackCount;
        int        closestNode = -1;
        auto       closestTrack = requestedTrack;
        float      minimumDistance = InitialClosestDistance;
        float      closestRailDistance{};

        for (std::size_t track = 0; track < NativeWorldRailTrackSnapshot::TrackCount; ++track)
        {
            if (!searchAll && track != requestedTrack)
                continue;

            const auto& nodes = snapshot->tracks[track];
            if (nodes.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
                throw std::runtime_error("DE world rail snapshot exceeds the SDK node-index range");

            for (std::size_t index = 0; index < nodes.size(); ++index)
            {
                const auto& node = nodes[index];
                const float dx = inputPosition.fX - static_cast<float>(node.xEighths) * 0.125f;
                const float dy = inputPosition.fY - static_cast<float>(node.yEighths) * 0.125f;
                const float dz = inputPosition.fZ - static_cast<float>(node.zEighths) * 0.125f;
                const float distance = std::sqrt(dz * dz + dy * dy + dx * dx);
                if (distance < minimumDistance)
                {
                    minimumDistance = distance;
                    closestNode = static_cast<int>(index);
                    closestTrack = static_cast<uchar>(track);
                    closestRailDistance = static_cast<float>(node.railDistanceTicks) * RailDistanceScale;
                }
            }
        }

        operation.Validate();
        if (closestNode != -1)
        {
            outTrackId = closestTrack;
            outRailDistance = closestRailDistance;
        }
        return closestNode;
    }
}
