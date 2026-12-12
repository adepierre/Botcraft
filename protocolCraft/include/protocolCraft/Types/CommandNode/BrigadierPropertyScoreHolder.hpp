#if PROTOCOL_VERSION > 344 /* > 1.12.2 */
#pragma once

#include "protocolCraft/Types/CommandNode/BrigadierProperty.hpp"

namespace ProtocolCraft
{
    class BrigadierPropertyScoreHolder : public BrigadierProperty
    {
#if PROTOCOL_VERSION < 778 /* < 26.4 */
        SERIALIZED_FIELD(Flags, char);
#else
        SERIALIZED_FIELD(Flags, bool);
#endif

        DECLARE_READ_WRITE_SERIALIZE;
    };
}
#endif
