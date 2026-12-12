#if PROTOCOL_VERSION > 776 /* > 26.2 */
#pragma once

#include "protocolCraft/Types/PositionPath/PositionPathData.hpp"
#include "protocolCraft/Types/PositionStep.hpp"

#include <vector>

namespace ProtocolCraft
{
    class PositionPathStepped : public PositionPathData
    {
        SERIALIZED_FIELD(Steps, std::vector<PositionStep>);
#if PROTOCOL_VERSION > 777 /* > 26.3 */
        SERIALIZED_FIELD(StartImmediately, bool);
#endif

        DECLARE_READ_WRITE_SERIALIZE;
    };
} // ProtocolCraft
#endif
